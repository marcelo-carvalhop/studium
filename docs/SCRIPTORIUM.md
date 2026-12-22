# Scriptorium — redação e manuscritos

A área 4 trabalha sobre seções Org na raiz de `Scriptorium/`. O conteúdo científico permanece em arquivos de texto; o editor é externo. As seções legadas são ordenadas pelo nome após seções com `#+ORDEM:`; o formulário reorganiza a ordem quando uma seção é inserida.

| Tela | Função |
|---|---|
| STU140 | Estrutura: palavras, figuras, estimativa A4/B5 e progresso |
| STU141 | Criação: título, identificador e posição |
| STU145 | Leitura, foco entre blocos e acesso à origem |
| STU144 | Cópia manual, folhas virtuais e retomada do cursor |

Em STU140: s/Enter lê, c retoma, e/F4 edita, v/F6 registra versão, d seguido de Enter retira sem apagar. P abre a navegação de outros arquivos. x exporta o texto compilado. Para restaurar, use o comando `scriptorium restaurar Scriptorium/secao.org`.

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

## Composição e publicação (0.6.0)

STU140 contém os arquivos de redação. N abre `scriptorium novas "Título A" "Título B"` para criar arquivos independentes em lote. M abre STU143, que registra inclusão e ordem no arquivo Org `Scriptorium/Estrutura/manuscrito.org`: i inclui, r + Enter retira da composição (sem apagar o texto), u/b move a posição. Enter abre a composição compilada e c inicia a transcrição. Projetos sem manifesto conservam a ordem anterior; depois de criado o manifesto, arquivos novos podem ser incluídos explicitamente.

STU142 (B a partir da redação) alterna entre Citações, Figuras, Tabelas, Fórmulas, Código e Textos com Tab. Enter insere ao fim do arquivo selecionado no acervo, ou na linha do bloco em foco no leitor. A biblioteca inclui referências não retiradas, materiais Notae aptos à reutilização, figuras da redação e artefatos experimentais. Para selecionar no cursor **real**, use `:StudiumBiblioteca` (Vim/Neovim, também LocalLeader sl) ou `M-x studium-insert-material` (Emacs, também prefixo Studium + l). A inserção é no buffer e permanece editável/desfazível até a gravação.

STU146 (x na redação/composição) exporta o manuscrito completo. Org é nativo; LaTeX, PDF, TXT, ODT, DOCX e HTML utilizam Pandoc, com LaTeX para PDF. Instale previamente o CSL correspondente na Bibliotheca. Para ODT/DOCX, um documento de referência local pode definir formatos de página; o estilo CSL determina citações e bibliografia, não garante conformidade integral do projeto gráfico. Os perfis ABNT e APA em LaTeX/PDF estabelecem margens, corpo e entrelinhas aproximados e devem ser conferidos conforme o regulamento institucional.

```sh
studium -p tcc scriptorium novas "Introdução" "Método" "Resultados"
studium -p tcc scriptorium compoe Scriptorium/metodo.org --acao incluir
studium -p tcc scriptorium composicao lista --json
studium -p tcc scriptorium biblioteca --tipo Tabelas --json
studium -p tcc scriptorium exportar-manuscrito --formato odt --norma APA
studium -p tcc scriptorium exportar-manuscrito --formato pdf --norma ABNT
```
