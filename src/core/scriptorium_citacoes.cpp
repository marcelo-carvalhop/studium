// What the texts of the Scriptorium cite, for the Bibliotheca's choice by citation (BIB-007): what referencia
// exporta and referencia auditoria take with --citadas, --documento and --obra. Only bracketed citations and the
// common LaTeX commands are read (core/markup); a work that takes parts of texts is compiled to know what it holds.
#include <algorithm>

#include "base/files.hpp"
#include "base/text.hpp"
#include "core/markup.hpp"
#include "core/scriptorium.hpp"

namespace studium::scriptorium {

bib::Citations citations(const Workspace& w, const std::string& project, const Arguments& a) {
    bib::Citations out;
    std::set<std::string>& cited = out.keys;
    const std::string root = w.project_path(project);
    std::vector<std::string> docs;
    if (a.has("documento")) {
        if (!text::starts_with(a.get("documento"), "Scriptorium/"))
            throw UsageError("O documento fica em Scriptorium/.");
        docs.push_back(a.get("documento"));
    } else if (a.has("obra")) {
        const Work wk = work(w, project, a.get("obra"));
        const bool anchored = std::any_of(wk.sections.begin(), wk.sections.end(),
                                          [](const Section& s) { return s.included && fragment_address(s.path); });
        if (anchored) {
            const Manuscript m = compile(w, project, work_address(wk.slug));
            if (m.error) throw Error("Obra com erros de compilação; confira a auditoria.");
            for (const auto& b : m.blocks) {
                if (b.kind == Kind::Text || b.kind == Kind::Heading || b.kind == Kind::Verse || b.kind == Kind::Quote ||
                    b.kind == Kind::Table)
                    for (const auto& k : markup::cited_keys(b.content, false)) cited.insert(k);
                if (b.kind == Kind::Figure)
                    for (const auto& k : markup::cited_keys(b.figure.caption + " " + b.figure.source, false))
                        cited.insert(k);
            }
            out.notes.push_back(text::count(cited.size(), "chave citada", "chaves citadas") + " na obra compilada.");
        } else
            for (const auto& sec : wk.sections)
                if (sec.included && manuscript_path(sec.path)) docs.push_back(sec.path);
    } else
        for (const auto& d : w.documents(project, "Scriptorium")) docs.push_back(d.path);
    for (const std::string& d : docs) {
        const std::string ext = files::extension(d);
        const files::Loaded l = files::load(files::safe(root, d), 2u << 20);
        if (!l.ok()) {
            if (a.has("documento")) throw Error("Documento não encontrado: " + d + ".");
            continue;
        }
        for (const std::string& k : markup::cited_keys(l.bytes, ext == ".tex")) cited.insert(k);
    }
    if (!a.has("obra") || !docs.empty() || out.notes.empty())
        out.notes.push_back(text::count(cited.size(), "chave citada", "chaves citadas") + " em " +
                            text::count(docs.size(), "documento", "documentos"));
    return out;
}

}  // namespace studium::scriptorium
