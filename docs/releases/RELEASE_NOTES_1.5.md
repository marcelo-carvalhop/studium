# Studium 1.5.0 — Firmitas

Entrega de desenvolvimento, de consolidação: o que a 1.4 acrescentou fica mais
firme por dentro, e organizar o texto na Compositio fica mais simples. Nenhum
comando, tecla, código de tela ou formato de arquivo mudou de nome ou saiu; um
projeto da 1.4 abre como está, sem migração. A publicação depende da CI e da
homologação no Linux Mint, como a da 1.4.

## Organizar o texto na Compositio

- Um texto novo entra na obra: o formulário (STU141) mostra a obra, a principal
  por padrão, e o lugar. Vindo da composição (`n` em STU143), ele entra logo
  depois da chamada escolhida, no mesmo nível; "nenhuma" o deixa só no
  Scriptorium, como antes.
- STU140 diz onde cada texto está na obra principal (`2.1`, ou `fora`), na ordem
  dela; `i` põe na obra o texto da linha, e `M` abre a composição nele. Uma obra
  vazia abre nos textos disponíveis, com `i` à mão.
- Capítulos, seções e subseções: `>` põe a chamada dentro da de cima, `<` a tira,
  `u` e `b` mudam a ordem; a coluna Papel diz o que o nível faz do texto naquela
  obra. `h` mostra o sumário: as chamadas e, abaixo de cada texto, os títulos de
  dentro dele, numerados como sairão. A ajuda (F1) mostra as teclas pelo que se
  faz.
- O texto que abre um capítulo: um grupo (um título sem arquivo) recebe o seu
  texto com F4, e o que se escreve nele vem antes das seções; o grupo vira esse
  texto, com a mesma chamada, o mesmo nível e as mesmas seções.
- `scriptorium composicao esqueleto` põe na obra o que o tipo dela pede para
  começar (capa, folha de rosto, resumo, sumário, introdução, conclusão e
  referências numa monografia; menos num artigo), usando os textos que já
  existem.
- No shell, `scriptorium nova --obra … --depois …` e uma palavra para cada ação de
  `scriptorium compoe`: `scriptorium composicao inclui`, `exclui`, `sobe`,
  `desce`, `rebaixa`, `promove` e `move`. Consulte
  [Organizar a obra](../modulos/SCRIPTORIUM.md#organizar-a-obra).

## O que mais a pessoa vê

- Comandos lentos dizem onde estão: o passo e, quando contam, quantos de
  quantos, sem estimativa; STU010 mostra um medidor e cancela também o backup,
  a conferência, a restauração e as exportações (UI-CMD-011).
- Toda tabela vazia diz o fato e o próximo passo (UI-TXT-004).
- Uma tela que falha não encerra mais a interface: o motivo fica no lugar dela,
  e F3 volta. O mesmo para uma tecla, a linha de comando e o que roda em
  segundo plano; um histórico ilegível aparece como `versões ilegíveis`.
- Um perfil de formatação ou de destinatário seu que não pode ser usado é dito
  pelo nome do arquivo e pelo motivo, e não é trocado pelo embutido de mesmo
  nome; `studium diagnostico` também o aponta.
- `indice reconstroi` roda em segundo plano e diz qual índice e quantos
  documentos já leu.

## Por dentro

- Os módulos do conhecimento (Bibliotheca, Notae, Investigatio, Memoria,
  Scriptorium e a promoção de notas) não formam mais ciclo de dependências:
  cada um vê só os que estão abaixo dele. O que um deles mostra de um módulo
  acima (as âncoras das notas na auditoria da Bibliotheca, as citações dos
  textos na exportação, as hipóteses, os cartões e os textos promovidos nos
  vínculos de uma nota) chega como dado, reunido por `core/conhecimento`. Os
  sete comandos que precisam disso voltam, no registro, ao lugar que sempre
  tiveram na ajuda. As matrizes de literatura são um módulo próprio
  (`core/matriz`). O teste `camadas_e_dependencias` não admite mais exceção.
- O registro inteiro é conferido contra `tests/registro.txt`: nome, apelidos,
  argumentos, escopo, modo de execução e opções de cada comando, na ordem da
  ajuda. A ajuda dos comandos e as saídas dos que mudaram de módulo foram
  comparadas com as da versão anterior, byte a byte.
- O núcleo da Bibliotheca, o `manuscript`, o `scriptorium`, a `praesentatio`,
  as `notae`, o registro de comandos, a moldura e os painéis de obras foram
  divididos em arquivos menores, sem mudar comandos nem formatos; a linguagem
  de comandos passou para o `core`, e o curso de cada comando (segundo plano,
  cancelamento, resumo) é declarado com ele.
- Um só fluxo tar conferido serve à cópia do projeto e ao backup.
- A documentação foi para pastas, com um índice em [docs/README.md](../README.md);
  a página de manual lista todos os grupos de comandos.

Consulte o [CHANGELOG](../../CHANGELOG.md) para a lista completa e a
[arquitetura](../ARCHITECTURE.md) para as camadas.
