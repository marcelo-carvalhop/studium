// The audit of a work by line (SCR-004) and what the person accepted of it, with a reason; the library of materials.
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

namespace works {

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
// What the person accepted of the audit of a work (SCR-004), beside its composition file:
// {"formato": "studium-aceites", "versao_formato": 1, "aceites": [{id, categoria, arquivo, detalhe, motivo, por, em}]}.
std::string acceptances_file(const Work& work) { return "Scriptorium/Estrutura/" + work.slug + ".aceites.json"; }
}  // namespace works

namespace {

constexpr std::string_view kAcceptances = "studium-aceites";
std::string finding_id(const Finding& f) { return sha256(f.category + "\n" + f.path + "\n" + f.detail).substr(0, 8); }
// What rigor turns into a stop, unless the person accepted it with a reason.
bool rigorous(std::string_view category) {
    return category == "pendência de fundamentação" || category == "estado epistêmico" || category == "chave antiga" ||
           category == "fonte ausente" || category == "editorial" || category == "resultado" ||
           category == "transclusão fixada" || category == "integridade da fonte";
}
// Public fields must not acquire directives or implicit file attachments during export.
// This is an editorial check, not a sanitizer for arbitrary executable TeX/HTML.
std::string publication_problem(std::string_view line) {
    const std::string t = text::fold(text::trim(line));
    for (const char* directive : {"#+include:", "#+setupfile:"})
        if (t.find(directive) != t.npos)
            return "O texto pede a inclusão de outro arquivo. Use uma transclusão revisada.";
    for (const char* directive :
         {"#+bibliography:", "#+cite_export:", "#+latex_header:", "#+html_head:", "#+call:", "#+bind:", "#+property:",
          "#+begin_export", "#+latex:", "#+html:", "#+attr_latex:", "#+attr_html:"})
        if (t.find(directive) != t.npos)
            return "Diretiva de publicação externa: use a ficha editorial ou um objeto do manuscrito.";
    for (const char* marker : {"[[file:", "[[attachment:", "[[elisp:", "[[shell:", "[[id:", "file://", "/home/",
                               "/root/", "/tmp/", "/run/user/", ".studium/", "diarium/"})
        if (t.find(marker) != t.npos)
            return "Vínculo local ou dado privado no texto publicável. Declare a figura ou revise o trecho.";
    for (const char* marker : {"\\input", "\\include", "\\openin", "\\openout", "\\write18", "\\read", "\\usepackage",
                               "\\documentclass", "<iframe", "<script", "<img"})
        if (t.find(marker) != t.npos) return "Comando externo no texto publicável. Revise o trecho.";
    for (size_t at = t.find("[[http"); at != t.npos; at = t.find("[[http", at + 2)) {
        const size_t end = t.find(']', at);
        const auto url = t.substr(at + 2, end == t.npos ? end : end - at - 2);
        const auto extension = files::extension(url.substr(0, url.find_first_of("?#")));
        if (extension == ".png" || extension == ".jpeg" || extension == ".jpg" || extension == ".svg" ||
            extension == ".gif" || extension == ".webp")
            return "Imagem remota na obra: incorpore o arquivo como figura local.";
    }
    return {};
}
bool literal_code(const Block& b) {
    if (b.kind != Kind::Code) return false;
    const auto t = text::fold(text::trim(b.content));
    return text::starts_with(t, "#+begin_src") || text::starts_with(t, "#+begin_example");
}
bool public_figure_path(std::string_view path) {
    for (const auto& part : text::split(path, '/'))
        if (part.empty() || part.front() == '.') return false;
    return text::starts_with(path, "Scriptorium/") || text::starts_with(path, "Notae/") ||
           text::starts_with(path, "Bibliotheca/") || text::starts_with(path, "Investigatio/");
}
}  // namespace

namespace works {

std::vector<Finding> audit_compiled(const Workspace& w, const std::string& p, const Work& work,
                                    const Manuscript& compiled, bool rigor, std::set<std::string>* used_keys,
                                    std::string* selected_bibliography) {
    std::vector<Finding> out;
    const auto add = [&](bool critical, const std::string& path, std::string detail, std::string category,
                         int line = 0) {
        if (out.size() >= 2000) {
            if (out.size() == 2000)
                out.push_back({true,
                               work.file,
                               "Limite de achados excedido: revise a obra antes de publicar.",
                               0,
                               "auditoria incompleta",
                               {},
                               false,
                               {}});
            return;
        }
        Finding f;
        f.critical = critical;
        f.path = path;
        f.detail = std::move(detail);
        f.category = std::move(category);
        f.line = line;
        out.push_back(std::move(f));
    };
    if (const auto issue = author_problem(w, p, work); !issue.empty()) add(true, work.file, issue, "autoria");
    for (const auto& [line, detail] : work.problems) add(true, work.file, detail, "composição inválida", line);
    if (!work.editorial.profile.empty()) {
        try {
            perfis::profile(w, work.editorial.profile);
        } catch (const Error& e) {
            add(true, work.file, e.what(), "perfil editorial");
        }
    }
    if (abstract_collision(work))
        add(true, work.file, "Resumo duplicado: escolha o da ficha ou o texto com o mesmo papel editorial.",
            "ficha editorial");
    if (!work.editorial.deadline_id.empty() && !editorial_deadline(w, p, work.editorial.deadline_id))
        add(false, work.file, "Vínculo de prazo ausente, repetido ou inválido. Confira a Agenda.",
            "planejamento editorial");
    const auto roster = origem::names(origem::read(w, p));
    for (const auto& [name, affiliation] : work.editorial.affiliations)
        if (std::find(roster.begin(), roster.end(), name) == roster.end())
            add(true, work.file, "Afiliação de pessoa fora da autoria histórica: " + name, "autoria");
    std::vector<const Section*> in;
    for (auto& s : work.sections)
        if (s.included) in.push_back(&s);
    if (in.empty()) {
        add(true, work.file, "Nenhum texto incluído: Tab leva aos disponíveis; i inclui.", "composição");
        for (Finding& f : out) f.id = finding_id(f);
        return out;
    }
    if (!work.written)
        add(false, work.file, "Arquivo único ainda não gravado: A grava as chamadas.", "composição");
    else if (work.legacy)
        add(false, work.file, "Arquivo de versão anterior, com links: A o regrava como chamadas.", "composição");
    else if (!work.current && work.schema == 0)
        add(false, work.file, "Esquema anterior: A grava os identificadores das chamadas.", "composição");
    else if (!work.current)
        add(false, work.file, "Chamadas desatualizadas: um título ou cabeçalho mudou. A regrava.", "composição");
    // An article states the length of an abstract of a journal; any other work, the project's.
    const std::string nature = work.kind.empty() ? w.project(p).nature : work.kind;
    const WorkKind* kind = work.kind.empty() ? nullptr : find_work_kind(work.kind);
    std::vector<std::string> drafts;
    std::set<std::string> promotion_checked;
    bool body = false, closed = false, post = false, chapters = false, sections = false;
    for (const Section* s : in) {
        if (s->missing) {
            add(true, work.file,
                source_path(s->path) + ": " +
                    (s->source_problem.empty() ? "Arquivo ausente: retire a chamada ou restaure o texto."
                                               : s->source_problem),
                "texto ausente", s->composition_line);
            continue;
        }
        const auto loc = group_path(s->path) ? work.file : source_path(s->path);
        const genres::Genre* g = form_of(*s);
        if (!g) g = &genres::plain_text();
        if (g->place == genres::Place::Opening && body)
            add(false, loc, std::string(g->label) + " depois do corpo da obra: ele abre a composição.", "ordem");
        if (g->place == genres::Place::Body && (closed || post))
            add(false, loc, std::string(g->label) + " depois da conclusão.", "ordem");
        if (g->place != genres::Place::Opening) body = true;
        if (g->place == genres::Place::Closing) {
            if (post) add(false, loc, "Conclusão depois de elementos pós-textuais.", "ordem");
            closed = true;
        }
        if (g->place == genres::Place::Postscript) post = true;
        chapters = chapters || (s->level == 1 && g->key == "capitulo");
        sections = sections || (s->level == 1 && g->key == "secao");
        if (kind && s->level == 1 && !kind->part.empty() && (g->key == "capitulo" || g->key == "secao") &&
            g->key != kind->part)
            add(false, loc,
                std::string(g->label) + " num " + text::fold(kind->label) + ": o formato esperado é " +
                    text::fold(genres::find(kind->part)->label) + ".",
                "formato");
        if (group_path(s->path)) {
            const auto pos = std::find_if(in.begin(), in.end(), [&](const Section* row) { return row == s; });
            if (pos + 1 == in.end() || (*(pos + 1))->level <= s->level)
                add(false, work.file, "Grupo sem conteúdo: " + s->display_title(), "estrutura", s->composition_line);
            continue;
        }
        if (promotion_checked.insert(loc).second) {
            const auto raw = files::load_beneath(w.project_path(p), loc);
            if (raw.ok()) try {
                    if (const auto record = promotion_record(raw.bytes)) {
                        const auto status = promotion_status(w, p, *record);
                        if (status.warning) add(rigor, loc, status.detail, "promoção editorial");
                    }
                } catch (const Error&) {
                    add(true, loc, "Proveniência de promoção inválida.", "promoção editorial");
                }
        }
        if (s->state != "pronto") drafts.push_back(files::stem(s->path));
        if (s->title_line == 0) add(false, loc, "Texto sem #+TITLE: a chamada usa o nome do arquivo.", "título");
        if (g->key == "resumo")
            for (const std::string& d : genres::abstract_findings(section_bytes(w, p, *s), nature))
                add(false, loc, d, "resumo");
    }
    for (const auto& block : compiled.blocks)
        if (block.kind == Kind::Error)
            add(true, block.origin.path, block.content, "compilação", block.origin.line);
        else if (block.kind == Kind::Figure && (block.figure.missing || block.figure.duplicate))
            add(true, block.origin.path,
                block.figure.missing ? "Figura ausente: " + block.figure.path : "Figura duplicada: " + block.figure.id,
                block.figure.missing ? "figura ausente" : "figura duplicada", block.origin.line);
    if (compiled.error && std::none_of(out.begin(), out.end(), [](const Finding& f) { return f.critical; }))
        add(true, work.file, "Erros na obra compilada: consulte o leitor.", "compilação");
    // Every citation, where it is (SCR-004): a key the Bibliotheca does not have, or retired, stops the export; an
    // old key, a missing source and an editorial notice are said (BIB-008), never changed.
    std::map<std::string, bib::Record> refs;
    try {
        for (bib::Record& r : bib::list(w, p)) refs[r.key] = std::move(r);
    } catch (const Error&) {
        add(true, "Bibliotheca/referencias.bib", "Não foi possível ler o acervo.", "bibliografia");
    }
    std::set<std::string> said, keys;
    const auto cite = [&](const std::string& key, const Source& where) {
        const auto it = refs.find(key);
        if (it == refs.end()) {
            add(true, where.path, "@" + key + " não está na Bibliotheca.", "chave ausente", where.line);
            return;
        }
        keys.insert(key);
        const bib::Record& r = it->second;
        if (!r.problem.empty()) {
            add(true, where.path, "Registro ilegível: @" + key + ".", "bibliografia", where.line);
            return;
        }
        if (r.retired()) {
            add(true, where.path, "@" + key + " foi retirada da Bibliotheca.", "referência retirada", where.line);
            return;
        }
        if (const std::string into = r.get("fundida_em"); !into.empty())
            add(false, where.path, "@" + key + " foi incorporada em @" + into + "; cite @" + into + ".", "chave antiga",
                where.line);
        if (!said.insert(key).second) return;  // once per reference: these are about the work, not the place
        if (r.missing)
            add(!r.legacy && !r.get("file").empty(), where.path,
                "@" + key + ": o arquivo da fonte falta na Bibliotheca.", "fonte ausente", where.line);
        const Json* e = r.data.find("editorial");
        if (e && e->is_object() && !e->str("situacao").empty() && e->str("situacao") != "sem-informacao")
            add(false, work.file,
                "@" + key + ": " + bib::editorial_label(e->str("situacao")) + bib::editorial_when(*e, false) +
                    ". Diga-o ao citar.",
                "editorial");
    };
    const auto privacy = [&](const std::string& content, const Source& origin) {
        int line = origin.line;
        for (const auto& text_line : text::lines(content)) {
            if (const auto problem = publication_problem(text_line); !problem.empty())
                add(true, origin.path, problem, "privacidade editorial", line);
            if (line > 0) ++line;
        }
    };
    const auto scan = [&](const std::string& content, const Source& origin) {
        privacy(content, origin);
        for (const markup::Token& t : markup::citation_groups(content)) {
            const Source where{origin.path,
                               origin.line + int(std::count(content.begin(), content.begin() + long(t.at), '\n'))};
            if (t.kind == markup::Token::Citation)
                cite(std::string(t.key), where);
            else if (t.kind == markup::Token::CiteGroup)
                for (const std::string& key : markup::cited_keys(content.substr(t.at, t.length), false))
                    cite(key, where);
        }
    };
    int ficha_line = 0;
    const auto composition_lines = text::lines(work.composition_bytes);
    for (size_t i = 0; i < composition_lines.size(); ++i)
        if (text::fold(text::trim(composition_lines[i])).starts_with("#+studium_ficha:")) {
            ficha_line = int(i + 1);
            break;
        }
    const Source ficha{work.file, ficha_line};
    privacy(compiled.title, ficha);
    const bool cover = std::any_of(work.sections.begin(), work.sections.end(), [](const Section& s) {
        return s.included && (s.path == "elemento:capa" || s.path == "elemento:folha-de-rosto");
    });
    if (cover) {
        const auto project = w.project(p);
        for (const auto& field :
             {project.institution, project.department, project.programme, project.advisor, project.co_advisor})
            privacy(field, ficha);
    }
    for (const auto& author : compiled.authors) privacy(author, ficha);
    scan(work.editorial.abstract, ficha);
    scan(work.editorial.keywords, ficha);
    for (const auto& [name, affiliation] : work.editorial.affiliations)
        if (std::find(compiled.authors.begin(), compiled.authors.end(), name) != compiled.authors.end())
            scan(affiliation, ficha);
    for (const auto& b : compiled.blocks) {
        if (b.kind == Kind::Text || b.kind == Kind::Heading || b.kind == Kind::Verse || b.kind == Kind::Quote ||
            b.kind == Kind::Table)
            scan(b.content, b.origin);
        if (b.kind == Kind::Figure) {
            scan(b.figure.caption, b.origin);
            scan(b.figure.source, b.origin);
            if (!b.figure.missing) {
                if (!public_figure_path(b.figure.path) ||
                    (b.figure.format != "PNG" && b.figure.format != "JPEG" && b.figure.format != "SVG"))
                    add(true, b.origin.path, "Figura fora da área ou formato publicável (PNG, JPEG ou SVG).",
                        "privacidade editorial", b.origin.line);
                else if (b.figure.format == "SVG") {
                    try {
                        const auto svg = files::load_beneath(w.project_path(p), b.figure.path, 128u << 20);
                        if (!svg.ok()) throw Error("SVG ilegível ou acima do limite.");
                        edicoes::validate_svg(svg.bytes);
                    } catch (const Error& e) {
                        add(true, b.origin.path, e.what(), "privacidade editorial", b.origin.line);
                    }
                } else if (!b.figure.width || !b.figure.height)
                    add(true, b.origin.path, "Cabeçalho da figura inválido.", "figura inválida", b.origin.line);
            }
        } else {
            scan(b.caption, b.origin);
            if ((b.kind == Kind::Formula || b.kind == Kind::Code) && !literal_code(b)) privacy(b.content, b.origin);
        }
        privacy(b.label, b.origin);
        for (const auto& mark : b.index_marks) privacy(mark, b.origin);
    }
    for (const Term& t : compiled.glossary)
        if (t.uses || t.include) {
            const Source where{std::string(kGlossary), t.line};
            scan(t.definition, where);
            scan(t.source, where);
            privacy(t.term, where);
            privacy(t.abbreviation, where);
        }
    // Validate exactly the cited subset; this also detects duplicate, stale or ambiguous BibTeX keys.
    if (!keys.empty()) {
        try {
            const auto bib = files::load_beneath(w.project_path(p), "Bibliotheca/referencias.bib", 32u << 20);
            if (!bib.ok()) throw Error("Bibliografia não disponível: " + bib.reason());
            auto selected = edicoes::bibliography(bib.bytes, keys);
            if (const auto problem = publication_problem(selected); !problem.empty())
                add(true, "Bibliotheca/referencias.bib", problem, "privacidade editorial");
            if (selected_bibliography) *selected_bibliography = std::move(selected);
        } catch (const Error& e) {
            add(true, "Bibliotheca/referencias.bib", e.what(), "bibliografia");
        }
        std::vector<bib::Record> cited;
        for (const auto& key : keys)
            if (!refs.at(key).retired()) cited.push_back(refs.at(key));
        try {
            for (const auto& [key, states] :
                 bib::all_source_states(w, p, cited, rigor || selected_bibliography != nullptr))
                for (const auto& state : states)
                    if (state.current && state.state != "íntegra" && state.state != "ausente")
                        add(state.state != "sem SHA-256 registrado", "Bibliotheca/referencias.bib",
                            "@" + key + ": " + bib::source_sentence(state), "integridade da fonte");
        } catch (const Error&) {
            add(true, "Bibliotheca/referencias.bib", "Não foi possível conferir a integridade das fontes citadas.",
                "integridade da fonte");
        }
    }
    if (used_keys) *used_keys = keys;
    // What the texts bring from elsewhere (SCR-005): a note not classified, a pinned version with a newer one, and a
    // result whose experiment did not run or changed since.
    std::vector<investigatio::Experiment> experiments;
    try {
        experiments = investigatio::experiments(w, p);
    } catch (const Error&) {}
    for (const Transclusion& x : compiled.transclusions) {
        if (!x.problem.empty()) continue;  // already said by the compilation, at its line
        const std::string call = x.note.empty() ? x.target : x.note;
        if (!x.note.empty() && x.epistemic != "confirmado")
            add(false, x.from,
                x.epistemic == "nao-classificada" || x.epistemic.empty()
                    ? "Nota " + x.note + " sem estado epistêmico: confirme-a (notae estado " + x.note +
                          " confirmado) antes de submeter."
                    : "Nota " + x.note + " com estado " + x.epistemic + ": revise a fundamentação antes de submeter.",
                "estado epistêmico", x.line);
        if (!x.version.empty() && !x.newer.empty())
            add(false, x.from,
                call + " fixada em " + x.version +
                    (x.newer == "atual"     ? "; o texto mudou depois"
                     : x.newer == "ausente" ? "; o original não existe mais"
                                            : "; há " + x.newer) +
                    ". Para trazer o atual: scriptorium transclusao atualiza " + x.from + " " + std::to_string(x.line) +
                    ".",
                "transclusão fixada", x.line);
        const std::string prefix = "Investigatio/experimentos/";
        if (x.version.empty() && text::starts_with(x.target, prefix)) {
            const std::string id =
                text::upper(x.target.substr(prefix.size(), x.target.find('/', prefix.size()) - prefix.size()));
            for (const investigatio::Experiment& e : experiments)
                if (text::upper(e.id) == id) {
                    if (e.active.empty() && e.status != "executado")
                        add(false, x.from,
                            x.target + ": " + e.id + " está " + e.status + "; o resultado não vem de uma execução.",
                            "resultado", x.line);
                    else if (investigatio::currency(w, p, e).stale())
                        add(false, x.from, x.target + ": o resultado mudou desde a execução " + e.active + ".",
                            "resultado", x.line);
                }
        }
    }
    // The glossary (SCR-002): a definition no call uses, a term without definition, an abbreviation of two terms.
    std::map<std::string, std::vector<const Term*>> by_abbreviation;
    for (const Term& t : compiled.glossary) {
        if (t.uses == 0 && !t.include)
            add(false, std::string(kGlossary),
                "Definição não utilizada: " + t.term + ". Chame-a com [[gls:" + t.id + "]], ou marque :INCLUIR: t.",
                "glossário", t.line);
        if (t.definition.empty())
            add(false, std::string(kGlossary), "Termo sem definição: " + t.term + ".", "glossário", t.line);
        if (!t.abbreviation.empty()) by_abbreviation[text::plain(t.abbreviation)].push_back(&t);
    }
    for (const auto& [key, list] : by_abbreviation)
        if (list.size() > 1) {
            std::vector<std::string> names;
            for (const Term* t : list) names.push_back(t->term);
            add(false, std::string(kGlossary),
                "Sigla ambígua: " + list.front()->abbreviation + " é de " + text::join(names, " e de ") + ".",
                "sigla ambígua", list[1]->line);
        }
    // What the person marked as still without evidence: always said, never accepted; under rigor it stops.
    for (const Pending& pending : compiled.pending)
        add(false, pending.path, pending.text.empty() ? "Afirmação marcada como pendente." : pending.text,
            "pendência de fundamentação", pending.line);
    if (compiled.repeated_footnotes)
        add(false, work.file, "Rodapé com chamadas repetidas: exportação restrita a Org nesta versão.", "rodapé");
    if (compiled.inline_footnotes)
        add(false, work.file, "Rodapés inline preservados em Org, sem numeração no leitor.", "rodapé");
    if (chapters && sections) add(false, work.file, "A obra mistura capítulos de livro e seções de artigo.", "formato");
    if (!drafts.empty())
        add(false, work.file,
            text::count(long(drafts.size()), "texto ainda não está pronto", "textos ainda não estão prontos") + ": " +
                text::join(drafts, ", ") + ".",
            "estado");
    // The decisions of the person, then rigor.
    std::map<std::string, std::string> accepted;
    if (const files::Loaded l = files::load(safe(w, p, acceptances_file(work)), 1u << 20); !l.missing()) {
        bool read = false;
        if (l.ok()) try {
                const Json j = Json::parse_strict(l.bytes);
                if (const Json* list = j.find("aceites");
                    j.str("formato") == kAcceptances && list && list->kind() == Json::Kind::Array) {
                    read = j.num("versao_formato", 0) <= 1;
                    for (const Json& x : list->items()) {
                        const auto id = x.str("id");
                        const auto reason = text::trim(x.str("motivo"));
                        if (id.size() != 8 || reason.empty() || !accepted.emplace(id, reason).second) read = false;
                    }
                    if (!read) accepted.clear();
                }
            } catch (const std::exception&) {}
        if (!read)
            add(false, acceptances_file(work),
                "Os aceites desta obra não puderam ser lidos: os avisos aparecem como se não tivessem sido aceitos.",
                "aceites");
    }
    for (Finding& f : out) {
        f.id = finding_id(f);
        if (f.critical) continue;
        if (const auto it = accepted.find(f.id); it != accepted.end() && f.category != "pendência de fundamentação") {
            f.accepted = true;
            f.reason = it->second;
        } else if (rigor && rigorous(f.category)) {
            f.critical = true;
        }
    }
    // What stops first, then what is to be looked at, then what was accepted; in the order found within each.
    const auto rank = [](const Finding& f) { return f.critical ? 0 : f.accepted ? 2 : 1; };
    std::stable_sort(out.begin(), out.end(), [&](const Finding& x, const Finding& y) { return rank(x) < rank(y); });
    return out;
}
}  // namespace works
   // namespace
std::vector<Finding> audit(const Workspace& w, const std::string& p, const Work& work) {
    return audit(w, p, work, false);
}
std::vector<Finding> audit(const Workspace& w, const std::string& p, const Work& work, bool rigor) {
    return audit_compiled(w, p, work, compile(w, p, work_address(work.slug)), rigor);
}
void accept(const Workspace& w, const std::string& p, const Work& work, const Finding& f, const std::string& reason,
            const std::string& author) {
    if (f.critical) throw Error("Um crítico não se aceita: resolva-o. " + f.detail);
    if (text::trim(reason).empty()) throw Error("Informe o motivo do aceite.");
    if (f.category == "pendência de fundamentação")
        throw Error(
            "Uma pendência de fundamentação se resolve no texto: tire a linha #+PENDENTE quando houver a fonte.");
    const std::string file = safe(w, p, acceptances_file(work));
    const files::Loaded before = files::load_for_change(file);
    Json top = before.missing() ? Json::object().set("formato", std::string(kAcceptances)).set("aceites", Json::array())
                                : Json::parse_strict(before.bytes);
    const Json* list = top.find("aceites");
    if (top.str("formato") != kAcceptances || !list || list->kind() != Json::Kind::Array)
        throw Error("Aceites da auditoria ilegíveis: " + acceptances_file(work) + ".");
    if (top.num("versao_formato", 0) > 1)
        throw Error("Os aceites em " + acceptances_file(work) +
                    " são de um Studium mais novo: este os lê, mas não os altera.");
    Json kept = Json::array();
    for (const Json& x : list->items())
        if (x.str("id") != f.id) kept.push(x);
    kept.push(Json::object()
                  .set("id", f.id)
                  .set("categoria", f.category)
                  .set("arquivo", f.path)
                  .set("detalhe", f.detail)
                  .set("motivo", reason)
                  .set("por", author)
                  .set("em", iso_now()));
    top.set("versao_formato", 1).set("aceites", std::move(kept));
    files::make_directories(files::parent(file));
    files::replace(file, top.dump(2) + "\n", before);
}
std::vector<Material> library(const Workspace& w, const std::string& p) {
    std::vector<Material> out;
    for (const auto& i : dicionario::catalogue(w, p).items)
        if (i.usable && !i.insertion.empty()) out.push_back({i.id, i.type, i.title, i.path, i.insertion});
    return out;
}

}  // namespace studium::scriptorium
