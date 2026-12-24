#!/bin/sh
# Deterministic byte embedding; Python is a build tool, not a runtime dependency.
set -eu
exec python3 - "$1" "$2" <<'PY'
import os
from pathlib import Path
import sys
import tempfile

source, output = map(Path, sys.argv[1:])
output.mkdir(parents=True, exist_ok=True)
header = """#pragma once
#include <string_view>
#include <utility>
namespace studium::embedded {
using File = std::pair<std::string_view, std::string_view>;
extern const File kFiles[];
extern const unsigned kCount;
std::string_view find(std::string_view path);
}
"""
# Fixed three-digit octal escapes cannot consume the next digit. Length is
# explicit, so a NUL byte, a quote, or a C++ raw-string delimiter stays literal.
def literal(data):
    def escaped(b):
        return chr(b) if 32 <= b <= 126 and b not in (34, 92, 63) else "\\%03o" % b
    return "\n".join('"' + "".join(escaped(b) for b in data[i:i+48]) + '"' for i in range(0, len(data), 48)) or '""'

entries = []
for directory in ("templates", "editors", "shell"):
    for root, dirs, files in os.walk(source / directory, followlinks=False):
        dirs[:] = sorted(d for d in dirs if not (Path(root) / d).is_symlink())
        for filename in files:
            if filename.startswith(".") or filename.endswith(".elc"):
                continue
            path = Path(root) / filename
            if path.is_symlink():
                raise ValueError(f"Recurso simbólico recusado: {path}")
            entries.append((os.fsencode(path.relative_to(source)), path.read_bytes()))
entries.sort()
lines = ['#include "embedded.hpp"', 'namespace studium::embedded {', 'const File kFiles[] = {']
for name, content in entries:
    lines.append(f"{{std::string_view({literal(name)}, {len(name)}), std::string_view({literal(content)}, {len(content)})}},")
lines += ['};', 'const unsigned kCount = sizeof kFiles / sizeof kFiles[0];',
          'std::string_view find(std::string_view path) {',
          '    for (const File& f : kFiles) if (f.first == path) return f.second;',
          '    return {};', '}', '}']
def replace(path, data):
    if path.exists() and path.read_bytes() == data:
        return
    with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as f:
        temp = Path(f.name)
        try:
            f.write(data)
            f.flush()
            os.fsync(f.fileno())
            os.replace(temp, path)
        finally:
            temp.unlink(missing_ok=True)
replace(output / "embedded.hpp", header.encode())
replace(output / "embedded.cpp", ("\n".join(lines) + "\n").encode())
PY
