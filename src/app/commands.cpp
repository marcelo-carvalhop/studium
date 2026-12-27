#include "core/dicionario.hpp"
#include "core/exemplaria.hpp"
#include "base/sha256.hpp"
#include "app/commands.hpp"
#include "app/commands_interno.hpp"
#include "core/bibliotheca.hpp"
#include "core/conhecimento.hpp"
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
#include "core/diarium.hpp"
#include "core/planejamento.hpp"
#include "core/notae.hpp"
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
#include "core/matriz.hpp"

#include <algorithm>
#include <stdexcept>
#include <map>
#include <optional>
#include <ctime>
#include <cstdlib>

#include "app/app.hpp"
#include "app/session.hpp"
#include "base/files.hpp"
#include "base/text.hpp"
#include "base/transaction.hpp"
#include "embedded.hpp"

namespace studium {

std::string unconfirmed_note() {
    const std::vector<std::string> paths = files::take_unconfirmed();
    if (paths.empty()) return {};
    std::string more;
    if (paths.size() > 1)
        more = " e de mais " + text::count(static_cast<long>(paths.size() - 1), "arquivo", "arquivos");
    return "O sistema não confirmou a gravação de " + files::shorten(paths.front()) + more +
           " no disco; confira antes de desligar o computador.";
}

int pack_threshold(const Workspace& workspace) {
    const std::string chosen = workspace.setting("compactacao", "256");
    if (chosen == "manual") return 0;
    return chosen == "1024" ? 1024 : History::kPackAfter;
}

namespace detail {

Result say(std::string message) {
    Result r;
    r.message = std::move(message);
    return r;
}

Json entry_json(const Entry& e) {
    Json tags = Json::array();
    for (const std::string& t : e.tags) tags.push(t);
    return Json::object()
        .set("id", e.id)
        .set("title", e.title)
        .set("kind", kind_label(e.kind))
        .set("date", e.date.iso())
        .set("time", e.time ? format_time(*e.time) : "")
        .set("done", e.done)
        .set("relative", e.path)
        .set("line", e.line + 1)
        .set("note", e.note)
        .set("tags", tags);
}

Json project_json(const Context& c, const Project& p) {
    Agenda agenda(c.workspace.project_path(p.id));
    agenda.load();
    Json j = p.json();
    const Entry* delivery = agenda.delivery();
    j.set("delivery", delivery ? delivery->date.iso() : "");
    if (delivery) j.set("days_left", delivery->date - Moment::now().date);
    j.set("open_entries", agenda.open_count());
    j.set("late_entries", agenda.late_count(Moment::now().date));
    j.set("path", c.workspace.project_path(p.id));
    return j;
}

Date need_date(std::string_view s, Date today) {
    if (const auto d = Date::parse(s, today)) return *d;
    throw Error("Data não reconhecida: " + std::string(s) + ". Exemplos: 30/06/2027, 30 jun, sexta, +10d, +3s");
}

Entry need_entry(const Agenda& agenda, std::string_view id) {
    if (const Entry* e = agenda.find(id)) return *e;
    if (const auto o = agenda.occurrence(id)) return *o;  // a later date of a series
    throw Error("Entrada não encontrada: " + std::string(id) + ". Consulte: studium agenda lista");
}

Agenda open_agenda(const Context& c) {
    Agenda a(c.workspace.project_path(c.project));
    a.load();
    return a;
}

History open_history(const Context& c) {
    History h(c.workspace.project_path(c.project));
    h.load();
    return h;
}

// ------------------------------------------------------------------ general

// A command that core/conhecimento declares, for it needs a module above its own, goes back to its place: right
// after the one it follows in the help. One that follows nothing known is a mistake of the registry, and no command
// can be found until it is mended.
void place(std::vector<Command>& registered, conhecimento::Placed placed) {
    const auto at =
        std::find_if(registered.begin(), registered.end(), [&](const Command& c) { return c.name == placed.after; });
    if (at == registered.end())
        throw std::logic_error("registro: " + std::string(placed.command.name) + " segue " + std::string(placed.after) +
                               ", que não existe");
    registered.insert(at + 1, std::move(placed.command));
}

}  // namespace detail

const std::vector<Command>& commands() {
    static const std::vector<Command> all = [] {
        // The general commands first, in the order the help lists them, then each module's own.
        std::vector<Command> registered = project_commands();
        for (auto part : {agenda_commands(), version_commands(), workspace_commands()})
            registered.insert(registered.end(), part.begin(), part.end());
        auto extra = bib::commands();
        registered.insert(registered.end(), extra.begin(), extra.end());
        auto matrices = matriz::commands();
        registered.insert(registered.end(), matrices.begin(), matrices.end());
        auto note_commands = notae::commands();
        registered.insert(registered.end(), note_commands.begin(), note_commands.end());
        auto inv = investigatio::commands();
        registered.insert(registered.end(), inv.begin(), inv.end());
        auto manuscript = scriptorium::manuscript_commands();
        registered.insert(registered.end(), manuscript.begin(), manuscript.end());
        auto dictionary = dicionario::commands();
        registered.insert(registered.end(), dictionary.begin(), dictionary.end());
        auto editions = edicoes::commands();
        registered.insert(registered.end(), editions.begin(), editions.end());
        auto promotions = scriptorium::promotion_commands();
        registered.insert(registered.end(), promotions.begin(), promotions.end());
        auto scr = scriptorium::commands();
        registered.insert(registered.end(), scr.begin(), scr.end());
        auto review = revisao::commands();
        registered.insert(registered.end(), review.begin(), review.end());
        auto submissions = submissoes::commands();
        registered.insert(registered.end(), submissions.begin(), submissions.end());
        auto exemplars = exemplaria::commands();
        registered.insert(registered.end(), exemplars.begin(), exemplars.end());
        auto formatting = perfis::commands();
        registered.insert(registered.end(), formatting.begin(), formatting.end());
        auto memory = memoria::commands();
        registered.insert(registered.end(), memory.begin(), memory.end());
        auto communication = praesentatio::commands();
        registered.insert(registered.end(), communication.begin(), communication.end());
        auto diary = diarium::commands();
        registered.insert(registered.end(), diary.begin(), diary.end());
        auto copies = copia::commands();
        registered.insert(registered.end(), copies.begin(), copies.end());
        auto space = espaco::commands();
        registered.insert(registered.end(), space.begin(), space.end());
        auto keys = assinatura::commands();
        registered.insert(registered.end(), keys.begin(), keys.end());
        auto roles = credito::commands();
        registered.insert(registered.end(), roles.begin(), roles.end());
        auto trash = lixeira::commands();
        registered.insert(registered.end(), trash.begin(), trash.end());
        auto recovery = recuperacao::commands();
        registered.insert(registered.end(), recovery.begin(), recovery.end());
        auto backups = backup::commands();
        registered.insert(registered.end(), backups.begin(), backups.end());
        auto audit = integridade::commands();
        registered.insert(registered.end(), audit.begin(), audit.end());
        auto diagnosis = diagnostico::commands();
        registered.insert(registered.end(), diagnosis.begin(), diagnosis.end());
        auto operations = operacoes::commands();
        registered.insert(registered.end(), operations.begin(), operations.end());
        auto planning = planejamento::commands();
        registered.insert(registered.end(), planning.begin(), planning.end());
        auto index = indice::commands();
        registered.insert(registered.end(), index.begin(), index.end());
        auto own_keys = teclas::commands();
        registered.insert(registered.end(), own_keys.begin(), own_keys.end());
        for (conhecimento::Placed& placed : conhecimento::commands()) detail::place(registered, std::move(placed));
        return registered;
    }();
    return all;
}

std::string_view command_group(const Command& c) {
    const size_t space = c.name.find(' ');
    return space == std::string_view::npos ? std::string_view() : c.name.substr(0, space);
}

const Command* find_command(const std::vector<std::string>& words, size_t& used) {
    const Command* best = nullptr;
    used = 0;
    const auto consider = [&](const Command& c, std::string_view name) {
        const auto parts = text::split(name, ' ');
        if (parts.size() > words.size() || parts.size() <= used) return;
        for (size_t i = 0; i < parts.size(); ++i)
            if (text::plain(words[i]) != parts[i]) return;
        best = &c;
        used = parts.size();
    };
    for (const Command& c : commands()) {
        consider(c, c.name);
        if (!c.aliases.empty())
            for (const std::string& alias : text::split(c.aliases, ';')) consider(c, alias);
    }
    return best;
}

Arguments parse_arguments(const Command& command, const std::vector<std::string>& words) {
    Arguments out;
    bool literal = false;
    for (size_t i = 0; i < words.size(); ++i) {
        const std::string& w = words[i];
        if (literal || w.size() < 2 || w[0] != '-' || (w[1] >= '0' && w[1] <= '9')) {
            out.words.push_back(w);
            continue;
        }  // "-3d" is a date
        if (w == "--") {
            literal = true;
            continue;
        }
        std::string name = w == "-p" ? "projeto" : text::starts_with(w, "--") ? w.substr(2) : "";
        std::string value;
        bool attached = false;
        if (const size_t eq = name.find('='); eq != std::string::npos) {
            value = name.substr(eq + 1);
            name = name.substr(0, eq);
            attached = true;
        }
        name = text::plain(name);
        if (name == "json") {
            out.options["json"] = "";
            continue;
        }
        if (name == "project") name = "projeto";
        const Option* option = nullptr;
        for (const Option& o : command.options)
            if (!name.empty() && (o.name == name || o.alias == name)) option = &o;
        if (!option && name != "projeto") {
            throw UsageError("Opção desconhecida: " + w + ". Consulte: studium ajuda " + std::string(command.name));
        }
        const bool takes_value = !option || !option->value.empty();
        if (takes_value && !attached) {
            if (i + 1 >= words.size()) throw UsageError("Falta o valor de " + w + ".");
            value = words[++i];
        }
        out.options[option ? std::string(option->name) : name] = value;
    }
    if (command.needs_words() && out.words.empty()) {
        throw UsageError("Uso: studium " + std::string(command.name) + " " + std::string(command.arguments));
    }
    return out;
}

}  // namespace studium
