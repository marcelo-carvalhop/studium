// The difference between two texts, line by line (NOT-004): what stayed, what left and what came, in the order of
// the texts, by the shortest edit (Myers, 1986). Lines are compared whole, as they are.
#pragma once
#include <string>
#include <string_view>
#include <vector>

namespace studium::diff {

struct Line {
    char op = ' ';   // ' ' the same in both, '-' only in the first, '+' only in the second
    int before = 0;  // 1-based line in the first text; 0 for an added line
    int after = 0;   // 1-based line in the second; 0 for a removed one
    std::string text;
};

// Beyond `limit` changes the texts are said to differ whole: every line of the first leaves, every line of the
// second comes. Notes are short; the limit keeps a pathological pair from taking the memory.
std::vector<Line> lines(std::string_view first, std::string_view second, int limit = 2000);

// Only the changes, each with up to `context` lines around it; "@@ -a,b +c,d @@" between the groups.
std::string unified(const std::vector<Line>& all, int context = 3);

}  // namespace studium::diff
