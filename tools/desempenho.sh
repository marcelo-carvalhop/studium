#!/usr/bin/env bash
# Medidas de escala (ORD-008, QUA-011): um espaço sintético com N documentos por projeto, sem dado de ninguém, e o
# tempo e a memória da busca com o índice frio (refeito do zero), morno (nada mudou) e depois de um arquivo
# alterado. O espaço fica numa pasta temporária, apagada no fim.
#
#   bash tools/desempenho.sh                       build/studium, 1000 e 10000 documentos
#   bash tools/desempenho.sh build/studium 500     outro binário, outra quantidade
set -euo pipefail
bin=$(realpath "${1:-build/studium}")
shift || true
counts=("$@")
[[ ${#counts[@]} -gt 0 ]] || counts=(1000 10000)
[[ -x "$bin" ]] || { echo "desempenho: $bin não é executável" >&2; exit 1; }
command -v /usr/bin/time >/dev/null || { echo "desempenho: falta /usr/bin/time (pacote time)" >&2; exit 1; }
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
export HOME="$work/casa" XDG_CACHE_HOME="$work/cache" GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_SYSTEM=/dev/null
export STUDIUM_AGORA=2027-03-22T13:42
unset XDG_STATE_HOME XDG_CONFIG_HOME XDG_DATA_HOME
mkdir -p "$HOME"

# Palavras de um vocabulário fixo: os mesmos documentos a cada execução.
words=(sincronização relógio barramento prioridade identificador arbitragem quadro mestre escravo deriva
       latência tolerância falha nó rede veicular medição bancada protocolo oscilador cristal fase dados taxa)
measure() {  # rótulo, comando...: segundos e pico de memória
    local label=$1
    shift
    /usr/bin/time -f "%e %M" -o "$work/tempo" "$@" >/dev/null 2>&1 || true
    read -r seconds kb < "$work/tempo"
    printf '  %7s s %7s MB  %s\n' "$seconds" "$(awk "BEGIN{printf \"%.1f\", $kb/1024}")" "$label"
}

printf 'Studium: %s\nMáquina: %s, %s núcleos\n\n' "$("$bin" --version)" "$(uname -m)" "$(nproc)"
for n in "${counts[@]}"; do
    root="$work/espaco-$n"
    export STUDIUM_HOME=$root
    "$bin" iniciar --autor "Pessoa Sintética" --editor true >/dev/null
    "$bin" projeto novo "Escala $n" --id escala >/dev/null
    notes="$root/Proiecta/escala/Notae/Sinteticas"
    mkdir -p "$notes"
    for ((i = 1; i <= n; i++)); do
        {
            printf '#+TITLE: Documento sintético %d\n#+DATE: 2027-03-%02d\n#+FILETAGS: :grupo%d:\n\n' \
                "$i" $((i % 28 + 1)) $((i % 10))
            for ((l = 0; l < 30; l++)); do
                printf '%s %s %s termo%d linha %d\n' "${words[(i + l) % 24]}" "${words[(i * 7 + l) % 24]}" \
                    "${words[(i * 13 + l * 3) % 24]}" $((i % 997)) "$l"
            done
        } > "$notes/doc-$i.org"
    done
    echo "$n documentos ($(du -sh "$notes" | cut -f1) de texto):"
    "$bin" -p escala indice reconstroi | sed 's/^/  /'
    measure "índice refeito do zero" "$bin" -p escala indice reconstroi
    found=$("$bin" -p escala busca "termo500 linha" --limite 50 | wc -l)
    measure "busca, índice morno ($found linhas)" "$bin" -p escala busca "termo500 linha" --limite 50
    measure "busca com filtros" "$bin" -p escala busca "etiqueta:grupo3 desde:2027-03-20 deriva" --limite 50
    measure "busca sem resultado" "$bin" -p escala busca "palavra-que-nao-existe"
    echo "alterado e lido de novo" >> "$notes/doc-1.org"
    measure "busca depois de um arquivo alterado" "$bin" -p escala busca "alterado e lido"
    measure "STU190 desenhada com a busca" "$bin" tela 190 -p escala --tamanho 120x36 --teclas "t,e,r,m,o,5,0,0"
    size=$(du -k "$XDG_CACHE_HOME/studium/indice" | tail -1 | cut -f1)
    printf '  %9s %7s MB  índice em disco\n\n' "" "$(awk "BEGIN{printf \"%.1f\", $size/1024}")"
    rm -rf -- "$root" "$XDG_CACHE_HOME"
done
