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
export STUDIUM_SSH="$work/ssh-demonstracao"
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
figure stu143-composicao-final 143 120x36
figure stu147-obras 147 120x36
figure stu107-copia 107 120x36
figure stu103-ficha 103 120x36
figure stu141-nova-secao 141 120x36
figure stu144-transcricao 144 120x36
figure stu145-leitura Scriptorium/fundamentacao-teorica.org 120x36
figure stu110-modulo 110 120x36
figure stu111-nova 111 120x36
figure stu112-ficha referencia/exemplo 120x36
figure stu113-edicao referencia-alterar/exemplo 120x36
figure stu114-historico referencia-historico/exemplo 120x36
figure stu116-estilos 116 120x36
# A pasta de downloads de uma pessoa de exemplo: a escolha de arquivo (STU118) nunca mostra a de quem gera as figuras.
baixados="$work/casa/Downloads"
mkdir -p "$baixados/Artigos"
printf '%%PDF-1.4\n' > "$baixados/Davis_2007_Controller_Area_Network_(CAN)_schedulability_analysis_Refuted_revisited_and_revised (1).pdf"
printf '@article{tindell1995,\n  title={Calculating CAN message response times},\n  year={1995}\n}\n' > "$baixados/citations-20270322.bib"
printf '%%PDF-1.4\n' > "$baixados/s41586-023-06647-8.pdf"
printf 'Anotações da reunião.\n' > "$baixados/anotacoes-reuniao.txt"
touch -d "2027-03-22 10:02" "$baixados"/Davis_*
touch -d "2027-03-21 18:30" "$baixados/citations-20270322.bib"
touch -d "2027-03-20 09:00" "$baixados/s41586-023-06647-8.pdf"
touch -d "2027-03-12 16:40" "$baixados/anotacoes-reuniao.txt" "$baixados/Artigos"
HOME="$work/casa" figure stu118-importar 118 120x36
figure stu117-auditoria 117 120x36
figure stu120-notae 120 120x36
figure stu121-nota-nova 121 120x36
figure stu122-nota-ficha nota-ficha/conferencia-oscilador 120x36
figure stu123-nota-alterar nota-alterar/conferencia-oscilador 120x36
figure stu124-nota-historico 124 120x36
figure stu126-nota-tarefas 126 120x36
figure stu150-memoria 150 120x36
figure stu151-cartao-novo 151 120x36
figure stu154-revisao 154 120x36 "space"
figure stu155-cartao 155 120x36
figure stu170-praesentatio 170 120x36
figure stu171-pacote-novo 171 120x36
figure stu172-composicao pacote/pauta-da-reuniao-de-abril 120x36
figure stu175-previa previa/relatorio-parcial-de-progresso 120x36
figure stu180-versoes 180 120x36
figure stu186-recentes 186 120x36
figure stu090-ajuda 090 120x36
figure stu091-ajuda-tela 143 120x36 F1
# A version from the middle of the project: older than the 50 that `versao lista` shows by default.
first="$("$bin" versao lista -p tcc --limite 1000 | awk -F'\t' '/efeito do período/{print $1; exit}')"
[[ -n "$first" ]] || { echo "telas: a versão de exemplo de STU182 não foi encontrada no projeto de demonstração" >&2; exit 1; }
figure stu182-versao "versoes/$first" 120x36
# Fora de um projeto
unset P
plain() { "$bin" tela "$2" --tamanho "$3" --formato svg ${4:+--teclas "$4"} | sed "s#$work#~#g" > "$out/$1.svg"; echo "docs/telas/$1.svg"; }
plain stu000-inicio 000 120x36
plain stu030-diarium 030 120x36 "j,j"
plain stu031-entrada-nova 031 120x36
plain stu032-materiais diario-materiais/2027-03-22.org 120x36
plain stu035-entrada diario-entrada/2027/2027-03-21-sobre-o-tempo-de-lamport.org 120x36
plain stu036-agenda-pessoal 036 120x36
plain stu030-busca 030 120x36 "b,texto:lamport,enter"
plain stu033-levar diario-levar/2027-03-22.org 120x36 "tab,right"
plain stu008-copias 008 120x36
plain stu025-protecao 025 120x36
plain stu020-configuracao 020 120x36
plain stu026-chaves 026 120x36
plain stu010-operacoes 010 120x36
plain stu001-novo-projeto 001 120x36 "texto:Protocolos de consenso para robótica móvel,tab,tab,tab,tab,tab,tab,tab,tab,tab,tab,tab,tab,texto:30 set"
