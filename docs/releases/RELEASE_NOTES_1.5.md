# Studium 1.5.0 — Firmitas

Entrega de desenvolvimento, de consolidação: o que a 1.4 acrescentou fica mais
firme por dentro. Nenhum comando, tecla, código de tela ou formato de arquivo
mudou de nome ou saiu; um projeto da 1.4 abre como está, sem migração. A
publicação depende da CI e da homologação no Linux Mint, como a da 1.4.

## O que a pessoa vê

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
