// External programs. Arguments go straight to exec: no shell ever interprets them.
#pragma once
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace studium::process {

struct Output {
    int code = -1;
    std::string out;
    std::string err;
    bool truncated=false;
    bool ok() const { return code == 0; }
};

using Environment = std::vector<std::pair<std::string, std::string>>;

std::string which(std::string_view name);                       // absolute path, or ""
std::vector<std::string> split_command(std::string_view line);  // 'emacs -nw' -> {"emacs", "-nw"}; throws on open quotes
Output capture(const std::vector<std::string>& argv, const Environment& extra = {}, std::string_view input = {}, size_t max_output = 0, const std::string& directory = {});
void background(const std::vector<std::string>& argv, const Environment& extra = {});
int foreground(const std::vector<std::string>& argv, const std::string& directory = {}, const Environment& extra = {});

}  // namespace studium::process
