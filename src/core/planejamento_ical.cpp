// iCalendar (RFC 5545) for the agenda of a project (AGE-007): local .ics files only, never an account or a
// calendar on the network. Export writes the entries as VEVENT and VTODO with a stable UID; import shows first what
// it would do, keeps one entry per UID, and says what it could not bring. docs/modulos/AGENDA.md has the
// correspondence.
#include <algorithm>
#include "core/alteracao.hpp"
#include <ctime>
#include <map>
#include <set>

#include "base/error.hpp"
#include "base/files.hpp"
#include "base/fuso.hpp"
#include "base/sha256.hpp"
#include "base/text.hpp"
#include "core/planejamento.hpp"

namespace studium::planejamento {

namespace {

constexpr uintmax_t kLimit = 4u << 20;

std::string escaped(std::string_view v) {
    std::string out;
    for (const char c : v) {
        if (c == '\\' || c == ';' || c == ',') out += '\\';
        if (c == '\n') {
            out += "\\n";
            continue;
        }
        if (c != '\r') out += c;
    }
    return out;
}
std::string unescaped(std::string_view v) {
    std::string out;
    for (size_t i = 0; i < v.size(); ++i) {
        if (v[i] == '\\' && i + 1 < v.size()) {
            const char n = v[++i];
            out += n == 'n' || n == 'N' ? ' ' : n;
            continue;
        }
        out += v[i];
    }
    return text::printable(text::trim(out));
}
// Lines longer than 75 octets are folded, never inside a UTF-8 character.
std::string folded(const std::string& line) {
    std::string out;
    size_t at = 0, room = 75;
    while (line.size() - at > room) {
        size_t cut = at + room;
        while (cut > at && (static_cast<unsigned char>(line[cut]) & 0xC0) == 0x80) --cut;
        out += line.substr(at, cut - at) + "\r\n ";
        at = cut;
        room = 74;
    }
    return out + line.substr(at) + "\r\n";
}
std::string date_value(Date d) {
    std::string iso = d.iso();
    iso.erase(std::remove(iso.begin(), iso.end(), '-'), iso.end());
    return iso;
}
std::string time_value(Date d, int minutes) {
    char t[16];
    std::snprintf(t, sizeof t, "T%02d%02d00", minutes / 60, minutes % 60);
    return date_value(d) + t;
}

// The RRULE of a series, and what it could not say.
std::string rrule(const Entry& e, std::vector<std::string>& lost) {
    const char unit = e.repeat.back();
    const size_t at = e.repeat.rfind('+');
    const std::string count = e.repeat.substr(at + 1, e.repeat.size() - at - 2);
    std::string out = std::string("FREQ=") + (unit == 'd'   ? "DAILY"
                                              : unit == 'w' ? "WEEKLY"
                                              : unit == 'm' ? "MONTHLY"
                                                            : "YEARLY");
    if (count != "1") out += ";INTERVAL=" + count;
    // The Studium keeps the day of the anchor where the month has it and takes the last day otherwise.
    Date anchor = e.date;
    if (const std::string start = e.prop("SERIE_INICIO"); !start.empty())
        if (const auto d = Date::parse(start, e.date)) anchor = *d;
    if ((unit == 'm' || unit == 'y') && anchor.day() >= 29) {
        if (unit == 'y') out += ";BYMONTH=" + std::to_string(anchor.month());
        out += anchor.day() == 31 ? ";BYMONTHDAY=-1"
                                  : ";BYMONTHDAY=28,29" + std::string(anchor.day() == 30 ? ",30" : "") + ";BYSETPOS=-1";
    }
    if (const std::string end = e.prop("REPETE_ATE"); !end.empty())
        if (const auto d = Date::parse(end, e.date))
            out += ";UNTIL=" + (e.time ? time_value(*d, 23 * 60 + 59).substr(0, 13) + "59" : date_value(*d));
    if (e.repeat.substr(0, at + 1) != "+")
        lost.push_back(e.title + ": repetição " + rule_label(e.repeat) + " sai como repetição simples");
    return out;
}

std::string kind_category(EntryKind k) {
    switch (k) {
        case EntryKind::Delivery: return "entrega";
        case EntryKind::Milestone: return "marco";
        case EntryKind::Meeting: return "reunião";
        case EntryKind::Task: return "tarefa";
        default: return "evento";
    }
}

Result cmd_export(Context& c, const Arguments& a) {
    c.project = c.need_project();
    const Agenda agenda = [&] {
        Agenda x(c.workspace.project_path(c.project));
        x.load();
        return x;
    }();
    const std::string target = a.word(0);
    if (target.empty() || !text::ends_with(text::fold(target), ".ics"))
        throw UsageError("Uso: agenda exporta ics <arquivo.ics>");
    const Date today = Moment::now().date;
    const auto bound = [&](const char* option, Date otherwise) {
        if (!a.has(option)) return otherwise;
        if (const auto d = Date::parse(a.get(option), today)) return *d;
        throw UsageError("Data não reconhecida: " + a.get(option) + ".");
    };
    const Date from = bound("de", Date{0}), until = bound("ate", Date{1 << 30});
    std::vector<std::string> lost;
    int events = 0, todos = 0, unstable = 0, notes = 0;
    std::string out = "BEGIN:VCALENDAR\r\nVERSION:2.0\r\nPRODID:-//Studium//Agenda " + c.project +
                      "//PT-BR\r\nCALSCALE:GREGORIAN\r\n";
    // DTSTAMP is in UTC (RFC 5545, 3.8.7.2).
    const std::string stamp = [] {
        const std::time_t t = std::time(nullptr);
        std::tm utc{};
        gmtime_r(&t, &utc);
        char out[24];
        std::strftime(out, sizeof out, "%Y%m%dT%H%M%SZ", &utc);
        return std::string(out);
    }();
    for (const Entry& e : agenda.entries()) {
        if (e.date < from || e.date > until) continue;
        if (e.kind == EntryKind::Note && !a.has("notas")) {
            ++notes;
            continue;
        }
        if (!e.written_id) ++unstable;
        const bool todo = e.kind == EntryKind::Task;
        std::vector<std::string> lines = {todo ? "BEGIN:VTODO" : "BEGIN:VEVENT"};
        lines.push_back("UID:" + (e.prop("ICAL_UID").empty() ? e.id + "@studium" : e.prop("ICAL_UID")));
        lines.push_back("DTSTAMP:" + stamp);
        lines.push_back("SUMMARY:" + escaped(e.title));
        lines.push_back("CATEGORIES:" + escaped(kind_category(e.kind)));
        const std::string when = e.time ? time_value(e.date, *e.time) : date_value(e.date);
        const std::string value = e.time ? "" : ";VALUE=DATE";
        if (todo) {
            if (const Span s = planned(e); s.start && *s.start != e.date)
                lines.push_back("DTSTART;VALUE=DATE:" + date_value(*s.start));
            lines.push_back("DUE" + value + ":" + when);
            lines.push_back(std::string("STATUS:") + (e.done ? "COMPLETED" : "NEEDS-ACTION"));
            ++todos;
        } else {
            lines.push_back("DTSTART" + value + ":" + when);
            lines.push_back(e.time ? "DTEND:" +
                                         time_value(e.date + ((*e.time + 60) >= 1440 ? 1 : 0), (*e.time + 60) % 1440)
                                   : "DTEND;VALUE=DATE:" + date_value(e.date + 1));
            ++events;
        }
        if (!e.repeat.empty()) {
            lines.push_back("RRULE:" + rrule(e, lost));
            for (const std::string& d : text::split(e.prop("EXCECOES"), ' '))
                if (const auto x = Date::parse(d, e.date))
                    lines.push_back("EXDATE" + value + ":" + (e.time ? time_value(*x, *e.time) : date_value(*x)));
        }
        // What the person wrote under the entry is theirs: it goes only when asked.
        if (a.has("notas") && !e.note.empty()) lines.push_back("DESCRIPTION:" + escaped(e.note));
        if (!depends_on(e).empty()) lost.push_back(e.title + ": dependências não têm lugar no iCalendar");
        lines.push_back(todo ? "END:VTODO" : "END:VEVENT");
        for (const std::string& l : lines) out += folded(l);
    }
    out += "END:VCALENDAR\r\n";
    Result r;
    r.message =
        std::to_string(events) + " eventos e " + std::to_string(todos) + " tarefas" +
        (notes ? "; " + text::count(notes, "nota do dia fica de fora", "notas do dia ficam de fora") + " sem --notas"
               : "") +
        (unstable ? "; " + text::count(unstable, "entrada não tem", "entradas não têm") +
                        " :ID: e sai com um UID que muda se o título ou a data mudarem"
                  : "") +
        (lost.empty() ? "" : ". Não vai: " + text::join(lost, "; ")) + ". Horários sem fuso, na hora local.";
    if (!a.has("confirmar")) {
        r.message = "Prévia: " + r.message + " Repita com --confirmar para gravar " + target + ".";
        return r;
    }
    const std::string path = files::absolute(target);
    if (files::exists(path) && !a.has("substitui")) throw Error(target + " já existe; --substitui grava por cima.");
    files::write_atomic(path, out);
    r.message = "Gravado " + target + ": " + r.message;
    return r;
}

// ---- reading

struct Property {
    std::string name, value;
    std::map<std::string, std::string> params;
};
struct Component {
    std::string kind;
    std::vector<Property> props;
    std::vector<std::string> inner;  // VALARM and the like
    const Property* get(std::string_view name) const {
        for (const Property& p : props)
            if (p.name == name) return &p;
        return nullptr;
    }
};

std::vector<Component> parse(std::string_view data) {
    std::vector<std::string> lines;
    for (const std::string& raw : text::split(data, '\n')) {
        std::string l = raw;
        if (!l.empty() && l.back() == '\r') l.pop_back();
        if (!l.empty() && (l[0] == ' ' || l[0] == '\t') && !lines.empty())
            lines.back() += l.substr(1);
        else
            lines.push_back(l);
    }
    if (lines.empty() || text::upper(text::trim(lines.front())) != "BEGIN:VCALENDAR")
        throw Error("Não é um arquivo iCalendar: falta BEGIN:VCALENDAR.");
    std::vector<Component> out;
    std::vector<std::string> stack;
    for (const std::string& l : lines) {
        if (l.empty()) continue;
        const size_t colon = l.find(':');
        if (colon == std::string::npos) continue;
        Property p;
        const std::string head = l.substr(0, colon);
        p.value = l.substr(colon + 1);
        const std::vector<std::string> parts = text::split(head, ';');
        p.name = text::upper(parts.front());
        for (size_t i = 1; i < parts.size(); ++i) {
            const size_t eq = parts[i].find('=');
            if (eq != std::string::npos) p.params[text::upper(parts[i].substr(0, eq))] = parts[i].substr(eq + 1);
        }
        if (p.name == "BEGIN") {
            const std::string kind = text::upper(text::trim(p.value));
            if (stack.size() == 1 && (kind == "VEVENT" || kind == "VTODO")) {
                if (out.size() >= 5000) throw Error("Mais de 5.000 componentes: divida o arquivo.");
                out.push_back({kind, {}, {}});
            } else if (stack.size() >= 2 && !out.empty())
                out.back().inner.push_back(kind);
            stack.push_back(kind);
            continue;
        }
        if (p.name == "END") {
            if (!stack.empty()) stack.pop_back();
            continue;
        }
        if (stack.size() == 2 && !out.empty() && (stack.back() == "VEVENT" || stack.back() == "VTODO"))
            out.back().props.push_back(std::move(p));
    }
    return out;
}

// A DATE or DATE-TIME value, in local time: Z is UTC, TZID a zone of the system, nothing the local time itself.
struct When {
    Date date;
    std::optional<int> time;
};
std::optional<When> when_of(const Property& p, std::vector<std::string>& lost) {
    std::string v = text::trim(p.value);
    if (v.size() < 8 || v.substr(0, 8).find_first_not_of("0123456789") != std::string::npos) return std::nullopt;
    const int y = std::stoi(v.substr(0, 4)), m = std::stoi(v.substr(4, 2)), d = std::stoi(v.substr(6, 2));
    if (!Date::valid(y, m, d)) return std::nullopt;
    When w{Date::from(y, m, d), std::nullopt};
    if (v.size() < 15 || v[8] != 'T') return w;
    if (v.substr(9, 6).find_first_not_of("0123456789") != std::string::npos) return std::nullopt;
    const int hh = std::stoi(v.substr(9, 2)), mm = std::stoi(v.substr(11, 2)), ss = std::stoi(v.substr(13, 2));
    if (hh > 23 || mm > 59 || ss > 60) return std::nullopt;
    const long long local = (static_cast<long long>(w.date.days) * 86400) + hh * 3600 + mm * 60 + ss;
    std::optional<long long> utc;
    if (v.size() >= 16 && v[15] == 'Z')
        utc = local;
    else if (const auto tz = p.params.find("TZID"); tz != p.params.end()) {
        std::string zone = tz->second;
        if (!zone.empty() && zone.front() == '"') zone = zone.substr(1, zone.size() - 2);
        utc = fuso::to_utc(zone, local);
        if (!utc) lost.push_back("fuso " + zone + " desconhecido: tratado como hora local");
    }
    if (!utc) {
        w.time = hh * 60 + mm;
        return w;
    }
    const Moment m2 = Moment::from_unix(*utc);
    return When{m2.date, m2.minutes};
}

struct Plan {
    std::string action, uid, title, when, notes;
    std::optional<NewEntry> entry;
    std::string repeat;
    std::vector<std::pair<std::string, std::string>> props;
    const Entry* existing = nullptr;
    bool done = false;
};

Result cmd_import(Context& c, const Arguments& a) {
    c.project = c.need_project();
    const std::string source = files::absolute(a.word(0));
    if (a.word(0).empty()) throw UsageError("Uso: agenda importa ics <arquivo.ics>");
    const files::Loaded l = files::load(source, kLimit);
    if (!l.ok()) throw Error(a.word(0) + " não pôde ser lido: " + l.reason() + ".");
    if (!text::valid_utf8(l.bytes)) throw Error(a.word(0) + " não é texto UTF-8.");
    const std::vector<Component> found = parse(l.bytes);
    Agenda agenda(c.workspace.project_path(c.project));
    agenda.load();
    std::map<std::string, const Entry*> by_uid;
    for (const Entry& e : agenda.entries()) {
        if (!e.prop("ICAL_UID").empty()) by_uid[e.prop("ICAL_UID")] = &e;
        by_uid.emplace(e.id + "@studium", &e);  // what this program exported, :ID: or not
    }
    std::vector<Plan> plans;
    std::set<std::string> seen;
    const Date today = Moment::now().date;
    for (const Component& comp : found) {
        Plan p;
        std::vector<std::string> lost;
        const Property* uid = comp.get("UID");
        p.uid = uid ? text::trim(uid->value) : "";
        const Property* summary = comp.get("SUMMARY");
        p.title = summary ? unescaped(summary->value) : "";
        if (p.title.empty()) p.title = "(sem título)";
        if (p.title.size() > 300) p.title = text::clip(p.title, 300);
        if (p.uid.empty()) {
            p.uid =
                sha256(comp.kind + p.title + (comp.get("DTSTART") ? comp.get("DTSTART")->value : "")).substr(0, 16) +
                "@sem-uid";
            lost.push_back("sem UID: um foi feito do conteúdo");
        }
        if (!seen.insert(p.uid).second) continue;  // the same UID twice in a file: the first one
        const bool todo = comp.kind == "VTODO";
        const Property* date = todo && comp.get("DUE") ? comp.get("DUE") : comp.get("DTSTART");
        const auto w = date ? when_of(*date, lost) : std::nullopt;
        if (!w) {
            p.action = "ignorada";
            p.notes = "sem data que o Studium leia";
            plans.push_back(std::move(p));
            continue;
        }
        NewEntry e;
        e.title = p.title;
        e.date = w->date;
        e.time = w->time;
        e.kind = todo ? EntryKind::Task : EntryKind::Event;
        e.deadline = todo && comp.get("DUE");
        if (const Property* cat = comp.get("CATEGORIES")) {
            const std::string k = text::plain(cat->value);
            if (k.find("reuniao") != std::string::npos)
                e.kind = EntryKind::Meeting;
            else if (k.find("marco") != std::string::npos)
                e.kind = EntryKind::Milestone;
            else if (k.find("entrega") != std::string::npos)
                e.kind = EntryKind::Delivery;
        }
        if (const Property* d = comp.get("DESCRIPTION")) e.note = text::clip(unescaped(d->value), 300);
        if (todo && comp.get("DUE") && comp.get("DTSTART"))
            if (const auto s = when_of(*comp.get("DTSTART"), lost); s && s->date < w->date)
                p.props.emplace_back("INICIO", s->date.iso());
        if (const Property* st = comp.get("STATUS"); st && text::upper(text::trim(st->value)) == "COMPLETED")
            p.done = true;
        if (const Property* rule = comp.get("RRULE")) {
            std::map<std::string, std::string> parts;
            for (const std::string& kv : text::split(rule->value, ';'))
                if (const size_t eq = kv.find('='); eq != std::string::npos)
                    parts[text::upper(kv.substr(0, eq))] = kv.substr(eq + 1);
            const std::string freq = text::upper(parts["FREQ"]);
            const char unit = freq == "DAILY"     ? 'd'
                              : freq == "WEEKLY"  ? 'w'
                              : freq == "MONTHLY" ? 'm'
                              : freq == "YEARLY"  ? 'y'
                                                  : 0;
            const std::string interval = parts.count("INTERVAL") ? parts["INTERVAL"] : "1";
            if (!unit || interval.empty() || interval.size() > 3 ||
                interval.find_first_not_of("0123456789") != std::string::npos) {
                lost.push_back("repetição " + rule->value + " não suportada: vem só a primeira data");
            } else {
                p.repeat = "+" + interval + unit;
                for (const char* known : {"FREQ", "INTERVAL", "UNTIL", "COUNT", "WKST"}) parts.erase(known);
                // What only repeats the date itself is understood; any other part is said.
                if (parts.count("BYDAY") && unit == 'w' && parts["BYDAY"].size() == 2) parts.erase("BYDAY");
                if (parts.count("BYMONTHDAY") && (unit == 'm' || unit == 'y') &&
                    (parts["BYMONTHDAY"] == std::to_string(w->date.day()) || parts["BYMONTHDAY"] == "-1" ||
                     parts["BYMONTHDAY"].rfind("28,29", 0) == 0)) {
                    parts.erase("BYMONTHDAY");
                    parts.erase("BYSETPOS");
                }
                if (parts.count("BYMONTH") && unit == 'y') parts.erase("BYMONTH");
                for (const auto& [k, v] : parts) lost.push_back("repetição " + k + "=" + v + " não suportada");
                const std::map<std::string, std::string> again = [&] {
                    std::map<std::string, std::string> x;
                    for (const std::string& kv : text::split(rule->value, ';'))
                        if (const size_t eq = kv.find('='); eq != std::string::npos)
                            x[text::upper(kv.substr(0, eq))] = kv.substr(eq + 1);
                    return x;
                }();
                if (again.count("UNTIL")) {
                    Property u{"UNTIL", again.at("UNTIL"), {}};
                    if (const auto end = when_of(u, lost)) p.props.emplace_back("REPETE_ATE", end->date.iso());
                } else if (again.count("COUNT")) {
                    const std::string n = again.at("COUNT");
                    if (!n.empty() && n.size() <= 4 && n.find_first_not_of("0123456789") == std::string::npos &&
                        std::stoi(n) > 0) {
                        Entry probe;
                        probe.repeat = p.repeat;
                        probe.date = w->date;
                        const std::vector<Date> dates = series_dates(probe, w->date - 1, w->date + 36600, std::stoi(n));
                        if (!dates.empty()) p.props.emplace_back("REPETE_ATE", dates.back().iso());
                    }
                }
            }
        }
        std::vector<std::string> skipped;
        for (const Property& pr : comp.props)
            if (pr.name == "EXDATE")
                for (const std::string& v : text::split(pr.value, ',')) {
                    Property one{pr.name, v, pr.params};
                    if (const auto x = when_of(one, lost)) skipped.push_back(x->date.iso());
                }
        if (!skipped.empty()) p.props.emplace_back("EXCECOES", text::join(skipped, " "));
        for (const Property& pr : comp.props)
            if (pr.name == "ATTENDEE" || pr.name == "ORGANIZER" || pr.name == "LOCATION" || pr.name == "RDATE" ||
                pr.name == "URL" || pr.name == "ATTACH" || pr.name == "RECURRENCE-ID")
                lost.push_back(pr.name + " fica de fora");
        for (const std::string& inner : comp.inner) lost.push_back(inner + " fica de fora");
        p.props.emplace_back("ICAL_UID", p.uid);
        p.when = e.date.br() + (e.time ? " " + format_time(*e.time) : "");
        const auto it = by_uid.find(p.uid);
        if (it != by_uid.end()) {
            p.existing = it->second;
            const bool same = it->second->title == e.title && it->second->date == e.date && it->second->time == e.time;
            p.action = same ? "já existe" : "conflito";
            if (!same)
                lost.insert(lost.begin(), "na agenda: " + it->second->title + ", " + it->second->date.br() +
                                              (it->second->time ? " " + format_time(*it->second->time) : ""));
        } else
            p.action = "nova";
        p.entry = e;
        std::sort(lost.begin(), lost.end());
        lost.erase(std::unique(lost.begin(), lost.end()), lost.end());
        p.notes = text::join(lost, "; ");
        plans.push_back(std::move(p));
    }
    (void)today;
    Result r;
    r.heads = {"Ação", "Quando", "Assunto", "Observação"};
    std::map<std::string, int> count;
    for (const Plan& p : plans) {
        r.rows.push_back({p.action, p.when, p.title, p.notes});
        ++count[p.action];
    }
    const std::string summary = std::to_string(count["nova"]) + " novas, " + std::to_string(count["já existe"]) +
                                " já na agenda, " + std::to_string(count["conflito"]) + " em conflito, " +
                                std::to_string(count["ignorada"]) + " ignoradas";
    if (!a.has("confirmar")) {
        r.message = "Prévia: " + summary + ". Nada foi gravado. --confirmar grava as novas" +
                    (count["conflito"] ? "; --atualizar também muda as em conflito para o que o arquivo diz" : "") +
                    ".";
        return r;
    }
    int made = 0, updated = 0;
    for (const Plan& p : plans) {
        if (p.action == "nova" && p.entry) {
            agenda.add(*p.entry, p.repeat, p.props);
            ++made;
            if (p.done) {
                agenda.load();
                for (const Entry& e : agenda.entries())
                    if (e.prop("ICAL_UID") == p.uid && !e.done && !e.keyword.empty()) {
                        agenda.toggle_done(e);
                        break;
                    }
            }
        } else if (p.action == "conflito" && a.has("atualizar") && p.entry && p.existing) {
            agenda.load();
            const Entry* now = agenda.find(p.existing->id);
            if (!now) continue;
            if (now->title != p.entry->title) {
                agenda.rename(*now, p.entry->title, now->kind);
                agenda.load();
                now = agenda.find(p.existing->id);
            }
            if (now && (now->date != p.entry->date || now->time != p.entry->time))
                agenda.move(*now, p.entry->date, p.entry->time);
            ++updated;
        }
        agenda.load();
    }
    if (made || updated) record_change(c, "Agenda: importação de " + files::name(source), {std::string(Agenda::kFile)});
    r.changed = made || updated;
    r.message = std::to_string(made) + " importadas" +
                (updated ? ", " + std::to_string(updated) + " atualizadas" : "") + "; " + summary + ".";
    return r;
}

}  // namespace

size_t ics_read(std::string_view data) {
    // What the import reads of a file, without an agenda: the components and their dates (for the fuzzer).
    std::vector<std::string> lost;
    size_t dated = 0;
    for (const Component& c : parse(data))
        for (const Property& p : c.props)
            if (p.name == "DTSTART" || p.name == "DUE" || p.name == "DTEND" || p.name == "EXDATE")
                dated += when_of(p, lost).has_value();
    return dated;
}

std::vector<Command> ical_commands() {
    return {
        {"agenda exporta ics",
         "",
         "<arquivo.ics>",
         "Exporta a agenda do projeto em iCalendar; sem --confirmar, mostra",
         {{"de", "", "<data>", "início"},
          {"ate", "", "<data>", "fim"},
          {"notas", "", "", "leva também as notas do dia e as observações"},
          {"confirmar", "", "", "grava"},
          {"substitui", "", "", "grava por cima de um arquivo que existe"}},
         Scope::Everywhere,
         cmd_export},
        {"agenda importa ics",
         "",
         "<arquivo.ics>",
         "Importa eventos e tarefas de um arquivo iCalendar; sem --confirmar, mostra",
         {{"confirmar", "", "", "grava as novas"}, {"atualizar", "", "", "muda também as em conflito, pelo UID"}},
         Scope::Everywhere,
         cmd_import,
         {.summary = true}},
    };
}

}  // namespace studium::planejamento
