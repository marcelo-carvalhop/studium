# Memoria — consolidação e revisão espaçada

A Memoria guarda o que precisa ser lembrado de cor (definições, ordens de grandeza, derivações, decisões de método) e marca o dia de revisar cada coisa, para que a revisão chegue pouco antes do esquecimento. Os cartões são texto Org que se lê e se altera sem o Studium; o único arquivo próprio do módulo é o estado das revisões.

## Painéis

| Código | Painel | O que faz |
|---|---|---|
| STU150 | Cartões | Ficha com o trabalho de hoje, os cartões consolidados, os difíceis e os parâmetros em uso; tabela com a situação de cada cartão. `r` revisa os cartões de hoje; Enter revisa a partir da linha atual; `s` abre, `e` edita, `d` remove (Enter confirma); `n` cria; `A` ajusta o FSRS às suas revisões. |
| STU151 | Novo cartão | Tipo (cartão, questão, exercício), pergunta ou enunciado, resposta ou gabarito, módulo e documento de origem, referência. Ctrl+S cria em `Memoria/cartoes.org`. |
| STU154 | Sessão de revisão | A pergunta; Espaço mostra a resposta e a fonte; `1` não lembrado, `2` difícil, `3` bom, `4` fácil, cada um com o intervalo que resulta dele. `o` abre a nota, o experimento ou o texto de origem; `e` edita o cartão. O cartão não lembrado volta ao fim da sessão. Ao encerrar, uma versão registra a sessão inteira. |
| STU155 | Cartão | Pergunta, resposta, estabilidade, dificuldade acumulada, retenção estimada hoje e o histórico factual das avaliações. `r` revisa este cartão agora. |

`=154` abre a sessão de hoje; `=155`, o cartão avaliado por último.

## Cartões

Em `Memoria/*.org`, cada título marcado com `:cartao:`, `:questao:` ou `:exercicio:` é um cartão. `:flashcard:` vale como `:cartao:`.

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

A resposta vem depois de ` :: ` na mesma linha, ou é o parágrafo que segue. O identificador vai entre colchetes, colado à palavra-chave: `#+MEMORIA[1a2b3c4d]: Quem define a prioridade? :: O identificador.` Continua uma palavra-chave do Org, que nenhuma exportação mostra. Num fichamento, o cartão já sabe a sua referência: a da pasta (`Bibliotheca/Referencias/<chave>/`, `Notae/Referencias/<chave>/`), a da linha `#+STUDIUM_REFERENCIA:` ou a primeira chave citada que a bibliografia do projeto tem. Cópias (`Notae/Versoes`, `Notae/Resultados`, `Scriptorium/Exportacoes`, execuções de experimentos) não são lidas. Um cartão escrito numa nota se altera na nota: `d` recusa removê-lo e diz onde ele está.

## Agendamento

FSRS-6, com retenção desejada de 90 %: os 21 parâmetros publicados pelo projeto FSRS, até que `memoria ajusta` os aproxime das suas revisões:

- a estabilidade é o número de dias até a probabilidade de lembrar cair a 90 %; a dificuldade vai de 1 a 10;
- o primeiro intervalo de um cartão bom é de 2 dias; de um fácil, 8;
- não lembrado depois de uma revisão é um lapso: a estabilidade cai abaixo da que era (no máximo S·e^(−w17·w18), como na implementação de referência) e o cartão volta ao fim da sessão;
- revisado de novo no mesmo dia, a estabilidade usa a fórmula de curto prazo do FSRS-6, que nunca diminui para bom ou fácil.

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

## Ajuste às suas revisões

Os parâmetros publicados descrevem a pessoa média. `memoria ajusta` (ou `A` em STU150) os aproxima de quem revisa, a partir do histórico de todos os projetos do espaço de trabalho: a memória é de uma pessoa, qualquer que seja o assunto.

- Conta uma revisão que veio um dia ou mais depois da anterior: foi ela que o modelo previu.
- Com menos de 8 dessas revisões, nada muda. De 8 a 63, ajustam-se as quatro estabilidades iniciais, uma por nota da primeira revisão, pela curva de esquecimento das primeiras revisões em dias seguintes, puxadas de leve para os valores publicados quando os dados são poucos e mantidas em ordem (lembrar fácil nunca é memória mais fraca). Com 64 ou mais, ajustam-se os 21.
- O ajuste completo segue a implementação de referência (fsrs-rs): perda de entropia cruzada da recordação prevista, Adam com taxa de 0,04 em cosseno, 5 épocas de 512 revisões, penalidade L2 que mantém cada parâmetro perto do início, pesada pela dispersão daquele parâmetro entre pessoas, e os limites de cada parâmetro. As mesmas revisões dão sempre os mesmos parâmetros.
- Os novos parâmetros só substituem os atuais quando preveem melhor as mesmas revisões. A mensagem diz a perda e a calibração (RMSE por faixas de previsão) antes e depois.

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

### Identificadores escritos (0.16.0)

```sh
studium -p tcc memoria ids               # cada cartão sem identificador escrito: o que usa hoje e as revisões guardadas nele
studium -p tcc memoria ids --confirmar   # escreve os que não pedem decisão, numa versão
studium -p tcc memoria ids --json        # formato studium-memoria-ids, versão 1
```

O identificador escrito é o que o cartão já usa, e por isso as revisões ficam com ele. Num título, entra `:ID:` na gaveta (criada logo depois do título e da linha de agendamento, se não houver); numa linha, `#+MEMORIA:` vira `#+MEMORIA[id]:`, com o resto da linha e do arquivo como estavam, também num arquivo com CRLF. Todos os arquivos mudam numa transação, ou nenhum; um arquivo que mudou entre a leitura e a escrita para tudo.

Ficam para a pessoa, ditos e não escritos: uma pergunta repetida em cartões sem identificador quando algum tem revisões (de quem são as revisões? escreva à mão o identificador no cartão a que elas pertencem); um identificador escrito duas vezes (o segundo cartão é recusado); um identificador inválido. As revisões de um cartão que não existe mais ficam no estado, contadas, e nunca passam a outro cartão. Em STU150, a linha de mensagem diz quando o cartão escolhido não tem identificador escrito.
