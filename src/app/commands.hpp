// The command language. One registry serves the shell, the "Comando ===>" line, the help panel and
// the shell completion: a command added here exists in all of them.
#pragma once
#include <atomic>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/agenda.hpp"
#include "core/workspace.hpp"

namespace studium {

struct Arguments {
    std::vector<std::string> words;
    std::map<std::string, std::string, std::less<>> options;

    bool has(std::string_view name) const { return options.find(name) != options.end(); }
    std::string get(std::string_view name, std::string_view fallback = {}) const;
    std::string word(size_t i, std::string_view fallback = {}) const;
    std::string rest(size_t from = 0) const;  // remaining words, joined
};

// Where a slow command is (UI-CMD-011): the step it is on and, when it knows them, how many of how many are done.
// The command reports it from its own thread; the interface and the shell show the last report. A count, never an
// estimate: without a total there is no percentage.
struct ProgressReport {
    std::string step;          // "gravação dos arquivos", "conversão pelo Pandoc"
    long done = 0, total = 0;  // total 0: how many is not known
    int percent() const;       // -1 without a total
    std::string text() const;  // "gravação dos arquivos, 412 de 1.030 (40 %)"
};

struct Context {
    Workspace& workspace;
    std::string project;       // current project, or ""
    bool interactive = false;  // called from the interface
    // Set by the interface when the person cancels a slow command in course (STU010); a command that can stop in
    // the middle reads it between steps, and leaves everything as it was.
    const std::atomic<bool>* stop = nullptr;
    bool stopped() const { return stop && stop->load(); }
    // Set by the interface, and by the shell in a terminal, for a command that takes long. step() costs nothing
    // when no one listens.
    std::function<void(const ProgressReport&)> progress = {};
    void step(std::string what, long done = 0, long total = 0) const {
        if (progress) progress(ProgressReport{std::move(what), done, total});
    }

    std::string need_project() const;  // throws with instructions when there is none
};

// What a command did. The shell prints it; the interface shows the message and follows `open`.
struct Result {
    std::string message;
    std::vector<std::string> heads;  // table, for listings
    std::vector<std::vector<std::string>> rows;
    std::string text;                              // free text
    Json json;                                     // --json
    std::string open;                              // address for the interface: "tcc/agenda", "tcc/Notae/x.org"
    std::string edit;                              // absolute path to open in the editor
    std::string write;                             // Diarium file to open in the editor, outside any project
    std::string view;                              // source file for external viewer
    std::string view_reference;                    // record access only after opening succeeds
    std::optional<Arguments> notae_filter;         // filtered note catalogue navigation
    std::optional<Arguments> bibliography_filter;  // filtered catalogue navigation
    int line = 0;
    int status = 0;
    bool changed = false;
    bool quit = false;
    std::vector<std::string> view_command;
    int view_line = 0;
    bool view_background = false;
    // A completed check can report findings and retain a nonzero shell exit status.
    // This is not an execution failure: the interface can still show its report.
    bool findings = false;
    bool failed() const { return status != 0 && !findings; }
};

struct Option {
    std::string_view name;   // "modelo"
    std::string_view alias;  // "template" (v0.1.1) or ""
    std::string_view value;  // "<modelo>"; empty for a switch
    std::string_view help;
};

enum class Scope { Everywhere, Shell, Interface };

struct Command {
    std::string_view name;       // "agenda nova"
    std::string_view aliases;    // "agenda new;agenda add"
    std::string_view arguments;  // "<assunto> <data> [hora]"
    std::string_view help;       // one sentence, no final period
    std::vector<Option> options;
    Scope scope = Scope::Everywhere;
    std::function<Result(Context&, const Arguments&)> run;

    bool needs_words() const { return arguments.find('<') != std::string_view::npos; }
};

const std::vector<Command>& commands();
std::string_view command_group(const Command& command);  // first word, or "" for commands of a single word
// Longest match over the first words; `used` receives how many words named the command.
const Command* find_command(const std::vector<std::string>& words, size_t& used);
Arguments parse_arguments(const Command& command, const std::vector<std::string>& words);

// Records the change as a version, when the project has history and recording is automatic.
void record_change(const Context& context, std::string_view message, const std::vector<std::string>& paths);
// Why the interface cannot open here ("" when it can): no terminal on both ends, or one that cannot move the
// cursor (TERM empty or dumb).
std::string interface_refusal(bool terminal, std::string_view term);
// The loose objects from which a history is packed, as the setting "compactacao" says; 0 for manual.
int pack_threshold(const Workspace& workspace);

// What a command wrote that the system did not confirm on disk (files::take_unconfirmed), as a sentence; "" almost
// always. Said after the command's own message, never in place of it.
std::string unconfirmed_note();

// "Reunião com a orientação 23/12 14h" -> subject, date, time. The date and the time may come unquoted at the end.
struct QuickEntry {
    std::string title;
    std::optional<Date> date;
    std::optional<int> time;
    EntryKind kind = EntryKind::Task;  // "Reunião de orientação" is a meeting without anyone having to say so
};
QuickEntry parse_quick_entry(std::string_view input, Date today);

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

int run_shell(int argc, char** argv);  // entry point of the executable

}  // namespace studium
