#!/usr/bin/env bash
# Create a deterministic tarball from an existing commit; never tag or publish.
# Usage: bash tools/release-fontes.sh [diretório-de-saída] [revisão]
set -euo pipefail
cd "$(dirname "$0")/.."
out=${1:-dist}
revision=$(git rev-parse --verify "${2:-HEAD}^{commit}")
mkdir -p -- "$out"
version=$(git show "$revision:CMakeLists.txt" | sed -n 's/^project(studium VERSION \([0-9.]*\).*/\1/p')
suffix=$(git show "$revision:CMakeLists.txt" | sed -n 's/^set(STUDIUM_VERSION_SUFFIX "\([^"]*\)").*/\1/p')
[[ "$version$suffix" =~ ^[0-9]+\.[0-9]+\.[0-9]+([.-][A-Za-z0-9.-]+)?$ ]] || { echo "Versão inválida no commit." >&2; exit 1; }
name="studium-$version$suffix-${revision:0:12}"
temporary=$(mktemp --tmpdir="$out" .studium-release-XXXXXX)
trap 'rm -f -- "$temporary"' EXIT
git archive --format=tar --prefix="$name/" "$revision" | gzip -n -9 > "$temporary"
mv -f -- "$temporary" "$out/$name.tar.gz"
(cd "$out" && sha256sum -- "$name.tar.gz" > "$name.SHA256SUMS")
printf '%s\n' "$out/$name.tar.gz" "$out/$name.SHA256SUMS"
