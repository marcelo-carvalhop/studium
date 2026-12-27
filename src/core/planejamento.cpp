// Planning the agenda (AGE-001 to AGE-008). See core/planejamento.hpp and docs/modulos/AGENDA.md.
#include "core/planejamento.hpp"
#include "core/alteracao.hpp"

#include <algorithm>
#include <functional>
#include <map>
#include <set>

#include "base/error.hpp"
#include "base/files.hpp"
#include "base/text.hpp"
#include "base/transaction.hpp"
#include "core/memoria.hpp"
#include "core/notae.hpp"

namespace studium::planejamento {

namespace {

constexpr std::string_view kTime = "Agenda/tempo.org";  // sessions of the project, not of an activity

Result said(std::string message, bool changed = false) {
    Result r;
    r.message = std::move(message);
    r.changed = changed;
    return r;
}

Agenda open(const Context& c) {
    Agenda a(c.workspace.project_path(c.project));
    a.load();
    return a;
}

const Entry& need(const Agenda& agenda, std::string_view id) {
    if (const Entry* e = agenda.find(id)) return *e;
    throw Error("Entrada não encontrada: " + std::string(id) + ". Consulte studium agenda lista.");
}

Date need_date(std::string_view typed, Date base) {
    if (const auto d = Date::parse(typed, base)) return *d;
    throw Error("Data não reconhecida: " + std::string(typed) + ". Exemplos: 30/06/2027, 30 jun, sexta, +10d.");
}

// "22/03/2027 10:00", "2027-03-22 10:00", "10:00" (today), "ontem 23:10".
Moment need_moment(std::string_view typed, Moment now) {
    const std::string t = text::trim(typed);
    const size_t space = t.rfind(' ');
    const std::string last = space == std::string::npos ? t : t.substr(space + 1);
    const auto minutes = parse_time(last);
    if (!minutes) throw UsageError("Momento não reconhecido: " + t + ". Exemplo: \"22/03/2027 10:00\".");
    const Date day = space == std::string::npos ? now.date : need_date(t.substr(0, space), now.date);
    return {day, *minutes};
}

int between(Moment a, Moment b) { return (b.date - a.date) * 1440 + b.minutes - a.minutes; }
std::string hours(int minutes) {
    char out[24];
    std::snprintf(out, sizeof out, "%d:%02d", minutes / 60, minutes % 60);
    return out;
}
std::string moment_text(Moment m) { return m.date.br() + " " + format_time(m.minutes); }

std::string clock_line(Moment start, std::optional<Moment> end) {
    std::string out = "CLOCK: " + org_stamp(start.date, start.minutes, '[');
    if (end) {
        std::string h = hours(between(start, *end));
        while (h.size() < 5) h = " " + h;
        out += "--" + org_stamp(end->date, end->minutes, '[') + " => " + h;
    }
    return out;
}

std::string module_of(const Entry& e) {
    if (const std::string m = e.prop("MODULO"); !m.empty()) return m;
    const std::string first = e.path.substr(0, e.path.find('/'));
    for (const char* known : {"Bibliotheca", "Notae", "Investigatio", "Scriptorium", "Memoria", "Praesentatio"})
        if (first == known) return known;
    return "Agenda";
}

std::string module_name(std::string_view typed) {
    const std::string t = text::plain(typed);
    for (const char* known :
         {"Agenda", "Bibliotheca", "Notae", "Investigatio", "Scriptorium", "Memoria", "Praesentatio"})
        if (t == text::plain(known)) return known;
    throw UsageError("Módulo: Agenda, Bibliotheca, Notae, Investigatio, Scriptorium, Memoria ou Praesentatio.");
}

// Adding working days, Monday to Friday; a weekend start counts from the next Monday.
Date add_days(Date d, int n, bool working) {
    if (!working) return d + n;
    while (n > 0) {
        d = d + 1;
        if (d.weekday() < 5) --n;
    }
    while (n < 0) {
        d = d - 1;
        if (d.weekday() < 5) ++n;
    }
    return d;
}

}  // namespace

// ---------------------------------------------------------------- dates of an activity

std::optional<int> duration_days(std::string_view typed) {
    std::string t = text::plain(text::trim(typed));
    if (t.empty()) return std::nullopt;
    int factor = 1;
    if (t.back() == 'd')
        t.pop_back();
    else if (t.back() == 's' || t.back() == 'w')
        factor = 7, t.pop_back();
    else if (t.back() == 'm')
        factor = 30, t.pop_back();
    if (t.empty() || t.size() > 4 || t.find_first_not_of("0123456789") != std::string::npos) return std::nullopt;
    const int n = std::stoi(t) * factor;
    return n > 0 && n <= 3660 ? std::optional(n) : std::nullopt;
}

Span planned(const Entry& e) {
    Span s;
    s.end = e.date;
    if (const std::string start = e.prop("INICIO"); !start.empty()) s.start = Date::parse(start, e.date);
    if (const auto d = duration_days(e.prop("DURACAO"))) {
        if (!s.start) s.start = e.date - (*d - 1);
        s.days = *d;
    }
    if (s.start && *s.start > e.date) s.start = e.date;
    if (s.start && !s.days) s.days = e.date - *s.start + 1;
    if (e.kind == EntryKind::Milestone || e.kind == EntryKind::Delivery) {
        s.start = e.date;
        s.days = 0;
    }
    return s;
}

Span baseline(const Entry& e) {
    Span s;
    if (const std::string end = e.prop("BASE_DATA"); !end.empty()) s.end = Date::parse(end, e.date);
    if (const std::string start = e.prop("BASE_INICIO"); !start.empty()) s.start = Date::parse(start, e.date);
    if (s.start && s.end) s.days = *s.end - *s.start + 1;
    return s;
}

Span actual(const Entry& e, Date today) {
    Span s;
    if (const std::string start = e.prop("INICIO_REAL"); !start.empty()) s.start = Date::parse(start, e.date);
    for (const Clock& c : e.clocks)
        if (!s.start || c.start.date < *s.start) s.start = c.start.date;
    if (const std::string end = e.prop("FIM_REAL"); !end.empty()) s.end = Date::parse(end, e.date);
    if (!s.end && e.done) s.end = e.closed;
    if (s.start && !e.done && !s.end) s.days = today - *s.start + 1;  // in progress: so far
    if (s.start && s.end) s.days = *s.end - *s.start + 1;
    return s;
}

// ---------------------------------------------------------------- dependencies

std::vector<std::string> depends_on(const Entry& e) {
    std::vector<std::string> out;
    for (const std::string& w : text::split(e.prop("BLOCKER"), ' '))
        if (!w.empty() && std::find(out.begin(), out.end(), w) == out.end()) out.push_back(w);
    return out;
}

std::string blocking(const Agenda& agenda, const Entry& e) {
    const std::vector<std::string> on = depends_on(e);
    if (on.empty()) return "";
    std::vector<std::string> open, missing;
    for (const std::string& id : on) {
        const Entry* p = agenda.find(id);
        if (!p || p->id != id)
            missing.push_back(id);
        else if (!p->done)
            open.push_back(p->title);
    }
    if (!missing.empty()) return "dependência ausente: " + text::join(missing, ", ");
    if (!open.empty() && !e.done) return "bloqueada por " + text::join(open, ", ");
    return "livre";
}

std::vector<std::string> cycle_if(const Agenda& agenda, const std::string& from, const std::string& on) {
    // A cycle exists if `from` is reachable from `on` through what each one depends on.
    std::vector<std::string> path = {on};
    std::set<std::string> seen = {on};
    const std::function<bool(const std::string&)> walk = [&](const std::string& at) -> bool {
        if (at == from) return true;
        const Entry* e = agenda.find(at);
        if (!e || e->id != at) return false;
        for (const std::string& next : depends_on(*e)) {
            if (!seen.insert(next).second) continue;
            path.push_back(next);
            if (walk(next)) return true;
            path.pop_back();
        }
        return false;
    };
    if (from == on) return {from, from};
    if (!walk(on)) return {};
    std::vector<std::string> out = {from};
    out.insert(out.end(), path.begin(), path.end());
    return out;
}

// ---------------------------------------------------------------- sessions

int Session::minutes() const { return end ? between(start, *end) : 0; }

namespace {

struct ProjectClock {
    std::string module;
    Clock clock;
};
std::vector<ProjectClock> project_clocks(const std::string& root) {
    std::vector<ProjectClock> out;
    const files::Loaded l = files::load(files::join(root, std::string(kTime)));
    if (!l.ok()) return out;
    const std::vector<std::string> lines = org_lines(l.bytes);
    std::string module;
    bool logbook = false;
    for (size_t i = 0; i < lines.size(); ++i) {
        const std::string t = text::trim(lines[i]);
        if (text::starts_with(lines[i], "* ")) {
            module = text::trim(lines[i].substr(2));
            logbook = false;
        } else if (t == ":LOGBOOK:")
            logbook = true;
        else if (t == ":END:")
            logbook = false;
        else if (logbook && text::starts_with(t, "CLOCK:")) {
            const size_t open = t.find('['), mid = t.find("]--[");
            if (open == std::string::npos) continue;
            if (const auto start = parse_org_moment(t.substr(open))) {
                Clock c{*start, std::nullopt, static_cast<int>(i)};
                if (mid != std::string::npos) c.end = parse_org_moment(t.substr(mid + 3));
                out.push_back({module, c});
            }
        }
    }
    return out;
}

// Writes a session of the project: the heading of the module in Agenda/tempo.org, made when missing.
void write_project_clock(const std::string& root, const std::string& module, const std::string& line,
                         std::optional<int> replace_at = {}, const std::string& expected = {},
                         const std::vector<std::string>& more = {}) {
    const std::string path = files::safe(root, std::string(kTime));
    if (!files::exists(path)) {
        files::make_directories(files::parent(path));
        files::write_new(path, "#+TITLE: Tempo dedicado ao projeto\n#+STUDIUM_VISIBILITY: private\n");
    }
    const files::Loaded before = files::load_for_change(path);
    if (!before.ok()) throw Error(std::string(kTime) + " não pôde ser lido: " + before.reason() + ".");
    std::vector<std::string> lines = org_lines(before.bytes);
    if (replace_at) {
        const size_t at = static_cast<size_t>(*replace_at);
        if (at >= lines.size() || lines[at] != expected) throw Error(std::string(kTime) + " mudou; repita a operação.");
        lines[at] = line;
        if (!more.empty()) lines.insert(lines.begin() + static_cast<long>(at) + 1, more.begin(), more.end());
    } else {
        size_t heading = lines.size();
        for (size_t i = 0; i < lines.size(); ++i)
            if (text::starts_with(lines[i], "* ") && text::trim(lines[i].substr(2)) == module) heading = i;
        if (heading == lines.size()) {
            while (!lines.empty() && lines.back().empty()) lines.pop_back();
            lines.push_back("* " + module);
            heading = lines.size() - 1;
        }
        std::vector<std::string> added = {line};
        added.insert(added.end(), more.begin(), more.end());
        log_lines(lines, heading, added);
    }
    if (lines.empty() || !lines.back().empty()) lines.emplace_back();
    files::replace(path, text::join(lines, "\n"), before);
}

}  // namespace

std::vector<Session> sessions(const Workspace& w, const std::string& project) {
    std::vector<Session> out;
    const std::string root = w.project_path(project);
    Agenda agenda(root);
    agenda.load();
    for (const Entry& e : agenda.entries())
        for (const Clock& c : e.clocks) out.push_back({e.id, e.title, module_of(e), c.start, c.end});
    for (const ProjectClock& p : project_clocks(root))
        out.push_back({"", p.module, p.module, p.clock.start, p.clock.end});
    // The newest first.
    std::sort(out.begin(), out.end(), [](const Session& a, const Session& b) { return between(a.start, b.start) < 0; });
    return out;
}

// ---------------------------------------------------------------- the critical path

Path critical_path(const Agenda& agenda, bool working) {
    Path p;
    std::map<std::string, size_t> index;
    for (const Entry& e : agenda.entries()) {
        if (e.kind == EntryKind::Note || e.kind == EntryKind::Event || e.kind == EntryKind::Meeting) continue;
        const Span s = planned(e);
        const bool point = e.kind == EntryKind::Milestone || e.kind == EntryKind::Delivery;
        if (!point && !s.days && depends_on(e).empty()) continue;  // a loose task is not part of the network
        if (!point && !s.days) {
            p.incomplete.push_back(e.title + ": sem duração (:DURACAO: ou :INICIO:)");
            continue;
        }
        index[e.id] = p.nodes.size();
        p.nodes.push_back({&e, point ? 0 : s.days, {}, {}, {}, {}, 0, false});
    }
    // Predecessors that are in the network; the others are said.
    std::vector<std::vector<size_t>> before(p.nodes.size()), after(p.nodes.size());
    for (size_t i = 0; i < p.nodes.size(); ++i)
        for (const std::string& id : depends_on(*p.nodes[i].entry)) {
            const auto it = index.find(id);
            if (it == index.end()) {
                const Entry* missing = agenda.find(id);
                p.incomplete.push_back(
                    p.nodes[i].entry->title + ": depende de " +
                    (missing && missing->id == id ? missing->title + ", que não tem duração" : id + ", ausente"));
                continue;
            }
            before[i].push_back(it->second);
            after[it->second].push_back(i);
        }
    // Topological order (Kahn); what is left over is a cycle.
    std::vector<int> pending(p.nodes.size());
    std::vector<size_t> order, ready;
    for (size_t i = 0; i < p.nodes.size(); ++i)
        if (!(pending[i] = static_cast<int>(before[i].size()))) ready.push_back(i);
    while (!ready.empty()) {
        const size_t i = ready.back();
        ready.pop_back();
        order.push_back(i);
        for (size_t j : after[i])
            if (!--pending[j]) ready.push_back(j);
    }
    if (order.size() != p.nodes.size()) {
        for (size_t i = 0; i < p.nodes.size(); ++i)
            if (pending[i]) p.cycle.push_back(p.nodes[i].entry->id);
        return p;
    }
    // Forward: an activity begins after all it depends on end, and not before its own planned start.
    // Days are counted inclusive: an activity of 3 days that begins on Monday ends on Wednesday.
    const auto finish = [&](Date start, int days) { return days ? add_days(start, days - 1, working) : start; };
    for (size_t i : order) {
        Path::Node& n = p.nodes[i];
        const Span s = planned(*n.entry);
        Date es = s.start.value_or(n.entry->date);
        for (size_t j : before[i]) {
            const Path::Node& pred = p.nodes[j];
            const Date next = pred.duration ? add_days(pred.ef, 1, working) : pred.ef;
            es = std::max(es, next);
        }
        if (working && n.duration)
            while (es.weekday() >= 5) es = es + 1;
        n.es = es;
        n.ef = finish(es, n.duration);
    }
    Date end = p.nodes.empty() ? Date{} : p.nodes.front().ef;
    for (const Path::Node& n : p.nodes) end = std::max(end, n.ef);
    for (auto it = order.rbegin(); it != order.rend(); ++it) {
        Path::Node& n = p.nodes[*it];
        Date lf = end;
        for (size_t j : after[*it]) {
            const Path::Node& succ = p.nodes[j];
            lf = std::min(lf, n.duration ? add_days(succ.ls, -1, working) : succ.ls);
        }
        n.lf = lf;
        n.ls = n.duration ? add_days(lf, -(n.duration - 1), working) : lf;
        int slack = 0;
        for (Date d = n.es; d < n.ls; d = d + 1)
            if (!working || d.weekday() < 5) ++slack;
        n.slack = slack;
        n.critical = slack == 0;
    }
    // The critical routes: from a critical start with no critical predecessor, along critical successors.
    const std::function<void(size_t, std::vector<std::string>&)> walk = [&](size_t i, std::vector<std::string>& route) {
        route.push_back(p.nodes[i].entry->id);
        bool further = false;
        for (size_t j : after[i])
            if (p.nodes[j].critical) {
                further = true;
                walk(j, route);
            }
        if (!further && p.routes.size() < 20) p.routes.push_back(route);
        route.pop_back();
    };
    for (size_t i = 0; i < p.nodes.size(); ++i) {
        if (!p.nodes[i].critical) continue;
        const bool first =
            std::none_of(before[i].begin(), before[i].end(), [&](size_t j) { return p.nodes[j].critical; });
        std::vector<std::string> route;
        if (first) walk(i, route);
    }
    return p;
}

// ---------------------------------------------------------------- the schedule and the week

std::vector<Row> schedule(const Agenda& agenda, Date today) {
    std::vector<Row> out;
    for (const Entry& e : agenda.entries()) {
        if (e.kind == EntryKind::Note || e.kind == EntryKind::Event || e.kind == EntryKind::Meeting) continue;
        Row r;
        r.entry = &e;
        r.plan = planned(e);
        // Without a planned start, an activity is shown on its day; the critical path still asks for a duration.
        if (!r.plan.start) {
            r.plan.start = e.date;
            r.plan.days = 1;
        }
        r.base = baseline(e);
        r.done = actual(e, today);
        r.milestone = e.kind == EntryKind::Milestone || e.kind == EntryKind::Delivery;
        r.blocked = blocking(agenda, e);
        if (r.blocked == "livre") r.blocked.clear();
        r.state = e.done          ? "concluída"
                  : e.late(today) ? "atrasada"
                  : r.milestone   ? "marco"
                  : r.done.start  ? "em curso"
                                  : "planejada";
        out.push_back(std::move(r));
    }
    const Path p = critical_path(agenda, false);
    if (p.cycle.empty())
        for (Row& r : out)
            for (const Path::Node& n : p.nodes)
                if (n.entry == r.entry) r.critical = n.critical;
    return out;
}

std::vector<WeekItem> week(const Workspace& w, const std::string& project, const Agenda& agenda, Date monday) {
    std::vector<WeekItem> out;
    const Date sunday = monday + 6, today = Moment::now().date;
    std::vector<Entry> all = agenda.entries();
    for (Entry& e : agenda.occurrences(monday - 1, sunday)) all.push_back(std::move(e));
    const auto item = [&](const char* group, const Entry& e) {
        WeekItem i;
        i.group = group;
        i.when = e.date.br_short() + (e.time ? " " + format_time(*e.time) : "");
        i.title = e.title + (e.repeat.empty() ? "" : " (série)");
        i.id = e.id;
        i.done = e.done;
        i.late = e.late(today);
        i.state = e.done                                                           ? "concluída"
                  : i.late                                                         ? "atrasada"
                  : !blocking(agenda, e).empty() && blocking(agenda, e) != "livre" ? blocking(agenda, e)
                                                                                   : "aberta";
        if (e.kind == EntryKind::Meeting || e.kind == EntryKind::Event) i.state = e.done ? "concluída" : "marcada";
        if (e.kind == EntryKind::Note) i.state = "";
        out.push_back(std::move(i));
    };
    for (const Entry& e : all) {
        const bool in_week = e.date >= monday && e.date <= sunday;
        const bool closed_in_week = e.closed && *e.closed >= monday && *e.closed <= sunday;
        if (!e.done && e.priority == 1 && (in_week || e.date < monday)) item("Prioridades", e);
        if (!in_week && !(e.late(today) && e.date < monday) && !closed_in_week) continue;
        if (e.late(today) && e.date < monday) {
            item("Atrasadas", e);
            continue;
        }
        if (!in_week && closed_in_week) {
            item("Concluídas na semana", e);
            continue;
        }
        if (const std::string b = blocking(agenda, e);
            text::starts_with(b, "bloqueada") || text::starts_with(b, "dependência")) {
            item("Bloqueios", e);
            continue;
        }
        switch (e.kind) {
            case EntryKind::Meeting:
            case EntryKind::Event: item("Reuniões e eventos", e); break;
            case EntryKind::Delivery:
            case EntryKind::Milestone: item("Entregas e marcos", e); break;
            case EntryKind::Note: item("Notas do dia", e); break;
            default: item("Tarefas", e);
        }
    }
    // The reviews of the Memoria that fall in the week, day by day: how many, not how well.
    try {
        const memoria::Deck deck = memoria::load(w.project_path(project));
        std::map<int, int> per_day;
        for (const memoria::Card& card : deck.cards) {
            const memoria::State& s = deck.state(card.id);
            if (s.suspended || s.removed || !s.due) continue;
            const Date d = std::max(*s.due, today);
            if (d >= monday && d <= sunday) ++per_day[d.days];
        }
        for (const auto& [day, count] : per_day) {
            const Date d{day};
            out.push_back({"Revisões da Memoria", d.br_short(), text::count(count, "cartão", "cartões"), "",
                           "a revisar", false, false});
        }
    } catch (const Error&) {}
    return out;
}

// ---------------------------------------------------------------- commands

std::vector<Command> planning_commands();

namespace {

// Writes the baseline of an entry the first time it is replanned: the dates as first planned stay (AGE-006).
std::vector<std::pair<std::string, std::string>> keep_baseline(const Entry& e) {
    std::vector<std::pair<std::string, std::string>> out;
    if (e.prop("BASE_DATA").empty()) out.emplace_back("BASE_DATA", e.date.iso());
    if (e.prop("BASE_INICIO").empty() && planned(e).start && e.kind != EntryKind::Milestone &&
        e.kind != EntryKind::Delivery)
        out.emplace_back("BASE_INICIO", planned(e).start->iso());
    return out;
}

std::string now_stamp() {
    const Moment now = Moment::now();
    return org_stamp(now.date, now.minutes, '[');
}

std::vector<std::string> touched(const Context& c, const Entry& e, const std::string& event) {
    std::vector<std::string> out = notae::agenda_event(c.workspace.project_path(c.project), e, event);
    out.push_back(e.path);
    return out;
}

Result cmd_series(Context& c, const Arguments& a) {
    c.project = c.need_project();
    const Agenda agenda = open(c);
    const Entry& e = need(agenda, a.word(0));
    if (e.repeat.empty()) throw Error(e.title + " não é uma série. Para repetir: agenda nova … --repete semanal.");
    const Date today = Moment::now().date;
    const Date from = a.has("de") ? need_date(a.get("de"), today) : std::min(e.date, today);
    const Date until = a.has("ate") ? need_date(a.get("ate"), today) : from + 90;
    if (until - from > 800) throw UsageError("Até 800 dias de cada vez.");
    Result r;
    r.heads = {"Data", "Dia", "Situação"};
    r.json = Json::array();
    const std::set<std::string> skipped = [&] {
        std::set<std::string> out;
        for (const std::string& d : text::split(e.prop("EXCECOES"), ' '))
            if (!d.empty()) out.insert(d);
        return out;
    }();
    std::vector<Date> dates;
    if (e.date >= from && e.date <= until) dates.push_back(e.date);
    for (const Date d : series_dates(e, e.date, until, 400))
        if (d >= from) dates.push_back(d);
    for (const std::string& iso : skipped)
        if (const auto d = Date::parse(iso, today); d && *d >= from && *d <= until) dates.push_back(*d);
    std::sort(dates.begin(), dates.end());
    for (const Date d : dates) {
        const std::string state = skipped.count(d.iso()) ? "exceção: não acontece"
                                  : d == e.date          ? (e.late(today) ? "a próxima, atrasada" : "a próxima")
                                                         : "prevista";
        r.rows.push_back({d.br(), std::string(weekday_short(d.weekday())), state});
        r.json.push(Json::object().set("data", d.iso()).set("situacao", state));
    }
    r.message =
        e.title + ": " + rule_label(e.repeat) +
        (e.prop("REPETE_ATE").empty() ? ", sem fim marcado" : ", até " + need_date(e.prop("REPETE_ATE"), today).br()) +
        (e.prop("LAST_REPEAT").empty() ? "." : "; a última conclusão foi " + e.prop("LAST_REPEAT") + ".");
    return r;
}

Result cmd_exception(Context& c, const Arguments& a) {
    c.project = c.need_project();
    Agenda agenda = open(c);
    const Entry e = need(agenda, a.word(0));
    if (e.repeat.empty()) throw Error(e.title + " não é uma série.");
    const Date d = need_date(a.rest(1), e.date);
    std::set<std::string> skipped;
    for (const std::string& w : text::split(e.prop("EXCECOES"), ' '))
        if (!w.empty()) skipped.insert(w);
    if (a.has("remove")) {
        if (!skipped.erase(d.iso())) throw Error(d.br() + " não é uma exceção de " + e.title + ".");
    } else {
        if (d < e.date && !skipped.count(d.iso()))
            throw Error(d.br() + " já passou nesta série: a próxima é " + e.date.br() + ".");
        if (d == e.date) {
            // The next occurrence itself does not happen: the series goes to the one after, as Org would.
            const auto next = next_of_series(e, e.date);
            if (!next)
                throw Error("É a última ocorrência; para encerrar a série: agenda conclui " + e.id + " --serie.");
            if (!e.written_id) {
                agenda.set_properties(e, {{"ID", e.id}});
                agenda.load();
            }
            agenda.log(need(agenda, e.id), {"- Ocorrência de " + d.br() + " não acontece " + now_stamp()});
            agenda.load();
            agenda.move(need(agenda, e.id), *next);
            record_change(c, "Agenda: " + e.title + ", sem a ocorrência de " + d.br(),
                          touched(c, e, "Agenda: sem a ocorrência de " + d.br()));
            return said(e.title + ": a de " + d.br() + " não acontece; a próxima é " + next->br() + ".", true);
        }
        const std::vector<Date> coming = series_dates(e, e.date, d, 2000);
        if (std::find(coming.begin(), coming.end(), d) == coming.end())
            throw Error(d.br() + " não é uma data desta série. agenda serie " + e.id + " mostra as próximas.");
        skipped.insert(d.iso());
    }
    agenda.set_properties(e, {{"EXCECOES", text::join(std::vector<std::string>(skipped.begin(), skipped.end()), " ")}});
    record_change(c, "Agenda: exceções de " + e.title, {e.path});
    return said(a.has("remove") ? e.title + ": " + d.br() + " volta a acontecer."
                                : e.title + ": " + d.br() + " não acontece.",
                true);
}

Result cmd_depends(Context& c, const Arguments& a) {
    c.project = c.need_project();
    Agenda agenda = open(c);
    const Entry e = need(agenda, a.word(0));
    if (a.word(1).empty()) throw UsageError("Uso: agenda depende <atividade> <da qual depende> [--motivo …]");
    std::vector<std::string> on = depends_on(e);
    if (a.has("remove")) {
        const auto it = std::find(on.begin(), on.end(), a.word(1));
        if (it == on.end()) throw Error(e.title + " não depende de " + a.word(1) + ".");
        on.erase(it);
        agenda.set_properties(
            e, {{"BLOCKER", text::join(on, " ")}, {"BLOQUEIO_MOTIVO", on.empty() ? "" : e.prop("BLOQUEIO_MOTIVO")}});
        record_change(c, "Agenda: " + e.title + " não depende mais de " + a.word(1), {e.path});
        return said(e.title + " não depende mais de " + a.word(1) + ".", true);
    }
    const Entry p = need(agenda, a.word(1));
    if (!p.occurrence_of.empty() || !e.occurrence_of.empty())
        throw Error("Uma dependência liga entradas, não ocorrências de uma série.");
    if (p.kind == EntryKind::Note || p.kind == EntryKind::Event)
        throw Error(p.title + " não tem conclusão: não bloqueia nada.");
    // The identity must survive a change of title or date: both get an :ID: when they have none.
    std::string pid = p.id, eid = e.id;
    if (!p.written_id) {
        agenda.set_properties(p, {{"ID", p.id}});
        agenda.load();
    }
    const Entry again = need(agenda, eid);
    if (!again.written_id) {
        agenda.set_properties(again, {{"ID", again.id}});
        agenda.load();
    }
    if (std::find(on.begin(), on.end(), pid) != on.end()) throw Error(e.title + " já depende de " + p.title + ".");
    if (const std::vector<std::string> cycle = cycle_if(agenda, eid, pid); !cycle.empty())
        throw Error("Recusado: seria um ciclo, " + text::join(cycle, " → ") + ".");
    on.push_back(pid);
    std::vector<std::pair<std::string, std::string>> values = {{"BLOCKER", text::join(on, " ")}};
    if (a.has("motivo")) values.emplace_back("BLOQUEIO_MOTIVO", text::trim(a.get("motivo")));
    agenda.set_properties(need(agenda, eid), values);
    record_change(c, "Agenda: " + e.title + " depende de " + p.title, {e.path, p.path});
    agenda.load();
    std::string after = p.done || p.date < e.date
                            ? ""
                            : " Atenção: " + p.title + " termina em " + p.date.br() + ", depois de " + e.date.br() +
                                  "; agenda impacto " + pid + " mostra o efeito, sem mudar nada.";
    return said(e.title + " depende de " + p.title + "." + after, true);
}

Result cmd_dependencies(Context& c, const Arguments& a) {
    c.project = c.need_project();
    const Agenda agenda = open(c);
    Result r;
    r.heads = {"Atividade", "Data", "Depende de", "Data dela", "Situação", "Motivo"};
    r.json = Json::array();
    for (const Entry& e : agenda.entries()) {
        if (!a.word(0).empty() && e.id != a.word(0) &&
            std::find(depends_on(e).begin(), depends_on(e).end(), a.word(0)) == depends_on(e).end())
            continue;
        for (const std::string& id : depends_on(e)) {
            const Entry* p = agenda.find(id);
            const bool there = p && p->id == id;
            const std::string state = !there    ? "ausente"
                                      : p->done ? "concluída: livre"
                                      : e.done  ? "concluída antes"
                                                : "bloqueia";
            r.rows.push_back({e.title, e.date.br(), there ? p->title : id, there ? p->date.br() : "", state,
                              e.prop("BLOQUEIO_MOTIVO")});
            r.json.push(Json::object().set("atividade", e.id).set("depende_de", id).set("situacao", state));
        }
    }
    if (r.rows.empty()) {
        r.heads.clear();
        r.message = "Nenhuma dependência. agenda depende <atividade> <da qual depende>.";
    }
    return r;
}

// What would have to move if an activity ended on a date: the successors, through the network, never moved here.
Result cmd_impact(Context& c, const Arguments& a) {
    c.project = c.need_project();
    const Agenda agenda = open(c);
    const Entry& e = need(agenda, a.word(0));
    const Date end = a.has("data") ? need_date(a.get("data"), e.date) : e.date;
    Result r;
    r.heads = {"Atividade", "Data atual", "Começaria em", "Sugerida", "Por quê"};
    std::map<std::string, Date> ends = {{e.id, end}};
    std::vector<std::string> queue = {e.id};
    while (!queue.empty()) {
        const std::string at = queue.front();
        queue.erase(queue.begin());
        for (const Entry& s : agenda.entries()) {
            const std::vector<std::string> on = depends_on(s);
            if (std::find(on.begin(), on.end(), at) == on.end() || s.done) continue;
            const Span span = planned(s);
            const Date begins = ends[at] + 1;
            const Date start = span.start.value_or(s.date);
            if (begins <= start && ends.count(s.id)) continue;
            const Date suggested = begins > start ? s.date + (begins - start) : s.date;
            if (ends.count(s.id) && ends[s.id] >= suggested) continue;
            ends[s.id] = suggested;
            queue.push_back(s.id);
            if (suggested != s.date)
                r.rows.push_back(
                    {s.title, s.date.br(), begins.br(), suggested.br(), "depende de " + need(agenda, at).title});
        }
    }
    r.message = r.rows.empty() ? "Nada precisaria mudar."
                               : "Sugestão: nada foi alterado. agenda replaneja mostra o plano inteiro.";
    if (r.rows.empty()) r.heads.clear();
    return r;
}

Result cmd_plan(Context& c, const Arguments& a) {
    c.project = c.need_project();
    Agenda agenda = open(c);
    const Entry e = need(agenda, a.word(0));
    std::vector<std::pair<std::string, std::string>> values;
    if (a.has("inicio")) {
        const Date d = need_date(a.get("inicio"), e.date);
        if (d > e.date) throw Error("O início vem antes do fim, " + e.date.br() + ".");
        values.emplace_back("INICIO", d.iso());
    }
    if (a.has("duracao")) {
        if (!duration_days(a.get("duracao"))) throw UsageError("Duração: dias (5), semanas (2s) ou meses (1m).");
        values.emplace_back("DURACAO", text::trim(a.get("duracao")));
    }
    if (a.has("modulo")) values.emplace_back("MODULO", module_name(a.get("modulo")));
    if (values.empty()) throw UsageError("Diga --inicio, --duracao ou --modulo.");
    agenda.set_properties(e, values);
    record_change(c, "Agenda: planejamento de " + e.title, {e.path});
    agenda.load();
    const Span s = planned(need(agenda, e.id));
    return said(e.title + ": " + (s.start ? "de " + s.start->br() + " a " : "até ") + e.date.br() +
                    (s.days ? ", " + text::count(s.days, "dia", "dias") : "") + ".",
                true);
}

Result cmd_actual(Context& c, const Arguments& a) {
    c.project = c.need_project();
    Agenda agenda = open(c);
    const Entry e = need(agenda, a.word(0));
    std::vector<std::pair<std::string, std::string>> values;
    const Date today = Moment::now().date;
    if (a.has("inicio")) values.emplace_back("INICIO_REAL", need_date(a.get("inicio"), today).iso());
    if (a.has("fim")) values.emplace_back("FIM_REAL", need_date(a.get("fim"), today).iso());
    if (values.empty()) throw UsageError("Diga --inicio ou --fim, as datas em que de fato começou ou terminou.");
    agenda.set_properties(e, values);
    record_change(c, "Agenda: datas reais de " + e.title, {e.path});
    return said(e.title + ": datas reais registradas; o planejado e a linha de base não mudam.", true);
}

Result cmd_baseline(Context& c, const Arguments& a) {
    c.project = c.need_project();
    Agenda agenda = open(c);
    std::vector<Entry> chosen;
    for (const Entry& e : agenda.entries())
        if ((a.word(0).empty() || e.id == a.word(0)) && !e.done && e.kind != EntryKind::Note &&
            e.kind != EntryKind::Event && e.prop("BASE_DATA").empty())
            chosen.push_back(e);
    if (!a.word(0).empty() && chosen.empty()) throw Error("Essa entrada já tem linha de base, ou não tem conclusão.");
    Result r;
    r.heads = {"Atividade", "Base: início", "Base: fim"};
    for (const Entry& e : chosen)
        r.rows.push_back({e.title, planned(e).start ? planned(e).start->br() : "", e.date.br()});
    if (chosen.empty()) {
        r.heads.clear();
        r.message = "Todas as atividades em aberto já têm linha de base; ela nunca é reescrita.";
        return r;
    }
    if (!a.has("confirmar")) {
        r.message = text::count(static_cast<long>(chosen.size()), "atividade ganharia", "atividades ganhariam") +
                    " linha de base. Repita com --confirmar.";
        return r;
    }
    std::set<std::string> paths;
    for (const Entry& e : chosen) {
        agenda.load();
        if (const Entry* now = agenda.find(e.id)) agenda.set_properties(*now, keep_baseline(*now));
        paths.insert(e.path);
    }
    record_change(c, "Agenda: linha de base", std::vector<std::string>(paths.begin(), paths.end()));
    r.changed = true;
    r.message =
        text::count(static_cast<long>(chosen.size()), "atividade com linha de base", "atividades com linha de base") +
        ".";
    return r;
}

Result cmd_deviations(Context& c, const Arguments&) {
    c.project = c.need_project();
    const Agenda agenda = open(c);
    const Date today = Moment::now().date;
    Result r;
    r.heads = {"Atividade", "Base", "Vigente", "Real", "Desvio", "Replanejada", "Afeta"};
    r.json = Json::array();
    for (const Entry& e : agenda.entries()) {
        const Span b = baseline(e), real = actual(e, today);
        if (!b.end && !e.replans && !real.end) continue;
        std::vector<std::string> affects;
        for (const Entry& s : agenda.entries()) {
            const auto on = depends_on(s);
            if (std::find(on.begin(), on.end(), e.id) != on.end()) affects.push_back(s.title);
        }
        const Date reference = real.end.value_or(e.date);
        const std::string deviation =
            !b.end                ? ""
            : reference == *b.end ? "no prazo"
                                  : (reference > *b.end ? "+" : "") + text::count(reference - *b.end, "dia", "dias");
        r.rows.push_back({e.title, b.end ? b.end->br() : "", e.date.br(),
                          real.end ? real.end->br()
                          : e.done ? "concluída"
                                   : "",
                          deviation, e.replans ? text::count(e.replans, "vez", "vezes") : "",
                          text::join(affects, ", ")});
        r.json.push(Json::object()
                        .set("id", e.id)
                        .set("base", b.end ? b.end->iso() : "")
                        .set("vigente", e.date.iso())
                        .set("real", real.end ? real.end->iso() : "")
                        .set("desvio_dias", b.end ? reference - *b.end : 0)
                        .set("replanejamentos", e.replans));
    }
    if (r.rows.empty()) {
        r.heads.clear();
        r.message = "Sem linha de base nem replanejamentos ainda: agenda base registra a de agora.";
    } else
        r.message =
            "O desvio compara a base com a data real, ou com a vigente enquanto não termina; nada é estimado pelo tempo decorrido.";
    return r;
}

Result cmd_schedule(Context& c, const Arguments& a) {
    c.project = c.need_project();
    const Agenda agenda = open(c);
    const Date today = Moment::now().date;
    const Date from = a.has("de") ? need_date(a.get("de"), today) : Date{0};
    const Date until = a.has("ate") ? need_date(a.get("ate"), today) : Date{1 << 30};
    Result r;
    r.heads = {"Atividade", "Início", "Fim", "Dias", "Real", "Situação", "Crítica", "Bloqueio"};
    r.json = Json::array();
    for (const Row& x : schedule(agenda, today)) {
        if (x.entry->date < from || x.plan.start.value_or(x.entry->date) > until) continue;
        const std::string real =
            x.done.start ? x.done.start->br_short() + "–" + (x.done.end ? x.done.end->br_short() : std::string("…"))
                         : "";
        r.rows.push_back({x.entry->title, x.plan.start ? x.plan.start->br() : "", x.entry->date.br(),
                          x.plan.days ? std::to_string(x.plan.days) : "", real, x.state, x.critical ? "sim" : "",
                          x.blocked});
        r.json.push(Json::object()
                        .set("id", x.entry->id)
                        .set("inicio", x.plan.start ? x.plan.start->iso() : "")
                        .set("fim", x.entry->date.iso())
                        .set("dias", x.plan.days)
                        .set("situacao", x.state)
                        .set("critica", x.critical));
    }
    r.open = c.project + "/cronograma";
    return r;
}

Result cmd_path(Context& c, const Arguments& a) {
    c.project = c.need_project();
    const Agenda agenda = open(c);
    const Path p = critical_path(agenda, a.has("uteis"));
    if (!p.cycle.empty())
        throw Error("Sem caminho crítico: as dependências formam um ciclo entre " + text::join(p.cycle, ", ") + ".");
    Result r;
    r.heads = {"Atividade", "Dias", "Cedo: início", "Cedo: fim", "Tarde: início", "Tarde: fim", "Folga", "Crítica"};
    r.json = Json::array();
    for (const Path::Node& n : p.nodes) {
        r.rows.push_back({n.entry->title, std::to_string(n.duration), n.es.br(), n.ef.br(), n.ls.br(), n.lf.br(),
                          std::to_string(n.slack), n.critical ? "sim" : ""});
        r.json.push(Json::object()
                        .set("id", n.entry->id)
                        .set("duracao", n.duration)
                        .set("inicio_cedo", n.es.iso())
                        .set("fim_cedo", n.ef.iso())
                        .set("inicio_tarde", n.ls.iso())
                        .set("fim_tarde", n.lf.iso())
                        .set("folga", n.slack)
                        .set("critica", n.critical));
    }
    std::vector<std::string> routes;
    for (const auto& route : p.routes) routes.push_back(text::join(route, " → "));
    r.message = (p.nodes.empty() ? std::string("Nenhuma atividade com duração e dependências.")
                                 : text::count(static_cast<long>(p.routes.size()), "rota crítica", "rotas críticas") +
                                       ": " + text::join(routes, "; ") + ".") +
                (p.incomplete.empty() ? "" : " Fora do cálculo: " + text::join(p.incomplete, "; ") + ".") + " Dias " +
                (a.has("uteis") ? "úteis, de segunda a sexta, sem feriados" : "corridos") +
                "; as durações são estimativas.";
    return r;
}

Result cmd_replan(Context& c, const Arguments& a) {
    c.project = c.need_project();
    const Agenda agenda = open(c);
    const Path p = critical_path(agenda, a.has("uteis"));
    if (!p.cycle.empty())
        throw Error("Sem replanejamento: as dependências formam um ciclo entre " + text::join(p.cycle, ", ") + ".");
    struct Move {
        const Entry* entry;
        Date to;
    };
    std::vector<Move> moves;
    Result r;
    r.heads = {"Atividade", "Data atual", "Sugerida", "Por quê"};
    for (const Path::Node& n : p.nodes) {
        if (n.entry->done || n.ef <= n.entry->date) continue;
        moves.push_back({n.entry, n.ef});
        r.rows.push_back({n.entry->title, n.entry->date.br(), n.ef.br(), "o que vem antes termina depois do previsto"});
    }
    if (moves.empty()) {
        r.message = "As datas cabem nas dependências: nada a replanejar.";
        r.heads.clear();
        return r;
    }
    if (!a.has("confirmar")) {
        r.message = "Prévia: nada foi gravado. Para aceitar: agenda replaneja --confirmar --motivo \"…\".";
        return r;
    }
    const std::string reason = text::trim(a.get("motivo"));
    if (reason.empty() || text::has_control(reason)) throw UsageError("Replanejar pede --motivo, numa linha.");
    // Every file changed in one operation: all the moves, or none.
    const std::string root = c.workspace.project_path(c.project);
    std::map<std::string, std::vector<const Move*>> by_file;
    for (const Move& m : moves) by_file[m.entry->path].push_back(&m);
    Transaction t("Agenda: replanejamento pelo caminho crítico", c.project);
    std::vector<std::string> paths;
    for (auto& [path, list] : by_file) {
        const std::string full = files::safe(root, path);
        files::Loaded before = files::load_for_change(full);
        if (!before.ok()) throw Error(path + " não pôde ser lido: " + before.reason() + ".");
        std::vector<std::string> lines = org_lines(before.bytes);
        // From the bottom up, so that the lines above keep their places.
        std::sort(list.begin(), list.end(),
                  [](const Move* x, const Move* y) { return x->entry->line > y->entry->line; });
        for (const Move* m : list) {
            const size_t head = static_cast<size_t>(m->entry->line), stamp = static_cast<size_t>(m->entry->stamp_line);
            if (head >= lines.size() || lines[head] != m->entry->heading || stamp >= lines.size() ||
                !restamp(lines[stamp], m->to))
                throw Error("A agenda mudou fora do Studium. Atualize e repita.");
            log_lines(lines, head,
                      {"- Replanejado de " + m->entry->date.br() + " para " + m->to.br() + " " + now_stamp() +
                       ", pelo caminho crítico: " + reason});
            set_property_lines(lines, head, keep_baseline(*m->entry));
        }
        t.write(full, text::join(lines, "\n"), before);
        paths.push_back(path);
    }
    t.commit();
    record_change(c,
                  "Agenda: replanejamento pelo caminho crítico, " +
                      text::count(static_cast<long>(moves.size()), "atividade", "atividades"),
                  paths);
    r.changed = true;
    r.message = text::count(static_cast<long>(moves.size()), "atividade replanejada", "atividades replanejadas") +
                "; a linha de base de cada uma ficou como era.";
    return r;
}

Result cmd_week(Context& c, const Arguments& a) {
    c.project = c.need_project();
    const Agenda agenda = open(c);
    const Date day = a.has("data") ? need_date(a.get("data"), Moment::now().date) : Moment::now().date;
    const Date monday = day - day.weekday();
    Result r;
    r.heads = {"Grupo", "Quando", "Assunto", "Situação"};
    r.json = Json::array();
    int planned_count = 0, done = 0;
    for (const WeekItem& i : week(c.workspace, c.project, agenda, monday)) {
        r.rows.push_back({i.group, i.when, i.title, i.state});
        r.json.push(Json::object()
                        .set("grupo", i.group)
                        .set("quando", i.when)
                        .set("assunto", i.title)
                        .set("situacao", i.state));
        if (i.group == "Tarefas" || i.group == "Entregas e marcos" || i.group == "Bloqueios")
            ++planned_count, done += i.done;
        if (i.group == "Concluídas na semana") ++done;
    }
    r.message = "Semana de " + monday.br() + " a " + (monday + 6).br() + ": " + std::to_string(done) + " de " +
                std::to_string(planned_count) +
                " atividades previstas concluídas. A contagem é só isso: não mede produtividade.";
    r.open = c.project + "/semana";
    return r;
}

// ---- sessions of work

struct Target {
    const Entry* entry = nullptr;
    std::string module;  // when the session is of the project
};

Target target_of(const Agenda& agenda, const Arguments& a, size_t word = 0) {
    if (a.has("modulo")) return {nullptr, module_name(a.get("modulo"))};
    if (a.word(word).empty()) return {nullptr, "Agenda"};
    const Entry& e = need(agenda, a.word(word));
    if (!e.occurrence_of.empty()) throw Error("O tempo de uma série vai para a série: use " + e.occurrence_of + ".");
    return {&e, ""};
}

std::optional<Session> open_session(const Workspace& w, const std::string& project) {
    for (const Session& s : sessions(w, project))
        if (!s.end) return s;
    return std::nullopt;
}

void close_session(Context& c, const Session& s, Moment end) {
    const std::string root = c.workspace.project_path(c.project);
    if (between(s.start, end) < 0) throw Error("O fim vem antes do início, " + moment_text(s.start) + ".");
    if (between(s.start, end) > 7 * 1440) throw Error("Uma sessão de mais de uma semana: diga o fim real com --em.");
    if (s.entry.empty()) {
        for (const ProjectClock& p : project_clocks(root))
            if (!p.clock.end && p.module == s.module && between(p.clock.start, s.start) == 0) {
                const files::Loaded l = files::load(files::join(root, std::string(kTime)));
                const std::vector<std::string> lines = org_lines(l.bytes);
                write_project_clock(root, s.module,
                                    std::string(lines[static_cast<size_t>(p.clock.line)].substr(
                                        0, lines[static_cast<size_t>(p.clock.line)].find("CLOCK:"))) +
                                        clock_line(s.start, end),
                                    p.clock.line, lines[static_cast<size_t>(p.clock.line)]);
                record_change(c, "Agenda: sessão de " + s.module + " encerrada", {std::string(kTime)});
                return;
            }
        throw Error("A sessão aberta mudou; repita a operação.");
    }
    Agenda agenda(root);
    agenda.load();
    const Entry& e = need(agenda, s.entry);
    for (const Clock& k : e.clocks)
        if (!k.end && between(k.start, s.start) == 0) {
            const files::Loaded l = files::load(files::join(root, e.path));
            const std::vector<std::string> lines = org_lines(l.bytes);
            const std::string before = lines.at(static_cast<size_t>(k.line));
            agenda.replace_line(e, k.line, before, before.substr(0, before.find("CLOCK:")) + clock_line(s.start, end));
            record_change(c, "Agenda: sessão de " + e.title + " encerrada", {e.path});
            return;
        }
    throw Error("A sessão aberta mudou; repita a operação.");
}

void write_session(Context& c, const Target& t, Moment start, std::optional<Moment> end, const std::string& about) {
    const std::string root = c.workspace.project_path(c.project);
    std::vector<std::string> more;
    if (!about.empty()) {
        if (text::has_control(about) || about.size() > 300) throw Error("Descrição: uma linha, até 300 caracteres.");
        more.push_back("- Sobre a sessão de " + org_stamp(start.date, start.minutes, '[') + ": " + about);
    }
    if (t.entry) {
        Agenda agenda(root);
        agenda.load();
        std::vector<std::string> lines = {clock_line(start, end)};
        lines.insert(lines.end(), more.begin(), more.end());
        agenda.log(need(agenda, t.entry->id), lines);
        record_change(c, "Agenda: sessão em " + t.entry->title, {t.entry->path});
    } else {
        write_project_clock(root, t.module, clock_line(start, end), {}, {}, more);
        record_change(c, "Agenda: sessão em " + t.module, {std::string(kTime)});
    }
}

Result cmd_time_start(Context& c, const Arguments& a) {
    c.project = c.need_project();
    const Agenda agenda = open(c);
    if (const auto s = open_session(c.workspace, c.project))
        throw Error("Já há uma sessão aberta, em " + s->title + ", desde " + moment_text(s->start) +
                    ". Encerre-a com agenda tempo encerra.");
    const Target t = target_of(agenda, a);
    const Moment now = Moment::now();
    write_session(c, t, now, std::nullopt, text::trim(a.get("descricao")));
    return said("Sessão aberta em " + (t.entry ? t.entry->title : t.module) + ", às " + format_time(now.minutes) +
                    ". agenda tempo encerra a fecha.",
                true);
}

Result cmd_time_stop(Context& c, const Arguments& a, bool pause) {
    c.project = c.need_project();
    const auto s = open_session(c.workspace, c.project);
    if (!s) throw Error("Nenhuma sessão aberta.");
    const Moment end = a.has("em") ? need_moment(a.get("em"), Moment::now()) : Moment::now();
    close_session(c, *s, end);
    const int minutes = between(s->start, end);
    return said((pause ? "Pausa em " : "Sessão encerrada em ") + s->title + ": " + hours(minutes) +
                    (pause ? ". agenda tempo retoma continua." : "."),
                true);
}

Result cmd_time_resume(Context& c, const Arguments&) {
    c.project = c.need_project();
    if (const auto s = open_session(c.workspace, c.project))
        throw Error("Já há uma sessão aberta, em " + s->title + ".");
    const std::vector<Session> all = sessions(c.workspace, c.project);
    if (all.empty()) throw Error("Nenhuma sessão para retomar.");
    const Session& last = all.front();
    const Agenda agenda = open(c);
    Target t{nullptr, last.module};
    if (!last.entry.empty()) t = {&need(agenda, last.entry), ""};
    const Moment now = Moment::now();
    write_session(c, t, now, std::nullopt, "");
    return said("Retomada em " + last.title + ", às " + format_time(now.minutes) + ".", true);
}

Result cmd_time_add(Context& c, const Arguments& a) {
    c.project = c.need_project();
    const Agenda agenda = open(c);
    const Target t = target_of(agenda, a);
    const Moment now = Moment::now();
    const Moment start = need_moment(a.get("de"), now),
                 end = need_moment(a.get("ate"), Moment{start.date, start.minutes});
    if (between(start, end) <= 0) throw Error("O fim vem depois do início.");
    if (between(start, end) > 7 * 1440)
        throw Error("Uma sessão de mais de uma semana não é aceita; lance os dias em separado.");
    write_session(c, t, start, end, text::trim(a.get("descricao")));
    return said("Sessão lançada em " + (t.entry ? t.entry->title : t.module) + ": " + moment_text(start) + " a " +
                    moment_text(end) + ", " + hours(between(start, end)) + ".",
                true);
}

std::vector<Session> sessions_of(const Context& c, const Target& t) {
    std::vector<Session> out;
    for (const Session& s : sessions(c.workspace, c.project))
        if (t.entry ? s.entry == t.entry->id : s.entry.empty() && s.module == t.module) out.push_back(s);
    std::reverse(out.begin(), out.end());  // the oldest is 1
    return out;
}

Result cmd_time_list(Context& c, const Arguments& a) {
    c.project = c.need_project();
    const Agenda agenda = open(c);
    Result r;
    r.heads = {"Nº", "Início", "Fim", "Duração"};
    int n = 0;
    if (a.word(0).empty() && !a.has("modulo")) {
        r.heads = {"Atividade", "Início", "Fim", "Duração"};
        for (const Session& s : sessions(c.workspace, c.project))
            r.rows.push_back({s.title, moment_text(s.start), s.end ? moment_text(*s.end) : "aberta",
                              s.end ? hours(s.minutes()) : ""});
        return r;
    }
    for (const Session& s : sessions_of(c, target_of(agenda, a)))
        r.rows.push_back({std::to_string(++n), moment_text(s.start), s.end ? moment_text(*s.end) : "aberta",
                          s.end ? hours(s.minutes()) : ""});
    return r;
}

Result cmd_time_fix(Context& c, const Arguments& a) {
    c.project = c.need_project();
    const std::string root = c.workspace.project_path(c.project);
    Agenda agenda = open(c);
    const bool project_level = a.has("modulo");
    const Target t = target_of(agenda, a, 0);
    const std::string number = project_level ? a.word(0) : a.word(1);
    if (number.empty() || number.find_first_not_of("0123456789") != std::string::npos || number.size() > 5)
        throw UsageError("Diga o número da sessão, de agenda tempo lista.");
    const std::vector<Session> list = sessions_of(c, t);
    const size_t n = static_cast<size_t>(std::stoi(number));
    if (n < 1 || n > list.size()) throw Error("Não há a sessão " + number + ".");
    const Session& s = list[n - 1];
    const std::string reason = text::trim(a.get("motivo"));
    if (reason.empty() || text::has_control(reason)) throw UsageError("Corrigir uma sessão pede --motivo, numa linha.");
    const Moment start = a.has("de") ? need_moment(a.get("de"), s.start) : s.start;
    const Moment end = a.has("ate") ? need_moment(a.get("ate"), s.end.value_or(start)) : s.end.value_or(Moment::now());
    if (between(start, end) <= 0) throw Error("O fim vem depois do início.");
    const std::string audit = "- Sessão corrigida " +
                              [&] {
                                  const Moment now = Moment::now();
                                  return org_stamp(now.date, now.minutes, '[');
                              }() +
                              ": era " + moment_text(s.start) + " a " +
                              (s.end ? moment_text(*s.end) : std::string("aberta")) + "; " + reason;
    if (t.entry) {
        const Entry& e = need(agenda, t.entry->id);
        for (const Clock& k : e.clocks)
            if (between(k.start, s.start) == 0 && (k.end.has_value() == s.end.has_value())) {
                const std::vector<std::string> lines = org_lines(files::load(files::join(root, e.path)).bytes);
                const std::string before = lines.at(static_cast<size_t>(k.line));
                agenda.replace_line(e, k.line, before,
                                    before.substr(0, before.find("CLOCK:")) + clock_line(start, end));
                agenda.load();
                agenda.log(need(agenda, e.id), {audit});
                record_change(c, "Agenda: sessão corrigida em " + e.title, {e.path});
                return said("Sessão " + number + " de " + e.title + " corrigida; o registro diz como era.", true);
            }
    } else
        for (const ProjectClock& p : project_clocks(root))
            if (p.module == t.module && between(p.clock.start, s.start) == 0) {
                const std::vector<std::string> lines =
                    org_lines(files::load(files::join(root, std::string(kTime))).bytes);
                const std::string before = lines.at(static_cast<size_t>(p.clock.line));
                write_project_clock(root, t.module, before.substr(0, before.find("CLOCK:")) + clock_line(start, end),
                                    p.clock.line, before, {audit});
                record_change(c, "Agenda: sessão corrigida em " + t.module, {std::string(kTime)});
                return said("Sessão " + number + " de " + t.module + " corrigida; o registro diz como era.", true);
            }
    throw Error("A sessão mudou; repita a operação.");
}

Result cmd_time_report(Context& c, const Arguments& a) {
    c.project = c.need_project();
    const Date today = Moment::now().date;
    const Date from = a.has("de") ? need_date(a.get("de"), today) : today - today.weekday();
    const Date until = a.has("ate") ? need_date(a.get("ate"), today) : from + 6;
    const std::string by = text::plain(a.get("por", "atividade"));
    if (by != "atividade" && by != "modulo" && by != "dia" && by != "semana" && by != "projeto")
        throw UsageError("Agrupar --por atividade, modulo, dia, semana ou projeto.");
    std::map<std::string, int> totals;
    std::vector<Session> closed;
    std::string open_note;
    for (const Session& s : sessions(c.workspace, c.project)) {
        if (!s.end) {
            open_note = " Aberta, fora da soma até ser encerrada: " + s.title + ", desde " + moment_text(s.start) + ".";
            continue;
        }
        closed.push_back(s);
        // Split at midnight: each day gets its own minutes.
        Moment at = s.start;
        while (between(at, *s.end) > 0) {
            const Moment midnight{at.date + 1, 0};
            const Moment stop = between(midnight, *s.end) > 0 ? midnight : *s.end;
            if (at.date >= from && at.date <= until) {
                const Date monday = at.date - at.date.weekday();
                const std::string key = by == "atividade" ? s.title
                                        : by == "modulo"  ? s.module
                                        : by == "dia"     ? at.date.br()
                                        : by == "semana"  ? "semana de " + monday.br()
                                                          : c.project;
                totals[key] += between(at, stop);
            }
            at = stop;
        }
    }
    // Two sessions over the same minutes are said, not summed away.
    std::vector<std::string> conflicts;
    std::sort(closed.begin(), closed.end(),
              [](const Session& x, const Session& y) { return between(y.start, x.start) < 0; });
    for (size_t i = 0; i + 1 < closed.size() && conflicts.size() < 5; ++i)
        if (between(closed[i + 1].start, *closed[i].end) > 0)
            conflicts.push_back(closed[i].title + " e " + closed[i + 1].title + " em " +
                                moment_text(closed[i + 1].start));
    Result r;
    r.heads = {by == "atividade" ? "Atividade"
               : by == "modulo"  ? "Módulo"
               : by == "dia"     ? "Dia"
               : by == "semana"  ? "Semana"
                                 : "Projeto",
               "Tempo"};
    r.json = Json::array();
    int all = 0;
    for (const auto& [key, minutes] : totals) {
        r.rows.push_back({key, hours(minutes)});
        r.json.push(Json::object().set("grupo", key).set("minutos", minutes));
        all += minutes;
    }
    r.message = "De " + from.br() + " a " + until.br() + ": " + hours(all) + " em sessões registradas." +
                (conflicts.empty() ? "" : " Sessões sobrepostas: " + text::join(conflicts, "; ") + ".") + open_note +
                " Só conta o que foi registrado; nada é medido do sistema.";
    if (r.rows.empty()) r.heads.clear();
    return r;
}

Result cmd_time_status(Context& c, const Arguments&) {
    c.project = c.need_project();
    if (const auto s = open_session(c.workspace, c.project)) {
        const Moment now = Moment::now();
        return said("Sessão aberta em " + s->title + ", desde " + moment_text(s->start) + " (" +
                    hours(std::max(0, between(s->start, now))) +
                    "). Se ela foi interrompida, encerre com agenda tempo encerra --em <hora em que parou>.");
    }
    return said("Nenhuma sessão aberta. agenda tempo inicia <atividade> abre uma.");
}

}  // namespace

std::vector<Command> commands() {
    std::vector<Command> all = planning_commands();
    for (Command& c : ical_commands()) all.push_back(std::move(c));
    return all;
}

std::vector<Command> planning_commands() {
    return {
        {"agenda serie",
         "agenda série;agenda ocorrencias",
         "<id>",
         "As próximas datas de uma série, com as exceções",
         {{"de", "", "<data>", "início"}, {"ate", "", "<data>", "fim; 90 dias por padrão"}},
         Scope::Everywhere,
         cmd_series,
         {.summary = true}},
        {"agenda excecao",
         "agenda exceção",
         "<id> <data>",
         "Uma data da série que não acontece",
         {{"remove", "", "", "a data volta a acontecer"}},
         Scope::Everywhere,
         cmd_exception},
        {"agenda depende",
         "",
         "<id> <da qual depende>",
         "A atividade só começa depois que a outra termina",
         {{"motivo", "", "<texto>", "por quê"}, {"remove", "", "", "desfaz"}},
         Scope::Everywhere,
         cmd_depends},
        {"agenda dependencias",
         "agenda dependências",
         "[id]",
         "As dependências entre atividades e o que bloqueia",
         {},
         Scope::Everywhere,
         cmd_dependencies},
        {"agenda impacto",
         "",
         "<id>",
         "O que precisaria mudar se a atividade terminasse noutra data; nada muda",
         {{"data", "", "<data>", "o novo fim"}},
         Scope::Everywhere,
         cmd_impact,
         {.summary = true}},
        {"agenda planeja",
         "",
         "<id>",
         "O início, a duração e o módulo planejados de uma atividade",
         {{"inicio", "", "<data>", "início planejado"},
          {"duracao", "", "<n>", "5, 2s, 1m"},
          {"modulo", "", "<módulo>", "para o tempo"}},
         Scope::Everywhere,
         cmd_plan},
        {"agenda real",
         "",
         "<id>",
         "As datas em que a atividade de fato começou ou terminou",
         {{"inicio", "", "<data>", "início real"}, {"fim", "", "<data>", "fim real"}},
         Scope::Everywhere,
         cmd_actual},
        {"agenda base",
         "agenda linha-de-base",
         "[id]",
         "Guarda a linha de base das atividades que não a têm; sem --confirmar, mostra",
         {{"confirmar", "", "", "grava"}},
         Scope::Everywhere,
         cmd_baseline,
         {.summary = true}},
        {"agenda desvios",
         "",
         "",
         "Planejado contra realizado: base, data vigente, real, desvio e replanejamentos",
         {},
         Scope::Everywhere,
         cmd_deviations,
         {.summary = true}},
        {"agenda cronograma",
         "",
         "",
         "As atividades com início, fim, duração, real, situação e bloqueio",
         {{"de", "", "<data>", "início"}, {"ate", "", "<data>", "fim"}},
         Scope::Everywhere,
         cmd_schedule},
        {"agenda caminho",
         "agenda caminho-critico",
         "",
         "O caminho crítico e a folga de cada atividade",
         {{"uteis", "", "", "dias úteis, de segunda a sexta"}},
         Scope::Everywhere,
         cmd_path,
         {.summary = true}},
        {"agenda replaneja",
         "",
         "",
         "As datas que o caminho crítico sugere; sem --confirmar, só mostra",
         {{"uteis", "", "", "dias úteis"},
          {"confirmar", "", "", "grava, numa só operação"},
          {"motivo", "", "<texto>", "obrigatório para gravar"}},
         Scope::Everywhere,
         cmd_replan,
         {.summary = true}},
        {"agenda semana",
         "",
         "",
         "A semana: prioridades, tarefas, reuniões, entregas, bloqueios, atrasos e revisões",
         {{"data", "", "<data>", "um dia da semana"}},
         Scope::Everywhere,
         cmd_week,
         {.summary = true}},
        {"agenda tempo", "", "", "A sessão de trabalho aberta, se houver", {}, Scope::Everywhere, cmd_time_status},
        {"agenda tempo inicia",
         "",
         "[id]",
         "Abre uma sessão de trabalho numa atividade ou no projeto",
         {{"modulo", "", "<módulo>", "no projeto, por módulo"}, {"descricao", "", "<texto>", "opcional"}},
         Scope::Everywhere,
         cmd_time_start},
        {"agenda tempo pausa",
         "",
         "",
         "Encerra a sessão aberta, para retomar depois",
         {{"em", "", "<hora>", "quando parou"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) { return cmd_time_stop(c, a, true); }},
        {"agenda tempo retoma",
         "",
         "",
         "Abre outra sessão onde estava a última",
         {},
         Scope::Everywhere,
         cmd_time_resume},
        {"agenda tempo encerra",
         "",
         "",
         "Encerra a sessão aberta",
         {{"em", "", "<hora>", "quando parou de fato"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) { return cmd_time_stop(c, a, false); }},
        {"agenda tempo lanca",
         "agenda tempo lança",
         "[id]",
         "Lança uma sessão já feita, com início e fim",
         {{"de", "", "<momento>", "\"22/03/2027 10:00\""},
          {"ate", "", "<momento>", "\"11:30\""},
          {"modulo", "", "<módulo>", "no projeto"},
          {"descricao", "", "<texto>", "opcional"}},
         Scope::Everywhere,
         cmd_time_add},
        {"agenda tempo lista",
         "",
         "[id]",
         "As sessões, numeradas",
         {{"modulo", "", "<módulo>", "as do projeto"}},
         Scope::Everywhere,
         cmd_time_list},
        {"agenda tempo corrige",
         "",
         "[id] <nº>",
         "Corrige o início ou o fim de uma sessão; o registro guarda como era",
         {{"de", "", "<momento>", "novo início"},
          {"ate", "", "<momento>", "novo fim"},
          {"motivo", "", "<texto>", "obrigatório"},
          {"modulo", "", "<módulo>", "uma sessão do projeto"}},
         Scope::Everywhere,
         cmd_time_fix},
        {"agenda tempo relatorio",
         "agenda tempo relatório",
         "",
         "O tempo registrado por atividade, módulo, dia ou semana",
         {{"de", "", "<data>", "início; a semana atual por padrão"},
          {"ate", "", "<data>", "fim"},
          {"por", "", "<atividade|modulo|dia|semana|projeto>", "atividade por padrão"}},
         Scope::Everywhere,
         cmd_time_report,
         {.summary = true}},
    };
}

}  // namespace studium::planejamento
