// The audit of the whole workspace (TUT-012) and the repairs that need no decision (TUT-013). The audit reads
// only; each finding has a stable code, a severity, the path, what it means and what to do. A source that does not
// match its SHA-256 says the file is not the one that was registered: never that someone did something.
#pragma once
#include <string>
#include <vector>

#include "app/commands.hpp"
#include "core/workspace.hpp"

namespace studium::integridade {

enum class Severity { info, warn, error };
std::string_view label(Severity s);  // "informação", "aviso", "erro"

struct Finding {
    std::string code;  // INT.BIB.FONTE.ALTERADA, stable between versions
    Severity severity = Severity::warn;
    std::string project;      // "" for the workspace
    std::string path;         // relative to the project (or to the workspace)
    std::string what;         // the fact
    std::string impact;       // what it affects
    std::string action;       // what to do
    bool repairable = false;  // integridade repara can do it, with no decision to take
};

// The whole workspace, or one project.
std::vector<Finding> verify(const Workspace& w, const std::string& project = {});

// Only what has one right answer and is derived from data the person keeps: referencias.bib remade from the
// records, temporaries of processes that ended. With `confirm` false, what would be done; repeated, nothing more.
struct Repair {
    std::vector<std::string> steps;  // one sentence each
    bool done = false;
};
Repair repair(Context& c, const std::string& project, bool confirm, const std::string& code = {});

std::vector<Command> commands();

}  // namespace studium::integridade
