// Installs the Emacs, Vim and Neovim integrations in the native package directories.
// The user's own configuration files are never opened: removing the integration is deleting a directory.
#pragma once
#include <string>
#include <string_view>
#include <vector>

#include "core/workspace.hpp"

namespace studium::editors {

struct Status {
    std::string name;       // emacs, vim, nvim
    std::string program;    // path of the executable, or ""
    std::string directory;  // where the integration goes
    bool installed = false;
    bool current = false;   // same files as this version
};

std::vector<Status> status();
std::string install(std::string_view name);  // returns what was done; throws Error
std::string remove(std::string_view name);

// Command line that opens a document at a line, with the integration loaded even if it is not installed.
std::vector<std::string> open_command(const std::vector<std::string>& editor, const std::string& path, int line);

}  // namespace studium::editors
