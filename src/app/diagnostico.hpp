// What this Studium can do here, and what stops it (TUT-011): the program, the workspace, the terminal, the tools
// it calls and what depends on each, the editors, and what is pending. Reads only: it creates and changes nothing,
// installs nothing, and sends nothing anywhere.
#pragma once
#include <string>
#include <vector>

#include "app/commands.hpp"
#include "core/workspace.hpp"

namespace studium::diagnostico {

enum class Level { ok, warn, missing, error };
std::string_view label(Level l);  // "ok", "aviso", "indisponível", "erro"

struct Item {
    std::string group;  // "Programa", "Espaço", "Terminal", "Ferramentas", "Editores", "Pendências"
    std::string name;   // "Git", "Pandoc", "Espaço livre"
    Level level = Level::ok;
    std::string state;    // what was found: "2.43.0", "ausente", "0700"
    std::string affects;  // what depends on it: "versões", "importar BibTeX"
    std::string action;   // what to do, when something is not ok
};

std::vector<Item> run(const Workspace& w);
// The report as text, for a file the person sends to someone: paths of the home and of the workspace masked.
std::string report(const Workspace& w, const std::vector<Item>& items);

std::vector<Command> commands();

}  // namespace studium::diagnostico
