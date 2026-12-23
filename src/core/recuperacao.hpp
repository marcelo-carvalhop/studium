// Operations interrupted in the middle: a transaction whose process ended between its first rename and its last,
// or before it began moving anything. Each one is listed with what it was, when, and what happened to each file;
// `recuperacao resolve` finishes it or undoes it, once confirmed, and the private log says what was done.
// Nothing here is ever cleaned up by age or by a process number alone: only an operation whose lock is free.
#pragma once
#include <string>
#include <vector>

#include "app/commands.hpp"
#include "core/workspace.hpp"

namespace studium::recuperacao {

// "1 operação interrompida: studium recuperacao lista", or "" when there is none (or the folder cannot be read).
// In the interface, it points to the screen of the operations (=010) instead.
std::string notice(const Workspace& w, bool interface = false);
std::vector<Command> commands();

}  // namespace studium::recuperacao
