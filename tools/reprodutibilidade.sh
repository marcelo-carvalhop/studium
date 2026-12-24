#!/usr/bin/env bash
# Two independent source/build directories, same revision and exact toolchain.
# This validates the executable, not cross-distribution or .deb reproducibility.
set -euo pipefail
cd "$(dirname "$0")/.."
revision=$(git rev-parse --verify HEAD)
export LC_ALL=C TZ=UTC SOURCE_DATE_EPOCH
SOURCE_DATE_EPOCH=$(git show -s --format=%ct "$revision")
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
for name in a b; do
    mkdir "$work/$name"
    git archive "$revision" | tar -xf - -C "$work/$name"
    cmake -S "$work/$name" -B "$work/$name/build" \
      -DCMAKE_BUILD_TYPE=Release -DSTUDIUM_TESTS=OFF -DSTUDIUM_STATIC_RUNTIME=OFF \
      -DSTUDIUM_LTO=OFF -DSTUDIUM_STRIP_RELEASE=ON \
      "-DCMAKE_CXX_FLAGS=-ffile-prefix-map=$work/$name=. -fdebug-prefix-map=$work/$name=."
    cmake --build "$work/$name/build" -j"${STUDIUM_JOBS:-2}"
done
sha256sum "$work/a/build/studium" "$work/b/build/studium"
cmp -- "$work/a/build/studium" "$work/b/build/studium"
echo "Executáveis reproduzíveis para $revision com este toolchain."
