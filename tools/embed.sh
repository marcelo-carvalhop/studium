#!/bin/sh
# Generates embedded.hpp/.cpp: templates and editor integrations live inside the binary.
# usage: tools/embed.sh <source dir> <output dir>
set -eu
src=$1
out=$2
mkdir -p "$out"
cat > "$out/embedded.hpp.tmp" <<'HPP'
#pragma once
#include <string_view>
#include <utility>
namespace studium::embedded {
using File = std::pair<std::string_view, std::string_view>;
extern const File kFiles[];
extern const unsigned kCount;
std::string_view find(std::string_view path);  // empty when unknown
}
HPP
if ! cmp -s "$out/embedded.hpp.tmp" "$out/embedded.hpp" 2>/dev/null; then mv "$out/embedded.hpp.tmp" "$out/embedded.hpp"; else rm "$out/embedded.hpp.tmp"; fi
{
    echo '#include "embedded.hpp"'
    echo 'namespace studium::embedded {'
    echo 'const File kFiles[] = {'
    (cd "$src" && find templates editors shell -type f ! -name '.*' ! -name '*.elc' 2>/dev/null | LC_ALL=C sort) | while IFS= read -r file; do
        printf '{"%s", std::string_view(R"STUDIUM~(' "$file"
        cat "$src/$file"
        printf ')STUDIUM~")},\n'
    done
    echo '};'
    echo 'const unsigned kCount = sizeof kFiles / sizeof kFiles[0];'
    echo 'std::string_view find(std::string_view path) {'
    echo '    for (const File& f : kFiles) if (f.first == path) return f.second;'
    echo '    return {};'
    echo '}'
    echo '}'
} > "$out/embedded.cpp.tmp"
if ! cmp -s "$out/embedded.cpp.tmp" "$out/embedded.cpp" 2>/dev/null; then mv "$out/embedded.cpp.tmp" "$out/embedded.cpp"; else rm "$out/embedded.cpp.tmp"; fi
