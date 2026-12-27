// What crosses the modules of knowledge (docs/ARCHITECTURE.md, Camadas). The Bibliotheca, the Notae, the
// Investigatio, the Memoria and the Scriptorium form no cycle: each one sees only the ones below it. What one of them
// shows about a module above it is gathered here, where all of them are seen, and handed down to it as data: the
// anchors of the notes to the audit of the references, the citations of the texts to the export, the hypotheses,
// cards and promoted texts that lead to a note to the table of its links. The commands that need it keep their
// names and their places in the help.
#pragma once
#include <string>
#include <string_view>
#include <vector>

#include "core/command.hpp"
#include "core/notae.hpp"

namespace studium::conhecimento {

// What the Investigatio, the Memoria and the promotions of the Scriptorium say of the notes of a project.
notae::Outside outside(const Workspace&, const std::string& project);
// Every link of a note, with all of that: what STU127 shows and notae vinculos lists.
std::vector<notae::Link> link_table(const Workspace&, const std::string& project, const notae::Note&,
                                    bool other_projects = false);

// A command of a module that needs a module above it, with the command it follows in the help: the registry
// (app/commands) puts it there, so that the help, the reference and the manual list it where they always did.
struct Placed {
    std::string_view after;
    Command command;
};
std::vector<Placed> commands();

}  // namespace studium::conhecimento
