#pragma once
#include <string>
#include <string_view>
#include <vector>
namespace studium::csv {
using Rows = std::vector<std::vector<std::string>>;
Rows parse(std::string_view raw);
std::string org(const Rows& rows);
}  // namespace studium::csv
