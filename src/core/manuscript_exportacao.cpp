// The export of a work (SCR-010): the audit first, the composition, Pandoc and latexmk, isolated, with what each format
// cannot carry said; the frozen export of an edition.
#include "core/manuscript_interno.hpp"
#include "core/dicionario.hpp"
#include "core/alteracao.hpp"
#include "core/markup.hpp"
#include "core/edicoes.hpp"
#include "core/exemplaria.hpp"
#include "core/scriptorium.hpp"
#include "core/bibliotheca.hpp"
#include "core/catalog.hpp"
#include "core/notae.hpp"
#include "core/promocao.hpp"
#include "core/investigatio.hpp"
#include "core/isolamento.hpp"
#include "core/genres.hpp"
#include "core/origem.hpp"
#include "core/perfis.hpp"
#include "core/agenda.hpp"
#include "base/files.hpp"
#include "base/sha256.hpp"
#include "base/transaction.hpp"
#include "core/espaco.hpp"
#include "base/text.hpp"
#include "base/process.hpp"
#include <algorithm>
#include <charconv>
#include <chrono>
#include <map>
#include <optional>
#include <set>
#include <unistd.h>

namespace studium::scriptorium {

using namespace works;

namespace {

// The version of Pandoc, as `pandoc --version` says it in its first line: "pandoc 3.1.3".
struct Version {
    int major = 0, minor = 0, patch = 0;
    std::string text = "desconhecida";
    bool at_least(int a, int b) const { return major > a || (major == a && minor >= b); }
};
Version pandoc_version(const std::string& pandoc) {
    Version v;
    const auto o = process::capture({pandoc, "--version"}, {}, {}, 10000);
    const std::vector<std::string> first = text::words(text::lines(o.out).empty() ? "" : text::lines(o.out)[0]);
    if (first.size() < 2) return v;
    v.text = first[1];
    const std::vector<std::string> parts = text::split(first[1], '.');
    const auto number = [&](size_t i) { return i < parts.size() ? integer(parts[i]) : 0; };
    v.major = number(0), v.minor = number(1), v.patch = number(2);
    return v;
}
// What a format cannot carry of the work (SCR-010): said, never hidden.
std::vector<std::string> representation_losses(const Manuscript& m, const std::string& fmt) {
    bool figures = false, svg = false, formulas = false, tables = false;
    for (const Block& b : m.blocks) {
        figures = figures || b.kind == Kind::Figure;
        svg = svg || (b.kind == Kind::Figure && files::extension(b.figure.path) == ".svg");
        formulas = formulas || b.kind == Kind::Formula;
        tables = tables || b.kind == Kind::Table;
    }
    std::vector<std::string> out;
    if (fmt == "txt") {
        if (figures) out.push_back("as figuras saem só com a legenda");
        if (formulas) out.push_back("as fórmulas saem como texto LaTeX");
        if (tables) out.push_back("as tabelas saem em texto, sem a grade");
    }
    if (fmt == "html" && formulas) out.push_back("as fórmulas saem em HTML simples, sem MathJax");
    if ((fmt == "docx" || fmt == "odt") && svg) out.push_back("figuras SVG podem não abrir em editores mais antigos");
    if ((fmt == "tex" || fmt == "html") && figures)
        out.push_back("as figuras ficam como arquivos ao lado, por caminho");
    if (!m.index.empty() && (fmt == "txt" || fmt == "html" || fmt == "odt" || fmt == "docx"))
        out.push_back("o índice remissivo diz as seções, sem páginas: este formato não tem paginação final");
    if (!m.index.empty() && fmt == "org")
        out.push_back("o índice fica nas marcas #+INDEX, e o Emacs o pagina pelo LaTeX");
    return out;
}
// A term as \\index reads it, as Org passes it: "deriva!relógio" is a subentry. Only what would break the LaTeX goes.
std::string latex_index(std::string_view term) {
    std::string out;
    for (char ch : term)
        if (ch != '{' && ch != '}' && ch != '\\' && ch != '\n') out += ch;
    return out;
}
// "" when the file is what the format is; otherwise what is wrong. Never an empty or broken file as a success.
std::string invalid_output(const std::string& path, const std::string& fmt, bool figures) {
    const files::Loaded l = files::load(path, 512u << 20);
    if (!l.ok() || l.bytes.empty()) return "o arquivo saiu vazio";
    const std::string& b = l.bytes;
    if (fmt == "pdf" &&
        (!b.starts_with("%PDF-") || b.rfind("%%EOF") == std::string::npos || b.rfind("%%EOF") + 1024 < b.size()))
        return "o PDF não está completo";
    if (fmt == "odt" && (!b.starts_with("PK\x03\x04") ||
                         b.find("mimetypeapplication/vnd.oasis.opendocument.text") == std::string::npos ||
                         b.find("content.xml") == std::string::npos))
        return "o ODT não é um documento OpenDocument";
    if (fmt == "docx" && (!b.starts_with("PK\x03\x04") || b.find("word/document.xml") == std::string::npos ||
                          b.find("[Content_Types].xml") == std::string::npos))
        return "o DOCX não é um documento do Word";
    if (figures && ((fmt == "docx" && b.find("word/media/") == std::string::npos) ||
                    (fmt == "odt" && b.find("Pictures/") == std::string::npos)))
        return "o documento não contém as figuras esperadas";
    if (fmt == "html" && b.find("<html") == std::string::npos) return "o HTML não tem documento";
    if (fmt == "tex" &&
        (b.find("\\begin{document}") == std::string::npos || b.find("\\end{document}") == std::string::npos))
        return "o LaTeX não tem documento completo";
    if ((fmt == "txt" || fmt == "html" || fmt == "tex") && b.find('\0') != std::string::npos)
        return "o texto tem bytes nulos";
    return {};
}
}  // namespace

namespace works {

Result export_main(Context& c, const Arguments& a, bool preview, edicoes::Capture* frozen) {
    auto p = c.need_project(), base = c.workspace.project_path(p);
    const std::string slug = chosen(c, a);
    const Work publication = work(c.workspace, p, slug);
    const auto requested_format = preview ? std::string("pdf") : text::fold(a.get("formato", "org"));
    const auto selector = a.get("exemplar", publication.editorial.exemplar);
    const bool latex_request = requested_format == "tex" || requested_format == "latex" || requested_format == "pdf";
    if (a.has("exemplar") && !selector.empty() && !latex_request)
        throw Error("Exemplaria é para LaTeX/PDF; outros formatos conservam os modelos próprios.");
    if (latex_request && !selector.empty() && !frozen) return exemplaria::publish(c, a, preview);
    std::optional<exemplaria::Choice> exemplar;
    if (latex_request && !selector.empty()) {
        if (!a.has("autorizar-modelo")) throw Error("Exemplar requer --autorizar-modelo nesta operação.");
        if (a.has("sem-isolamento")) throw Error("Exemplaria não pode ser executado sem isolamento.");
        if (a.has("modelo")) throw Error("Não combine modelo ODT/DOCX com Exemplaria.");
        exemplar = exemplaria::choice(c.workspace, selector);
    }

    if (const auto issue = author_problem(c.workspace, p, publication); !issue.empty()) throw Error(issue);
    auto m = compile(c.workspace, p, work_address(slug));
    const auto after_compile = work(c.workspace, p, slug);
    if (after_compile.composition_bytes != publication.composition_bytes ||
        after_compile.editorial != publication.editorial || after_compile.title != publication.title ||
        after_compile.kind != publication.kind || after_compile.citation != publication.citation ||
        after_compile.toc_depth != publication.toc_depth || after_compile.authors != publication.authors)
        throw Error("A ficha ou composição mudou durante a compilação. Repita a exportação.");
    if (m.authors != publication.authors) throw Error("A autoria mudou durante a compilação. Repita a exportação.");
    // Audit the exact compiled content and hold the selected bibliography for the converter.
    c.step("auditoria da obra");  // the stages of an export are named, not counted (UI-CMD-011)
    std::set<std::string> audited_keys;
    std::string audited_bibliography;
    {
        int stops = 0;
        std::string first;
        for (const Finding& f :
             audit_compiled(c.workspace, p, publication, m, a.has("rigor"), &audited_keys, &audited_bibliography))
            if (f.critical && stops++ == 0)
                first = f.path + (f.line ? ":" + std::to_string(f.line) : "") + ", " + f.detail;
        if (stops)
            throw Error("Exportação bloqueada: " + text::count(stops, "crítico", "críticos") + " (" + first +
                        "). Consulte scriptorium composicao audita" + (a.has("rigor") ? " --rigor" : "") + ".");
    }
    if (m.error || m.blocks.empty()) throw Error("Manuscrito vazio ou com erros de compilação.");
    auto fmt = preview ? std::string("pdf") : text::fold(a.get("formato", "org"));
    if (fmt == "latex") fmt = "tex";
    if (fmt == "odf") fmt = "odt";
    if (fmt != "org" && fmt != "tex" && fmt != "pdf" && fmt != "txt" && fmt != "odt" && fmt != "docx" && fmt != "html")
        throw Error("Formato: org, tex, pdf, txt, odt, docx ou html.");
    if (frozen && a.has("modelo") && fmt != "odt" && fmt != "docx") throw Error("Modelo externo: use ODT ou DOCX.");
    if (fmt != "org" && m.repeated_footnotes)
        throw Error("O conversor duplica rodapés chamados mais de uma vez. Exporte em Org ou revise as chamadas.");
    const auto dir = frozen ? frozen->folder : safe(c.workspace, p, "Scriptorium/Exportacoes");
    const auto preview_dir = preview ? files::safe(c.workspace.root(), ".studium/previas/" + p) : std::string();
    const auto dest = preview ? files::safe(preview_dir, slug + ".pdf") : "Scriptorium/Exportacoes/" + slug + "." + fmt;
    const auto target = frozen ? dir + "/manuscrito." + fmt : preview ? dest : safe(c.workspace, p, dest);
    const auto target_before = files::stamp(target);
    if (!preview && target_before && !a.has("confirmar")) throw Error("Exportação já existe. Use --confirmar.");
    const auto publish = [&](const std::string& staged) {
        files::WriteLock lock(target);
        if (files::stamp(target) != target_before)
            throw Error("O destino mudou durante a exportação. A versão concorrente foi preservada.");
        if (target_before)
            files::rename(staged, target);
        else
            files::rename_new(staged, target);
    };
    files::make_directories(dir);
    if (preview) files::make_directories(preview_dir);
    std::optional<perfis::Profile> profile;
    const auto profile_id = a.get("perfil", publication.editorial.profile);
    if (!profile_id.empty()) profile = perfis::profile(c.workspace, profile_id);
    const auto language =
        publication.editorial.language.empty() && profile ? profile->language : publication.editorial.language;
    if (!text::language_tag(language)) throw Error("Idioma inválido no perfil editorial.");
    if (profile && !language.empty()) profile->language = language;
    const auto norm = a.get("norma", publication.citation_explicit      ? publication.citation
                                     : profile && !profile->csl.empty() ? profile->csl
                                                                        : publication.citation);
    if (frozen) {
        frozen->info.set("formato", fmt)
            .set("arquivo", "manuscrito." + fmt)
            .set("titulo", m.title)
            .set("tipo", publication.kind)
            .set("norma", norm)
            .set("perfil", profile_id)
            .set("idioma", language)
            .set("composicao_sha256", sha256(publication.composition_bytes))
            .set("studium", kVersion);
        if (profile) {
            Json variables = Json::array();
            for (const auto& v : perfis::latex_variables(*profile)) variables.push(v);
            frozen->info.set("perfil_versao", profile->version).set("perfil_variaveis", std::move(variables));
        }
    }
    c.step("composição do texto");
    std::string out = "#+TITLE: " + m.title + "\n";
    if (!language.empty()) out += "#+LANGUAGE: " + language + "\n";
    if (fmt == "org")
        for (const auto& name : m.authors) out += "#+AUTHOR: " + name + "\n";
    // The index (SCR-002): Emacs pages an Org export through LaTeX, as the LaTeX and the PDF do here.
    if (fmt == "org" && !m.index.empty()) out += "#+LATEX_HEADER: \\usepackage{makeidx}\n#+LATEX_HEADER: \\makeindex\n";
    out += "\n";
    // The terms, in the order of their first call: the first call says the whole term (SCR-002).
    std::vector<const Term*> used;
    for (const Block& b : m.blocks)
        if (b.kind == Kind::Text || b.kind == Kind::Heading || b.kind == Kind::Verse || b.kind == Kind::Quote ||
            b.kind == Kind::Table)
            for (const markup::Token& t : markup::manuscript_tokens(b.content))
                if (t.kind == markup::Token::Term)
                    for (const Term& term : m.glossary)
                        if (term.id == t.key && std::find(used.begin(), used.end(), &term) == used.end())
                            used.push_back(&term);
    std::vector<const Term*> listed = used;
    for (const Term& term : m.glossary)
        if (term.include && std::find(listed.begin(), listed.end(), &term) == listed.end()) listed.push_back(&term);
    const auto ordered = [&](std::vector<const Term*> list, bool by_abbreviation) {
        if (m.glossary_order != "uso")
            std::sort(list.begin(), list.end(), [&](const Term* a, const Term* b) {
                return text::plain(by_abbreviation ? a->abbreviation : a->term) <
                       text::plain(by_abbreviation ? b->abbreviation : b->term);
            });
        return list;
    };
    std::vector<const Term*> abbreviations;
    for (const Term* t : ordered(listed, true))
        if (!t->abbreviation.empty()) abbreviations.push_back(t);
    // The elements the work placed (SCR-003); the lists of SCR-002 go to their usual place otherwise.
    std::set<std::string> placed;
    for (const Block& b : m.blocks)
        if (b.kind == Kind::Heading && element_path(b.key)) placed.insert(b.key.substr(kElement.size()));
    const bool latex = fmt == "tex" || fmt == "pdf";
    const std::string page_break = latex ? "#+LATEX: \\newpage\n"
                                   : fmt == "docx"
                                       ? "#+BEGIN_EXPORT openxml\n<w:p><w:r><w:br w:type=\"page\"/></w:r></w:p>\n"
                                         "#+END_EXPORT\n"
                                       : "";
    const auto abbreviation_list = [&] {
        std::string list = "* Lista de abreviaturas e siglas\n" + std::string(kUnnumbered);
        for (const Term* t : abbreviations) list += "- " + t->abbreviation + " :: " + t->term + "\n";
        return list + "\n";
    };
    if (!abbreviations.empty() && !placed.count("lista-siglas")) out += abbreviation_list();
    std::set<std::string> introduced;
    bool cite = false;
    std::set<std::string> citation_keys;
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
                for (const auto& key : markup::cited_keys(whole, false)) citation_keys.insert(key);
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
            citation_keys.insert(key);
            r += "[cite:@" + key + "]" + suffix;
            cite = true;
        }
        r += content.substr(pos);
        return r;
    };
    const Project project = c.workspace.project(p);
    const std::string year = std::to_string(Moment::now().date.year());
    // The text of a generated element, in its place (SCR-003).
    const auto element_text = [&](const std::string& key) -> std::string {
        if (key == "capa" || key == "folha-de-rosto") {
            std::vector<std::string> lines;
            if (key == "capa")
                for (const std::string& x : {project.institution, project.department, project.programme})
                    if (!x.empty()) lines.push_back(text::upper(x));
            for (const std::string& name : m.authors) lines.push_back(name);
            lines.push_back("*" + m.title + "*");
            if (key == "folha-de-rosto") {
                std::string nature;
                for (const Nature& n : natures())
                    if (n.key == (publication.kind.empty() ? project.nature : publication.kind))
                        nature = std::string(n.label);
                if (!nature.empty() && !project.programme.empty())
                    lines.push_back(nature + " apresentado ao " + project.programme +
                                    (project.institution.empty() ? "" : " da " + project.institution) +
                                    ", como requisito parcial.");
                if (!project.advisor.empty()) lines.push_back("Orientação: " + project.advisor);
                if (!project.co_advisor.empty()) lines.push_back("Coorientação: " + project.co_advisor);
            }
            lines.push_back(year);
            return (latex ? "#+LATEX: \\thispagestyle{empty}\n" : "") + std::string("#+BEGIN_CENTER\n") +
                   text::join(lines, "\n\n") + "\n#+END_CENTER\n" + page_break + "\n";
        }
        const auto heading = [](const std::string& title) { return "* " + title + "\n" + std::string(kUnnumbered); };
        if (key == "sumario") {
            if (latex)
                return "#+LATEX: \\setcounter{tocdepth}{" + std::to_string(std::min(publication.toc_depth, 5)) +
                       "}\n#+LATEX: \\tableofcontents\n" + page_break + "\n";
            if (fmt == "org") return "#+TOC: headlines " + std::to_string(publication.toc_depth) + "\n\n";
            std::string list = heading("Sumário");
            for (const Block& h : m.blocks)
                if (h.kind == Kind::Heading && h.heading_level <= publication.toc_depth && !element_path(h.key))
                    list += std::string(size_t(h.heading_level - 1) * 2, ' ') + "- " + h.content + "\n";
            return list + "\n";
        }
        if (key == "lista-figuras" || key == "lista-tabelas") {
            const bool figures = key == "lista-figuras";
            if (latex) return std::string(figures ? "#+LATEX: \\listoffigures\n" : "#+LATEX: \\listoftables\n") + "\n";
            std::string list = heading(figures ? "Lista de figuras" : "Lista de tabelas");
            for (const Object& o : objects(m))
                if (o.kind == (figures ? "Figura" : "Tabela"))
                    list += "- " + (o.label.empty() ? o.kind + " " + o.number : object_call(m, o.label)) +
                            (o.caption.empty() ? "" : " — " + o.caption) + "\n";
            return list + "\n";
        }
        if (key == "lista-siglas") return abbreviations.empty() ? std::string() : abbreviation_list();
        if (key == "referencias") {
            if (fmt == "org") return heading("Referências") + "#+PRINT_BIBLIOGRAPHY:\n\n";
            return heading("Referências") + "#+begin_refs\n#+end_refs\n\n";
        }
        return {};
    };
    // Public front matter remains visible in every format, after initial cover pages.
    std::string front;
    const auto& ed = publication.editorial;
    const auto lang = text::fold(ed.language.substr(0, ed.language.find('-')));
    const auto local = [&](std::string_view pt, std::string_view en, std::string_view es, std::string_view fr) {
        return std::string(lang == "en" ? en : lang == "es" ? es : lang == "fr" ? fr : pt);
    };
    const auto mapped = [&](std::string_view f, std::string_view value) {
        if (!exemplar || !exemplar->maps(f)) return false;
        if (!markup::citation_groups(value).empty())
            throw Error("Campo mapeado contém citação; mantenha-o no corpo de redação ou adapte sem esse marcador.");
        return true;
    };
    for (const auto& author : m.authors)
        if (const auto it = ed.affiliations.find(author);
            it != ed.affiliations.end() && !mapped("AFILIACOES", it->second))
            front += local("Afiliação", "Affiliation", "Afiliación", "Affiliation") + " (" + author +
                     "): " + it->second + "\n\n";
    if (!ed.abstract.empty() && !mapped("RESUMO", ed.abstract))
        front += "* " + local("Resumo", "Abstract", "Resumen", "Résumé") + "\n" + std::string(kUnnumbered) +
                 ed.abstract + "\n\n";
    if (!ed.keywords.empty() && !mapped("PALAVRAS_CHAVE", ed.keywords))
        front += local("Palavras-chave", "Keywords", "Palabras clave", "Mots-clés") + ": " + ed.keywords + "\n\n";
    front = normalize_citations(front);
    bool front_written = false, annex_started = false;
    std::set<std::string> annex_calls;
    if (exemplar && exemplar->maps("ANEXOS")) {
        std::set<std::string> annex_parents;
        for (const auto& section : publication.sections)
            if (section.included) {
                const auto role = section.editorial_role();
                const bool annex = role == "anexo" || role == "apendice" || annex_parents.count(section.parent_id);
                if (annex) {
                    if (section.id.empty()) throw Error("Migre as chamadas antes de mapear anexos.");
                    annex_parents.insert(section.id);
                    annex_calls.insert(section.id);
                } else if (!annex_calls.empty()) {
                    throw Error("Para @@ANEXOS@@, apêndices e anexos devem formar a sequência final da obra.");
                }
            }
    }
    for (auto& b : m.blocks) {
        if (!front_written && b.key != "elemento:capa" && b.key != "elemento:folha-de-rosto") {
            out += front;
            front_written = true;
        }
        if (!annex_started && annex_calls.count(b.key)) {
            out += "#+LATEX: \\studiumannexboundary\n\n";
            annex_started = true;
        }
        if (b.kind == Kind::Heading && element_path(b.key)) {
            const std::string key = b.key.substr(kElement.size());
            if (key == "glossario" || key == "indice")
                out += "#+STUDIUM_LUGAR: " + key + "\n";  // filled below, once every call is known
            else
                out += element_text(key);
            continue;
        }
        if (b.kind == Kind::Figure) {
            auto& f = b.figure;
            out += "#+CAPTION: " + normalize_citations(f.caption) +
                   (f.source.empty() ? "" : " (" + normalize_citations(f.source) + ")") + "\n#+LABEL: " + f.id +
                   "\n[[file:" +
                   (frozen ? frozen->figure(base, f.path) : files::relative(dir, safe(c.workspace, p, f.path))) +
                   "]]\n\n";
            continue;
        }
        auto content = b.content;
        if (b.kind == Kind::Text || b.kind == Kind::Heading || b.kind == Kind::Verse || b.kind == Kind::Quote ||
            b.kind == Kind::Table) {
            content = normalize_citations(content);
            // Every call to an object becomes its number (SCR-001): "Figura 03", "Tabela 2", "Equação (1)".
            std::string called;
            size_t last = 0;
            for (const markup::Token& t : markup::manuscript_tokens(content)) {
                std::string call;
                if (t.kind == markup::Token::Term) {
                    for (const Term& term : m.glossary)
                        if (term.id == t.key) call = term_call(term, introduced.insert(term.id).second);
                } else if (t.kind == markup::Token::Figure || t.kind == markup::Token::Object) {
                    call = object_call(m, (t.kind == markup::Token::Figure ? "fig:" : "") + std::string(t.key));
                }
                if (call.empty()) continue;
                called += content.substr(last, t.at - last) + call;
                last = t.at + t.length;
            }
            content = called + content.substr(last);
        }
        // The marks of the index stay where they were: as LaTeX for the pages, as Org for Emacs.
        for (const std::string& mark : b.index_marks) {
            if (fmt == "tex" || fmt == "pdf") out += "#+LATEX: \\index{" + latex_index(mark) + "}\n";
            if (fmt == "org") out += "#+INDEX: " + mark + "\n";
        }
        // A table or a code with a caption carries it, and its label, to the converter.
        if ((b.kind == Kind::Table || b.kind == Kind::Code || b.kind == Kind::Formula) && !b.caption.empty())
            out += "#+CAPTION: " + normalize_citations(b.caption) + "\n";
        if ((b.kind == Kind::Table || b.kind == Kind::Code || b.kind == Kind::Formula) && !b.label.empty())
            out += "#+LABEL: " + b.label + "\n";
        out += (b.kind == Kind::Heading ? text::repeat("*", std::max(1, b.heading_level)) + " " : "") + content + "\n";
        if (b.kind == Kind::Heading && b.unnumbered) out += kUnnumbered;
        out += "\n";
    }
    if (!front_written) out += front;
    // The glossary and the index close the work, or go where the work placed them.
    std::string glossary_text, index_text;
    if (!listed.empty()) {
        glossary_text += "* Glossário\n" + std::string(kUnnumbered);
        for (const Term* t : ordered(listed, false))
            glossary_text += "- " + t->term + (t->abbreviation.empty() ? "" : " (" + t->abbreviation + ")") +
                             " :: " + (t->definition.empty() ? "sem definição." : normalize_citations(t->definition)) +
                             (t->source.empty() ? "" : " Fonte: " + normalize_citations(t->source) + ".") + "\n";
        glossary_text += "\n";
    }
    if (!m.index.empty()) {
        if (fmt == "tex" || fmt == "pdf" || fmt == "org") {
            index_text += "#+BEGIN_EXPORT latex\n\\printindex\n#+END_EXPORT\n";
        } else {
            std::map<std::string, std::pair<std::string, std::vector<std::string>>> by;
            for (const IndexEntry& e : m.index) {
                auto& [term, sections] = by[text::plain(e.term)];
                if (term.empty()) {
                    term = e.term;  // a subentry, "deriva!relógio", reads "deriva, relógio"
                    for (size_t at = term.find('!'); at != std::string::npos; at = term.find('!', at))
                        term.replace(at, 1, ", ");
                }
                if (std::find(sections.begin(), sections.end(), e.section) == sections.end())
                    sections.push_back(e.section);
            }
            index_text += "* Índice remissivo\n" + std::string(kUnnumbered);
            for (const auto& [key, entry] : by)
                index_text += "- " + entry.first + " :: " + text::join(entry.second, "; ") + "\n";
        }
    }
    for (const auto& [key, body] : {std::pair<std::string, const std::string*>{"glossario", &glossary_text},
                                    std::pair<std::string, const std::string*>{"indice", &index_text}}) {
        const std::string mark = "#+STUDIUM_LUGAR: " + key + "\n";
        if (const size_t at = out.find(mark); at != std::string::npos)
            out.replace(at, mark.size(), *body);
        else
            out += *body;
    }
    // What this format cannot carry is said before anything is written (SCR-010).
    std::vector<std::string> losses = representation_losses(m, fmt);
    if (exemplar && profile)
        losses.push_back(
            "o modelo LaTeX governa a diagramação; o perfil de página não é aplicado; CSL permanece independente");
    if (exemplar)  // EXM-008: what both would generate, said before anything is written
        for (auto& conflict :
             exemplaria::conflicts(*exemplar, out, placed.count("capa") || placed.count("folha-de-rosto"),
                                   !ed.abstract.empty() && !exemplar->maps("RESUMO"),
                                   !ed.keywords.empty() && !exemplar->maps("PALAVRAS_CHAVE")))
            losses.push_back(std::move(conflict));
    if (exemplar && profile)  // EXM-017: the model sets the page; the profile's rules are still counted
        for (const perfis::Check& x : perfis::check(c.workspace, p, *profile, slug))
            if (x.result == "viola")
                losses.push_back("perfil " + profile->id + ": " + x.text +
                                 (x.detail.empty() ? "" : " (" + x.detail + ")"));
    if (latex && placed.count("sumario") && publication.toc_depth > 5)
        losses.push_back("o sumário LaTeX padrão inclui até cinco níveis");
    const std::string failures = preview ? files::safe(preview_dir, "falhas/" + slug + ".pdf")
                                         : "Scriptorium/Exportacoes/falhas/" + slug + "." + fmt;
    const auto failure_folder = preview ? failures : safe(c.workspace, p, failures);
    const auto done = [&](const std::string& said) {
        if (frozen) {
            Json notices = Json::array();
            for (const auto& loss : losses) notices.push(loss);
            frozen->info.set("avisos", std::move(notices));
            Result r;
            r.message = losses.empty() ? "Insumos preservados." : text::join(losses, "; ");
            return r;
        }
        if (files::exists(failure_folder)) files::remove_tree(failure_folder);
        const auto report = said + (losses.empty() ? "" : " Neste formato: " + text::join(losses, "; ") + ".");
        if (preview) {
            Result r;
            r.message = report;
            r.json = Json::object().set("arquivo", dest).set("obra", slug).set("mensagem", report);
            if (c.interactive || a.has("abrir")) {
                r.view = target;
                r.view_background = true;
            }
            return r;
        }
        record_change(c, "Scriptorium: exportar manuscrito", {dest});
        return changed(report);
    };
    // The text that goes to Pandoc reads no other file: a directive that would include one stops here.
    // Nor a file outside the project: a link to one would be read and carried into a DOCX or an ODT.
    std::string literal;  // inside a source or example block, a directive is only text
    for (const std::string& line : text::lines(out)) {
        const std::string t = text::fold(text::trim(line));
        if (!literal.empty()) {
            if (t.starts_with(literal)) literal.clear();
            continue;
        }
        if (t.starts_with("#+begin_src") || t.starts_with("#+begin_example")) {
            literal = t.starts_with("#+begin_src") ? "#+end_src" : "#+end_example";
            continue;
        }
        for (size_t at = line.find("[[file:"); at != std::string::npos; at = line.find("[[file:", at + 7)) {
            const size_t end = line.find(']', at + 7);
            const std::string link = line.substr(at + 7, end == std::string::npos ? end : end - at - 7);
            const std::string full = files::normalize(files::join(dir, link));
            const bool declared = frozen
                                      ? std::any_of(frozen->figures.begin(), frozen->figures.end(),
                                                    [&](const auto& f) { return f.second == link; })
                                      : std::any_of(m.blocks.begin(), m.blocks.end(), [&](const Block& b) {
                                            return b.kind == Kind::Figure && files::join(base, b.figure.path) == full;
                                        });
            if (!declared || link.empty() || link[0] == '/' || link[0] == '~')
                throw Error("Vínculo não declarado como figura. Revise a composição.");
        }
        if (t.starts_with("#+include:") || t.starts_with("#+setupfile:"))
            throw Error("O texto pede a inclusão de outro arquivo. Use #+TRANSCLUIR no texto.");
    }
    if (citation_keys != audited_keys)
        throw Error("As citações do texto exportado divergem da auditoria. Revise os campos editoriais.");
    if (fmt == "org" && !frozen) {
        const files::Temporary staging(dir);
        const auto file = staging.path() + "/manuscrito.org";
        files::write_new(file, out);
        publish(file);
        return done("Exportação: " + dest + ".");
    }
    std::string csl;
    if (!norm.empty()) {
        std::string id = norm;
        for (auto& [label, key] : bib::installed_styles(base))
            if (text::plain(label) == text::plain(norm) || key == norm) id = key;
        auto candidate = safe(c.workspace, p, "Bibliotheca/Estilos/" + id + ".csl");
        if (files::is_file(candidate))
            csl = candidate;
        else if (cite)
            throw Error("Instale o estilo CSL antes de exportar: " + norm +
                        ". A exportação anterior continua como estava.");
    }
    std::string frozen_bib;
    if (frozen) {
        if (cite) {
            if (citation_keys.empty()) throw Error("Não foi possível identificar as chaves citadas.");
            frozen->put("referencias.bib", audited_bibliography);
            frozen_bib = dir + "/referencias.bib";
        }
        if (!csl.empty()) {
            frozen->copy(base, files::relative(base, csl), "estilo.csl");
            csl = dir + "/estilo.csl";
        }
        if (fmt == "org" && cite) {
            out = "#+BIBLIOGRAPHY: referencias.bib\n" +
                  (csl.empty() ? std::string() : "#+CITE_EXPORT: csl estilo.csl\n") + out;
        }
        frozen->put("fonte.org", out);
        if (fmt == "org") {
            files::write_new(target, out);
            return done("Edição Org.");
        }
    }
    if (exemplar) {
        const auto r = exemplaria::render(c, a, *frozen, *exemplar, publication, m, cite, placed.count("referencias"),
                                          !m.index.empty());
        if (r.failed()) throw Error(r.message);
        return done(r.message);
    }
    auto pandoc = process::which("pandoc");
    if (pandoc.empty()) throw Error("Instale pandoc para exportar neste formato.");
    const Version version = pandoc_version(pandoc);
    if (frozen && cite && csl.empty() && version.at_least(2, 11)) {
        process::Options options;
        options.cancel = c.stop;
        options.timeout = std::chrono::seconds(10);
        options.max_output = 2u << 20;
        const auto style = process::run({pandoc, "--print-default-data-file", "default.csl"}, options);
        if (!style.ok() || style.truncated || style.out.find("<style") == std::string::npos)
            throw Error("Não foi possível preservar o CSL padrão do Pandoc. Escolha um estilo local.");
        frozen->put("estilo.csl", style.out);
        csl = dir + "/estilo.csl";
    }
    std::string engine;
    if (fmt == "pdf") {
        for (const char* name : {"pdflatex", "xelatex", "lualatex"})
            if (engine.empty()) engine = process::which(name);
        if (engine.empty())
            throw Error("PDF pede o LaTeX (pdflatex, xelatex ou lualatex). Exporte em tex ou odt, ou instale-o.");
    }
    // The work of the converter happens away from the texts, so that an isolated run sees them only read-only.
    const std::string scratch = frozen    ? files::parent(dir)
                                : preview ? preview_dir
                                          : safe(c.workspace, p, ".studium/exportacao");
    files::make_directories(scratch);
    const files::Temporary area(scratch);
    const std::string& work = area.path();
    auto output = work + "/manuscrito." + fmt;
    const std::string source = (frozen ? dir : work) + "/fonte.org";
    if (!frozen) files::write_new(source, out);
    // Org reads repeated AUTHOR keywords as a single inline value; pass structured author metadata to Pandoc.
    Json names = Json::array();
    for (const auto& name : m.authors) names.push(name);
    const auto metadata_file = (frozen ? dir : work) + "/autoria.json";
    Json pandoc_metadata = Json::object().set("author", std::move(names));
    if (!language.empty()) pandoc_metadata.set("lang", language);
    if (!publication.editorial.keywords.empty()) {
        Json keywords = Json::array();
        for (const auto& keyword : text::split(publication.editorial.keywords, ';'))
            if (const auto clean = text::trim(keyword); !clean.empty()) keywords.push(clean);
        pandoc_metadata.set("keywords", std::move(keywords));
    }
    if (frozen)
        frozen->put("autoria.json", pandoc_metadata.dump());
    else
        files::write_new(metadata_file, pandoc_metadata.dump());
    // An index with pages (SCR-002): makeidx in the preamble; a PDF then goes through LaTeX by latexmk, which runs
    // makeindex between the passes. Without latexmk the PDF has no index, and the message says so.
    const bool paged_index = !m.index.empty() && (fmt == "tex" || fmt == "pdf");
    const std::string latexmk = paged_index && fmt == "pdf" ? process::which("latexmk") : std::string();
    if (paged_index && fmt == "pdf" && latexmk.empty())
        losses.push_back("o índice remissivo não sai neste PDF: falta o latexmk, que o pagina");
    const std::string tex_step = work + "/manuscrito.tex";
    std::vector<std::string> cmd{pandoc,
                                 "--from=org",
                                 "--standalone",
                                 "--output=" + (latexmk.empty() ? output : tex_step),
                                 "--resource-path=" + dir + (frozen ? "" : ":" + base),
                                 "--metadata-file=" + metadata_file,
                                 source};
    if (fmt == "tex" || !latexmk.empty())
        cmd.push_back("--to=latex");
    else if (fmt == "txt")
        cmd.push_back("--to=plain");
    if (fmt == "pdf" && latexmk.empty()) cmd.push_back("--pdf-engine=" + engine);
    if (paged_index) {
        const std::string header = "\\usepackage{makeidx}\n\\makeindex\n";
        if (frozen)
            frozen->put("indice.tex", header);
        else
            files::write_new(work + "/indice.tex", header);
        cmd.push_back("--include-in-header=" + (frozen ? dir : work) + "/indice.tex");
    }
    if (cite) {
        auto bibfile = frozen ? frozen_bib : work + "/referencias.bib";
        if (!frozen) files::write_new(bibfile, audited_bibliography);
        if (placed.count("referencias") && fmt != "org") {  // the list goes where the work placed it
            const std::string filter =
                "function Div(el)\n  if el.classes:includes('refs') then el.identifier = 'refs' end\n"
                "  return el\nend\n";
            if (frozen)
                frozen->put("referencias.lua", filter);
            else
                files::write_new(work + "/referencias.lua", filter);
            cmd.push_back("--lua-filter=" + (frozen ? dir : work) + "/referencias.lua");
        }
        if (version.at_least(2, 11)) {
            cmd.push_back("--citeproc");
        } else if (const std::string filter = process::which("pandoc-citeproc"); !filter.empty()) {
            cmd.push_back("--filter=" + filter);
        } else {
            throw Error("As citações pedem o Pandoc 2.11 ou mais novo (este é " + version.text +
                        "), ou o pandoc-citeproc. A exportação anterior continua como estava.");
        }
        cmd.push_back("--bibliography=" + bibfile);
        if (!csl.empty()) cmd.push_back("--csl=" + csl);
    }
    if ((fmt == "pdf" || fmt == "tex") && profile) {
        for (const std::string& v : perfis::latex_variables(*profile)) cmd.push_back(v);
    } else if (fmt == "pdf" || fmt == "tex") {
        for (const std::string& v : perfis::legacy_variables(norm)) cmd.push_back(v);  // a norm, without a profile
    }
    if (profile && !a.has("modelo") && (fmt == "odt" || fmt == "docx")) {
        // The form of a DOCX or an ODT is in a model document: the person's, beside the profile.
        const std::string model = files::join(c.workspace.root(), "Templates/Perfis/" + profile->id + "." + fmt);
        if (files::is_file(model)) {
            if (frozen) frozen->copy(c.workspace.root(), files::relative(c.workspace.root(), model), "modelo." + fmt);
            cmd.push_back("--reference-doc=" + (frozen ? dir + "/modelo." + fmt : model));
        } else
            losses.push_back("a forma da página do perfil " + profile->id +
                             " só vale em DOCX e ODT com um modelo em "
                             "Templates/Perfis/" +
                             profile->id + "." + fmt);
    }
    if (a.has("modelo")) {
        if (fmt != "odt" && fmt != "docx") throw Error("Modelo externo: use ODT ou DOCX.");
        auto model = safe(c.workspace, p, a.get("modelo"));
        if (!files::is_file(model)) throw Error("Modelo ausente.");
        if (frozen) frozen->copy(base, a.get("modelo"), "modelo." + fmt);
        cmd.push_back("--reference-doc=" + (frozen ? dir + "/modelo." + fmt : model));
    }
    // Isolated where Bubblewrap can (SCR-010, TUT-002): the system and the folders of the texts read-only, no home,
    // no network; only the folder of the work is written. Where it cannot, the converter runs as the person, and the
    // message says so; the checks of the text above hold in both. The isolated run sees the system folders only: a
    // converter installed in the home or in /opt runs as the person too, said, rather than failing as missing.
    std::string why = isolamento::missing();
    std::vector<std::string> tools = {pandoc, engine, latexmk};
    for (const std::string& arg : cmd)
        if (text::starts_with(arg, "--filter=")) tools.push_back(arg.substr(9));  // pandoc-citeproc, before 2.11
    for (const std::string& tool : tools) {
        if (!why.empty() || tool.empty()) continue;
        const std::string real = files::resolved(tool);
        if (!text::starts_with(real, "/usr/") && !text::starts_with(real, "/bin/") &&
            !text::starts_with(real, "/sbin/"))
            why = files::name(tool) + " está em " + files::parent(real.empty() ? tool : real) +
                  ", fora das pastas do sistema que a execução isolada vê";
    }
    // The TeX programs that latexmk calls by name are beside it (a TeX Live in /usr/local/texlive included).
    const std::string tex_bin = files::parent(files::resolved(latexmk.empty() ? engine : latexmk));
    if ((frozen || a.has("rigor")) && !why.empty() && !a.has("sem-isolamento"))
        throw Error("Conversor sem isolamento: " + why + ". Use --sem-isolamento somente para conteúdo confiável.");
    if (frozen) {
        frozen->info.set("isolado", why.empty());
        Json versions = Json::object(), recipe = Json::array();
        for (const auto& tool : tools) {
            if (tool.empty()) continue;
            process::Options opt;
            opt.timeout = std::chrono::seconds(10);
            opt.max_output = 4096;
            opt.cancel = c.stop;
            const auto v = process::run({tool, "--version"}, opt);
            versions.set(files::name(tool),
                         v.ok() ? text::trim(v.out.substr(0, v.out.find('\n'))) : "não identificada");
        }
        frozen->info.set("ferramentas", std::move(versions));
        for (auto arg : cmd) {
            for (const auto& [path, replacement] :
                 {std::pair{dir, std::string(".")}, std::pair{work, std::string("trabalho")}})
                if (const auto at = arg.find(path); at != std::string::npos) arg.replace(at, path.size(), replacement);
            if (arg == pandoc) arg = "pandoc";
            recipe.push(arg);
        }
        frozen->info.set("conversao", std::move(recipe));
        if (!latexmk.empty())
            frozen->info.set("segunda_etapa",
                             "latexmk -pdf -interaction=nonstopmode -halt-on-error -no-shell-escape manuscrito.tex");
        if (c.stopped()) throw Error("Congelamento cancelado.");
    }
    const auto run_tool = [&](const std::vector<std::string>& argv) {
        isolamento::Job job;
        job.argv = argv;
        job.work = work;
        if (!tex_bin.empty() && why.empty()) job.env.emplace_back("PATH", tex_bin + ":/usr/local/bin:/usr/bin:/bin");
        if (frozen) {
            job.read_only.push_back(dir);
            job.env.emplace_back("TEXINPUTS", dir + "//:");
        } else {
            // Pandoc resolves ../figuras against Exportacoes. On Linux the intermediate directory must
            // exist even when the following component is "..". Create it without exposing prior exports.
            job.empty_dirs.push_back(dir);
            for (const auto& block : m.blocks)
                if (block.kind == Kind::Figure) job.read_only.push_back(safe(c.workspace, p, block.figure.path));
            if (!csl.empty()) job.read_only.push_back(csl);
            for (const auto& arg : cmd)
                if (text::starts_with(arg, "--reference-doc=")) job.read_only.push_back(arg.substr(16));
        }
        job.cancel = c.stop;
        for (const char* tex : {"/var/lib/texmf", "/etc/texmf", "/usr/share/texmf"}) job.read_only.emplace_back(tex);
        job.limits.wall = std::chrono::seconds(600);
        job.limits.cpu_seconds = 600;
        job.limits.memory = 4ull << 30;
        job.limits.file = 512ull << 20;
        // RLIMIT_NPROC is not a per-job process quota. Use the standard Studium ceiling:
        // a tighter limit can prevent even ordinary subprocesses in a busy desktop session.
        job.limits.outputs = 1ull << 30;
        job.max_output = 1u << 20;
        return why.empty() ? isolamento::run(job) : isolamento::run_local(job);
    };
    if (frozen && !latexmk.empty()) {
        for (const auto& [path, name] : frozen->figures) {
            const auto to = work + "/" + name;
            files::make_directories(files::parent(to));
            files::copy_verified(dir + "/" + name, to);
        }
    }
    c.step(fmt == "pdf" && latexmk.empty() ? "conversão e compilação pelo Pandoc" : "conversão pelo Pandoc");
    process::Output res = run_tool(cmd);
    if (res.ok() && !latexmk.empty()) {
        c.step("compilação pelo latexmk");
        res = run_tool(
            {latexmk, "-pdf", "-interaction=nonstopmode", "-halt-on-error", "-no-shell-escape", "manuscrito.tex"});
    }
    const std::string isolation = why.empty() ? "" : " Sem isolamento: " + why + ".";
    // What the converter received and said stays for a look when it fails; the previous export is untouched.
    const auto failed = [&](const std::string& why) {
        if (frozen) return Error(why + " Nenhuma edição foi criada.");
        const std::string& folder = failure_folder;
        try {
            if (files::exists(folder)) files::remove_tree(folder);
            files::make_directories(folder);
            files::write_new(folder + "/fonte.org", out);
            files::write_new(folder + "/diagnostico.txt", "Pandoc " + version.text + ", formato " + fmt + "\n\n" +
                                                              text::clip(res.err + "\n" + res.out, 65536) + "\n");
        } catch (const Error&) {}
        return Error(why + " A exportação anterior continua como estava; o que o conversor recebeu e disse está em " +
                     failures + ".");
    };
    // An SVG figure becomes a PNG or a PDF through rsvg-convert, which not every system has: said, with the remedy.
    const bool svg_left = res.err.find("rsvg-convert") != std::string::npos;
    const std::string svg_hint = " Instale o rsvg-convert (no Mint, Ubuntu ou Debian: sudo apt install librsvg2-bin).";
    if (res.code != 0 || !files::is_file(output))
        throw failed("Falha na exportação Pandoc: " + text::clip(res.err.empty() ? res.out : res.err, 300) + "." +
                     (svg_left ? svg_hint : ""));
    const bool figures =
        std::any_of(m.blocks.begin(), m.blocks.end(), [](const Block& b) { return b.kind == Kind::Figure; });
    const bool svg = std::any_of(m.blocks.begin(), m.blocks.end(),
                                 [](const Block& b) { return b.kind == Kind::Figure && b.figure.format == "SVG"; });
    // Pandoc versions vary: some preserve SVG, some replace an unresolvable figure with a textual
    // description and still exit successfully. Do not publish a document with that known loss.
    const std::string diagnostic = text::fold(res.err);
    const bool missing_image = figures && (fmt == "docx" || fmt == "odt" || fmt == "pdf") &&
                               (diagnostic.find("could not fetch resource") != std::string::npos ||
                                diagnostic.find("replacing image with description") != std::string::npos ||
                                diagnostic.find("could not load image") != std::string::npos);
    const bool svg_converter_missing = svg && process::which("rsvg-convert").empty();
    const std::string invalid =
        missing_image ? "o conversor não conseguiu incorporar uma figura" : invalid_output(output, fmt, figures);
    if (!invalid.empty())
        throw failed("O conversor terminou, mas " + invalid + "." +
                     (svg_left || svg_converter_missing ? svg_hint : ""));

    // A warning of the converter does not lose the export, now that the audit stops at a citation it would not
    // find (before 0.19.0 every warning failed it): it is said, and the file is the one the converter made.
    if (svg_left || (svg_converter_missing && (fmt == "docx" || fmt == "odt")))
        losses.push_back(
            "confira a compatibilidade das figuras SVG: rsvg-convert ausente ou não utilizado (no Mint, Ubuntu ou "
            "Debian: sudo apt install librsvg2-bin)");
    std::vector<std::string> warnings;
    for (const std::string& line : text::lines(res.err))
        if (text::starts_with(line, "[WARNING]") && line.find("rsvg-convert") == std::string::npos &&
            std::find(warnings.begin(), warnings.end(), line) == warnings.end())
            warnings.push_back(line);
    if (!warnings.empty())
        losses.push_back("o Pandoc avisou: " + text::clip(text::trim(warnings.front().substr(9)), 160) +
                         (warnings.size() > 1 ? " (e mais " + std::to_string(warnings.size() - 1) + ")" : ""));
    publish(output);
    return done(std::string(preview ? "Prévia PDF: " : "Exportação: ") + dest + "." + isolation);
}
}  // namespace works
   // namespace
Result frozen_export(Context& c, const Arguments& a, edicoes::Capture& capture) {
    return export_main(c, a, false, &capture);
}

}  // namespace studium::scriptorium
