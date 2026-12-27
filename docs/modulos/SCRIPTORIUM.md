# Scriptorium — redação e manuscritos

A área 4 trabalha sobre seções Org na raiz de `Scriptorium/`. O conteúdo científico permanece em arquivos de texto; o editor é externo. As seções legadas são ordenadas pelo nome após seções com `#+ORDEM:`; o formulário reorganiza a ordem quando uma seção é inserida.

| Tela | Função |
|---|---|
| STU140 | Textos: onde cada um está na obra principal, formato, palavras, estimativa A4/B5, cópia e estado |
| STU141 | Criação: título, identificador e a obra em que o texto entra |
| STU142 | Bibliotecas de redação: materiais para inserir |
| STU143 | Compositio: as chamadas da obra, a auditoria e os textos de fora |
| STU145 | Leitura, foco entre blocos e acesso à origem |
| STU144 | Cópia manual, folhas virtuais e retomada do cursor |
| STU146 | Exportação da obra |
| STU147 | Obras do projeto: cada composição sobre os mesmos textos |
| STU148 | Autoria editorial: seleção e ordem dos autores de uma obra |

Em STU140: s/Enter lê, c retoma a transcrição, e/F4 edita, v/F6 registra versão, d seguido de Enter retira sem apagar. A coluna Obra diz onde cada texto está na obra principal (`2.1`, como na composição) ou `fora`; os textos aparecem na ordem da obra, e os de fora no fim. `i` põe o texto da linha na obra principal, onde a sua forma pede; `M` abre a composição nele. `S` muda o estado do texto (rascunho, revisão, pronto); o papel editorial é definido em STU143. P abre a navegação de outros arquivos. x exporta o texto compilado. Para restaurar, use o comando `scriptorium restaurar Scriptorium/secao.org`.

## Formatos de texto legados

A interface cria textos Org neutros. Os comandos anteriores de formato e seus metadados permanecem disponíveis para compatibilidade. Historicamente, o formato diz o que um texto é. Ele decide o esqueleto do arquivo novo, o que se conta além das palavras, como o leitor o mostra e onde ele fica na composição final. É uma linha do cabeçalho, que nenhum exportador publica:

```org
#+TITLE: Canção do exílio
#+STUDIUM_FORMATO: poema
#+STUDIUM_ESTADO: pronto
```

| Formato | Chave | O que muda |
|---|---|---|
| Texto livre | `texto` | Nada: é o de quem não declara forma. |
| Capítulo de livro | `capitulo` | O título do arquivo nomeia o capítulo; as seções são títulos Org. |
| Seção de artigo | `secao` (também `capitulo-artigo`) | Uma parte do artigo: introdução, método, resultados, discussão. |
| Entrada de diário | `diario` | Escrita datada; é também o formato do Diarium. |
| Ensaio | `ensaio` | Prosa contínua: tese, argumentação, fecho. |
| Conto | `conto` | Cenas separadas por `-----` (a régua do Org); o leitor mostra `·   ·   ·` e conta as cenas. |
| Poema | `poema` | Cada verso conserva a sua linha, dentro ou fora de `#+BEGIN_VERSE`; o leitor não refaz as linhas e conta versos e estrofes. |
| Resumo | `resumo` (também `abstract`) | Abre a obra. A auditoria confere a NBR 6028:2021: de 150 a 500 palavras em trabalhos acadêmicos e relatórios, de 100 a 250 em artigos de periódicos, de 50 a 100 nos demais; parágrafo único; palavras-chave logo abaixo, separadas por ponto e vírgula e terminadas em ponto. |
| Conclusão | `conclusao` | Fecha a obra: a auditoria avisa quando um capítulo ou seção vem depois dela. |

O nome "seção de artigo" segue a NBR 6022, que divide o artigo em seções; `capitulo-artigo` é aceito como sinônimo. A faixa do resumo vem do tipo da obra; se não declarado, herda a natureza legada do projeto (o artigo científico usa a de periódicos; o projeto de estudo livre, a dos demais documentos).

O formato também decide o lugar de um texto novo, quando a posição não é dada: o resumo entra no começo da estrutura, depois do que já a abre; a conclusão, antes dos elementos pós-textuais; os demais, antes da conclusão. Dedicatória, epígrafe, agradecimentos, prefácio, resumo em outro idioma e lista de siglas são pré-textuais; declarações, apêndice, anexo, glossário e posfácio são pós-textuais. Os tipos orientam a posição inicial, não substituem a conferência editorial. `--posicao` escolhe outro lugar.

O **estado** é o andamento do texto: em redação (o padrão, sem linha no cabeçalho), em revisão ou pronto. A composição final avisa quando inclui um texto que não está pronto.

```sh
studium -p tcc scriptorium nova "Canção do exílio" --formato poema
studium -p tcc scriptorium formato Scriptorium/introducao.org capitulo
studium -p tcc scriptorium estado Scriptorium/introducao.org pronto
studium -p tcc scriptorium formatos
```

## Manuscrito

```org
#+TITLE: Fundamentação teórica
#+ORDEM: 1

* Sincronização

O protocolo permite coordenar eventos [cite:@silva2024 p. 42].
Ver [[fig:rede]].

#+TRANSCLUIR: Notae/tabelas.org#tabela-1

#+CAPTION: Rede de sensores
#+LABEL: fig:rede
#+ATTR_STUDIUM: :largura 100% :caderno-linhas 8 :fonte @silva2024
[[file:figuras/rede.png]]
```

Identificadores de inclusão: `#+NAME:`, `#+LABEL:`, `#+ID:` ou propriedade de título `:CUSTOM_ID:` / `:ID:`. Também se aceita a chamada Notae `{{notae:id}}` para notas Org reutilizáveis. A compilação não executa código. Títulos, tags, propriedades, comentários e regiões internas são omitidos. Arquivos originais são preservados. Inclusões cíclicas, arquivos ausentes e referências cruzadas não resolvidas impedem exportação. A redação compilada usa uma largura máxima de 92 colunas; fórmulas são mostradas como texto LaTeX, sem motor gráfico.

## Rodapés

Org nativo, com rótulo local ao arquivo e definição em parágrafo próprio:

```org
O procedimento foi revisto[fn:criterio].

[fn:criterio] Justificativa complementar do procedimento.
```

O leitor e a transcrição numeram as chamadas nomeadas pela primeira ocorrência na composição.
Rótulos iguais em arquivos diferentes ficam isolados durante a compilação. Definições ausentes,
duplicadas ou sem chamada são erros. Em outro arquivo, escreva uma definição própria ou use a
mesma seção. A origem editável permanece no arquivo original. Rodapés inline são preservados em
Org, mas não podem ser misturados a definições nomeadas nesta etapa do resolvedor.

A nota pode ser criada no editor externo ou pela inserção em arquivo salvo. A coluna é em bytes,
a partir de 1 (não em células de terminal). Com `--nota`, o trecho escrito pelo pesquisador deve
existir no conteúdo publicável de uma nota Org reutilizável; a cópia fica **fixada** no manuscrito,
com comentário de proveniência (ID e SHA-256 da fonte) não publicado.

```sh
studium -p tcc scriptorium rodape insere Scriptorium/introducao.org criterio   "Justificativa complementar." --linha 7 --coluna 25
studium -p tcc scriptorium rodape insere Scriptorium/introducao.org fonte   "Trecho previamente selecionado." --linha 9 --coluna 32 --nota evidencia
```

O conversor Pandoc gera rodapés independentes para chamadas repetidas do mesmo rótulo. Para não
alterar a numeração científica, essa configuração só é exportada em Org; os demais formatos
recusam a operação com a razão. Rodapés com uma chamada por rótulo são exportados nativamente
em LaTeX, HTML, DOCX e ODT; TXT conserva chamadas e definições em texto. PDF exige instalação TeX
funcional. Não há sincronização viva automática de rodapés fixados.

## Transcrição

Espaço/j avança e registra o bloco; k recua; v conclui a folha; [ e ] percorrem folhas; m alterna formato; e/F4 abre o arquivo de origem na linha correspondente; o abre a figura. F7/F8 rolam a folha sem alterar o progresso. O estado por seção é gravado em `.studium/transcricao.json` no projeto. A sessão volta ao bloco em que parou mesmo depois que o texto mudou: primeiro pelo próprio bloco, depois pelo bloco do mesmo arquivo que começa com as mesmas palavras, depois pelo que está na mesma linha ou logo acima, e só então pela posição. Cada peça aparece uma vez, na ordem; um bloco só se divide quando é maior que a folha (um parágrafo longo, uma tabela, um código, uma figura que reserva mais linhas do que a folha tem); uma fórmula que cabe nunca se divide. Não se pressupõe que a nova paginação mantenha todas as folhas já copiadas.

Padrões: A4 420 palavras e 35 linhas; B5 280 palavras e 24 linhas. Ajuste no arquivo de texto `.studium/config` do projeto:

```ini
caderno=B5
A4_palavras=420
A4_linhas=35
B5_palavras=280
B5_linhas=24
```

As figuras reservam linhas físicas (10 por padrão). A estimativa não é uma diagramação tipográfica exata. Dimensões de PNG, JPEG e SVG são lidas diretamente de seus cabeçalhos. SVG com porcentagens ou unidades não reconhecidas usa o viewBox quando disponível. As imagens abrem no visualizador externo, sem renderização gráfica interna.

## CLI

```sh
studium -p tcc scriptorium listar
studium -p tcc scriptorium nova "Metodologia" --id metodologia --posicao 1
studium -p tcc scriptorium transcricao Scriptorium/metodologia.org --caderno B5
studium -p tcc scriptorium exportar Scriptorium/metodologia.org
studium -p tcc scriptorium remover Scriptorium/metodologia.org --confirmar
studium -p tcc scriptorium restaurar Scriptorium/metodologia.org
```

A expansão de citações na transcrição é autor-data, com localizador Org quando fornecido. Não substitui processamento CSL completo; a exportação conserva as chaves para processamento bibliográfico posterior.

## Organizar a obra

A obra é a árvore de STU143: cada linha é uma chamada a um texto do Scriptorium (ou a um grupo, ou a um elemento que o Studium gera), e a coluna Ordem dá o número que ela terá: `1`, `2`, `2.1`. Os textos continuam nos seus arquivos; a obra só os chama.

**Pôr um texto na obra.** De três modos:

- Criá-lo já nela: `n` (ou F2) em STU143 abre STU141 com a obra e o lugar (logo depois da chamada da linha, no mesmo nível); `n` em STU140 também pergunta a obra, a principal por padrão, e o põe onde a sua forma pede (antes da conclusão). "nenhuma" o deixa só no Scriptorium.
- Pô-lo nela depois: `i` em STU140, onde a coluna Obra diz `fora`, ou `i` em DISPONÍVEIS, a zona de baixo de STU143, com os textos que estão fora. Uma obra vazia abre ali.
- Pelo esqueleto do tipo da obra: `scriptorium composicao esqueleto` põe o que a norma pede para começar e a obra ainda não tem. Numa monografia, num TCC, numa dissertação, numa tese ou num relatório (NBR 14724): capa, folha de rosto, resumo, sumário, introdução, conclusão e referências; num artigo (NBR 6022): resumo, introdução, conclusão e referências; num livro: sumário, introdução, conclusão e referências; num capítulo de livro: introdução, conclusão e referências. Um texto que já existe (pelo papel, pelo título ou pelo nome do arquivo) entra; só o que falta é criado, e o que a obra já tem fica como está.

**Capítulos, seções e subseções.** `>` põe a chamada dentro da de cima: o capítulo vira uma seção dela, a seção vira subseção. `<` faz o contrário. `u` e `b` mudam a ordem entre irmãs, sempre com o que está abaixo; `M` leva a chamada para dentro de outra ou para a raiz. A coluna Papel diz o que cada nível é naquela obra quando o texto não declara papel próprio: numa monografia, numa tese ou num livro, capítulo, seção e subseção; num artigo ou num relatório, seção e subseção. Os títulos de dentro de um texto (`* Seção`, `** Subseção`) descem com ele: um capítulo pode ser um texto só, com as seções por dentro, ou um texto por seção, rebaixados abaixo dele. `h` mostra o sumário: as chamadas e, abaixo de cada texto, os títulos de dentro dele, com o número e o nível que terão na obra; F4 num desses títulos abre o texto na linha dele, porque é lá que ele muda. No sumário a obra não muda: `h` volta às chamadas, como nos catálogos, onde `h` mostra e esconde.

**O texto que abre um capítulo.** Quando as seções de um capítulo são textos próprios, o que se escreve antes delas é a introdução do capítulo. Se o capítulo é um texto, ela é o próprio texto: as seções ficam abaixo dele (`>`). Se o capítulo é um grupo (`H`, um título sem arquivo), F4 nele prepara `scriptorium composicao introducao`: o grupo ganha um texto, `Scriptorium/<id>.org`, com o título do grupo, e passa a ser esse texto, com a mesma chamada, o mesmo nível e as mesmas seções abaixo. Nada se escreve no arquivo da obra, que só tem chamadas.

**No shell**, cada ação tem a sua palavra, além de `scriptorium compoe … --acao …`: `scriptorium composicao inclui`, `exclui`, `sobe`, `desce`, `rebaixa`, `promove` e `move`, todas com `--obra`. Cada uma diz onde a chamada ficou ("Na obra, em 2.1: Amostras.").

```sh
studium -p tcc scriptorium composicao esqueleto
studium -p tcc scriptorium nova "Método" --obra manuscrito --depois Scriptorium/introducao.org
studium -p tcc scriptorium nova "Amostras" --obra manuscrito --depois Scriptorium/metodo.org
studium -p tcc scriptorium composicao rebaixa Scriptorium/amostras.org
studium -p tcc scriptorium composicao grupo "Parte experimental" --papel capitulo
studium -p tcc scriptorium composicao introducao grupo:parte-experimental --abrir
studium -p tcc scriptorium composicao move Scriptorium/metodo.org --pai Scriptorium/parte-experimental.org
```

## Composição final

A obra é um arquivo único feito só de chamadas aos textos, que continuam nos seus arquivos: `Scriptorium/Estrutura/manuscrito.org`. Nenhum texto é copiado. O Emacs (`C-c C-e`) e o Pandoc exportam esse arquivo como ele está, e o Studium o lê do mesmo modo.

```org
#+TITLE: Sincronização lógica em redes CAN FD
#+AUTHOR: Marina Duarte
#+STUDIUM_COMPOSICAO: final
#+STUDIUM_ESQUEMA: 2
#+BIBLIOGRAPHY: ../../Bibliotheca/referencias.bib

#+STUDIUM_CHAMADA: ch-0123456789abcdef01234567
* Resumo
:PROPERTIES:
:UNNUMBERED: t
:END:
#+INCLUDE: "../resumo.org" :lines "4-" :minlevel 2

#+STUDIUM_CHAMADA: ch-abcdef0123456789abcdef01
* Introdução
#+INCLUDE: "../introducao.org" :lines "4-" :minlevel 2

* Referências
:PROPERTIES:
:UNNUMBERED: t
:END:
#+PRINT_BIBLIOGRAPHY:
```

Cada texto entra pelo seu título, como título de primeiro nível da obra; `:lines` deixa de fora o cabeçalho do texto (um exportador juntaria todos os títulos e autores num só), e `:minlevel 2` põe as seções do texto abaixo do título dele. O resumo e as referências, elementos pré e pós-textuais da NBR 14724, saem sem número (`:UNNUMBERED: t`, que o Emacs e o Pandoc respeitam); capítulos, seções e a conclusão são numerados. As linhas da bibliografia só aparecem quando algum texto incluído cita com `[cite:…]`.

STU143 (M em STU140) tem três zonas, como a composição de um pacote em STU172. F1 mostra as teclas pelo que se faz: pôr textos na obra, ordem e níveis, a chamada, a obra, a auditoria, fazer a obra e o arquivo da obra.

- **Chamadas**: textos, grupos e elementos gerados, na ordem. `u` e `b` mudam a ordem; `r` e Enter retiram a chamada e sua subárvore (os textos ficam); `s` lê o texto ou, para um grupo, a obra; Enter lê a obra inteira; `n` cria um texto logo depois da chamada da linha; F4 edita o texto, e num grupo prepara o texto de introdução dele.
- **Auditoria**: cada achado no arquivo e na linha (Enter lê, `e` abre o editor ali). Críticos, que impedem a exportação: chamada para arquivo ausente, erro de compilação, citação de chave que a Bibliotheca não tem ou retirada, figura ausente ou duplicada, rótulo repetido, chamada a objeto ou termo que não existe, transclusão quebrada, circular ou fora do projeto, nota cujo estado não permite reutilizar. Avisos: chave antiga de uma referência incorporada, fonte ausente, situação editorial, nota sem estado epistêmico, versão fixada com versão mais nova, resultado de experimento não executado ou desatualizado, pendência de fundamentação, definição de glossário não usada, sigla ambígua, texto que ainda não está pronto, ordem dos elementos, mistura de capítulos e seções, resumo fora da NBR 6028, texto sem `#+TITLE` e chamadas desatualizadas.
- **Disponíveis**: textos fora da obra e chamadas retiradas. `i` (ou Enter) inclui ou restaura a subárvore. O resumo vai depois do que abre a obra, a conclusão no fim, os demais antes da conclusão.

`T` dá título à obra (o do projeto, até lá); `G` põe um elemento gerado; `S` e `F` mudam estado e formato do texto da linha; `A` grava ou regrava o arquivo de chamadas quando um cabeçalho mudou; `E` abre o arquivo único no editor; `x` exporta. A composição de uma versão anterior (uma lista de links) continua sendo lida e é regravada como chamadas na primeira mudança. Projetos novos começam com a composição vazia. Projetos legados que ainda não têm arquivo de composição mantêm a inclusão implícita histórica, na ordem de `#+ORDEM:`; a primeira gravação fixa as chamadas.
Cada chamada possui ID persistente a partir do esquema editorial 2. O esquema 3 acrescenta grupos e profundidade do sumário; o esquema 4 acrescenta fragmentos editoriais. Uma retirada mantém o ID, o título, o papel e, quando houver, a identificação do pai anterior no próprio Org como `#+STUDIUM_RETIRADA:`. Reincluir restaura essa configuração; um filho retorna ao fim da subárvore do pai. Se o pai não estiver incluído, é preciso reincluí-lo ou usar `--raiz`. A posição exata entre irmãos não é prometida. Uma chamada para texto fisicamente retirado do Scriptorium permanece e impede a exportação até ser retirada da composição ou o arquivo ser restaurado.
As chamadas não podem conter texto científico avulso, transclusões diretas da Bibliotheca ou Notae, diretivas arbitrárias, IDs repetidos ou caminhos externos. O Studium acusa a linha inválida e não regrava nem exporta a obra. A edição de um caminho no Org deve preservar o ID da chamada.

```sh
studium -p tcc scriptorium compoe Scriptorium/resumo.org --acao subir
studium -p tcc scriptorium composicao intitula "Sincronização lógica em redes CAN FD"
studium -p tcc scriptorium composicao audita
studium -p tcc scriptorium composicao grava
studium -p tcc scriptorium composicao lista --json
studium -p tcc scriptorium composicao migra --todas
# Após conferir o plano e registrar uma versão/cópia de segurança:
studium -p tcc scriptorium composicao migra --todas --confirmar
```

### Várias obras

Os mesmos textos servem a mais de uma obra: o capítulo da tese e o artigo que sai dele, um livro e a sua versão curta. Cada obra é um arquivo de chamadas em `Scriptorium/Estrutura/`, com o tipo no cabeçalho, e nenhum texto é copiado:

```org
#+TITLE: Ressincronização em CAN FD: um estudo em bancada
#+STUDIUM_OBRA: artigo
#+STUDIUM_COMPOSICAO: final
```

| Tipo | Partes | O que a auditoria espera |
|---|---|---|
| `livro` | capítulos | capítulos de livro; resumo conforme o tipo livro, não o projeto |
| `artigo` | seções | seções de artigo; o resumo de 100 a 250 palavras, como em periódicos, qualquer que seja o projeto |
| `texto` | livre | o que vale para qualquer obra; resumo conforme obra livre |

Também são aceitos `tcc`, `monografia`, `dissertacao`, `tese`, `relatorio` e `capitulo`.

A obra principal é `manuscrito.org`, a de antes; as outras têm o nome do título. STU147 (`O` na composição) lista as obras com tipo, textos, palavras e quantos estão prontos: Enter abre a composição daquela obra, `e` a exporta, `n` cria outra e `d` a retira para `Estrutura/Retiradas/` (os textos ficam; a principal não sai). Todo comando de composição e a exportação aceitam `--obra`; sem ele, valem para a principal. A exportação de uma obra vai para `Scriptorium/Exportacoes/<obra>.<formato>`.

```sh
studium -p tcc scriptorium composicao nova "Ressincronização em CAN FD" --tipo artigo --de manuscrito
studium -p tcc scriptorium composicoes
studium -p tcc scriptorium composicao audita --obra ressincronizacao-em-can-fd
studium -p tcc scriptorium exportar-manuscrito --formato pdf --obra ressincronizacao-em-can-fd
studium -p tcc scriptorium composicao retira --obra ressincronizacao-em-can-fd --confirmar
```

`--de manuscrito` começa a obra nova com as chamadas da principal; sem ele, ela nasce vazia, e os textos entram pela lista de disponíveis de STU143.

### Papéis, títulos, norma e níveis

Em STU143, F muda o papel de uma chamada incluída; L muda o título da chamada;
K muda o tipo da obra; J muda o estilo CSL. As teclas < e > promovem ou
rebaixam chamadas com suas subseções; u/b movem subárvores entre irmãos.
O nível da chamada está nos asteriscos Org; o nível dos cabeçalhos internos
é deslocado durante a compilação. Não se reescreve o texto de origem.

```sh
studium -p tcc scriptorium composicao papel Scriptorium/metodo.org secao --obra artigo
studium -p tcc scriptorium composicao titulo-texto Scriptorium/metodo.org "Protocolo experimental" --obra artigo
studium -p tcc scriptorium composicao norma IEEE --obra artigo
studium -p tcc scriptorium compoe Scriptorium/metodo.org --acao rebaixar --obra artigo
studium -p tcc scriptorium composicao migra --obra artigo
```

A última operação só adota metadados da pesquisa se a obra ainda os herdar.
`nenhuma` remove a norma por obra e `herdar` retoma o legado. O estilo precisa
estar disponível localmente ao exportar citações. A lista de papéis é obtida
com `scriptorium composicao papeis`. Uma chamada inválida bloqueia a
gravação e a exportação; corrija a origem pela auditoria e E em STU143.

### Grupos editoriais e organização de subárvores (1.2, etapa 1)

Um grupo é um cabeçalho estrutural sem arquivo de redação. Permite reunir textos
sob uma parte, capítulo, seção ou subseção. É registrado apenas na obra, em
`Scriptorium/Estrutura/<obra>.org`, usando o esquema 3. As composições legadas
continuam legíveis; não há migração global automática.

```sh
studium -p tcc scriptorium composicao grupo "Parte experimental" --id parte --papel parte
studium -p tcc scriptorium composicao grupo "Métodos" --id metodo --papel capitulo --pai grupo:parte
studium -p tcc scriptorium composicao grupo "Amostragem" --papel subsecao --pai grupo:metodo
studium -p tcc scriptorium compoe Scriptorium/amostras.org --acao incluir --pai grupo:amostragem
# Se o texto já estiver incluído, usar mover em vez de incluir.
studium -p tcc scriptorium compoe grupo:metodo --acao mover --raiz
studium -p tcc scriptorium compoe grupo:metodo --acao mover --pai grupo:parte
studium -p tcc scriptorium compoe grupo:metodo --acao excluir --subarvore
studium -p tcc scriptorium compoe grupo:metodo --acao incluir --subarvore
studium -p tcc scriptorium composicao elemento sumario
studium -p tcc scriptorium composicao sumario 3
```

Em STU143, `H` inicia a criação, `M` prepara a movimentação com
`--pai` ou `--raiz`, `F` muda o papel e `L` o título. `r` exige
confirmação na coluna Op e retira toda a subárvore; `i` restaura as
chamadas retiradas com seus descendentes ainda retirados. Nenhum arquivo
de redação é excluído. No shell, a retirada de uma chamada com filhos
exige `--subarvore` explicitamente. A restauração conserva IDs e a
ordem interna, mas a chamada retorna ao fim dos irmãos adequados,
não necessariamente à posição anterior. A ausência de um descendente
impede a restauração integral.

Grupos admitem os papéis `parte`, `capitulo`, `secao` e `subsecao`.
Uma parte permanece na raiz, uma subseção deve possuir pai, e a árvore
admite até seis níveis. Os cabeçalhos internos dos textos são deslocados
na compilação, sem modificá-los. Elementos pré/pós-textuais e conclusão
continuam fora de grupos. Em livros com capítulos explicitamente
identificados, a numeração de objetos acompanha os capítulos, inclusive
quando estes estão dentro de partes. O papel estrutural ainda não equivale
a uma macro LaTeX específica (por exemplo, `\part`); essa adaptação
pertence à consolidação dos modelos de publicação.

O sumário tem profundidade por obra de 1 a 6 (padrão 2). A configuração
não insere o sumário por si só; use `G` ou o comando de elemento.
Org conserva a diretiva, TEX/PDF usam o contador LaTeX (limite usual de
cinco níveis, com aviso se configurado em seis) e os demais formatos
recebem uma lista de títulos na profundidade escolhida, sem páginas
inventadas.

`composicao lista --json` distingue `tipo_chamada`, `chave` e
`id`; para grupos, `arquivo` é vazio. Uma obra clonada recebe novos
IDs; uma obra independente não herda os grupos da principal. Fragmentos
por ID Org ainda não fazem parte deste incremento.

### Auditoria, rigor e aceites

A auditoria diz o que impede a exportação e o que é um aviso que se justifica. Um aviso se aceita com um motivo, que fica em `Scriptorium/Estrutura/<obra>.aceites.json` com quem aceitou e quando, e a auditoria passa a mostrá-lo como aceito. Um crítico não se aceita. `--rigor`, para submeter, faz parar também as pendências de fundamentação, as notas sem estado epistêmico, as chaves antigas, as fontes ausentes, as situações editoriais e os resultados não atuais que não foram aceitos; a exportação com `--rigor` pára no mesmo ponto.

Uma afirmação que ainda não tem a sua evidência se marca no próprio texto, numa linha que nunca sai na exportação:

```org
#+PENDENTE: fonte da taxa de erro do barramento
A taxa de erro é baixa.
```

A pendência não se aceita: resolve-se tirando a linha quando a fonte chega. O Studium não julga se uma frase sem citação está certa.

```sh
studium -p tcc scriptorium composicao audita --rigor
studium -p tcc scriptorium composicao aceita 3f2a9c0d --motivo "Nota de método, revisada pela orientação"
studium -p tcc scriptorium exportar-manuscrito --formato pdf --rigor
```

### Objetos numerados

Figuras, tabelas, equações e códigos com `#+LABEL:` (e `#+CAPTION:`) são objetos da obra: numerados na ordem dela, capítulo por capítulo num livro (`Figura 2.1`), e chamados por `[[fig:curva]]`, `[[tab:medidas]]`, `[[eq:desvio]]` e `[[cod:laco]]` em qualquer texto, mesmo antes do objeto. A chamada vira o número no leitor e na exportação. Um rótulo usado duas vezes e uma chamada a nada são críticos, na linha. `scriptorium objetos` lista número, rótulo, legenda, origem e chamadas; a biblioteca "Objetos" leva cada chamada ao cursor do Emacs, do Vim ou do Neovim.

### Glossário, siglas e índice

O glossário é da pessoa, em `Scriptorium/Glossario/glossario.org`, um título por termo:

```org
* Controller Area Network
:PROPERTIES:
:ID: can
:SIGLA: CAN
:IDIOMA: en
:SINONIMOS: barramento CAN
:FONTE: [cite:@iso11898]
:END:
Barramento serial dos veículos.
```

`[[gls:can]]` chama o termo: a primeira vez sai "Controller Area Network (CAN)", as outras "CAN". A exportação acrescenta a lista de abreviaturas e siglas e o glossário, só com os termos chamados e os marcados `:INCLUIR: t`, em ordem alfabética ou de uso (`#+ORDEM: uso`). Termo repetido é crítico; sigla de dois termos e definição nunca usada são avisos. O índice remissivo vem das marcas `#+INDEX: termo` do Org (`termo!subtermo` para um subtermo): em LaTeX e PDF com as páginas que o LaTeX dá (`makeidx`, com `latexmk` para o PDF); nos outros formatos, com as seções, porque não têm paginação final, e a mensagem diz.

### Elementos gerados

Capa e folha de rosto (da ficha do projeto), listas de figuras, de tabelas e de siglas, sumário, referências, glossário e índice entram na obra como um texto: `scriptorium composicao elemento <elemento>`, ou `G` na STU143. Cada um vai para o lugar que a NBR 14724 lhe dá, e `u` e `b` o movem; `r` o retira. Em LaTeX e PDF o sumário e as listas são os do LaTeX; nos outros formatos, listas escritas pelo Studium, sem páginas. As referências saem no lugar do elemento, antes dos apêndices. Nenhum elemento é escrito num texto da pessoa.

### Transclusões vivas e fixadas

`{{notae:medida}}` e `#+TRANSCLUIR: ../Investigatio/tabelas/medidas.csv` são vivas: mostram o atual. Uma transclusão se fixa numa versão: `{{notae:medida@v0002}}`, a versão guardada da nota, julgada pelo estado epistêmico que tinha; `#+TRANSCLUIR: … :fixada 3f2a9c0d1b2e`, uma cópia em `Scriptorium/Fixadas/` com essa impressão digital. A fixada mostra o que foi fixado e diz quando há algo mais novo. Uma cópia fixada alterada é um erro, nunca mostrada como se fosse a fixada. Só a linha da chamada muda; o original incluído nunca.

```sh
studium -p tcc scriptorium transclusoes Scriptorium/resultados.org
studium -p tcc scriptorium transclusao fixa Scriptorium/resultados.org 3
studium -p tcc scriptorium transclusao atualiza Scriptorium/resultados.org 3
studium -p tcc scriptorium transclusao viva Scriptorium/resultados.org 3
```

### Comparação e comentários

`scriptorium compara <texto|@obra> [versão] [outra]` compara duas versões gravadas, ou uma versão e o atual, com acréscimos, remoções e o contexto; `--conteudo` separa o que mudou no conteúdo do que é só formatação (marcas de ênfase, espaços, quebras de linha).

Comentários de revisão ficam em `Scriptorium/Revisao/comentarios.json`, nunca no texto: autor, data, trecho, linha, seção, categoria (redação, conteúdo, método, referência, formatação, outro), estado (aberto, respondido, resolvido), resposta, evidência e uma nota interna, que nunca sai. O trecho é conferido na linha quando o comentário nasce; depois, `scriptorium comentarios` diz se ele está no lugar, se mudou de linha ou se ficou deslocado, à espera de `scriptorium comentario reancora`. `scriptorium comentario exporta` escreve as respostas escolhidas.

### Submissões

`scriptorium submissao nova <destino>` congela a rodada 1 com as exportações da obra (`--arquivos pdf,docx`), cada arquivo com a sua impressão digital, em `Scriptorium/Submissoes/<id>/`. Nada é enviado: o Studium não envia nem escreve a ninguém, e a rodada só consta como enviada quando a pessoa diz (`scriptorium submissao enviada --identificador … --data …`). Pareceres e respostas ficam congelados ao lado; `scriptorium submissao rodada` congela a seguinte, e as anteriores ficam idênticas; `scriptorium submissao verifica` confere tudo.

### Perfis de formatação e pré-verificação

Um perfil separa o estilo bibliográfico (CSL) da forma do documento: papel, margens, corpo, entrelinha, idioma, recuo, partes obrigatórias e limites. Cada um diz a norma, a versão, onde foi lido e quando. Embutidos: ABNT, APA, IEEE, Vancouver, Chicago, SBC, ACM e Abakós; os da pessoa ficam em `~/Studium/Templates/Perfis/` (`scriptorium perfil copia`). `scriptorium exportar-manuscrito --perfil <id>` aplica o estilo e, em LaTeX e PDF, a forma da página; em DOCX e ODT, a forma vem de um modelo de documento em `Templates/Perfis/<id>.docx` ou `.odt`.

Um perfil é conferido pela sua forma (`perfis::problems`) antes de ser usado: chaves conhecidas, textos onde se esperam textos, papel `a4` ou `letter` (os que a exportação aplica), medidas com unidade (`3cm`, `25mm`, `1in`, `12pt`; a vírgula vale), entrelinha numérica, idioma como `pt-BR`, e regras de um tipo conhecido com o que o tipo pede (o formato do texto procurado, `min` ou `max`, `min` que não passa de `max`). Um valor vazio não diz nada e deixa a parte como a exportação a tem. Um arquivo seu que não passa não é usado, e o embutido de mesmo nome não toma o lugar dele em silêncio: `scriptorium perfis` mostra o arquivo e o primeiro problema, `--perfil` e `scriptorium perfil confere` recusam dizendo os dois, e `studium diagnostico` os aponta. Os embutidos passam todos (teste `perfis_e_destinatarios_estritos`).

Uma obra com norma e sem perfil continua com a página que a exportação lhe dava antes dos perfis (A4; para ABNT e APA, as suas margens, corpo e entrelinha), por `perfis::legacy_variables`: os perfis embutidos dessas normas são outros (o da APA é em papel carta e em inglês), e a obra não muda de forma sozinha.

`scriptorium perfil confere <perfil>` é a ficha de pré-verificação: cada regra com o que é (conferida pelo Studium, aplicada na exportação, ou à mão), o resultado (cumpre, viola, conferir à mão, não se aplica) e, numa violação, o lugar e o número exatos ("Scriptorium/resumo.org: 312 palavras; o máximo é 250"). Uma parte que o perfil pede é o texto do formato dela ou, se a obra não tem nenhum, um texto cujo título a nomeia (uma "Introdução" escrita como capítulo, um "Abstract" como seção), e a ficha diz "pelo título". A ficha não certifica conformidade nem substitui a avaliação editorial.


### Fragmentos de um texto

Um arquivo de redação pode conter várias subárvores reutilizáveis. Defina
um `CUSTOM_ID` único na gaveta de propriedades imediatamente após o
cabeçalho (ou após sua linha de planejamento). Exemplo:

```org
#+TITLE: Caderno de redação
* Metodologia
:PROPERTIES:
:CUSTOM_ID: metodologia
:END:
Descrição do método.
** Amostras
Amostras e parâmetros.
* Discussão
:PROPERTIES:
:CUSTOM_ID: discussao
:END:
Discussão dos resultados.
```

O fragmento inclui o corpo e seus descendentes públicos até o próximo
cabeçalho de nível igual ou superior. A chamada tem um cabeçalho editorial
próprio: não se repete o título da âncora no corpo. O identificador aceita
até 128 caracteres ASCII (letras, números, ponto, hífen e sublinhado),
distingue maiúsculas de minúsculas e deve permanecer estável; não se usa a
posição em linhas como identidade. Neste incremento, não se aceitam IDs
globais `:ID:`, blocos nomeados ou faixas de linhas como chamadas de
Compositio. Isso não altera a sintaxe de transclusões de materiais existente.

```sh
studium -p can scriptorium composicao nova "Artigo de pesquisa" --tipo artigo
studium -p can scriptorium composicao fragmentos Scriptorium/caderno.org --json
studium -p can scriptorium composicao fragmento Scriptorium/caderno.org metodologia --obra artigo-de-pesquisa --papel secao
studium -p can scriptorium composicao fragmento Scriptorium/caderno.org discussao --obra artigo-de-pesquisa
studium -p can scriptorium composicao lista --obra artigo-de-pesquisa --json
studium -p can scriptorium composicao audita --obra artigo-de-pesquisa
studium -p can scriptorium exportar-manuscrito --obra artigo-de-pesquisa --formato org
```

No STU143, selecione um texto e pressione `P` para listar seus fragmentos
públicos na zona de disponíveis; use `i` ou Enter para incluir e `P` para
voltar à lista de textos. `I` prepara a inclusão por comando, inclusive para
definir um pai editorial com `--pai`. Se o arquivo integral já está na obra,
retire sua chamada primeiro (isso não altera o arquivo). As operações de
reordenação, retirada e reinclusão funcionam com o ID da chamada ou a chave
`Scriptorium/caderno.org::#metodologia`. O leitor abre apenas o fragmento e
F4/e edita a origem na linha atual. O estado de escrita é o do documento de
origem. A comparação de versões de uma obra considera o arquivo de origem
inteiro, uma vez por arquivo, não apenas as subárvores.

Não são elegíveis âncoras privadas, ambíguas, inexistentes ou detectadas
dentro de blocos literais. Se uma edição externa tornar âncoras sobrepostas
ou inválidas, a auditoria acusa o erro; não se seleciona silenciosamente
outra região. Corrija a origem ou retire a chamada. O esquema editorial 4
registra a chave da âncora no Org com `#+INCLUDE: "../caderno.org::#metodologia"
:only-contents t :minlevel N` (em uma única linha). O arquivo da pesquisa
não é modificado. O separador `::#` é reservado e não deve ocorrer no nome
físico dos arquivos de redação. Use a exportação compilada do Studium para
publicação e limpeza dos andaimes; a exportação direta por terceiros pode
interpretar metadados privados ou inclusões de outra forma.

## Autoria editorial

Em STU143, `C` abre STU148 (`=148` abre a obra principal). `i` inclui uma pessoa cadastrada,
`u/b` ordenam, `r` seguido de Enter retira somente daquela obra. `n` permite registrar uma
coautoria histórica; `H` propõe restaurar a herança do projeto. A origem histórica não é
reescrita pela ordenação editorial, nem um participante CRediT ganha autoria automaticamente.

A autoria antiga é herdada em obras sem lista própria. Uma obra pode registrar os nomes
ordenados com `#+STUDIUM_AUTOR:`; a autoria visível em Org está em `#+AUTHOR:`. O exportador
envia ao Pandoc a lista estruturada, sem metadados internos. O cadastro de origem ainda usa
nomes, não IDs de pessoa, e não contém afiliações editoriais, ORCID ou identificação do
autor correspondente; esses campos e as notas de autoria são etapas futuras. A edição anônima
para avaliação cega é da Praesentatio (`--anonimo`).

```sh
studium -p tcc projeto coautoria "Joana Lima"
studium -p tcc scriptorium autoria define "Joana Lima" "Marina Duarte" --obra manuscrito
studium -p tcc scriptorium autoria lista --obra manuscrito
studium -p tcc scriptorium autoria herda --obra manuscrito
```

## Composição e publicação

STU140 contém os arquivos de redação. N abre `scriptorium novas "Título A" "Título B"` para criar arquivos independentes em lote: eles nascem fora da composição final.

STU142 (B a partir da redação) é o **Dictionarium — dicionário científico**. Tab alterna as categorias, com indicação textual de disponibilidade. Enter insere no destino salvo quando disponível. Para buscar e inserir no cursor real, use `:StudiumDicionario` (Vim/Neovim) ou `M-x studium-insert-material` (Emacs). Consulte [Dicionário](DICIONARIO.md) para busca, localizadores, rodapés, completamento, consulta de usos e validação do buffer sem gravação.

STU146 (x na redação/composição) exporta a obra: o arquivo único, com cada chamada resolvida, num arquivo só de `Scriptorium/Exportacoes/`. Poemas saem em blocos `VERSE`, citações longas em `QUOTE`. Org é nativo; LaTeX, PDF, TXT, ODT, DOCX e HTML utilizam Pandoc, com LaTeX para PDF. O Pandoc roda isolado pelo Bubblewrap quando o sistema permite (os textos só para leitura, sem pasta pessoal nem rede), numa pasta de trabalho à parte; sem o Bubblewrap, roda como a pessoa, e a mensagem diz. Um texto que peça a inclusão de outro arquivo (`#+INCLUDE`) ou aponte um arquivo fora do projeto é recusado antes do conversor. A saída é conferida (um PDF completo, um ODT e um DOCX com o que os define, um LaTeX com o documento inteiro, nada vazio) e só então substitui a anterior; numa falha, a anterior fica, e o que o conversor recebeu e disse fica em `Scriptorium/Exportacoes/falhas/`. O que o formato não carrega é dito: figuras só com a legenda em TXT, fórmulas em texto, o índice sem páginas. As citações pedem o Pandoc 2.11 ou o `pandoc-citeproc`. Um aviso do conversor não perde a exportação: sai na mensagem. Uma figura SVG vira PNG (DOCX, ODT) ou PDF (LaTeX) pelo `rsvg-convert`; sem ele, versões do Pandoc podem preservar SVG no DOCX/ODT; se o conversor indicar perda de imagem ou não incorporar nenhuma mídia esperada, a publicação é recusada e a anterior permanece. O PDF pode exigir o conversor, e a mensagem diz como instalá-lo (no Mint: `sudo apt install librsvg2-bin`). Instale previamente o CSL correspondente na Bibliotheca. Para ODT/DOCX, um documento de referência local pode definir formatos de página; o estilo CSL determina citações e bibliografia, não garante conformidade integral do projeto gráfico. Os perfis ABNT e APA em LaTeX/PDF estabelecem margens, corpo e entrelinhas aproximados e devem ser conferidos conforme o regulamento institucional.

```sh
studium -p tcc scriptorium novas "Introdução" "Método" "Resultados"
studium -p tcc scriptorium compoe Scriptorium/metodo.org --acao incluir
studium -p tcc scriptorium composicao lista --json
studium -p tcc scriptorium biblioteca --tipo Tabelas --json
studium -p tcc scriptorium exportar-manuscrito --formato odt --norma APA
studium -p tcc scriptorium exportar-manuscrito --formato pdf --norma ABNT
```

## Com a Praesentatio

Um texto inteiro (`Scriptorium/metodo.org`) ou uma seção (`Scriptorium/metodo.org::Medição`) pode entrar num pacote da Praesentatio. Passa pela mesma limpeza da exportação e pela auditoria: caminhos da máquina, `#+ANOMALIA:`, marcas `FIXME` e citações sem referência bloqueiam a publicação.

### Prévia paginada da composição

Em STU143, Enter lê a obra a partir da chamada selecionada; no leitor
STU145, `[` e `]` percorrem os cabeçalhos do texto compilado. A estrutura
original do texto continua intacta. Pressione `V` em STU143 para compilar
uma prévia e abrir o visualizador PDF externo. A prévia usa o mesmo
compilador, auditoria, norma e opções de representação da publicação
definitiva; exige Pandoc e LaTeX locais. O terminal permanece disponível
durante a conversão. A prévia não é a publicação final.

```sh
studium -p pesquisa scriptorium composicao previa --obra artigo
studium -p pesquisa scriptorium composicao previa --obra artigo --abrir
studium -p pesquisa scriptorium composicao previa --obra artigo --json
```

A saída fica em `.studium/previas/pesquisa/artigo.pdf` na raiz do espaço
de trabalho (não dentro da pesquisa), sem sobrescrever o PDF em
`Scriptorium/Exportacoes/` nem registrar versão de pesquisa. Repetir o
comando atualiza somente a prévia se houver sucesso. Uma falha na
conversão mantém o PDF anterior e conserva diagnóstico local quando
possível. Os avisos do exportador, inclusive limitações de isolamento
e de paginação de índices, também se aplicam à prévia.


### Ficha editorial por obra (STU149)

Na composição (STU143), `D` abre a ficha da obra corrente. Salvar com
Ctrl+S ou cancelar com F3. A autoria e suas afiliações ficam no STU148
(`C` na composição, `a` para definir afiliação e `A` para retirá-la).
Não há alteração da autoria histórica do projeto.

Exemplos (substituir o identificador da obra e o autor pelos reais):

```sh
studium -p tcc scriptorium composicao ficha --obra artigo
studium -p tcc scriptorium composicao ficha --obra artigo   --idioma pt-BR --resumo "Síntese do estudo."   --palavras-chave "CAN FD; sistemas distribuídos" --meta 5000
studium -p tcc scriptorium perfis
studium -p tcc scriptorium composicao afiliacao "Marina Duarte"   --obra artigo --valor "Universidade, Departamento de Engenharia"
studium -p tcc agenda nova "Submeter artigo" 2027-04-15 --marco
studium -p tcc agenda lista --json
studium -p tcc agenda identifica "<ID da entrada>"
studium -p tcc scriptorium composicao ficha --obra artigo --prazo "<ID persistente>"
```

A data é resolvida na Agenda, nunca copiada. O resumo é uma linha de texto
simples (até 4000 caracteres conforme o limite do núcleo); use uma seção
Org para resumo complexo. Palavras-chave separadas por ponto e vírgula.
Não inclua simultaneamente o resumo da ficha e um texto de resumo do
mesmo idioma. Para resumos estrangeiros, indique explicitamente o idioma
da ficha, inclusive quando o perfil tiver seu próprio idioma. O perfil e
a norma podem ser substituídos na exportação. Objetivo, prazo e meta são
dados privados de planejamento. A meta conta palavras do manuscrito
compilado, sem os campos da ficha. Um valor vazio remove um campo opcional
(`--meta 0` também retira a meta).

### Promoção editorial de notas (STU128, 1.2 etapa 5)

A incorporação de um texto de pesquisa não é uma transclusão. Na ficha ou no
catálogo do Notae, `U` abre a prévia de promoção editorial. Conferir o texto,
`F2` grava um novo arquivo Org em Scriptorium, no estado de rascunho. O texto
não integra nenhuma obra automaticamente, inclusive em projetos legados.
A nota de origem permanece intacta. `R` renova a prévia; se a nota ou seus
metadados mudarem depois da conferência, a gravação é recusada.

No shell:

```sh
studium -p can scriptorium promove metodo
# Copiar a revisão SHA-256 exibida na prévia, substituindo REVISAO:
studium -p can scriptorium promove metodo --confirmar --revisao REVISAO
studium -p can scriptorium promocoes --json
```

O destino padrão é `Scriptorium/nota-metodo.org`. Opcionalmente, no shell,
`--id`, `--titulo` e `--formato` personalizam o destino: repetir as mesmas
opções na confirmação. Um arquivo existente nunca é substituído. O ensaio
ou poema mantém seu gênero; os demais textos assumem o gênero texto. A
referência bibliográfica vinculada à ficha não vira uma citação automática.

Só notas de prosa Org gerenciadas, ativas, confirmadas (com o mesmo hash)
ou não classificadas podem ser promovidas. A cópia preserva a prosa, listas,
citações explícitas, títulos sem etiquetas, tabelas simples e blocos de
citação/verso. Metadados da ficha, comentários, gavetas e subárvores privadas
são retirados. Vínculos locais com descrição tornam-se texto; vínculos
locais sem descrição, inclusões, código, fórmulas, figuras, marcação
incompatível e regiões Org malformadas são recusados. Objetos de pesquisa
devem ser incluídos pelos mecanismos editoriais de citação e transclusão,
não por cópia indiscriminada.

Um comentário Org no cabeçalho registra o ID da nota, os hashes da fonte
e do texto copiado, o estado epistêmico e a data. Não é emitido na publicação
compilada. O STU127 mostra o vínculo de proveniência; o comando
`scriptorium promocoes` informa se a fonte ou a cópia mudou. Alterações
posteriores da nota não modificam a redação independente. A auditoria da
obra sinaliza fonte ausente, alterada ou não confirmada; no rigor são
impeditivos. O comentário é editável como o restante do Org e não é uma
assinatura criptográfica. Não há sincronização nem conversão geral de Org.

### Edições congeladas (STU184)

Em STU143, `Z` abre o catálogo de edições da obra selecionada. `n` ou
F2 prepara o comando de congelamento; informar um identificador novo. `c`
confere os hashes; Enter ou `o` só abre o resultado se a conferência passar.
O atalho direto é `=184` (obra principal).

```sh
studium -p can scriptorium edicao congela defesa-01 --obra manuscrito --formato org
studium -p can scriptorium edicao congela submissao-01 --obra artigo --formato pdf
studium -p can scriptorium edicoes --obra artigo --json
studium -p can scriptorium edicao confere submissao-01 --obra artigo
studium -p can scriptorium edicao abre submissao-01 --obra artigo
```

Diferente da prévia e da exportação corrente, a edição não pode ser
substituída pelo Studium. O diretório privado do projeto
`.studium/edicoes/<obra>/<id>/` guarda o manuscrito no formato escolhido,
a fonte compilada `fonte.org`, figuras copiadas com nomes locais, bibliografia
restrita às chaves usadas, CSL quando aplicado, metadados do conversor e
modelo ODT/DOCX quando usados. A operação é publicada por renomeação no
mesmo sistema de arquivos após conferir os materiais. Uma falha ou
cancelamento antes da publicação não cria uma edição.

A bibliografia retém os campos bibliográficos das entradas selecionadas,
omitindo anexos locais e campos comuns de anotação interna. Entradas
selecionadas com macros ou dependência de outras entradas exigem
normalização prévia; SVGs com referências externas ou construções ativas
exigem uma figura autônoma ou PNG. O limite é 128 MiB por arquivo e
512 MiB por edição. Não há cópia do acervo de fontes ou das notas de pesquisa.
A saída continua sujeita à revisão humana de dados pessoais e de conteúdo.

`manifesto.json` registra revisão SHA-256 dos insumos e opções, formato,
identificadores, ferramentas e argumentos de conversão, avisos de
representação e hashes individuais; `SHA256SUMS` inclui o próprio manifesto.
A conferência detecta arquivos alterados, ausentes ou adicionais. O selo
não é uma assinatura digital nem torna os arquivos imutáveis para quem
possui acesso ao sistema de arquivos. A edição é preservada na cópia
integral do projeto; não tratar o histórico Git como backup de binários.

Conversões requerem isolamento pelo Bubblewrap; caso indisponível, só
executam com `--sem-isolamento` explicitamente informado para conteúdo
confiável. A receita e os insumos preservados permitem reconstrução
manual; não há ainda reconstrução automatizada nem garantia de identidade
bit a bit entre versões de Pandoc/TeX, fontes, templates e ambientes.

### Conferência editorial antes de publicar

Na STU143, Tab alcança a auditoria da obra; R alterna entre conferência
comum e rigorosa, e a prepara o comando de aceite motivado da linha.
F4 abre o arquivo na linha indicada, quando disponível. R altera somente
a conferência da tela; para exigir rigor na exportação, use o respectivo
comando com `--rigor`. Pelo shell:

```bash
studium -p tcc scriptorium composicao audita --obra artigo --rigor
studium -p tcc scriptorium exportar-manuscrito --obra artigo --formato pdf --rigor
```

Os erros de estrutura, chave bibliográfica, fonte incorporada ausente
ou adulterada e privacidade impedem inclusive a exportação Org. Referências
importadas sem original geram aviso; sob rigor, exigem resolução ou aceite
motivado. Uma pendência de fundamentação nunca é aceita. A conferência
reutiliza os SHA-256 registrados na Bibliotheca; não os substitui.
O conversor recebe uma bibliografia com apenas as chaves auditadas.
A exportação Org comum mantém as chamadas de citação; a edição congelada
preserva também o BibTeX e os materiais necessários. Links de arquivos
publicáveis devem ser figuras declaradas; não use inclusões externas
ou blocos de exportação arbitrários. Exemplos de código permanecem literais.
Nenhum desses controles substitui a revisão humana de informações sensíveis.

Se a conversão falhar ou o destino mudar durante a operação, a publicação
anterior ou concorrente é preservada. Sob `--rigor`, conversores sem
Bubblewrap exigem `--sem-isolamento`, somente para insumos confiáveis.
A conversão comum ainda permite o fallback local informado, por
compatibilidade. A execução local não é uma barreira de segurança.

Na execução isolada, o caminho de referência de `Exportacoes/` é criado
vazio dentro do sandbox somente para resolver os vínculos relativos.
Apenas as figuras declaradas são montadas para leitura, sem expor as
exportações anteriores. A conversão DOCX/ODT com figuras verifica a
presença de mídia no documento e recusa diagnósticos conhecidos de perda
de imagem (mesmo quando o Pandoc retorna sucesso). Essa conferência
não substitui a inspeção visual de todas as figuras. Para compatibilidade
de SVG e PDF no Mint, instale `librsvg2-bin` conforme necessário.

## Exemplaria (1.4)

Y em STU143 abre STU185, o catálogo local de modelos LaTeX. A ficha
da obra seleciona a revisão; a exportação e a prévia requerem autorização
explícita para utilizá-la. Consulte [Exemplaria](EXEMPLARIA.md).
