#include "core/agenda.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <set>

#include "base/error.hpp"
#include "base/files.hpp"
#include "base/text.hpp"

namespace studium {

namespace {

struct Stamp {
    size_t begin = 0;  // position of "<"
    size_t end = 0;    // one past ">"
    Date date;
    std::optional<int> time;
    std::string tail;  // repeater, end time: kept when the date moves
};

bool digit(char c) { return c >= '0' && c <= '9'; }

// First active timestamp at or after `from`: <2027-01-15 sex 14:00 +1w>
std::optional<Stamp> find_stamp(std::string_view line, size_t from = 0) {
    for (size_t i = line.find('<', from); i != std::string_view::npos; i = line.find('<', i + 1)) {
        const size_t close = line.find('>', i);
        if (close == std::string_view::npos || close - i < 11) continue;
        const std::string_view body = line.substr(i + 1, close - i - 1);
        bool shape = true;
        for (size_t k = 0; k < 10; ++k) shape = shape && (k == 4 || k == 7 ? body[k] == '-' : digit(body[k]));
        if (!shape) continue;
        const int y = std::stoi(std::string(body.substr(0, 4)));
        const int m = std::stoi(std::string(body.substr(5, 2)));
        const int d = std::stoi(std::string(body.substr(8, 2)));
        if (!Date::valid(y, m, d)) continue;
        Stamp s{i, close + 1, Date::from(y, m, d), {}, {}};
        for (const std::string& word : text::split(body.substr(10), ' ')) {
            if (word.empty()) continue;
            if (digit(word[0])) {
                const std::string first = word.substr(0, word.find('-'));
                if (const auto t = parse_time(first)) {
                    s.time = t;
                    if (word.size() > first.size()) s.tail += word.substr(first.size());
                    continue;
                }
            }
            if (word[0] == '+' || word[0] == '-' || word[0] == '.') s.tail += " " + word;
        }
        return s;
    }
    return std::nullopt;
}

std::string write_stamp(Date date, std::optional<int> time, std::string_view tail = {}, char open = '<') {
    std::string out(1, open);
    out += date.iso() + " " + std::string(weekday_short(date.weekday()));
    if (time) out += " " + format_time(*time);
    std::string rest(tail);
    if (!time && !rest.empty() && rest[0] == '-') rest = rest.substr(std::min(rest.find(' '), rest.size()));
    out += rest;
    out += open == '<' ? '>' : ']';
    return out;
}

int heading_level(std::string_view line) {
    size_t stars = 0;
    while (stars < line.size() && line[stars] == '*') ++stars;
    return stars > 0 && stars < line.size() && line[stars] == ' ' ? static_cast<int>(stars) : 0;
}

bool planning(std::string_view line) {
    const std::string t = text::trim(line);
    return text::starts_with(t, "DEADLINE:") || text::starts_with(t, "SCHEDULED:") || text::starts_with(t, "CLOSED:");
}

bool valid_tags(std::string_view word) {
    if (word.size() < 3 || word.front() != ':' || word.back() != ':') return false;
    return word.find(' ') == std::string_view::npos;
}

struct Heading {
    int level = 0;
    std::string keyword;
    std::string title;
    std::vector<std::string> tags;
    int priority = 0;
};

struct Keywords {
    std::set<std::string> open = {"TODO"};
    std::set<std::string> done = {"DONE"};
};

Heading parse_heading(std::string_view line, const Keywords& keywords) {
    Heading h;
    h.level = heading_level(line);
    std::string rest = text::trim(line.substr(static_cast<size_t>(h.level)));
    const std::string first = rest.substr(0, rest.find(' '));
    if (keywords.open.count(first) || keywords.done.count(first)) {
        h.keyword = first;
        rest = text::trim(std::string_view(rest).substr(first.size()));
    }
    if (rest.size() > 4 && rest[0] == '[' && rest[1] == '#' && rest[3] == ']') {
        if (rest[2] >= 'A' && rest[2] <= 'C') h.priority = rest[2] - 'A' + 1;
        rest = text::trim(std::string_view(rest).substr(4));
    }
    const size_t space = rest.find_last_of(' ');
    const std::string last = space == std::string::npos ? rest : rest.substr(space + 1);
    if (valid_tags(last)) {
        for (const std::string& tag : text::split(last, ':'))
            if (!tag.empty()) h.tags.push_back(tag);
        rest = space == std::string::npos ? std::string() : text::trim(std::string_view(rest).substr(0, space));
    }
    h.title = rest;
    return h;
}

Keywords file_keywords(const std::vector<std::string>& lines) {
    Keywords k;
    bool custom = false;
    for (const std::string& line : lines) {
        const std::string lower = text::fold(line.substr(0, 12));
        size_t skip = 0;
        if (text::starts_with(lower, "#+todo:"))
            skip = 7;
        else if (text::starts_with(lower, "#+seq_todo:"))
            skip = 11;
        else
            continue;
        if (!custom) {
            k.open.clear();
            k.done.clear();
            custom = true;
        }
        const std::string rest = line.substr(skip);
        const bool bar = rest.find('|') != std::string::npos;
        std::vector<std::string> words;
        bool after = false;
        for (std::string word : text::split(rest, ' ')) {
            if (word == "|") {
                after = true;
                continue;
            }
            word = word.substr(0, word.find('('));
            if (word.empty()) continue;
            if (after)
                k.done.insert(word);
            else
                words.push_back(word);
        }
        if (!bar && !words.empty()) {
            k.done.insert(words.back());
            words.pop_back();
        }  // Org rule: the last one is "done"
        k.open.insert(words.begin(), words.end());
    }
    return k;
}

EntryKind classify(const Heading& h) {
    std::set<std::string> tags;
    for (const std::string& t : h.tags) tags.insert(text::plain(t));
    if (tags.count("entrega")) return EntryKind::Delivery;
    if (tags.count("marco")) return EntryKind::Milestone;
    if (tags.count("reuniao")) return EntryKind::Meeting;
    if (tags.count("nota")) return EntryKind::Note;
    return h.keyword.empty() ? EntryKind::Event : EntryKind::Task;
}

std::string_view kind_tag(EntryKind kind) {
    switch (kind) {
        case EntryKind::Delivery: return "entrega";
        case EntryKind::Milestone: return "marco";
        case EntryKind::Meeting: return "reuniao";
        case EntryKind::Note: return "nota";
        default: return {};
    }
}

std::string make_id(std::string_view path, std::string_view title, Date date, int repetition) {
    uint32_t h = 2166136261u;
    const auto mix = [&h](std::string_view s) {
        for (const char c : s) h = (h ^ static_cast<unsigned char>(c)) * 16777619u;
        h = (h ^ 0xFFu) * 16777619u;
    };
    mix(path);
    mix(title);
    mix(date.iso());
    if (repetition) mix(std::to_string(repetition));
    char out[8];
    std::snprintf(out, sizeof out, "%05x", (h ^ (h >> 12)) & 0xFFFFFu);
    return out;
}

std::vector<std::string> keep_lines(std::string_view content) { return text::split(content, '\n'); }

}  // namespace

std::string_view kind_label(EntryKind kind) {
    switch (kind) {
        case EntryKind::Delivery: return "entrega";
        case EntryKind::Milestone: return "marco";
        case EntryKind::Meeting: return "reunião";
        case EntryKind::Task: return "tarefa";
        case EntryKind::Event: return "evento";
        case EntryKind::Note: return "nota";
    }
    return "tarefa";
}

std::optional<EntryKind> parse_kind(std::string_view word) {
    const std::string w = text::plain(text::trim(word));
    for (const EntryKind k : {EntryKind::Delivery, EntryKind::Milestone, EntryKind::Meeting, EntryKind::Task,
                              EntryKind::Event, EntryKind::Note}) {
        if (!w.empty() && text::starts_with(text::plain(kind_label(k)), w)) return k;
    }
    return std::nullopt;
}

std::vector<Entry> parse_org_entries(std::string_view content, std::string_view path) {
    std::vector<Entry> out;
    if (content.find('<') == std::string_view::npos) return out;  // no active timestamp, nothing to schedule
    const std::vector<std::string> lines = keep_lines(content);
    const Keywords keywords = file_keywords(lines);
    std::map<std::string, int> seen;
    bool block = false;
    for (size_t i = 0; i < lines.size(); ++i) {
        const std::string lower = text::fold(text::trim(lines[i]).substr(0, 8));
        if (text::starts_with(lower, "#+begin_")) block = true;
        if (text::starts_with(lower, "#+end_")) block = false;
        if (block || heading_level(lines[i]) == 0) continue;
        const Heading h = parse_heading(lines[i], keywords);

        std::optional<Stamp> stamp = find_stamp(lines[i]);
        size_t stamp_line = i;
        std::string note, written;
        std::vector<std::string> linked_notes;
        std::map<std::string, std::string> props;
        std::vector<Clock> clocks;
        std::optional<Date> closed;
        int replans = 0;
        bool drawer = false;
        std::string drawer_name;
        for (size_t k = i + 1; k < lines.size() && heading_level(lines[k]) == 0; ++k) {
            const std::string t = text::trim(lines[k]);
            if (t.empty()) continue;
            if (t == ":END:") {
                drawer = false;
                continue;
            }
            if (t.size() > 2 && t.front() == ':' && t.back() == ':' && t.find(' ') == std::string::npos) {
                drawer = true;
                drawer_name = t;
                continue;
            }
            if (drawer && drawer_name == ":PROPERTIES:" && t.size() > 2 && t.front() == ':') {
                const size_t close = t.find(':', 1);
                if (close != std::string::npos && close > 1 && props.size() < 64)
                    props.emplace(text::upper(t.substr(1, close - 1)),
                                  text::printable(text::trim(t.substr(close + 1))));
            }
            if (drawer && drawer_name == ":LOGBOOK:" && text::starts_with(t, "- Replanejado")) ++replans;
            if (drawer && drawer_name == ":LOGBOOK:" && text::starts_with(t, "CLOCK:") && clocks.size() < 2000) {
                // CLOCK: [2027-03-22 seg 10:00]--[2027-03-22 seg 11:30] =>  1:30
                const size_t open = t.find('['), mid = t.find("]--[");
                if (const auto start = parse_org_moment(t.substr(open == std::string::npos ? t.size() : open))) {
                    Clock c{*start, std::nullopt, static_cast<int>(k)};
                    if (mid != std::string::npos) c.end = parse_org_moment(t.substr(mid + 3));
                    clocks.push_back(c);
                }
            }
            if (drawer) {
                // ":ID: valor", the identity Org gives a heading (org-id), names the entry wherever it goes.
                if (written.empty() && text::fold(t.substr(0, 4)) == ":id:") {
                    const std::string value = text::trim(t.substr(4));
                    if (!value.empty() && value.size() <= 64 &&
                        value.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._:-") ==
                            std::string::npos)
                        written = value;
                }
                continue;
            }
            // A dedicated Org file link belongs to the heading, not to its changing date/hash.
            if (text::starts_with(t, "[[file:") && t.size() > 2 && t.substr(t.size() - 2) == "]]") {
                const auto sep = t.rfind("][Notae: ");
                if (sep != std::string::npos) {
                    auto id = t.substr(sep + 9, t.size() - sep - 11);
                    if (!id.empty() && id.size() <= 100 &&
                        id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-_") == std::string::npos &&
                        std::find(linked_notes.begin(), linked_notes.end(), id) == linked_notes.end())
                        linked_notes.push_back(id);
                }
            }
            const bool plan = planning(lines[k]);
            if (plan)
                if (const size_t at = lines[k].find("CLOSED:"); at != std::string::npos)
                    if (const auto when = parse_org_moment(std::string_view(lines[k]).substr(at + 7)))
                        closed = when->date;
            if (!stamp) {
                // DEADLINE prevails over SCHEDULED when both are on the planning line.
                size_t from = 0;
                if (plan)
                    if (const size_t at = lines[k].find("DEADLINE:"); at != std::string::npos) from = at;
                if (const auto s = find_stamp(lines[k], from)) {
                    stamp = s;
                    stamp_line = k;
                }
            }
            if (!plan && note.empty() && t.front() != '#' && !(find_stamp(t) && t.size() < 34))
                note = text::printable(t);
        }
        if (!stamp) continue;

        Entry e;
        e.path = std::string(path);
        e.line = static_cast<int>(i);
        e.stamp_line = static_cast<int>(stamp_line);
        e.level = h.level;
        e.heading = lines[i];
        e.keyword = h.keyword;
        e.done = !h.keyword.empty() && keywords.done.count(h.keyword) > 0;
        e.tags = h.tags;
        e.kind = classify(h);
        e.date = stamp->date;
        e.time = stamp->time;
        e.deadline = stamp_line != i && lines[stamp_line].find("DEADLINE:") != std::string::npos;
        e.note = note;
        e.note_links = std::move(linked_notes);
        e.props = std::move(props);
        e.clocks = std::move(clocks);
        e.closed = closed;
        e.priority = h.priority;
        e.replans = replans;
        for (const std::string& word : text::split(stamp->tail, ' ')) {
            // +1w, ++2m, .+1d: the repeater of a series.
            size_t at = word.rfind('+');
            if (at == std::string::npos || word.size() < at + 3) continue;
            const std::string count = word.substr(at + 1, word.size() - at - 2);
            const char unit = word.back();
            if ((word.substr(0, at + 1) == "+" || word.substr(0, at + 1) == "++" || word.substr(0, at + 1) == ".+") &&
                !count.empty() && count.size() <= 3 && count.find_first_not_of("0123456789") == std::string::npos &&
                std::stoi(count) > 0 && (unit == 'd' || unit == 'w' || unit == 'm' || unit == 'y')) {
                e.repeat = word;
                break;
            }
        }
        std::string title = h.title;
        if (const auto inside = find_stamp(title))
            title = text::trim(title.substr(0, inside->begin) + title.substr(inside->end));
        e.title = text::printable(title.empty() ? "(sem título)" : title);
        const std::string base = e.title + e.date.iso();
        e.id = make_id(path, e.title, e.date, seen[base]++);
        if (!written.empty()) {
            e.id = written;
            e.written_id = true;
        }
        out.push_back(std::move(e));
    }
    return out;
}

void Agenda::load() {
    entries_.clear();
    const std::function<void(const std::string&)> visit = [&](const std::string& relative) {
        for (const files::Entry& e : files::list(files::join(root_, relative))) {
            if (e.name.front() == '.' || e.link) continue;
            const std::string path = files::join(relative, e.name);
            if (e.directory) {
                if (path != "Scriptorium/Exportacoes" && path != "Notae/Versoes" && path != "Notae/Resultados" &&
                    path != "Praesentatio/publicados" && e.name != "Retiradas" &&
                    !(path.starts_with("Investigatio/experimentos/") && e.name == "execucoes"))
                    visit(path);
                continue;
            }
            if (!e.regular || files::extension(e.name) != ".org") continue;
            auto found = parse_org_entries(files::read(files::join(root_, path)), path);
            std::move(found.begin(), found.end(), std::back_inserter(entries_));
        }
    };
    visit("");
    // An ":ID:" written twice (a heading copied with its drawer) names only the first, by file and line; the other
    // goes by its hash, so that no command takes one entry for another.
    std::vector<Entry*> order;
    for (Entry& e : entries_) order.push_back(&e);
    std::sort(order.begin(), order.end(), [](const Entry* a, const Entry* b) {
        return a->path != b->path ? a->path < b->path : a->line < b->line;
    });
    std::set<std::string> taken;
    for (Entry* e : order)
        if (e->written_id && !taken.insert(e->id).second) {
            e->written_id = false;
            e->id = make_id(e->path, e->title, e->date, e->line + 1);
        }
    std::stable_sort(entries_.begin(), entries_.end(), [](const Entry& a, const Entry& b) {
        if (a.date != b.date) return a.date < b.date;
        const int x = a.time.value_or(-1), y = b.time.value_or(-1);
        if (x != y) return x < y;
        return a.kind != b.kind ? a.kind < b.kind : a.title < b.title;
    });
}

namespace {

struct Rule {
    std::string kind;  // "+", "++", ".+"
    int count = 0;
    char unit = 0;
};
std::optional<Rule> rule_of(std::string_view repeat) {
    if (repeat.size() < 3) return std::nullopt;
    const size_t at = repeat.rfind('+');
    if (at == std::string_view::npos || at > 1) return std::nullopt;
    Rule r{std::string(repeat.substr(0, at + 1)), 0, repeat.back()};
    const std::string_view count = repeat.substr(at + 1, repeat.size() - at - 2);
    if (count.empty() || count.size() > 3 || count.find_first_not_of("0123456789") != std::string_view::npos)
        return std::nullopt;
    r.count = std::stoi(std::string(count));
    if (r.count <= 0 || (r.unit != 'd' && r.unit != 'w' && r.unit != 'm' && r.unit != 'y')) return std::nullopt;
    return r;
}
// The k-th date of a rule from its anchor: months and years keep the anchor's day where the month has it.
Date step(Date anchor, const Rule& r, int k) {
    switch (r.unit) {
        case 'd': return anchor + k * r.count;
        case 'w': return anchor + 7 * k * r.count;
        case 'm': return anchor.add_months(k * r.count);
        default: return anchor.add_months(12 * k * r.count);
    }
}
std::set<std::string> exceptions_of(const Entry& e) {
    std::set<std::string> out;
    for (const std::string& w : text::split(e.prop("EXCECOES"), ' '))
        if (!w.empty()) out.insert(w);
    return out;
}
// Where the dates of a series are counted from: :SERIE_INICIO:, written when the series advances, or its date.
Date anchor_of(const Entry& e) {
    if (const std::string start = e.prop("SERIE_INICIO"); !start.empty())
        if (const auto d = Date::parse(start, e.date)) return *d;
    return e.date;
}

}  // namespace

std::vector<Date> series_dates(const Entry& series, Date from, Date until, int limit) {
    std::vector<Date> out;
    const auto r = rule_of(series.repeat);
    if (!r) return out;
    if (const std::string end = series.prop("REPETE_ATE"); !end.empty())
        if (const auto d = Date::parse(end, series.date)) until = std::min(until, *d);
    const Date anchor = anchor_of(series);
    const std::set<std::string> skip = exceptions_of(series);
    // The first step past `from`, without walking the whole past of an old series.
    int k = 0;
    if (r->unit == 'd' || r->unit == 'w') {
        const int span = r->unit == 'd' ? r->count : 7 * r->count;
        k = std::max(0, (from - anchor) / span - 1);
    } else {
        const int months = (from.year() - anchor.year()) * 12 + from.month() - anchor.month();
        k = std::max(0, months / (r->unit == 'm' ? r->count : 12 * r->count) - 1);
    }
    for (int guard = 0; guard < 100000 && static_cast<int>(out.size()) < limit; ++guard, ++k) {
        const Date d = step(anchor, *r, k);
        if (d > until) break;
        if (d > from && !skip.count(d.iso())) out.push_back(d);
    }
    return out;
}

std::optional<Date> next_of_series(const Entry& series, Date after) {
    const auto dates = series_dates(series, after, after + 36600, 1);
    if (dates.empty()) return std::nullopt;
    return dates.front();
}

std::string repeater_for(std::string_view rule, int interval) {
    const std::string r = text::plain(rule);
    if (interval < 1 || interval > 999) throw UsageError("Intervalo da repetição: de 1 a 999.");
    const char unit = r == "diaria" || r == "diario" ? 'd'
                      : r == "semanal"               ? 'w'
                      : r == "mensal"                ? 'm'
                      : r == "anual"                 ? 'y'
                                                     : 0;
    if (!unit) throw UsageError("Repetição: diaria, semanal, mensal ou anual.");
    return "+" + std::to_string(interval) + unit;
}

std::string rule_label(std::string_view repeater) {
    const auto r = rule_of(repeater);
    if (!r) return std::string(repeater);
    const char* one = r->unit == 'd'   ? "todo dia"
                      : r->unit == 'w' ? "toda semana"
                      : r->unit == 'm' ? "todo mês"
                                       : "todo ano";
    const char* many = r->unit == 'd' ? " dias" : r->unit == 'w' ? " semanas" : r->unit == 'm' ? " meses" : " anos";
    std::string out = r->count == 1 ? one : "a cada " + std::to_string(r->count) + many;
    if (r->kind == ".+") out += ", contada da conclusão";
    if (r->kind == "++") out += ", sem acumular atrasos";
    return out;
}

std::vector<Entry> Agenda::on(Date day) const {
    std::vector<Entry> out;
    for (const Entry& e : entries_)
        if (e.date == day) out.push_back(e);
    for (Entry& e : occurrences(day - 1, day)) out.push_back(std::move(e));
    return out;
}

std::vector<Entry> Agenda::occurrences(Date from, Date until) const {
    // The later dates of each open series (AGE-001): the entry itself is the next one, as Org keeps it; these
    // copies only show the dates to come, and nothing counts them as open work.
    std::vector<Entry> out;
    if (until - from > 800) until = from + 800;
    for (const Entry& series : entries_) {
        if (series.repeat.empty() || series.done) continue;
        for (const Date d : series_dates(series, std::max(series.date, from), until, 400)) {
            Entry copy = series;
            copy.date = d;
            copy.occurrence_of = series.id;
            copy.id = series.id + "@" + d.iso();
            copy.clocks.clear();
            copy.closed.reset();
            out.push_back(std::move(copy));
        }
    }
    std::stable_sort(out.begin(), out.end(), [](const Entry& a, const Entry& b) {
        return a.date != b.date ? a.date < b.date : a.time.value_or(-1) < b.time.value_or(-1);
    });
    return out;
}

std::vector<Entry> Agenda::upcoming(Date from) const {
    std::vector<Entry> out;
    for (const Entry& e : entries_)
        if (e.occurrence_of.empty() && e.late(from)) out.push_back(e);
    for (const Entry& e : entries_)
        if (e.occurrence_of.empty() && !e.done && e.date >= from) out.push_back(e);
    return out;
}

std::optional<Entry> Agenda::occurrence(std::string_view id) const {
    const size_t at = id.find('@');
    if (at == std::string_view::npos) return std::nullopt;
    const Entry* series = find(id.substr(0, at));
    const auto day = Date::parse(id.substr(at + 1), Moment::now().date);
    if (!series || series->repeat.empty() || series->done || !day) return std::nullopt;
    for (Entry& e : occurrences(*day - 1, *day))
        if (e.occurrence_of == series->id) return e;
    return std::nullopt;
}

const Entry* Agenda::find(std::string_view id) const {
    const Entry* found = nullptr;
    if (id.empty()) return nullptr;
    for (const Entry& e : entries_) {
        if (!text::starts_with(e.id, id)) continue;
        if (e.id == id) return &e;
        if (found) return nullptr;
        found = &e;
    }
    return found;
}

const Entry* Agenda::delivery() const {
    const Entry* found = nullptr;
    for (const Entry& e : entries_)
        if (e.kind == EntryKind::Delivery && e.occurrence_of.empty()) found = &e;  // the last one is the final deadline
    return found;
}

int Agenda::open_count() const {
    return static_cast<int>(std::count_if(entries_.begin(), entries_.end(),
                                          [](const Entry& e) { return e.open() && e.occurrence_of.empty(); }));
}

int Agenda::late_count(Date today) const {
    return static_cast<int>(std::count_if(entries_.begin(), entries_.end(),
                                          [&](const Entry& e) { return e.late(today) && e.occurrence_of.empty(); }));
}

void Agenda::store(const std::string& path, const std::vector<std::string>& lines) {
    const std::string full = files::safe(root_, path);
    if (opened_path_ == full)
        files::replace(full, text::join(lines, "\n"), opened_);
    else
        files::write_atomic(full, text::join(lines, "\n"));
    opened_path_.clear();
    load();
}

std::vector<std::string> Agenda::open_for_edit(const Entry& entry, int& line) const {
    const std::string full = files::safe(root_, entry.path);
    opened_ = files::load_for_change(full);
    if (opened_.missing()) throw Error("A agenda mudou fora do Studium. Atualize com r e repita a operação.");
    opened_path_ = full;
    std::vector<std::string> lines = keep_lines(opened_.bytes);
    const size_t expected = static_cast<size_t>(entry.line);
    if (expected < lines.size() && lines[expected] == entry.heading) {
        line = entry.line;
        return lines;
    }
    // The file changed outside Studium: accept only an unambiguous match.
    int matches = 0;
    for (size_t i = 0; i < lines.size(); ++i) {
        if (lines[i] == entry.heading) {
            ++matches;
            line = static_cast<int>(i);
        }
    }
    if (matches != 1) throw Error("A agenda mudou fora do Studium. Atualize com r e repita a operação.");
    return lines;
}

namespace {

// Where the :PROPERTIES: drawer of the heading at `line` is, or would go: [begin, end) of the drawer lines, end
// pointing at ":END:"; begin == end when there is none, at the place it would be made.
std::pair<size_t, size_t> properties_at(const std::vector<std::string>& lines, size_t line) {
    size_t at = line + 1;
    if (at < lines.size() && planning(lines[at])) ++at;
    if (at < lines.size() && text::trim(lines[at]) == ":PROPERTIES:")
        for (size_t k = at + 1; k < lines.size() && heading_level(lines[k]) == 0; ++k)
            if (text::trim(lines[k]) == ":END:") return {at, k};
    return {at, at};
}

void check_property(std::string_view key, std::string_view value) {
    if (key.empty() || key.size() > 40 ||
        key.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != std::string_view::npos)
        throw Error("Propriedade inválida: " + std::string(key) + ".");
    if (text::has_control(value) || value.size() > 2000)
        throw Error("Valor de " + std::string(key) + ": uma linha só.");
}

}  // namespace

void Agenda::add(const NewEntry& entry, const std::string& repeat,
                 const std::vector<std::pair<std::string, std::string>>& properties) {
    if (text::trim(entry.title).empty()) throw Error("Assunto: preenchimento obrigatório.");
    if (text::has_control(entry.title) || text::has_control(entry.note)) throw Error("Assunto: use uma única linha.");
    const std::string path(kFile);
    const std::string full = files::safe(root_, path);
    if (!files::exists(full)) {
        files::make_directories(files::parent(full));
        files::write_new(full, "#+TITLE: Agenda\n#+STUDIUM_VISIBILITY: private\n\n* Planejamento\n");
    }
    opened_ = files::load_for_change(full);
    opened_path_ = full;
    std::vector<std::string> lines = keep_lines(opened_.bytes);

    // At the end of "* Planejamento", or of the file when the section does not exist.
    size_t at = lines.size();
    bool inside = false;
    for (size_t i = 0; i < lines.size(); ++i) {
        if (heading_level(lines[i]) != 1) continue;
        if (inside) {
            at = i;
            break;
        }
        inside = text::plain(text::trim(std::string_view(lines[i]).substr(1))) == "planejamento";
    }
    if (!inside) {
        while (!lines.empty() && lines.back().empty()) lines.pop_back();
        lines.insert(lines.end(), {"", "* Planejamento"});
        at = lines.size();
    }
    while (at > 0 && text::trim(lines[at - 1]).empty()) --at;

    const bool task = entry.kind != EntryKind::Note && entry.kind != EntryKind::Event;
    std::string heading = "** ";
    if (task) heading += "TODO ";
    heading += text::trim(entry.title);
    if (const std::string_view tag = kind_tag(entry.kind); !tag.empty()) heading += " :" + std::string(tag) + ":";
    std::vector<std::string> block = {heading};
    const std::string stamp = write_stamp(entry.date, entry.time, repeat.empty() ? "" : " " + repeat);
    const bool plain =
        !(entry.kind == EntryKind::Delivery || entry.kind == EntryKind::Milestone || entry.kind == EntryKind::Task);
    if (entry.kind == EntryKind::Delivery || entry.kind == EntryKind::Milestone ||
        (entry.kind == EntryKind::Task && entry.deadline))
        block.push_back("DEADLINE: " + stamp);
    else if (entry.kind == EntryKind::Task)
        block.push_back("SCHEDULED: " + stamp);
    // Org reads the :PROPERTIES: drawer only right after the heading and its planning line; a plain date comes after.
    if (!properties.empty()) {
        block.push_back(":PROPERTIES:");
        for (const auto& [k, v] : properties) {
            check_property(k, v);
            if (!v.empty()) block.push_back(":" + k + ": " + v);
        }
        block.push_back(":END:");
    }
    if (plain) block.push_back(stamp);
    if (const std::string note = text::trim(entry.note); !note.empty()) block.push_back(note);
    lines.insert(lines.begin() + static_cast<long>(at), block.begin(), block.end());
    if (!lines.back().empty()) lines.emplace_back();
    store(path, lines);
}

void Agenda::link_note(const Entry& entry, std::string_view note_id, std::string_view note_path) {
    if (note_id.empty() || note_id.size() > 100 ||
        note_id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-_") != std::string_view::npos)
        throw Error("Identificador Notae inválido.");
    const auto target = files::safe(root_, note_path);
    if (!files::is_file(target)) throw Error("Nota sem arquivo.");
    const auto relative = files::relative(files::parent(files::safe(root_, entry.path)), target);
    if (relative.find_first_of("[]\r\n") != std::string::npos) throw Error("Caminho incompatível com vínculo Org.");
    const auto link = "[[file:" + relative + "][Notae: " + std::string(note_id) + "]]";
    int line = 0;
    auto lines = open_for_edit(entry, line);
    size_t at = static_cast<size_t>(line) + 1;
    while (at < lines.size() && heading_level(lines[at]) == 0) {
        if (text::trim(lines[at]) == link) return;
        ++at;
    }
    while (at > static_cast<size_t>(line) + 1 && text::trim(lines[at - 1]).empty()) --at;
    lines.insert(lines.begin() + static_cast<long>(at), link);
    store(entry.path, lines);
}

void Agenda::toggle_done(const Entry& entry) {
    if (entry.keyword.empty()) {
        throw Error(entry.title + (entry.kind == EntryKind::Event ? ": um evento" : ": uma nota") +
                    " não tem estado de conclusão.");
    }
    int line = 0;
    std::vector<std::string> lines = open_for_edit(entry, line);
    const Keywords keywords = file_keywords(lines);
    const std::string next =
        entry.done ? (keywords.open.count("TODO") || keywords.open.empty() ? "TODO" : *keywords.open.begin())
                   : (keywords.done.count("DONE") || keywords.done.empty() ? "DONE" : *keywords.done.begin());
    std::string& heading = lines[static_cast<size_t>(line)];
    heading.replace(heading.find(entry.keyword), entry.keyword.size(), next);

    const size_t below = static_cast<size_t>(line) + 1;
    const bool has_plan = below < lines.size() && planning(lines[below]);
    if (!entry.done) {
        const Moment now = Moment::now();
        const std::string closed = "CLOSED: " + write_stamp(now.date, now.minutes, {}, '[');
        if (has_plan) {
            const size_t indent = lines[below].find_first_not_of(" \t");
            lines[below].insert(indent, closed + " ");
        } else {
            lines.insert(lines.begin() + static_cast<long>(below), closed);
        }
    } else if (has_plan) {
        std::string& plan = lines[below];
        if (const size_t at = plan.find("CLOSED:"); at != std::string::npos) {
            const size_t end = plan.find(']', at);
            if (end != std::string::npos)
                plan.erase(at, end + 1 - at + (end + 1 < plan.size() && plan[end + 1] == ' ' ? 1 : 0));
            if (text::trim(plan).empty()) lines.erase(lines.begin() + static_cast<long>(below));
        }
    }
    store(entry.path, lines);
}

void set_property_lines(std::vector<std::string>& lines, size_t heading,
                        const std::vector<std::pair<std::string, std::string>>& values) {
    for (const auto& [k, v] : values) check_property(k, v);
    auto [begin, end] = properties_at(lines, heading);
    if (begin == end) {
        lines.insert(lines.begin() + static_cast<long>(begin), {":PROPERTIES:", ":END:"});
        end = begin + 1;
    }
    for (const auto& [key, value] : values) {
        bool found = false;
        for (size_t k = begin + 1; k < end; ++k) {
            const std::string t = text::trim(lines[k]);
            if (!text::starts_with(text::upper(t), ":" + key + ":")) continue;
            found = true;
            if (value.empty()) {
                lines.erase(lines.begin() + static_cast<long>(k));
                --end;
            } else {
                const size_t indent = lines[k].find_first_not_of(" \t");
                lines[k] = lines[k].substr(0, indent) + ":" + key + ": " + value;
            }
            break;
        }
        if (!found && !value.empty()) {
            const std::string indent = lines[begin].substr(0, lines[begin].find_first_not_of(" \t"));
            lines.insert(lines.begin() + static_cast<long>(end), indent + ":" + key + ": " + value);
            ++end;
        }
    }
    if (end == begin + 1)
        lines.erase(lines.begin() + static_cast<long>(begin), lines.begin() + static_cast<long>(end) + 1);
}

void log_lines(std::vector<std::string>& lines, size_t heading, const std::vector<std::string>& added) {
    for (const std::string& l : added)
        if (text::has_control(l)) throw Error("Registro da agenda: uma linha por vez.");
    const auto [pbegin, pend] = properties_at(lines, heading);
    const size_t at = pbegin == pend ? pbegin : pend + 1;
    size_t end = 0;
    for (size_t k = heading + 1; k < lines.size() && heading_level(lines[k]) == 0 && !end; ++k)
        if (text::trim(lines[k]) == ":LOGBOOK:")
            for (size_t j = k + 1; j < lines.size() && heading_level(lines[j]) == 0; ++j)
                if (text::trim(lines[j]) == ":END:") {
                    end = j;
                    break;
                }
    if (!end) {
        lines.insert(lines.begin() + static_cast<long>(at), {":LOGBOOK:", ":END:"});
        end = at + 1;
    }
    lines.insert(lines.begin() + static_cast<long>(end), added.begin(), added.end());
}

std::vector<std::string> org_lines(std::string_view content) { return keep_lines(content); }

void Agenda::set_properties(const Entry& entry, const std::vector<std::pair<std::string, std::string>>& values) {
    int line = 0;
    std::vector<std::string> lines = open_for_edit(entry, line);
    set_property_lines(lines, static_cast<size_t>(line), values);
    store(entry.path, lines);
}

void Agenda::log(const Entry& entry, const std::vector<std::string>& added) {
    int line = 0;
    std::vector<std::string> lines = open_for_edit(entry, line);
    log_lines(lines, static_cast<size_t>(line), added);
    store(entry.path, lines);
}

void Agenda::replace_line(const Entry& entry, int file_line, std::string_view before, std::string_view after) {
    if (text::has_control(after)) throw Error("Uma linha só.");
    int line = 0;
    std::vector<std::string> lines = open_for_edit(entry, line);
    const size_t at = static_cast<size_t>(file_line - entry.line + line);
    if (at >= lines.size() || lines[at] != before)
        throw Error("A agenda mudou fora do Studium. Atualize com r e repita a operação.");
    lines[at] = std::string(after);
    store(entry.path, lines);
}

void Agenda::conclude_occurrence(const Entry& series) {
    const auto r = rule_of(series.repeat);
    if (!r || !series.occurrence_of.empty()) throw Error(series.title + " não é uma série.");
    const Moment now = Moment::now();
    // Org: + one step; ++ steps until the future; .+ one step from today.
    std::optional<Date> next;
    if (r->kind == ".+")
        next = step(now.date, *r, 1);
    else if (r->kind == "++") {
        next = next_of_series(series, std::max(series.date, now.date));
    } else
        next = next_of_series(series, series.date);
    if (const std::string end = series.prop("REPETE_ATE"); next && !end.empty())
        if (const auto d = Date::parse(end, series.date); d && *next > *d) next.reset();
    if (!next) {
        end_series(series);
        return;
    }
    const std::string closed = write_stamp(now.date, now.minutes, {}, '[');
    std::vector<std::pair<std::string, std::string>> values = {{"LAST_REPEAT", closed}};
    if (!series.written_id) values.emplace_back("ID", series.id);  // the date changes: the identity must not
    if (series.prop("SERIE_INICIO").empty()) values.emplace_back("SERIE_INICIO", anchor_of(series).iso());
    if (r->kind == ".+") values.push_back({"SERIE_INICIO", next->iso()});
    set_properties(series, values);
    load();
    const Entry* again = find(series.id);
    if (!again) throw Error("A agenda mudou fora do Studium. Atualize com r e repita a operação.");
    log(*again, {"- State \"DONE\"       from \"" + (series.keyword.empty() ? std::string("TODO") : series.keyword) +
                 "\"       " + closed + " ocorrência de " + series.date.br()});
    load();
    again = find(series.id);
    if (!again) throw Error("A agenda mudou fora do Studium. Atualize com r e repita a operação.");
    move(*again, *next);
}

void Agenda::end_series(const Entry& series) {
    int line = 0;
    std::vector<std::string> lines = open_for_edit(series, line);
    const size_t at = static_cast<size_t>(series.stamp_line - series.line + line);
    if (at >= lines.size()) throw Error("A agenda mudou fora do Studium. Atualize com r e repita a operação.");
    const size_t from =
        planning(lines[at]) && lines[at].find("DEADLINE:") != std::string::npos ? lines[at].find("DEADLINE:") : 0;
    const auto stamp = find_stamp(lines[at], from);
    if (!stamp) throw Error("A agenda mudou fora do Studium. Atualize com r e repita a operação.");
    std::string tail;
    for (const std::string& w : text::split(stamp->tail, ' '))
        if (!w.empty() && w != series.repeat)
            tail += (w[0] == '-' && tail.empty() && stamp->tail.front() == '-' ? "" : " ") + w;
    lines[at].replace(stamp->begin, stamp->end - stamp->begin, write_stamp(series.date, stamp->time, tail));
    store(series.path, lines);
    load();
    const Entry* again = find(series.id);
    if (!again) throw Error("A agenda mudou fora do Studium. Atualize com r e repita a operação.");
    set_properties(*again, {{"REPETE_ATE", series.date.iso()}, {"SERIE_REGRA", series.repeat}});
    load();
    again = find(series.id);
    if (again && !again->done && !again->keyword.empty()) toggle_done(*again);
}

bool restamp(std::string& line, Date date) {
    size_t from = 0;
    if (const size_t deadline = line.find("DEADLINE:"); planning(line) && deadline != std::string::npos)
        from = deadline;
    const auto stamp = find_stamp(line, from);
    if (!stamp) return false;
    line.replace(stamp->begin, stamp->end - stamp->begin, write_stamp(date, stamp->time, stamp->tail));
    return true;
}

std::string org_stamp(Date date, std::optional<int> time, char open) { return write_stamp(date, time, {}, open); }

std::optional<Moment> parse_org_moment(std::string_view stamp) {
    // [2027-03-22 seg 10:00] or <...>: the date, and the time when there is one.
    while (!stamp.empty() && (stamp.front() == ' ' || stamp.front() == '\t')) stamp.remove_prefix(1);
    if (stamp.size() < 11 || (stamp[0] != '[' && stamp[0] != '<')) return std::nullopt;
    const std::string_view body =
        stamp.substr(1, stamp.find_first_of("]>") == std::string_view::npos ? 0 : stamp.find_first_of("]>") - 1);
    if (body.size() < 10) return std::nullopt;
    for (size_t k = 0; k < 10; ++k)
        if (k == 4 || k == 7 ? body[k] != '-' : !digit(body[k])) return std::nullopt;
    const int y = std::stoi(std::string(body.substr(0, 4))), m = std::stoi(std::string(body.substr(5, 2))),
              d = std::stoi(std::string(body.substr(8, 2)));
    if (!Date::valid(y, m, d)) return std::nullopt;
    Moment out{Date::from(y, m, d), 0};
    for (const std::string& word : text::split(body.substr(10), ' '))
        if (!word.empty() && digit(word[0]))
            if (const auto t = parse_time(word.substr(0, word.find('-')))) {
                out.minutes = *t;
                break;
            }
    return out;
}

void Agenda::move(const Entry& entry, Date date, std::optional<std::optional<int>> time) {
    int line = 0;
    std::vector<std::string> lines = open_for_edit(entry, line);
    const size_t at = static_cast<size_t>(entry.stamp_line - entry.line + line);
    if (at >= lines.size()) throw Error("A agenda mudou fora do Studium. Atualize com r e repita a operação.");
    std::string& text_line = lines[at];
    size_t from = 0;
    if (const size_t deadline = text_line.find("DEADLINE:"); planning(text_line) && deadline != std::string::npos)
        from = deadline;
    const auto stamp = find_stamp(text_line, from);
    if (!stamp) throw Error("A agenda mudou fora do Studium. Atualize com r e repita a operação.");
    const std::optional<int> new_time = time ? *time : stamp->time;
    text_line.replace(stamp->begin, stamp->end - stamp->begin, write_stamp(date, new_time, stamp->tail));
    store(entry.path, lines);
}

void Agenda::rename(const Entry& entry, std::string_view title, EntryKind kind) {
    const std::string clean = text::trim(title);
    if (clean.empty() || text::has_control(clean)) throw Error("Assunto: use uma única linha, não vazia.");
    int line = 0;
    std::vector<std::string> lines = open_for_edit(entry, line);
    std::string heading(static_cast<size_t>(entry.level), '*');
    const bool task = kind != EntryKind::Note && kind != EntryKind::Event;
    if (!entry.keyword.empty())
        heading += " " + entry.keyword;
    else if (task)
        heading += " TODO";
    heading += " " + clean;
    std::string tags;
    for (const std::string& t : entry.tags) {
        const std::string p = text::plain(t);
        if (p != "entrega" && p != "marco" && p != "reuniao" && p != "nota") tags += t + ":";
    }
    if (const std::string_view own = kind_tag(kind); !own.empty()) tags += std::string(own) + ":";
    if (!tags.empty()) heading += " :" + tags;
    lines[static_cast<size_t>(line)] = heading;
    store(entry.path, lines);
}

void Agenda::remove(const Entry& entry) {
    if (entry.path != kFile) {
        throw Error("Esta entrada pertence a " + entry.path + ". Edite o documento para removê-la.");
    }
    int line = 0;
    std::vector<std::string> lines = open_for_edit(entry, line);
    size_t end = static_cast<size_t>(line) + 1;
    while (end < lines.size()) {
        const int level = heading_level(lines[end]);
        if (level > 0 && level <= entry.level) break;
        ++end;
    }
    // Blank lines before the next section, and the end of file, stay where they are.
    while (end > static_cast<size_t>(line) + 1 && text::trim(lines[end - 1]).empty()) --end;
    lines.erase(lines.begin() + line, lines.begin() + static_cast<long>(end));
    store(entry.path, lines);
}

void Agenda::set_delivery(Date date, std::string_view title) {
    load();
    if (const Entry* current = delivery()) {
        const Entry copy = *current;
        move(copy, date);
    } else {
        add({EntryKind::Delivery, std::string(title), date, {}, {}});
    }
}

std::vector<std::pair<std::string_view, Date>> suggested_milestones(const Nature& nature, Date start, Date delivery) {
    std::vector<std::pair<std::string_view, Date>> out;
    const int span = delivery - start;
    if (span < static_cast<int>(nature.plan.size()) * 3) return out;  // too short to be worth planning
    Date previous = start;
    for (const Milestone& m : nature.plan) {
        Date d = start + span * m.percent / 100;
        if (d.weekday() >= 5) d = d - (d.weekday() - 4);
        if (d <= previous || d >= delivery) continue;
        out.emplace_back(m.title, d);
        previous = d;
    }
    return out;
}

QuickEntry parse_quick_entry(std::string_view input, Date today) {
    std::vector<std::string> words;
    for (std::string& w : text::split(text::trim(input), ' '))
        if (!w.empty()) words.push_back(std::move(w));
    QuickEntry out;
    const auto drop_links = [&] {
        while (words.size() > 1) {
            const std::string w = text::plain(words.back());
            if (w != "as" && w != "em" && w != "dia" && w != "no" && w != "na" && w != "ate" && w != "para" && w != "-")
                break;
            words.pop_back();
        }
    };
    for (int pass = 0; pass < 2; ++pass) {
        if (!out.time && words.size() > 1) {
            if (const auto t = parse_time(words.back())) {
                out.time = t;
                words.pop_back();
                drop_links();
            }
        }
        if (!out.date) {
            for (size_t n = std::min<size_t>(5, words.size() > 1 ? words.size() - 1 : 0); n >= 1; --n) {
                std::string tail;
                for (size_t i = words.size() - n; i < words.size(); ++i) tail += (tail.empty() ? "" : " ") + words[i];
                if (const auto d = Date::parse(tail, today)) {
                    out.date = d;
                    words.resize(words.size() - n);
                    drop_links();
                    break;
                }
            }
        }
    }
    out.title = text::join(words, " ");
    if (text::starts_with(text::plain(out.title), "reuniao")) out.kind = EntryKind::Meeting;
    return out;
}

}  // namespace studium
