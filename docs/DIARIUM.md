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
│   ├── Colecoes/poemas.org                uma coleção: a lista ordenada das entradas (0.18.0)
│   ├── Indice/indice.org                  o índice pessoal: pessoas, lugares e temas (0.18.0)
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
| STU030 | Diarium | O que se escreveu hoje e no ano, a pasta e as entradas, das mais novas às mais antigas; a página de um dia aparece como "página do dia", e não repete a data. Em janelas de 30 linhas ou mais, a leitura rápida mostra abaixo da lista o começo da entrada da linha, com as citações por extenso. `E` escreve a página de hoje (cria na primeira vez e abre no editor); `n` cria outra entrada; Enter lê; `e` edita; `M` abre os materiais dos projetos para a entrada da linha; `A` abre a agenda pessoal; `t` vai à entrada de hoje; `R` prepara a revisão da semana na linha de comando (troque por `mes` ou `ano`); `d` retira (Enter confirma); `b` ou `/` filtra (abaixo). |
| STU033 | Levar ao projeto | Projeto (o aberto por trás do diário, ou o primeiro que a entrada cita), trecho (a entrada inteira ou uma das suas seções), título, tipo da nota e vínculo (não, por padrão). A tela diz que o trecho vira uma nota privada, com as versões e as cópias do projeto; Ctrl+S cria a nota e, só com o vínculo, o guarda nos dois sentidos. |
| STU031 | Nova entrada | Data (21/03 é o último 21 de março: o diário olha para trás), título (em branco, a página do dia), formato e etiquetas. Ctrl+S cria e abre no editor. |
| STU032 | Materiais dos projetos | Referências, citações e notas de todos os projetos, por categoria (Tab). Enter insere ao fim da entrada; a referência traz a linha `#+BIBLIOGRAPHY` do seu projeto quando o cabeçalho ainda não a tem. |
| STU035 | Entrada | Título, data, formato (o poema diz os seus versos e estrofes; o conto, as cenas) e etiquetas; abaixo, o texto, com as citações escritas por extenso: `(LAMPORT, 1978, p. 559)`. O poema guarda os seus versos, a citação longa entra quatro colunas, as cenas são separadas por `·   ·   ·`. `[` e `]` passam à entrada anterior e à seguinte; `e` edita; `M` insere um material; `C` completa o cabeçalho com as bibliografias das citações escritas à mão; `L` leva a entrada, ou uma seção, a um projeto (STU033); `N` abre a nota que veio dela, e o campo "Levada para" diz quais são. "Coleções" e "Relações" aparecem quando a entrada tem. |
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

Os campos são `etiqueta`, `formato`, `ano`, `de`, `ate`, `colecao` e `busca` (ou `texto`, as palavras). Um campo desconhecido é recusado e dito pelo nome. A mesma busca existe no shell, com a linha de cada entrada em que a palavra aparece: `studium diario busca lamport --etiqueta leitura`.

## Levar ao projeto

Uma ideia do diário às vezes vira trabalho. `diario leva` (ou `L` na leitura) faz dela uma nota do projeto, sem copiar o diário inteiro. Desde a 0.18.0, o comando diz antes o que acontece (o trecho vira uma nota privada do projeto e passa a ter as versões e as cópias dele) e só leva com `--confirmar`; e a origem fica guardada nos dois sentidos só com `--vinculo` (em STU033, o campo Vínculo). Com o vínculo:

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

## Revisões de um período (0.18.0)

`diario revisao semana`, `diario revisao mes` e `diario revisao ano` (com `--data` para outro período) abrem uma entrada com o que o período teve: as datas, a contagem, as palavras, a última entrada, e um link para cada uma; abaixo, o título `* Síntese`, para você escrever. A entrada leva `#+STUDIUM_REVISAO: mes 2027-03` e a etiqueta `revisao`, e é feita uma vez: pedida de novo, abre a que existe, com o que você escreveu. A semana é a da ISO 8601 (de segunda a domingo; a semana da virada do ano tem o número do ano da quinta-feira). Nada é resumido pelo programa.

`diario lista --periodo semana|mes|ano [--data d]`, ou `--de` e `--ate`, lista as entradas do período com a contagem, as palavras e a data da última; um período sem entradas diz isso, com as datas.

## Índice pessoal e relações (0.18.0)

Pessoas, lugares e temas ficam em `Diarium/Indice/indice.org`, um título para cada um, com o identificador na gaveta:

```org
* Maria Duarte :pessoa:
:PROPERTIES:
:ID:       maria-duarte
:END:
```

Uma entrada os cita por links de identificador do Org, `[[id:maria-duarte][Maria]]`, que o Emacs também segue. Basta o nome escolhido: nenhum outro dado é pedido. `diario indice novo pessoa "Maria Duarte"` (ou `lugar`, `tema`) acrescenta; `diario indice lista` mostra quantas entradas citam cada um; `diario indice mostra <id>` as lista, com a linha; `diario indice renomeia <id> "Novo nome"` muda só o título, e os links continuam valendo pelo identificador; `diario indice confere` aponta os links para identificadores que não estão no índice e os títulos sem `:ID:`.

`diario relaciona <entrada> <outra> --como continua` relaciona duas entradas, num sentido, com o que a relação é; a linha `#+STUDIUM_RELACAO:` fica no cabeçalho da primeira. `diario relacoes <entrada>` mostra os dois sentidos, e a leitura (STU035) também; `--remove` desfaz. Tudo fica no Diarium, com a permissão só do dono: o índice e as relações não entram na busca dos projetos, em cópias nem em publicações, e nada é reconhecido por um serviço de fora.

## Coleções (0.18.0)

Uma coleção reúne escritos (poemas, ensaios, estudos de idioma) sem copiar o texto: é um arquivo Org em `Diarium/Colecoes/<id>.org`, com o título, uma descrição opcional e a lista ordenada das entradas, uma por linha, como links. `diario colecao nova "Poemas"`, `inclui <coleção> <entrada> [--posicao n]`, `tira`, `move <entrada> <de> <para>` (as duas mudanças juntas, ou nenhuma), `ordena <coleção> <entrada> <posição>`, `renomeia <coleção> "Título"` (o identificador fica), `lista` e `mostra`. Uma entrada pode estar em mais de uma coleção. A lista e o filtro aceitam `colecao=poemas`. Não é preciso projeto nenhum.

## Exportação e backup do diário (0.18.0)

`diario exporta <pasta> --entradas 2027-03-21.org` (ou `--colecao`, `--de` e `--ate`, `--etiqueta`) grava um arquivo `diario-AAAA-MM-DD.org` (ou `--como md`, `txt`) só com as entradas escolhidas e os campos escolhidos (`--campos titulo,data,etiquetas,texto`). Sem `--confirmar`, mostra o que sairia. O destino fica fora do espaço de trabalho, que as cópias e as versões dos projetos alcançam. As linhas do cabeçalho não saem, e um link para um arquivo sai como o texto dele: o caminho diria onde as coisas estão.

`diario backup <pasta>` grava um backup só do Diarium, `studium-diario-AAAAMMDD-HHMMSS.tar.gz`, com o SHA-256 de cada arquivo, como os backups do espaço (`--para <chave>` ou `--senha` cifram com o `age`). `studium backup verifica` o confere, e `studium backup restaura <arquivo> <pasta nova>` o abre numa pasta que ainda não existe. A lista e a poda dos backups do espaço não o contam.

A cópia de um projeto (`.studium`) e as publicações não levam nada do diário: uma nota levada a um projeto é do projeto; a entrada continua só no Diarium.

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
studium diario leva <entrada> <projeto> [--secao s] [--linhas a-b] [--titulo t] [--tipo nota|ensaio|tecnica] [--vinculo] --confirmar
studium diario lista [--periodo semana|mes|ano] [--data d] [--de d] [--ate d] [--colecao c]
studium diario revisao <semana|mes|ano> [--data d] [--editar]
studium diario indice novo|lista|mostra|renomeia|confere
studium diario relaciona <entrada> <outra> [--como texto] [--remove]
studium diario relacoes <entrada>
studium diario colecao nova|lista|mostra|inclui|tira|move|ordena|renomeia
studium diario exporta <pasta> [--entradas a,b] [--colecao c] [--de d] [--ate d] [--campos ...] [--como org|md|txt] --confirmar
studium diario backup <pasta> [--para chave | --senha] [--prever]
studium diario retira <entrada> --confirmar               para Diarium/Retiradas
studium diario restaura <entrada>
studium diario nota nova "Ligar para a editora" 29/03 15h
studium diario nota lista [--todas]
studium diario nota adia <id> +7d
studium diario nota remove <id>
```

`diario hoje --json` e `diario nova --json` devolvem `arquivo` e `caminho`; `diario materiais --json` devolve, para cada material, `insercao` e `bibliografia`; `diario leva --json` devolve `projeto`, `nota`, `arquivo` e `vinculo`. As integrações dos editores usam exatamente isso.

## Editores

- **Vim e Neovim.** `:StudiumDiario` abre a página de hoje de qualquer arquivo; `:StudiumDiario Um título` cria outra entrada. Numa entrada, `:StudiumBiblioteca` (`<LocalLeader>sl`) insere no cursor uma referência ou nota de qualquer projeto e põe a bibliografia no cabeçalho, numa só mudança desfeita com `u`; `:StudiumLevar` (`<LocalLeader>sL`, também no modo visual, com as linhas marcadas) leva a entrada a um projeto, depois de dizer que o trecho passa a ter as versões do projeto e de perguntar pelo vínculo. A linha de estado mostra `Diarium`.
- **Emacs.** `M-x studium-diary` (`C-c s D`) abre a página de hoje; com `C-u`, pede um título. Numa entrada, `studium-insert-material` (`C-c s l`) insere um material de qualquer projeto e `studium-take-to-project` (`C-c s L`) leva a entrada, ou as linhas da região, a um projeto, perguntando antes pelo vínculo. O `studium-mode` liga nas entradas e mostra ` Diarium` na linha de modo.

O editor aberto para o diário não recebe `STUDIUM_PROJETO`: nenhuma integração trata a entrada como documento de projeto.
