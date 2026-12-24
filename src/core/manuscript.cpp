// Organização, biblioteca de materiais e publicação do manuscrito.
#include "core/markup.hpp"
#include "core/scriptorium.hpp"
#include "core/bibliotheca.hpp"
#include "core/notae.hpp"
#include "core/investigatio.hpp"
#include "core/genres.hpp"
#include "core/origem.hpp"
#include "base/files.hpp"
#include "base/sha256.hpp"
#include "core/espaco.hpp"
#include "base/text.hpp"
#include "base/process.hpp"
#include <algorithm>
#include <charconv>
#include <map>
#include <set>
#include <unistd.h>
namespace studium::scriptorium {
const std::vector<WorkKind>& work_kinds() {
    static const std::vector<WorkKind> all = {
        {"texto", "Obra livre", ""}, {"livro", "Livro", "capitulo"}, {"artigo", "Artigo", "secao"}};
    return all;
}
const WorkKind* find_work_kind(std::string_view word) {
    const std::string w = text::plain(word);
    for (const WorkKind& k : work_kinds())
        if (w == k.key || w == text::plain(k.label)) return &k;
    return nullptr;
}
std::string work_address(std::string_view slug) {
    return slug == kMainWork ? std::string("@principal") : "@" + std::string(slug);
}
namespace {
std::string work_file(std::string_view slug) { return "Scriptorium/Estrutura/" + std::string(slug) + ".org"; }
std::string safe(const Workspace& w, const std::string& p, std::string_view path) {
    return files::safe(w.project_path(p), path);
}
std::string metadata(const std::string& raw, std::string_view key) {
    for (auto& l : text::lines(raw)) {
        if (text::fold(l).starts_with(key)) return text::trim(l.substr(key.size()));
    }
    return {};
}
int integer(std::string_view s, int def = 0) {
    int n;
    auto r = std::from_chars(s.data(), s.data() + s.size(), n);
    return r.ec == std::errc{} && r.ptr == s.data() + s.size() ? n : def;
}
Result changed(std::string s) {
    Result r;
    r.message = std::move(s);
    r.changed = true;
    return r;
}
// Text of the final composition, for the person and for Emacs: only calls. Each text keeps its title as the
// heading of its part; ":lines" leaves its header out (an exporter would join every title and author into one).
// Pre-textual and post-textual elements carry no number (NBR 14724): Emacs and Pandoc read the property.
constexpr std::string_view kUnnumbered = ":PROPERTIES:\n:UNNUMBERED: t\n:END:\n";
std::string call(const Section& s) {
    const genres::Genre* g = genres::find(s.genre);
    std::string out = "* " + (s.title.empty() ? files::stem(s.path) : s.title) + "\n";
    if (g && (g->place == genres::Place::Opening || g->place == genres::Place::Postscript)) out += kUnnumbered;
    out += "#+INCLUDE: \"../" + files::name(s.path) + "\"";
    if (s.body_line > 1) out += " :lines \"" + std::to_string(s.body_line) + "-\"";
    return out + " :minlevel 2\n";
}
// "../x.org", as the composition file writes it, is Scriptorium/x.org; any other target is not a text.
std::string called(std::string_view target) {
    if (!target.starts_with("../") || target.find('/', 3) != std::string_view::npos) return {};
    return "Scriptorium/" + std::string(target.substr(3));
}
constexpr std::string_view kLegacyTitle = "Composição do manuscrito principal";
struct Read {
    Work work;
    std::set<std::string> citing;  // texts with org-cite citations: the file then names the bibliography
};
Read read_work(const Workspace& w, const std::string& p, std::string_view slug = kMainWork) {
    Read r;
    Work& out = r.work;
    out.slug = std::string(slug);
    out.file = work_file(slug);
    out.title = w.project(p).title;
    out.authors = origem::names(origem::read(w, p));
    std::vector<Section> all;
    std::map<std::string, int> ordinal;
    for (auto& e : files::list(safe(w, p, "Scriptorium")))
        if (e.regular && !e.link && files::extension(e.name) == ".org") {
            auto path = "Scriptorium/" + e.name;
            auto raw = files::read(safe(w, p, path));
            auto h = genres::read_header(raw);
            ordinal[path] = integer(metadata(raw, "#+ordem:"));
            Section s{path, h.title.empty() ? files::stem(path) : h.title, false, false};
            s.genre = std::string(genres::genre_of(h).key);
            s.state = std::string(genres::state_key(genres::state_of(h)));
            s.title_line = h.title_line;
            s.body_line = h.body_line;
            if (raw.find("[cite:") != std::string::npos) r.citing.insert(path);
            all.push_back(std::move(s));
        }
    std::sort(all.begin(), all.end(), [&](auto& a, auto& b) {
        auto x = ordinal[a.path], y = ordinal[b.path];
        if (x <= 0) x = INT32_MAX;
        if (y <= 0) y = INT32_MAX;
        return x == y ? a.path < b.path : x < y;
    });
    auto f = safe(w, p, out.file);
    if (!files::is_file(f)) {
        if (slug != kMainWork) throw Error("Obra não encontrada: " + std::string(slug) + ".");
        for (auto& s : all) s.included = true;
        out.sections = std::move(all);
        return r;
    }
    out.written = true;
    const auto loaded = files::load_for_change(f);
    if (!loaded.ok()) throw Error("Composição ausente: " + out.file);
    const std::string& raw = loaded.bytes;
    out.composition_bytes = raw;
    std::set<std::string> used;
    for (auto& l : text::lines(raw)) {
        const auto t = text::trim(l);
        const auto low = text::fold(t);
        std::string path;
        if (low.starts_with("#+title:")) {
            const auto v = text::trim(t.substr(8));
            if (v == kLegacyTitle)
                out.legacy = true;
            else if (!v.empty())
                out.title = v;
            continue;
        }
        if (low.starts_with("#+studium_autor:")) {
            if (!out.authors_explicit) {
                out.authors_explicit = true;
                out.authors.clear();
            }
            out.authors.push_back(text::trim(t.substr(16)));
            continue;
        }
        if (low.starts_with("#+studium_obra:")) {
            if (const WorkKind* k = find_work_kind(text::trim(t.substr(15))); k && k->key != "texto")
                out.kind = std::string(k->key);
            continue;
        }
        if (t.starts_with("- [[file:../") && t.ends_with("]]")) {
            out.legacy = true;
            path = "Scriptorium/" + t.substr(12, t.size() - 14);
        } else if (low.starts_with("#+include:")) {
            const auto rest = text::trim(t.substr(10));
            const auto close = rest.size() > 1 && rest[0] == '"' ? rest.find('"', 1) : std::string::npos;
            if (close == std::string::npos) continue;
            path = called(rest.substr(1, close - 1));
        } else
            continue;
        if (path.empty() || !manuscript_path(path) || !used.insert(path).second) continue;
        auto it = std::find_if(all.begin(), all.end(), [&](auto& s) { return s.path == path; });
        if (it != all.end()) {
            auto s = *it;
            s.included = true;
            out.sections.push_back(std::move(s));
        } else if (!files::is_file(safe(w, p, "Scriptorium/Retiradas/" + files::name(path))))
            out.sections.push_back({path, files::stem(path), true, true});
    }
    for (auto& s : all)
        if (!used.count(s.path)) out.sections.push_back(s);
    bool cites = false;
    for (auto& s : out.sections) cites = cites || (s.included && r.citing.count(s.path));
    out.current = !out.legacy && raw == work_text(out, origem::authorship_of(w, p), cites);
    return r;
}
void save_work(Context& c, Work& work, std::string_view why = "Scriptorium: composição final") {
    auto p = c.need_project();
    std::set<std::string> citing;  // texts with org-cite citations, read once for every work
    for (auto& e : files::list(safe(c.workspace, p, "Scriptorium")))
        if (e.regular && !e.link && files::extension(e.name) == ".org" &&
            files::read(safe(c.workspace, p, "Scriptorium/" + e.name)).find("[cite:") != std::string::npos)
            citing.insert("Scriptorium/" + e.name);
    bool cites = false;
    for (auto& s : work.sections) cites = cites || (s.included && citing.count(s.path));
    work.file = work_file(work.slug);
    auto f = safe(c.workspace, p, work.file);
    files::make_directories(files::parent(f));
    const auto before = files::load_for_change(f);
    if (before.ok() != work.written || (before.ok() && before.bytes != work.composition_bytes))
        throw Error("A composição mudou desde a leitura. Reabra antes de gravar.");
    const auto next = work_text(work, origem::authorship_of(c.workspace, p), cites);
    files::replace(f, next, before);
    work.composition_bytes = next;
    work.written = work.current = true;
    work.legacy = false;
    record_change(c, why, {work.file});
}
// The work named by --obra; the main one without it.
std::string chosen(const Context& c, const Arguments& a) {
    const std::string slug = a.get("obra", std::string(kMainWork));
    const auto all = work_slugs(c.workspace, c.need_project());
    if (std::find(all.begin(), all.end(), slug) == all.end())
        throw Error("Obra não encontrada: " + slug + ". Consulte: scriptorium composicoes");
    return slug;
}
size_t insertion_point(std::string_view raw, const Arguments& a) {
    if (a.get("linha", "fim") == "fim") return raw.size();
    const int line = integer(a.get("linha"), -1), col = integer(a.get("coluna", "1"), -1);
    if (line < 1 || col < 1) throw Error("Posição inválida.");
    size_t pos = 0;
    for (int i = 1; i < line; ++i) {
        const auto n = raw.find('\n', pos);
        if (n == raw.npos) throw Error("Linha fora do arquivo.");
        pos = n + 1;
    }
    auto end = raw.find('\n', pos);
    if (end == raw.npos) end = raw.size();
    if (size_t(col - 1) > end - pos) throw Error("Coluna fora da linha.");
    pos += col - 1;
    if (pos < raw.size() && (static_cast<unsigned char>(raw[pos]) & 0xc0) == 0x80)
        throw Error("Coluna corta caractere UTF-8.");
    return pos;
}
const Option kWorkOption = {"obra", "", "<obra>", "outra obra do projeto; a principal por padrão"};
}  // namespace
std::string work_text(const Work& work, std::string_view author, bool cites) {
    std::string out = "#+TITLE: " + work.title + "\n";
    if (work.authors_explicit) {
        // The identifying keyword stays near the title, even for a long author roster.
        out += "#+STUDIUM_COMPOSICAO: final\n";
        for (const auto& name : work.authors) out += "#+AUTHOR: " + name + "\n";
        for (const auto& name : work.authors) out += "#+STUDIUM_AUTOR: " + name + "\n";
    } else {
        if (!author.empty()) out += "#+AUTHOR: " + std::string(author) + "\n";
        out += "#+STUDIUM_COMPOSICAO: final\n";
    }
    if (!work.kind.empty()) out += "#+STUDIUM_OBRA: " + work.kind + "\n";
    if (cites) out += "#+BIBLIOGRAPHY: ../../Bibliotheca/referencias.bib\n";
    out += "# Composição final: cada texto entra por uma chamada e continua no seu arquivo.\n"
           "# Gravada pelo Studium em STU143; a ordem muda ali, com u e b, ou com scriptorium compoe.\n";
    for (auto& s : work.sections)
        if (s.included) out += "\n" + call(s);
    if (cites) out += "\n* Referências\n" + std::string(kUnnumbered) + "#+PRINT_BIBLIOGRAPHY:\n";
    return out;
}
Work work(const Workspace& w, const std::string& p, std::string_view slug) { return read_work(w, p, slug).work; }
std::vector<std::string> work_slugs(const Workspace& w, const std::string& p) {
    std::vector<std::pair<std::string, std::string>> others;  // title, slug
    const std::string folder = safe(w, p, "Scriptorium/Estrutura");
    for (const auto& e : files::list(folder)) {
        if (!e.regular || e.link || files::extension(e.name) != ".org" || files::stem(e.name) == kMainWork) continue;
        const std::string head = files::read_head(files::join(folder, e.name), 4096);
        if (text::fold(head).find("#+studium_composicao:") == std::string::npos) continue;
        const std::string slug = files::stem(e.name);
        if (text::slug(slug) != slug) continue;
        others.emplace_back(text::plain(genres::read_header(head).title), slug);
    }
    std::sort(others.begin(), others.end());
    std::vector<std::string> out = {std::string(kMainWork)};
    for (auto& [title, slug] : others) out.push_back(slug);
    return out;
}
std::vector<Section> composition(const Workspace& w, const std::string& p) { return work(w, p).sections; }
namespace {
std::string author_problem(const Workspace& w, const std::string& p, const Work& work) {
    const auto roster = origem::names(origem::read(w, p));
    std::set<std::string> seen;
    if (work.authors.empty()) return "Nenhum autor definido para a obra.";
    for (const auto& a : work.authors) {
        if (a.empty() || text::has_control(a) || std::find(roster.begin(), roster.end(), a) == roster.end())
            return "Autor fora do cadastro do projeto: " + a;
        if (!seen.insert(a).second) return "Autor repetido: " + a;
    }
    return {};
}
}  // namespace
std::vector<Finding> audit(const Workspace& w, const std::string& p, const Work& work) {
    std::vector<Finding> out;
    if (const auto issue = author_problem(w, p, work); !issue.empty()) out.push_back({true, work.file, issue});
    std::vector<const Section*> in;
    for (auto& s : work.sections)
        if (s.included) in.push_back(&s);
    if (in.empty()) {
        out.push_back({false, work.file, "Nenhum texto incluído: Tab leva aos disponíveis; i inclui."});
        return out;
    }
    if (!work.written)
        out.push_back({false, work.file, "Arquivo único ainda não gravado: A grava as chamadas."});
    else if (work.legacy)
        out.push_back({false, work.file, "Arquivo de versão anterior, com links: A o regrava como chamadas."});
    else if (!work.current)
        out.push_back({false, work.file, "Chamadas desatualizadas: um título ou cabeçalho mudou. A regrava."});
    // An article states the length of an abstract of a journal; any other work, the project's.
    const std::string nature = work.kind == "artigo" ? "artigo" : w.project(p).nature;
    const WorkKind* kind = work.kind.empty() ? nullptr : find_work_kind(work.kind);
    std::vector<std::string> drafts;
    bool body = false, closed = false, post = false, chapters = false, sections = false;
    for (const Section* s : in) {
        if (s->missing) {
            out.push_back({true, s->path, "Arquivo ausente: retire a chamada ou restaure o texto."});
            continue;
        }
        const genres::Genre* g = genres::find(s->genre);
        if (!g) g = &genres::plain_text();
        if (g->place == genres::Place::Opening && body)
            out.push_back({false, s->path, std::string(g->label) + " depois do corpo da obra: ele abre a composição."});
        if (g->place == genres::Place::Body && (closed || post))
            out.push_back({false, s->path, std::string(g->label) + " depois da conclusão."});
        if (g->place != genres::Place::Opening) body = true;
        if (g->place == genres::Place::Closing) {
            if (post) out.push_back({false, s->path, "Conclusão depois de elementos pós-textuais."});
            closed = true;
        }
        if (g->place == genres::Place::Postscript) post = true;
        chapters = chapters || g->key == "capitulo";
        sections = sections || g->key == "secao";
        if (kind && !kind->part.empty() && (g->key == "capitulo" || g->key == "secao") && g->key != kind->part)
            out.push_back({false, s->path,
                           std::string(g->label) + " num " + text::fold(kind->label) + ": o formato esperado é " +
                               text::fold(genres::find(kind->part)->label) + "."});
        if (s->state != "pronto") drafts.push_back(files::stem(s->path));
        if (s->title_line == 0) out.push_back({false, s->path, "Texto sem #+TITLE: a chamada usa o nome do arquivo."});
        if (g->key == "resumo")
            for (const std::string& d : genres::abstract_findings(files::read(safe(w, p, s->path)), nature))
                out.push_back({false, s->path, d});
    }
    const auto compiled = compile(w, p, work_address(work.slug));
    if (compiled.error) {
        bool detailed = false;
        for (const auto& block : compiled.blocks)
            if (block.kind == Kind::Error) {
                out.push_back({true, block.origin.path, block.content});
                detailed = true;
            } else if (block.kind == Kind::Figure && (block.figure.missing || block.figure.duplicate)) {
                out.push_back({true, block.origin.path,
                               block.figure.missing ? "Figura ausente: " + block.figure.path
                                                    : "Figura duplicada: " + block.figure.id});
                detailed = true;
            }
        if (!detailed) out.push_back({true, work.file, "Erros na obra compilada: consulte o leitor."});
    }
    // What the work cites and the Bibliotheca says was corrected or retracted (BIB-008): said, never changed.
    if (!compiled.citations.empty()) {
        std::map<std::string, bib::Record> refs;
        try {
            for (bib::Record& r : bib::list(w, p)) refs[r.key] = std::move(r);
        } catch (const Error&) {}
        std::set<std::string> said;
        for (const Reference& ref : compiled.citations) {
            const auto it = refs.find(ref.key);
            if (it == refs.end() || !said.insert(ref.key).second) continue;
            const Json* e = it->second.data.find("editorial");
            if (!e || !e->is_object() || e->str("situacao").empty() || e->str("situacao") == "sem-informacao") continue;
            out.push_back({false, work.file,
                           "@" + ref.key + ": " + bib::editorial_label(e->str("situacao")) +
                               bib::editorial_when(*e, false) + ". Diga-o ao citar."});
        }
    }
    if (compiled.repeated_footnotes)
        out.push_back({false, work.file, "Rodapé com chamadas repetidas: exportação restrita a Org nesta versão."});
    if (compiled.inline_footnotes)
        out.push_back({false, work.file, "Rodapés inline preservados em Org, sem numeração no leitor."});
    if (chapters && sections)
        out.push_back({false, work.file, "A obra mistura capítulos de livro e seções de artigo."});
    if (!drafts.empty())
        out.push_back(
            {false, work.file,
             text::count(long(drafts.size()), "texto ainda não está pronto", "textos ainda não estão prontos") + ": " +
                 text::join(drafts, ", ") + "."});
    return out;
}
std::vector<Material> library(const Workspace& w, const std::string& p) {
    std::vector<Material> out;
    std::set<std::string> retired;
    for (auto& b : bib::list(w, p))
        if (b.retired()) retired.insert(b.key);
    for (auto& r : w.references(p))
        if (!retired.count(r.key))
            out.push_back(
                {"cite:" + r.key, "Citações", r.title, "Bibliotheca/referencias.bib", "[cite:@" + r.key + "]"});
    for (auto& n : notae::list(w, p)) {
        if (n.legacy || n.archived || n.missing || n.format != "org" ||
            (n.epistemic != "confirmado" && n.epistemic != "nao-classificada"))
            continue;
        std::string type = n.type == "tabela"                          ? "Tabelas"
                           : n.type == "formula"                       ? "Fórmulas"
                           : n.type == "codigo"                        ? "Código"
                           : n.type == "citacao"                       ? "Citações"
                           : n.type == "ensaio" || n.type == "tecnica" ? "Textos"
                                                                       : "";
        if (type.empty()) continue;
        out.push_back({"nota:" + n.id, type, n.title, n.path, "\n" + notae::marker(n.id) + "\n"});
    }
    auto add = [&](std::string path) {
        auto ext = text::fold(files::extension(path));
        auto title = files::stem(path);
        if (ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".svg") {
            auto id = "fig:" + text::slug(path);
            out.push_back({id, "Figuras", title, path,
                           "\n#+CAPTION: " + title + "\n#+LABEL: " + id + "\n[[file:" + path + "]]\n"});
        } else if (ext == ".csv")
            out.push_back({"csv:" + path, "Tabelas", title, path, "\n#+TRANSCLUIR: " + path + "\n"});
    };
    auto images = [&](auto&& self, const std::string& folder, int depth) -> void {
        if (depth > 5 || out.size() > 2000) return;
        for (auto& f : files::list(safe(w, p, folder))) {
            if (f.link || f.name.starts_with(".")) continue;
            auto path = folder + "/" + f.name;
            if (f.directory)
                self(self, path, depth + 1);
            else if (f.regular && (files::extension(path) == ".png" || files::extension(path) == ".svg" ||
                                   files::extension(path) == ".jpg" || files::extension(path) == ".jpeg"))
                add(path);
        }
    };
    images(images, "Scriptorium/figuras", 0);
    images(images, "Notae/Resultados", 0);
    for (auto& r : bib::list(w, p))
        if (!r.legacy && !r.retired()) images(images, bib::directory(r.key), 0);
    for (auto& e : investigatio::experiments(w, p))
        if (!e.retired)
            for (auto& f : investigatio::artifacts(w, p, e)) add(f.path);
    std::sort(out.begin(), out.end(), [](auto& a, auto& b) { return std::tie(a.type, a.id) < std::tie(b.type, b.id); });
    return out;
}
namespace {
Result export_main(Context& c, const Arguments& a) {
    auto p = c.need_project(), base = c.workspace.project_path(p);
    const std::string slug = chosen(c, a);
    const Work publication = work(c.workspace, p, slug);
    if (const auto issue = author_problem(c.workspace, p, publication); !issue.empty()) throw Error(issue);
    auto m = compile(c.workspace, p, work_address(slug));
    if (m.authors != publication.authors) throw Error("A autoria mudou durante a compilação. Repita a exportação.");
    if (m.error || m.blocks.empty()) throw Error("Manuscrito vazio ou com erros de compilação.");
    auto fmt = text::fold(a.get("formato", "org"));
    if (fmt == "latex") fmt = "tex";
    if (fmt == "odf") fmt = "odt";
    if (fmt != "org" && fmt != "tex" && fmt != "pdf" && fmt != "txt" && fmt != "odt" && fmt != "docx" && fmt != "html")
        throw Error("Formato: org, tex, pdf, txt, odt, docx ou html.");
    if (fmt != "org" && m.repeated_footnotes)
        throw Error("O conversor duplica rodapés chamados mais de uma vez. Exporte em Org ou revise as chamadas.");
    auto dir = safe(c.workspace, p, "Scriptorium/Exportacoes"), dest = "Scriptorium/Exportacoes/" + slug + "." + fmt,
         target = safe(c.workspace, p, dest);
    if (files::exists(target) && !a.has("confirmar")) throw Error("Exportação já existe. Use --confirmar.");
    files::make_directories(dir);
    std::string out = "#+TITLE: " + m.title + "\n";
    if (fmt == "org")
        for (const auto& name : m.authors) out += "#+AUTHOR: " + name + "\n";
    out += "\n";
    bool cite = false;
    auto normalize_citations = [&](const std::string& content) {
        std::string r;
        size_t pos = 0;
        for (const markup::Token& v : markup::citation_groups(content)) {
            const size_t at = v.at;
            const std::string whole = content.substr(at, v.length);
            r += content.substr(pos, at - pos);
            pos = at + v.length;
            if (v.kind == markup::Token::CiteGroup) {
                r += whole;
                cite = true;
                continue;
            }
            if (at && (markup::is_letter(content[at - 1]) || markup::is_digit(content[at - 1]))) {  // an e-mail
                r += whole;
                continue;
            }
            auto key = std::string(v.key);
            std::string suffix;
            while (!key.empty() && (key.back() == '.' || key.back() == ':') &&
                   std::none_of(m.citations.begin(), m.citations.end(), [&](auto& ref) { return ref.key == key; })) {
                suffix = key.back() + suffix;
                key.pop_back();
            }
            r += "[cite:@" + key + "]" + suffix;
            cite = true;
        }
        r += content.substr(pos);
        return r;
    };
    for (auto& b : m.blocks) {
        if (b.kind == Kind::Figure) {
            auto& f = b.figure;
            out += "#+CAPTION: " + normalize_citations(f.caption) +
                   (f.source.empty() ? "" : " (" + normalize_citations(f.source) + ")") + "\n#+LABEL: " + f.id +
                   "\n[[file:" + files::relative(dir, safe(c.workspace, p, f.path)) + "]]\n\n";
            continue;
        }
        auto content = b.content;
        if (b.kind == Kind::Text || b.kind == Kind::Heading || b.kind == Kind::Verse || b.kind == Kind::Quote) {
            content = normalize_citations(content);
            for (auto& f : m.blocks)
                if (f.kind == Kind::Figure) {
                    auto marker = "[[" + f.figure.id + "]]";
                    size_t i = 0;
                    while ((i = content.find(marker, i)) != content.npos) {
                        auto rep = "Figura " + figure_number(f.figure.number);
                        content.replace(i, marker.size(), rep);
                        i += rep.size();
                    }
                }
        }
        out += (b.kind == Kind::Heading ? text::repeat("*", std::max(1, b.heading_level)) + " " : "") + content + "\n";
        if (b.kind == Kind::Heading && b.unnumbered) out += kUnnumbered;
        out += "\n";
    }
    if (fmt == "org") {
        files::write_atomic(target, out);
        record_change(c, "Scriptorium: exportar manuscrito", {dest});
        return changed("Exportação: " + dest);
    }
    auto pandoc = process::which("pandoc");
    if (pandoc.empty()) throw Error("Instale pandoc para exportar neste formato.");
    auto norm = a.get("norma", c.workspace.project(p).citation);
    std::string csl;
    if (!norm.empty()) {
        std::string id = norm;
        for (auto& [label, key] : bib::installed_styles(base))
            if (text::plain(label) == text::plain(norm) || key == norm) id = key;
        auto candidate = safe(c.workspace, p, "Bibliotheca/Estilos/" + id + ".csl");
        if (files::is_file(candidate))
            csl = candidate;
        else if (cite)
            throw Error("Instale o estilo CSL antes de exportar: " + norm);
    }
    const files::Temporary area(dir);  // beside the destination: the result is renamed into place
    const std::string& work = area.path();
    auto output = work + "/manuscrito." + fmt;
    // Org reads repeated AUTHOR keywords as a single inline value; pass structured author metadata to Pandoc.
    Json names = Json::array();
    for (const auto& name : m.authors) names.push(name);
    const auto metadata_file = work + "/autoria.json";
    files::write_new(metadata_file, Json::object().set("author", std::move(names)).dump());
    std::vector<std::string> cmd{pandoc,
                                 "--from=org",
                                 "--standalone",
                                 "--output=" + output,
                                 "--resource-path=" + dir + ":" + base,
                                 "--metadata-file=" + metadata_file};
    if (fmt == "tex")
        cmd.push_back("--to=latex");
    else if (fmt == "txt")
        cmd.push_back("--to=plain");
    if (cite) {
        auto bibfile = safe(c.workspace, p, "Bibliotheca/referencias.bib");
        if (!files::is_file(bibfile)) throw Error("Bibliografia ausente.");
        cmd.push_back("--citeproc");
        cmd.push_back("--fail-if-warnings");
        cmd.push_back("--bibliography=" + bibfile);
        if (!csl.empty()) cmd.push_back("--csl=" + csl);
    }
    if (fmt == "pdf" || fmt == "tex") {
        cmd.push_back("-V");
        cmd.push_back("papersize:a4");
        auto n = text::plain(norm);
        if (n == "abnt" || n == "associacao-brasileira-de-normas-tecnicas") {
            for (auto v : {"geometry:top=3cm,bottom=2cm,left=3cm,right=2cm", "fontsize:12pt", "linestretch:1.5"}) {
                cmd.push_back("-V");
                cmd.push_back(v);
            }
        } else if (n == "apa") {
            for (auto v : {"geometry:margin=1in", "fontsize:12pt", "linestretch:2"}) {
                cmd.push_back("-V");
                cmd.push_back(v);
            }
        }
    }
    if (a.has("modelo")) {
        if (fmt != "odt" && fmt != "docx") throw Error("Modelo externo: use ODT ou DOCX.");
        auto model = safe(c.workspace, p, a.get("modelo"));
        if (!files::is_file(model)) throw Error("Modelo ausente.");
        cmd.push_back("--reference-doc=" + model);
    }
    auto res = process::capture(cmd, {}, out, 120000, dir);
    if (res.code != 0 || !files::is_file(output))
        throw Error("Falha na exportação Pandoc: " + text::clip(res.err.empty() ? res.out : res.err, 300));
    files::rename(output, target);
    record_change(c, "Scriptorium: exportar manuscrito", {dest});
    return changed("Exportação: " + dest);
}
}  // namespace
std::vector<Command> manuscript_commands() {
    return {
        {"scriptorium autoria lista",
         "",
         "",
         "Lista os autores da obra em ordem de publicação",
         {kWorkOption},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const auto wk = work(c.workspace, c.need_project(), chosen(c, a));
             Result r;
             r.heads = {"Ordem", "Autor"};
             r.json = Json::array();
             int n = 0;
             for (const auto& name : wk.authors) {
                 r.rows.push_back({std::to_string(++n), name});
                 r.json.push(Json::object().set("ordem", n).set("autor", name));
             }
             r.message = wk.authors_explicit ? "Autoria própria da obra." : "Autoria herdada do projeto.";
             return r;
         }},
        {"scriptorium autoria define",
         "",
         "<nome> ...",
         "Define a lista ordenada dos autores desta obra; não altera a origem",
         {kWorkOption},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const auto p = c.need_project();
             auto wk = work(c.workspace, p, chosen(c, a));
             wk.authors.clear();
             for (const auto& name : a.words) wk.authors.push_back(single_line(name, "Autor"));
             wk.authors_explicit = true;
             if (const auto issue = author_problem(c.workspace, p, wk); !issue.empty()) throw Error(issue);
             save_work(c, wk, "Scriptorium: autoria editorial da obra");
             return changed(text::count(wk.authors.size(), "autor definido", "autores definidos") + ".");
         }},
        {"scriptorium autoria herda",
         "",
         "",
         "Volta a usar a autoria do projeto nesta obra",
         {kWorkOption},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const auto p = c.need_project();
             auto wk = work(c.workspace, p, chosen(c, a));
             wk.authors_explicit = false;
             wk.authors = origem::names(origem::read(c.workspace, p));
             save_work(c, wk, "Scriptorium: restaurar herança de autoria");
             return changed("Autoria herdada do projeto.");
         }},
        {"scriptorium novas",
         "",
         "<título> ...",
         "Cria vários arquivos independentes de redação",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             auto p = c.need_project();
             std::set<std::string> used;
             std::vector<std::pair<std::string, std::string>> create;
             for (auto& t : a.words) {
                 auto title = single_line(t, "Título"), path = section_path(title, "");
                 if (!manuscript_path(path) || files::stem(path).empty() || !used.insert(path).second ||
                     files::exists(safe(c.workspace, p, path)))
                     throw Error("Identificador repetido ou inválido: " + path);
                 create.emplace_back(path, title);
             }
             if (create.empty()) throw Error("Informe títulos.");
             // The composition is written before the files exist, so they stay out of it.
             auto current = work(c.workspace, p);
             if (!current.written) save_work(c, current);
             std::vector<std::string> paths;
             for (auto& [path, title] : create) {
                 files::write_new(safe(c.workspace, p, path), "#+TITLE: " + title + "\n\n");
                 paths.push_back(path);
             }
             record_change(c, "Scriptorium: criar arquivos de redação", paths);
             return changed(text::count(paths.size(), "arquivo criado", "arquivos criados"));
         }},
        {"scriptorium compoe",
         "",
         "<arquivo>",
         "Altera a composição sem modificar os textos",
         {{"acao", "", "<ação>", "incluir, excluir, subir ou descer"}, kWorkOption},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             auto current = work(c.workspace, c.need_project(), chosen(c, a));
             auto& v = current.sections;
             auto it = std::find_if(v.begin(), v.end(), [&](auto& s) { return s.path == a.word(0); });
             if (it == v.end()) throw Error("Arquivo não encontrado.");
             auto action = a.get("acao");
             if (action == "incluir") {
                 if (it->missing) throw Error("Arquivo ausente.");
                 if (!it->included) {
                     // A new call goes where its form belongs: an abstract after the texts that open the
                     // work, a conclusion at the end, anything else before the first text that closes it.
                     auto s = *it;
                     s.included = true;
                     v.erase(it);
                     const auto place = [](const auto& x) {
                         const genres::Genre* g = genres::find(x.genre);
                         return g ? g->place : genres::Place::Body;
                     };
                     const auto end = std::find_if(v.begin(), v.end(), [](auto& x) { return !x.included; });
                     auto at = end;
                     at = std::find_if(v.begin(), end, [&](auto& x) { return place(x) > place(s); });
                     v.insert(at, std::move(s));
                 }
             } else if (action == "excluir")
                 it->included = false;
             else if (action == "subir" || action == "descer") {
                 if (!it->included) throw Error("Inclua o arquivo primeiro.");
                 int i = it - v.begin(), step = action == "subir" ? -1 : 1, j = i + step;
                 while (j >= 0 && j < int(v.size()) && !v[j].included) j += step;
                 if (j >= 0 && j < int(v.size())) std::swap(v[i], v[j]);
             } else
                 throw Error("Ação inválida.");
             save_work(c, current);
             return changed("Composição atualizada.");
         }},
        {"scriptorium composicao grava",
         "",
         "",
         "Regrava o arquivo único com as chamadas dos textos incluídos",
         {kWorkOption},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             auto current = work(c.workspace, c.need_project(), chosen(c, a));
             if (current.written && current.current) return changed("Chamadas já atualizadas: " + current.file);
             save_work(c, current);
             return changed("Arquivo único gravado: " + current.file);
         }},
        {"scriptorium composicao intitula",
         "",
         "<título>",
         "Dá título à obra da composição final",
         {kWorkOption},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             auto current = work(c.workspace, c.need_project(), chosen(c, a));
             current.title = single_line(a.rest(), "Título da obra");
             save_work(c, current, "Scriptorium: título da obra");
             return changed("Título da obra: " + current.title);
         }},
        {"scriptorium composicao audita",
         "",
         "",
         "Confere formatos, estados e chamadas da composição final",
         {kWorkOption},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             auto p = c.need_project();
             Result r;
             r.heads = {"Nível", "Arquivo", "Detalhe"};
             r.json = Json::array();
             for (auto& f : audit(c.workspace, p, work(c.workspace, p, chosen(c, a)))) {
                 r.rows.push_back({f.critical ? "crítico" : "aviso", f.path, f.detail});
                 r.json.push(Json::object()
                                 .set("nivel", f.critical ? "critico" : "aviso")
                                 .set("arquivo", f.path)
                                 .set("detalhe", f.detail));
             }
             if (r.rows.empty()) r.message = "Composição sem pendências.";
             return r;
         }},
        {"scriptorium composicao lista",
         "",
         "",
         "Lista arquivos e ordem do manuscrito",
         {kWorkOption},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             Result r;
             r.heads = {"Arquivo", "Formato", "Título", "Estado", "Inclusão"};
             r.json = Json::array();
             for (auto& s : work(c.workspace, c.need_project(), chosen(c, a)).sections) {
                 const genres::Genre* g = genres::find(s.genre);
                 const auto state = genres::parse_state(s.state).value_or(genres::State::Draft);
                 r.rows.push_back({s.path, std::string(g ? g->brief : "texto"), s.title,
                                   std::string(genres::state_label(state)), s.included ? "sim" : "não"});
                 r.json.push(Json::object()
                                 .set("arquivo", s.path)
                                 .set("formato", s.genre)
                                 .set("titulo", s.title)
                                 .set("estado", s.state)
                                 .set("incluido", s.included)
                                 .set("ausente", s.missing));
             }
             return r;
         }},
        {"scriptorium composicao nova",
         "scriptorium obra nova",
         "<título>",
         "Cria outra obra com os mesmos textos: um artigo ao lado do livro",
         {{"tipo", "", "<tipo>", "livro, artigo ou texto"},
          {"de", "", "<obra>", "começa com as chamadas de outra obra"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const auto p = c.need_project();
             const std::string title = single_line(a.rest(), "Título da obra");
             std::string base = text::slug(title);
             if (base.size() > 48) base.resize(48);
             while (!base.empty() && base.back() == '-') base.pop_back();
             if (base.empty()) throw Error("Título: use ao menos uma letra ou número.");
             const auto all = work_slugs(c.workspace, p);
             std::string slug = base;
             for (int n = 2; std::find(all.begin(), all.end(), slug) != all.end() ||
                             files::exists(safe(c.workspace, p, work_file(slug)));
                  ++n)
                 slug = base + "-" + std::to_string(n);
             const WorkKind* kind = find_work_kind(a.get("tipo", "texto"));
             if (!kind) throw Error("Tipo de obra: livro, artigo ou texto.");
             Work fresh;
             if (a.has("de")) {
                 Arguments from = a;
                 from.options["obra"] = a.get("de");
                 fresh = work(c.workspace, p, chosen(c, from));
             } else {
                 fresh = work(c.workspace, p);
                 for (Section& s : fresh.sections) s.included = false;  // a new work starts empty
             }
             fresh.slug = slug;
             fresh.written = false;
             fresh.composition_bytes.clear();
             if (!a.has("de")) {
                 fresh.authors = origem::names(origem::read(c.workspace, p));
                 fresh.authors_explicit = true;
             }
             fresh.title = title;
             fresh.kind = kind->key == "texto" ? "" : std::string(kind->key);
             save_work(c, fresh, "Scriptorium: nova obra, " + title);
             Result r = changed("Obra criada: " + title + " (" + work_file(slug) + ").");
             r.open = p + "/composicao/" + slug;
             return r;
         }},
        {"scriptorium composicao tipo",
         "scriptorium obra tipo",
         "<tipo>",
         "Diz o que a obra é: livro (capítulos), artigo (seções) ou texto",
         {kWorkOption},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const WorkKind* kind = find_work_kind(a.rest());
             if (!kind) throw Error("Tipo de obra: livro, artigo ou texto.");
             auto current = work(c.workspace, c.need_project(), chosen(c, a));
             current.kind = kind->key == "texto" ? "" : std::string(kind->key);
             save_work(c, current, "Scriptorium: tipo da obra");
             return changed(current.title + ": " + text::fold(kind->label) + ".");
         }},
        {"scriptorium composicoes",
         "scriptorium obras",
         "",
         "Lista as obras do projeto",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments&) {
             const auto p = c.need_project();
             Result r;
             r.heads = {"Obra", "Título", "Tipo", "Textos", "Arquivo"};
             r.json = Json::array();
             for (const std::string& slug : work_slugs(c.workspace, p)) {
                 const Work wk = work(c.workspace, p, slug);
                 long in = 0;
                 for (const Section& s : wk.sections) in += s.included;
                 const WorkKind* k = find_work_kind(wk.kind.empty() ? "texto" : wk.kind);
                 r.rows.push_back({slug, wk.title, text::fold(k->label), std::to_string(in), wk.file});
                 r.json.push(Json::object()
                                 .set("obra", slug)
                                 .set("titulo", wk.title)
                                 .set("tipo", wk.kind.empty() ? "texto" : wk.kind)
                                 .set("textos", in)
                                 .set("arquivo", wk.file));
             }
             return r;
         }},
        {"scriptorium composicao retira",
         "scriptorium obra retira",
         "",
         "Retira uma obra que não é a principal; os textos ficam",
         {kWorkOption, {"confirmar", "", "", "confirma a retirada"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const auto p = c.need_project();
             const std::string slug = chosen(c, a);
             if (slug == kMainWork) throw Error("A obra principal não se retira.");
             if (!a.has("confirmar")) throw Error("Retirar a obra " + slug + "? Repita com --confirmar.");
             const std::string from = work_file(slug), to = "Scriptorium/Estrutura/Retiradas/" + slug + ".org";
             if (files::exists(safe(c.workspace, p, to))) throw Error("Já há uma obra retirada com esse nome.");
             files::make_directories(files::parent(safe(c.workspace, p, to)));
             const std::string full = safe(c.workspace, p, from);
             files::rename(full, safe(c.workspace, p, to));
             espaco::drop_companions(full);
             record_change(c, "Scriptorium: obra retirada, " + slug, {from, to});
             return changed("Obra retirada para " + to + ". Os textos não mudaram.");
         }},
        {"scriptorium biblioteca",
         "",
         "",
         "Lista materiais reutilizáveis por tipo",
         {{"tipo", "", "<tipo>", "categoria de material"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             Result r;
             r.heads = {"Tipo", "Identificador", "Título", "Arquivo"};
             r.json = Json::array();
             for (auto& m : library(c.workspace, c.need_project()))
                 if (!a.has("tipo") || text::plain(m.type) == text::plain(a.get("tipo"))) {
                     r.rows.push_back({m.type, m.id, m.title, m.path});
                     r.json.push(Json::object()
                                     .set("tipo", m.type)
                                     .set("id", m.id)
                                     .set("titulo", m.title)
                                     .set("arquivo", m.path)
                                     .set("insercao", m.insertion));
                 }
             return r;
         }},
        {"scriptorium rodape insere",
         "",
         "<arquivo> <rótulo> <texto>",
         "Insere chamada e definição de rodapé; trecho de nota opcional, fixado na redação",
         {{"linha", "", "<n>", "linha da chamada, obrigatória"},
          {"coluna", "", "<n>", "coluna em bytes, obrigatória"},
          {"nota", "", "<id>", "confere o trecho informado contra conteúdo publicável do Notae"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const auto p = c.need_project(), path = a.word(0), label = a.word(1);
             if (!manuscript_path(path)) throw Error("Informe um arquivo Org de redação.");
             if (label.empty() || label.size() > 80 ||
                 label.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") !=
                     label.npos)
                 throw Error("Rótulo: letras ASCII, números, hífen ou sublinhado.");
             if (a.words.size() != 3 || !a.has("linha") || !a.has("coluna") || a.get("linha") == "fim")
                 throw Error("Informe o trecho entre aspas, a linha e a coluna da chamada.");
             const auto note_text = single_line(a.word(2), "Texto do rodapé", 4000);
             if (note_text.find("[fn:") != note_text.npos || markup::strip_note_links(note_text, "org") != note_text)
                 throw Error("O trecho não pode conter outro rodapé nem link interno de pesquisa.");
             std::string provenance;
             if (a.has("nota")) {
                 const auto n = notae::get(c.workspace, p, a.get("nota"));
                 if (n.legacy || n.archived || n.missing || n.format != "org" ||
                     (n.epistemic != "confirmado" && n.epistemic != "nao-classificada") || n.type == "indice" ||
                     n.type == "decisao" || n.type == "post-it" || n.type == "tarefa" || n.type == "diario" ||
                     n.type == "citacao")
                     throw Error("Nota indisponível para reutilização editorial.");
                 const auto source = files::load_beneath(c.workspace.project_path(p), n.path);
                 if (!source.ok()) throw Error("Não foi possível ler a nota: " + source.reason());
                 const auto cleaned = notae::publishable(source.bytes, n.format);
                 if (cleaned.find(note_text) == cleaned.npos || !public_note_excerpt(c.workspace, p, n.path, note_text))
                     throw Error("Trecho não encontrado no conteúdo publicável da nota.");
                 const auto checked = files::load_beneath(c.workspace.project_path(p), n.path);
                 if (!checked.ok() || checked.bytes != source.bytes) throw Error("A nota mudou durante a seleção.");
                 provenance = "# STUDIUM_RODAPE " + label + " " + n.id + " SHA-256 " + sha256(source.bytes) + "\n";
             }
             const auto f = safe(c.workspace, p, path);
             const auto before = files::load_for_change(f);
             if (!before.ok()) throw Error("Arquivo de redação ausente.");
             auto raw = before.bytes;
             const std::string mark = "[fn:" + label + "]";
             if (raw.find(mark) != raw.npos) throw Error("Rótulo já utilizado no arquivo.");
             const auto pos = insertion_point(raw, a);
             const int line = integer(a.get("linha"), -1), col = integer(a.get("coluna"), -1);
             const auto compiled = compile(c.workspace, p, path);
             bool prose = false;
             for (const auto& block : compiled.blocks)
                 if (block.kind == Kind::Text && block.origin.path == path && line >= block.origin.line &&
                     line < block.origin.line + block.rows && !block.content.starts_with("[fn:"))
                     prose = true;
             if (!prose || col <= 1) throw Error("Posicione a chamada após texto de um parágrafo publicável.");
             raw.insert(pos, mark);
             raw += "\n\n" + mark + " " + note_text + "\n";
             if (!provenance.empty()) raw += "\n" + provenance;
             files::replace(f, raw, before);
             record_change(c, "Scriptorium: inserir rodapé " + label, {path});
             return changed("Rodapé inserido: " + label + ".");
         }},
        {"scriptorium inserir",
         "",
         "<arquivo> <id>",
         "Insere material em linha e coluna de um arquivo salvo",
         {{"linha", "", "<n|fim>", "linha de origem; fim por padrão"},
          {"coluna", "", "<n>", "coluna em bytes, a partir de 1"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             auto p = c.need_project(), path = a.word(0);
             if (!manuscript_path(path)) throw Error("Informe um arquivo Org de redação.");
             auto f = safe(c.workspace, p, path);
             const files::Loaded before = files::load_for_change(f);
             if (before.missing()) throw Error("Arquivo ausente.");
             auto raw = before.bytes;
             auto ls = library(c.workspace, p);
             auto it = std::find_if(ls.begin(), ls.end(), [&](auto& m) { return m.id == a.word(1); });
             if (it == ls.end()) throw Error("Material indisponível.");
             const size_t pos = insertion_point(raw, a);
             auto insert = it->insertion;
             if (pos == raw.size() && !raw.empty() && raw.back() != '\n') insert = "\n" + insert;
             raw.insert(pos, insert);
             files::replace(f, raw, before);
             record_change(c, "Scriptorium: inserir " + it->id, {path});
             return changed("Material inserido: " + it->id);
         }},
        {"scriptorium exportar-manuscrito",
         "",
         "",
         "Exporta composição principal e aplica estilo CSL",
         {{"formato", "", "<formato>", "org, tex, pdf, txt, odt, docx, html"},
          {"norma", "", "<estilo>", "estilo CSL instalado"},
          {"modelo", "", "<arquivo>", "modelo ODT/DOCX local"},
          {"confirmar", "", "", "confirma sobrescrita"},
          kWorkOption},
         Scope::Everywhere,
         export_main}};
}
}  // namespace studium::scriptorium
