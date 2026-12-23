#!/usr/bin/env bash
# Gera um espaço de trabalho de teste com um executável antigo do Studium, para os testes de compatibilidade
# (tests/fixtures/compat). Uso:
#
#   bash tools/fixtures.sh <versão> <executável> <pasta de saída>
#
# Tudo é sintético: casa falsa, autoria "Pessoa de Teste", relógio fixo, nenhuma chave nem configuração de quem
# executa. Os comandos que a versão não conhece falham e são ignorados; o que cada versão gravou fica no espaço.
set -u
version=$1
binary=$(readlink -f "$2")
out=$(readlink -f "$3")
[ -x "$binary" ] || { echo "Executável não encontrado: $2" >&2; exit 1; }
work=$(mktemp -d /tmp/studium-fixture-XXXXXX)
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/casa" "$out"
export HOME="$work/casa" XDG_CONFIG_HOME= XDG_DATA_HOME= XDG_CACHE_HOME= XDG_RUNTIME_DIR=
export GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_SYSTEM=/dev/null TZ=UTC+3 LANG=C.UTF-8 NO_COLOR=1
export STUDIUM_AGORA=2027-03-22T13:42 STUDIUM_EDITOR=true STUDIUM_SSH="$work/ssh"
unset STUDIUM_HOME STUDIUM_PROJETO SSH_AUTH_SOCK
root="$work/Pesquisa"
p=compat
s() { "$binary" --root "$root" "$@" </dev/null >>"$work/log.txt" 2>&1 || echo "falhou: $*" >>"$work/log.txt"; }

s iniciar --autor "Pessoa de Teste"
s config define instituicao "Universidade de Teste"
s projeto novo "Estudo de compatibilidade" --id $p --natureza tcc --entrega 2027-06-30 --marcos \
  --orientacao "Orientação de Teste" --pergunta "Os dados de $version abrem nas versões novas?"
s agenda nova "Reunião de orientação" 2027-03-24 14:00 -p $p
s agenda nova "Ler a bibliografia" 2027-03-25 -p $p
s nota nova "Leitura inicial" -p $p
printf 'Fonte sintética da versão %s.\n' "$version" >"$work/fonte.txt"
s referencia nova "Relógios lógicos" --chave lamport1978 --arquivo "$work/fonte.txt" --autor "Lamport, Leslie" \
  --data 1978 -p $p
s notae nova "Nota de método" --id metodo --texto "O método mede o desvio." -p $p
s investigatio objetivo novo "Medir o desvio" -p $p
s investigatio hipotese nova "O desvio é limitado" --objetivo O01 -p $p
s scriptorium nova "Introdução" -p $p
s memoria novo "Qual a taxa do CAN clássico?" --resposta "Até 1 Mbit/s." -p $p
s praesentatio novo "Relatório parcial" --data 05/04/2027 -p $p
s diario nova "Primeira página" --data 2027-03-21
s versao registra "Estado de $version" -p $p
# A second project, sent to the Lixeira where the version has one.
s projeto novo "Projeto excluído" --id excluido
s projeto exclui excluido --confirmar

# Unknown fields that a later version must keep.
python3 - "$root/Proiecta/$p/project.json" <<'EOF'
import json, sys
path = sys.argv[1]
with open(path, encoding="utf-8") as f:
    data = json.load(f)
data["campo_de_teste"] = {"origem": "fixture", "preservar": True}
with open(path, "w", encoding="utf-8") as f:
    json.dump(data, f, ensure_ascii=False)
    f.write("\n")
EOF
s versao registra "Campo desconhecido" -p $p

printf '%s\n' "$version" >"$root/.versao-da-fixture"
cp "$work/log.txt" "$out/$version.log"
tar --sort=name --owner=0 --group=0 --numeric-owner -C "$work" -czf "$out/$version.tar.gz" Pesquisa
echo "$out/$version.tar.gz"
