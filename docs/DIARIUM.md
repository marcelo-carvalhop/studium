# Diarium — escrita pessoal

O Diarium é o diário de quem pesquisa: escrita livre e pessoal, fora dos projetos. Abre-se sem projeto nenhum, da tela inicial ou de qualquer painel, e ainda assim cita o que os projetos guardam: referências da Bibliotheca, notas do Notae, trechos de citação. Serve só a quem escreve. Nada dele entra num projeto, no histórico de versões, numa exportação ou numa publicação, a não ser o trecho que se leva, por pedido, a uma nota de um projeto (abaixo).

## Onde fica

```text
~/Studium/
├── Diarium/
│   ├── 2026/
│   │   ├── 2026-12-22.org                 a página do dia
│   │   └── 2026-12-22-sobre-o-tempo.org   outra entrada do mesmo dia: um ensaio, um conto, um poema
│   ├── Agenda/agenda.org                  notas para uma data: a agenda pessoal
│   └── Retiradas/2026/…                   entradas retiradas, que voltam com diario restaura
└── Proiecta/…                             os projetos, que o Diarium lê e nunca altera
```

A pasta é criada com permissão só para o dono (0700). Não há repositório Git: um diário não precisa de versões, e o que se apaga dele não fica guardado em outro lugar. A data de cada entrada é o nome do arquivo; a pasta do ano é a da data.

## Uma entrada

```org
#+TITLE: Segunda-feira, 22 de março de 2027
#+DATE: 2027-03-22
#+STUDIUM_FORMATO: diario
#+FILETAGS: :leitura:
#+STUDIUM_VISIBILITY: private
#+BIBLIOGRAPHY: ../../Proiecta/tcc/Bibliotheca/referencias.bib

Reli Lamport [cite:@lamport1978time, p. 559] e pensei no relógio do barramento.
A nota sobre o oscilador ainda vale: [[file:../../Proiecta/tcc/Notae/Acervo/conferencia-oscilador.org][Conferência do oscilador]].
```

As etiquetas são as do Org (`#+FILETAGS`): palavras separadas por vírgulas ou espaços, sem hífen (`CAN-FD` vira `CAN_FD`). É Org comum. O Emacs a lê como está: as citações usam `org-cite`, com a bibliografia do projeto declarada no cabeçalho, e as notas são links de arquivo. A página do dia existe uma vez; uma entrada com título é outra, no mesmo dia. Os formatos são os do Scriptorium (diário, ensaio, conto, poema, texto livre), com o mesmo esqueleto: o poema começa num bloco `VERSE`, o conto separa cenas com `-----`.

## Painéis

| Código | Painel | O que faz |
|---|---|---|
| STU030 | Diarium | O que se escreveu hoje e no ano, a pasta e as entradas, das mais novas às mais antigas; a página de um dia aparece como "página do dia", e não repete a data. Em janelas de 30 linhas ou mais, a leitura rápida mostra abaixo da lista o começo da entrada da linha, com as citações por extenso. `E` escreve a página de hoje (cria na primeira vez e abre no editor); `n` cria outra entrada; Enter lê; `e` edita; `M` abre os materiais dos projetos para a entrada da linha; `A` abre a agenda pessoal; `t` vai à entrada de hoje; `d` retira (Enter confirma); `b` ou `/` filtra (abaixo). |
| STU033 | Levar ao projeto | Projeto (o aberto por trás do diário, ou o primeiro que a entrada cita), trecho (a entrada inteira ou uma das suas seções), título e tipo da nota. Ctrl+S cria a nota e guarda o vínculo nos dois sentidos. |
| STU031 | Nova entrada | Data (21/03 é o último 21 de março: o diário olha para trás), título (em branco, a página do dia), formato e etiquetas. Ctrl+S cria e abre no editor. |
| STU032 | Materiais dos projetos | Referências, citações e notas de todos os projetos, por categoria (Tab). Enter insere ao fim da entrada; a referência traz a linha `#+BIBLIOGRAPHY` do seu projeto quando o cabeçalho ainda não a tem. |
| STU035 | Entrada | Título, data, formato (o poema diz os seus versos e estrofes; o conto, as cenas) e etiquetas; abaixo, o texto, com as citações escritas por extenso: `(LAMPORT, 1978, p. 559)`. O poema guarda os seus versos, a citação longa entra quatro colunas, as cenas são separadas por `·   ·   ·`. `[` e `]` passam à entrada anterior e à seguinte; `e` edita; `M` insere um material; `C` completa o cabeçalho com as bibliografias das citações escritas à mão; `L` leva a entrada, ou uma seção, a um projeto (STU033); `N` abre a nota que veio dela, e o campo "Levada para" diz quais são. |
| STU036 | Agenda pessoal | Calendário e lista do mês só com o diário: as entradas (à direita do dia, a barra do que se escreveu) e as notas para uma data (à esquerda, `○`). `n` anota algo para um dia; `E` escreve a página do dia selecionado; `a` adia uma nota; `d` remove uma nota ou retira uma entrada. |

`=030` abre o Diarium de qualquer lugar; na tela inicial, `D` abre o diário e `A`, a agenda pessoal. Sobre um projeto aberto, os painéis do Diarium não mostram o projeto no alto nem na linha de estado, e as teclas do projeto (F5, F6, F9, `0` a `7`) não agem; F3 volta ao painel em que se estava.

## Materiais e citações

| Material | O que entra na entrada |
|---|---|
| Referência | `[cite:@chave]`, e `#+BIBLIOGRAPHY: ../../Proiecta/<projeto>/Bibliotheca/referencias.bib` no cabeçalho |
| Citação (nota de tipo citação) | o trecho num bloco `QUOTE`, com `[cite:@chave p.]`, e a bibliografia do projeto |
| Outra nota | `[[file:../../Proiecta/<projeto>/Notae/…][título]]` |

A leitura (STU035) escreve cada citação pelas bibliografias do cabeçalho. Uma chave escrita à mão, sem a bibliografia, ainda é encontrada em algum projeto, para que a leitura saia certa, e a linha de mensagem avisa: `1 citação sem #+BIBLIOGRAPHY: C completa`. `diario completa` acrescenta as linhas que faltam, uma por projeto.

## Busca

Em STU030, `b` ou `/` abre o filtro na terceira linha; Enter aplica e Esc limpa. A lista passa a se chamar ENCONTRADAS e a leitura rápida desce até a primeira palavra achada. As palavras valem sem acento e sem caixa (`relogio` acha "Relógio"); depois de `;`, campos restringem:

```text
cristal                              as entradas que têm a palavra
cristal; formato=diario              só nas páginas do dia
etiqueta=leitura; ano=2027           sem palavras, só os campos
lamport; de=01/03; ate=21/03         num intervalo de datas
```

Os campos são `etiqueta`, `formato`, `ano`, `de`, `ate` e `busca` (ou `texto`, as palavras). Um campo desconhecido é recusado e dito pelo nome. A mesma busca existe no shell, com a linha de cada entrada em que a palavra aparece: `studium diario busca lamport --etiqueta leitura`.

## Levar ao projeto

Uma ideia do diário às vezes vira trabalho. `diario leva` (ou `L` na leitura) faz dela uma nota do projeto, sem copiar o diário inteiro e sem perder a origem:

```org
#+TITLE: Sobre o tempo de Lamport
#+STUDIUM_DIARIO: 2027/2027-03-21-sobre-o-tempo-de-lamport.org
#+BIBLIOGRAPHY: ../../Bibliotheca/referencias.bib
#+STUDIUM_VISIBILITY: private

O tempo de Lamport não é o tempo do relógio: é a ordem do que pôde causar o quê. [cite:@lamport1978]
```

- A nota nasce no Acervo do Notae, **privada**: a escrita pessoal não chega a uma publicação por acidente. Torná-la pública é uma decisão na ficha da nota, como para qualquer outra.
- As linhas `#+STUDIUM_` do diário ficam no diário. Uma citação leva a bibliografia do próprio projeto. Um trecho que abre um bloco (um poema, uma citação longa) e não o fecha recebe o fechamento; um fechamento sem abertura fica de fora.
- A entrada ganha no cabeçalho `#+STUDIUM_LEVADO: tcc/sobre-o-tempo-de-lamport`, e o texto dela continua como estava. A leitura (STU035) mostra "Levada para" e `N` abre a nota; a ficha da nota (STU122) mostra "Do Diarium" e `D` volta à entrada.
- O trecho é a entrada inteira, uma seção (`--secao "Para lembrar"`, o título da seção sem acento nem caixa) ou linhas do arquivo (`--linhas 12-20`, que os editores mandam a partir da região marcada).

A nota é do projeto a partir daí: entra nas versões e na cópia do projeto, como qualquer nota. O diário não: o vínculo da nota diz de onde veio, mas a entrada continua só no Diarium.

## Agenda pessoal

A agenda pessoal lê só o Diarium. As notas para uma data ficam em `Diarium/Agenda/agenda.org`, com a mesma forma Org das agendas dos projetos (`** Ligar para a editora :nota:` e `<2027-03-29 seg 15:00>`); um título com data escrito numa entrada também aparece. Prazos, marcos e versões dos projetos não entram: a agenda de cada projeto continua em STU160, e a tela inicial reúne os compromissos de todos.

## Comandos

```text
studium diario hoje [--editar]                            a página de hoje
studium diario nova [título] [--data d] [--formato f] [--etiquetas "a, b"] [--editar]
studium diario lista [--ano 2027] [--formato poema] [--etiqueta leitura]
studium diario mostra <entrada>                           o texto, por arquivo ou data
studium diario edita <entrada>                            no editor, fora de qualquer projeto
studium diario materiais [--projeto tcc] [--tipo referência]
studium diario insere <entrada> <material> [--linha n]    tcc/@lamport1978time, tcc/nota/<id>
studium diario completa <entrada>                         as bibliografias que faltam no cabeçalho
studium diario busca [palavras] [--etiqueta e] [--formato f] [--ano 2027]
studium diario leva <entrada> <projeto> [--secao s] [--linhas a-b] [--titulo t] [--tipo nota|ensaio|tecnica]
studium diario retira <entrada> --confirmar               para Diarium/Retiradas
studium diario restaura <entrada>
studium diario nota nova "Ligar para a editora" 29/03 15h
studium diario nota lista [--todas]
studium diario nota adia <id> +7d
studium diario nota remove <id>
```

`diario hoje --json` e `diario nova --json` devolvem `arquivo` e `caminho`; `diario materiais --json` devolve, para cada material, `insercao` e `bibliografia`; `diario leva --json` devolve `projeto`, `nota` e `arquivo`. As integrações dos editores usam exatamente isso.

## Editores

- **Vim e Neovim.** `:StudiumDiario` abre a página de hoje de qualquer arquivo; `:StudiumDiario Um título` cria outra entrada. Numa entrada, `:StudiumBiblioteca` (`<LocalLeader>sl`) insere no cursor uma referência ou nota de qualquer projeto e põe a bibliografia no cabeçalho, numa só mudança desfeita com `u`; `:StudiumLevar` (`<LocalLeader>sL`, também no modo visual, com as linhas marcadas) leva a entrada a um projeto. A linha de estado mostra `Diarium`.
- **Emacs.** `M-x studium-diary` (`C-c s D`) abre a página de hoje; com `C-u`, pede um título. Numa entrada, `studium-insert-material` (`C-c s l`) insere um material de qualquer projeto e `studium-take-to-project` (`C-c s L`) leva a entrada, ou as linhas da região, a um projeto. O `studium-mode` liga nas entradas e mostra ` Diarium` na linha de modo.

O editor aberto para o diário não recebe `STUDIUM_PROJETO`: nenhuma integração trata a entrada como documento de projeto.
