// Submissions of a work (SCR-008): to whom, which files went in each round, what came back and what was answered.
// Each round keeps a frozen copy of the files, with their SHA-256: a new draft never changes what was submitted.
// The Studium sends nothing and writes to no one; that a round went out is what the person declares, when they say.
#pragma once
#include <vector>

#include "app/commands.hpp"

namespace studium::submissoes {

inline constexpr std::string_view kFolder = "Scriptorium/Submissoes";

std::vector<Command> commands();

}  // namespace studium::submissoes
