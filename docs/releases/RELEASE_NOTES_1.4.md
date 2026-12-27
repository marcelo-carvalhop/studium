# Studium 1.4.0 — Exemplaria

Entrega de desenvolvimento. A publicação depende da CI e da homologação
do PDF isolado no Linux Mint.

- Modelos independentes do conteúdo, com variantes e revisões locais.
- Importação delimitada e inspeção lexical sem execução do conteúdo.
- Registro explícito de adaptadores, vínculo editorial e autorização por
  operação, com catálogo no STU185.
- Fontes LaTeX editáveis com recursos e manifesto; PDF em isolamento
  obrigatório, sem alterar os textos nem substituir pacotes anteriores.
- Apoio às edições congeladas; bibliografia CSL ou BibLaTeX explicitamente
  selecionada; os demais formatos mantêm o fluxo existente.

## Revisão da entrega

- O PDF de um modelo de terceiros sem hyperref, amssymb ou booktabs
  falhava com o corpo do Pandoc (`\hypertarget` indefinido), e a lista de
  referências dos exemplos não compilava com o Pandoc 3.1 (citeproc em
  parágrafos). O `manuscrito.tex` exportado ganha definições mínimas, só
  para o que o modelo não define; o ambiente `CSLReferences` serve às duas
  formas do Pandoc; blocos de código saem sem realce.
- `--bibliografia bibtex`: modelos com `.bst` próprio e natbib (EXM-012).
- `confere --compilar` e `p` em STU185 provam o adaptador com um documento
  sintético; a situação (compatível, parcial, falhou) aparece na lista
  (EXM-007, EXM-011).
- Conflitos entre modelo e composição ditos antes da escrita, e causa
  provável das recusas da compilação (EXM-008).
- Origem, licença e versão do modelo seladas no manifesto (EXM-010).
- Regras do perfil editorial contadas quando a obra usa um modelo (EXM-017).
- F1 abre a ajuda da tela (STU091): suas teclas, campos e colunas e só os
  comandos do que ela mostra; F1 outra vez, a referência completa (STU090).
  Nas tabelas, ← e → explicam a coluna.
- A rastreabilidade EXM-001 a EXM-017 está em [Exemplaria](../modulos/EXEMPLARIA.md).
- Comandos lentos dizem onde estão: o passo e, quando contam, quantos de
  quantos, sem estimativa; STU010 mostra um medidor e cancela também o backup,
  a conferência, a restauração e as exportações (UI-CMD-011).
- Toda tabela vazia diz o fato e o próximo passo (UI-TXT-004).
- O núcleo da Bibliotheca foi dividido em importação, exportação e auditoria,
  sem mudar comandos nem formatos.
- Uma tela que falha não encerra mais a interface: o motivo fica no lugar dela,
  e F3 volta. O mesmo para uma tecla, a linha de comando e o que roda em
  segundo plano; um histórico ilegível aparece como `versões ilegíveis`.
- Um perfil de formatação ou de destinatário seu que não pode ser usado é dito
  pelo nome do arquivo e pelo motivo, e não é trocado pelo embutido de mesmo
  nome; `studium diagnostico` também o aponta.
- `indice reconstroi` roda em segundo plano e diz qual índice e quantos
  documentos já leu.
- Organização interna sem mudança de comandos, teclas, telas ou formatos; a
  documentação foi para pastas, com um índice em [docs/README.md](../README.md).

Consulte [Exemplaria](../modulos/EXEMPLARIA.md) para comandos, dependências,
restrições de segurança e roteiro de homologação. A compilação não
certifica conformidade com uma publicação. Não há download de modelos,
sincronização em nuvem ou alteração automática da pesquisa original.
