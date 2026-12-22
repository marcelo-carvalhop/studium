#!/usr/bin/env bash
# Redesenha as figuras de docs/telas a partir do próprio programa.
# uso: tools/telas.sh [caminho do studium]
set -euo pipefail
here="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
bin=${1:-$here/build/studium}
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
env -u STUDIUM_AGORA -u STUDIUM_HOME -u STUDIUM_PROJETO bash "$here/tools/demo.sh" "$work/Studium" "$bin"
export STUDIUM_HOME="$work/Studium" STUDIUM_AGORA=2027-03-22T13:42 STUDIUM_EDITOR=nvim
out="$here/docs/telas"
mkdir -p "$out"
figure() {  # nome código tamanho [teclas]
    "$bin" tela "$2" -p "${P-tcc}" --tamanho "$3" --formato svg ${4:+--teclas "$4"} | sed "s#$work#~#g" > "$out/$1.svg"
    echo "docs/telas/$1.svg"
}
figure stu100-visao-geral 100 120x36
figure stu100-operacoes 100 120x36 "tab,j,j,d"
figure stu100-80x24 100 80x24
figure lancador 100 120x36 ":,texto:agenda"
figure stu160-agenda 160 120x36
figure stu162-dia dia/2027-03-18 120x36
figure stu140-estrutura 140 120x36
figure stu141-nova-secao 141 120x36
figure stu144-transcricao 144 120x36
figure stu145-leitura Scriptorium/fundamentacao-teorica.org 120x36
figure stu110-modulo 110 120x36
figure stu111-nova 111 120x36
figure stu112-ficha referencia/exemplo 120x36
figure stu113-edicao referencia-alterar/exemplo 120x36
figure stu114-historico referencia-historico/exemplo 120x36
figure stu116-estilos 116 120x36
figure stu117-auditoria 117 120x36
figure stu120-notae 120 120x36
figure stu121-nota-nova 121 120x36
figure stu122-nota-ficha nota-ficha/conferencia-oscilador 120x36
figure stu123-nota-alterar nota-alterar/conferencia-oscilador 120x36
figure stu124-nota-historico 124 120x36
figure stu126-nota-tarefas 126 120x36
figure stu180-versoes 180 120x36
figure stu090-ajuda 090 120x36
first="$("$bin" versao lista -p tcc | awk -F'\t' '/efeito do período/{print $1}')"
figure stu182-versao "versoes/$first" 120x36
# Fora de um projeto
unset P
plain() { "$bin" tela "$2" --tamanho "$3" --formato svg ${4:+--teclas "$4"} | sed "s#$work#~#g" > "$out/$1.svg"; echo "docs/telas/$1.svg"; }
plain stu000-inicio 000 120x36
plain stu001-novo-projeto 001 120x36 "texto:Protocolos de consenso para robótica móvel,tab,tab,right,right,right,tab,tab,tab,tab,tab,tab,tab,tab,tab,tab,tab,texto:30 set"
