# Evolução editorial do Studium — 1.1.0 a 1.4.0

## Premissas

- C++20, Linux desktop, CLI/TUI, editores externos, Org como fonte de verdade.
  DESIGN.md continua normativo. Acesso ao disco em refresh/ações, nunca em draw.
- Um projeto é uma pesquisa. Pode produzir zero, uma ou várias obras. Uma obra
  define estrutura, tipo, ordem, autoria editorial, norma, idioma e publicação.
- Um texto do Scriptorium é uma unidade de redação Org, sem necessidade de
  declarar previamente seu gênero editorial. Uma chamada de composição tem
  seu próprio papel, título e nível. O arquivo original não é reescrito.
- Bibliotheca guarda fontes; Notae, notas e materiais; Investigatio, evidências
  experimentais; Scriptorium, redação; Compositio, chamadas de redação e
  elementos gerados. A passagem de qualquer outro conteúdo é mediada por uma
  transclusão válida em um texto, uma citação ou uma promoção explícita.
- Compatibilidade com a 1.0, persistência aberta, validação antes de gravar,
  reprodutibilidade, sem acesso externo implícito e sem IA.

## 1.1.0 — Fundamentos da Compositio

| Requisito | Critério | Estado no primeiro incremento |
| --- | --- | --- |
| C11-01 | STU000, STU001, STU100 e STU103 não exigem natureza editorial ou estilo de citações; prazo de pesquisa independente | Implementado; metadados e parâmetros CLI antigos preservados para compatibilidade. |
| C11-02 | STU141 cria um texto Org neutro; papel e título escolhidos em STU143 | Implementado; comandos e formatos legados continuam legíveis. |
| C11-03 | Tipo e norma CSL independentes por obra; distinguir herança e ausência de norma | Implementado; catálogo CSL é local, exportação com citações exige estilo instalado quando selecionado. |
| C11-04 | Chamada tem papel, título e nível próprio; mesmo texto em obras distintas não altera origem | Implementado para arquivos inteiros. |
| C11-05 | Árvore editável em pré-ordem; mover uma chamada move seus descendentes; promover/rebaixar não produz saltos de nível | Implementado para chamadas de arquivos inteiros. |
| C11-06 | Incluir diretamente apenas textos Org da raiz do Scriptorium e elementos gerados; invalidar chamadas repetidas ou externas | Implementado para as diretivas reconhecidas; revisão completa do esquema e de diretivas desconhecidas ainda necessária. |
| C11-07 | Abrir o legado sem migração destrutiva; comando explícito de adoção dos valores legados e plano de reversão | Implementado por obra: adoção explícita com composicao migra; migração em lote ainda pendente. |
| C11-08 | Identificador persistente de chamada; preservar configuração ao retirar/reincluir; novos projetos começam sem composição implícita | Pendente. A primeira entrega mantém o comportamento da obra principal da 1.0 quando ainda não gravada. |
| C11-09 | Auditorias e testes automatizados para cada invariante; validar três dimensões TUI, monocromático, ASCII, regressão e CI | Testes locais; homologação da versão ainda pendente. |

### Contrato inicial do arquivo de composição

O arquivo Org disponível em `Scriptorium/Estrutura/<obra>.org` é a fonte
da estrutura. As palavras-chave `#+STUDIUM_OBRA:` e
`#+STUDIUM_NORMA:` descrevem a obra. Ausência de norma explícita herda o
campo anterior; uma palavra-chave de norma vazia constitui ausência
explícita. `#+STUDIUM_PAPEL:` e `#+STUDIUM_TITULO:` se aplicam à próxima
chamada de texto. O nível são os asteriscos de seu cabeçalho Org (1–6);
`#+INCLUDE: "../texto.org" :lines "N-" :minlevel L` chama o corpo original.
O compilador da obra desloca o menor nível interno para L; não altera o
arquivo de origem. Elementos gerados, pré/pós-textuais e conclusões ficam na
raiz e não têm descendentes. A árvore da chamada limita-se a seis níveis;
se os cabeçalhos internos excederem esse limite, a compilação notifica erro.
A primeira chamada tem nível 1 e as demais não saltam níveis. Um arquivo
não pode aparecer duas vezes na mesma obra neste incremento; fragmentos
com IDs independentes pertencem à 1.2.

Um editor externo pode corrigir a estrutura, mas o Studium gera chamadas
canônicas. Se o leitor detectar chamada direta inválida, metadados
editoriais inválidos ou estrutura inválida, não deve normalizar em silêncio,
nem exportar a composição. Consulte a auditoria em STU143 e edite
externamente com E. Uma chamada não se confunde com uma cópia do texto.

Comandos (também no lançador):
- `scriptorium composicao tipo <tipo> [--obra <id>]`
- `scriptorium composicao papeis`
- `scriptorium composicao migra [--obra <id>]` (adotar tipo e norma legados)
- `scriptorium composicao papel <arquivo> <papel> [--obra <id>]`
- `scriptorium composicao titulo-texto <arquivo> "<título>" [--obra <id>]`
- `scriptorium composicao norma <estilo> [--obra <id>]` (nenhuma/herdar)
- `scriptorium compoe <arquivo> --acao promover|rebaixar [--obra <id>]`
- `scriptorium composicao lista --json [--obra <id>]`

STU143: F papel; L título da chamada; K tipo da obra; J norma; < promove;
> rebaixa; u/b move subárvore entre irmãos. Para excluir uma chamada
que tem descendentes, reestruture primeiro. Escolha de tipo e papel não
modifica a autoria, dados de pesquisa nem gênero legado do arquivo.

## 1.2.0 — Composição avançada

- C12-01: separar o ID estável da chamada do arquivo, título e posição;
  permitir grupos editoriais sem arquivo e fragmentos selecionados por
  ID Org, nunca por uma faixa de linhas que perde identidade. Detectar
  ciclos e duplicação de objetos/âncoras; auditar alterações externas.
- C12-02: definir hierarquia editorial completa, tipos estruturais limitados,
  regras de títulos e numeração por nível; distinguir cabeçalho interno,
  capítulo, seção, subseção, parte, apêndice, anexo, conteúdo não numerado.
  Reordenar/retirar subárvores com confirmação e reversão; não partir um bloco.
- C12-03: prévia da árvore (STU143), texto compilado (STU145) e PDF gerado
  sob demanda; conservar posição de leitura e oferecer navegação por âncora.
- C12-04: sumário por profundidade, listas de figuras/tabelas/abreviaturas,
  índice remissivo, glossário, notas de rodapé e outros elementos editoriais
  existentes; números e referências calculados na ordem da obra.
  Números de página somente após composição final paginada.
- C12-05: metadados editoriais por obra, idioma, autores e afiliações,
  perfil e norma, bibliografia derivada apenas das citações usadas, prazo
  editorial vinculado à Agenda por ID, metas opcionais de palavras.
- C12-06: promoção explícita de nota/ensaio publicável a texto, com cópia
  rastreada e proveniência; sem expor metadados privados. Transclusões
  continuam ancoradas aos respectivos identificadores.
- C12-07: edição congelada com revisão, manifesto, SHA-256, materiais,
  estilo e versão das ferramentas; exportação reproduzível tanto quanto o
  conjunto de ferramentas permita. Nunca substituir edição congelada.
- C12-08: auditar por obra; bloquear erros de fonte, chaves, hierarquia e
  privacidade; indicar localização exata. Isolar arquivos de exportação e
  conservar resultado anterior se a nova exportação falhar.

Aceitação: uma pesquisa sustenta, simultaneamente, artigo e monografia,
com ordens, autores, referências e normas diferentes; capítulos internos
compostos e exportados sem alterar arquivos de redação; nenhum índice
desatualizado na edição exportada.

## 1.3.0 — Dicionário de redação

- D13-01: catálogo derivado dos registros da Bibliotheca, materiais
  publicáveis do Notae, artefatos autorizados do Investigatio e âncoras
  presentes no Scriptorium. Identificadores tipados e estáveis.
- D13-02: busca por chave, texto, autor, ano, título, etiqueta, tipo, origem e
  estado. Distinguir referência retirada, ausente, duplicada e desatualizada.
- D13-03: especificar API CLI versionada, JSON ou linhas bem definidas,
  tolerante a Unicode e caminhos com espaços; cache reconstruível e
  atualização local por mudança. Não indexar conteúdo privado desnecessário.
- D13-04: integração nativa e opcional Emacs (completion-at-point/read),
  Vim e Neovim (omni-completion/completion integrada), com seleção no cursor
  real sem gravar um buffer não salvo nem lançar editor concorrente.
- D13-05: inserir sintaxe canônica de citação e localizador, referência
  cruzada, nota de rodapé, fórmula, tabela, figura, código ou transclusão;
  nunca inserir o documento-fonte bruto em lugar de uma referência.
- D13-06: consulta inversa de usos por obra e texto; validação contextual
  com arquivo/linha/coluna; não modificar automaticamente o manuscrito.
- D13-07: reutilizar STU142, guias F1, comandos e integrações existentes;
  nenhum novo serviço residente ou mecanismo de busca remota.

Aceitação: concluir um manuscrito no editor com buffer ainda não salvo,
sem sair para procurar identificadores, com inserção exata, busca local
e validação de citações e objetos.

## 1.4.0 — Exemplaria

Não há fonte única de modelos de publicação. O catálogo local será
extensível e independente do motor de composição. Não será criado um
rastreador de templates nem uma integração com serviço de nuvem.

- E14-01: separar conteúdo, estrutura, perfil bibliográfico (CSL/BibLaTeX)
  e modelo de diagramação. Um modelo não redefine o significado do texto.
- E14-02: catálogo local de templates e variantes (classe, tipo de obra,
  idioma, motor, licença, origem, versão, checksum, dependências).
- E14-03: importação de arquivo/diretório LaTeX e ZIP local com limites de
  tamanho, entradas e profundidade. Recusar travessia de diretório, links,
  caminhos absolutos e sobrescrita da versão anterior.
- E14-04: inspeção de .tex/.cls/.sty/.bib/.bst e recursos; detectar classe,
  opções, pacotes e bibliografia quando possível. TeX é linguagem de
  programação: não prometer inferência universal por análise textual.
- E14-05: assistente de adaptação com mapa explícito e declarativo dos
  campos obrigatórios (título, autores, afiliações, resumo, corpo,
  bibliografia, anexos). Exigir confirmação dos mapeamentos ambíguos e
  notificar recursos ausentes.
- E14-06: preservar templates originais imutáveis; adaptadores versionados,
  licença e proveniência distintas. Não redistribuir material sem licença
  adequada. Oferecer modelos genéricos livres e documentar importação de
  modelos oficiais fornecidos pelo pesquisador.
- E14-07: compilar modelos importados somente após autorização, em área
  privada com projeto mínimo, sem rede, sem acesso à home, sem shell-escape,
  com limites de tempo, memória e disco. Falhar de forma segura quando
  isolamento ou dependências não estiverem disponíveis; não instalar
  pacotes automaticamente. Não interpretar comandos do modelo no Studium.
- E14-08: validar classe e engine (pdfLaTeX/XeLaTeX/LuaLaTeX conforme
  modelo), arquivos exigidos e conflitos de opções/estilos; conferir logs
  e arquivo final. Não certificar conformidade editorial sem critérios
  e verificação humana da publicação.
- E14-09: gerar fontes LaTeX editáveis em pacote com dependências
  autorizadas, .bib e manifesto de composição; gerar PDF sob demanda.
  Manter Org, texto, HTML, DOCX e ODT existentes; ODT/DOCX usam modelos
  de referência próprios, não os modelos TeX.
- E14-10: modelos comunitários como pacotes locais com manifesto e licença,
  importados explicitamente (sem fetch automático). Documentar como
  terceiros podem contribuir com adaptadores e casos de teste.

Aceitação: importação local de pelo menos três famílias distintas (classe
genérica, artigo e trabalho acadêmico), uma com campos peculiares,
exportando fontes e PDF sem rede; alteração do modelo não modifica
o texto. Arquivos maliciosos/ambíguos são recusados ou exigem adaptação,
nunca executados silenciosamente.

## Qualidade por versão

Todos os incrementos mantêm os testes anteriores, acrescentam regressões
dirigidas, referências de tela 80×24, 100×30 e 120×36 e ensaios sem cores.
Verificar C++20, formatação, sanitizadores, análise estática e fuzzing dos
leitores modificados, build reproduzível e pacote Debian. Preservar orçamento
de draw e não introduzir dependências C++ de terceiros. Testar migração em
cópia e recuperação de falhas. Atualizar a versão, documentação, pacote,
AppStream, manual e notas de release somente após o fechamento e aprovação
do mantenedor; tags públicas exigem aprovação.
