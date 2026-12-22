#!/usr/bin/env bash
# Formata o código C++ do Studium com o .clang-format do projeto.
# uso: tools/formata.sh            formata tudo
#      tools/formata.sh --conferir  só lista os arquivos fora do padrão (código de saída 1 se houver)
set -euo pipefail
source_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
format="${CLANG_FORMAT:-$(command -v clang-format-18 || command -v clang-format || true)}"
[[ -n "$format" ]] || { echo "clang-format não encontrado. No Mint/Ubuntu: sudo apt install clang-format" >&2; exit 1; }
mapfile -t sources < <(find "$source_dir/src" "$source_dir/tests" \( -name '*.cpp' -o -name '*.hpp' \) | sort)
if [[ "${1:-}" == "--conferir" ]]; then
    status=0
    for f in "${sources[@]}"; do
        if ! diff -q <("$format" --style=file "$f") "$f" >/dev/null; then echo "${f#"$source_dir"/}"; status=1; fi
    done
    exit $status
fi
"$format" --style=file -i "${sources[@]}"
