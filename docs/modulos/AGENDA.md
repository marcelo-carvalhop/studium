# Agenda — planejamento e acompanhamento

A agenda de um projeto são os títulos com data dos arquivos `.org` do projeto, sobretudo `Agenda/agenda.org`. O calendário (STU160), o dia (STU162), o Emacs (`org-agenda`) e qualquer editor trabalham nas mesmas linhas: não há uma segunda cópia. Cada alteração reescreve só as linhas envolvidas.

```bash
studium agenda nova "Reunião de orientação" 24/03 14h --reuniao -p tcc
studium agenda lista -p tcc
studium agenda conclui <id> -p tcc
studium agenda adia <id> +7d --motivo "Equipamento atrasou" -p tcc
```

Desde a 0.18.0 (Eruditio), a agenda guarda também séries, dependências, durações, sessões de trabalho, a linha de base e as datas reais, tudo em Org: na data do título, na gaveta `:PROPERTIES:` e na `:LOGBOOK:`.

## Séries (AGE-001)

```bash
studium agenda nova "Seminário" 24/03/2027 10h --reuniao --repete semanal --ate 2027-05-31 -p tcc
studium agenda nova "Relatório mensal" 31/01/2027 --repete mensal -p tcc
studium agenda serie <id> -p tcc                       # as próximas datas, com as exceções
studium agenda excecao <id> 07/04/2027 -p tcc          # essa não acontece
studium agenda conclui <id> --ocorrencia -p tcc        # só esta; a série passa à próxima
studium agenda conclui <id> --serie -p tcc             # encerra a série
studium agenda adia <id>@2027-04-14 15/04 --ocorrencia -p tcc
studium agenda adia <id> +1d --serie -p tcc
```

A regra fica na data, como no Org: `<2027-03-24 qua 10:00 +1w>` (`--repete diaria`, `semanal`, `mensal` ou `anual`, `--intervalo` 2 para `+2w`). O Studium entende também `++` e `.+` escritos no Emacs. Uma série ganha um `:ID:` ao ser criada, porque a data muda a cada ocorrência. Propriedades:

| Propriedade | O que é |
|---|---|
| `:REPETE_ATE:` | a última data possível da série |
| `:EXCECOES:` | as datas que não acontecem, separadas por espaço |
| `:SERIE_INICIO:` | de onde as datas são contadas (escrita na primeira conclusão) |
| `:LAST_REPEAT:` | a última conclusão, como o Org a escreve |
| `:SERIE:`, `:OCORRENCIA_DE:` | numa entrada avulsa: a série e a data de onde ela saiu |

A entrada é sempre a próxima ocorrência; as seguintes são calculadas, nunca gravadas, até 400 dias à frente nas telas e até 800 de cada vez nos comandos. Concluir pergunta qual: `--ocorrencia` registra a conclusão no `:LOGBOOK:` e leva a data à seguinte; `--serie` conclui a entrada, tira a regra da data e grava `:REPETE_ATE:`. Mudar só uma ocorrência a tira da série (exceção, ou a série passa à seguinte) e cria uma entrada avulsa na nova data. Uma série mensal no dia 31 cai no último dia dos meses mais curtos e volta ao 31 depois deles; uma anual em 29/02 cai em 28/02 nos anos sem ele. As datas são locais, sem fuso. O Emacs mostra a série pela regra do Org e não conhece `:EXCECOES:` nem `:REPETE_ATE:`.

## Dependências e caminho crítico (AGE-002, AGE-008)

```bash
studium agenda depende <B> <A> --motivo "B usa o resultado de A" -p tcc
studium agenda dependencias -p tcc
studium agenda impacto <A> --data 2027-04-20 -p tcc    # o que precisaria mudar; nada muda
studium agenda planeja <B> --inicio 2027-04-01 --duracao 5 -p tcc
studium agenda caminho -p tcc
studium agenda replaneja -p tcc                        # prévia
studium agenda replaneja --confirmar --motivo "Coleta mais longa" -p tcc
```

Uma dependência é de término a início: B só começa depois que A termina. Ela fica em `:BLOCKER:` de B, com os `:ID:` das atividades de que depende, como o `org-depend` a escreve; `:BLOQUEIO_MOTIVO:` guarda o motivo. As duas entradas ganham `:ID:`, para que a ligação sobreviva a mudanças de título e de data. Um ciclo é recusado com o caminho dele. Uma atividade que depende de outra aberta está bloqueada; a de uma retirada diz "dependência ausente", e o vínculo fica. Nada é remarcado sozinho: `agenda impacto` e `agenda replaneja` mostram as datas que mudariam.

O caminho crítico usa o método do caminho crítico (CPM): duração em dias inclusivos (`:DURACAO:` 5, 2s, 1m, ou o intervalo de `:INICIO:` à data), uma atividade começa no dia seguinte ao fim da última de que depende e não antes do seu início planejado; marcos e entregas têm duração zero. Os dias são corridos, ou úteis com `--uteis` (segunda a sexta, sem feriados). A folga é a diferença entre o início mais tarde e o mais cedo; as atividades sem folga são críticas, e havendo mais de uma rota crítica, todas são ditas. Uma atividade sem duração, ou que depende de uma sem duração, fica de fora e é dita; um ciclo impede o cálculo. As durações são estimativas: o resultado também. `agenda replaneja --confirmar` grava todas as datas sugeridas numa só transação, com o motivo no `:LOGBOOK:` de cada uma e a linha de base preservada.

## Cronograma e semana (AGE-003, AGE-005)

G no calendário abre o cronograma (STU164): cada atividade numa linha de dias (z alterna para uma coluna por semana), o planejado em traço fino, o realizado em traço grosso, o marco com o seu sinal, hoje marcado na régua; a situação também em palavras (planejada, em curso, atrasada, concluída, marco), para terminais sem cor. h e l andam no tempo, t volta para hoje, Enter abre o dia. Reuniões e notas ficam fora do cronograma. `agenda cronograma` dá a mesma lista em tabela ou JSON.

S no calendário abre a semana (STU165): prioridades (`[#A]`), atrasadas, bloqueios, entregas e marcos, reuniões, tarefas, as revisões da Memoria de cada dia, as notas e o que foi concluído na semana. h e l mudam de semana. A conta "N de M atividades previstas concluídas" é só uma contagem: o Studium não mede produtividade. `agenda semana --data <dia>` no shell.

## Tempo dedicado (AGE-004)

```bash
studium agenda tempo inicia <id> -p tcc
studium agenda tempo pausa -p tcc
studium agenda tempo retoma -p tcc
studium agenda tempo encerra --em 12:15 -p tcc
studium agenda tempo lanca <id> --de "22/03/2027 23:00" --ate "23/03/2027 01:30" --descricao "Revisão" -p tcc
studium agenda tempo lanca --modulo Scriptorium --de "09:00" --ate "10:00" -p tcc
studium agenda tempo lista <id> -p tcc
studium agenda tempo corrige <id> 1 --ate "10:50" --motivo "Parei antes" -p tcc
studium agenda tempo relatorio --por modulo -p tcc
```

Uma sessão é uma linha `CLOCK:` da `:LOGBOOK:` da atividade, a mesma do `org-clock`; as do projeto, por módulo, ficam em `Agenda/tempo.org`. Só uma sessão fica aberta de cada vez. Uma sessão interrompida (o programa ou o computador fechou) continua aberta e fora das somas até ser encerrada com `--em`, a hora em que de fato parou: o tempo ocioso nunca entra sozinho. Corrigir uma sessão pede motivo e deixa na `:LOGBOOK:` como ela era. O relatório soma por atividade, módulo, dia, semana ou projeto, divide as sessões que passam da meia-noite e diz as que se sobrepõem. Nada é medido do sistema; o Diarium não entra.

## Linha de base e desvios (AGE-006)

A primeira vez que uma atividade muda de data, a data anterior fica em `:BASE_DATA:` (e o início, em `:BASE_INICIO:`), e cada mudança deixa uma linha "- Replanejado de … para …" com o motivo na `:LOGBOOK:`. `agenda base --confirmar` grava a linha de base de todas as atividades em aberto que não a têm; ela nunca é reescrita. `agenda real <id> --inicio --fim` registra as datas em que a atividade de fato começou e terminou (`:INICIO_REAL:`, `:FIM_REAL:`; sem elas, a primeira sessão e o `CLOSED:`). `agenda desvios` mostra a base, a data vigente, a real, o desvio em dias, quantas vezes foi replanejada e as atividades que dependem dela. Nenhum percentual é inventado a partir do tempo decorrido.

## iCalendar (AGE-007)

```bash
studium agenda exporta ics agenda.ics -p tcc                  # prévia
studium agenda exporta ics agenda.ics --confirmar -p tcc
studium agenda importa ics convite.ics -p tcc                 # prévia
studium agenda importa ics convite.ics --confirmar -p tcc
```

Só arquivos `.ics` locais: o Studium não sincroniza contas nem calendários da rede. Na exportação, tarefas são `VTODO` com `DUE` (e `DTSTART` quando há início planejado); reuniões, eventos, marcos e entregas são `VEVENT` (de dia inteiro quando não têm hora, com uma hora de duração quando têm); a categoria diz o tipo. O UID é o `:ID:` da entrada com `@studium` (ou o `:ICAL_UID:` de uma importada); uma entrada sem `:ID:` sai com o identificador calculado, que muda se o título ou a data mudarem, e a prévia diz quantas são. Uma série sai com `RRULE` (`FREQ`, `INTERVAL`, `UNTIL`; `BYMONTHDAY=-1` para o dia 31 e `BYMONTHDAY=28,29,30;BYSETPOS=-1` para o 29 e o 30) e `EXDATE`. Os horários saem sem fuso, na hora local. As notas do dia e o que está escrito sob cada entrada só saem com `--notas`; dependências não têm lugar no formato e são ditas.

Na importação, cada `VEVENT` e `VTODO` é comparado pelo UID: um que já está na agenda (pelo `:ICAL_UID:` ou pelo `:ID:` de uma exportação do Studium) não é duplicado; um com o mesmo UID e outro título ou data é um conflito, mostrado e só aplicado com `--atualizar`. `DTSTART` em UTC (`Z`), num fuso (`TZID`, lido da base de fusos do próprio sistema, `/usr/share/zoneinfo`, com a regra de horário de verão do fim do arquivo) ou sem fuso é convertido para a hora local. `RRULE` com `FREQ`, `INTERVAL`, `UNTIL` e `COUNT`, e `EXDATE`, viram série; o que não é suportado (outras partes de `RRULE`, `RDATE`, `RECURRENCE-ID`, `LOCATION`, `ATTENDEE`, `ORGANIZER`, `ATTACH`, `URL`, `VALARM`) é dito na prévia, por entrada. As novas vão para `Agenda/agenda.org`, com `:ICAL_UID:`.

## Telas

| Tela | O que mostra |
|---|---|
| STU160 | O calendário e as entradas em aberto; G cronograma, S semana |
| STU161, STU163 | Novo agendamento, alteração |
| STU162 | O dia, com o que foi feito nele e as ocorrências de séries |
| STU164 | Cronograma |
| STU165 | Semana |
