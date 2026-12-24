#!/usr/bin/env bash
# Compila o Studium sem CMake: basta um compilador de C++20.
# uso: tools/build.sh [diretório de saída]
set -euo pipefail
source_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
out="${1:-$source_dir/build}"
cxx="${CXX:-$(command -v g++ || command -v clang++ || true)}"
[[ -n "$cxx" ]] || { echo "Nenhum compilador de C++ encontrado. No Mint/Ubuntu: sudo apt install g++" >&2; exit 1; }
version="$(sed -n 's/^project(studium VERSION \([0-9.]*\).*/\1/p' "$source_dir/CMakeLists.txt")"
version="${version}$(sed -n 's/^set(STUDIUM_VERSION_SUFFIX "\([^"]*\)")/\1/p' "$source_dir/CMakeLists.txt")"
mkdir -p "$out/obj"
sh "$source_dir/tools/embed.sh" "$source_dir" "$out/generated"
flags=(-std=c++20 -O2 -ffunction-sections -fdata-sections -pthread "-DSTUDIUM_VERSION=\"$version\"" "-I$source_dir/src" "-I$out/generated")
# Link-time optimization with GCC: a little faster code for the executable people run. STUDIUM_LTO=0 turns it off.
lto=()
if [[ "${STUDIUM_LTO:-1}" != 0 ]] && "$cxx" --version 2>/dev/null | grep -qi "gcc\|g++\|free software"; then lto=(-flto=auto); fi
flags+=("${lto[@]}")
# Objects of other flags are not mixed with these.
if [[ "$(cat "$out/obj/.flags" 2>/dev/null)" != "${flags[*]}" ]]; then
    rm -f "$out"/obj/*.o
    echo "${flags[*]}" > "$out/obj/.flags"
fi
compile() {  # recompiles only what changed
    local cpp=$1 object
    object="$out/obj/$(echo "${cpp#"$source_dir"/}" | tr '/' '_').o"
    if [[ ! -e "$object" || -n "$(find "$source_dir/src" "$out/generated" \( -name '*.hpp' -o -path "$cpp" \) -newer "$object" -print -quit)" ]]; then
        "$cxx" "${flags[@]}" -c "$cpp" -o "$object"
    fi
}
jobs="${STUDIUM_JOBS:-$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 2)}"
pids=()
while IFS= read -r cpp; do
    compile "$cpp" &
    pids+=($!)
    while (( $(jobs -rp | wc -l) >= jobs )); do wait -n || exit 1; done
done < <(find "$source_dir/src" "$out/generated" -name '*.cpp' ! -name '_*' | sort)
for pid in "${pids[@]}"; do wait "$pid" || exit 1; done
link=(-pthread "${lto[@]}")
if [[ "$(uname)" == Linux ]]; then link+=(-Wl,--gc-sections -static-libstdc++ -static-libgcc -s); fi
"$cxx" "$out"/obj/*.o "${link[@]}" -o "$out/studium"
echo "$out/studium"
