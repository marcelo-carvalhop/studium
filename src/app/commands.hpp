// The registry of commands. One registry serves the shell, the "Comando ===>" line, the help panel and the shell
// completion: a command added to a module's commands() exists in all of them. What a command is (its types) is in
// core/command; recording a change, in core/alteracao.
#pragma once
#include <string>
#include <string_view>
#include <vector>

#include "core/agenda.hpp"
#include "core/alteracao.hpp"
#include "core/command.hpp"

namespace studium {

const std::vector<Command>& commands();
std::string_view command_group(const Command& command);  // first word, or "" for commands of a single word
// Longest match over the first words; `used` receives how many words named the command.
const Command* find_command(const std::vector<std::string>& words, size_t& used);
Arguments parse_arguments(const Command& command, const std::vector<std::string>& words);

// The loose objects from which a history is packed, as the setting "compactacao" says; 0 for manual.
int pack_threshold(const Workspace& workspace);

// What a command wrote that the system did not confirm on disk (files::take_unconfirmed), as a sentence; "" almost
// always. Said after the command's own message, never in place of it.
std::string unconfirmed_note();

// Everything that can be opened by name: used by the launcher, the editors and `studium indice`.
struct Target {
    std::string kind;  // painel, comando, arquivo, tarefa, projeto
    std::string label;
    std::string detail;
    std::string address;  // argument of "ir"
    std::string file;     // relative to the project: what an editor opens
    int line = 0;
};
std::vector<Target> index_targets(const Workspace& workspace, std::string_view project);

// Every panel with an address. The launcher, "=160", "ir", the help and the tests read this table, and
// App::build() makes the panel. `below` is the panel that stays under it: the list of its module.
struct PanelName {
    int code;
    std::string_view word;
    std::string_view title;
    bool project;
    int below = 0;  // 0: the project overview
};
const std::vector<PanelName>& panel_names();
std::vector<std::string_view> command_groups(int code);  // the command groups of a screen: 112 has "referencia"
// The commands of what a screen shows (STU091): entries are a whole name or its first words.
std::vector<std::string_view> screen_commands(int code);
bool command_starts(std::string_view name, std::string_view entry);  // "scriptorium exemplaria lista", "scriptorium"
std::vector<const Command*> commands_of_screen(int code);            // resolved, in the order of the entries

}  // namespace studium
