// The shell: `studium <comando>` and, without one, the interface. The words become a command of the registry
// (app/commands), its result is printed, and what the command asks for the interface (open, edit) opens it.
#pragma once
#include <string>
#include <string_view>

namespace studium {

int run_shell(int argc, char** argv);  // entry point of the executable

// Why the interface cannot open here ("" when it can): no terminal on both ends, or one that cannot move the
// cursor (TERM empty or dumb).
std::string interface_refusal(bool terminal, std::string_view term);

}  // namespace studium
