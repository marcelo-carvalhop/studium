# Dictionarium — dicionário científico (1.3)

A biblioteca de redação do Scriptorium passa a reunir identificadores de
materiais locais, sem copiar o acervo para a memória do editor como texto de
pesquisa. O projeto selecionado é o único âmbito da consulta. Não há serviço
residente, pesquisa bibliográfica remota nem integração com IA.

## Consultar no terminal

```sh
studium -p can scriptorium dicionario "silva 2024"
studium -p can scriptorium dicionario "tabela" --todos
studium -p can scriptorium dicionario --tipo Figuras
studium -p can scriptorium dicionario --tipo Objetos --obra manuscrito
studium -p can scriptorium dicionario usos cite:silva2024
studium -p can scriptorium dicionario usos cite:silva2024 --obra manuscrito
studium -p can scriptorium dicionario valida Scriptorium/introducao.org
```

A consulta combina termos sem distinguir maiúsculas e acentos. Campos:
identificador, chave, título, autor, ano, etiqueta, tipo, origem, situação
e caminho. Use `--todos` para consultar itens reconhecidos, mas impedidos
de inserção. Chaves repetidas, referências retiradas, fontes alteradas
e artefatos experimentais desatualizados são tratados conservadoramente.
Fontes ausentes com metadados e chaves válidas continuam citáveis com
aviso, pois a referência bibliográfica não equivale ao exemplar local.
Duplicatas prováveis de metadados também são avisos; identificadores
ambíguos são bloqueados. Uma consulta não corrige o acervo.

| Identificador | Origem / chamada |
| --- | --- |
| `cite:silva2024` | Bibliotheca; `[cite:@silva2024]` |
| `nota:medidas` | Nota reutilizável; `{{notae:medidas}}` |
| `figura:Scriptorium/figuras/rede.svg` | Figura; ficha Org com rótulo determinístico |
| `csv:Investigatio/experimentos/exp01/estatisticas.csv` | Resultado publicado; diretiva TRANSCLUIR |
| `objeto:fig:rede`, `objeto:tab:medidas` | Referências cruzadas |
| `objeto:eq:desvio`, `objeto:cod:laco` | Fórmula e código identificados |
| `glossario:can` | `[[gls:can]]` |
| `transclusao:Scriptorium/metodo.org#protocolo` | Âncora Org reconhecida; diretiva TRANSCLUIR |
| `rodape-local:Scriptorium/metodo.org#observacao` | Rodapé já definido, válido no mesmo arquivo |
| `rodape:ensaio` | Preparar rodapé por trecho explicitamente selecionado |

Materiais Notae com marcadores privados ou impedimentos epistêmicos não
entram como conteúdo reutilizável. O catálogo não entrega corpo das notas,
PDFs, dados brutos, post-its ou entradas privadas. Investigatio fornece
apenas resultados de execução publicada, observadas restrições de dados
e atualidade. A definição de um rodapé exige um trecho publicável
confirmado pelo utilizador: não copia automaticamente uma nota inteira.

## Editores externos

Atualize a integração instalada para a mesma versão do executável, por
exemplo `build/studium editor instala emacs` (ou `vim`, `nvim`).
Não é preciso substituir a configuração pessoal do editor.

| Ação | Emacs | Vim/Neovim |
| --- | --- | --- |
| Consultar e inserir no cursor | C-c s l / M-x studium-insert-material | :StudiumDicionario ou LocalLeader sl |
| Inserir citação com localizador | C-u C-c s l | :StudiumCita |
| Completar chave após `[cite:@` | M-TAB / completion-at-point | Ctrl-X Ctrl-O em modo de inserção |
| Completar objeto após `[[fig:`, `[[tab:`, `[[eq:`, `[[cod:`, `[[gls:` | M-TAB | Ctrl-X Ctrl-O |
| Consultar usos | C-c s u | :StudiumUsos ou LocalLeader su |
| Validar buffer atual | C-c s f | :StudiumValida ou LocalLeader sf |

No Vim/Neovim, digite parte da seleção e use Tab para completar.
No Emacs, o seletor usa completing-read. A integração Neovim usa o
mesmo omnifunc e seletor nativo do Vim; não exige plugins de terceiros.
A inserção respeita o ponto do buffer, pode ser desfeita e não grava o
arquivo nem abre outro editor. Os diagnósticos de buffer são apresentados
em buffer de compilação (Emacs) ou lista de localizações (Vim/Neovim).
A integração do Diarium conserva seu funcionamento anterior.

Para rodapé de Notae, informe o rótulo e o trecho exato publicável.
A chamada é inserida no cursor e a definição com a proveniência ao final
do buffer, no mesmo grupo de alteração. Se a nota mudou ou o trecho
não é publicável, a operação é recusada.

## STU142

Dentro do Scriptorium, B abre Dictionarium. Tab alterna Citações,
Figuras, Tabelas, Fórmulas, Código, Textos, Objetos, Rodapés, Âncoras
e Glossário. A situação é textual, também em modo sem cor.
Enter insere apenas material disponível em arquivo salvo, quando o
painel tem um destino; para o ponto real de edição use a integração.
F1 explica os comandos de consulta e validação. Rodapés que exigem
seleção de trecho são preparados no editor, não pelo painel.

## API CLI, versão 1

```sh
studium -p can scriptorium dicionario "silva" --api 1 --tipo chaves --json
studium -p can scriptorium dicionario --api 1 --todos --limite 200 --json
studium -p can scriptorium dicionario usos cite:silva2024 --api 1 --json
cat Scriptorium/introducao.org | studium -p can scriptorium dicionario \
    valida Scriptorium/introducao.org --stdin --api 1 --json
printf '%s' 'Trecho publicável selecionado.' | studium -p can \
    scriptorium dicionario rodape ensaio observacao --api 1 --json
```

A resposta de consulta é objeto com `api` (inteiro 1), `completo`
(booleano), `total` (número de correspondências no catálogo consultado)
e `itens` (array). Cada item tem `id`, `tipo`, `titulo`, `arquivo`,
`insercao`, `chave`, `autor`, `ano`, `etiquetas`, `origem`,
`estado`, `inserivel`, `linha` e `obras`. Strings são UTF-8.
`--arquivo` fornece contexto para rodapés locais e evita sugerir
transclusão do próprio texto. `--tipo chaves` consulta apenas BibTeX.

Usos e validação devolvem `api`, `completo` e `itens`.
Cada localização contém `id`, `arquivo`, `linha`, `coluna`,
`estado` e `obras`. Linha e coluna em bytes UTF-8 começam em 1.
Validação informa pendências (inclusive avisos) e deixa ao cliente sua
apresentação. O buffer em stdin suplanta as definições salvas do mesmo
texto. `rodape` recebe por stdin um trecho escolhido pela pessoa e
retorna `api`, `insercao` e `definicao`; não é uma operação de escrita.
Versões de API incompatíveis são recusadas.

O catálogo é derivado de arquivos atuais a cada consulta explícita;
o cache de impressões digitais da Bibliotheca é reconstruível. A TUI
mantém sua fotografia em memória entre refreshes; draw não acessa o
disco. Não há banco de dados novo nem indexação de corpo de notas.
Limites de leitura, profundidade e 40 mil itens impedem crescimento
ilimitado; `completo=false` indica consulta parcial ou truncada.
O limite de stdin é 2 MB.

## Limites e verificação editorial

A busca consulta metadados, não o texto integral dos documentos.
O comando antigo de inserção aceita identificadores anteriores de figuras
e objetos quando não são ambíguos. A identidade de um arquivo de figura é seu caminho no projeto: renomear
o arquivo muda essa identidade; o identificador de referência bibliográfica
é a chave. As referências cruzadas ambíguas são bloqueadas no projeto,
mesmo quando poderiam ser distinguidas em obras disjuntas. A consulta
inversa localiza chamadas físicas nos arquivos, com a associação
a obras que os incluem; não é um grafo recursivo de expansão de todas
as transclusões. A validação é uma triagem sintática, não substitui
`scriptorium composicao audita --rigor`, que continua sendo a conferência
de publicação e das chamadas fixadas, dos objetos e da bibliografia.
Não há certificação científica ou normativa.
