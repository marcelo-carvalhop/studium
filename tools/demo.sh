#!/usr/bin/env bash
# Cria um espaço de demonstração, com agenda e versões em várias datas.
# uso: tools/demo.sh <diretório novo> [caminho do studium]
# depois: STUDIUM_AGORA=2027-03-22T13:42 studium --root <diretório>
set -euo pipefail
root=${1:?informe um diretório novo}
bin=${2:-studium}
[[ -e "$root" ]] && { echo "Já existe: $root" >&2; exit 1; }
export STUDIUM_HOME=$root GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_SYSTEM=/dev/null
at() { export STUDIUM_AGORA=$1; }
put() { mkdir -p "$(dirname "$P/$1")"; cat > "$P/$1"; }
s() { "$bin" "$@" >/dev/null; }

at 2027-02-01T09:10
s iniciar --autor "Marina Duarte" --editor "nvim"
s config define instituicao "Instituto de Engenharia Elétrica"
s config define programa "Engenharia Eletrônica"
s projeto novo "IoT sobre CAN FD: sincronização lógica em redes veiculares" --id tcc --natureza tcc --entrega 30/06/2027 --marcos \
  --orientacao "Prof. Dr. Heitor Valadares" --pergunta "Qual é o menor desvio de relógio que uma rede CAN FD heterogênea consegue garantir sob falha de um nó?" \
  --resumo "Protocolo de sincronização para sensores veiculares de baixo custo, avaliado em bancada com três nós CAN FD de fabricantes diferentes e injeção de falhas no mestre de tempo." --palavras "CAN FD; sincronização; tolerância a falhas" --area "Redes embarcadas"
P=$root/Proiecta/tcc
at 2027-02-03T21:40
put Bibliotheca/referencias.bib <<'BIB'
@article{lamport1978time,
  author  = {Leslie Lamport},
  title   = {Time, Clocks, and the Ordering of Events in a Distributed System},
  journal = {Communications of the ACM},
  year    = {1978}
}
@article{tindell1995calculating,
  author  = {Ken Tindell and Alan Burns and Andy Wellings},
  title   = {Calculating Controller Area Network (CAN) Message Response Times},
  journal = {Control Engineering Practice},
  year    = {1995}
}
@article{davis2007controller,
  author  = {Robert I. Davis and Alan Burns and Reinder J. Bril and Johan J. Lukkien},
  title   = {Controller Area Network (CAN) Schedulability Analysis: Refuted, Revisited and Revised},
  journal = {Real-Time Systems},
  year    = {2007}
}
BIB
s versao registra "Bibliotheca: referências iniciais" -p tcc
# Managed references below are expressly synthetic, not copies of the real articles.
put Bibliotheca/Anexos/fonte-demonstracao.txt <<'TXT'
Documento sintético para demonstrar a Bibliotheca, sem publicação real.
TXT
s referencia nova "Protocolo experimental (demonstração)" --chave exemplo --arquivo "$P/Bibliotheca/Anexos/fonte-demonstracao.txt" --autor "Duarte, Marina" --data 2027-02-03 --etiquetas "metodologia, CAN FD" -p tcc
s referencia nota exemplo "Observação experimental" -p tcc
s referencia ensaio exemplo "Análise do protocolo" -p tcc
n() { at "$1"; s nota nova "$3" --modelo "$2" -p tcc; }
n 2027-02-04T20:15 fichamento "Relógios lógicos segundo Lamport"
n 2027-02-09T22:05 fichamento "Tempo de resposta em CAN"
n 2027-02-11T19:30 hipotese "Desvio limitado com mestre redundante"
n 2027-02-18T21:12 nota "Arbitragem e bit stuffing"
at 2027-02-19T23:01
for i in $(seq 1 46); do echo "O quadro de arbitragem $i ocupa o barramento conforme a prioridade do identificador." ; done >> "$P/Notae/arbitragem-e-bit-stuffing.org"
s versao registra "Notae: cálculo do pior caso com bit stuffing" -p tcc
n 2027-03-02T18:20 texto "Fundamentação teórica"
at 2027-03-03T22:47
cat >> "$P/Scriptorium/fundamentacao-teorica.org" <<'ORG'

* O tempo em sistemas distribuídos
A ordenação de eventos em um sistema distribuído não depende de um relógio global [cite:@lamport1978time].
Basta que cada processo mantenha um contador que respeite a relação /aconteceu antes/.

** Limites da ordenação lógica
Em redes de controle, a ordem parcial é insuficiente: o atuador precisa de um instante, e não apenas de uma sequência.
O atraso máximo de uma mensagem CAN pode ser calculado a partir da prioridade e da ocupação do barramento
[cite:@tindell1995calculating;@davis2007controller].

- O identificador define a prioridade.
- O pior caso ocorre quando todas as mensagens são liberadas juntas.
- A correção de 2007 altera o resultado para barramentos muito ocupados.
ORG
s versao registra "Scriptorium: seção sobre tempo em sistemas distribuídos" -p tcc
at 2027-03-08T20:30; s agenda conclui "$("$bin" agenda lista -p tcc | awk -F'\t' '/Revisão bibliográfica/{print $1}')" -p tcc
at 2027-03-10T21:15
n 2027-03-10T21:15 experimento "Medição de desvio com três nós"
at 2027-03-11T23:20
for i in $(seq 1 130); do echo "| $i | $((RANDOM % 90 + 10)) | us |"; done >> "$P/Investigatio/Experimentos/medicao-de-desvio-com-tres-nos.org"
s versao registra "Investigatio: primeira série de medições" -p tcc
at 2027-03-16T19:05; echo "O desvio cresce de forma linear até a ressincronização." >> "$P/Notae/arbitragem-e-bit-stuffing.org"; s versao registra "Notae: observação sobre o desvio" -p tcc
at 2027-03-18T22:30
for i in $(seq 1 22); do echo "A ressincronização a cada $((i*10)) ms reduz o desvio acumulado, ao custo de ocupação do barramento."; done >> "$P/Scriptorium/fundamentacao-teorica.org"
s versao registra "Scriptorium: efeito do período de ressincronização" -p tcc
at 2027-03-19T17:00
s agenda nova "Reunião de orientação" 24/03 14h --obs "Levar a primeira série de medições" -p tcc
s agenda nova "Comprar transceptores TJA1463" 19/03 -p tcc
s agenda nova "Fichamento de Davis et al. 2007" 26/03 -p tcc
s agenda nova "Ideia: usar o carimbo do controlador" 22/03 --nota -p tcc
s agenda nova "Submissão ao simpósio" 14/05 --marco -p tcc
at 2027-03-22T11:20
echo "Conferir a tolerância do cristal de 40 MHz antes da próxima medição." >> "$P/Notae/arbitragem-e-bit-stuffing.org"
s versao registra "Notae: tolerância do cristal" -p tcc
echo "Rever a figura 2." >> "$P/Scriptorium/fundamentacao-teorica.org"
at 2027-03-22T11:30
s notae nova "Conferência do oscilador" --id conferencia-oscilador --tipo tecnica --formato org --etiquetas "CAN FD, método" --texto "Verificar a tolerância do cristal antes da próxima medição." -p tcc
s notae nova "Hipótese de ressincronização" --id hipotese-ressincronizacao --tipo atomica --formato markdown --etiquetas "sincronização" --texto "Comparar o desvio por intervalo de heartbeat." -p tcc
s notae vincula conferencia-oscilador hipotese-ressincronizacao -p tcc
s notae tarefa conferencia-oscilador "Conferir a tolerância do cristal" --data 2027-03-29 --prazo -p tcc
s notae diario 2027-03-22 -p tcc
s notae estado hipotese-ressincronizacao hipotese --motivo "Ainda sem ensaio comparativo" -p tcc
s notae estado conferencia-oscilador em-verificacao --motivo "Aguardando medição" -p tcc
s notae versao salva conferencia-oscilador "Procedimento inicial" -p tcc
s notae indice "Métodos CAN FD" --id indice-metodos --filtro "etiqueta=CAN FD; estado=em-verificacao" -p tcc
s notae decisao "Aguardar medição antes de comparar métodos" --escolha revisar --motivo "Falta medir tolerância do cristal" --data 2027-03-22 --evidencia conferencia-oscilador -p tcc
at 2027-02-15T10:00
s projeto novo "Tolerância a falhas em barramentos de campo" --id artigo-falhas --natureza artigo --entrega 16/04/2027 --marcos --norma IEEE
at 2027-01-11T10:00
s projeto novo "Estudo de probabilidade" --id probabilidade --natureza livre
# As datas dos arquivos acompanham as versões, para que "alterado" faça sentido na demonstração.
unset STUDIUM_AGORA
for project in "$root"/Proiecta/*/; do
  ( cd "$project"; [[ -d .git ]] || exit 0
    git ls-files -z | while IFS= read -r -d '' file; do [[ -e "$file" ]] && touch -d "@$(git log -1 --format=%ct -- "$file")" "$file"; done
    find . -path ./.git -prune -o -type d -print0 | while IFS= read -r -d '' folder; do
      newest="$(git log -1 --format=%ct -- "$folder")"; touch -d "@${newest:-$(git log --reverse --format=%ct | head -1)}" "$folder"; done )
done
touch -d "2027-03-22 13:05" "$root/Proiecta/tcc/Scriptorium/fundamentacao-teorica.org"
