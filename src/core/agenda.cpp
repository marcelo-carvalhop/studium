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
    if (rest.size() > 4 && rest[0] == '[' && rest[1] == '#' && rest[3] == ']')
        rest = text::trim(std::string_view(rest).substr(4));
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
        bool drawer = false;
        for (size_t k = i + 1; k < lines.size() && heading_level(lines[k]) == 0; ++k) {
            const std::string t = text::trim(lines[k]);
            if (t.empty()) continue;
            if (t == ":END:") {
                drawer = false;
                continue;
            }
            if (t.size() > 2 && t.front() == ':' && t.back() == ':' && t.find(' ') == std::string::npos) {
                drawer = true;
                continue;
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

std::vector<Entry> Agenda::on(Date day) const {
    std::vector<Entry> out;
    for (const Entry& e : entries_)
        if (e.date == day) out.push_back(e);
    return out;
}

std::vector<Entry> Agenda::upcoming(Date from) const {
    std::vector<Entry> out;
    for (const Entry& e : entries_)
        if (e.late(from)) out.push_back(e);
    for (const Entry& e : entries_)
        if (!e.done && e.date >= from) out.push_back(e);
    return out;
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
        if (e.kind == EntryKind::Delivery) found = &e;  // the last one is the final deadline
    return found;
}

int Agenda::open_count() const {
    return static_cast<int>(std::count_if(entries_.begin(), entries_.end(), [](const Entry& e) { return e.open(); }));
}

int Agenda::late_count(Date today) const {
    return static_cast<int>(
        std::count_if(entries_.begin(), entries_.end(), [&](const Entry& e) { return e.late(today); }));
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

void Agenda::add(const NewEntry& entry) {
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
    const std::string stamp = write_stamp(entry.date, entry.time);
    if (entry.kind == EntryKind::Delivery || entry.kind == EntryKind::Milestone ||
        (entry.kind == EntryKind::Task && entry.deadline))
        block.push_back("DEADLINE: " + stamp);
    else if (entry.kind == EntryKind::Task)
        block.push_back("SCHEDULED: " + stamp);
    else
        block.push_back(stamp);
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

}  // namespace studium
