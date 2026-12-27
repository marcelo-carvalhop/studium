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

| Requisito | Critério | Estado no segundo incremento |
| --- | --- | --- |
| C11-01 | STU000, STU001, STU100 e STU103 não exigem natureza editorial ou estilo de citações; prazo de pesquisa independente | Implementado; metadados e parâmetros CLI antigos preservados para compatibilidade. |
| C11-02 | STU141 cria um texto Org neutro; papel e título escolhidos em STU143 | Implementado; comandos e formatos legados continuam legíveis. |
| C11-03 | Tipo e norma CSL independentes por obra; distinguir herança e ausência de norma | Implementado; catálogo CSL é local, exportação com citações exige estilo instalado quando selecionado. |
| C11-04 | Chamada tem papel, título e nível próprio; mesmo texto em obras distintas não altera origem | Implementado para arquivos inteiros. |
| C11-05 | Árvore editável em pré-ordem; mover uma chamada move seus descendentes; promover/rebaixar não produz saltos de nível | Implementado para chamadas de arquivos inteiros. |
| C11-06 | Incluir diretamente apenas textos Org da raiz do Scriptorium e elementos gerados; invalidar chamadas repetidas ou externas | Implementado: leitor estrutural por esquema, cabeçalhos e chamadas validados, projeções Org conhecidas; achados críticos impedem gravação e publicação. |
| C11-07 | Abrir o legado sem migração destrutiva; comando explícito de adoção dos valores legados e plano de reversão | Implementado por obra e em lote, com plano sem gravação, conferência de todas as obras e transação recuperável. |
| C11-08 | Identificador persistente de chamada; preservar configuração ao retirar/reincluir; novos projetos começam sem composição implícita | Implementado: ID persistente, pai anterior e configuração editorial das retiradas; projetos novos começam sem chamadas. |
| C11-09 | Auditorias e testes automatizados para cada invariante; validar três dimensões TUI, monocromático, ASCII, regressão e CI | Regressão local e testes de identidade, esquema, legado e migração; homologação da entrega no THEO e CI ainda pendentes. |

### Contrato do esquema editorial 2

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

Cada chamada registrada recebe `#+STUDIUM_CHAMADA: ch-<24 hex>` antes
dos metadados e do cabeçalho (ou de `#+STUDIUM_ELEMENTO:`). O arquivo
declara `#+STUDIUM_ESQUEMA: 2`. O identificador é cunhado na primeira
gravação e permanece ao editar título, papel, posição ou corrigir o
caminho do texto no Org. Clonar uma obra gera IDs distintos. A API
`composicao lista --json` devolve `id`, `registrada` e `pai_anterior`;
`compoe`, `composicao papel` e `composicao titulo-texto` aceitam o ID
ou caminho. Textos nunca chamados não têm ID.

Uma retirada da composição não é uma retirada do arquivo da pesquisa.
O registro fica no fim do mesmo arquivo Org como uma palavra-chave
`#+STUDIUM_RETIRADA:`, cujo valor JSON compacto contém exatamente
`id`, `arquivo`, `papel`, `titulo`, `nivel` e `pai`.
Não contém um INCLUDE ativo e não entra na compilação da obra.
Ao reincluir um filho, ele volta ao fim da subárvore do pai identificado,
com o nível adequado à posição atual desse pai. Se o pai não estiver
incluído, reinclua-o primeiro ou use `--raiz`. As chamadas-raiz retornam
à posição editorial ordinária, e não necessariamente à posição anterior
entre irmãs. Remover fisicamente um texto do Scriptorium não remove a
chamada de uma obra: a auditoria acusa ausência e a exportação é
bloqueada até retirar a chamada ou restaurar o arquivo.

Novos projetos têm `composition_explicit: true` em `project.json`:
a obra principal começa vazia e a norma ausente. Projetos anteriores
que ainda não possuem arquivo de composição mantêm a inclusão
implícita histórica, até a primeira gravação. A migração não modifica
o arquivo de projeto, a origem, nem os textos.

Um editor externo pode corrigir a estrutura, mas o Studium gera chamadas
canônicas. Se o leitor detectar chamada direta inválida, metadados
editoriais inválidos ou estrutura inválida, não deve normalizar em silêncio,
nem exportar a composição. O leitor rejeita conteúdo fora das chamadas,
projeções executáveis arbitrárias, diretivas desconhecidas, IDs repetidos,
cabeçalhos órfãos e esquemas futuros. Comentários Org simples são aceitos
mas a gravação canônica não conserva comentários livres. Consulte a auditoria em STU143 e edite
externamente com E. Uma chamada não se confunde com uma cópia do texto.

Comandos (também no lançador):
- `scriptorium composicao tipo <tipo> [--obra <id>]`
- `scriptorium composicao papeis`
- `scriptorium composicao migra [--obra <id>]` (adotar tipo e norma legados e identificar chamadas)
- `scriptorium composicao migra --todas` (plano, sem gravação)
- `scriptorium composicao migra --todas --confirmar` (uma transação para
  as obras ativas da pesquisa; a conferência precede a escrita)
- `scriptorium compoe <id> --acao incluir [--raiz] [--obra <id>]`
- `scriptorium composicao papel <arquivo> <papel> [--obra <id>]`
- `scriptorium composicao titulo-texto <arquivo> "<título>" [--obra <id>]`
- `scriptorium composicao norma <estilo> [--obra <id>]` (nenhuma/herdar)
- `scriptorium compoe <arquivo> --acao promover|rebaixar [--obra <id>]`
- `scriptorium composicao lista --json [--obra <id>]`

STU143: F papel; L título da chamada; K tipo da obra; J norma; < promove;
> rebaixa; u/b move subárvore entre irmãos. Para excluir uma chamada
que tem descendentes, reestruture primeiro. Escolha de tipo e papel não
modifica a autoria, dados de pesquisa nem gênero legado do arquivo.

Antes de migrar um projeto real, faça uma cópia de segurança do projeto
e, se o histórico Git estiver ativo, registre a versão anterior com
`versao registra`. O plano não muda arquivos. A confirmação revalida
todas as obras e conserva os originais da pesquisa. Se houver falha
de escrita durante a aplicação, use o procedimento de recuperação de
transações do Studium. Para desfazer uma migração bem-sucedida, restaure
as composições da cópia ou da versão anterior (sem sobrescrever outras
alterações de pesquisa). O lote não inclui obras já retiradas.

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

### Incremento 1 — estrutura e sumário

Implementado neste incremento: grupos sem arquivo (esquema editorial 3,
mantendo leitura dos esquemas 0 e 2), quatro papéis estruturais, movimento
por pai ou raiz, retirada e reinclusão de subárvores com IDs preservados,
navegação no STU143, numeração de objetos por capítulo explícito em livros,
e profundidade do sumário por obra. C12-01, C12-02 e C12-04 ficam
parcialmente atendidos. A versão declarada do aplicativo não é alterada durante a
implementação incremental da 1.2. Na conclusão do primeiro incremento,
permaneciam os fragmentos por ID Org, prévia de PDF, mapeamento tipográfico completo,
outros metadados, promoção de notas, edição congelada e fechamento das
auditorias/exportações. Ver exemplos em [SCRIPTORIUM.md](../modulos/SCRIPTORIUM.md).


### Incremento 2 — fragmentos editoriais

A seleção persistente de subárvores Org por `:CUSTOM_ID:` completa a parte
de seleção por âncora de C12-01. O esquema 4 é usado por obras com chamadas
de fragmento registradas; os esquemas anteriores continuam legíveis.
A mesma obra não pode incluir duas ocorrências da mesma âncora, uma âncora e
sua ancestral, ou um arquivo integral e uma de suas âncoras. O leitor e a
exportação do Studium resolvem a âncora atual; referências inválidas ou
sobrepostas por alterações externas impedem a exportação. A retirada preserva
o ID editorial. O STU143 alterna a zona de disponíveis para os fragmentos do
texto selecionado; a linha da origem é usada ao abrir o editor. Ver
[SCRIPTORIUM.md](../modulos/SCRIPTORIUM.md).

Continuam pendentes os demais requisitos de composição avançada, inclusive
prévia PDF, metadados editoriais adicionais, promoção de notas e edição
congelada. A projeção de inclusão Org usa busca por CUSTOM_ID; a equivalência
com toda configuração de exportador externo não é garantida (o fluxo de
publicação validado é o compilador do Studium). Não há migração obrigatória
nem alteração da versão declarada do aplicativo neste incremento.

### Incremento 3 — prévia e leitura navegável

C12-03: Enter sobre uma chamada do STU143 abre o leitor da obra no
cabeçalho correspondente, identificado pelo ID editorial persistente
(ou pelo caminho em composições legadas). No STU145, `[` e `]` saltam
entre cabeçalhos, inclusive os internos aos textos. `V` no STU143
gera a prévia PDF em segundo plano, usando a mesma auditoria e conversão
da exportação; o visualizador externo abre depois da conversão.
A prévia fica no cache privado do espaço, em
`.studium/previas/<projeto>/<obra>.pdf`, e não integra o histórico da
pesquisa nem substitui a publicação em Exportacoes. Uma falha preserva
a última prévia. CLI: `scriptorium composicao previa --obra <id>`
(opções `--perfil`, `--norma`, `--rigor`, `--abrir` e `--json`).
Aplicam-se os limites e avisos de representação e isolamento do
exportador PDF. O visualizador e o sistema de paginação continuam externos.

Ainda pendentes: metadados editoriais adicionais, promoção de material e
edições congeladas, além da homologação dos formatos e requisitos que
permanecem parciais. Não se declara concluída a versão 1.2.

### Incremento 4 — ficha editorial da obra

C12-05: ficha própria por composição (esquema 5, leitura dos esquemas
anteriores preservada), idioma, resumo e palavras-chave publicáveis,
afiliações por autor, perfil local, objetivo privado, meta de palavras do
manuscrito e vínculo por ID persistente de tarefa ou marco da Agenda.
Replanejamento da Agenda repercute na consulta, sem duplicar datas; cópia
de obra não herda o compromisso. STU143: D abre STU149; STU148: a/A
administra afiliações. A gravação confere a revisão lida pela ficha.
A exportação aplica o perfil cadastrado, salvo substituição explícita e mantém
a bibliografia de citações efetivamente utilizadas no citeproc; não cria
um novo acervo BibTeX por obra. As regras de resumo e palavras-chave dos
perfis reconhecem os dados editoriais. O objetivo, a meta e o prazo não
são exportados. Afiliações são exibidas em texto de abertura, não em
blocos específicos de classe LaTeX. O resumo da ficha em texto simples
não substitui a estrutura de uma seção Org complexa ou bilíngue.

Continuam pendentes promoção de material, edição congelada, mapeamento
tipográfico por modelos externos e a homologação integral da 1.2.
Não há alteração do número de versão neste incremento.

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

### Implementação da 1.3

A API, o catálogo, os três editores e STU142 estão documentados em
[Dicionário científico](../modulos/DICIONARIO.md). A verificação de publicação
continua separada da triagem do dicionário. A homologação no THEO e
a CI são gates de aceitação, não presumidas pelo incremento de versão.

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

O contrato de uso, limites e ensaios de Exemplaria estão em
[EXEMPLARIA.md](../modulos/EXEMPLARIA.md). A situação de cada requisito EXM-001 a EXM-017,
com o lugar e o teste que o confere, está na seção "Rastreabilidade dos
requisitos" do mesmo documento. A homologação no THEO e a CI permanecem
necessárias para a liberação.

## Qualidade por versão

Todos os incrementos mantêm os testes anteriores, acrescentam regressões
dirigidas, referências de tela 80×24, 100×30 e 120×36 e ensaios sem cores.
Verificar C++20, formatação, sanitizadores, análise estática e fuzzing dos
leitores modificados, build reproduzível e pacote Debian. Preservar orçamento
de draw e não introduzir dependências C++ de terceiros. Testar migração em
cópia e recuperação de falhas. Atualizar a versão, documentação, pacote,
AppStream, manual e notas de release somente após o fechamento e aprovação
do mantenedor; tags públicas exigem aprovação.

### Implementação 1.2 — etapa 5

C12-06: promoção editorial de prosa autoral do Notae, com prévia STU128,
cópia Org independente e rascunho fora de todas as obras. A gravação exige
identidade SHA-256 da revisão conferida, preserva a fonte e recusa destino
existente. O STU127 e a auditoria editorial conferem a proveniência;
o leitor e exportador não publicam o comentário técnico. O escopo é um
subconjunto deliberadamente restrito de Org; objetos de pesquisa preexistentes
continuam sujeitos aos mecanismos de chamada e citação. C12-07 e o fechamento
de C12-08 permanecem para as próximas etapas.

### Implementação 1.2 — etapa 6

C12-07: edições identificadas por obra, STU184 e comandos de congelamento,
conferência e abertura. A fonte compilada e os insumos usados na exportação
são preservados com revisão, manifesto e SHA-256. A publicação é aditiva,
nunca substitui uma edição. A reprodução é limitada ao conjunto preservado
e às ferramentas disponíveis; não se promete reconstrução byte a byte.
C12-08 (consolidação da auditoria e homologação editorial integrada)
é a próxima etapa. A numeração de distribuição permanece inalterada.

### Implementação 1.2 — etapa 7

C12-08: a composição, a prévia e a edição congelada usam a auditoria do
mesmo manuscrito compilado que será publicado. A bibliografia do conversor
é a seleção conferida, sem campos de uso interno. Fontes incorporadas
alteradas, ausentes ou ilegíveis impedem a publicação; uma referência
importada sem original continua identificada por aviso, que sob rigor
impede a submissão sem aceite motivado. Uma auditoria que excede seu limite
de achados não autoriza exportação. Diretivas externas e vínculos locais
indevidos são achados críticos; código de exemplo permanece literal.
A substituição do destino compara a identidade inicial do arquivo sob o
bloqueio de escrita; um conflito não anula o resultado concorrente.

O escopo é uma conferência editorial local, não validação da veracidade
científica nem detecção universal de dados pessoais. A conversão isolada
recebe somente as figuras e insumos necessários. A exportação não rigorosa
mantém o fallback local informado das versões anteriores; sob rigor e nas
edições congeladas, o fallback exige autorização explícita. Modelos LaTeX
arbitrários permanecem no escopo de 1.4. A versão de distribuição não muda
até a homologação e aprovação do conjunto.

#### Correção de homologação da etapa 7

Em conversão isolada, o diretório de referência das figuras existe no
sandbox, sem montar a árvore das exportações. A validação de DOCX/ODT
com figuras recusa ausência total de mídia e diagnósticos conhecidos
de imagem descartada, mantendo a publicação anterior. Os testes de
concorrência verificam a causa da recusa, não apenas a exceção. A
conversão mantém o teto de processos padrão do Studium (RLIMIT_NPROC
também contabiliza a sessão do usuário). Acrescentados testes de PNG
real, perda de mídia e resolução relativa de caminhos sob Bubblewrap.


### Consolidação 1.2.0

A preparação da versão 1.2.0 reúne as entregas C11 e C12. O mantenedor
confirmou a execução sem falhas dos testes após a correção da etapa 7 no
THEO; isso não substitui os testes da árvore com a versão atualizada nem
a homologação do pacote de distribuição. As descrições de incrementos
acima ficam como histórico dos respectivos estados, não como pendências
atuais. Consultar [notas](../releases/RELEASE_NOTES_1.2.md) e
[roteiro de liberação](../releases/LIBERACAO_1.2.md) para o estado final e limites.
A implementação de D13 e Exemplaria não é antecipada nesta versão.
