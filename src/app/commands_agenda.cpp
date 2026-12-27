// The commands of the agenda of a project: agenda nova, lista, identifica, conclui, adia, remove, entrega.
#include "app/commands_interno.hpp"
#include "core/dicionario.hpp"
#include "core/exemplaria.hpp"
#include "base/sha256.hpp"
#include "app/commands.hpp"
#include "core/bibliotheca.hpp"
#include "core/copia.hpp"
#include "core/assinatura.hpp"
#include "core/credito.hpp"
#include "core/lixeira.hpp"
#include "app/diagnostico.hpp"
#include "app/operacoes.hpp"
#include "app/teclas.hpp"
#include "core/backup.hpp"
#include "core/integridade.hpp"
#include "core/recuperacao.hpp"
#include "core/espaco.hpp"
#include "core/settings.hpp"
#include "core/diarium.hpp"
#include "core/planejamento.hpp"
#include "core/notae.hpp"
#include "core/origem.hpp"
#include "core/perfis.hpp"
#include "core/revisao.hpp"
#include "core/scriptorium.hpp"
#include "core/edicoes.hpp"
#include "core/promocao.hpp"
#include "core/submissoes.hpp"
#include "core/investigatio.hpp"
#include "core/memoria.hpp"
#include "core/praesentatio.hpp"
#include "core/indice.hpp"

#include <algorithm>
#include <map>
#include <optional>
#include <ctime>
#include <cstdlib>

#include "app/app.hpp"
#include "app/editors.hpp"
#include "app/session.hpp"
#include "base/files.hpp"
#include "base/process.hpp"
#include "base/text.hpp"
#include "base/transaction.hpp"
#include "embedded.hpp"
#include "core/fundacao.hpp"

namespace studium {

namespace {

using namespace detail;

Result cmd_agenda_new(Context& c, const Arguments& raw) {
    Arguments a = raw;
    c.project = c.need_project();
    const Date today = Moment::now().date;
    const QuickEntry quick = parse_quick_entry(a.rest(), today);
    if (!quick.date) {
        const std::string last = a.words.empty() ? "" : a.words.back();
        if (last.find('/') != std::string::npos && last.find_first_not_of("0123456789/") == std::string::npos)
            throw Error("Data inexistente: " + last + ".");
        if (c.interactive) {
            Result r;
            r.open = c.project + "/novo-agendamento/" + a.rest();
            return r;
        }
        throw Error("Informe a data no fim. Exemplo: studium agenda nova \"Reunião de orientação\" 23/12 14h");
    }
    NewEntry e;
    e.title = quick.title;
    e.date = *quick.date;
    e.time = quick.time;
    e.kind = quick.kind;
    e.note = a.get("obs");
    for (const auto& [option, kind] : {std::pair{"marco", EntryKind::Milestone},
                                       {"reuniao", EntryKind::Meeting},
                                       {"nota", EntryKind::Note},
                                       {"entrega", EntryKind::Delivery}}) {
        if (a.has(option)) e.kind = kind;
    }
    // A series (AGE-001) and the plan of an activity (AGE-003, AGE-008), in the Org of the entry.
    std::string repeat;
    std::vector<std::pair<std::string, std::string>> properties;
    if (a.has("repete")) {
        const std::string every = a.get("intervalo", "1");
        if (every.empty() || every.size() > 3 || every.find_first_not_of("0123456789") != std::string::npos)
            throw UsageError("Intervalo da repetição: de 1 a 999.");
        repeat = repeater_for(a.get("repete"), std::stoi(every));
        if (e.kind == EntryKind::Delivery) throw Error("A entrega final não se repete.");
    }
    if (a.has("ate")) {
        if (repeat.empty()) throw UsageError("--ate é o fim de uma série: use com --repete.");
        const Date until = need_date(a.get("ate"), e.date);
        if (until < e.date) throw Error("A série termina antes de começar.");
        properties.emplace_back("REPETE_ATE", until.iso());
    }
    if (a.has("inicio")) {
        const Date start = need_date(a.get("inicio"), today);
        if (start > e.date) throw Error("O início vem antes do fim, " + e.date.br() + ".");
        properties.emplace_back("INICIO", start.iso());
    }
    if (a.has("duracao")) {
        if (!planejamento::duration_days(a.get("duracao")))
            throw UsageError("Duração: dias (5), semanas (2s) ou meses (1m).");
        properties.emplace_back("DURACAO", text::trim(a.get("duracao")));
    }
    {
        Agenda agenda = open_agenda(c);
        agenda.add(e, repeat, properties);
        // A series changes its date at each occurrence: it gets an :ID: at once, so that it keeps its name.
        if (!repeat.empty())
            for (const Entry& made : agenda.entries())
                if (made.path == Agenda::kFile && made.title == text::trim(e.title) && made.date == e.date &&
                    made.repeat == repeat && !made.written_id) {
                    agenda.set_properties(made, {{"ID", made.id}});
                    break;
                }
    }
    record_change(c, "Agenda: " + std::string(kind_label(e.kind)) + ", " + e.title + " (" + e.date.br() + ")",
                  {std::string(Agenda::kFile)});
    Result r = say("Agendado para " + e.date.br() + (e.time ? " às " + format_time(*e.time) : "") + ": " + e.title +
                   (repeat.empty() ? "." : ", " + rule_label(repeat) + "."));
    r.open = c.project + "/dia/" + e.date.iso();
    r.changed = true;
    return r;
}

Result cmd_agenda_list(Context& c, const Arguments& a) {
    c.project = c.need_project();
    const Agenda agenda = open_agenda(c);
    const Date today = Moment::now().date;
    Result r;
    r.heads = {"Id", "Data", "Hora", "Tipo", "Assunto", "Situação"};
    r.json = Json::array();
    for (const Entry& e : a.has("todas") ? agenda.entries() : agenda.upcoming(today)) {
        r.rows.push_back({e.id, e.date.br(), e.time ? format_time(*e.time) : "", std::string(kind_label(e.kind)),
                          e.title, ui::situation(e, today).text});
        r.json.push(entry_json(e));
    }
    r.open = c.project + "/agenda";
    return r;
}

Result cmd_agenda_done(Context& c, const Arguments& a) {
    c.project = c.need_project();
    Agenda agenda = open_agenda(c);
    const Entry e = need_entry(agenda, a.word(0));
    // A series asks which (AGE-001): this occurrence, which goes to the next date, or the whole series.
    if (!e.repeat.empty() && !e.done) {
        if (!a.has("ocorrencia") && !a.has("serie"))
            throw Error(e.title + " é uma série (" + rule_label(e.repeat) + "): --ocorrencia conclui a de " +
                        e.date.br() + " e passa à próxima; --serie encerra a série.");
        if (a.has("ocorrencia"))
            agenda.conclude_occurrence(e);
        else
            agenda.end_series(e);
        agenda.load();
        const Entry* now = agenda.find(e.id);
        const std::string what = a.has("serie")      ? "série encerrada"
                                 : now && !now->done ? "a próxima é " + now->date.br()
                                                     : "era a última";
        auto paths = notae::agenda_event(c.workspace.project_path(c.project), e, "Agenda: " + e.title + ", " + what);
        paths.push_back(e.path);
        record_change(c,
                      "Agenda: " + e.title + ", " +
                          (a.has("serie") ? "série encerrada" : "ocorrência de " + e.date.br() + " concluída"),
                      paths);
        Result r =
            say(e.title + ": " +
                (a.has("serie") ? "série encerrada." : "ocorrência de " + e.date.br() + " concluída; " + what + "."));
        r.changed = true;
        return r;
    }
    if (!e.occurrence_of.empty())
        throw Error("Conclua as ocorrências em ordem: a próxima de " + e.title + " é a da série " + e.occurrence_of +
                    ".");
    agenda.toggle_done(e);
    auto paths = notae::agenda_event(c.workspace.project_path(c.project), e,
                                     std::string(e.done ? "Agenda reaberta: " : "Agenda concluída: ") + e.title);
    paths.push_back(e.path);
    record_change(c, std::string("Agenda: ") + (e.done ? "reaberta, " : "concluída, ") + e.title, paths);
    Result r = say((e.done ? "Reaberta: " : "Concluída: ") + e.title + ".");
    r.changed = true;
    return r;
}

Result cmd_agenda_move(Context& c, const Arguments& a) {
    c.project = c.need_project();
    Agenda agenda = open_agenda(c);
    const Entry e = need_entry(agenda, a.word(0));
    // "+7d" counts from the date of the entry, not from today.
    const std::string where = a.rest(1);
    const Date date =
        need_date(where, !where.empty() && (where[0] == '+' || where[0] == '-') ? e.date : Moment::now().date);
    if (!e.repeat.empty() || !e.occurrence_of.empty()) {
        if (!a.has("ocorrencia") && !a.has("serie"))
            throw Error(e.title + " é uma série: --ocorrencia muda só a de " + e.date.br() +
                        "; --serie muda todas as próximas.");
        if (a.has("ocorrencia")) {
            // Only this one: it leaves the series (an exception, or the series goes to its next date) and becomes an
            // entry of its own on the new date, which says where it came from.
            const Entry series = e.occurrence_of.empty() ? e : need_entry(agenda, e.occurrence_of);
            NewEntry single{series.kind, series.title, date, series.time, "", series.deadline};
            agenda.add(single, "", {{"SERIE", series.id}, {"OCORRENCIA_DE", e.date.iso()}});
            agenda.load();
            const Entry again = need_entry(agenda, series.id);
            if (e.occurrence_of.empty()) {
                const auto next = next_of_series(again, again.date);
                if (next)
                    agenda.move(again, *next);
                else
                    agenda.end_series(again);
            } else {
                std::string skipped = again.prop("EXCECOES");
                agenda.set_properties(again, {{"EXCECOES", text::trim(skipped + " " + e.date.iso())}});
            }
            record_change(c, "Agenda: " + e.title + ", só a de " + e.date.br() + " para " + date.br(),
                          {series.path, std::string(Agenda::kFile)});
            Result r =
                say(e.title + ": só a de " + e.date.br() + " vai para " + date.br() + "; a série segue como era.");
            r.changed = true;
            return r;
        }
        if (!e.occurrence_of.empty())
            throw Error("Para mudar a série toda, use o identificador dela: " + e.occurrence_of + ".");
        // The whole series: its anchor moves by the same days, so every later date follows.
        if (const std::string anchor = e.prop("SERIE_INICIO"); !anchor.empty())
            if (const auto d = Date::parse(anchor, e.date))
                agenda.set_properties(e, {{"SERIE_INICIO", (*d + (date - e.date)).iso()}});
        agenda.load();
    }
    // A change of date keeps the first plan (AGE-006): the baseline is written the first time, never again, and
    // the replanning goes to the logbook with its reason.
    {
        const Entry now = need_entry(agenda, e.id);
        std::vector<std::pair<std::string, std::string>> base;
        if (now.prop("BASE_DATA").empty() && now.kind != EntryKind::Note && now.kind != EntryKind::Event)
            base.emplace_back("BASE_DATA", now.date.iso());
        if (!base.empty()) agenda.set_properties(now, base);
        agenda.load();
        const Moment m = Moment::now();
        const std::string reason = text::trim(a.get("motivo"));
        if (text::has_control(reason)) throw UsageError("Motivo: uma linha.");
        if (now.kind != EntryKind::Note && now.kind != EntryKind::Event)
            agenda.log(need_entry(agenda, e.id),
                       {"- Replanejado de " + now.date.br() + " para " + date.br() + " " +
                        org_stamp(m.date, m.minutes, '[') + (reason.empty() ? "" : ": " + reason)});
        agenda.load();
    }
    agenda.move(need_entry(agenda, e.id), date);
    auto paths = notae::agenda_event(c.workspace.project_path(c.project), e,
                                     "Agenda adiada: " + e.title + ", de " + e.date.br() + " para " + date.br());
    paths.push_back(e.path);
    record_change(c, "Agenda: " + e.title + ", de " + e.date.br() + " para " + date.br(), paths);
    Result r = say(e.title + ": nova data, " + date.br() + ".");
    r.changed = true;
    return r;
}

Result cmd_agenda_remove(Context& c, const Arguments& a) {
    c.project = c.need_project();
    Agenda agenda = open_agenda(c);
    const Entry e = need_entry(agenda, a.word(0));
    agenda.remove(e);
    auto paths = notae::agenda_event(c.workspace.project_path(c.project), e, "Agenda removida: " + e.title);
    paths.push_back(e.path);
    record_change(c, "Agenda: removida, " + e.title, paths);
    Result r = say("Removida: " + e.title + ".");
    r.changed = true;
    return r;
}

Result cmd_agenda_delivery(Context& c, const Arguments& a) {
    c.project = c.need_project();
    const Date date = need_date(a.rest(), Moment::now().date);
    const Project p = c.workspace.project(c.project);
    const Nature* n = find_nature(p.nature);
    open_agenda(c).set_delivery(date, n ? n->delivery : "Entrega final");
    record_change(c, "Agenda: entrega final em " + date.br(), {std::string(Agenda::kFile)});
    Result r = say("Entrega final em " + date.br() + ": " + remaining(date, Moment::now().date) + ".");
    r.changed = true;
    return r;
}

// Used by the editors, so that a date is understood the same way everywhere: `__data "30 jun"` -> <2027-06-30 qua>

}  // namespace

std::vector<Command> agenda_commands() {
    return {
        {"agenda nova",
         "agenda novo;agenda new;agendar",
         "<assunto> <data> [hora]",
         "Agenda uma tarefa, reunião, marco ou nota",
         {{"marco", "", "", "marco do cronograma"},
          {"reuniao", "", "", "reunião"},
          {"nota", "", "", "nota em uma data, sem estado de conclusão"},
          {"entrega", "", "", "entrega final"},
          {"obs", "", "<texto>", "observação"},
          {"repete", "", "<regra>", "diaria, semanal, mensal ou anual: uma série"},
          {"intervalo", "", "<n>", "a cada quantas; 1 por padrão"},
          {"ate", "", "<data>", "fim da série"},
          {"inicio", "", "<data>", "início planejado"},
          {"duracao", "", "<n>", "duração planejada: 5, 2s, 1m"}},
         Scope::Everywhere,
         cmd_agenda_new},

        {"agenda lista",
         "agenda list",
         "",
         "Lista o que está em aberto",
         {{"todas", "", "", "inclui as concluídas"}},
         Scope::Everywhere,
         cmd_agenda_list},

        {"agenda identifica",
         "",
         "<id>",
         "Atribui um identificador Org persistente a um compromisso",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             c.project = c.need_project();
             auto agenda = open_agenda(c);
             const auto id = a.word(0);
             const auto e = need_entry(agenda, id);
             if (e.id != id) throw Error("Informe o ID completo da entrada.");
             if (!e.prop("ID").empty() &&
                 std::count_if(agenda.entries().begin(), agenda.entries().end(),
                               [&](const Entry& x) { return x.prop("ID") == e.prop("ID"); }) > 1)
                 throw Error("ID Org repetido; confira os registros antes de atribuir o vínculo.");
             std::string persistent = e.id;
             if (!e.written_id) {
                 persistent =
                     "ag-" + sha256(e.path + "\n" + e.heading + "\n" + e.date.iso() + "\n" + std::to_string(e.line))
                                 .substr(0, 32);
                 if (std::any_of(agenda.entries().begin(), agenda.entries().end(),
                                 [&](const Entry& x) { return x.id == persistent || x.prop("ID") == persistent; }))
                     throw Error("Identificador já usado; confira a Agenda.");
                 agenda.set_properties(e, {{"ID", persistent}});
                 record_change(c, "Agenda: identificador persistente", {e.path});
             }
             Result r = say("ID persistente: " + persistent);
             r.changed = !e.written_id;
             r.json = Json::object().set("id", persistent);
             return r;
         }},

        {"agenda conclui",
         "agenda concluir;agenda done",
         "<id>",
         "Conclui ou reabre uma entrada",
         {{"ocorrencia", "", "", "numa série: só esta, e a série passa à próxima"},
          {"serie", "", "", "numa série: encerra a série"}},
         Scope::Everywhere,
         cmd_agenda_done},

        {"agenda adia",
         "agenda move;agenda adiar",
         "<id> <data>",
         "Muda a data; aceita +7d, +2s",
         {{"motivo", "", "<texto>", "por que muda; fica no registro"},
          {"ocorrencia", "", "", "numa série: só esta"},
          {"serie", "", "", "numa série: todas as próximas"}},
         Scope::Everywhere,
         cmd_agenda_move},

        {"agenda remove", "agenda remover", "<id>", "Remove uma entrada", {}, Scope::Everywhere, cmd_agenda_remove},

        {"agenda entrega", "", "<data>", "Define a data da entrega final", {}, Scope::Everywhere, cmd_agenda_delivery}};
}

}  // namespace studium
