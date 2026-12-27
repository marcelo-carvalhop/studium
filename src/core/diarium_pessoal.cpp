// What the 0.18.0 gives the personal writing (DIA-001 to DIA-004): reviews of a week, a month or a year, written by
// the person over the list of what the period had; a personal index of people, places and themes, linked from the
// entries by Org ids; relations between entries; collections of writings; the export of a chosen part, and the
// backup of the diary alone. Everything stays in Diarium/, in Org the person reads without the Studium, and none of
// it reaches a project, the network or another program. docs/modulos/DIARIUM.md has the formats.
#include <algorithm>
#include <map>
#include <optional>
#include <set>

#include "base/date.hpp"
#include "base/error.hpp"
#include "base/files.hpp"
#include "base/text.hpp"
#include "base/transaction.hpp"
#include "core/backup.hpp"
#include "core/diarium.hpp"
#include "core/genres.hpp"

namespace studium::diarium {

namespace {

constexpr std::string_view kCollections = "Diarium/Colecoes";
constexpr std::string_view kIndex = "Diarium/Indice/indice.org";

Result changed(std::string message) {
    Result r;
    r.changed = true;
    r.message = std::move(message);
    return r;
}

std::string one_line(std::string_view typed, std::string_view what, size_t limit = 160) {
    const std::string t = text::trim(typed);
    if (t.empty()) throw UsageError(std::string(what) + ": preenchimento obrigatório.");
    if (text::has_control(t)) throw Error(std::string(what) + ": uma linha só.");
    if (t.size() > limit) throw Error(std::string(what) + ": até " + std::to_string(limit) + " caracteres.");
    return t;
}

// An identifier the person can type: "poemas", "maria-duarte"; made from the name when not given.
std::string identifier(std::string_view given, std::string_view name) {
    std::string id = given.empty() ? text::slug(name) : text::fold(text::trim(given));
    if (id.size() > 40) id.resize(40);
    while (!id.empty() && id.back() == '-') id.pop_back();
    if (id.empty() || id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-") != std::string::npos)
        throw UsageError("Identificador: letras minúsculas sem acento, números e hífens.");
    return id;
}

Entry need_entry(const Workspace& w, std::string_view what) {
    const std::optional<Entry> e = find(w, what);
    if (!e) throw Error("Entrada não encontrada: " + std::string(what) + ".");
    return *e;
}

// "Diarium/2027/x.org" seen from a file of Diarium/<folder>/: "../2027/x.org".
std::string from_folder(const std::string& entry) { return "../" + entry.substr(std::string(kFolder).size() + 1); }

std::string header_value(std::string_view content, std::string_view key) {
    for (const std::string& line : text::lines(content.substr(0, std::min<size_t>(content.size(), 8192)))) {
        const std::string t = text::trim(line);
        if (t.empty() || t[0] != '#') break;
        if (text::starts_with(text::fold(t), text::fold(key))) return text::trim(t.substr(key.size()));
    }
    return {};
}

// The line of the header after which a new header line goes: the end of the header (its first empty line).
size_t header_end(const std::string& raw) {
    const genres::Header h = genres::read_header(raw);
    size_t at = 0;
    for (int n = 1; n < h.body_line && at < raw.size(); ++n) {
        const size_t next = raw.find('\n', at);
        at = next == std::string::npos ? raw.size() : next + 1;
    }
    return at;
}

// ---------------------------------------------------------------- periods and reviews (DIA-001)

struct Period {
    Date from, to;
    std::string kind, key, title;  // kind: semana, mes, ano; key: "2027-W11", "2027-03", "2027"
};

Period period_of(std::string_view kind, Date day) {
    Period p;
    p.kind = text::plain(kind);
    if (p.kind == "semana") {
        p.from = day - day.weekday();
        p.to = p.from + 6;
        const int week = day.iso_week();
        const int year = (day - day.weekday() + 3).year();  // the year of the Thursday, as ISO 8601 has it
        char b[16];
        std::snprintf(b, sizeof b, "%04d-W%02d", year, week);
        p.key = b;
        p.title = "Revisão da semana " + std::to_string(week) + " de " + std::to_string(year);
    } else if (p.kind == "mes") {
        p.from = day.first_of_month();
        p.to = p.from.add_months(1) - 1;
        p.key = p.from.iso().substr(0, 7);
        p.title = "Revisão de " + std::string(month_name(day.month())) + " de " + std::to_string(day.year());
    } else if (p.kind == "ano") {
        p.from = Date::from(day.year(), 1, 1);
        p.to = Date::from(day.year(), 12, 31);
        p.key = std::to_string(day.year());
        p.title = "Revisão de " + std::to_string(day.year());
    } else {
        throw UsageError("Período: semana, mes ou ano.");
    }
    return p;
}

std::vector<Entry> between(const Workspace& w, Date from, Date to, std::string_view skip = {}) {
    std::vector<Entry> out;
    for (const Entry& e : entries(w))
        if (e.date >= from && e.date <= to && e.path != skip) out.push_back(e);
    return out;
}

Result review_command(Context& c, const Arguments& a) {
    const Date today = Moment::now().date;
    const std::optional<Date> chosen = a.has("data") ? day(a.get("data"), today) : today;
    if (!chosen) throw UsageError("Data não reconhecida: " + a.get("data") + ".");
    const Period p = period_of(a.word(0), *chosen);
    // One review for a period: when it exists, it is opened, never made twice.
    for (const Entry& e : entries(c.workspace)) {
        const files::Loaded l = files::load(files::safe(c.workspace.root(), e.path), 1u << 20);
        if (l.ok() && header_value(l.bytes, "#+STUDIUM_REVISAO:") == p.kind + " " + p.key) {
            Result r;
            r.message = "A revisão já existe: " + e.path + ". O que se escreve nela é seu; nada foi refeito.";
            if (a.has("editar")) r.write = files::safe(c.workspace.root(), e.path);
            r.json = Json::object().set("arquivo", e.path).set("caminho", files::safe(c.workspace.root(), e.path));
            return r;
        }
    }
    const std::vector<Entry> period = between(c.workspace, p.from, p.to);
    const Date dated = std::min(p.to, today);  // a review is not written in the future
    const Created made = create(c.workspace, dated, p.title, *genres::find("diario"), "revisao");
    const std::string full = files::safe(c.workspace.root(), made.path);
    const std::string raw = files::read(full);
    // The header create() wrote, with the line that names the period; below it, what the period has, as links,
    // in place of the day's skeleton. The synthesis is the person's, under its heading.
    const std::string head = raw.substr(0, header_end(raw)) + "#+STUDIUM_REVISAO: " + p.kind + " " + p.key + "\n\n";
    std::string body = "* O período\n" + p.from.br() + " a " + p.to.br() + ": ";
    long words = 0;
    for (const Entry& e : period) words += e.words;
    body += period.empty()
                ? "nenhuma entrada.\n"
                : text::count(static_cast<long>(period.size()), "entrada", "entradas") + ", " +
                      text::count(words, "palavra", "palavras") + "; a última em " + period.front().date.br() + ".\n\n";
    for (auto it = period.rbegin(); it != period.rend(); ++it)
        body += "- " + it->date.br() + ": [[file:../" + it->path.substr(std::string(kFolder).size() + 1) + "][" +
                it->title + "]]\n";
    body += "\n* Síntese\n\n";
    files::write_atomic(full, head + body);
    Result r = changed(p.title + ": " + made.path + ", com " +
                       text::count(static_cast<long>(period.size()), "entrada", "entradas") +
                       " do período. A síntese fica para você escrever.");
    if (a.has("editar")) r.write = full;
    r.json = Json::object().set("arquivo", made.path).set("caminho", full);
    return r;
}

// ---------------------------------------------------------------- personal index (DIA-002)

struct Subject {
    std::string id, kind, name;
    int line = 0;  // of its heading, zero based
};

constexpr std::string_view kKinds[] = {"pessoa", "lugar", "tema"};

std::vector<Subject> subjects(const std::string& content) {
    std::vector<Subject> out;
    const std::vector<std::string> lines = text::lines(content);
    for (size_t i = 0; i < lines.size(); ++i) {
        if (!text::starts_with(lines[i], "* ")) continue;
        std::string title = text::trim(lines[i].substr(2));
        std::string kind;
        if (title.size() > 2 && title.back() == ':') {
            const size_t start = title.rfind(' ');
            const std::string tags = start == std::string::npos ? "" : title.substr(start + 1);
            for (const std::string& t : text::split(tags, ':'))
                for (const std::string_view k : kKinds)
                    if (text::plain(t) == k) kind = std::string(k);
            if (start != std::string::npos && text::starts_with(tags, ":")) title = text::trim(title.substr(0, start));
        }
        if (kind.empty()) continue;
        Subject s{"", kind, title, static_cast<int>(i)};
        for (size_t k = i + 1; k < lines.size() && !text::starts_with(lines[k], "*"); ++k) {
            const std::string t = text::trim(lines[k]);
            if (text::starts_with(text::fold(t), ":id:")) s.id = text::fold(text::trim(t.substr(4)));
        }
        out.push_back(std::move(s));
    }
    return out;
}

// The [[id:…]] links of a text, with their line (1-based).
std::vector<std::pair<std::string, int>> id_links(const std::string& content) {
    std::vector<std::pair<std::string, int>> out;
    int line = 1;
    for (size_t i = 0; i < content.size(); ++i) {
        if (content[i] == '\n') ++line;
        if (content.compare(i, 5, "[[id:") != 0) continue;
        const size_t end = content.find(']', i + 5);
        if (end == std::string::npos) break;
        out.emplace_back(text::fold(content.substr(i + 5, end - i - 5)), line);
        i = end;
    }
    return out;
}

files::Loaded load_index(const Workspace& w) {
    return files::load_for_change(files::safe(w.root(), std::string(kIndex)), 4u << 20);
}

Result index_new(Context& c, const Arguments& a) {
    const std::string kind = text::plain(a.word(0));
    if (std::find(std::begin(kKinds), std::end(kKinds), kind) == std::end(kKinds))
        throw UsageError("Tipo: pessoa, lugar ou tema.");
    const std::string name = one_line(a.rest(1), "Nome", 120);
    if (name.find(':') != std::string::npos) throw Error("Nome: sem dois-pontos, que o Org lê como etiqueta.");
    const std::string id = identifier(a.get("id"), name);
    const files::Loaded before = load_index(c.workspace);
    if (!before.ok() && !before.missing())
        throw Error(std::string(kIndex) + " não pôde ser lido: " + before.reason() + ".");
    std::string content = before.missing() ? "#+TITLE: Índice pessoal\n#+STUDIUM_VISIBILITY: private\n" : before.bytes;
    for (const Subject& s : subjects(content))
        if (s.id == id) throw Error("Já existe no índice: " + id + " (" + s.name + "). Escolha outro --id.");
    if (!content.empty() && content.back() != '\n') content += '\n';
    content += "\n* " + name + " :" + kind + ":\n:PROPERTIES:\n:ID:       " + id + "\n:END:\n";
    const std::string path = files::safe(c.workspace.root(), std::string(kIndex));
    files::make_directories(files::parent(path));
    files::replace(path, content, before);
    Result r = changed(name + " entrou no índice como " + kind + ": [[id:" + id + "][" + name + "]] nas entradas.");
    r.json = Json::object().set("id", id).set("vinculo", "[[id:" + id + "][" + name + "]]");
    return r;
}

// Every entry with the links it has to the index.
std::map<std::string, std::vector<std::pair<Entry, int>>> backlinks(const Workspace& w) {
    std::map<std::string, std::vector<std::pair<Entry, int>>> out;
    for (const Entry& e : entries(w)) {
        const files::Loaded l = files::load(files::safe(w.root(), e.path), files::kMaxText);
        if (!l.ok()) continue;
        for (const auto& [id, line] : id_links(l.bytes)) out[id].emplace_back(e, line);
    }
    return out;
}

Result index_list(Context& c, const Arguments& a) {
    const files::Loaded l = load_index(c.workspace);
    if (l.missing()) {
        Result r;
        r.message = "O índice ainda está vazio: diario indice novo pessoa \"Nome\".";
        return r;
    }
    if (!l.ok()) throw Error(std::string(kIndex) + " não pôde ser lido: " + l.reason() + ".");
    const auto links = backlinks(c.workspace);
    Result r;
    r.heads = {"Id", "Tipo", "Nome", "Entradas"};
    for (const Subject& s : subjects(l.bytes)) {
        if (a.has("tipo") && s.kind != text::plain(a.get("tipo"))) continue;
        std::set<std::string> distinct;
        if (const auto it = links.find(s.id); it != links.end())
            for (const auto& [e, line] : it->second) distinct.insert(e.path);
        r.rows.push_back({s.id, s.kind, s.name, std::to_string(distinct.size())});
    }
    if (r.rows.empty()) r.message = "Nada no índice com esse tipo.";
    return r;
}

Result index_show(Context& c, const Arguments& a) {
    const files::Loaded l = load_index(c.workspace);
    const std::string id = text::fold(a.word(0));
    std::optional<Subject> found;
    if (l.ok())
        for (const Subject& s : subjects(l.bytes))
            if (s.id == id) found = s;
    if (!found) throw Error("Não está no índice: " + id + ".");
    const auto links = backlinks(c.workspace);
    Result r;
    r.heads = {"Data", "Entrada", "Linha"};
    if (const auto it = links.find(id); it != links.end())
        for (const auto& [e, line] : it->second) r.rows.push_back({e.date.iso(), e.title, std::to_string(line)});
    r.message = found->name + " (" + found->kind +
                "): " + text::count(static_cast<long>(r.rows.size()), "menção", "menções") + ".";
    return r;
}

Result index_rename(Context& c, const Arguments& a) {
    const std::string id = text::fold(a.word(0));
    const std::string name = one_line(a.rest(1), "Nome", 120);
    if (name.find(':') != std::string::npos) throw Error("Nome: sem dois-pontos, que o Org lê como etiqueta.");
    const files::Loaded before = load_index(c.workspace);
    if (!before.ok()) throw Error("O índice está vazio ou não pôde ser lido.");
    std::vector<std::string> lines = text::split(before.bytes, '\n');
    std::optional<Subject> found;
    for (const Subject& s : subjects(before.bytes))
        if (s.id == id) found = s;
    if (!found) throw Error("Não está no índice: " + id + ".");
    // Only the heading changes: the links point to the identifier, and keep working; their text is the person's.
    lines[static_cast<size_t>(found->line)] = "* " + name + " :" + found->kind + ":";
    files::replace(files::safe(c.workspace.root(), std::string(kIndex)), text::join(lines, "\n"), before);
    return changed(found->name + " agora é " + name + ". Os vínculos continuam: apontam para " + id + ".");
}

Result index_check(Context& c, const Arguments&) {
    const files::Loaded l = load_index(c.workspace);
    std::map<std::string, int> known;
    if (l.ok())
        for (const Subject& s : subjects(l.bytes)) ++known[s.id];
    Result r;
    r.heads = {"Entrada", "Linha", "Problema"};
    for (const auto& [id, n] : known) {
        if (id.empty()) r.rows.push_back({std::string(kIndex), "", "um título do índice sem :ID:"});
        if (n > 1 && !id.empty()) r.rows.push_back({std::string(kIndex), "", id + " repetido no índice"});
    }
    for (const auto& [id, places] : backlinks(c.workspace))
        if (!known.count(id))
            for (const auto& [e, line] : places)
                r.rows.push_back({e.path, std::to_string(line), "vínculo quebrado: " + id + " não está no índice"});
    r.status = r.rows.empty() ? 0 : 1;
    r.findings = !r.rows.empty();
    r.message = r.rows.empty() ? "Índice e vínculos conferem."
                               : text::count(static_cast<long>(r.rows.size()), "problema", "problemas") + ".";
    return r;
}

// ---------------------------------------------------------------- relations between entries (DIA-002)

Result relate_command(Context& c, const Arguments& a) {
    const Entry from = need_entry(c.workspace, a.word(0)), to = need_entry(c.workspace, a.word(1));
    if (from.path == to.path) throw Error("Uma entrada não se relaciona consigo.");
    const std::string how = a.has("como") ? one_line(a.get("como"), "Como", 80) : "relacionada";
    const std::string full = files::safe(c.workspace.root(), from.path);
    const files::Loaded before = files::load_for_change(full, files::kMaxText);
    if (!before.ok()) throw Error(from.path + " não pôde ser lido: " + before.reason() + ".");
    std::string raw = before.bytes;
    const std::string target = to.path.substr(std::string(kFolder).size() + 1);
    const std::string line = "#+STUDIUM_RELACAO: " + target + " :: " + how;
    std::vector<std::string> lines = text::split(raw, '\n');
    const auto same = std::find_if(lines.begin(), lines.end(), [&](const std::string& l) {
        return text::starts_with(text::fold(text::trim(l)), "#+studium_relacao: " + text::fold(target) + " ::");
    });
    if (a.has("remove")) {
        if (same == lines.end()) throw Error("Não há relação entre as duas.");
        lines.erase(same);
        files::replace(full, text::join(lines, "\n"), before);
        return changed("Relação desfeita: " + from.title + " e " + to.title + ".");
    }
    if (same != lines.end()) {
        *same = line;
    } else {
        raw.insert(header_end(raw), line + "\n");
        files::replace(full, raw, before);
        return changed(from.title + " " + how + ": " + to.title + ". A relação aparece nas duas entradas.");
    }
    files::replace(full, text::join(lines, "\n"), before);
    return changed("Relação refeita: " + from.title + " " + how + ": " + to.title + ".");
}

Result relations_command(Context& c, const Arguments& a) {
    const Entry e = need_entry(c.workspace, a.word(0));
    Result r;
    r.heads = {"Sentido", "Entrada", "Como"};
    for (const Relation& x : relations(c.workspace, e.path)) r.rows.push_back({x.way, x.entry, x.how});
    if (r.rows.empty()) r.message = "Nenhuma relação: diario relaciona " + e.path + " <outra> --como \"continua\".";
    return r;
}

// ---------------------------------------------------------------- collections (DIA-003)

struct Collection {
    std::string id, title, description, path;
    std::vector<std::string> members;  // entries, relative to the workspace, in their order
};

std::string collection_path(const std::string& id) { return std::string(kCollections) + "/" + id + ".org"; }

Collection read_collection(const std::string& id, const std::string& content) {
    Collection c;
    c.id = id;
    c.path = collection_path(id);
    c.title = header_value(content, "#+TITLE:");
    c.description = header_value(content, "#+STUDIUM_DESCRICAO:");
    for (const std::string& line : text::lines(content)) {
        const std::string t = text::trim(line);
        if (!text::starts_with(t, "- [[file:../")) continue;
        const size_t end = t.find(']', 12);
        if (end == std::string::npos) continue;
        c.members.push_back(std::string(kFolder) + "/" + t.substr(12, end - 12));
    }
    return c;
}

std::vector<Collection> collections(const Workspace& w) {
    std::vector<Collection> out;
    const std::string folder = files::join(w.root(), std::string(kCollections));
    if (!files::is_directory(folder)) return out;
    for (const files::Entry& e : files::list(folder)) {
        if (!e.regular || e.link || files::extension(e.name) != ".org") continue;
        const files::Loaded l = files::load(files::join(folder, e.name), 4u << 20);
        if (l.ok()) out.push_back(read_collection(files::stem(e.name), l.bytes));
    }
    std::sort(out.begin(), out.end(), [](const Collection& a, const Collection& b) { return a.title < b.title; });
    return out;
}

struct Opened {
    Collection collection;
    files::Loaded before;
    std::vector<std::string> lines;
};
Opened open_collection(const Workspace& w, const std::string& typed) {
    const std::string id = text::fold(text::trim(typed));
    Opened o;
    o.before = files::load_for_change(files::safe(w.root(), collection_path(id)), 4u << 20);
    if (o.before.missing()) throw Error("Coleção não encontrada: " + id + ". diario colecao lista mostra as que há.");
    if (!o.before.ok()) throw Error(collection_path(id) + " não pôde ser lido: " + o.before.reason() + ".");
    o.collection = read_collection(id, o.before.bytes);
    o.lines = text::split(o.before.bytes, '\n');
    return o;
}
// The line of a member in the file, or -1.
int member_line(const std::vector<std::string>& lines, const std::string& entry) {
    const std::string link = "- [[file:" + from_folder(entry) + "]";
    for (size_t i = 0; i < lines.size(); ++i)
        if (text::starts_with(text::trim(lines[i]), link)) return static_cast<int>(i);
    return -1;
}
std::vector<int> member_lines(const std::vector<std::string>& lines) {
    std::vector<int> out;
    for (size_t i = 0; i < lines.size(); ++i)
        if (text::starts_with(text::trim(lines[i]), "- [[file:../")) out.push_back(static_cast<int>(i));
    return out;
}
// Puts the link of `entry` at `position` (1-based; 0 or past the end: after the last one).
void place(std::vector<std::string>& lines, const Entry& entry, int position) {
    const std::string link = "- [[file:" + from_folder(entry.path) + "][" + entry.title + "]]";
    const std::vector<int> at = member_lines(lines);
    if (position >= 1 && position <= static_cast<int>(at.size())) {
        lines.insert(lines.begin() + at[static_cast<size_t>(position - 1)], link);
        return;
    }
    if (!at.empty()) {
        lines.insert(lines.begin() + at.back() + 1, link);
        return;
    }
    while (!lines.empty() && text::trim(lines.back()).empty()) lines.pop_back();
    lines.push_back("");
    lines.push_back(link);
    lines.push_back("");
}

Result collection_new(Context& c, const Arguments& a) {
    const std::string title = one_line(a.rest(0), "Título", 120);
    const std::string id = identifier(a.get("id"), title);
    const std::string path = files::safe(c.workspace.root(), collection_path(id));
    if (files::exists(path)) throw Error("Já existe a coleção " + id + ". Escolha outro --id.");
    std::string content = "#+TITLE: " + title + "\n#+STUDIUM_COLECAO: " + id + "\n";
    if (a.has("descricao")) content += "#+STUDIUM_DESCRICAO: " + one_line(a.get("descricao"), "Descrição", 240) + "\n";
    content += "#+STUDIUM_VISIBILITY: private\n";
    files::make_directories(files::parent(path));
    files::write_new(path, content);
    Result r = changed("Coleção " + title + " criada: " + collection_path(id) + ". diario colecao inclui " + id +
                       " <entrada>.");
    r.json = Json::object().set("id", id).set("arquivo", collection_path(id));
    return r;
}

Result collection_list(Context& c, const Arguments&) {
    Result r;
    r.heads = {"Id", "Título", "Entradas", "Descrição"};
    for (const Collection& k : collections(c.workspace))
        r.rows.push_back({k.id, k.title, std::to_string(k.members.size()), k.description});
    if (r.rows.empty()) r.message = "Nenhuma coleção: diario colecao nova \"Poemas\".";
    return r;
}

Result collection_show(Context& c, const Arguments& a) {
    const Opened o = open_collection(c.workspace, a.word(0));
    Result r;
    r.heads = {"#", "Data", "Entrada", "Arquivo"};
    int n = 0;
    for (const std::string& m : o.collection.members) {
        const std::optional<Entry> e = find(c.workspace, m);
        r.rows.push_back({std::to_string(++n), e ? e->date.iso() : "", e ? e->title : "(a entrada saiu do diário)", m});
    }
    r.message = o.collection.title + ": " + text::count(n, "entrada", "entradas") + ".";
    return r;
}

Result collection_include(Context& c, const Arguments& a) {
    Opened o = open_collection(c.workspace, a.word(0));
    const Entry e = need_entry(c.workspace, a.word(1));
    if (member_line(o.lines, e.path) >= 0) throw Error(e.title + " já está em " + o.collection.title + ".");
    place(o.lines, e, a.has("posicao") ? std::atoi(a.get("posicao").c_str()) : 0);
    files::replace(files::safe(c.workspace.root(), o.collection.path), text::join(o.lines, "\n"), o.before);
    return changed(e.title + " entrou em " + o.collection.title + ". O texto continua um só, na entrada.");
}

Result collection_remove(Context& c, const Arguments& a) {
    Opened o = open_collection(c.workspace, a.word(0));
    const Entry e = need_entry(c.workspace, a.word(1));
    const int at = member_line(o.lines, e.path);
    if (at < 0) throw Error(e.title + " não está em " + o.collection.title + ".");
    o.lines.erase(o.lines.begin() + at);
    files::replace(files::safe(c.workspace.root(), o.collection.path), text::join(o.lines, "\n"), o.before);
    return changed(e.title + " saiu de " + o.collection.title + "; a entrada continua no diário.");
}

Result collection_move(Context& c, const Arguments& a) {
    const Entry e = need_entry(c.workspace, a.word(0));
    Opened from = open_collection(c.workspace, a.word(1)), to = open_collection(c.workspace, a.word(2));
    if (from.collection.id == to.collection.id) throw Error("As duas coleções são a mesma.");
    const int at = member_line(from.lines, e.path);
    if (at < 0) throw Error(e.title + " não está em " + from.collection.title + ".");
    if (member_line(to.lines, e.path) >= 0) throw Error(e.title + " já está em " + to.collection.title + ".");
    from.lines.erase(from.lines.begin() + at);
    place(to.lines, e, a.has("posicao") ? std::atoi(a.get("posicao").c_str()) : 0);
    // Both files, or neither: the entry is never in two places at once, nor in none.
    Transaction tx("Diarium: entrada movida entre coleções", "Diarium");
    tx.write(files::safe(c.workspace.root(), from.collection.path), text::join(from.lines, "\n"), from.before);
    tx.write(files::safe(c.workspace.root(), to.collection.path), text::join(to.lines, "\n"), to.before);
    tx.commit();
    return changed(e.title + " passou de " + from.collection.title + " a " + to.collection.title +
                   ", sem cópia do texto.");
}

Result collection_order(Context& c, const Arguments& a) {
    Opened o = open_collection(c.workspace, a.word(0));
    const Entry e = need_entry(c.workspace, a.word(1));
    const int position = std::atoi(a.word(2).c_str());
    const int count = static_cast<int>(o.collection.members.size());
    if (position < 1 || position > count) throw UsageError("Posição: de 1 a " + std::to_string(count) + ".");
    const int at = member_line(o.lines, e.path);
    if (at < 0) throw Error(e.title + " não está em " + o.collection.title + ".");
    o.lines.erase(o.lines.begin() + at);
    place(o.lines, e, position);
    files::replace(files::safe(c.workspace.root(), o.collection.path), text::join(o.lines, "\n"), o.before);
    return changed(e.title + " é agora a " + std::to_string(position) + "ª de " + o.collection.title + ".");
}

Result collection_rename(Context& c, const Arguments& a) {
    Opened o = open_collection(c.workspace, a.word(0));
    const std::string title = one_line(a.rest(1), "Título", 120);
    bool done = false;
    for (std::string& line : o.lines)
        if (!done && text::starts_with(text::fold(text::trim(line)), "#+title:")) {
            line = "#+TITLE: " + title;
            done = true;
        }
    if (!done) o.lines.insert(o.lines.begin(), "#+TITLE: " + title);
    files::replace(files::safe(c.workspace.root(), o.collection.path), text::join(o.lines, "\n"), o.before);
    return changed(o.collection.title + " agora se chama " + title + "; o identificador continua " + o.collection.id +
                   ".");
}

// ---------------------------------------------------------------- export and backup (DIA-004)

// The text of an entry without its header, with the links into the projects reduced to what they say: a path
// of the workspace says nothing to whoever reads the export, and tells where things are.
std::string body_of(const std::string& raw) {
    std::string out;
    bool header = true;
    for (const std::string& line : text::lines(raw)) {
        const std::string t = text::trim(line);
        if (header && (t.empty() || t[0] == '#')) continue;
        header = false;
        if (text::starts_with(text::fold(t), "#+studium_")) continue;
        out += line + "\n";
    }
    std::string clean;
    for (size_t i = 0; i < out.size();) {
        if (out.compare(i, 2, "[[") == 0) {
            const size_t middle = out.find("][", i), end = out.find("]]", i);
            if (end != std::string::npos) {
                const bool labelled = middle != std::string::npos && middle < end;
                clean += labelled ? out.substr(middle + 2, end - middle - 2) : out.substr(i + 2, end - i - 2);
                i = end + 2;
                continue;
            }
        }
        clean += out[i++];
    }
    return text::trim(clean);
}

std::vector<Entry> chosen_entries(const Workspace& w, const Arguments& a) {
    const Date today = Moment::now().date;
    std::set<std::string> wanted;
    for (const std::string& typed : text::split(a.get("entradas"), ','))
        if (!text::trim(typed).empty()) wanted.insert(need_entry(w, text::trim(typed)).path);
    std::set<std::string> collected;
    if (a.has("colecao")) {
        const Opened o = open_collection(w, a.get("colecao"));
        collected.insert(o.collection.members.begin(), o.collection.members.end());
    }
    std::optional<Date> from, to;
    if (a.has("de") && !(from = day(a.get("de"), today)))
        throw UsageError("Data não reconhecida: " + a.get("de") + ".");
    if (a.has("ate") && !(to = day(a.get("ate"), today)))
        throw UsageError("Data não reconhecida: " + a.get("ate") + ".");
    if (wanted.empty() && !a.has("colecao") && !from && !to && !a.has("etiqueta"))
        throw UsageError("Escolha o que sai: --entradas, --colecao, --de e --ate, ou --etiqueta.");
    std::vector<Entry> out;
    for (const Entry& e : entries(w)) {
        if (!wanted.empty() && !wanted.count(e.path)) continue;
        if (a.has("colecao") && !collected.count(e.path)) continue;
        if (from && e.date < *from) continue;
        if (to && e.date > *to) continue;
        if (a.has("etiqueta") && std::none_of(e.tags.begin(), e.tags.end(), [&](const std::string& t) {
                return text::plain(t) == text::plain(a.get("etiqueta"));
            }))
            continue;
        out.push_back(e);
    }
    std::reverse(out.begin(), out.end());  // the oldest first, as one reads
    return out;
}

Result export_command(Context& c, const Arguments& a) {
    const std::vector<Entry> chosen = chosen_entries(c.workspace, a);
    if (chosen.empty()) throw Error("Nenhuma entrada com essa escolha.");
    std::set<std::string> fields;
    for (const std::string& f : text::split(a.get("campos", "titulo,data,etiquetas,texto"), ','))
        fields.insert(text::plain(text::trim(f)));
    for (const std::string& f : fields)
        if (f != "titulo" && f != "data" && f != "etiquetas" && f != "texto")
            throw UsageError("Campos: titulo, data, etiquetas e texto, separados por vírgula.");
    const std::string as = text::plain(a.get("como", "org"));
    if (as != "org" && as != "md" && as != "txt") throw UsageError("Como: org, md ou txt.");
    if (a.rest().empty()) throw UsageError("Diga a pasta de destino, fora do espaço de trabalho.");
    const std::string dest = files::expand(a.rest());
    const std::string root = files::expand(c.workspace.root());
    if (dest == root || text::starts_with(dest + "/", root + "/"))
        throw Error("O destino está dentro do espaço de trabalho: o diário sairia para um lugar que as cópias e as "
                    "versões dos projetos alcançam. Escolha uma pasta fora dele.");
    if (!files::is_directory(dest))
        throw Error("O destino " + files::shorten(dest) + " não existe ou não é uma pasta.");
    std::vector<std::string> said;
    for (const char* f : {"titulo", "data", "etiquetas", "texto"})
        if (fields.count(f)) said.push_back(f);
    if (!a.has("confirmar")) {
        Result r;
        r.heads = {"Data", "Entrada", "Palavras"};
        for (const Entry& e : chosen) r.rows.push_back({e.date.iso(), e.title, std::to_string(e.words)});
        r.message = text::count(static_cast<long>(chosen.size()), "entrada sairia", "entradas sairiam") + ", com " +
                    text::join(said, ", ") + ", em " + as + ", para " + files::shorten(dest) +
                    ". Nada mais do diário sai. Repita com --confirmar.";
        return r;
    }
    std::string out;
    for (const Entry& e : chosen) {
        const files::Loaded l = files::load(files::safe(c.workspace.root(), e.path), files::kMaxText);
        if (!l.ok()) throw Error(e.path + " não pôde ser lido: " + l.reason() + ". Nada foi gravado.");
        const std::string tags = text::join(e.tags, ", ");
        if (as == "org") {
            out += "* " + (fields.count("titulo") ? e.title : e.date.iso()) + "\n";
            if (fields.count("data") || (fields.count("etiquetas") && !tags.empty())) {
                out += ":PROPERTIES:\n";
                if (fields.count("data")) out += ":DATA:     " + e.date.iso() + "\n";
                if (fields.count("etiquetas") && !tags.empty()) out += ":ETIQUETAS: " + tags + "\n";
                out += ":END:\n";
            }
        } else {
            out += (as == "md" ? "## " : "") + (fields.count("titulo") ? e.title : e.date.br()) + "\n";
            std::vector<std::string> meta;
            if (fields.count("data")) meta.push_back(e.date.br());
            if (fields.count("etiquetas") && !tags.empty()) meta.push_back(tags);
            if (!meta.empty())
                out += (as == "md" ? "_" + text::join(meta, " · ") + "_" : text::join(meta, " · ")) + "\n";
            out += "\n";
        }
        if (fields.count("texto")) out += body_of(l.bytes) + "\n";
        out += "\n";
    }
    const std::string head = as == "org" ? "#+TITLE: Diário, seleção\n\n" : as == "md" ? "# Diário, seleção\n\n" : "";
    std::string name = "diario-" + Moment::now().date.iso() + "." + as;
    for (int n = 2; files::exists(files::join(dest, name)); ++n)
        name = "diario-" + Moment::now().date.iso() + "-" + std::to_string(n) + "." + as;
    files::write_new(files::join(dest, name), head + out);
    Result r;
    r.message = text::count(static_cast<long>(chosen.size()), "entrada", "entradas") + " em " +
                files::shorten(files::join(dest, name)) + ", com " + text::join(said, ", ") + ".";
    r.json =
        Json::object().set("arquivo", files::join(dest, name)).set("entradas", static_cast<long long>(chosen.size()));
    return r;
}

Result backup_command(Context& c, const Arguments& a) {
    backup::Choice choice;
    choice.diarium_only = true;
    if (a.has("prever")) {
        const backup::Plan p = backup::plan(c.workspace, choice);
        Result r;
        r.message = "Iriam " + text::count(static_cast<long>(p.items.size()), "arquivo", "arquivos") + " do diário, " +
                    text::size(p.total) + " antes de comprimir; nada dos projetos.";
        return r;
    }
    if (a.rest().empty()) throw UsageError("Diga a pasta de destino, fora do espaço de trabalho.");
    const backup::Made m = backup::create(c.workspace, a.rest(), choice, backup::protection_of(a));
    Result r;
    r.message = "Backup do diário: " + files::shorten(m.file) + ", " +
                text::count(static_cast<long>(m.files), "arquivo", "arquivos") +
                (m.encrypted ? ", cifrado pelo age." : ", sem cifra.") + " Confira com studium backup verifica " +
                files::shorten(m.file) + "; restaure numa pasta nova com studium backup restaura.";
    r.json = Json::object().set("arquivo", m.file).set("sha256", m.sha256).set("cifrado", m.encrypted);
    return r;
}

}  // namespace

std::vector<std::string> collection_members(const Workspace& w, std::string_view id) {
    return open_collection(w, std::string(id)).collection.members;
}

std::pair<Date, Date> period(std::string_view kind, Date day) {
    const Period p = period_of(kind, day);
    return {p.from, p.to};
}

std::vector<Relation> relations(const Workspace& w, std::string_view entry) {
    std::vector<Relation> out;
    const std::string mine = std::string(entry).substr(std::string(kFolder).size() + 1);
    for (const Entry& other : entries(w)) {
        const files::Loaded l = files::load(files::safe(w.root(), other.path), files::kMaxText);
        if (!l.ok()) continue;
        for (const std::string& line : text::lines(l.bytes)) {
            const std::string t = text::trim(line);
            if (!text::starts_with(text::fold(t), "#+studium_relacao:")) continue;
            const std::string rest = text::trim(t.substr(18));
            const size_t sep = rest.find(" :: ");
            const std::string target = text::trim(rest.substr(0, sep));
            const std::string how = sep == std::string::npos ? "relacionada" : text::trim(rest.substr(sep + 4));
            if (other.path == entry)
                out.push_back({"para", std::string(kFolder) + "/" + target, how});
            else if (target == mine)
                out.push_back({"de", other.path, how});
        }
    }
    return out;
}

std::vector<std::string> collections_of(const Workspace& w, std::string_view entry) {
    std::vector<std::string> out;
    for (const Collection& k : collections(w))
        if (std::find(k.members.begin(), k.members.end(), entry) != k.members.end()) out.push_back(k.title);
    return out;
}

std::vector<Command> personal_commands() {
    const auto both = [](std::initializer_list<Option> o) { return std::vector<Option>(o); };
    return {
        {"diario revisao", "diario revisão", "<semana|mes|ano>",
         "Abre a revisão de um período, com o que ele teve; a síntese é sua",
         both({{"data", "", "<data>", "um dia do período; hoje se omitido"},
               {"editar", "", "", "abre no editor"},
               {"json", "", "", "saída em JSON"}}),
         Scope::Everywhere, review_command},
        {"diario indice novo", "", "<pessoa|lugar|tema> <nome>",
         "Acrescenta ao índice pessoal uma pessoa, um lugar ou um tema",
         both({{"id", "", "<id>", "o identificador; feito do nome se omitido"}, {"json", "", "", "saída em JSON"}}),
         Scope::Everywhere, index_new},
        {"diario indice lista", "diario indice", "", "Lista o índice pessoal, com as entradas que citam cada um",
         both({{"tipo", "", "<tipo>", "pessoa, lugar ou tema"}}), Scope::Everywhere, index_list},
        {"diario indice mostra",
         "",
         "<id>",
         "As entradas que citam uma pessoa, um lugar ou um tema",
         {},
         Scope::Everywhere,
         index_show},
        {"diario indice renomeia",
         "",
         "<id> <nome>",
         "Muda o nome no índice; os vínculos continuam, pelo identificador",
         {},
         Scope::Everywhere,
         index_rename},
        {"diario indice confere",
         "",
         "",
         "Vínculos quebrados e títulos sem identificador",
         {},
         Scope::Everywhere,
         index_check},
        {"diario relaciona", "", "<entrada> <outra>", "Relaciona duas entradas, num sentido, com o que a relação é",
         both({{"como", "", "<texto>", "continua, responde, contradiz…"}, {"remove", "", "", "desfaz a relação"}}),
         Scope::Everywhere, relate_command},
        {"diario relacoes",
         "diario relações",
         "<entrada>",
         "As relações de uma entrada, nos dois sentidos",
         {},
         Scope::Everywhere,
         relations_command},
        {"diario colecao nova", "diario coleção nova", "<título>", "Cria uma coleção de escritos",
         both({{"id", "", "<id>", "o identificador; feito do título se omitido"},
               {"descricao", "", "<texto>", "uma linha sobre a coleção"},
               {"json", "", "", "saída em JSON"}}),
         Scope::Everywhere, collection_new},
        {"diario colecao lista",
         "diario colecoes;diario coleções",
         "",
         "Lista as coleções",
         {},
         Scope::Everywhere,
         collection_list},
        {"diario colecao mostra",
         "",
         "<coleção>",
         "As entradas de uma coleção, na ordem",
         {},
         Scope::Everywhere,
         collection_show},
        {"diario colecao inclui", "", "<coleção> <entrada>", "Põe uma entrada numa coleção, sem copiar o texto",
         both({{"posicao", "", "<n>", "a posição; ao fim se omitida"}}), Scope::Everywhere, collection_include},
        {"diario colecao tira",
         "",
         "<coleção> <entrada>",
         "Tira uma entrada de uma coleção",
         {},
         Scope::Everywhere,
         collection_remove},
        {"diario colecao move", "", "<entrada> <de> <para>", "Passa uma entrada de uma coleção a outra",
         both({{"posicao", "", "<n>", "a posição na outra; ao fim se omitida"}}), Scope::Everywhere, collection_move},
        {"diario colecao ordena",
         "",
         "<coleção> <entrada> <posição>",
         "Muda a posição de uma entrada na coleção",
         {},
         Scope::Everywhere,
         collection_order},
        {"diario colecao renomeia",
         "",
         "<coleção> <título>",
         "Muda o título de uma coleção; o identificador fica",
         {},
         Scope::Everywhere,
         collection_rename},
        {"diario exporta",
         "",
         "<pasta de destino>",
         "Exporta só as entradas escolhidas, com os campos escolhidos; sem --confirmar, mostra o que sairia",
         both({{"entradas", "", "<a,b,...>", "estas entradas, por arquivo ou data"},
               {"colecao", "", "<coleção>", "as entradas de uma coleção"},
               {"de", "", "<data>", "a partir desta data"},
               {"ate", "", "<data>", "até esta data"},
               {"etiqueta", "", "<etiqueta>", "só as com esta etiqueta"},
               {"campos", "", "<lista>", "titulo, data, etiquetas, texto; todos se omitido"},
               {"como", "", "<org|md|txt>", "o formato do arquivo; org se omitido"},
               {"confirmar", "", "", "grava de fato"},
               {"json", "", "", "saída em JSON"}}),
         Scope::Everywhere,
         export_command,
         {.summary = true}},
        {"diario backup", "", "<pasta de destino>",
         "Grava um backup só do diário, verificável e cifrável como os outros",
         both({{"para", "", "<chave>", "cifra com o age para estas chaves"},
               {"senha", "", "", "cifra com o age por uma senha, pedida no terminal"},
               {"prever", "", "", "só diz o que iria"},
               {"json", "", "", "saída em JSON"}}),
         Scope::Everywhere, backup_command},
    };
}

}  // namespace studium::diarium
