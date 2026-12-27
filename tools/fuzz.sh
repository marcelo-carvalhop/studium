#!/usr/bin/env bash
# Fuzzing dos leitores do Studium: libFuzzer com AddressSanitizer e UndefinedBehaviorSanitizer (clang).
# Cada alvo recebe bytes quaisquer e não pode travar, vazar memória, ler fora dos limites nem lançar outra
# exceção que não studium::Error. Os achados ficam em build/fuzz/achados/<alvo>.
#
#   bash tools/fuzz.sh                 todos os alvos, 60 s cada
#   bash tools/fuzz.sh tar 300         um alvo, 5 minutos
#   bash tools/fuzz.sh --lista         os alvos
set -euo pipefail
cd "$(dirname "$0")/.."
targets=(json tar manifesto org bibtex csv datas texto teclas resultados agenda limpeza)
if [[ "${1:-}" == "--lista" ]]; then printf '%s\n' "${targets[@]}"; exit 0; fi
which=${1:-todos}
seconds=${2:-60}
cxx=${CXX:-$(command -v clang++-18 || command -v clang++ || true)}
[[ -n "$cxx" ]] || { echo "fuzz: clang++ não encontrado (sudo apt install clang libclang-rt-dev)" >&2; exit 1; }
build=${STUDIUM_FUZZ_BUILD:-build/fuzz}
flags="-g -O1 -fno-omit-frame-pointer -fsanitize=fuzzer-no-link,address,undefined -fno-sanitize-recover=undefined"
generator=()
command -v ninja >/dev/null && generator=(-G Ninja)
cmake -S . -B "$build" "${generator[@]}" -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_CXX_COMPILER="$cxx" \
    -DCMAKE_CXX_FLAGS="$flags" -DSTUDIUM_FUZZ=ON -DSTUDIUM_TESTS=OFF -DSTUDIUM_STATIC_RUNTIME=OFF >/dev/null
[[ "$which" == todos ]] && chosen=("${targets[@]}") || chosen=("$which")
for t in "${chosen[@]}"; do cmake --build "$build" --target "fuzz_$t" -j"${STUDIUM_JOBS:-$(nproc)}" >/dev/null; done

# Sementes: exemplos válidos, para que o fuzzer comece de dentro do formato.
seeds="$build/sementes"
mkdir -p "$seeds"/{json,tar,manifesto,org,bibtex,csv,datas,texto,teclas,resultados,agenda,limpeza}
cp -n tests/fuzz/sementes/*.json "$seeds/json/" 2>/dev/null || true
cp -n tests/fuzz/sementes/*.json "$seeds/manifesto/" 2>/dev/null || true
cp -n tests/fuzz/sementes/*.org "$seeds/org/" 2>/dev/null || true
cp -n templates/*.org "$seeds/org/" 2>/dev/null || true
cp -n tests/fuzz/sementes/*.bib tests/fuzz/sementes/*.csv "$seeds/bibtex/" 2>/dev/null || true
cp -n tests/fuzz/sementes/*.csv "$seeds/csv/" 2>/dev/null || true
cp -n tests/fuzz/sementes/resultados.json tests/fuzz/sementes/*.csv "$seeds/resultados/" 2>/dev/null || true
cp -n tests/fuzz/sementes/datas.txt tests/fuzz/sementes/filtros.txt tests/fuzz/sementes/datas/* "$seeds/datas/" 2>/dev/null || true
cp -n tests/fuzz/sementes/tar/* "$seeds/tar/" 2>/dev/null || true  # python3 -I tools/sementes.py refaz estas
cp -n tests/fuzz/sementes/*.org "$seeds/texto/" 2>/dev/null || true
cp -n tests/fuzz/sementes/*.ics "$seeds/agenda/" 2>/dev/null || true
for zone in America/Sao_Paulo Europe/Berlin UTC; do
    [[ -f "/usr/share/zoneinfo/$zone" ]] && cp -n "/usr/share/zoneinfo/$zone" "$seeds/agenda/${zone//\//-}.tzif" 2>/dev/null || true
done
cp -n tests/fuzz/sementes/figura.* "$seeds/limpeza/" 2>/dev/null || true
cp -n docs/telas/*.svg "$seeds/limpeza/" 2>/dev/null || true
printf '\x1b[A\x1b[1;5C\x1b[<0;10;5M\x1b[200~colado\x1b[201~\x1bOP\x1b[15~é' > "$seeds/teclas/sequencias"
if command -v tar >/dev/null && [[ ! -e "$seeds/tar/copia.tar" ]]; then
    work=$(mktemp -d)
    mkdir -p "$work/p/Notae/Acervo" "$work/p/studium"
    printf '{"formato":"studium-copia"}\n' > "$work/p/studium/manifesto.json"
    printf '#+TITLE: Nota\n\nTexto com acento: ação.\n' > "$work/p/Notae/Acervo/nota-com-um-nome-bem-longo-para-pedir-um-cabecalho-pax-ao-tar-do-sistema.org"
    (cd "$work/p" && tar --format=pax -cf - studium Notae) > "$work/copia.tar"
    { printf '\x07'; cat "$work/copia.tar"; } > "$seeds/tar/copia.tar"
    rm -rf "$work"
fi

status=0
for t in "${chosen[@]}"; do
    corpus="$build/corpus/$t"
    found="$build/achados/$t"
    mkdir -p "$corpus" "$found"
    echo "fuzz: $t, ${seconds} s"
    if ! "$build/tests/fuzz/fuzz_$t" "$corpus" "$seeds/$t" -max_total_time="$seconds" -timeout=10 \
         -rss_limit_mb=2048 -max_len=65536 -artifact_prefix="$found/" -print_final_stats=1 2> "$build/$t.log"; then
        echo "fuzz: $t encontrou um problema; veja $build/$t.log e $found/" >&2
        # Hosted runners discard their filesystem. Keep the failure summary and reproducer in the job log as well.
        tail -n 100 -- "$build/$t.log" >&2 || true
        status=1
    fi
    # Some failures happen before libFuzzer writes its final statistics. Do not stop checking other readers.
    grep -E "stat::number_of_executed_units|stat::peak_rss_mb" "$build/$t.log" | sed 's/^/      /' || true
done
exit $status
