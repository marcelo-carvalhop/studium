#pragma once
#include <string_view>
#include <utility>
namespace studium::embedded {
using File = std::pair<std::string_view, std::string_view>;
extern const File kFiles[];
extern const unsigned kCount;
std::string_view find(std::string_view path);  // empty when unknown
}
