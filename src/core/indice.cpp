#include "core/indice.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <functional>
#include <map>
#include <set>

#include "base/error.hpp"
#include "base/files.hpp"
#include "base/json.hpp"
#include "base/sha256.hpp"
#include "base/text.hpp"
#include "core/bibliotheca.hpp"
#include "core/catalog.hpp"
#include "core/diarium.hpp"
#include "core/notae.hpp"

namespace studium::indice {

namespace {

constexpr std::string_view kHeader = "studium-indice";
constexpr size_t kMaxWord = 64;      // longer runs are no words: hashes, encoded data
constexpr size_t kMaxWords = 50000;  // distinct words kept of one document

// The copies the Studium makes of the person's text: found once, where the text is.
bool copies(const std::string& path) {
    return path == "Notae/Versoes" || path == "Notae/Resultados" || path == "Scriptorium/Exportacoes" ||
           path == "Bibliotheca/Exportacoes" || path == "Praesentatio/publicados" || path == "Diarium/Retiradas" ||
           (text::starts_with(path, "Investigatio/experimentos/") && files::name(path) == "execucoes");
}

void walk(const std::string& base, const std::string& relative,
          const std::function<void(const std::string&, const files::Entry&)>& visit) {
    auto entries = files::list(files::join(base, relative));
    std::sort(entries.begin(), entries.end(), [](const auto& a, const auto& b) { return a.name < b.name; });
    for (const files::Entry& e : entries) {
        if (e.name.empty() || e.name.front() == '.' || e.link) continue;
        const std::string path = files::join(relative, e.name);
        if (e.directory) {
            if (!copies(path)) walk(base, path, visit);
        } else if (e.regular && is_text(path) && e.size <= files::kMaxText) {
            visit(path, e);
        }
    }
}

std::string kind_of(std::string_view path) {
    const std::string first(path.substr(0, path.find('/')));
    if (first == path) return "projeto";
    const std::string plain = text::plain(first);
    for (const std::string_view known :
         {"bibliotheca", "notae", "scriptorium", "investigatio", "memoria", "agenda", "praesentatio", "diarium"})
        if (plain == known) return plain;
    return "projeto";
}

// The words of a text: runs of letters and digits, without accents and in lower case; bytes of other scripts count
// as letters, so that words of any language are found.
std::vector<std::string> words_of(std::string_view content) {
    std::set<std::string> seen;
    const std::string plain = text::plain(content);
    std::string word;
    const auto end = [&] {
        if (word.size() >= 2 && word.size() <= kMaxWord && seen.size() < kMaxWords) seen.insert(word);
        word.clear();
    };
    for (const char c : plain) {
        const auto u = static_cast<unsigned char>(c);
        if ((u >= 'a' && u <= 'z') || (u >= '0' && u <= '9') || u >= 0x80)
            word += c;
        else
            end();
    }
    end();
    return {seen.begin(), seen.end()};
}

std::string keyword(std::string_view line, std::string_view name) {
    const std::string head = text::fold(line.substr(0, name.size()));
    return head == name ? text::trim(text::printable(line.substr(name.size()))) : std::string();
}

// What the file says of itself, in its first lines: title, author, date and tags (Org keywords, or the first
// heading of Markdown).
void describe(Doc& d, std::string_view content, Date modified) {
    const bool markdown = files::extension(d.path) == ".md" || files::extension(d.path) == ".markdown";
    for (const std::string& line : text::lines(content.substr(0, std::min<size_t>(content.size(), 8192)))) {
        if (markdown && d.title.empty() && text::starts_with(line, "# ")) d.title = text::trim(line.substr(2));
        if (const std::string v = keyword(line, "#+title:"); !v.empty() && d.title.empty()) d.title = v;
        if (const std::string v = keyword(line, "#+author:"); !v.empty() && d.author.empty()) d.author = v;
        if (const std::string v = keyword(line, "#+date:"); !v.empty() && d.date.empty()) {
            std::string day = v;
            day.erase(std::remove_if(day.begin(), day.end(), [](char c) { return c == '<' || c == '>' || c == '['; }),
                      day.end());
            if (const auto parsed = Date::parse(text::trim(day.substr(0, day.find(' '))), modified))
                d.date = parsed->iso();
        }
        if (const std::string v = keyword(line, "#+filetags:"); !v.empty())
            for (const std::string& t : text::split(v, ':'))
                if (!text::trim(t).empty()) d.tags.push_back(text::plain(text::trim(t)));
    }
    if (d.title.empty()) d.title = files::stem(d.path);
    d.title = text::clip(text::printable(d.title), 160);
    if (d.date.empty()) d.date = modified.iso();
}

// What the modules know of a document beyond its text: the note's identifier, tags and state; the reference's key,
// tags and reading, for the files in its folder.
struct Known {
    std::string id, state;
    std::vector<std::string> tags;
};
std::map<std::string, Known> known(const Workspace& w, const std::string& scope) {
    std::map<std::string, Known> out;
    if (scope == kDiary) return out;
    const auto tags = [](std::string_view list) {
        std::vector<std::string> t;
        for (const std::string& one : text::split(list, ','))
            if (!text::trim(one).empty()) t.push_back(text::plain(text::trim(one)));
        return t;
    };
    try {
        for (const notae::Note& n : notae::list(w, scope))
            if (!n.path.empty()) out[n.path] = {n.id, n.epistemic, tags(n.tags)};
    } catch (const std::exception&) {}  // notae lista says what cannot be read; the search goes on with the text
    try {
        for (const bib::Record& r : bib::list(w, scope)) {
            const std::string folder = bib::directory(r.key);
            if (folder.empty()) continue;
            out["@" + folder] = {r.key, r.reading(), tags(r.get("tags"))};
        }
    } catch (const std::exception&) {}
    return out;
}

void apply(Doc& d, const std::map<std::string, Known>& k) {
    const Known* found = nullptr;
    if (const auto it = k.find(d.path); it != k.end()) found = &it->second;
    if (!found)
        for (std::string folder = files::parent(d.path); !folder.empty() && !found; folder = files::parent(folder))
            if (const auto it = k.find("@" + folder); it != k.end()) found = &it->second;
    d.id = found ? found->id : "";
    d.state = found ? found->state : "";
    std::vector<std::string> tags = d.tags;
    if (found) tags.insert(tags.end(), found->tags.begin(), found->tags.end());
    std::sort(tags.begin(), tags.end());
    tags.erase(std::unique(tags.begin(), tags.end()), tags.end());
    d.tags = std::move(tags);
}

// ---------------------------------------------------------------- the cache, one line per document

std::string escape(std::string_view s) {
    std::string out;
    for (const char c : s) {
        if (c == '\\')
            out += "\\\\";
        else if (c == '\t')
            out += "\\t";
        else if (c == '\n')
            out += "\\n";
        else if (c == '\r')
            out += "\\r";
        else
            out += c;
    }
    return out;
}

std::string unescape(std::string_view s) {
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] != '\\' || i + 1 == s.size()) {
            out += s[i];
            continue;
        }
        const char n = s[++i];
        out += n == 't' ? '\t' : n == 'n' ? '\n' : n == 'r' ? '\r' : n;
    }
    return out;
}

long long number(std::string_view s) {
    long long v = 0;
    for (const char c : s) {
        if (c < '0' || c > '9') throw Error("número");
        v = v * 10 + (c - '0');
    }
    return v;
}

}  // namespace

Index::Index(const Workspace& w, std::string scope) : workspace_(w), scope_(std::move(scope)) {
    folder_ = scope_ == kDiary ? w.root() : w.project_path(scope_);
    load();
}

std::string Index::cache() const {
    const std::string where = sha256(files::absolute(workspace_.root())).substr(0, 16);
    return files::join(files::cache_root(), "indice/" + where + "/" + scope_ + ".idx");
}

std::string Index::problem() const { return problem_; }

void Index::load() {
    docs_.clear();
    from_cache_ = false;
    const files::Loaded l = files::load(cache(), 512u << 20);
    if (l.missing()) return;
    if (!l.ok()) {
        problem_ = "índice ilegível (" + l.reason() + "): refeito";
        return;
    }
    try {
        const std::vector<std::string> lines = text::split(l.bytes, '\n');
        if (lines.size() < 2 || lines[0] != std::string(kHeader) + " " + std::to_string(kFormat))
            throw Error("de outro formato");
        if (lines[1] != "raiz\t" + escape(folder_)) throw Error("de outra pasta");
        for (size_t i = 2; i < lines.size(); ++i) {
            if (lines[i].empty()) continue;
            const std::vector<std::string> f = text::split(lines[i], '\t');
            if (f.size() != 13 || f[0] != "D") throw Error("linha " + std::to_string(i + 1));
            Doc d;
            d.path = unescape(f[1]);
            d.size = number(f[2]);
            d.modified = number(f[3]);
            d.inode = number(f[4]);
            d.kind = f[5];
            d.title = unescape(f[6]);
            d.author = unescape(f[7]);
            d.date = f[8];
            for (const std::string& t : text::split(unescape(f[9]), '\t'))
                if (!t.empty()) d.tags.push_back(t);
            d.id = unescape(f[10]);
            d.state = unescape(f[11]);
            for (const std::string& word : text::split(f[12], ' '))
                if (!word.empty()) d.words.push_back(word);
            docs_.push_back(std::move(d));
        }
        from_cache_ = true;
    } catch (const std::exception& e) {
        docs_.clear();
        problem_ = std::string("índice ") + e.what() + ": refeito";
    }
}

void Index::save() {
    std::string out = std::string(kHeader) + " " + std::to_string(kFormat) + "\nraiz\t" + escape(folder_) + "\n";
    for (const Doc& d : docs_) {
        std::string tags;
        for (const std::string& t : d.tags) tags += (tags.empty() ? "" : "\t") + t;
        out += "D\t" + escape(d.path) + "\t" + std::to_string(d.size) + "\t" + std::to_string(d.modified) + "\t" +
               std::to_string(d.inode) + "\t" + d.kind + "\t" + escape(d.title) + "\t" + escape(d.author) + "\t" +
               d.date + "\t" + escape(tags) + "\t" + escape(d.id) + "\t" + escape(d.state) + "\t" +
               text::join(d.words, " ") + "\n";
    }
    try {
        const std::string path = cache();
        files::make_directories(files::parent(path), 0700);
        files::write_replacing(path, out, 0600);
    } catch (const std::exception& e) {
        problem_ = std::string("índice não gravado: ") + e.what();
    }
}

int Index::refresh(const std::function<void(long)>& progress) {
    std::map<std::string, Doc*> before;
    for (Doc& d : docs_) before[d.path] = &d;
    std::vector<Doc> now;
    int read = 0;
    bool changed = false;
    const std::map<std::string, Known> k = known(workspace_, scope_);
    const auto visit = [&](const std::string& path, const files::Entry& e) {
        const auto it = before.find(path);
        if (it != before.end() && it->second->size == static_cast<long long>(e.size) &&
            it->second->modified == e.modified_ns && it->second->inode == static_cast<long long>(e.inode)) {
            Doc kept = std::move(*it->second);
            const std::vector<std::string> tags = kept.tags;
            const std::string id = kept.id, state = kept.state;
            apply(kept, k);  // a note's tags change in its record, not in its file
            changed = changed || kept.tags != tags || kept.id != id || kept.state != state;
            now.push_back(std::move(kept));
            return;
        }
        const files::Loaded l = files::load(files::join(folder_, path));
        if (!l.ok()) return;  // gone or unreadable since the listing: found next time, if it comes back
        Doc d;
        d.path = path;
        d.size = static_cast<long long>(l.stamp.size);
        d.modified = l.stamp.modified;
        d.inode = static_cast<long long>(l.stamp.inode);
        d.kind = kind_of(path);
        describe(d, l.bytes, Moment::from_unix(d.modified / 1000000000LL).date);
        d.words = words_of(l.bytes);
        apply(d, k);
        now.push_back(std::move(d));
        ++read;
        changed = true;
        if (progress && read % 100 == 0) progress(read);
    };
    if (scope_ == kDiary)
        walk(folder_, std::string(diarium::kFolder), visit);
    else
        walk(folder_, "", visit);
    changed = changed || now.size() != docs_.size();
    docs_ = std::move(now);
    if (changed || !from_cache_) save();
    from_cache_ = true;
    return read;
}

int Index::rebuild(const std::function<void(long)>& progress) {
    docs_.clear();
    from_cache_ = false;
    try {
        files::remove_file(cache());
    } catch (const std::exception&) {}
    return refresh(progress);
}

// ---------------------------------------------------------------- the grammar

const std::vector<std::pair<std::string, std::string>>& filters() {
    static const std::vector<std::pair<std::string, std::string>> v = {
        {"tipo:", "módulo: notae, bibliotheca, scriptorium, investigatio, memoria, agenda, praesentatio"},
        {"etiqueta:", "etiqueta do documento, da nota ou da referência"},
        {"autor:", "parte do #+AUTHOR"},
        {"desde:", "data do documento (#+DATE ou modificação) a partir desta"},
        {"ate:", "data do documento até esta"},
        {"estado:", "estado da nota ou leitura da referência"},
        {"id:", "identificador da nota ou chave da referência"},
        {"em:", "pasta do projeto: em:Notae/Acervo"},
    };
    return v;
}

namespace {

// "nota" is "notae", "referencia" is "bibliotheca": the words the person uses for the modules.
std::string module_word(const std::string& typed) {
    static const std::map<std::string, std::string> aliases = {
        {"nota", "notae"},
        {"notas", "notae"},
        {"referencia", "bibliotheca"},
        {"referencias", "bibliotheca"},
        {"texto", "scriptorium"},
        {"textos", "scriptorium"},
        {"experimento", "investigatio"},
        {"experimentos", "investigatio"},
        {"cartao", "memoria"},
        {"cartoes", "memoria"},
        {"diario", "diarium"},
        {"publicacao", "praesentatio"},
    };
    const std::string plain = text::plain(typed);
    const auto it = aliases.find(plain);
    return it == aliases.end() ? plain : it->second;
}

// The words of an expression, quotes kept together: autor:"Marina Duarte" is one.
std::vector<std::string> tokens(std::string_view s) {
    std::vector<std::string> out;
    std::string current;
    bool quoted = false, any = false;
    for (const char c : s) {
        if (c == '"') {
            quoted = !quoted;
            any = true;
            continue;
        }
        if (!quoted && (c == ' ' || c == '\t')) {
            if (any || !current.empty()) out.push_back(current);
            current.clear();
            any = false;
            continue;
        }
        current += c;
    }
    if (any || !current.empty()) out.push_back(current);
    return out;
}

}  // namespace

Query parse(std::string_view expression, Date today) {
    Query q;
    std::vector<std::string> text;
    for (const std::string& token : tokens(expression)) {
        const size_t colon = token.find(':');
        const std::string name = colon == std::string::npos ? "" : text::plain(token.substr(0, colon));
        const std::string value = colon == std::string::npos ? "" : text::trim(token.substr(colon + 1));
        const bool filter =
            std::any_of(filters().begin(), filters().end(), [&](const auto& f) { return f.first == name + ":"; });
        if (!filter) {
            text.push_back(token);
            continue;
        }
        if (value.empty()) throw Error("Filtro sem valor: " + name + ":. Exemplo: " + name + ":valor");
        if (name == "tipo") q.kinds.push_back(module_word(value));
        if (name == "etiqueta") q.tags.push_back(text::plain(value));
        if (name == "autor") q.authors.push_back(text::plain(value));
        if (name == "estado") q.states.push_back(text::plain(value));
        if (name == "id") q.ids.push_back(text::plain(value));
        if (name == "em") q.folders.push_back(value);
        if (name == "desde" || name == "ate") {
            const auto day = Date::parse(value, today);
            if (!day) throw Error("Data inexistente: " + value + ". Use 2027-03-31 ou 31/03/2027.");
            (name == "desde" ? q.since : q.until) = day;
        }
    }
    q.text = text::trim(text::join(text, " "));
    return q;
}

// ---------------------------------------------------------------- the search

namespace {

bool contains(const std::vector<std::string>& sorted, std::string_view part) {
    if (std::binary_search(sorted.begin(), sorted.end(), std::string(part))) return true;
    return std::any_of(sorted.begin(), sorted.end(),
                       [&](const std::string& w) { return w.find(part) != std::string::npos; });
}

bool passes(const Doc& d, const Query& q) {
    const auto any = [](const std::vector<std::string>& wanted, const auto& test) {
        return wanted.empty() || std::any_of(wanted.begin(), wanted.end(), test);
    };
    if (!any(q.kinds, [&](const std::string& k) { return d.kind == k; })) return false;
    if (!any(q.tags, [&](const std::string& t) { return std::find(d.tags.begin(), d.tags.end(), t) != d.tags.end(); }))
        return false;
    if (!any(q.authors, [&](const std::string& a) { return text::plain(d.author).find(a) != std::string::npos; }))
        return false;
    if (!any(q.states, [&](const std::string& s) { return text::starts_with(text::plain(d.state), s); })) return false;
    if (!any(q.ids, [&](const std::string& i) { return text::starts_with(text::plain(d.id), i); })) return false;
    if (!any(q.folders, [&](const std::string& f) {
            return d.path == f || text::starts_with(d.path, f.back() == '/' ? f : f + "/");
        }))
        return false;
    if (q.since && d.date < q.since->iso()) return false;
    if (q.until && d.date > q.until->iso()) return false;
    // The words of the text must be among the document's: a word cut at either end is a part of one.
    for (const std::string& w : words_of(q.text))
        if (!contains(d.words, w)) return false;
    return true;
}

}  // namespace

Page search(const Workspace& w, const std::vector<std::string>& scopes, const Query& q, int limit, int page) {
    std::vector<Index> open;
    open.reserve(scopes.size());
    for (const std::string& scope : scopes) {
        open.emplace_back(w, scope);
        open.back().refresh();
    }
    std::vector<const Index*> pointers;
    for (const Index& i : open) pointers.push_back(&i);
    return search(pointers, q, limit, page);
}

Page search(const std::vector<const Index*>& indexes, const Query& q, int limit, int page) {
    if (limit < 1 || limit > 1000) throw Error("Limite de busca: use um número entre 1 e 1000.");
    if (page < 1) throw Error("Página: use 1 ou mais.");
    if (q.text.empty() && q.kinds.empty() && q.tags.empty() && q.authors.empty() && q.states.empty() && q.ids.empty() &&
        q.folders.empty() && !q.since && !q.until)
        throw Error("Busca: informe um texto ou um filtro.");
    if (text::has_control(q.text) || q.text.size() > 800) throw Error("Busca: uma linha de até 200 caracteres.");
    const std::string needle = q.accents ? text::fold(q.text) : text::plain(q.text);
    const size_t skip = static_cast<size_t>(page - 1) * static_cast<size_t>(limit);
    size_t seen = 0;
    Page out;
    const auto take = [&](Hit hit) {
        if (seen++ < skip) return true;
        if (out.hits.size() == static_cast<size_t>(limit)) {
            out.more = true;
            return false;
        }
        out.hits.push_back(std::move(hit));
        return true;
    };
    for (const Index* index : indexes) {
        const std::string& scope = index->scope();
        for (const Doc& d : index->docs()) {
            if (!passes(d, q)) continue;
            if (q.text.empty()) {
                if (!take({scope, d.path, d.title, d.kind, 0, d.title})) return out;
                continue;
            }
            // The document as it is now: the index chose it, the text decides.
            const files::Loaded l = files::load(files::join(index->folder(), d.path));
            if (!l.ok()) continue;
            int number = 0;
            for (const std::string& line : text::lines(l.bytes)) {
                ++number;
                if ((q.accents ? text::fold(line) : text::plain(line)).find(needle) == std::string::npos) continue;
                if (!take({scope, d.path, d.title, d.kind, number, text::clip(text::trim(text::printable(line)), 240)}))
                    return out;
            }
        }
    }
    return out;
}

// ---------------------------------------------------------------- commands

namespace {

std::vector<std::string> scopes_of(const Context& c, const Arguments& a) {
    std::vector<std::string> out;
    if (a.has("diario") && !a.has("todos")) return {std::string(kDiary)};
    if (a.has("todos") || c.project.empty()) {
        for (const Project& p : c.workspace.projects()) out.push_back(p.id);
    } else {
        out.push_back(c.project);
    }
    if (a.has("diario")) out.emplace_back(kDiary);
    return out;
}

std::string seconds(double s) {
    char b[32];
    std::snprintf(b, sizeof b, "%.1f", s);
    std::string out = b;
    std::replace(out.begin(), out.end(), '.', ',');
    return out + " s";
}

Result rebuild_command(Context& c, const Arguments& a) {
    Result r;
    r.heads = {"Escopo", "Documentos", "Tempo"};
    long total = 0;
    const std::vector<std::string> scopes = scopes_of(c, a);
    long at = 0;
    for (const std::string& scope : scopes) {
        // Where it is (UI-CMD-011): which index, how many of its documents, and how many indexes of how many.
        const std::string what = scope == kDiary ? "índice do Diarium" : "índice de " + scope;
        c.step(what, at, static_cast<long>(scopes.size()));
        const auto start = std::chrono::steady_clock::now();
        Index index(c.workspace, scope);
        index.rebuild([&](long read) {
            c.step(what + ": " + text::count(read, "documento lido", "documentos lidos"), at,
                   static_cast<long>(scopes.size()));
        });
        ++at;
        const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        r.rows.push_back({scope, std::to_string(index.docs().size()), seconds(took)});
        total += static_cast<long>(index.docs().size());
        if (!index.problem().empty()) r.text += "Aviso: " + scope + ": " + index.problem() + ".\n";
    }
    r.message = "Índice refeito: " + text::count(total, "documento", "documentos") + ". Os arquivos não mudaram.";
    return r;
}

Result status_command(Context& c, const Arguments& a) {
    Result r;
    r.heads = {"Escopo", "Documentos", "Palavras", "Arquivo"};
    r.json = Json::array();
    for (const std::string& scope : scopes_of(c, a)) {
        Index index(c.workspace, scope);
        const bool cached = index.from_cache();
        index.refresh();
        size_t words = 0;
        for (const Doc& d : index.docs()) words += d.words.size();
        r.rows.push_back(
            {scope, std::to_string(index.docs().size()), std::to_string(words), files::shorten(index.cache())});
        r.json.push(Json::object()
                        .set("escopo", scope)
                        .set("documentos", static_cast<long long>(index.docs().size()))
                        .set("palavras", static_cast<long long>(words))
                        .set("arquivo", index.cache())
                        .set("estava_em_cache", cached));
        if (!index.problem().empty()) r.text += "Aviso: " + scope + ": " + index.problem() + ".\n";
    }
    return r;
}

}  // namespace

std::vector<Command> commands() {
    const std::vector<Option> scope = {{"todos", "", "", "todos os projetos"}, {"diario", "", "", "o Diarium"}};
    std::vector<Option> listing = scope;
    listing.push_back({"json", "", "", "saída em JSON"});
    return {
        {"indice reconstroi",
         "indice reconstrói;indice refaz",
         "",
         "Refaz o índice da busca a partir dos arquivos; nada da pesquisa muda",
         scope,
         Scope::Everywhere,
         rebuild_command,
         {.background = always}},
        {"indice situacao", "indice situação;indice estado", "", "Mostra o que o índice da busca tem e onde fica",
         listing, Scope::Everywhere, status_command},
    };
}

}  // namespace studium::indice
