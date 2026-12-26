#!/usr/bin/env bash
# Regera as capturas distribuídas no AppStream, sem usar os dados pessoais.
# Uso: bash tools/capturas-appstream.sh [binário]
set -euo pipefail
here="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
bin="$(realpath "${1:-$here/build/studium}")"
work="$(mktemp -d)"
trap 'rm -rf -- "$work"' EXIT
mkdir -p "$work/casa"
export HOME="$work/casa" XDG_CONFIG_HOME="$work/casa/.config" XDG_DATA_HOME="$work/casa/.local/share"
export GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_SYSTEM=/dev/null
env -u STUDIUM_AGORA -u STUDIUM_HOME -u STUDIUM_PROJETO bash "$here/tools/demo.sh" "$work/Studium" "$bin"
export STUDIUM_HOME="$work/Studium" STUDIUM_AGORA=2027-03-22T13:42 STUDIUM_EDITOR=nvim
export STUDIUM_SSH="$work/ssh-demonstracao"
unset STUDIUM_PROJETO NO_COLOR
export TERM=xterm-256color LC_ALL=C.UTF-8
capture() {
    local name=$1 address=$2
    shift 2
    "$bin" tela "$address" "$@" --tamanho 140x32 --formato svg |
        sed "s#$work#~#g" > "$work/$name.svg"
    inkscape --export-type=png --export-filename="$here/data/screenshots/$name.png" "$work/$name.svg"
}
capture stu100 100 -p tcc
capture stu110 110 -p tcc
capture stu143 143 -p tcc
capture stu145 Scriptorium/fundamentacao-teorica.org -p tcc --teclas j,j,j,j,j,j,j,j,j
capture stu027 027 --teclas i
