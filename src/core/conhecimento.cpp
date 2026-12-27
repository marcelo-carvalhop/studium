// What crosses the modules of knowledge: gathered here, from the modules that know it, and handed to the module that
// shows it. The work of each command stays in its module (bib::audit_report, notae::links); what is here is only
// what that module could not ask by itself.
#include "core/conhecimento.hpp"

#include <set>

#include "base/files.hpp"
#include "base/text.hpp"
#include "core/bibliotheca.hpp"
#include "core/investigatio.hpp"
#include "core/memoria.hpp"
#include "core/promocao.hpp"
#include "core/scriptorium.hpp"

namespace studium::conhecimento {

namespace {

void need_project(Context& c) { c.project = c.need_project(); }

// How the Bibliotheca finds what the texts cite, when --citadas, --documento or --obra asks: by the Scriptorium.
bib::Citing citing(const Context& c) {
    return [&c](const Arguments& a) { return scriptorium::citations(c.workspace, c.project, a); };
}

}  // namespace

notae::Outside outside(const Workspace& w, const std::string& project) {
    notae::Outside o;
    const std::string root = w.project_path(project);
    // The texts promoted from a note (C12-06): the comment in their header says which.
    for (const Document& d : w.documents(project)) {
        if (!scriptorium::manuscript_path(d.path)) continue;
        const files::Loaded l = files::load(files::join(root, d.path));
        if (!l.ok()) continue;
        try {
            if (const auto record = scriptorium::promotion_record(l.bytes)) o.promoted[d.path] = record->note;
        } catch (const Error&) {
            // The editorial provenance audit reports malformed records.
        }
    }
    try {
        for (const investigatio::Hypothesis& h : investigatio::hypotheses(w, project))
            for (const std::string& e : investigatio::evidences_of(w, project, h.id))
                if (text::starts_with(e, "nota:"))
                    o.into.push_back({e.substr(5), "", h.objective_record ? "evidência do objetivo" : "evidência",
                                      h.title, h.id, h.status});
    } catch (const Error&) {
        // an unreadable Investigatio is said by its own screens
    }
    try {
        std::set<std::string> seen;
        for (const memoria::Card& card : memoria::load(root).cards) {
            const std::string id = card.base.empty() ? card.id : card.base;
            if (!seen.insert(card.origin + "/" + id).second) continue;
            const std::vector<std::string> lines = text::lines(card.base.empty() ? card.question : card.text);
            o.into.push_back(
                {"", card.origin, "cartão", lines.empty() ? "" : text::clip(lines.front(), 60), id, "ativo"});
        }
    } catch (const Error&) {
        // an unreadable Memoria is said by its own screens
    }
    return o;
}

std::vector<notae::Link> link_table(const Workspace& w, const std::string& project, const notae::Note& n,
                                    bool other_projects) {
    return notae::link_table(w, project, n, outside(w, project), other_projects);
}

std::vector<Placed> commands() {
    return {
        {"referencia etiquetas",
         {"referencia nota",
          "",
          "<chave> <título>",
          "Cria nota vinculada",
          {{"abrir", "", "", "abre no editor"}},
          Scope::Everywhere,
          [](Context& c, const Arguments& a) { return notae::linked_note(c, a, false); }}},
        {"referencia nota",
         {"referencia ensaio",
          "",
          "<chave> <título>",
          "Cria ensaio vinculado",
          {{"abrir", "", "", "abre no editor"}},
          Scope::Everywhere,
          [](Context& c, const Arguments& a) { return notae::linked_note(c, a, true); }}},
        {"referencia leitura",
         {"referencia auditoria",
          "",
          "",
          "Verifica fontes, metadados, duplicatas e citações locais",
          {{"chaves", "", "<a,b,...>", "só estas referências"},
           {"citadas", "", "", "só as citadas nos textos do Scriptorium"},
           {"documento", "", "<arquivo>", "só as citadas neste texto"},
           {"obra", "", "<obra>", "só as citadas nos textos desta obra"},
           {"etiqueta", "", "<texto>", "só as com esta etiqueta"},
           {"autor", "", "<texto>", "autoria"},
           {"ano", "", "<AAAA>", "ano"},
           {"tipo", "", "<tipo>", "tipo documental"},
           {"leitura", "", "<estado>", "estado de leitura"}},
          Scope::Everywhere,
          [](Context& c, const Arguments& a) {
              need_project(c);
              const bib::Audit audit =
                  bib::audit(c.workspace, c.project, notae::broken_anchors(c.workspace, c.project));
              return bib::audit_report(c, a, audit, citing(c));
          },
          {.summary = true}}},
        {"referencia lista",
         {"referencia exporta",
          "",
          "<formato>",
          "Exporta BibTeX, BibLaTeX, RIS, CSL JSON, CSL ou CSV",
          {{"saida", "", "<caminho>", "arquivo em Bibliotheca/Exportacoes"},
           {"estilo", "", "<norma>", "estilo CSL"},
           {"planilha", "", "", "CSV para planilha: texto que pareça fórmula recebe ' na frente"},
           {"separador", "", "<,|;|tab>", "separador do CSV; vírgula se omitido"},
           {"retiradas", "", "", "inclui retiradas"},
           {"sem-fonte", "", "", "inclui fontes pendentes deliberadamente"},
           {"chaves", "", "<a,b,...>", "só estas referências"},
           {"citadas", "", "", "só as citadas nos textos do Scriptorium"},
           {"documento", "", "<arquivo>", "só as citadas neste texto"},
           {"obra", "", "<obra>", "só as citadas nos textos desta obra"},
           {"etiqueta", "", "<texto>", "só as com esta etiqueta"},
           {"autor", "", "<texto>", "autoria"},
           {"ano", "", "<AAAA>", "ano"},
           {"tipo", "", "<tipo>", "tipo documental"},
           {"leitura", "", "<estado>", "estado de leitura"}},
          Scope::Everywhere,
          [](Context& c, const Arguments& a) { return bib::export_references(c, a, citing(c)); },
          {.background = [](const Arguments& a) { return a.word(0) == "csl"; }}}},
        {"referencia estilo instala",
         {"referencia fontes confere",
          "referencia confere-fontes",
          "[chave]",
          "Confere cada versão das fontes pelo SHA-256 registrado, e as âncoras das notas",
          {{"problemas", "", "", "mostra só o que não confere"}},
          Scope::Everywhere,
          [](Context& c, const Arguments& a) {
              need_project(c);
              return bib::check_sources(c, a, notae::broken_anchors(c.workspace, c.project));
          }}},
        {"notae relacoes",
         {"notae vinculos",
          "notae vínculos",
          "<nota>",
          "Os vínculos de uma nota, de entrada e de saída, com a situação de cada um",
          {{"todos", "", "", "também as relações escritas noutros projetos"}},
          Scope::Everywhere,
          [](Context& c, const Arguments& a) {
              need_project(c);
              return notae::links(c, a, outside(c.workspace, c.project));
          }}},
        {"notae vinculos",
         {"notae vinculos confere",
          "notae vínculos confere",
          "",
          "Órfãs, vínculos quebrados, âncoras alteradas, chamadas aninhadas e etiquetas",
          {},
          Scope::Everywhere,
          [](Context& c, const Arguments& a) {
              need_project(c);
              return notae::link_audit(c, a, outside(c.workspace, c.project));
          },
          {.summary = true}}},
    };
}

}  // namespace studium::conhecimento
