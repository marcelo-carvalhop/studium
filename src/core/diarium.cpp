#include "core/diarium.hpp"

#include "core/espaco.hpp"

#include <algorithm>
#include <tuple>
#include <cctype>
#include <cstdlib>
#include <map>
#include <mutex>
#include <set>

#include "base/files.hpp"
#include "base/text.hpp"
#include "core/bibliotheca.hpp"
#include "core/markup.hpp"
#include "core/notae.hpp"
#include "core/workspace.hpp"

namespace studium::diarium {

namespace {

bool digits(std::string_view s) {
    return !s.empty() && std::all_of(s.begin(), s.end(), [](char c) { return c >= '0' && c <= '9'; });
}

// "2026-12-22" at the start of a file name.
std::optional<Date> name_date(std::string_view name) {
    if (name.size() < 14 || name[4] != '-' || name[7] != '-' || !digits(name.substr(0, 4)) ||
        !digits(name.substr(5, 2)) || !digits(name.substr(8, 2)))
        return std::nullopt;
    const int y = std::stoi(std::string(name.substr(0, 4))), m = std::stoi(std::string(name.substr(5, 2))),
              d = std::stoi(std::string(name.substr(8, 2)));
    if (!Date::valid(y, m, d)) return std::nullopt;
    return Date::from(y, m, d);
}

std::string year_folder(Date d) { return std::string(kFolder) + "/" + std::to_string(d.year()); }

void make_folder(const Workspace& w, const std::string& relative) {
    files::make_directories(folder(w), 0700);  // a diary is read by its author alone
    files::make_directories(files::safe(w.root(), relative), 0700);
}

std::vector<std::string> tags_of(std::string_view content) {
    std::vector<std::string> words;
    for (const std::string& line : text::lines(content.substr(0, std::min<size_t>(content.size(), 4096)))) {
        const std::string t = text::trim(line);
        if (!text::starts_with(text::fold(t), "#+filetags:")) continue;
        for (const std::string& w : text::split(text::trim(t.substr(11)), ':'))
            if (!text::trim(w).empty()) words.push_back(text::trim(w));
        break;
    }
    return words;
}

// An Org tag holds letters, digits and _ @ # %: "CAN-FD" is written CAN_FD.
std::string org_tag(std::string_view word) {
    std::string out;
    for (const char ch : word) {
        const auto u = static_cast<unsigned char>(ch);
        if (u >= 0x80 || std::isalnum(u) || ch == '_' || ch == '@' || ch == '#' || ch == '%')
            out += ch;
        else if (!out.empty() && out.back() != '_')
            out += '_';
    }
    while (!out.empty() && out.back() == '_') out.pop_back();
    return out;
}

int occurrences(std::string_view s, std::string_view what) {
    int n = 0;
    for (size_t at = s.find(what); at != std::string_view::npos; at = s.find(what, at + what.size())) ++n;
    return n;
}

int project_links(std::string_view s) {
    int n = 0;
    for (size_t at = s.find("[[file:"); at != std::string_view::npos; at = s.find("[[file:", at + 7)) {
        const size_t end = s.find(']', at);
        if (end != std::string_view::npos && s.substr(at, end - at).find("Proiecta/") != std::string_view::npos) ++n;
    }
    return n;
}

Entry read_entry(const Workspace& w, const std::string& path, const files::Entry& e) {
    // Reading every entry at each refresh would cost a disk read per entry: unchanged files come from memory.
    struct Cached {
        long long modified;
        uintmax_t size;
        Entry entry;
    };
    static std::mutex lock;
    static std::map<std::string, Cached> cache;
    const std::string full = files::safe(w.root(), path);
    {
        std::lock_guard<std::mutex> guard(lock);
        const auto it = cache.find(full);
        if (it != cache.end() && it->second.modified == e.modified && it->second.size == e.size)
            return it->second.entry;
    }
    Entry out;
    out.path = path;
    out.date = *name_date(files::name(path));
    out.day_page = files::name(path).size() == 14;  // "AAAA-MM-DD.org"
    out.modified = e.modified;
    const std::string raw = files::read(full);
    const genres::Header h = genres::read_header(raw);
    out.title = h.title.empty() ? day_title(out.date) : h.title;
    const genres::Genre* g = genres::find(h.form);
    out.genre = g ? std::string(g->key) : "diario";
    out.tags = tags_of(raw);
    out.words = count_words(raw);
    out.citations = occurrences(raw, "[cite:");
    out.links = project_links(raw);
    std::lock_guard<std::mutex> guard(lock);
    if (cache.size() > 20000) cache.clear();
    cache[full] = {e.modified, e.size, out};
    return out;
}

// A path written in an entry, relative to the entry's folder, as a path relative to the workspace.
std::optional<std::string> from_entry(const Workspace& w, std::string_view entry, std::string_view written) {
    if (written.empty() || written.front() == '/' || written.find("://") != std::string_view::npos) return std::nullopt;
    const std::string joined = files::normalize(files::join(files::parent(entry), written));
    if (joined.empty() || text::starts_with(joined, "..")) return std::nullopt;
    try {
        files::safe(w.root(), joined);
    } catch (const std::exception&) {
        return std::nullopt;
    }
    return joined;
}

std::string surname(const std::string& one) {
    const std::string t = text::trim(one);
    if (t.size() >= 2 && t.front() == '{' && t.back() == '}') return t.substr(1, t.size() - 2);
    if (const size_t comma = t.find(','); comma != std::string::npos) return text::trim(t.substr(0, comma));
    const size_t space = t.rfind(' ');
    return space == std::string::npos ? t : t.substr(space + 1);
}

// "LAMPORT", "DAVIS; BURNS", "SILVA et al.": the author part of an ABNT author-date citation.
std::string authors(const Reference& r) {
    std::vector<std::string> names;
    std::string left = r.author;
    while (!text::trim(left).empty()) {
        const size_t at = left.find(" and ");
        names.push_back(text::upper(surname(left.substr(0, at))));
        left = at == std::string::npos ? "" : left.substr(at + 5);
    }
    if (names.empty()) return text::upper(text::clip(r.title, 30));
    if (names.size() > 3) return names.front() + " et al.";
    return text::join(names, "; ");
}

void check_entry(std::string_view path) {
    if (!entry_path(path)) throw Error("Entrada do diário inválida: " + std::string(path) + ".");
}

Result changed(std::string message, std::string open = {}) {
    Result r;
    r.changed = true;
    r.message = std::move(message);
    r.open = std::move(open);
    return r;
}

std::string open_address(const std::string& path) { return "diario-entrada/" + path.substr(kFolder.size() + 1); }

std::optional<Date> parse_day(std::string_view typed) {
    if (text::trim(typed).empty()) return Moment::now().date;
    return day(typed, Moment::now().date);
}

}  // namespace

std::string folder(const Workspace& w) { return files::join(w.root(), kFolder); }

std::optional<Date> day(std::string_view typed, Date today) {
    const auto read = Date::parse(text::trim(typed), today);
    if (!read || *read <= today) return read;
    const std::string t = text::plain(text::trim(typed));
    const long numbers = std::count_if(t.begin(), t.end(), [](char c) { return c >= '0' && c <= '9'; });
    const bool day_month =
        !t.empty() && t[0] >= '0' && t[0] <= '9' && numbers <= 4 && t.find_first_of("/ -.") != std::string::npos;
    if (!day_month) return read;
    const auto earlier = Date::parse(text::trim(typed), today.add_months(-12));
    return earlier && *earlier <= today ? earlier : read;
}

std::string day_title(Date d) {
    std::string weekday(weekday_name(d.weekday()));
    if (!weekday.empty()) weekday[0] = static_cast<char>(weekday[0] - 'a' + 'A');
    return weekday + ", " + std::to_string(d.day()) + " de " + std::string(month_name(d.month())) + " de " +
           std::to_string(d.year());
}

bool entry_path(std::string_view p) {
    if (!text::starts_with(p, "Diarium/") || files::extension(p) != ".org") return false;
    const std::string_view rest = p.substr(8);
    if (rest.size() < 5 || rest[4] != '/' || !digits(rest.substr(0, 4))) return false;
    const std::string_view name = rest.substr(5);
    if (name.find('/') != std::string_view::npos) return false;
    const auto d = name_date(name);
    if (!d || std::to_string(d->year()) != rest.substr(0, 4)) return false;
    if (name.size() == 14) return true;  // the page of the day
    if (name[10] != '-') return false;
    const std::string_view slug = name.substr(11, name.size() - 15);
    return !slug.empty() && std::all_of(slug.begin(), slug.end(), [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-';
    });
}

std::vector<Entry> entries(const Workspace& w) {
    std::vector<Entry> out;
    const std::string root = folder(w);
    for (const files::Entry& year : files::list(root)) {
        if (!year.directory || year.link || year.name.size() != 4 || !digits(year.name)) continue;
        for (const files::Entry& e : files::list(files::join(root, year.name))) {
            const std::string path = std::string(kFolder) + "/" + year.name + "/" + e.name;
            if (!e.regular || e.link || !entry_path(path) || e.size > files::kMaxText) continue;
            out.push_back(read_entry(w, path, e));
        }
    }
    std::sort(out.begin(), out.end(), [](const Entry& a, const Entry& b) {
        if (a.date != b.date) return a.date > b.date;
        if (a.day_page != b.day_page) return a.day_page;
        return a.path < b.path;
    });
    return out;
}

std::optional<Entry> find(const Workspace& w, std::string_view what) {
    const std::string t = text::trim(what);
    if (t.empty()) return std::nullopt;
    const std::vector<Entry> all = entries(w);
    if (files::extension(t) == ".org") {
        for (const Entry& e : all)
            if (e.path == t || e.path.substr(8) == t || files::name(e.path) == t) return e;
        return std::nullopt;
    }
    if (const auto d = day(t, Moment::now().date)) {
        for (const Entry& e : all)
            if (e.date == *d && e.day_page) return e;
        for (const Entry& e : all)
            if (e.date == *d) return e;
    }
    return std::nullopt;
}

Created create(const Workspace& w, Date day, std::string_view raw_title, const genres::Genre& genre,
               std::string_view tags) {
    const std::string title = single_line(raw_title, "Título", 160, true);
    std::string clean_tags = single_line(tags, "Etiquetas", 160, true);
    for (char& ch : clean_tags)
        if (ch == ',' || ch == ';') ch = ' ';
    const std::string dir = year_folder(day);
    std::string path = dir + "/" + day.iso() + ".org";
    if (!title.empty()) {
        std::string slug = text::slug(title);
        if (slug.size() > 50) slug.resize(50);
        while (!slug.empty() && slug.back() == '-') slug.pop_back();
        if (slug.empty()) slug = "entrada";
        path = dir + "/" + day.iso() + "-" + slug + ".org";
        for (int n = 2; files::exists(files::safe(w.root(), path)); ++n)
            path = dir + "/" + day.iso() + "-" + slug + "-" + std::to_string(n) + ".org";
    } else if (files::exists(files::safe(w.root(), path))) {
        return {path, true};
    }
    make_folder(w, dir);
    std::string head = "#+TITLE: " + (title.empty() ? day_title(day) : title) + "\n#+DATE: " + day.iso() +
                       "\n#+STUDIUM_FORMATO: " + std::string(genre.key) + "\n";
    std::vector<std::string> written;
    for (const std::string& t : text::words(clean_tags))
        if (const std::string tag = org_tag(t);
            !tag.empty() && std::find(written.begin(), written.end(), tag) == written.end())
            written.push_back(tag);
    if (!written.empty()) head += "#+FILETAGS: :" + text::join(written, ":") + ":\n";
    head += "#+STUDIUM_VISIBILITY: private\n\n";
    files::write_new(files::safe(w.root(), path), head + genres::skeleton(genre));
    return {path, false};
}

namespace {
// The kind of document of a BibTeX entry, in the words of ABNT: "artigo", "livro", "tese".
std::string document_kind(std::string_view type) {
    static const std::map<std::string, std::string, std::less<>> kinds = {
        {"article", "artigo"},        {"book", "livro"},
        {"inbook", "capítulo"},       {"incollection", "capítulo"},
        {"inproceedings", "evento"},  {"conference", "evento"},
        {"proceedings", "anais"},     {"phdthesis", "tese"},
        {"thesis", "tese"},           {"mastersthesis", "dissertação"},
        {"techreport", "relatório"},  {"report", "relatório"},
        {"manual", "manual"},         {"online", "página web"},
        {"electronic", "página web"}, {"www", "página web"},
        {"misc", "documento"},        {"unpublished", "inédito"},
        {"patent", "patente"},        {"dataset", "dados"},
        {"software", "software"},     {"standard", "norma"}};
    const auto it = kinds.find(text::fold(type));
    return it == kinds.end() ? (type.empty() ? std::string("documento") : text::fold(type)) : it->second;
}
}  // namespace

std::vector<Material> materials(const Workspace& w) {
    std::vector<Material> out;
    std::vector<Project> projects;
    try {
        projects = w.projects();
    } catch (const std::exception&) {
        return out;
    }
    for (const Project& p : projects) {
        try {
            std::set<std::string> retired;
            for (const bib::Record& b : bib::list(w, p.id))
                if (b.retired()) retired.insert(b.key);
            const std::string bib = "Proiecta/" + p.id + "/Bibliotheca/referencias.bib";
            for (const Reference& r : w.references(p.id)) {
                if (retired.count(r.key)) continue;
                Material m;
                m.id = p.id + "/@" + r.key;
                m.project = p.id;
                m.kind = "referência";
                m.form = document_kind(r.type);
                m.title = r.title.empty() ? r.key : r.title;
                m.detail = "(" + authors(r) + ", " + (r.year.empty() ? "s.d." : r.year) + ")";
                m.target = bib;
                m.key = r.key;
                out.push_back(std::move(m));
            }
            for (const notae::Note& n : notae::list(w, p.id)) {
                if (n.legacy || n.archived || n.missing || n.format != "org") continue;
                Material m;
                m.id = p.id + "/nota/" + n.id;
                m.project = p.id;
                m.quotation = n.type == "citacao" && !n.reference.empty();
                m.kind = m.quotation ? "citação" : text::fold(notae::type_label(n.type));
                m.form = m.kind;
                m.title = n.title;
                m.detail = n.reference.empty() ? notae::state_label(n.epistemic) : "@" + n.reference;
                m.target = "Proiecta/" + p.id + "/" + n.path;
                m.key = n.reference;
                m.page = n.page;
                out.push_back(std::move(m));
            }
        } catch (const std::exception&) {
            continue;  // a project that cannot be read offers nothing; the others still do
        }
    }
    std::stable_sort(out.begin(), out.end(), [](const Material& a, const Material& b) {
        const int x = a.kind == "referência" ? 0 : 1, y = b.kind == "referência" ? 0 : 1;
        if (a.project != b.project) return a.project < b.project;
        if (x != y) return x < y;
        return text::plain(a.title) < text::plain(b.title);
    });
    return out;
}

std::optional<Material> material(const Workspace& w, std::string_view id) {
    for (Material& m : materials(w))
        if (m.id == id) return std::move(m);
    return std::nullopt;
}

Insertion insertion(const Workspace& w, const Material& m, std::string_view entry) {
    check_entry(entry);
    const std::string from = files::parent(entry);
    Insertion out;
    const std::string bib = "Proiecta/" + m.project + "/Bibliotheca/referencias.bib";
    if (m.kind == "referência") {
        out.text = "[cite:@" + m.key + "]";
        out.bibliography = "#+BIBLIOGRAPHY: " + files::relative(from, bib);
        return out;
    }
    if (m.quotation) {
        std::string body = text::trim(notae::publishable(files::read(files::safe(w.root(), m.target)), "org"));
        out.text =
            "#+BEGIN_QUOTE\n" + body + "\n[cite:@" + m.key + (m.page.empty() ? "" : " " + m.page) + "]\n#+END_QUOTE\n";
        out.bibliography = "#+BIBLIOGRAPHY: " + files::relative(from, bib);
        return out;
    }
    out.text = "[[file:" + files::relative(from, m.target) + "][" + m.title + "]]";
    return out;
}

void insert(const Workspace& w, std::string_view entry, const Material& m, int line) {
    check_entry(entry);
    const std::string full = files::safe(w.root(), entry);
    if (!files::is_file(full)) throw Error("Entrada ausente: " + std::string(entry) + ".");
    const files::Loaded before = files::load_for_change(full);
    std::string raw = before.bytes;
    const Insertion in = insertion(w, m, entry);
    const genres::Header h = genres::read_header(raw);
    // Byte offset of the line, never inside the header.
    const auto offset = [&](int wanted) {
        size_t at = 0;
        for (int n = 1; n < wanted && at < raw.size(); ++n) {
            const size_t next = raw.find('\n', at);
            if (next == std::string::npos) return raw.size();
            at = next + 1;
        }
        return at;
    };
    const bool block = in.text.find('\n') != std::string::npos;
    if (line <= 0 || offset(line) >= raw.size()) {
        if (!raw.empty() && raw.back() != '\n') raw += '\n';
        raw += (block ? "\n" : "") + in.text + (block ? "" : "\n");
    } else {
        raw.insert(offset(std::max(line, h.body_line)), in.text + (in.text.back() == '\n' ? "" : "\n"));
    }
    if (!in.bibliography.empty()) {
        bool present = false;
        for (const std::string& b : genres::read_header(raw).bibliographies)
            present = present || "#+BIBLIOGRAPHY: " + b == in.bibliography;
        if (!present) {
            const size_t at = offset(genres::read_header(raw).body_line);
            raw.insert(at, in.bibliography + "\n");
        }
    }
    files::replace(full, raw, before);
}

int complete(const Workspace& w, std::string_view entry) {
    check_entry(entry);
    const std::string full = files::safe(w.root(), entry);
    if (!files::is_file(full)) throw Error("Entrada ausente: " + std::string(entry) + ".");
    const files::Loaded before = files::load_for_change(full);
    std::string raw = before.bytes;
    std::set<std::string> named;
    for (const std::string& written : genres::read_header(raw).bibliographies)
        if (const auto path = from_entry(w, entry, written)) named.insert(*path);
    std::set<std::string> known;
    for (const std::string& path : named)
        for (const Reference& r : parse_bibtex(files::read(files::safe(w.root(), path)))) known.insert(r.key);
    std::vector<std::string> lines;
    for (const std::string& key : markup::cited_keys(raw, false)) {
        if (known.count(key)) continue;
        for (const Project& p : w.projects()) {
            const auto refs = w.references(p.id);
            if (std::none_of(refs.begin(), refs.end(), [&](const Reference& r) { return r.key == key; })) continue;
            const std::string bib = "Proiecta/" + p.id + "/Bibliotheca/referencias.bib";
            if (named.insert(bib).second)
                lines.push_back("#+BIBLIOGRAPHY: " + files::relative(files::parent(entry), bib));
            for (const Reference& r : refs) known.insert(r.key);
            break;
        }
    }
    if (lines.empty()) return 0;
    const int body = genres::read_header(raw).body_line;
    size_t at = 0;
    for (int n = 1; n < body && at < raw.size(); ++n) {
        const size_t next = raw.find('\n', at);
        at = next == std::string::npos ? raw.size() : next + 1;
    }
    if (at == raw.size() && !raw.empty() && raw.back() != '\n') raw += '\n', at = raw.size();
    raw.insert(at, text::join(lines, "\n") + "\n");
    files::replace(full, raw, before);
    return int(lines.size());
}

Citations::Citations(const Workspace& w, std::string_view entry) : workspace_(w) {
    const std::string full = files::safe(w.root(), entry);
    for (const std::string& written : genres::read_header(files::read(full)).bibliographies) {
        const auto path = from_entry(w, entry, written);
        if (!path) continue;
        for (Reference& r : parse_bibtex(files::read(files::safe(w.root(), *path))))
            references_.emplace(r.key, std::move(r));  // the first bibliography that names a key wins
    }
}

std::string Citations::operator()(std::string_view group) const {
    std::vector<std::string> parts;
    for (const std::string& raw : text::split(group, ';')) {
        const size_t at = raw.find('@');
        if (at == std::string::npos) continue;
        size_t end = at + 1;
        while (end < raw.size() &&
               (markup::is_word(raw[end]) || std::string_view(".:/-").find(raw[end]) != std::string_view::npos))
            ++end;
        std::string key = raw.substr(at + 1, end - at - 1);
        while (!key.empty() && (key.back() == '.' || key.back() == ':')) key.pop_back();
        std::string locator = text::trim(raw.substr(end));
        if (!locator.empty() && locator.front() == ',') locator = text::trim(locator.substr(1));
        auto it = references_.find(key);
        if (it == references_.end()) {
            if (!scanned_) {
                scanned_ = true;
                try {
                    for (const Project& p : workspace_.projects())
                        for (Reference& r : workspace_.references(p.id)) everywhere_.emplace(r.key, std::move(r));
                } catch (const std::exception&) {}
            }
            it = everywhere_.find(key);
            if (it == everywhere_.end())
                it = references_.end();
            else
                borrowed_.insert(key);
        }
        std::string part = it == references_.end()
                               ? "@" + key
                               : authors(it->second) + ", " + (it->second.year.empty() ? "s.d." : it->second.year);
        if (!locator.empty()) part += ", " + locator;
        parts.push_back(part);
    }
    return parts.empty() ? std::string() : "(" + text::join(parts, "; ") + ")";
}

Agenda agenda(const Workspace& w) {
    Agenda a(folder(w));
    a.load();
    return a;
}

}  // namespace studium::diarium

namespace studium::diarium {

namespace {

std::string need_entry_path(const Workspace& w, std::string_view what) {
    const auto e = find(w, what);
    if (!e) throw Error("Entrada não encontrada: " + std::string(what) + ". Consulte: studium diario lista");
    return e->path;
}

const genres::Genre& need_genre(std::string_view word, std::string_view fallback) {
    const genres::Genre* g = genres::find(word.empty() ? fallback : word);
    if (!g) throw Error("Formato desconhecido: " + std::string(word) + ". Consulte: studium scriptorium formatos");
    return *g;
}

Result written(const Workspace& w, const Created& made, const Arguments& a) {
    Result r = changed(std::string(made.existed ? "Entrada do dia: " : "Entrada criada: ") + made.path,
                       open_address(made.path));
    r.json = Json::object()
                 .set("arquivo", made.path)
                 .set("caminho", files::safe(w.root(), made.path))
                 .set("criada", !made.existed);
    if (a.has("editar")) {
        r.write = files::safe(w.root(), made.path);
        r.open.clear();
    }
    return r;
}

Agenda personal(const Workspace& w) {
    const std::string file = files::join(folder(w), std::string(Agenda::kFile));
    if (!files::exists(file)) {
        make_folder(w, std::string(kFolder) + "/Agenda");
        files::write_new(file, "#+TITLE: Agenda pessoal\n#+STUDIUM_VISIBILITY: private\n\n* Planejamento\n");
    }
    return agenda(w);
}

const studium::Entry& need_note(const Agenda& a, std::string_view id) {
    const studium::Entry* e = a.find(id);
    if (!e) throw Error("Nota não encontrada: " + std::string(id) + ". Consulte: studium diario nota lista");
    return *e;
}

Result entry_list(Context& c, const Arguments& a) {
    Result r;
    r.heads = {"Data", "Formato", "Título", "Palavras", "Etiquetas", "Arquivo"};
    r.json = Json::array();
    // A period (DIA-001): --de and --ate, or the week, the month or the year of --data (today by default).
    const Date today = Moment::now().date;
    std::optional<Date> from, to;
    if (a.has("periodo")) {
        const std::optional<Date> d = a.has("data") ? day(a.get("data"), today) : today;
        if (!d) throw UsageError("Data não reconhecida: " + a.get("data") + ".");
        std::tie(from, to) = period(a.get("periodo"), *d);
    }
    if (a.has("de") && !(from = day(a.get("de"), today)))
        throw UsageError("Data não reconhecida: " + a.get("de") + ".");
    if (a.has("ate") && !(to = day(a.get("ate"), today)))
        throw UsageError("Data não reconhecida: " + a.get("ate") + ".");
    std::set<std::string> members;
    if (a.has("colecao"))
        for (const std::string& m : collection_members(c.workspace, a.get("colecao"))) members.insert(m);
    long words = 0;
    std::optional<Date> last;
    for (const Entry& e : entries(c.workspace)) {
        if (from && e.date < *from) continue;
        if (to && e.date > *to) continue;
        if (a.has("colecao") && !members.count(e.path)) continue;
        if (a.has("ano") && std::to_string(e.date.year()) != a.get("ano")) continue;
        if (a.has("formato") && e.genre != need_genre(a.get("formato"), "diario").key) continue;
        if (a.has("etiqueta") && std::none_of(e.tags.begin(), e.tags.end(), [&](const std::string& t) {
                return text::plain(t) == text::plain(a.get("etiqueta"));
            }))
            continue;
        const genres::Genre* g = genres::find(e.genre);
        Json tags = Json::array();
        for (const std::string& t : e.tags) tags.push(t);
        words += e.words;
        if (!last || e.date > *last) last = e.date;
        r.rows.push_back({e.date.br(), std::string(g ? g->brief : "diário"), e.title, std::to_string(e.words),
                          text::join(e.tags, ", "), e.path});
        r.json.push(Json::object()
                        .set("data", e.date.iso())
                        .set("formato", e.genre)
                        .set("titulo", e.title)
                        .set("palavras", static_cast<long long>(e.words))
                        .set("citacoes", e.citations)
                        .set("ligacoes", e.links)
                        .set("etiquetas", tags)
                        .set("arquivo", e.path)
                        .set("caminho", files::safe(c.workspace.root(), e.path)));
    }
    const bool bounded = from || to;
    if (r.rows.empty())
        r.message = bounded ? "Nenhuma entrada " + (from ? "de " + from->br() + " " : std::string()) +
                                  (to ? "a " + to->br() : std::string()) + "."
                            : "Nenhuma entrada. Comece com: studium diario hoje --editar";
    else
        r.message = text::count(static_cast<long>(r.rows.size()), "entrada", "entradas") + ", " +
                    text::count(words, "palavra", "palavras") + "; a última em " + last->br() + ".";
    return r;
}

Result material_list(Context& c, const Arguments& a) {
    Result r;
    r.heads = {"Projeto", "Tipo", "Título", "Detalhe", "Identificador"};
    r.json = Json::array();
    const std::string year = std::to_string(Moment::now().date.year());
    const std::string sample = std::string(kFolder) + "/" + year + "/" + year + "-01-01.org";
    for (const Material& m : materials(c.workspace)) {
        if (a.has("projeto") && m.project != a.get("projeto")) continue;
        if (a.has("tipo") && text::plain(m.kind) != text::plain(a.get("tipo"))) continue;
        r.rows.push_back({m.project, m.kind, m.title, m.detail, m.id});
        // Every entry sits one folder below Diarium/: the same insertion serves all of them.
        const Insertion in = insertion(c.workspace, m, sample);
        r.json.push(Json::object()
                        .set("id", m.id)
                        .set("projeto", m.project)
                        .set("tipo", m.kind)
                        .set("titulo", m.title)
                        .set("detalhe", m.detail)
                        .set("insercao", in.text)
                        .set("bibliografia", in.bibliography));
    }
    if (r.rows.empty()) r.message = "Nenhum material: referências e notas dos projetos aparecem aqui.";
    return r;
}

Result note_list(Context& c, const Arguments& a) {
    const Agenda ag = agenda(c.workspace);
    Result r;
    r.heads = {"Id", "Data", "Hora", "Assunto", "Arquivo"};
    r.json = Json::array();
    const Date today = Moment::now().date;
    for (const studium::Entry& e : ag.entries()) {
        if (!a.has("todas") && e.date < today) continue;
        r.rows.push_back({e.id, e.date.br(), e.time ? format_time(*e.time) : "", e.title, e.path});
        r.json.push(Json::object()
                        .set("id", e.id)
                        .set("data", e.date.iso())
                        .set("hora", e.time ? format_time(*e.time) : "")
                        .set("assunto", e.title)
                        .set("arquivo", std::string(kFolder) + "/" + e.path)
                        .set("linha", e.line + 1));
    }
    if (r.rows.empty())
        r.message = "Nenhuma nota adiante. Exemplo: studium diario nota nova \"Ligar para a editora\" 28/12";
    return r;
}

}  // namespace

Filter parse_filter(std::string_view typed, Date today) {
    Filter f;
    f.typed = text::trim(typed);
    for (const std::string& raw : text::split(typed, ';')) {
        const std::string part = text::trim(raw);
        if (part.empty()) continue;
        const size_t equals = part.find('=');
        if (equals == std::string::npos) {
            for (const std::string& w : text::words(part))
                if (const std::string folded = text::plain(w); !folded.empty()) f.words.push_back(folded);
            continue;
        }
        const std::string key = text::plain(text::trim(part.substr(0, equals)));
        const std::string value = text::trim(part.substr(equals + 1));
        if (key == "etiqueta" || key == "etiquetas") {
            f.tag = value;
        } else if (key == "formato") {
            const genres::Genre* g = genres::find(value);
            if (!g) throw Error("Formato desconhecido: " + value + ".");
            f.genre = std::string(g->key);
        } else if (key == "ano") {
            f.year = std::atoi(value.c_str());
            if (f.year < 1900 || f.year > 2999) throw Error("Ano: use quatro algarismos.");
        } else if (key == "de" || key == "ate") {
            const auto d = day(value, today);
            if (!d) throw Error("Data não reconhecida: " + value + ".");
            (key == "de" ? f.from : f.to) = d;
        } else if (key == "busca" || key == "texto") {
            for (const std::string& w : text::words(value)) f.words.push_back(text::plain(w));
        } else if (key == "colecao") {
            f.collection = text::fold(value);
        } else {
            throw Error("Campo do filtro desconhecido: " + key + ". Use etiqueta, formato, ano, de, ate ou colecao.");
        }
    }
    return f;
}

std::vector<Hit> search(const Workspace& w, const Filter& f) {
    std::vector<Hit> out;
    std::set<std::string> members;
    if (!f.collection.empty())
        for (const std::string& m : collection_members(w, f.collection)) members.insert(m);
    for (const Entry& e : entries(w)) {
        if (!f.collection.empty() && !members.count(e.path)) continue;
        if (!f.genre.empty() && e.genre != f.genre) continue;
        if (f.year && e.date.year() != f.year) continue;
        if (f.from && e.date < *f.from) continue;
        if (f.to && *f.to < e.date) continue;
        if (!f.tag.empty() && std::none_of(e.tags.begin(), e.tags.end(),
                                           [&](const std::string& t) { return text::plain(t) == text::plain(f.tag); }))
            continue;
        Hit hit{e, {}};
        if (!f.words.empty()) {
            const std::string raw = files::read(files::safe(w.root(), e.path));
            const std::string folded = text::plain(e.title) + "\n" + text::plain(raw);
            if (!std::all_of(f.words.begin(), f.words.end(),
                             [&](const std::string& word) { return folded.find(word) != std::string::npos; }))
                continue;
            const genres::Header h = genres::read_header(raw);
            int n = 0;
            for (const std::string& line : text::lines(raw)) {
                if (++n < h.body_line) continue;
                if (text::plain(line).find(f.words.front()) != std::string::npos) {
                    hit.line = text::clip(text::trim(line), 160);
                    break;
                }
            }
        }
        out.push_back(std::move(hit));
    }
    return out;
}

std::vector<Part> parts(const std::string& content, const std::string& title) {
    std::vector<Part> out;
    const std::vector<std::string> lines = text::lines(content);
    const genres::Header h = genres::read_header(content);
    const int last = static_cast<int>(lines.size());
    if (h.body_line <= last) out.push_back({title, h.body_line, last});
    for (int i = h.body_line; i <= last; ++i) {
        const std::string& line = lines[static_cast<size_t>(i - 1)];
        size_t stars = 0;
        while (stars < line.size() && line[stars] == '*') ++stars;
        if (!stars || stars >= line.size() || line[stars] != ' ') continue;
        int end = last;
        for (int j = i + 1; j <= last; ++j) {
            const std::string& next = lines[static_cast<size_t>(j - 1)];
            size_t level = 0;
            while (level < next.size() && next[level] == '*') ++level;
            if (level && level <= stars && level < next.size() && next[level] == ' ') {
                end = j - 1;
                break;
            }
        }
        out.push_back({text::trim(line.substr(stars)), i, end});
    }
    return out;
}

std::vector<std::string> taken(const std::string& content) {
    std::vector<std::string> out;
    int n = 0;
    const genres::Header h = genres::read_header(content);
    for (const std::string& line : text::lines(content)) {
        if (++n >= h.body_line) break;
        const std::string t = text::trim(line);
        if (text::starts_with(text::fold(t), "#+studium_levado:")) out.push_back(text::trim(t.substr(17)));
    }
    return out;
}

namespace {
std::vector<Command> base_commands();
}  // namespace

std::vector<Command> commands() {
    std::vector<Command> all = base_commands();
    std::vector<Command> more = personal_commands();
    all.insert(all.end(), std::make_move_iterator(more.begin()), std::make_move_iterator(more.end()));
    return all;
}

namespace {

std::vector<Command> base_commands() {
    return {
        {"diario hoje",
         "",
         "",
         "Abre a página de hoje no diário pessoal, criando-a na primeira vez",
         {{"editar", "", "", "abre no editor"}, {"formato", "", "<formato>", "forma da página; diário por padrão"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             return written(c.workspace,
                            create(c.workspace, Moment::now().date, "", need_genre(a.get("formato"), "diario")), a);
         }},
        {"diario nova",
         "diario novo;diario entrada",
         "[título]",
         "Cria uma entrada no diário: página do dia, ensaio, conto, poema",
         {{"data", "", "<data>", "dia da entrada; hoje por padrão"},
          {"formato", "", "<formato>", "diario, ensaio, conto, poema, texto"},
          {"etiquetas", "", "<lista>", "etiquetas separadas por vírgulas ou espaços"},
          {"editar", "", "", "abre no editor"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const auto day = parse_day(a.get("data"));
             if (!day) throw Error("Data não reconhecida: " + a.get("data") + ". Exemplos: 22/12, ontem, sexta.");
             return written(
                 c.workspace,
                 create(c.workspace, *day, a.rest(), need_genre(a.get("formato"), "diario"), a.get("etiquetas")), a);
         }},
        {"diario busca",
         "diario procura",
         "[palavras]",
         "Procura no diário: palavras do título ou do texto, e campos como etiqueta=leitura",
         {{"etiqueta", "", "<palavra>", "só uma etiqueta"},
          {"formato", "", "<formato>", "só um formato"},
          {"ano", "", "<ano>", "só um ano"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             std::string typed = a.rest();
             for (const char* field : {"etiqueta", "formato", "ano"})
                 if (a.has(field)) typed += std::string("; ") + field + "=" + a.get(field);
             const Filter f = parse_filter(typed, Moment::now().date);
             if (f.empty())
                 throw Error("Diga o que procurar: diario busca lamport; ou diario busca --etiqueta leitura.");
             Result r;
             r.heads = {"Data", "Título", "Trecho", "Arquivo"};
             r.json = Json::array();
             for (const Hit& h : search(c.workspace, f)) {
                 r.rows.push_back({h.entry.date.br(), h.entry.title, h.line, h.entry.path});
                 r.json.push(Json::object()
                                 .set("data", h.entry.date.iso())
                                 .set("titulo", h.entry.title)
                                 .set("trecho", h.line)
                                 .set("arquivo", h.entry.path));
             }
             if (r.rows.empty()) r.message = "Nada no diário para: " + f.typed + ".";
             return r;
         }},
        {"diario leva",
         "diario levar",
         "<entrada> <projeto>",
         "Leva uma entrada, ou um trecho dela, a uma nota do projeto; sem --confirmar, diz antes o que acontece",
         {{"secao", "", "<título>", "só a seção com esse título"},
          {"linhas", "", "<a-b>", "só essas linhas do arquivo"},
          {"titulo", "", "<título>", "título da nota; o da entrada ou da seção por padrão"},
          {"tipo", "", "<tipo>", "nota, ensaio ou tecnica"},
          {"vinculo", "", "", "a nota guarda a entrada de onde veio, e a entrada, a nota que fez"},
          {"confirmar", "", "", "leva de fato"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const auto e = find(c.workspace, a.word(0));
             if (!e) throw Error("Entrada não encontrada: " + a.word(0) + ".");
             const std::string project = check_id(a.word(1));
             if (!c.workspace.has_project(project)) throw Error("Projeto não encontrado: " + project + ".");
             const std::string full = files::safe(c.workspace.root(), e->path);
             std::string raw = files::read(full);
             const std::vector<std::string> lines = text::lines(raw);
             std::vector<Part> all =
                 parts(raw, e->day_page && e->title == day_title(e->date) ? "Diário de " + e->date.br() : e->title);
             if (all.empty()) throw Error("A entrada não tem texto para levar.");
             Part chosen = all.front();
             if (a.has("secao")) {
                 const auto it = std::find_if(all.begin() + 1, all.end(), [&](const Part& p) {
                     return text::plain(p.title) == text::plain(a.get("secao"));
                 });
                 if (it == all.end()) throw Error("Seção não encontrada: " + a.get("secao") + ".");
                 chosen = *it;
             } else if (a.has("linhas")) {
                 const std::string span = a.get("linhas");
                 const size_t dash = span.find('-');
                 const int from = std::atoi(span.substr(0, dash).c_str());
                 const int to = dash == std::string::npos ? from : std::atoi(span.substr(dash + 1).c_str());
                 if (from < 1 || to < from || to > static_cast<int>(lines.size()))
                     throw Error("Linhas: use a-b, dentro da entrada.");
                 chosen = {all.front().title, from, to};
             }
             // A few lines cut from the middle may open a block (a poem, a quotation) and not close it, or
             // close one they did not open: the note gets whole blocks, so Org and the exporters read it.
             std::string body;
             std::vector<std::string> open;
             for (int i = chosen.from; i <= chosen.to; ++i) {
                 const std::string& line = lines[static_cast<size_t>(i - 1)];
                 const std::string t = text::fold(text::trim(line));
                 if (text::starts_with(t, "#+studium_")) continue;  // the diary's own lines
                 if (body.empty() && t.empty()) continue;
                 if (text::starts_with(t, "#+begin_")) {
                     open.push_back(
                         t.substr(8, t.find(' ') == std::string::npos ? std::string::npos : t.find(' ') - 8));
                 } else if (text::starts_with(t, "#+end_")) {
                     const auto it = std::find(open.rbegin(), open.rend(), t.substr(6));
                     if (it == open.rend()) continue;  // the beginning was left out: so is the end
                     open.erase(std::next(it).base(), open.end());
                 }
                 body += line + "\n";
             }
             for (auto it = open.rbegin(); it != open.rend(); ++it) {
                 std::string name = *it;
                 for (char& ch : name) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
                 body += "#+END_" + name + "\n";
             }
             if (text::trim(body).empty()) throw Error("O trecho escolhido está vazio.");
             // DIA-004: the person is told first that the text becomes the project's, with its versions and its
             // copies; the way back between the two exists only when asked for.
             const bool link = a.has("vinculo");
             const long count = static_cast<long>(text::lines(text::trim(body)).size());
             if (!a.has("confirmar"))
                 throw Error("O trecho, " + text::count(count, "linha", "linhas") + ", vira uma nota privada de " +
                             project +
                             " e passa a ter as versões e as cópias do projeto; o diário continua como está. " +
                             (link ? "A nota e a entrada guardarão o vínculo. "
                                   : "Sem --vinculo, nem a nota nem a entrada dizem de onde veio. ") +
                             "Repita com --confirmar.");
             // Citations keep working in the project: a new note of the Acervo reads the project's bibliography.
             const std::string cites =
                 body.find("[cite:") != std::string::npos ? "#+BIBLIOGRAPHY: ../../Bibliotheca/referencias.bib\n" : "";
             const std::string title = single_line(a.get("titulo", chosen.title), "Título", 160);
             const std::string origin = e->path.substr(std::string(kFolder).size() + 1);  // "2027/2027-03-21-x.org"
             const std::string text = "#+TITLE: " + title + "\n" + (link ? "#+STUDIUM_DIARIO: " + origin + "\n" : "") +
                                      cites + "#+STUDIUM_VISIBILITY: private\n\n" + body;
             Context here{c.workspace, project, c.interactive};
             Result made;
             for (const Command& cmd : notae::commands())  // the note is made as `notae nova` makes it
                 if (cmd.name == "notae nova") {
                     Arguments args{{title}, {{"tipo", a.get("tipo", "nota")}, {"texto", text}}};
                     made = cmd.run(here, args);
                 }
             const std::string id = made.json.str("id");
             if (id.empty()) throw Error("A nota não pôde ser criada.");
             if (link) {
                 // The way back, in the entry: a line of its header, which no exporter publishes.
                 const genres::Header h = genres::read_header(raw);
                 size_t at = 0;
                 for (int n = 1; n < h.body_line && at < raw.size(); ++n) {
                     const size_t next = raw.find('\n', at);
                     at = next == std::string::npos ? raw.size() : next + 1;
                 }
                 raw.insert(at, "#+STUDIUM_LEVADO: " + project + "/" + id + "\n");
                 files::write_atomic(full, raw);
             }
             Result r = changed("Levado para " + project + ": " + made.json.str("path") +
                                ". O trecho é do projeto agora, com as versões e as cópias dele" +
                                (link ? "; a nota e a entrada guardam o vínculo." : "; sem vínculo com a entrada."));
             r.json = Json::object()
                          .set("projeto", project)
                          .set("nota", id)
                          .set("arquivo", made.json.str("path"))
                          .set("vinculo", link);
             return r;
         }},
        {"diario lista",
         "diario entradas",
         "",
         "Lista as entradas do diário, das mais novas às mais antigas, com a contagem e a última",
         {{"ano", "", "<ano>", "só um ano"},
          {"formato", "", "<formato>", "só um formato"},
          {"etiqueta", "", "<palavra>", "só uma etiqueta"},
          {"de", "", "<data>", "a partir desta data"},
          {"ate", "", "<data>", "até esta data"},
          {"periodo", "", "<semana|mes|ano>", "a semana, o mês ou o ano de --data"},
          {"data", "", "<data>", "um dia do período; hoje se omitido"},
          {"colecao", "", "<coleção>", "só as entradas de uma coleção"}},
         Scope::Everywhere,
         entry_list},
        {"diario mostra",
         "",
         "<entrada>",
         "Mostra o texto de uma entrada, por arquivo ou data",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const std::string path = need_entry_path(c.workspace, a.rest());
             Result r;
             r.text = files::read(files::safe(c.workspace.root(), path));
             r.json = Json::object().set("arquivo", path).set("texto", r.text);
             return r;
         }},
        {"diario edita",
         "diario editar",
         "<entrada>",
         "Abre uma entrada no editor, por arquivo ou data",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             Result r;
             r.write = files::safe(c.workspace.root(), need_entry_path(c.workspace, a.rest()));
             return r;
         }},
        {"diario materiais",
         "",
         "",
         "Lista referências e notas de todos os projetos para citar no diário",
         {{"projeto", "", "<id>", "só um projeto"}, {"tipo", "", "<tipo>", "referência, citação, ou o tipo da nota"}},
         Scope::Everywhere,
         material_list},
        {"diario insere",
         "diario inserir",
         "<entrada> <material>",
         "Insere uma referência ou nota de um projeto numa entrada salva",
         {{"linha", "", "<n>", "antes desta linha; fim por padrão"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const std::string path = need_entry_path(c.workspace, a.word(0));
             const auto m = material(c.workspace, a.word(1));
             if (!m) throw Error("Material não encontrado: " + a.word(1) + ". Consulte: studium diario materiais");
             int line = 0;
             if (a.has("linha") && a.get("linha") != "fim") {
                 line = std::atoi(a.get("linha").c_str());
                 if (line < 1) throw Error("Linha: um número a partir de 1, ou fim.");
             }
             insert(c.workspace, path, *m, line);
             return changed("Inserido em " + files::name(path) + ": " + m->title);
         }},
        {"diario completa",
         "",
         "<entrada>",
         "Acrescenta ao cabeçalho as bibliografias das citações que ainda não as têm",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const std::string path = need_entry_path(c.workspace, a.rest());
             const int added = complete(c.workspace, path);
             if (!added) return changed(files::name(path) + ": nenhuma bibliografia a acrescentar.");
             return changed(files::name(path) + ": " +
                            text::count(added, "bibliografia acrescentada", "bibliografias acrescentadas") + ".");
         }},
        {"diario retira",
         "diario remove;diario remover",
         "<entrada>",
         "Retira uma entrada para Diarium/Retiradas, sem apagá-la",
         {{"confirmar", "", "", "confirma a retirada"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             if (!a.has("confirmar")) throw Error("Confirme com --confirmar.");
             const std::string path = need_entry_path(c.workspace, a.rest());
             const std::string to = std::string(kRetired) + path.substr(kFolder.size());
             if (files::exists(files::safe(c.workspace.root(), to)))
                 throw Error("Já existe uma entrada retirada com esse nome: " + to + ".");
             make_folder(c.workspace, files::parent(to));
             const std::string from = files::safe(c.workspace.root(), path);
             files::rename(from, files::safe(c.workspace.root(), to));
             espaco::drop_companions(from);  // an editor's copy of the entry would keep the whole text behind
             return changed("Entrada retirada: " + to + ". Restaure com: studium diario restaura " + files::name(path));
         }},
        {"diario restaura",
         "diario restaurar",
         "<entrada>",
         "Devolve ao diário uma entrada retirada",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const std::string name = files::name(text::trim(a.rest()));
             const auto day = name_date(name);
             if (!day) throw Error("Informe o arquivo da entrada: AAAA-MM-DD.org ou AAAA-MM-DD-nome.org.");
             const std::string from = std::string(kRetired) + "/" + std::to_string(day->year()) + "/" + name;
             const std::string to = year_folder(*day) + "/" + name;
             if (!files::is_file(files::safe(c.workspace.root(), from)))
                 throw Error("Entrada retirada não encontrada: " + from + ".");
             if (files::exists(files::safe(c.workspace.root(), to)))
                 throw Error("Já existe uma entrada em " + to + ".");
             make_folder(c.workspace, files::parent(to));
             files::rename(files::safe(c.workspace.root(), from), files::safe(c.workspace.root(), to));
             return changed("Entrada restaurada: " + to, open_address(to));
         }},
        {"diario nota nova",
         "diario lembrete",
         "<assunto> <data> [hora]",
         "Anota algo para uma data na agenda pessoal",
         {{"obs", "", "<texto>", "observação"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const QuickEntry quick = parse_quick_entry(a.rest(), Moment::now().date);
             if (!quick.date)
                 throw Error(
                     "Informe a data no fim. Exemplo: studium diario nota nova \"Ligar para a editora\" 28/12 14h");
             NewEntry e;
             e.kind = EntryKind::Note;
             e.title = quick.title;
             e.date = *quick.date;
             e.time = quick.time;
             e.note = a.get("obs");
             personal(c.workspace).add(e);
             return changed("Nota na agenda pessoal: " + e.date.br() + (e.time ? " " + format_time(*e.time) : "") +
                            ", " + e.title + ".");
         }},
        {"diario nota lista",
         "diario notas",
         "",
         "Lista as notas da agenda pessoal a partir de hoje",
         {{"todas", "", "", "inclui as passadas"}},
         Scope::Everywhere,
         note_list},
        {"diario nota adia",
         "diario nota move",
         "<id> <data>",
         "Muda a data de uma nota pessoal; aceita +7d, +2s",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             Agenda ag = personal(c.workspace);
             const studium::Entry e = need_note(ag, a.word(0));
             const std::string where = a.rest(1);
             const auto date = Date::parse(
                 where, !where.empty() && (where[0] == '+' || where[0] == '-') ? e.date : Moment::now().date);
             if (!date) throw Error("Data não reconhecida: " + where + ".");
             ag.move(e, *date);
             return changed(e.title + ": nova data, " + date->br() + ".");
         }},
        {"diario nota remove",
         "diario nota remover",
         "<id>",
         "Remove uma nota da agenda pessoal",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             Agenda ag = personal(c.workspace);
             const studium::Entry e = need_note(ag, a.word(0));
             ag.remove(e);
             return changed("Removida: " + e.title + ".");
         }},
    };
}

}  // namespace

}  // namespace studium::diarium
