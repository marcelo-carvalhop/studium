# Scriptorium — redação e manuscritos

A área 4 trabalha sobre seções Org na raiz de `Scriptorium/`. O conteúdo científico permanece em arquivos de texto; o editor é externo. As seções legadas são ordenadas pelo nome após seções com `#+ORDEM:`; o formulário reorganiza a ordem quando uma seção é inserida.

| Tela | Função |
|---|---|
| STU140 | Estrutura: formato, palavras, estimativa A4/B5, cópia e estado de cada texto |
| STU141 | Criação: título, formato, identificador e posição |
| STU142 | Bibliotecas de redação: materiais para inserir |
| STU143 | Composição final: as chamadas da obra, a auditoria e os textos de fora |
| STU145 | Leitura, foco entre blocos e acesso à origem |
| STU144 | Cópia manual, folhas virtuais e retomada do cursor |
| STU146 | Exportação da obra |
| STU147 | Obras do projeto: cada composição sobre os mesmos textos |
| STU148 | Autoria editorial: seleção e ordem dos autores de uma obra |

Em STU140: s/Enter lê, c retoma a transcrição, e/F4 edita, v/F6 registra versão, d seguido de Enter retira sem apagar. `S` muda o estado do texto (rascunho, revisão, pronto) e `F` o formato. P abre a navegação de outros arquivos. x exporta o texto compilado. Para restaurar, use o comando `scriptorium restaurar Scriptorium/secao.org`.

## Formatos de texto

O formato diz o que um texto é. Ele decide o esqueleto do arquivo novo, o que se conta além das palavras, como o leitor o mostra e onde ele fica na composição final. É uma linha do cabeçalho, que nenhum exportador publica:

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

O nome "seção de artigo" segue a NBR 6022, que divide o artigo em seções; `capitulo-artigo` é aceito como sinônimo. A faixa do resumo vem da natureza do projeto (o artigo científico usa a de periódicos; o projeto de estudo livre, a dos demais documentos).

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

Espaço/j avança e registra o bloco; k recua; v conclui a folha; [ e ] percorrem folhas; m alterna formato; e/F4 abre o arquivo de origem na linha correspondente; o abre a figura. F7/F8 rolam a folha sem alterar o progresso. O estado por seção é gravado em `.studium/transcricao.json` no projeto. Âncoras de conteúdo permitem retomar após pequenas alterações; se o trecho desaparece, a posição é limitada ao intervalo atual. Não se pressupõe que a nova paginação mantenha todas as folhas já copiadas.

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

## Composição final

A obra é um arquivo único feito só de chamadas aos textos, que continuam nos seus arquivos: `Scriptorium/Estrutura/manuscrito.org`. Nenhum texto é copiado. O Emacs (`C-c C-e`) e o Pandoc exportam esse arquivo como ele está, e o Studium o lê do mesmo modo.

```org
#+TITLE: Sincronização lógica em redes CAN FD
#+AUTHOR: Marina Duarte
#+STUDIUM_COMPOSICAO: final
#+BIBLIOGRAPHY: ../../Bibliotheca/referencias.bib

* Resumo
:PROPERTIES:
:UNNUMBERED: t
:END:
#+INCLUDE: "../resumo.org" :lines "4-" :minlevel 2

* Introdução
#+INCLUDE: "../introducao.org" :lines "4-" :minlevel 2

* Referências
:PROPERTIES:
:UNNUMBERED: t
:END:
#+PRINT_BIBLIOGRAPHY:
```

Cada texto entra pelo seu título, como título de primeiro nível da obra; `:lines` deixa de fora o cabeçalho do texto (um exportador juntaria todos os títulos e autores num só), e `:minlevel 2` põe as seções do texto abaixo do título dele. O resumo e as referências, elementos pré e pós-textuais da NBR 14724, saem sem número (`:UNNUMBERED: t`, que o Emacs e o Pandoc respeitam); capítulos, seções e a conclusão são numerados. As linhas da bibliografia só aparecem quando algum texto incluído cita com `[cite:…]`.

STU143 (M em STU140) tem três zonas, como a composição de um pacote em STU172:

- **Chamadas**: os textos da obra, na ordem, com formato, palavras e estado. `u` e `b` mudam a ordem; `r` e Enter retiram a chamada (o texto fica); `s` lê só o texto; Enter lê a obra inteira.
- **Auditoria**: chamada para arquivo ausente e texto com erro de compilação (críticos); texto que ainda não está pronto, resumo depois do corpo da obra, texto depois da conclusão, mistura de capítulos de livro e seções de artigo, resumo fora da NBR 6028, texto sem `#+TITLE` e chamadas desatualizadas (avisos).
- **Disponíveis**: os textos fora da obra. `i` (ou Enter) inclui no lugar do formato: o resumo depois do que abre a obra, a conclusão no fim, os demais antes da conclusão.

`T` dá título à obra (o do projeto, até lá); `S` e `F` mudam estado e formato do texto da linha; `A` grava ou regrava o arquivo de chamadas quando um cabeçalho mudou; `E` abre o arquivo único no editor; `x` exporta. A composição de uma versão anterior (uma lista de links) continua sendo lida e é regravada como chamadas na primeira mudança. Enquanto o arquivo não existe, todos os textos fazem parte da obra, na ordem de `#+ORDEM:`.

```sh
studium -p tcc scriptorium compoe Scriptorium/resumo.org --acao subir
studium -p tcc scriptorium composicao intitula "Sincronização lógica em redes CAN FD"
studium -p tcc scriptorium composicao audita
studium -p tcc scriptorium composicao grava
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
| `livro` | capítulos | capítulos de livro; o resumo pela natureza do projeto (num TCC, de 150 a 500 palavras) |
| `artigo` | seções | seções de artigo; o resumo de 100 a 250 palavras, como em periódicos, qualquer que seja o projeto |
| `texto` | livre | o que vale para qualquer obra; o resumo pela natureza do projeto |

A obra principal é `manuscrito.org`, a de antes; as outras têm o nome do título. STU147 (`O` na composição) lista as obras com tipo, textos, palavras e quantos estão prontos: Enter abre a composição daquela obra, `e` a exporta, `n` cria outra e `d` a retira para `Estrutura/Retiradas/` (os textos ficam; a principal não sai). Todo comando de composição e a exportação aceitam `--obra`; sem ele, valem para a principal. A exportação de uma obra vai para `Scriptorium/Exportacoes/<obra>.<formato>`.

```sh
studium -p tcc scriptorium composicao nova "Ressincronização em CAN FD" --tipo artigo --de manuscrito
studium -p tcc scriptorium composicoes
studium -p tcc scriptorium composicao audita --obra ressincronizacao-em-can-fd
studium -p tcc scriptorium exportar-manuscrito --formato pdf --obra ressincronizacao-em-can-fd
studium -p tcc scriptorium composicao retira --obra ressincronizacao-em-can-fd --confirmar
```

`--de manuscrito` começa a obra nova com as chamadas da principal; sem ele, ela nasce vazia, e os textos entram pela lista de disponíveis de STU143.

## Autoria editorial

Em STU143, `C` abre STU148 (`=148` abre a obra principal). `i` inclui uma pessoa cadastrada,
`u/b` ordenam, `r` seguido de Enter retira somente daquela obra. `n` permite registrar uma
coautoria histórica; `H` propõe restaurar a herança do projeto. A origem histórica não é
reescrita pela ordenação editorial, nem um participante CRediT ganha autoria automaticamente.

A autoria antiga é herdada em obras sem lista própria. Uma obra pode registrar os nomes
ordenados com `#+STUDIUM_AUTOR:`; a autoria visível em Org está em `#+AUTHOR:`. O exportador
envia ao Pandoc a lista estruturada, sem metadados internos. O cadastro de origem ainda usa
nomes, não IDs de pessoa, e não contém afiliações editoriais, ORCID ou identificação do
autor correspondente; esses campos, a anonimização e as notas de autoria são etapas futuras.

```sh
studium -p tcc projeto coautoria "Joana Lima"
studium -p tcc scriptorium autoria define "Joana Lima" "Marina Duarte" --obra manuscrito
studium -p tcc scriptorium autoria lista --obra manuscrito
studium -p tcc scriptorium autoria herda --obra manuscrito
```

## Composição e publicação

STU140 contém os arquivos de redação. N abre `scriptorium novas "Título A" "Título B"` para criar arquivos independentes em lote: eles nascem fora da composição final.

STU142 (B a partir da redação) alterna entre Citações, Figuras, Tabelas, Fórmulas, Código e Textos com Tab. Enter insere ao fim do arquivo selecionado no acervo, ou na linha do bloco em foco no leitor. A biblioteca inclui referências não retiradas, materiais Notae aptos à reutilização, figuras da redação e artefatos experimentais. Para selecionar no cursor **real**, use `:StudiumBiblioteca` (Vim/Neovim, também LocalLeader sl) ou `M-x studium-insert-material` (Emacs, também prefixo Studium + l). A inserção é no buffer e permanece editável/desfazível até a gravação.

STU146 (x na redação/composição) exporta a obra: o arquivo único, com cada chamada resolvida, num arquivo só de `Scriptorium/Exportacoes/`. Poemas saem em blocos `VERSE`, citações longas em `QUOTE`. Org é nativo; LaTeX, PDF, TXT, ODT, DOCX e HTML utilizam Pandoc, com LaTeX para PDF. Instale previamente o CSL correspondente na Bibliotheca. Para ODT/DOCX, um documento de referência local pode definir formatos de página; o estilo CSL determina citações e bibliografia, não garante conformidade integral do projeto gráfico. Os perfis ABNT e APA em LaTeX/PDF estabelecem margens, corpo e entrelinhas aproximados e devem ser conferidos conforme o regulamento institucional.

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
