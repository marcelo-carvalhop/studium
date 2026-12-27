# Memoria — consolidação e revisão espaçada

A Memoria guarda o que precisa ser lembrado de cor (definições, ordens de grandeza, derivações, decisões de método) e marca o dia de revisar cada coisa, para que a revisão chegue pouco antes do esquecimento. Os cartões são texto Org que se lê e se altera sem o Studium; o único arquivo próprio do módulo é o estado das revisões.

## Painéis

| Código | Painel | O que faz |
|---|---|---|
| STU150 | Cartões | Ficha com o trabalho de hoje (e os suspensos, fora dele), os cartões consolidados, os difíceis e os parâmetros em uso; tabela com a situação de cada cartão. `r` revisa os cartões de hoje; Enter revisa a partir da linha atual; `s` abre, `e` edita, `p` suspende ou retoma, `d` remove (Enter confirma); `n` cria; `A` ajusta o FSRS às suas revisões. |
| STU151 | Novo cartão | Tipo (cartão, questão, exercício), pergunta ou enunciado, resposta ou gabarito, módulo e documento de origem, referência. Ctrl+S cria em `Memoria/cartoes.org`. |
| STU154 | Sessão de revisão | A pergunta; Espaço mostra a resposta e a fonte; `1` não lembrado, `2` difícil, `3` bom, `4` fácil, cada um com o intervalo que resulta dele. `o` abre a nota, o experimento ou o texto de origem; `e` edita o cartão. O cartão não lembrado volta ao fim da sessão. Ao encerrar, uma versão registra a sessão inteira. |
| STU155 | Cartão | Pergunta, resposta, assuntos, suspensão, estabilidade, dificuldade acumulada, retenção estimada hoje e o histórico factual das avaliações, cada uma com os parâmetros e a retenção que a agendaram. `r` revisa este cartão agora. |

`=154` abre a sessão de hoje; `=155`, o cartão avaliado por último.

## Cartões

Em `Memoria/*.org`, cada título marcado com `:cartao:`, `:questao:`, `:exercicio:`, `:definicao:`, `:formula:` ou `:lacunas:` é um cartão. `:flashcard:` vale como `:cartao:`, e `:cloze:` como `:lacunas:`. As outras etiquetas do título e as do `#+FILETAGS:` do arquivo são os assuntos do cartão (`memoria lista --assunto can`).

```org
* Qual a taxa nominal do CAN clássico? :cartao:
:PROPERTIES:
:ID:       1619f880
:ORIGEM:   Notae/Acervo/conferencia-oscilador.org
:REF:      davis2007controller
:END:
Até 1 Mbit/s, em redes de até 40 m.

* Derive o pior tempo de resposta de uma mensagem CAN :exercicio:
Considere a mensagem de prioridade i, com interferência das mais prioritárias.
** Resposta
R = J + w + C, com w obtido por iteração até convergir.
```

- O título é a pergunta; o texto abaixo dele, a resposta. Num enunciado longo, a resposta vem depois do subtítulo `Resposta` (ou `Gabarito`, `Solução`).
- `:ID:` mantém o histórico quando a pergunta é reescrita ou o cartão muda de arquivo. Sem ele, o identificador é feito da pergunta, e editar a pergunta deixa as revisões sem cartão: `memoria ids` o escreve (abaixo). `memoria novo` e `memoria gera` sempre o escrevem.
- `:ORIGEM:` é o que a sessão abre com `o`. `:REF:` aparece como fonte da resposta.
- Fórmulas (`$$ … $$`, `\[ … \]`, `\begin{…}`), blocos de código e linhas `: ` aparecem atrás da margem `│`.

Dentro de uma nota, de um experimento, de um texto ou de um fichamento (Notae, Investigatio, Scriptorium, Bibliotheca), uma linha cria um cartão sem copiar nada:

```org
#+MEMORIA: Quem define a prioridade no barramento CAN? :: O identificador; o menor vence.

#+MEMORIA: Qual bit comuta a taxa de dados no CAN FD?
O BRS, no início da fase de dados.
```

A resposta vem depois de ` :: ` na mesma linha, ou é o parágrafo que segue.

### Lacunas (0.18.0)

Um texto com lacunas faz um cartão para cada número de lacuna, cada um com as suas revisões:

```org
* Arbitragem :lacunas:
:PROPERTIES:
:ID:       arb00001
:END:
No CAN, o {{c1::identificador}} decide a arbitragem; o bit {{c2::dominante::0 ou 1}} vence.

#+MEMORIA[nota0001]: O {{c1::CAN FD}} muda a taxa na fase de dados.
```

- `{{c1::resposta}}` é a lacuna 1; `{{c1::resposta::dica}}` mostra a dica no lugar dela. O mesmo número em dois lugares some nos dois ao mesmo tempo; as outras lacunas aparecem respondidas.
- O identificador da lacuna é o do texto mais o número: `arb00001-c1`, `arb00001-c2`. Editar o texto ou levá-lo a outro arquivo mantém as revisões de cada lacuna.
- `\{{` escreve `{{` sem abrir lacuna. Uma lacuna sem `}}`, sem número de 1 a 99 ou vazia é dita na lista de avisos, com o arquivo e a linha, e o texto não dá cartão até ser corrigido: a sessão nunca para nele.
- A mesma sintaxe do Anki, o que faz as lacunas irem e voltarem sem conversão. O identificador vai entre colchetes, colado à palavra-chave: `#+MEMORIA[1a2b3c4d]: Quem define a prioridade? :: O identificador.` Continua uma palavra-chave do Org, que nenhuma exportação mostra. Num fichamento, o cartão já sabe a sua referência: a da pasta (`Bibliotheca/Referencias/<chave>/`, `Notae/Referencias/<chave>/`), a da linha `#+STUDIUM_REFERENCIA:` ou a primeira chave citada que a bibliografia do projeto tem. Cópias (`Notae/Versoes`, `Notae/Resultados`, `Scriptorium/Exportacoes`, execuções de experimentos) não são lidas. Um cartão escrito numa nota se altera na nota: `d` recusa removê-lo e diz onde ele está.

## Agendamento

FSRS-6, com retenção desejada de 90 %: os 21 parâmetros publicados pelo projeto FSRS, até que `memoria ajusta` os aproxime das suas revisões. Desde a 0.18.0, os cálculos são conferidos contra a implementação de referência py-fsrs 6.3.4, em 378 revisões de 48 casos, com tolerância relativa de 10⁻⁹ (teste `mem_001_fsrs6_contra_a_referencia`; os valores vêm de `tools/fsrs_referencia.py`):

- a estabilidade é o número de dias até a probabilidade de lembrar cair a 90 %; a dificuldade vai de 1 a 10;
- o primeiro intervalo de um cartão bom é de 2 dias; de um fácil, 8;
- não lembrado depois de uma revisão é um lapso: a estabilidade cai abaixo da que era (no máximo S·e^(−w17·w18), como na implementação de referência) e o cartão volta ao fim da sessão;
- revisado de novo no mesmo dia, a estabilidade usa a fórmula de curto prazo do FSRS-6, que nunca diminui para bom ou fácil;
- a menor estabilidade é 0,001 dia, como nas implementações de referência (até a 0.17.0 era 0,01, o que só um cartão esquecido quatro vezes no mesmo dia alcançava). O cartão não lembrado volta no mesmo dia, como o passo de reaprendizado da referência; por isso só os intervalos das revisões lembradas são comparados com ela. Um meio dia exato, que não acontece com estes números, arredonda para cima aqui e para o par na referência.

Entram na sessão do dia as revisões vencidas, as mais antigas primeiro, e até 20 cartões novos por dia. Um cartão é **consolidado** com estabilidade de 21 dias ou mais, e **difícil** com dois lapsos ou dificuldade 7 ou mais. Revisão atrasada aparece em laranja (`atrasado 3 dias`); o vermelho fica para prazos.

O estado fica em `.studium/memoria_estado.json`:

```json
{
  "formato": 1,
  "algoritmo": "FSRS-6",
  "retencao": 0.9,
  "cartoes": {
    "1619f880": {
      "estabilidade": 10.9643, "dificuldade": 2.1112,
      "proxima": "2027-03-28", "ultima": "2027-03-17",
      "revisoes": 2, "lapsos": 0,
      "historico": [{"data": "2027-03-15", "nota": 3, "intervalo": 2}, {"data": "2027-03-17", "nota": 3, "intervalo": 11}]
    }
  }
}
```

Um arquivo de estado que não pode ser lido nunca é sobrescrito: o comando para e diz por quê.

Desde a 0.18.0, cada avaliação guarda também o que a agendou: `parametros` (`publicados` ou `ajuste de 2027-03-20`), `retencao`, a `estabilidade` e a `dificuldade` que resultaram e, da segunda revisão em diante, a `recordacao` prevista naquele dia. Os números ficam inteiros (o texto mais curto que lê de volta o mesmo número), e não mais com quatro casas: uma revisão calculada do arquivo é a mesma calculada na memória. Campos que esta versão não conhece ficam como estavam. Um cartão suspenso tem `suspenso` e `motivo_suspensao`; um removido, `removido`; um recomeçado, `substituido_por`.

## Suspender, retomar e recomeçar (0.18.0)

- `memoria suspende <cartão> --motivo "..."` (ou `p` em STU150) tira o cartão das sessões e das contagens, com o histórico e a data de revisão guardados. `memoria retoma <cartão>` o devolve e diz o intervalo que ele tinha e, se a revisão passou, a retenção estimada naquela data e hoje.
- `memoria remove` tira o cartão do arquivo; as revisões ficam no estado, marcadas como removidas.
- `memoria recomeca <cartão> --confirmar` é para quando o cartão virou outro: um identificador novo é escrito no lugar do antigo, o cartão volta a ser novo, e as revisões ficam com o identificador antigo, marcadas como substituídas. Editar a pergunta não pede isso: o identificador escrito já guarda as revisões.
- Um cartão esquecido tantas vezes quanto a configuração "Lapsos da Memoria" (4, ou 3, 6, 8) aparece em `memoria lista --esquecidos`, e a linha de mensagem de STU150 sugere rever a formulação. Nada muda nas avaliações; mudar o limiar não muda revisão nenhuma.
- `memoria lista` filtra por `--situacao` (novo, hoje, atrasado, devido, agendado, suspenso, consolidado, difícil, esquecido), `--assunto`, `--origem` e `--ref`, juntos.

## Ajuste às suas revisões

Os parâmetros publicados descrevem a pessoa média. `memoria ajusta` (ou `A` em STU150) os aproxima de quem revisa, a partir do histórico de todos os projetos do espaço de trabalho: a memória é de uma pessoa, qualquer que seja o assunto.

- Conta uma revisão que veio um dia ou mais depois da anterior: foi ela que o modelo previu.
- Com menos de 8 dessas revisões, nada muda. De 8 a 63, ajustam-se as quatro estabilidades iniciais, uma por nota da primeira revisão, pela curva de esquecimento das primeiras revisões em dias seguintes, puxadas de leve para os valores publicados quando os dados são poucos e mantidas em ordem (lembrar fácil nunca é memória mais fraca). Com 64 ou mais, ajustam-se os 21.
- O ajuste completo segue a implementação de referência (fsrs-rs): perda de entropia cruzada da recordação prevista, Adam com taxa de 0,04 em cosseno, 5 épocas de 512 revisões, penalidade L2 que mantém cada parâmetro perto do início, pesada pela dispersão daquele parâmetro entre pessoas, e os limites de cada parâmetro. As mesmas revisões dão sempre os mesmos parâmetros.
- Desde a 0.18.0 o ajuste é validado no tempo: os parâmetros são ajustados às revisões antes de uma data e julgados nas revisões a partir dela, o último quinto, que eles não viram. Substituem os em uso só quando preveem melhor essas revisões, pela perda de entropia cruzada (log-loss); a mensagem diz também o Brier. Com menos de 16 revisões que contam, nada se valida e nada muda. Quando o treino melhora e a validação piora, a mensagem diz que é sinal de sobreajuste, e os parâmetros em uso ficam. Revisões com data depois de hoje ficam de fora.
- Os parâmetros adotados são os do treino, os que a validação julgou. O arquivo guarda o método, a data de corte, as revisões de cada lado, com quais parâmetros se comparou e as medidas antes e depois (`validacao`).
- Na interface, o ajuste roda em segundo plano; `x` na linha dele em =010 o cancela, e nada muda.

Ficam no espaço de trabalho, em `~/Studium/.studium/memoria_parametros.json`, e valem para todos os projetos. `memoria parametros` mostra os 21 valores ao lado dos publicados e o que cada um significa; `memoria ajusta --padrao` volta aos publicados.

## Cartões a partir de fichamentos

`memoria gera` lê um fichamento da Bibliotheca (ou qualquer nota Org do projeto) e cria uma questão para cada seção com texto e um cartão para cada definição:

| No fichamento | O cartão |
|---|---|
| `* Problema investigado` com texto | Que problema Lamport (1978) investiga? |
| `* Metodologia` | Qual é o método de Lamport (1978)? |
| `* Resultados e evidências` | Quais são os resultados e as evidências de Lamport (1978)? |
| `* Limitações e análise crítica` | Quais são as limitações de Lamport (1978)? |
| `* Aplicação à minha pesquisa` | Como Lamport (1978) se aplica à minha pesquisa? |
| outra seção, como `* Arbitragem` | Arbitragem: o que diz Lamport (1978)? |
| `- relógio lógico :: contador local…` | Relógio lógico, segundo Lamport (1978) |

A referência é a do fichamento (como no `#+MEMORIA:` acima), e o nome vem da bibliografia. Seções vazias, privadas (`:noexport:`, `:privado:`) e a da própria referência não geram cartão; uma pergunta que já existe não se repete. Os cartões vão para `Memoria/cartoes.org`, com `:ORIGEM:` no fichamento e `:REF:` na chave: a resposta é uma cópia do texto, que se ajusta no próprio cartão. Em STU112, `M` gera os cartões de todos os fichamentos e notas da referência.

## Comandos

```sh
studium -p tcc memoria novo "Qual a taxa do CAN FD?" --resposta "Até 8 Mbit/s na fase de dados" --tipo questao --ref davis2007controller
studium -p tcc memoria revisa                 # abre a sessão de hoje (STU154)
studium -p tcc memoria lista --dificeis --json
studium -p tcc memoria avalia 1619f880 3      # 1 não lembrado, 2 difícil, 3 bom, 4 fácil
studium -p tcc memoria mostra 1619f880
studium -p tcc memoria remove 1619f880 --confirmar
studium -p tcc memoria gera Bibliotheca/Fichamentos/relogios-logicos.org
studium -p tcc memoria gera --ref lamport1978time
studium memoria ajusta                         # todas as revisões do espaço de trabalho
studium memoria parametros
studium memoria ajusta --padrao
```

`memoria avalia --sessao` não registra versão: é o que a sessão usa, registrando uma versão ao fim.

### Estatística e plano (0.18.0)

```sh
studium -p tcc memoria estatistica --de 2027-03-01 --ate 2027-03-31
studium -p tcc memoria estatistica --assunto can --json
studium -p tcc memoria plano --data 2027-06-30
```

`memoria estatistica` separa o que se observou do que se prevê. Observado: revisões no período, retenção observada (as lembradas entre as revisões feitas um dia ou mais depois da anterior do mesmo cartão: a primeira revisão e as do mesmo dia não contam, porque o modelo não as previu), lapsos, dias com revisão e revisões por dia com revisão. Situação: cartões, novos, suspensos, para hoje, atrasados, esquecidos. Previsão: revisões marcadas nos próximos 7 e 30 dias e a chance média de lembrar hoje, pelo FSRS-6 com os parâmetros em uso. Sem revisões que contem, "sem dados". Por assunto, quando os cartões têm etiquetas.

`memoria plano --data` diz o que uma data de avaliação pede: as revisões já marcadas até ela, por semana, os cartões que chegariam abaixo da retenção desejada sem revisar e quantos novos por dia para ver todos antes. É uma previsão: cada revisão feita muda o que vem depois, e nada é gravado.

### Anki (0.18.0)

```sh
studium -p tcc memoria exporta anki                  # Memoria/Exportacoes/anki-tcc.txt
studium -p tcc memoria importa ~/Downloads/deck.txt  # mostra o que entra
studium -p tcc memoria importa ~/Downloads/deck.txt --confirmar
studium -p tcc memoria importa notas.csv --campos frente,ignora,verso --confirmar
```

A troca é pelo formato de texto do Anki ("Notes in Plain Text"): um cabeçalho que diz o separador e as colunas (`#separator:tab`, `#html:true`, `#guid column:1`, `#notetype column:2`, `#deck column:3`, `#tags column:6`), e uma nota por linha, com as aspas do CSV quando um campo as pede. Cada cartão sai como nota básica (frente, verso) e cada texto de lacunas como uma nota de lacunas, com o identificador como guid, o baralho `Studium::<projeto>` e os assuntos como etiquetas, mais `studium`. Não saem o agendamento e o histórico (o Anki agenda à maneira dele, e uma revisão de um não é uma revisão do outro), a origem, a referência e a suspensão; a mensagem diz isso.

A importação lê o mesmo formato, ou um CSV ou TSV sem cabeçalho, com as colunas em `--campos`. Mostra antes cada nota e o que acontece com ela; com `--confirmar`, escreve os cartões em `Memoria/importados.org` (ou `--arquivo`), com o guid como identificador quando ele serve. Uma nota cujo guid ou pergunta já existem fica de fora; nada mexe nas revisões. O HTML vira texto (`<br>` vira quebra de linha), e imagens e sons não vêm: a mensagem os conta.

### Identificadores escritos (0.16.0)

```sh
studium -p tcc memoria ids               # cada cartão sem identificador escrito: o que usa hoje e as revisões guardadas nele
studium -p tcc memoria ids --confirmar   # escreve os que não pedem decisão, numa versão
studium -p tcc memoria ids --json        # formato studium-memoria-ids, versão 1
```

O identificador escrito é o que o cartão já usa, e por isso as revisões ficam com ele. Num título, entra `:ID:` na gaveta (criada logo depois do título e da linha de agendamento, se não houver); numa linha, `#+MEMORIA:` vira `#+MEMORIA[id]:`, com o resto da linha e do arquivo como estavam, também num arquivo com CRLF. Todos os arquivos mudam numa transação, ou nenhum; um arquivo que mudou entre a leitura e a escrita para tudo.

Ficam para a pessoa, ditos e não escritos: uma pergunta repetida em cartões sem identificador quando algum tem revisões (de quem são as revisões? escreva à mão o identificador no cartão a que elas pertencem); um identificador escrito duas vezes (o segundo cartão é recusado); um identificador inválido. As revisões de um cartão que não existe mais ficam no estado, contadas, e nunca passam a outro cartão. Em STU150, a linha de mensagem diz quando o cartão escolhido não tem identificador escrito.
