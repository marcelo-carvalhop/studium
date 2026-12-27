# Studium — desenvolvimento e releases

- Probatio (candidata 1.0.0-rc.1): regressões dirigidas de TUI e integridade,
  tutorial, licença, documentação e empacotamento.
- Revisão de auditoria: regressões corrigidas; escala sintética da Bibliotheca,
  contratos, ADRs, manual pt_BR e gates automatizados de qualidade.
- Homologação de campo RC.1: ensaios executados aprovados (CI, escala,
  recuperação, FAT/exFAT, disco cheio, migração de dados 0.19, pacote Debian
  em Mint 22.3, editores, terminal e acessibilidade). Ver
  [resultados e limitações](docs/historico/HOMOLOGACAO_RESULTADOS_1.0.md).
- Revisão para liberação: [matriz R4](docs/requisitos/INTERFACE_CONFORMIDADE_R4.md),
  [notas de release](docs/releases/RELEASE_NOTES_1.0.md) e
  [revisão P0](docs/historico/REVISAO_P0_1.0.md). Versão preparada, nova CI,
  pacote e artefatos definitivos. Não confundir migração de dados com
  upgrade APT legado, nem homologação com aceitação em loja.
- Studium 1.0.0: publicação somente com critérios críticos de
  [roteiro de liberação](docs/releases/LIBERACAO_1.0.md) verificados e aprovação do mantenedor.

O projeto permanece local-first, para Linux, sem serviço de nuvem ou
dependência de IA; consultas bibliográficas externas somente sob solicitação.

## Evolução editorial 1.1–1.4

As obras são produtos de uma pesquisa, não a sua definição. O conteúdo
científico fica no Scriptorium, a composição na Compositio e a formatação
em modelos de publicação. O projeto continua local; nenhuma etapa pressupõe
IA, serviços de nuvem ou conexão para compor, ler e exportar uma obra.

| Versão | Entrega | Critério de liberação |
| --- | --- | --- |
| 1.1.0 | Compositio: separar projeto, texto e obra; papéis, títulos, tipo e norma por obra; árvore de chamadas; auditoria de limites; migração | Duas obras dos mesmos textos, exportações independentes, nenhuma alteração do original; projetos 1.0 abrem sem perda. |
| 1.2.0 | Compositio: composição avançada e edição verificável | Grupos e fragmentos, identificadores persistentes, índices e listas calculados, prévias estrutural/textual/PDF, edição congelada e normas por obra. |
| 1.3.0 | Dicionário científico integrado a Emacs, Vim e Neovim | Completar e inserir citações, notas, figuras, tabelas, fórmulas, código e referências cruzadas no buffer; validar sem alterar o acervo. |
| 1.4.0 | Exemplaria: biblioteca local de modelos de publicação | Importar e adaptar modelos LaTeX locais, validar em isolamento, exportar fontes editáveis e PDF; ODT/DOCX continuam suportados. |

O detalhamento, as dependências, os limites e os critérios de aceitação
encontram-se em [EVOLUCAO_EDITORIAL_1.1-1.4.md](docs/requisitos/EVOLUCAO_EDITORIAL_1.1-1.4.md).
Os fundamentos 1.1 e os sete incrementos 1.2 foram consolidados na
preparação da versão 1.2.0 (Compositio). Os testes da etapa final foram
confirmados pelo mantenedor no THEO. A publicação da árvore com metadados
1.2.0 ainda exige os gates do [roteiro de liberação](docs/releases/LIBERACAO_1.2.md);
não há criação retroativa de tag 1.1.0 neste procedimento.

A implementação de 1.3.0 (Dictionarium) está reunida numa entrega, com
[contrato e limites](docs/modulos/DICIONARIO.md). A publicação depende da
validação dos editores e da CI. A implementação 1.4.0 (Exemplaria) consolida o catálogo local e o fluxo
de adaptação. Consulte [Exemplaria](docs/modulos/EXEMPLARIA.md); a compilação PDF
isolada e a CI são gates da liberação.

## 1.5.0 — Firmitas

Consolidação antes de crescer: andamento contado e cancelamento dos comandos
lentos, interface que sobrevive a uma tela que falha, perfis com forma
estrita, arquivos menores e módulos sem ciclos de dependência, sem mudar
comandos, teclas, telas nem formatos. Consulte as
[notas de lançamento](docs/releases/RELEASE_NOTES_1.5.md); a CI e a homologação
no Mint são gates da liberação, como na 1.4. A Compositio fica mais simples de
organizar, sem mudar formatos: o texto nasce na obra, STU140 diz onde cada texto
está, um grupo recebe o seu texto de introdução, a obra começa pelo esqueleto
do seu tipo, e cada ação da composição tem a sua palavra no shell.
