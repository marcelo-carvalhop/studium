#include "core/dicionario.hpp"

#include <algorithm>
#include <cerrno>
#include <unistd.h>
#include <map>
#include <set>
#include <tuple>

#include "base/files.hpp"
#include "base/sha256.hpp"
#include "base/text.hpp"
#include "core/bibliotheca.hpp"
#include "core/investigatio.hpp"
#include "core/markup.hpp"
#include "core/notae.hpp"

namespace studium::dicionario {
namespace {
using namespace scriptorium;
constexpr size_t max_items = 40000;
constexpr size_t max_scan = 32 * files::kMaxText;
constexpr std::string_view bib_path = "Bibliotheca/referencias.bib";

bool safe_id(std::string_view id) { return !id.empty() && id.size() <= 256 && markup::citation_key(id); }
bool safe_name(std::string_view path) {
    return !path.empty() && path.size() <= 4096 && text::valid_utf8(path) && !text::has_control(path) &&
           path.find_first_of("[]{}#\\") == path.npos && path.find(" :fixada ") == path.npos;
}
std::string clean(std::string_view v) { return text::clip(text::printable(v), 240); }
std::string value(std::string_view line) {
    auto i = line.find(':');
    return i == line.npos ? "" : text::trim(line.substr(i + 1));
}
void issue(Item& i, std::string_view state, bool block = false) {
    if (i.state == "disponível") i.state.clear();
    if (!i.state.empty()) i.state += "; ";
    i.state += state;
    if (block) i.usable = false;
}
Item make(std::string id, std::string type, std::string title, std::string path, std::string insertion, std::string key,
          std::string origin, int line = 0) {
    Item i;
    i.id = std::move(id);
    i.type = std::move(type);
    i.title = clean(title);
    i.path = std::move(path);
    i.insertion = std::move(insertion);
    i.key = std::move(key);
    i.origin = std::move(origin);
    i.line = line;
    i.state = "disponível";
    return i;
}
bool kind_is(std::string_view want, std::string_view kind) {
    return want.empty() || text::plain(want) == text::plain(kind);
}
void append(Catalogue& cat, Item i) {
    if (cat.items.size() >= max_items) {
        cat.complete = false;
        return;
    }
    if (!i.usable) i.insertion.clear();
    cat.items.push_back(std::move(i));
}
std::string note_kind(const notae::Note& n) {
    if (n.type == "tabela") return "Tabelas";
    if (n.type == "formula") return "Fórmulas";
    if (n.type == "codigo") return "Código";
    if (n.type == "citacao") return "Citações";
    if (n.type == "ensaio" || n.type == "tecnica") return "Textos";
    return {};
}
bool permitted_note(const notae::Note& n) {
    return !n.legacy && !n.archived && !n.missing && n.problem.empty() && n.format == "org" &&
           (n.epistemic == "confirmado" || n.epistemic == "nao-classificada") && n.type != "indice" &&
           n.type != "decisao" && n.type != "post-it" && n.type != "tarefa" && n.type != "diario";
}
bool public_note(const std::string& root, const notae::Note& n) {
    if (!permitted_note(n)) return false;
    auto raw = files::load_beneath(root, n.path);
    if (!raw.ok() || !text::valid_utf8(raw.bytes)) return false;
    try {
        const auto visible = editorial_lines(raw.bytes);
        const auto ls = text::lines(raw.bytes);
        // Reject empty/private-only notes and directives that the compiler refuses.
        bool body = false;
        for (size_t k = 0; k < ls.size(); ++k) {
            if (!visible[k]) continue;
            const auto t = text::fold(text::trim(ls[k]));
            if (t.starts_with("#+include:") || t.starts_with("#+setupfile:") || t.starts_with("#+latex_header:") ||
                t.starts_with("#+html_head:") || t.starts_with("#+call:") || t.starts_with("#+bind:"))
                return false;
            if (!t.empty() && (!t.starts_with("#+") || t.starts_with("#+begin_"))) body = true;
        }
        // Also detects unterminated comment/private regions recognized by Notae.
        (void)notae::publishable(raw.bytes, "org");
        return body;
    } catch (const Error&) {
        return false;
    }
}
std::vector<std::string> membership(const std::vector<Work>& works, std::string_view path, int line) {
    std::vector<std::string> out;
    for (const auto& w : works)
        for (const auto& s : w.sections)
            if (s.included && !s.missing && source_path(s.path) == path &&
                (!fragment_address(s.path) || (line >= s.title_line && line < s.fragment_end))) {
                out.push_back(w.slug);
                break;
            }
    return out;
}
struct Definition {
    std::string key, title;
    int line;
    std::string target;
};
bool named_foot(std::string_view k) {
    return !k.empty() && k.size() <= 80 &&
           k.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") == k.npos;
}
// Read only public, typed labels; a pending label must actually introduce the matching kind of object.
std::vector<Definition> definitions(std::string_view raw) {
    const auto ls = text::lines(raw);
    const auto visible = editorial_lines(raw);
    std::vector<Definition> out;
    std::string label, caption;
    for (size_t k = 0; k < ls.size(); ++k) {
        if (!visible[k]) {
            label.clear();
            caption.clear();
            continue;
        }
        const auto t = text::trim(ls[k]), low = text::fold(t);
        if (low.starts_with("#+label:")) {
            label = value(t);
            continue;
        }
        if (low.starts_with("#+caption:")) {
            caption = value(t);
            continue;
        }
        if (low.starts_with("#+attr_") || t.empty()) continue;
        if (!label.empty()) {
            const bool figure = label.starts_with("fig:") && t.starts_with("[[file:") && t.ends_with("]]");
            const bool table = label.starts_with("tab:") && t.starts_with("|");
            const bool formula =
                label.starts_with("eq:") &&
                (low.starts_with("#+begin_formula") || low.starts_with("#+begin_equation") ||
                 low.starts_with("#+begin_latex") || low == "$$" || low == "\\[" || low.starts_with("\\begin{"));
            const bool code = label.starts_with("cod:") && low.starts_with("#+begin_src");
            if ((figure || table || formula || code) && safe_id(label))
                out.push_back(
                    {label, caption.empty() ? label : caption, int(k + 1), figure ? t.substr(7, t.size() - 9) : ""});
        }
        label.clear();
        caption.clear();
        if (ls[k].starts_with("[fn:")) {
            const auto end = ls[k].find(']', 4);
            if (end != ls[k].npos && named_foot(std::string_view(ls[k]).substr(4, end - 4)) && end + 1 < ls[k].size() &&
                ls[k][end + 1] == ' ')
                out.push_back({"fn:" + ls[k].substr(4, end - 4), "Rodapé " + ls[k].substr(4, end - 4), int(k + 1), {}});
        }
    }
    return out;
}
void bibliography(Catalogue& cat, const Workspace& w, const std::string& p) {
    const auto root = w.project_path(p);
    auto raw = files::load_beneath(root, bib_path, 16 * 1024 * 1024);
    if (!raw.ok() && !raw.missing()) cat.complete = false;
    auto refs = raw.ok() ? parse_bibtex(raw.bytes) : std::vector<Reference>{};
    auto records = bib::list(w, p);
    std::map<std::string, std::vector<Reference>> keys;
    for (auto& r : refs) keys[r.key].push_back(std::move(r));
    std::map<std::string, const bib::Record*> registered;
    std::map<std::string, std::set<std::string>> groups;
    for (const auto& r : records) {
        registered[r.key] = &r;
        keys.try_emplace(r.key);
        if (r.retired() || !r.data.str("fundida_em").empty()) continue;
        for (auto field : {"doi", "isbn", "pmid", "pmcid", "arxiv", "url", "sha256"}) {
            auto v = text::plain(r.get(field));
            if (!v.empty()) groups[std::string(field) + ":" + v].insert(r.key);
        }
        if (!r.get("author").empty() && !r.get("date").empty() && !r.get("title").empty())
            groups["metadata:" + text::plain(r.get("title") + "|" + r.get("author") + "|" + r.get("date").substr(0, 4))]
                .insert(r.key);
    }
    std::set<std::string> duplicate;
    for (auto& [_, members] : groups)
        if (members.size() > 1) duplicate.insert(members.begin(), members.end());
    // Use Bibliotheca's fingerprint cache; no PDF text/abstract is indexed.
    auto sources = bib::all_source_states(w, p, records);
    for (auto& [key, found] : keys) {
        if (!safe_id(key)) continue;
        const bib::Record* r = registered.count(key) ? registered.at(key) : nullptr;
        const Reference* ref = found.empty() ? nullptr : &found.front();
        auto i = make("cite:" + key, "Citações",
                      ref ? ref->title
                      : r ? r->get("title")
                          : key,
                      std::string(bib_path), "[cite:@" + key + "]", key, "Bibliotheca");
        if (ref) {
            i.author = clean(ref->author);
            i.year = clean(ref->year);
        }
        if (r) {
            i.tags = clean(r->get("tags"));
            if (!ref) {
                i.author = clean(r->get("author"));
                i.year = clean(r->get("date").substr(0, 4));
            }
            if (r->retired() || !r->data.str("fundida_em").empty()) issue(i, "retirada", true);
            if (!r->problem.empty()) issue(i, "registro ilegível", true);
            if (r->legacy)
                issue(i, "legada");
            else if (r->missing)
                issue(i, "fonte ausente");
            if (const Json* e = r->data.find("editorial"); e && e->is_object())
                issue(i, bib::editorial_label(e->str("situacao")));
            if (const auto it = sources.find(key); it != sources.end())
                for (const auto& s : it->second)
                    if (s.current && s.state != "íntegra")
                        issue(i, "fonte " + s.state, s.state == "alterada" || s.state == "ilegível");
        } else
            issue(i, "legada");
        if (!ref) issue(i, "chave ausente no BibTeX", true);
        if (found.size() > 1) issue(i, "chave duplicada", true);
        if (duplicate.count(key)) issue(i, "possível duplicata");
        append(cat, std::move(i));
    }
}
}  // namespace

Catalogue catalogue(const Workspace& w, const std::string& p, std::string_view kind) {
    Catalogue cat;
    const auto root = w.project_path(p);
    const bool all = kind.empty();
    if (kind_is(kind, "Citações") || kind == "chaves") bibliography(cat, w, p);
    std::set<std::string> valid_cites;
    for (const auto& i : cat.items)
        if (i.usable && i.state.find("legada") == i.state.npos && i.state.find("ausente") == i.state.npos)
            valid_cites.insert(i.key);
    // Citation-only completion does not need to read the notes, experiments or manuscript.
    if (kind == "chaves") return cat;
    if (all || kind_is(kind, "Tabelas") || kind_is(kind, "Fórmulas") || kind_is(kind, "Código") ||
        kind_is(kind, "Textos") || kind_is(kind, "Rodapés") || kind_is(kind, "Citações")) {
        for (const auto& n : notae::list(w, p)) {
            if (!safe_id(n.id) || !safe_name(n.path) || !public_note(root, n)) continue;
            const auto type = note_kind(n);
            if (type == "Citações" && !valid_cites.count(n.reference)) continue;
            if (!type.empty() && kind_is(kind, type)) {
                auto i = make("nota:" + n.id, type, n.title, n.path, "\n" + notae::marker(n.id) + "\n", n.id, "Notae");
                i.tags = clean(n.tags);
                if (n.epistemic != "confirmado") issue(i, "não classificada");
                append(cat, std::move(i));
            }
            if (n.type != "citacao" && n.type != "tabela" && n.type != "formula" && n.type != "codigo" &&
                kind_is(kind, "Rodapés")) {
                auto i = make("rodape:" + n.id, "Rodapés", n.title, n.path, "", n.id, "Notae");
                i.tags = clean(n.tags);
                issue(i, "selecionar trecho publicável");
                append(cat, std::move(i));
            }
        }
    }
    auto asset = [&](std::string path, std::string origin, bool stale = false) {
        if (!safe_name(path)) return;
        try {
            if (!files::is_file(files::safe(root, path))) return;
        } catch (const Error&) {
            return;
        }
        const auto ext = files::extension(path);
        const bool image = ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".svg";
        if (!(image || (ext == ".csv" && origin == "Investigatio")) || !kind_is(kind, image ? "Figuras" : "Tabelas"))
            return;
        const auto title = clean(files::stem(path));
        // Path-based identity distinguishes objects with equal base names. The label is stable across catalogue
        // rebuilds.
        const auto label = "fig:" + text::slug(title).substr(0, 50) + "-" + sha256(path).substr(0, 12);
        auto i =
            image ? make("figura:" + path, "Figuras", title, path,
                         "\n#+CAPTION: " + title + "\n#+LABEL: " + label + "\n[[file:" + path + "]]\n", label, origin)
                  : make("csv:" + path, "Tabelas", title, path, "\n#+TRANSCLUIR: " + path + "\n", path, origin);
        if (stale) issue(i, "desatualizado", true);
        append(cat, std::move(i));
    };
    if (all || kind_is(kind, "Figuras") || kind_is(kind, "Tabelas")) {
        auto walk = [&](auto&& self, const std::string& folder, int depth, const std::string& origin) -> void {
            if (depth > 5 || cat.items.size() >= max_items) {
                cat.complete = false;
                return;
            }
            try {
                for (const auto& f : files::list(files::safe(root, folder))) {
                    if (f.link || f.name.starts_with(".")) continue;
                    const auto path = folder + "/" + f.name;
                    if (f.directory)
                        self(self, path, depth + 1, origin);
                    else if (f.regular)
                        asset(path, origin);
                }
            } catch (const Error&) {
                cat.complete = false;
            }
        };
        walk(walk, "Scriptorium/figuras", 0, "Scriptorium");
        // No scan of arbitrary private inputs or Notae/Resultados: only the declared published outputs.
        for (const auto& e : investigatio::experiments(w, p)) {
            if (e.retired || e.active.empty()) continue;
            try {
                const auto m = investigatio::manifest(w, p, e, e.active);
                if (!m || !m->published) continue;
                const auto protocol = files::load_beneath(root, e.path);
                if (!protocol.ok()) continue;
                std::set<std::string> restricted;
                for (const auto& l : text::lines(protocol.bytes))
                    if (text::fold(l).starts_with("#+dados_restritos:"))
                        for (const auto& v : text::split(value(l), ';')) restricted.insert(text::trim(v));
                const bool stale = investigatio::currency(w, p, e).stale();
                std::set<std::string> outputs;
                for (const auto& f : m->outputs) outputs.insert(e.folder + "/" + f.path);
                for (const auto& f : investigatio::artifacts(w, p, e))
                    if (outputs.count(f.path) && !restricted.count(files::name(f.path)) && !restricted.count(f.path) &&
                        !restricted.count(files::relative(e.folder, f.path)))
                        asset(f.path, "Investigatio", stale);
            } catch (const Error&) {
                cat.complete = false;
            }
        }
        // Imported figures from active reference files, never the entire reference directory.
        for (const auto& b : bib::list(w, p))
            if (!b.retired() && !b.legacy && !b.missing && b.problem.empty() &&
                b.get("file").starts_with(bib::directory(b.key) + "/Fontes/"))
                asset(b.get("file"), "Bibliotheca");
    }
    if (all || kind_is(kind, "Objetos") || kind_is(kind, "Rodapés") || kind_is(kind, "Âncoras")) {
        std::vector<Work> works;
        for (const auto& slug : work_slugs(w, p)) try {
                works.push_back(work(w, p, slug));
            } catch (const Error&) {
                cat.complete = false;
            }
        size_t scanned = 0;
        for (const auto& doc : w.documents(p, "Scriptorium")) {
            if (!manuscript_path(doc.path)) continue;
            if (doc.size > max_scan - scanned) {
                cat.complete = false;
                break;
            }
            const auto raw = files::load_beneath(root, doc.path);
            if (!raw.ok()) {
                cat.complete = false;
                continue;
            }
            scanned += raw.bytes.size();
            if (kind_is(kind, "Âncoras") && safe_name(doc.path)) {
                const auto visible = editorial_lines(raw.bytes);
                for (const auto& f : fragments(raw.bytes))
                    if (f.problem.empty() && f.line > 0 && size_t(f.line) <= visible.size() &&
                        visible[size_t(f.line - 1)]) {
                        auto i = make("transclusao:" + doc.path + "#" + f.id, "Âncoras", f.title, doc.path,
                                      "\n#+TRANSCLUIR: " + doc.path + "#" + f.id + "\n", f.id, "Scriptorium", f.line);
                        i.works = membership(works, doc.path, f.line);
                        append(cat, std::move(i));
                    }
            }
            for (const auto& d : definitions(raw.bytes)) {
                const bool foot = d.key.starts_with("fn:");
                if (!kind_is(kind, foot ? "Rodapés" : "Objetos")) continue;
                auto i = make(foot ? "rodape-local:" + doc.path + "#" + d.key.substr(3) : "objeto:" + d.key,
                              foot ? "Rodapés" : "Objetos", d.title, doc.path,
                              (foot ? "[" : "[[") + d.key + (foot ? "]" : "]]"), d.key, "Scriptorium", d.line);
                i.works = membership(works, doc.path, d.line);
                if (!d.target.empty()) {
                    auto f = d.target.substr(0, d.target.find("]["));
                    try {
                        if (!(f.starts_with("Scriptorium/") || f.starts_with("Bibliotheca/") ||
                              f.starts_with("Notae/") || f.starts_with("Investigatio/")))
                            f = files::normalize(files::join(files::parent(doc.path), f));
                        if (!files::is_file(files::safe(root, f))) issue(i, "figura ausente", true);
                    } catch (const Error&) {
                        issue(i, "arquivo inválido", true);
                    }
                }
                append(cat, std::move(i));
            }
        }
    }
    if (kind_is(kind, "Glossário")) {
        const auto loaded = files::load_beneath(root, kGlossary);
        if (loaded.ok()) {
            const auto lines = text::lines(loaded.bytes);
            const auto visible = editorial_lines(loaded.bytes);
            for (size_t n = 0; n < lines.size(); ++n) {
                if (!visible[n] || !lines[n].starts_with("* ")) continue;
                const auto term = markup::strip_tags(text::trim(lines[n].substr(2)));
                std::string id = text::slug(term), abbreviation;
                for (size_t j = n + 1; j < lines.size() && !lines[j].starts_with("* "); ++j) {
                    auto v = text::trim(lines[j]);
                    if (text::fold(v) == ":properties:") {
                        for (++j; j < lines.size() && text::fold(text::trim(lines[j])) != ":end:"; ++j) {
                            v = text::trim(lines[j]);
                            if (text::fold(v).starts_with(":id:")) id = text::trim(v.substr(4));
                            if (text::fold(v).starts_with(":sigla:")) abbreviation = text::trim(v.substr(7));
                        }
                        break;
                    }
                }
                if (safe_id(id)) {
                    auto i = make("glossario:" + id, "Glossário", term, std::string(kGlossary), "[[gls:" + id + "]]",
                                  id, "Scriptorium", int(n + 1));
                    i.tags = clean(abbreviation);
                    append(cat, std::move(i));
                }
            }
        }
    }
    // Keys/labels duplicated across distinct source locations must not silently pick the first.
    std::map<std::string, int> counts;
    for (const auto& i : cat.items) ++counts[i.id];
    for (auto& i : cat.items)
        if (counts[i.id] > 1) {
            issue(i, "identificador duplicado", true);
            i.insertion.clear();
        }
    std::sort(cat.items.begin(), cat.items.end(), [](const Item& a, const Item& b) {
        return std::tie(a.type, a.id, a.path, a.line) < std::tie(b.type, b.id, b.path, b.line);
    });
    return cat;
}

bool matches(const Item& i, std::string_view query, std::string_view kind, std::string_view work) {
    if (!kind_is(kind, i.type)) return false;
    if (!work.empty() && i.origin == "Scriptorium" && i.type != "Glossário" && i.line > 0 &&
        std::find(i.works.begin(), i.works.end(), work) == i.works.end())
        return false;
    const auto hay = text::plain(i.id + " " + i.key + " " + i.title + " " + i.author + " " + i.year + " " + i.tags +
                                 " " + i.origin + " " + i.type + " " + i.state + " " + i.path + " " + i.insertion);
    for (const auto& word : text::words(text::plain(query)))
        if (hay.find(word) == hay.npos) return false;
    return true;
}

Json item_json(const Item& i) {
    Json works = Json::array();
    for (const auto& w : i.works) works.push(w);
    return Json::object()
        .set("id", i.id)
        .set("tipo", i.type)
        .set("titulo", i.title)
        .set("arquivo", i.path)
        .set("insercao", i.insertion)
        .set("chave", i.key)
        .set("autor", i.author)
        .set("ano", i.year)
        .set("etiquetas", i.tags)
        .set("origem", i.origin)
        .set("estado", i.state)
        .set("inserivel", i.usable)
        .set("linha", i.line)
        .set("obras", std::move(works));
}

namespace {
std::vector<Location> occurrences(std::string_view path, std::string_view buffer) {
    std::vector<Location> out;
    const auto lines = text::lines(buffer);
    const auto visible = editorial_lines(buffer);
    auto add = [&](std::string id, size_t row, size_t col) {
        out.push_back({std::move(id), std::string(path), "", int(row + 1), int(col + 1), {}});
    };
    for (size_t n = 0; n < lines.size(); ++n) {
        if (!visible[n]) continue;
        const std::string_view l = lines[n];
        const auto t = text::trim(l), low = text::fold(t);
        if (low.starts_with("#+transcluir:") || t.starts_with("{{notae:")) {
            try {
                auto c = parse_call(t);
                if (c.note)
                    add("nota:" + c.target + (c.pin.empty() ? "" : "@" + c.pin), n, l.find(t));
                else if (files::extension(c.target) == ".csv")
                    add("csv:" + c.target, n, l.find(t));
                else
                    add("transclusao:" + c.target + (c.pin.empty() ? "" : "@" + c.pin), n, l.find(t));
            } catch (const Error&) {
                add("transclusao:inválida", n, l.find(t));
            }
            continue;
        }
        if (t.starts_with("[[file:") && t.ends_with("]]")) {
            const auto target = t.substr(7, t.size() - 9);
            const auto desc = target.find("][");
            const auto f = target.substr(0, desc);
            const auto ext = files::extension(f);
            if (ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".svg") {
                const auto rel = f.starts_with("Scriptorium/") || f.starts_with("Bibliotheca/") ||
                                         f.starts_with("Notae/") || f.starts_with("Investigatio/")
                                     ? f
                                     : files::normalize(files::join(files::parent(path), f));
                add("figura:" + rel, n, l.find(t));
                continue;
            }
        }
        if (low.starts_with("#+") && !low.starts_with("#+caption:") && !low.starts_with("#+attr_studium:")) continue;
        // Mask inline literal spans with spaces to retain the physical byte offsets.
        std::string prose(l);
        for (size_t begin = 0; begin < prose.size(); ++begin) {
            if (prose[begin] != '=' && prose[begin] != '~') continue;
            if (begin && !markup::is_space(prose[begin - 1]) && prose[begin - 1] != '(') continue;
            const auto end = prose.find(prose[begin], begin + 1);
            if (end != prose.npos && end > begin + 1) {
                std::fill(prose.begin() + long(begin), prose.begin() + long(end + 1), ' ');
                begin = end;
            }
        }
        // citation_groups recognizes multi-key groups; scan their individual @ calls with exact offsets.
        for (const auto& token : markup::manuscript_tokens(prose)) {
            if (token.kind == markup::Token::Citation)
                add("cite:" + std::string(token.key), n, token.at);
            else if (token.kind == markup::Token::BracketCitation) {
                const auto inner = std::string_view(prose).substr(token.at + 6, token.length - 7);
                for (const auto& k : markup::citation_groups(inner))
                    if (k.kind == markup::Token::Citation) add("cite:" + std::string(k.key), n, token.at + 6 + k.at);
            } else if (token.kind == markup::Token::Figure)
                add("objeto:fig:" + std::string(token.key), n, token.at);
            else if (token.kind == markup::Token::Object)
                add("objeto:" + std::string(token.key), n, token.at);
            else if (token.kind == markup::Token::Term)
                add("glossario:" + std::string(token.key), n, token.at);
        }
        for (size_t pos = prose.find("[fn:"); pos != prose.npos; pos = prose.find("[fn:", pos + 4)) {
            const auto end = prose.find(']', pos + 4);
            if (end == prose.npos) break;
            const auto label = std::string_view(prose).substr(pos + 4, end - pos - 4);
            if (named_foot(label) && !(pos == 0 && end + 1 < prose.size() && prose[end + 1] == ' ') &&
                !(pos && prose[pos - 1] == '\\'))
                add("rodape-local:" + std::string(path) + "#" + std::string(label), n, pos);
        }
    }
    return out;
}
Json location_json(const Location& u) {
    Json works = Json::array();
    for (const auto& w : u.works) works.push(w);
    return Json::object()
        .set("id", u.id)
        .set("arquivo", u.path)
        .set("linha", u.line)
        .set("coluna", u.column)
        .set("estado", u.state)
        .set("obras", std::move(works));
}
std::string read_buffer() {
    std::string out;
    char chunk[8192];
    for (;;) {
        const auto count = ::read(STDIN_FILENO, chunk, sizeof chunk);
        if (count < 0 && errno == EINTR) continue;
        if (count < 0) throw Error("Não foi possível ler o buffer.");
        if (count == 0) break;
        out.append(chunk, size_t(count));
        if (out.size() > files::kMaxText) throw Error("Buffer acima do limite de 2 MB.");
    }
    if (!text::valid_utf8(out) || out.find(char(0)) != out.npos) throw Error("Buffer ilegível ou não UTF-8.");
    return out;
}
void version(const Arguments& a) {
    if (a.get("api", "1") != "1") throw UsageError("Versão de API não suportada: use --api 1.");
}
void destination(const Workspace& w, const std::string& p, std::string_view path) {
    if (!manuscript_path(path)) throw Error("Informe um texto Org do Scriptorium.");
    (void)files::safe(w.project_path(p), path);
}
const Option api{"api", "", "<n>", "versão do contrato JSON (1)"};
const Option work_option{"obra", "", "<id>", "restringe aos objetos desta obra"};
Result locations_result(std::vector<Location> rows, bool complete) {
    Result r;
    r.heads = {"Identificador", "Arquivo", "Linha", "Coluna", "Obras", "Situação"};
    Json found = Json::array();
    for (const auto& u : rows) {
        r.rows.push_back(
            {u.id, u.path, std::to_string(u.line), std::to_string(u.column), text::join(u.works, ", "), u.state});
        found.push(location_json(u));
    }
    r.json = Json::object().set("api", api_version).set("completo", complete).set("itens", std::move(found));
    return r;
}
}  // namespace

std::vector<Location> inspect(const Catalogue& cat, std::string_view path, std::string_view buffer) {
    auto calls = occurrences(path, buffer);
    std::map<std::string, std::vector<const Item*>> lookup;
    for (const auto& i : cat.items)
        // The unsaved buffer supersedes the same source's previously saved definitions.
        if (!(i.path == path && i.line > 0 && (i.id.starts_with("objeto:") || i.id.starts_with("rodape-local:"))))
            lookup[i.id].push_back(&i);
    std::map<std::string, int> local;
    for (const auto& d : definitions(buffer))
        ++local[d.key.starts_with("fn:") ? "rodape-local:" + std::string(path) + "#" + d.key.substr(3)
                                         : "objeto:" + d.key];
    for (auto& u : calls) {
        const auto i = lookup.find(u.id);
        const int local_count = local[u.id];
        const size_t other_count = i == lookup.end() ? 0 : i->second.size();
        if (u.id == "transclusao:inválida")
            u.state = "transclusão inválida";
        else if ((u.id.starts_with("transclusao:") && i == lookup.end()) ||
                 (u.id.starts_with("nota:") && u.id.find('@') != u.id.npos)) {
            u.state = "conferir transclusão na auditoria";
        } else if (local_count + other_count > 1)
            u.state = "identificador duplicado";
        else if (local_count)
            u.state = "disponível no buffer";
        else if (i != lookup.end())
            u.state = i->second.front()->state;
        else
            u.state = cat.complete ? "ausente" : "não localizado; catálogo parcial";
    }
    return calls;
}

std::vector<Location> usages(const Workspace& w, const std::string& p, const Catalogue& cat, std::string_view id) {
    (void)cat;
    std::vector<Location> out;
    const auto root = w.project_path(p);
    std::vector<Work> works;
    for (const auto& slug : work_slugs(w, p)) works.push_back(work(w, p, slug));
    size_t scanned = 0;
    for (const auto& doc : w.documents(p, "Scriptorium")) {
        if (!manuscript_path(doc.path)) continue;
        const auto raw = files::load_beneath(root, doc.path);
        if (!raw.ok() || raw.bytes.size() > max_scan - scanned)
            throw Error("Consulta de usos incompleta; arquivo ilegível ou limite de leitura.");
        scanned += raw.bytes.size();
        for (auto& u : occurrences(doc.path, raw.bytes))
            if (u.id == id) {
                u.works = membership(works, doc.path, u.line);
                u.state = "chamada";
                out.push_back(std::move(u));
            }
    }
    return out;
}

std::vector<Command> commands() {
    return {
        {"scriptorium dicionario",
         "",
         "[consulta]",
         "Consulta o catálogo local de redação",
         {api,
          work_option,
          {"tipo", "", "<tipo>", "categoria; chaves limita às referências BibTeX"},
          {"limite", "", "<n>", "máximo de resultados, entre 1 e 40000"},
          {"arquivo", "", "<texto>", "limita rodapés locais ao texto"},
          {"todos", "", "", "inclui registros não inseríveis"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             version(a);
             const auto p = c.need_project(), kind = a.get("tipo"), path = a.get("arquivo");
             if (!path.empty()) destination(c.workspace, p, path);
             const auto slug = a.get("obra");
             if (!slug.empty()) (void)work(c.workspace, p, slug);
             const auto number = a.get("limite", "200");
             if (number.empty() || number.size() > 5 || number.find_first_not_of("0123456789") != number.npos)
                 throw UsageError("Limite inválido.");
             const int limit = std::stoi(number);
             if (limit < 1 || limit > int(max_items)) throw UsageError("Limite entre 1 e 40000.");
             const auto cat = catalogue(c.workspace, p, kind);
             Result r;
             r.heads = {"Tipo", "Identificador", "Título", "Situação"};
             Json items = Json::array();
             int total = 0;
             for (const auto& i : cat.items) {
                 if ((!a.has("todos") && !i.usable) ||
                     (i.id.starts_with("rodape-local:") && !path.empty() && i.path != path) ||
                     (i.id.starts_with("transclusao:") && i.path == path) ||
                     !matches(i, a.rest(), kind == "chaves" ? "Citações" : kind, slug))
                     continue;
                 ++total;
                 if (int(items.items().size()) >= limit) continue;
                 r.rows.push_back({i.type, i.id, i.title, i.state});
                 items.push(item_json(i));
             }
             r.json = Json::object()
                          .set("api", api_version)
                          .set("completo", cat.complete && total <= limit)
                          .set("total", total)
                          .set("itens", std::move(items));
             r.message = text::count(total, "material", "materiais");
             return r;
         }},
        {"scriptorium dicionario usos",
         "",
         "<id>",
         "Localiza chamadas em textos e nas obras que os incluem",
         {api, work_option},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             version(a);
             auto p = c.need_project();
             auto rows = usages(c.workspace, p, {}, a.word(0));
             if (const auto slug = a.get("obra"); !slug.empty()) {
                 (void)work(c.workspace, p, slug);
                 std::erase_if(rows, [&](const auto& u) {
                     return std::find(u.works.begin(), u.works.end(), slug) == u.works.end();
                 });
             }
             return locations_result(std::move(rows), true);
         }},
        {"scriptorium dicionario valida",
         "",
         "<arquivo>",
         "Confere chamadas sem escrever; pode ler o buffer pela entrada padrão",
         {api, {"stdin", "", "", "recebe o buffer UTF-8 pela entrada padrão"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             version(a);
             auto p = c.need_project(), path = a.word(0);
             destination(c.workspace, p, path);
             std::string raw;
             if (a.has("stdin")) {
                 if (c.interactive) throw Error("Use --stdin no shell ou editor.");
                 raw = read_buffer();
             } else {
                 auto l = files::load_beneath(c.workspace.project_path(p), path);
                 if (!l.ok()) throw Error("Texto ilegível: " + l.reason());
                 raw = std::move(l.bytes);
             }
             const auto cat = catalogue(c.workspace, p);
             auto rows = inspect(cat, path, raw);
             std::erase_if(rows,
                           [](const auto& u) { return u.state == "disponível" || u.state == "disponível no buffer"; });
             return locations_result(std::move(rows), cat.complete);
         }},
        {"scriptorium dicionario rodape",
         "",
         "<nota> <rótulo>",
         "Prepara chamada e definição de trecho selecionado, sem gravar",
         {api},
         Scope::Shell,
         [](Context& c, const Arguments& a) {
             version(a);
             auto p = c.need_project(), id = a.word(0), label = a.word(1);
             if (!named_foot(label)) throw Error("Rótulo de rodapé inválido.");
             const auto n = notae::get(c.workspace, p, id);
             const auto root = c.workspace.project_path(p);
             if (!public_note(root, n) || n.type == "citacao" || n.type == "formula" || n.type == "codigo" ||
                 n.type == "tabela")
                 throw Error("Nota indisponível para rodapé.");
             const auto snippet = single_line(read_buffer(), "Trecho", 4000);
             if (snippet.find("[fn:") != snippet.npos || markup::strip_note_links(snippet, "org") != snippet)
                 throw Error("Trecho com rodapé ou vínculo interno.");
             const auto source = files::load_beneath(root, n.path);
             if (!source.ok() || !public_note_excerpt(c.workspace, p, n.path, snippet))
                 throw Error("Trecho não encontrado no conteúdo publicável.");
             const auto after = files::load_beneath(root, n.path);
             if (!after.ok() || source.bytes != after.bytes) throw Error("Nota mudou durante a consulta.");
             const auto mark = "[fn:" + label + "]";
             Result r;
             const auto definition = "\n\n" + mark + " " + snippet + "\n\n# STUDIUM_RODAPE " + label + " " + n.id +
                                     " SHA-256 " + sha256(source.bytes) + "\n";
             r.json = Json::object().set("api", api_version).set("insercao", mark).set("definicao", definition);
             r.text = mark + definition;
             return r;
         }},
    };
}
}  // namespace studium::dicionario
