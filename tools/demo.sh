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
# A chave SSH de demonstração fica ao lado do espaço, nunca na ~/.ssh de quem roda o script.
export STUDIUM_SSH="$(dirname "$root")/ssh-demonstracao"
s iniciar --autor "Marina Duarte" --editor "nvim"
s config define email "marina@exemplo.org"
# Uma segunda demonstração na mesma pasta usa a chave que a primeira criou.
if [[ -e "$STUDIUM_SSH/id_ed25519_studium" ]]; then s chave usa "$STUDIUM_SSH/id_ed25519_studium"; else s chave cria --sem-senha; fi
s config define instituicao "Instituto de Engenharia Elétrica"
s config define departamento "Departamento de Eletrônica e Sistemas"
s config define programa "Engenharia Eletrônica"
s projeto novo "IoT sobre CAN FD: sincronização lógica em redes veiculares" --id tcc --natureza tcc --norma ABNT --entrega 30/06/2027 --marcos \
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
# Investigatio: um objetivo, uma hipótese e um experimento executado, com os seus resultados.
at 2027-03-12T20:10
s investigatio objetivo novo "Caracterizar o desvio de relógio em CAN FD" -p tcc
s investigatio hipotese nova "O desvio permanece abaixo de 2 µs com mestre redundante" --objetivo O01 -p tcc
s investigatio experimento novo "Medição com três nós" --hipotese H01 --seed 42 -p tcc
put Investigatio/experimentos/exp01/entrada.csv <<'CSV'
valor
1.21
1.34
1.18
1.52
1.29
1.41
1.37
1.25
CSV
if command -v python3 >/dev/null; then
  s investigatio experimento roda EXP01 --aguardar -p tcc || s investigatio experimento roda EXP01 --aguardar --local -p tcc || true
fi
put Investigatio/experimentos/exp01/desvio.svg <<'SVG'
<svg xmlns="http://www.w3.org/2000/svg" width="480" height="240" viewBox="0 0 480 240">
<rect width="480" height="240" fill="#fbf8f0"/>
<path d="M40 20V200H460" fill="none" stroke="#7c6f64"/>
<polyline points="40,60 100,96 160,118 220,140 280,152 340,166 400,170 460,174" fill="none" stroke="#076678" stroke-width="3"/>
<text x="44" y="16" font-family="serif" font-size="12" fill="#3c3836">desvio (µs)</text>
<text x="380" y="220" font-family="serif" font-size="12" fill="#3c3836">intervalo (ms)</text>
</svg>
SVG
s versao registra "Investigatio: medição com três nós" -p tcc
# Memoria: cartões em Memoria/cartoes.org e um cartão escrito dentro de uma nota.
at 2027-03-15T19:00
s memoria novo "Qual a taxa nominal do CAN clássico?" --resposta "Até 1 Mbit/s, em redes de até 40 m." --origem Notae/Acervo/conferencia-oscilador.org -p tcc
s memoria novo "Que bit do quadro CAN FD comuta a taxa de dados?" --resposta "O BRS (bit rate switch), no início da fase de dados." --tipo questao --ref davis2007controller -p tcc
s memoria novo "Derive o pior tempo de resposta de uma mensagem CAN" --resposta "R = J + w + C, com w obtido por iteração até convergir." --tipo exercicio --ref tindell1995calculating -p tcc
s memoria novo "O que define a prioridade no barramento CAN?" --resposta "O identificador: o menor valor vence a arbitragem." -p tcc
s memoria novo "Por que a ordem parcial de Lamport não basta para o controle?" --resposta "O atuador precisa de um instante, não apenas de uma sequência." --ref lamport1978time -p tcc
cat >> "$P/Notae/Acervo/conferencia-oscilador.org" <<'ORG'

#+MEMORIA: Qual a tolerância típica de um cristal de 16 MHz? :: ±50 ppm; o CAN FD a 5 Mbit/s exige bem menos.
ORG
ids=($("$bin" memoria lista -p tcc | cut -f1))
s memoria avalia "${ids[0]}" 3 -p tcc
s memoria avalia "${ids[1]}" 3 -p tcc
s memoria avalia "${ids[2]}" 1 -p tcc
s memoria avalia "${ids[2]}" 2 -p tcc
at 2027-03-17T20:30
s memoria avalia "${ids[0]}" 3 -p tcc
s memoria avalia "${ids[2]}" 1 -p tcc
s memoria avalia "${ids[2]}" 3 -p tcc
at 2027-03-19T21:00
s memoria avalia "${ids[2]}" 1 -p tcc
s memoria avalia "${ids[2]}" 3 -p tcc
s versao registra "Memoria: revisões da semana" -p tcc
# Praesentatio: um relatório para a orientação e a pauta de uma reunião, com itens escolhidos um a um.
at 2027-03-21T16:00
s praesentatio novo "Relatório parcial de progresso" --destino orientador --data 05/04/2027 -p tcc
for item in H01 O01 "Scriptorium/fundamentacao-teorica.org::O tempo em sistemas distribuídos" @lamport1978time @tindell1995calculating @davis2007controller; do
  s praesentatio inclui relatorio-parcial-de-progresso "$item" -p tcc
done
s praesentatio inclui relatorio-parcial-de-progresso exp01/desvio.svg --legenda "Desvio de relógio por intervalo de ressincronização" -p tcc
[[ -f "$P/Investigatio/experimentos/exp01/estatisticas.csv" ]] && s praesentatio inclui relatorio-parcial-de-progresso Investigatio/experimentos/exp01/estatisticas.csv --legenda "Estatísticas da medição" -p tcc
python3 - "$P/Praesentatio/relatorio-parcial-de-progresso.org" <<'PY' 2>/dev/null || true
import sys
p = sys.argv[1]
s = open(p, encoding="utf-8").read()
for heading, body in [
    ("* Destinatário e finalidade\n", "Prof. Dr. Heitor Valadares, para a reunião de acompanhamento de abril.\n"),
    ("* Período abrangido\n", "De 1º de fevereiro a 21 de março de 2027.\n"),
    ("* Limitações que devem acompanhar os resultados\n",
     "- Três nós apenas; a rede do veículo terá doze.\n- O carimbo de tempo é o do controlador, sem relógio de referência externo.\n"),
    ("* Próximas atividades\n", "1. Repetir a medição com seis nós.\n2. Comparar com o mestre único [cite:@davis2007controller].\n"),
]:
    s = s.replace(heading, heading + body, 1)
open(p, "w", encoding="utf-8").write(s)
PY
s praesentatio novo "Pauta da reunião de abril" --destino reuniao --formato slides-beamer --data 08/04/2027 -p tcc
s praesentatio inclui pauta-da-reuniao-de-abril H01 -p tcc
s praesentatio inclui pauta-da-reuniao-de-abril Notae/Acervo/hipotese-ressincronizacao.md -p tcc
s versao registra "Praesentatio: pacotes de abril" -p tcc
# Scriptorium: textos com forma declarada e a composição final, um arquivo único de chamadas.
at 2027-03-20T21:00
# O formato decide o lugar: o resumo abre a obra, a conclusão a fecha; a introdução vem depois do resumo.
s scriptorium nova "Resumo" --formato resumo -p tcc
s scriptorium nova "Introdução" --formato capitulo --posicao 2 -p tcc
s scriptorium nova "Conclusão" --formato conclusao -p tcc
python3 - "$P/Scriptorium/resumo.org" "$P/Scriptorium/introducao.org" <<'PY' 2>/dev/null || true
import sys
resumo, intro = sys.argv[1], sys.argv[2]
s = open(resumo, encoding="utf-8").read()
words = ("Este trabalho apresenta um protocolo de sincronização de relógios para redes CAN FD heterogêneas, "
         "avaliado em bancada com três nós de fabricantes diferentes e injeção de falhas no mestre de tempo. ") * 8
s = s.replace("\n\n\n\nPalavras-chave: .", "\n\n" + words.strip() + "\n\nPalavras-chave: CAN FD; sincronização; tolerância a falhas.")
open(resumo, "w", encoding="utf-8").write(s)
with open(intro, "a", encoding="utf-8") as f:
    f.write("Redes veiculares dependem de um tempo comum entre controladores de fabricantes diferentes.\n\n"
            "* Motivação\nUm desvio de poucos microssegundos basta para desordenar eventos de frenagem.\n")
PY
s scriptorium estado Scriptorium/resumo.org pronto -p tcc
s scriptorium estado Scriptorium/introducao.org revisao -p tcc
# As obras novas começam sem chamadas implícitas; incluir explicitamente a redação.
s scriptorium composicao tipo monografia -p tcc
s scriptorium composicao norma ABNT -p tcc
for item in resumo introducao fundamentacao-teorica conclusao; do
    s scriptorium compoe "Scriptorium/$item.org" --acao incluir -p tcc
done
s scriptorium composicao papel Scriptorium/resumo.org resumo -p tcc
s scriptorium composicao papel Scriptorium/introducao.org capitulo -p tcc
s scriptorium composicao papel Scriptorium/fundamentacao-teorica.org capitulo -p tcc
s scriptorium composicao papel Scriptorium/conclusao.org conclusao -p tcc
s scriptorium composicao elemento sumario -p tcc
s scriptorium composicao elemento referencias -p tcc
s scriptorium composicao ficha --idioma pt-BR --meta 6000 -p tcc
s scriptorium composicao intitula "Sincronização lógica em redes CAN FD" -p tcc
s versao registra "Scriptorium: composição final" -p tcc
# Bibliotheca: um fichamento com seções preenchidas, de onde a Memoria gera cartões.
at 2027-03-20T22:10
cat >> "$P/Bibliotheca/Fichamentos/relogios-logicos-segundo-lamport.org" <<'ORG'

[cite:@lamport1978time]
ORG
python3 - "$P/Bibliotheca/Fichamentos/relogios-logicos-segundo-lamport.org" <<'PY' 2>/dev/null || true
import sys
p = sys.argv[1]
s = open(p, encoding="utf-8").read()
for heading, body in [
    ("* Problema investigado\n", "Ordenar eventos num sistema distribuído sem um relógio global.\n"),
    ("* Metodologia\n", "Definição formal da relação aconteceu antes e de relógios lógicos por processo.\n\n"
     "- relógio lógico :: contador local que cresce a cada evento e respeita a ordem causal\n"),
]:
    s = s.replace(heading, heading + body, 1)
open(p, "w", encoding="utf-8").write(s)
PY
s memoria gera Bibliotheca/Fichamentos/relogios-logicos-segundo-lamport.org -p tcc
s versao registra "Memoria: cartões do fichamento de Lamport" -p tcc
# Praesentatio: um modelo de pauta da instituição.
s praesentatio modelo novo "Defesa de TCC" --instituicao "Instituto de Engenharia Elétrica" --formato beamer
# Diarium: escrita pessoal, fora dos projetos, que cita o que os projetos guardam.
at 2027-03-18T23:10
s diario hoje
cat >> "$root/Diarium/2027/2027-03-18.org" <<'ORG'
A medição de hoje falhou duas vezes antes de dar certo. O cristal parece mais sensível ao calor do que diz a folha de dados.
ORG
at 2027-03-21T22:40
s diario nova "Sobre o tempo de Lamport" --formato ensaio --etiquetas "leitura, tempo"
cat >> "$root/Diarium/2027/2027-03-21-sobre-o-tempo-de-lamport.org" <<'ORG'
O tempo de Lamport não é o tempo do relógio: é a ordem do que pôde causar o quê.
Isso muda a pergunta do TCC, que deixa de ser quanto o relógio erra e passa a ser quanto a ordem resiste.
ORG
s diario insere 2027-03-21-sobre-o-tempo-de-lamport.org tcc/@lamport1978time
at 2027-03-22T07:30
s diario hoje
cat >> "$root/Diarium/2027/2027-03-22.org" <<'ORG'
Reunião na quarta. Levar as medições e a dúvida sobre o cristal.

* Para lembrar
- Pedir à orientação a placa com o TJA1463.
ORG
s diario nova "Barramento" --formato poema --etiquetas poesia
python3 - "$root/Diarium/2027/2027-03-22-barramento.org" <<'PY' 2>/dev/null || true
import sys
p = sys.argv[1]
s = open(p, encoding="utf-8").read().replace("#+BEGIN_VERSE\n\n#+END_VERSE",
    "#+BEGIN_VERSE\nQuem fala primeiro no fio\né quem tem o menor nome;\n\no resto espera, em silêncio,\nque a vez lhe chegue.\n#+END_VERSE")
open(p, "w", encoding="utf-8").write(s)
PY
s diario nota nova "Devolver o livro de Tanenbaum" 26/03
s diario nota nova "Ligar para a editora" 29/03 15h
# 0.9.0: o trecho do diário vira nota do projeto, com o vínculo nos dois sentidos; um artigo sai dos mesmos textos.
at 2027-03-22T08:05
s diario leva 2027-03-21-sobre-o-tempo-de-lamport.org tcc --tipo ensaio --vinculo --confirmar
s diario leva 2027-03-22.org tcc --secao "Para lembrar" --vinculo --confirmar
at 2027-03-22T09:40
s scriptorium composicao nova "Ressincronização em CAN FD: um estudo em bancada" --tipo artigo --de manuscrito -p tcc
s projeto coautoria "Prof. Dr. Heitor Valadares" -p tcc
# 0.11.0: os papéis CRediT de cada um, para a declaração de contribuição do artigo.
at 2027-03-22T09:45
s projeto papel "Marina Duarte" conceitualizacao metodologia investigacao software esboco -p tcc
s projeto papel "Prof. Dr. Heitor Valadares" supervisao validacao revisao -p tcc
s scriptorium composicao grava -p tcc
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
# A cópia do projeto, gravada por último e assinada pela chave de Marina: ela leva o histórico com as datas acima.
at 2027-03-22T13:40
s projeto exporta -p tcc
