#include "core/fundacao.hpp"

#include "base/date.hpp"
#include "base/error.hpp"
#include "base/files.hpp"
#include "base/json.hpp"
#include "base/text.hpp"
#include "core/agenda.hpp"
#include "core/catalog.hpp"
#include "core/origem.hpp"

namespace studium::fundacao {

Project create(const Workspace& w, const Draft& draft) {
    const Json cfg = w.config();
    Project p;
    p.title = single_line(draft.title, "Título");
    p.description = single_line(draft.description, "Resumo", 500, true);
    const std::string derived = text::slug(p.title);
    if (draft.id.empty() && derived.empty()) throw Error("Título: use ao menos uma letra ou número.");
    p.id = draft.id.empty() ? derived : check_id(draft.id);
    p.created = iso_now();
    p.raw = Json::object().set("composition_explicit", true);
    p.nature = draft.nature;
    p.area = single_line(draft.area, "Área", 160, true);
    p.institution = single_line(draft.institution, "Instituição", 160, true);
    p.department = single_line(draft.department, "Departamento", 160, true);
    p.programme = single_line(draft.programme, "Curso", 160, true);
    p.advisor = single_line(draft.advisor, "Orientação", 160, true);
    p.co_advisor = single_line(draft.co_advisor, "Coorientação", 160, true);
    p.question = single_line(draft.question, "Pergunta", 500, true);
    p.keywords = single_line(draft.keywords, "Palavras-chave", 300, true);
    p.citation = draft.citation;
    if (const std::string me = cfg.str("author"); !me.empty()) p.authors.push_back(me);
    const Date today = Moment::now().date;
    const Date start = draft.start.value_or(today);
    p.start = start.iso();
    if (draft.delivery && *draft.delivery < start) throw Error("Entrega final: a data é anterior ao início.");

    const std::string target = files::safe(w.root(), "Proiecta/" + p.id);
    const std::string taken = "Já existe um projeto com o identificador " + p.id + ". Nada foi substituído.";
    if (files::exists(target) || files::is_link(target)) throw Error(taken);
    // The project is made whole in a folder of its own beside the others, and renamed into place at the end:
    // a project that exists is complete, and a creation cut short leaves only a temporary that sweep() collects.
    files::make_directories(files::parent(target));
    const files::Temporary staging(files::parent(target));
    const std::string folder = staging.path();
    {
        for (const Module& m : kModules) files::make_directories(files::join(folder, m.name));
        for (const char* sub : {"Bibliotheca/Fichamentos", "Bibliotheca/Anexos", "Investigatio/Hipoteses",
                                "Investigatio/Experimentos", "Investigatio/Dados", "Agenda/Reunioes"}) {
            files::make_directories(files::join(folder, sub));
        }
        files::write_new(files::join(folder, "Bibliotheca/referencias.bib"), "% Referências deste projeto.\n");
        files::write_new(files::join(folder, "Agenda/agenda.org"),
                         "#+TITLE: Agenda — " + p.title +
                             "\n#+STUDIUM_VISIBILITY: private\n\n* Planejamento\n* Atividades\n");
        std::string readme =
            "#+TITLE: " + p.title + "\n#+AUTHOR: " + cfg.str("author") + "\n#+DATE: " + today.iso() + "\n";
        if (!p.keywords.empty()) readme += "#+KEYWORDS: " + p.keywords + "\n";
        readme += "#+BIBLIOGRAPHY: Bibliotheca/referencias.bib\n#+STUDIUM_VISIBILITY: private\n\n";
        readme += "* Contexto\n" + p.description + "\n\n* Problema\n" + p.question + (p.question.empty() ? "" : "\n");
        readme += "\n* Objetivos\n\n* Fundamentação teórica\n\n* Metodologia\n\n* Próximas atividades\n";
        files::write_new(files::join(folder, "projeto.org"), readme);
        files::write_atomic(files::join(folder, "project.json"), p.json().dump() + "\n", 0600);
        origem::begin(w, p, folder);  // who created it and when: never changed afterwards

        if (draft.delivery) {
            Agenda agenda(folder);
            const Nature* nature = p.nature.empty() ? &research_plan() : find_nature(p.nature);
            if (draft.milestones && nature) {
                for (const auto& [title, date] : suggested_milestones(*nature, start, *draft.delivery)) {
                    agenda.add({EntryKind::Milestone, std::string(title), date, {}, {}});
                }
            }
            agenda.add({EntryKind::Delivery,
                        std::string(nature ? nature->delivery : "Entrega final"),
                        *draft.delivery,
                        {},
                        {}});
        }
    }
    try {
        files::rename_new(folder, target);  // never over a project made there in the meantime
    } catch (const Error&) {
        if (files::exists(target) || files::is_link(target)) throw Error(taken);
        throw;
    }
    return p;
}

}  // namespace studium::fundacao
