#!/usr/bin/env bash
# Alternativa quando CMake/CTest não estão instalados.
set -euo pipefail
src="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
out="${1:-$src/build}"
"$src/tools/build.sh" "$out"
mapfile -t objects < <(find "$out/obj" -name '*.o' ! -name 'src_main.cpp.o')
ar rcs "$out/libstudium.a" "${objects[@]}"
for n in base core panels design bibliotheca notae scriptorium investigatio; do
  "${CXX:-g++}" -std=c++20 -O2 -pthread -I"$src/src" -I"$out/generated" "-DSTUDIUM_SOURCE=\"$src\"" "-DSTUDIUM_BINARY=\"$out/studium\"" "$src/tests/test_$n.cpp" "$out/libstudium.a" -lutil -o "$out/test_$n"
  "$out/test_$n"
done
