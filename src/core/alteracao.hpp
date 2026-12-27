// Every change of data ends here (ARCHITECTURE, Regras do código): a project of an older version gets its origin at
// its first change, and the change becomes a version when the project has history and recording is automatic.
#pragma once
#include <string>
#include <string_view>
#include <vector>

#include "core/command.hpp"

namespace studium {

// The paths are relative to the project. Throws when the change was written but its version could not be.
void record_change(const Context& context, std::string_view message, const std::vector<std::string>& paths);

}  // namespace studium
