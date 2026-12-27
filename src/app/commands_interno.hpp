// What the files of the general commands share (app/commands_*.cpp): the parts of the registry and the small helpers
// they all use. Not for the panels nor the modules: they see app/commands.hpp.
#pragma once
#include <string>
#include <string_view>
#include <vector>

#include "app/commands.hpp"
#include "core/agenda.hpp"
#include "core/history.hpp"

namespace studium {

// The general commands, in the order the help lists them; commands() puts each module's own after them.
std::vector<Command> project_commands();    // app/commands_project: ir, projeto, nota, modelos, referencias, busca
std::vector<Command> agenda_commands();     // app/commands_agenda
std::vector<Command> version_commands();    // app/commands_versions: versao, comandos
std::vector<Command> workspace_commands();  // app/commands_workspace: editor, config, tutorial, ajuda, tela, sair

namespace detail {

Result say(std::string message);
Json entry_json(const Entry& e);
Json project_json(const Context& c, const Project& p);
Date need_date(std::string_view s, Date today);               // throws with examples
Entry need_entry(const Agenda& agenda, std::string_view id);  // an entry or a later date of a series; throws
Agenda open_agenda(const Context& c);
History open_history(const Context& c);

}  // namespace detail

}  // namespace studium
