// What a command is: its arguments, the context it runs in, what it reports as it goes and what it did. Every module
// declares its commands with these types; the registry that lists them all, finds one by name and parses a line is
// in app/commands. A change of data is recorded by record_change() (core/alteracao).
#pragma once
#include <atomic>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/json.hpp"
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

// How a command runs, besides what it does: declared with the command, read by the interface and the shell. The
// interface runs it in its own thread when `background` says so for the arguments given, with the message line
// following its steps (UI-CMD-011); STU010 can stop it when it is `cancellable`, and it then leaves everything as it
// was. In a script, the shell prints the message after a table only when it is a `summary` the result needs.
struct Course {
    std::function<bool(const Arguments&)> background = {};
    bool cancellable = false;
    bool summary = false;
};
inline bool always(const Arguments&) { return true; }  // a Course::background for a command that is always slow

struct Command {
    std::string_view name;       // "agenda nova"
    std::string_view aliases;    // "agenda new;agenda add"
    std::string_view arguments;  // "<assunto> <data> [hora]"
    std::string_view help;       // one sentence, no final period
    std::vector<Option> options;
    Scope scope = Scope::Everywhere;
    std::function<Result(Context&, const Arguments&)> run;
    Course course = {};

    bool needs_words() const { return arguments.find('<') != std::string_view::npos; }
};

}  // namespace studium
