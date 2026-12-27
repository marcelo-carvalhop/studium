# Ordinatio: identidades, índice, busca, sessão e teclas

A 0.16.0 põe ordem no que já existia: arquivos divididos pelo que fazem, identificadores que não mudam quando o texto muda, um índice para a busca, a volta ao ponto em que se parou, teclas próprias, ajuda que se procura e uma linha de comando que diz sempre como terminou. Nenhum projeto muda de formato; o que se grava de novo fica fora dos projetos (índice, sessão) ou é uma linha que a pessoa pede (os identificadores dos cartões). Este documento diz como cada parte funciona e onde cada requisito está implementado e testado.

## Arquivos divididos (ORD-001, ORD-002)

A divisão seguiu o que cada parte faz, não o tamanho: a parte que muda junto ficou junto, e cada corte tem um cabeçalho interno pequeno, só com o que o outro lado usa.

| Antes | Depois |
|---|---|
| `core/praesentatio.cpp` | a composição, a auditoria e a escrita; os comandos em `core/praesentatio_comandos.cpp`; o que os dois usam em `core/praesentatio_interno.hpp` |
| `core/bibliotheca.cpp` | o catálogo, a leitura e a gravação; a consulta de metadados por DOI, PMID, ISBN e arXiv em `core/bibliotheca_metadados.cpp` (`core/bibliotheca_interno.hpp`) |
| `core/notae.cpp` | os registros e os comandos; a execução de blocos em `core/notae_execucao.cpp` (`core/notae_interno.hpp`) |
| quatro somas SHA-256 (o `sha256sum` externo e três leituras à mão) | `files::sha256_of`: sem vínculo (`O_NOFOLLOW`), só arquivo regular, em blocos de 1 MiB, com ponto de injeção de falha |

Os comandos, os formatos e as telas não mudaram com a divisão: os testes e as telas de referência ficaram idênticos, e a refatoração foi registrada à parte das mudanças de comportamento.

## Identidades (ORD-003, ORD-004)

| Entidade | Identificador | Onde fica | Renomear, mover, editar |
|---|---|---|---|
| Referência | a chave de citação (`davis2007`) | `registro.json` e `referencias.bib` | a chave é a identidade; título e arquivos mudam livremente |
| Nota | o identificador dado ao criar (`arbitragem`) | `.studium/notae/<id>.json`, com o caminho | mover o arquivo atualiza o caminho do registro; o identificador fica |
| Objetivo, hipótese, experimento | `O01`, `H01`, `EXP01` | `:ID:` no título Org | o título muda; o código fica |
| Cartão da Memoria | `:ID:` na gaveta do título, `#+MEMORIA[id]:` na linha | no próprio cartão | a pergunta muda, o cartão vai para outra nota: as revisões seguem |
| Compromisso da agenda | o `:ID:` do título Org (org-id), quando há | no título | título, data e arquivo mudam; o compromisso é o mesmo |
| Compromisso sem `:ID:` | um resumo de arquivo, título e data | calculado | muda quando um deles muda: é um endereço, não uma identidade |
| Obra, pacote da Praesentatio | o nome dado ao criar | o manifesto e o nome do arquivo | o título muda; o nome fica |
| Versão | o identificador do Git | o histórico | nunca muda |

Os cartões de antes da 0.16 não tinham identificador escrito quando eram feitos à mão: o identificador vinha da pergunta, e editar a pergunta perdia as revisões. `memoria ids` mostra cada cartão nessa situação, o identificador que ele usa hoje e quantas revisões estão guardadas nele; com `--confirmar`, escreve esse identificador no cartão, numa transação de todos os arquivos, e registra uma versão. Cada cartão é reconhecido de novo no arquivo como está naquele momento, pela linha e pela pergunta; um arquivo que mudou no meio para tudo, sem nada escrito.

Nada é adivinhado. Ficam para a pessoa, com o motivo:

- uma pergunta repetida em cartões sem identificador, quando algum deles tem revisões: não há como saber de quem são; a pessoa escreve à mão o identificador no cartão a que as revisões pertencem (`#+MEMORIA[id]:` ou `:ID:`), e o outro passa a poder recebê-lo;
- um identificador escrito duas vezes (um cartão copiado com ele): o segundo é recusado e dito; nunca se fundem dois cartões;
- um identificador inválido escrito à mão;
- revisões guardadas sem cartão nenhum (cartões removidos, ou perguntas editadas antes de haver identificador): continuam no estado e são contadas, nunca associadas a outro cartão.

A forma `#+MEMORIA[id]:` é uma palavra-chave do Org: nenhuma exportação a mostra, e o texto da pergunta e da resposta não muda. A 0.15 lê essas linhas como texto comum; ver "Voltar à 0.15.0".

## Índice (ORD-005)

O índice é derivado e descartável. Para cada documento de texto do projeto ele guarda o módulo, o título, a autoria, a data, as etiquetas, o identificador e o estado que os módulos conhecem, e as palavras do conteúdo sem acento e em minúsculas. A busca usa o índice para escolher os documentos que podem conter o texto e depois lê esses documentos como estão: o que se encontra é sempre o texto atual.

| | |
|---|---|
| Onde | `$XDG_CACHE_HOME/studium/indice/<espaço>/<escopo>.idx` (sem a variável, `~/.cache/studium/`), arquivo 0600 em pastas 0700. `<espaço>` é um resumo da pasta do espaço, não o caminho |
| Escopo | um índice por projeto; o Diarium tem o seu (`diario`) |
| Atualização | antes de cada busca, relido só o documento cujo tamanho, inode ou modificação (em nanossegundos) mudou; o que saiu, sai; gravado só quando algo mudou |
| Metadados dos módulos | etiquetas, identificador e estado das notas e das referências são conferidos a cada atualização, porque mudam no registro e não no arquivo |
| Nunca entra | pastas ocultas (`.studium`, com chaves e registros), vínculos, temporários, arquivos acima do limite de texto, `Notae/Versoes`, `Notae/Resultados`, as exportações, `Praesentatio/publicados`, as execuções dos experimentos e `Diarium/Retiradas` |
| Falhas | um índice ilegível, de outro formato ou de outra pasta é refeito; um índice que não se grava deixa a busca funcionando, mais lenta |
| Comandos | `indice reconstroi [-p projeto] [--todos] [--diario]`, `indice situacao` |

STU190 mantém o índice aberto enquanto está na tela: cada tecla só consulta a memória; o índice é relido quando o disco muda.

## Busca (ORD-006)

```text
studium busca prioridade tipo:notae etiqueta:can autor:duarte desde:2027-01-01 ate:31/03/2027
studium busca "barramento CAN" --todos --pagina 2 --limite 50
studium busca segredo --diario
```

| Filtro | Escolhe |
|---|---|
| `tipo:` | o módulo: `notae`, `bibliotheca`, `scriptorium`, `investigatio`, `memoria`, `agenda`, `praesentatio`; também `nota`, `referencia`, `texto`, `experimento`, `cartao` |
| `etiqueta:` | uma etiqueta do documento (`#+FILETAGS`), da nota ou da referência |
| `autor:` | parte do `#+AUTHOR` |
| `desde:`, `ate:` | a data do documento (`#+DATE`, ou o dia da modificação) |
| `estado:` | o estado da nota, a leitura da referência |
| `id:` | o identificador da nota, a chave da referência |
| `em:` | uma pasta do projeto: `em:Notae/Acervo` |

- O que não é filtro é o texto, procurado numa linha como foi escrito: maiúsculas não importam; acentos, sim (`--sem-acentos` faz `acao` achar `ação`). Um filtro de nome desconhecido é texto, como antes dos filtros. Um filtro sem valor ou uma data inexistente são recusados.
- Só filtros, sem texto: os documentos que passam, com o título.
- Escopo: o projeto do contexto; todos os projetos com `--todos` (e sem projeto, como antes); o Diarium só com `--diario`, e junto dos projetos só com `--todos --diario`.
- Páginas: `--limite` resultados por página (100), `--pagina`; "Há mais: --pagina 2." quando há.
- `--json` continua a lista da 0.15, com os campos que os editores leem (`project`, `relative`, `line`, `excerpt`), e acrescenta `title`, `kind` e `scope`.
- Sem expressão regular, sem rede, sem execução de nada.

## Sessão (ORD-007)

Ao fechar, o Studium guarda a tela de lista mais profunda da pilha e a linha escolhida nela, pelo identificador; ao abrir sem endereço, volta lá (configuração "Ao abrir": retoma, ou começa pelo início). O arquivo é `$XDG_STATE_HOME/studium/sessao.json` (sem a variável, `~/.local/state/studium/`), 0600, com os vinte espaços abertos por último, cada um por um resumo da sua pasta.

- Nada da pesquisa vai para lá: nenhum título, texto ou busca; só o projeto, o código da tela e o identificador da linha.
- Voltam as listas de cada módulo, a tela inicial e o Diarium. De uma ficha aberta, volta a lista de onde ela se abriu, na linha dela.
- A linha que não existe mais: a tela, no começo da lista, e o motivo. O projeto que não existe mais, ou um arquivo de sessão ilegível ou de outro formato: o início, e o motivo.
- Não é uma versão: é o estado da tela de uma pessoa.

## Desempenho (ORD-008)

`bash tools/desempenho.sh [binário] [quantidades]` cria um espaço sintético (vocabulário fixo, sem dado de ninguém) e mede a busca. Numa máquina virtual de dois núcleos, compilação de desenvolvimento:

| Documentos | Índice refeito do zero | Busca, índice morno | Com filtros | Sem resultado | Depois de um arquivo alterado | STU190 com a busca | Índice em disco |
|---|---|---|---|---|---|---|---|
| 1.000 (4 MB) | 0,04 s, 8,7 MB | 0,01 s, 8,7 MB | 0,01 s | 0,01 s | 0,01 s | 0,03 s | 0,5 MB |
| 10.000 (40 MB) | 0,50 s, 44,5 MB | 0,13 s, 47,6 MB | 0,13 s | 0,14 s | 0,15 s | 0,33 s | 4,5 MB |

Os números são o tempo de parede e o pico de memória do processo inteiro (`/usr/bin/time`). Desenhar e responder a uma tecla continuam no orçamento da seção 10 de [DESIGN.md](../DESIGN.md): o índice nunca é lido por `draw()`.

## Texto e datas (ORD-009)

- Uma sequência de terminal escrita num arquivo (CSI, OSC, DCS, APC, também as de C1) sai inteira do que se mostra, não só o ESC; os outros caracteres de controle viram espaço; o texto não muda no arquivo.
- Caracteres combinantes ocupam a coluna da letra; os largos (CJK, emoji) ocupam duas; o corte por largura não separa uma letra da sua marca nem divide um caractere largo.
- Datas civis (um prazo) são dias, sem fuso: não se convertem em UTC. Um instante (`iso_now`) leva o seu deslocamento. Anos bissextos, viradas de mês e de ano e os dias de mudança de horário são conferidos. Durações e tempos-limite usam o relógio monotônico.

## Comandos (ORD-010)

| Saída | Quando |
|---|---|
| 0 | o comando fez o que se pediu |
| 1 | a operação falhou, ou o que se conferiu tem problemas (`diagnostico`, `integridade verifica`) |
| 2 | a linha não segue a gramática: comando desconhecido, opção desconhecida, opção sem valor, argumento que falta; nada foi feito |

Um valor que o próprio comando recusa (uma data inexistente, uma tecla reservada, um filtro sem valor em `busca`) é falha da operação, código 1: a linha foi entendida, e o que ela pedia não pôde ser feito.

Os erros vão para a saída de erro, com `studium:` na frente; a saída padrão fica só com os dados, e `--json` nunca leva aviso nem sequência de terminal. `-p projeto` antes do comando não é mais tomado como valor da última opção. A ajuda, o lançador e o completar do bash, zsh e fish vêm do mesmo registro: o teste `ord_010_comandos_estaveis` confere que cada opção de cada comando está na ajuda dele e que cada sinônimo leva ao seu comando.

## Manutenção do histórico (ORD-011)

O histórico de um projeto é compactado quando os objetos soltos chegam ao limite da configuração "Compactação" (256; 1.024; manual). Medido: 83 versões ocupavam 2,7 MB soltas e 62 kB compactadas.

- Na interface, nunca no momento de uma tecla: depois de uma versão, ou ao fechar o projeto, o pedido vai a uma linha de execução própria, com prioridade baixa de processador e de disco; no máximo um trabalho por repositório e quatro esperando; o mesmo repositório não de novo antes de um minuto, para não repetir em laço. Fechar a interface cancela o trabalho em curso e espera por ele.
- No shell, o comando que registra a versão compacta em seguida, rápido quando não há o que compactar. `versao compacta` compacta agora.
- Nunca se apaga nada: o Git recebe `gc.pruneExpire=never`, `gc.reflogExpire=never`, `gc.reflogExpireUnreachable=never` e `gc.worktreePruneExpire=never`. Uma compactação cortada no meio só deixa um pacote incompleto, que a próxima descarta.

## CSV (ORD-012)

`base/csv` lê e escreve CSV como a RFC 4180 o tem, para todos os módulos:

- Leitura: vírgula, ou o ponto e vírgula ou a tabulação que o cabeçalho usa; aspas com a aspa dobrada dentro; LF e CRLF; quebras de linha, separadores e qualquer UTF-8 dentro das aspas; linhas em branco não são registros. Todo registro tem as colunas do primeiro, ou o arquivo inteiro é recusado; o erro diz a linha.
- Escrita: aspas quando precisa, e também quando o campo tem qualquer dos três separadores, para que um leitor que adivinha o separador pelo cabeçalho sempre ache o certo.
- Modo bruto (o padrão): os valores exatos; o que uma planilha tomaria por fórmula (começa com `=`, `+`, `-`, `@`, tabulação ou CR, e não é número) é contado e dito.
- Modo planilha (`--planilha`): esses campos recebem um `'` na frente, os números (também negativos) nunca; o arquivo leva o BOM do UTF-8, para a planilha reconhecer os acentos; a quantidade de campos alterados é dita.
- `referencia exporta csv [--planilha] [--separador ,|;|tab]`: a chave, cada campo do registro, a leitura e se a referência está retirada ou sem fonte.
- O alvo de fuzzing `fuzz_csv` confere a ida e volta com cada separador e cada fim de linha, e que o modo planilha só muda as fórmulas.

## Teclas (UX-001, UX-002)

Cada ação geral tem a sua tecla de função e a sua letra. Um terminal que guarda F2 ou F10 para si não envia nada por elas; a pessoa dá à ação outra tecla:

```text
studium teclas lista
studium teclas define novo ctrl+o
studium teclas define ajuda f12 --perfil este
studium teclas padrao
studium teclado testa
```

- Ações: `ajuda` (F1), `novo` (F2), `voltar` (F3), `editar` (F4), `calendario` (F5), `versoes` (F6), `acima` (F7), `abaixo` (F8), `busca` (F9), `comando` (F10).
- Teclas aceitas: F1 a F12, Ctrl ou Alt com uma letra. Recusadas: as letras sozinhas (são das telas), Ctrl+C, D, G, H, I, J, L, M, N, P, Q, S, U, V e Z (gerais, de mover, de editar ou do terminal), Alt+N, Alt+V e Alt+X.
- A tecla de função de outra ação, ou a tecla própria de outra ação, é recusada; com `--substitui`, passa a esta, e a outra fica com a letra e o comando.
- A tecla própria vira a tecla de função antes de qualquer painel; onde se digita texto, nunca. O rodapé mostra a tecla própria no lugar da de função.
- Perfis: pelo nome do terminal (`$TERM`), em `<espaço>/.studium/teclas.json`; `padrao` vale para os terminais sem perfil próprio; `--perfil este` usa o terminal atual. Um arquivo ilegível dá as teclas padrão e é dito; não é regravado.
- `teclado testa` mostra os bytes de cada tecla e o que o Studium entende, o terminal, as cores e as dimensões; `q` duas vezes encerra. Só lê as teclas do teste, não guarda nada, e devolve o terminal como estava.

## Histórico de comandos (UX-003)

A linha de comando da interface lembra, enquanto roda, tudo o que se digitou; `.studium/historico` (0600) guarda só o que é feito de nomes que o Studium deu: identificadores, chaves, códigos, projetos, versões. Nunca um título, uma pergunta, uma busca, nada do Diarium nem da configuração. Configuração "Comandos guardados": filtrado ou desligado. `comandos lista` mostra o que está guardado; `comandos limpa` apaga, sem tocar na pesquisa. Completar (Tab no shell) conhece, além dos projetos e das chaves, os cartões, as notas, as hipóteses, os experimentos, os pacotes, as entradas do Diarium e da Lixeira, as operações e as tarefas, cada um no seu comando.

## Seleção e volta (UX-004, UX-007)

Cada linha das listas principais tem a identidade do que mostra. Quando a lista se refaz (uma mudança no disco, um filtro), o cursor e as operações pendentes seguem essa identidade, não a posição. A linha que saiu da lista é dita ("A linha escolhida saiu da lista"), e a operação pendente sobre ela é desfeita e dita: nunca passa, em silêncio, para a vizinha. Os módulos são irmãos debaixo da visão geral: F3 de qualquer um volta a ela; o que se abre de um módulo volta a ele, na mesma linha. O Diarium abre sobre o projeto sem trocá-lo; outro projeto, só quando nomeado.

## Ajuda (UX-005)

- `studium ajuda =112` (ou `112`, `STU112`): a tela, como abri-la e os comandos do seu módulo. `studium ajuda telas`: todas.
- `studium ajuda planilha`: sem comando com esse nome, os comandos que falam da palavra na descrição ou nas opções.
- Em STU090, `b` mostra só os comandos com uma palavra; Esc mostra todos.

## Desfazer (UX-006)

`versao desfaz` mostra o que a última versão mudou e o que voltaria; com `--confirmar`, os arquivos voltam ao que eram antes dela, numa transação, e uma versão nova registra isso. A versão desfeita continua no histórico. É recusado quando um desses arquivos mudou depois da versão, quando a versão criou arquivos (apagar é da pessoa), quando tocou a origem ou a ficha do projeto, e na primeira versão. O que não se desfaz assim (apagar da Lixeira, a poda dos backups) continua pedindo confirmação e dizendo que não volta.

## Terminal (UX-008, UX-010)

- Contraste alto (configuração "Contraste"): os mesmos tokens com os mesmos significados, cada texto mais claro sobre fundo preto; cada tinta contrasta mais que na paleta normal, sobre a tela e sobre a linha selecionada ([DESIGN.md](../DESIGN.md), 3.4).
- `TERM=dumb`, vazio ou sem terminal nos dois lados: a interface não abre, e diz como ter o mesmo em texto (`studium ajuda`, `studium tela <código>`). Sem cor, sem símbolos ou em ASCII, como antes.
- O terminal volta como estava ao sair por uma tecla, por `SIGTERM`, depois de um editor que falhou; Ctrl+C só diz como sair; uma nova dimensão é desenhada na hora; uma saída fechada antes do fim (`| head`) termina o comando sem queda. `SIGKILL` e falta de energia não deixam o programa devolver o terminal: `reset` (ou `stty sane`) o devolve.

## Voltar à 0.15.0

- Os cartões com `#+MEMORIA[id]:` são lidos pela 0.15 como texto comum, não como cartões; os com `:ID:` na gaveta continuam cartões. Antes de voltar, retire `[id]` das linhas (as revisões ficam no estado, com o identificador).
- `indice/`, `sessao.json` e `teclas.json` são ignorados.
- `busca` volta a procurar só o texto, sem filtros, e nas cópias também.
- Os códigos de saída 2 viram 1.

## Rastreabilidade da Ordinatio

| Requisito | Prioridade | Situação | Onde | Testes |
|---|---|---|---|---|
| ORD-001 Refatoração por responsabilidade | P1 | feito para Praesentatio, Bibliotheca e Notae; os demais ficam inteiros, sem divisão que reduza risco | `core/*_comandos`, `*_metadados`, `*_execucao`, `*_interno.hpp` | toda a suíte e as telas de referência, idênticas |
| ORD-002 Serviços compartilhados | P1 | feito para o SHA-256 de arquivos | `base/files` (`sha256_of`) | `reg_int_011_*`, `sha256_vetores_conhecidos` |
| ORD-003 Identidades permanentes | P1 | feito para cartões e compromissos; tabela acima | `core/memoria`, `core/agenda` | `ord_004_identificadores_escritos`, `ord_003_compromisso_com_identificador` |
| ORD-004 Migração de identificadores | P0 | feito | `core/memoria` (`id_plan`, `write_ids`), `memoria ids` | `ord_004_identificadores_escritos` |
| ORD-005 Índice | P1 | feito | `core/indice` | `ord_005_006_busca_com_indice`, `ord_005_indice_descartavel` |
| ORD-006 Busca com escopo | P1 | feito; sem busca aproximada | `core/indice`, `busca`, STU190 | `ord_005_006_…`, `ord_006_paginas_e_escopos`, `ord_006_painel_igual_ao_shell` |
| ORD-007 Sessão | P1 | feito para tela e linha; filtros e posição do leitor não voltam | `app/sessao`, `app/app` | `ord_007_sessao_retomada` |
| ORD-008 Escala | P1 | medido para a busca; demais telas no orçamento de sempre | `tools/desempenho.sh` | `orcamento_de_desempenho` |
| ORD-009 Unicode e datas | P1 | feito | `base/text`, `base/date` | `ord_009_texto_na_tela`, `ord_009_datas_civis` |
| ORD-010 Comandos estáveis | P1 | feito | `app/cli`, `app/commands`, `base/error` | `ord_010_comandos_estaveis` |
| ORD-011 Manutenção do histórico | P1 | feito | `app/manutencao`, `core/history` | `ord_011_manutencao_do_historico` |
| ORD-012 CSV | P1 | feito para a Bibliotheca; matriz de literatura na 0.17 | `base/csv`, `referencia exporta csv` | `ord_012_csv_de_ida_e_volta`, `ord_012_catalogo_em_csv`, `fuzz_csv` |
| UX-001 Teclas próprias | P1 | feito | `app/teclas`, `app/app` | `ux_001_teclas_proprias` |
| UX-002 Teste do teclado | P2 | feito | `teclado testa`, `term/terminal` (`RawKeys`) | `ux_002_sequencias_de_teclas`, `teclas` |
| UX-003 Histórico e completar | P2 | feito | `app/launcher`, `app/cli` | `ux_003_historico_de_comandos` |
| UX-004 Seleção pela identidade | P1 | feito nas listas principais | `ui/table`, painéis | `ux_004_selecao_pela_chave` |
| UX-005 Ajuda pesquisável | P1 | feito | `ajuda`, STU090 | `ord_010_comandos_estaveis`, `referencia_das_telas` |
| UX-006 Desfazer | P1 | feito para a última versão | `versao desfaz` | `ux_006_desfaz_a_ultima_versao` |
| UX-007 Navegação | P2 | conferido; nenhum vínculo do leitor é seguido, por desenho | `app/app` | `ux_007_navegacao_entre_materiais` |
| UX-008 Acessibilidade | P1 | feito; sem certificação de leitor de tela | `ui/theme`, `app/cli` | `contraste`, `ux_008_terminal_e_contraste` |
| UX-010 Ciclo de vida do terminal | P1 | feito; testado em PTY com xterm-256color | `term/terminal`, `app/app` | `ux_010_ciclo_de_vida_do_terminal`, `terminal_real` |

Os testes estão em `tests/test_ordinatio.cpp`, salvo os de `base` (`tests/test_base.cpp`), da Memoria (`tests/test_memoria.cpp`), da agenda (`tests/test_core.cpp`), da Bibliotheca (`tests/test_bibliotheca.cpp`) e do terminal (`tests/test_panels.cpp`).
