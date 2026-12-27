// The local audit of the Bibliotheca (STU117): sources, metadata, duplicates and the citations of the texts, without
// the network.
#include <map>
#include <set>

#include "base/files.hpp"
#include "base/text.hpp"
#include "core/bibliotheca.hpp"
#include "core/bibliotheca_interno.hpp"
#include "core/markup.hpp"

namespace studium::bib {
using namespace detail;

Audit audit(const Workspace& w, const std::string& project, const std::vector<BrokenAnchor>& anchors) {
    Audit out;
    auto records = list(w, project);
    auto r = w.project_path(project);
    std::map<std::string, const Record*> by_key;
    for (auto& rec : records) by_key[rec.key] = &rec;
    auto issue = [&](const Record& rec, std::string category, std::string detail) {
        out.issues.push_back({rec.key, std::move(category), std::move(detail), {}, true});
    };
    std::map<std::string, std::vector<SourceState>> states = all_source_states(w, project, records);
    // Only assess active or pending records. Retired records still participate in
    // citation checks, and duplicate candidates never trigger automatic edits.
    for (auto& rec : records) {
        if (rec.retired() || !rec.data.str("fundida_em").empty()) continue;
        if (const Json* e = rec.data.find("editorial"); e && e->is_object())
            issue(rec, "Editorial",
                  label_of_state(e->str("situacao")) + " registrada" + editorial_when(*e) +
                      ": confira antes de citar.");
        if (rec.legacy) {
            issue(rec, "Fonte", "Registro legado: fonte não vinculada.");
            continue;
        }
        // Every version is checked against its SHA-256 (BIB-006): the record keeps saying what came in.
        bool stated = false;
        for (const SourceState& s : states[rec.key])
            if (s.state != "íntegra") {
                issue(rec, "Fonte", source_sentence(s));
                stated = stated || s.current;
            }
        if (rec.missing && !stated) issue(rec, "Fonte", "Arquivo original ausente.");
        std::vector<std::string> empty;
        if (rec.get("title").empty()) empty.push_back("título");
        if (rec.get("author").empty() && rec.get("editor").empty() && rec.get("organization").empty() &&
            rec.get("institution").empty())
            empty.push_back("autoria");
        if (rec.get("date").empty()) empty.push_back("data");
        auto type = rec.get("type");
        if (type == "article" && rec.get("journal").empty()) empty.push_back("periódico");
        if ((type == "incollection" || type == "inproceedings") && rec.get("booktitle").empty())
            empty.push_back("obra/evento");
        if (type == "book" && rec.get("publisher").empty()) empty.push_back("publicador");
        if (type == "thesis" && rec.get("school").empty() && rec.get("institution").empty())
            empty.push_back("instituição");
        if (type == "webpage" && rec.get("url").empty()) empty.push_back("URL");
        if (!empty.empty()) issue(rec, "Metadados", "Conferir: " + text::join(empty, ", ") + ".");
        if (!rec.get("doi").empty()) try {
                normalize_doi(rec.get("doi"));
            } catch (const Error&) {
                issue(rec, "Identificador", "DOI com formato inválido.");
            }
        if (!rec.get("isbn").empty() && canonical_isbn(rec.get("isbn")).empty())
            issue(rec, "Identificador", "ISBN com formato ou dígito inválido.");
        if (!rec.get("pmid").empty()) try {
                pmid_id(rec.get("pmid"));
            } catch (const Error&) {
                issue(rec, "Identificador", "PMID com formato inválido.");
            }
    }
    // Duplicates, from one pass over the catalogue.
    for (const DuplicatePair& d : duplicate_pairs(records))
        for (const auto& [mine, other] : {std::pair{d.first, d.second}, std::pair{d.second, d.first}}) {
            const auto it = by_key.find(mine);
            if (it != by_key.end() && !it->second->retired())
                issue(*it->second, "Duplicata",
                      "Possível duplicata: " + other + " (" + d.reason + "). Confira com referencia funde.");
        }
    for (const BrokenAnchor& b : anchors)
        out.issues.push_back(
            {b.reference, "Âncora", "Nota " + b.note + ": " + b.why + ".", {}, by_key.count(b.reference) > 0});
    // Deliberately limited citation recognition: bracketed Org/Pandoc citations
    // and common LaTeX cite commands. No evaluation of macros, markup or PDF.
    std::map<std::string, std::set<std::string>> seen;
    for (const auto& doc : w.documents(project, "Scriptorium")) {
        const auto ext = files::extension(doc.path);
        if (ext != ".org" && ext != ".md" && ext != ".tex" && ext != ".markdown") continue;
        ++out.documents;
        constexpr size_t max_doc = 2 * 1024 * 1024;
        auto file = path(r, doc.path), body = files::read(file, max_doc);
        if (doc.size > max_doc || body.size() != doc.size) {
            out.complete = false;
            out.issues.push_back({{}, "Documento", "Não verificado: " + doc.path, doc.path, false});
            continue;
        }
        for (const std::string& key : markup::cited_keys(body, ext == ".tex")) {
            ++out.citations;
            seen[key].insert(doc.path);
        }
    }
    for (auto& [key, docs] : seen)
        for (const auto& doc : docs) {
            auto it = by_key.find(key);
            if (it == by_key.end())
                out.issues.push_back({key, "Citação", "Chave não cadastrada: " + doc, doc, false});
            else if (it->second->retired())
                out.issues.push_back({key, "Citação", "Referência retirada citada: " + doc, doc, true});
            else if (const std::string into = it->second->data.str("fundida_em"); !into.empty())
                out.issues.push_back(
                    {key, "Citação", "Chave incorporada em " + into + ", que a citação usa: " + doc, doc, true});
            else if (const Json* e = it->second->data.find("editorial");
                     e && e->is_object() && e->str("situacao") != "sem-informacao")
                out.issues.push_back({key, "Citação",
                                      "Referência com " + label_of_state(e->str("situacao")) + " citada: " + doc, doc,
                                      true});
            else if (it->second->missing && !it->second->legacy)
                out.issues.push_back({key, "Citação", "Referência sem fonte citada: " + doc, doc, true});
        }
    // Don't infer "unused" when part of the manuscript wasn't checked.
    if (out.complete && out.documents > 0)
        for (const auto& rec : records)
            if (!rec.retired() && rec.data.str("fundida_em").empty() && !seen.count(rec.key))
                issue(rec, "Uso", "Sem citação reconhecida no Scriptorium.");
    return out;
}

}  // namespace studium::bib
