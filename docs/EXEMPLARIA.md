# Exemplaria — modelos de publicação

Exemplaria é o catálogo local de modelos LaTeX do Scriptorium. Não é uma
biblioteca remota de templates, nem um certificador de normas editoriais.
Compositio determina a estrutura; Notae e Bibliotheca continuam fontes de
elementos e evidências, não textos diretamente chamáveis na composição.
A norma bibliográfica CSL continua separada da diagramação. Cada obra pode
vincular uma variante específica de um modelo.

## Começar

```sh
studium scriptorium exemplaria instala generico
studium scriptorium exemplaria instala artigo
studium scriptorium exemplaria instala academico
studium scriptorium exemplaria lista
studium scriptorium exemplaria confere artigo/1/padrao
studium -p can scriptorium composicao ficha --obra manuscrito --exemplar artigo/1/padrao
studium -p can scriptorium exemplaria exporta artigo/1/padrao --obra manuscrito \
    --formato tex --pacote artigo-rev1 --autorizar-modelo
```

Os três exemplos originais são livres (GPL-3.0-or-later): artigo
genérico, artigo em duas colunas e trabalho com capítulos (classe report).
Não são modelos oficiais da ABNT, IEEE, ACM ou de uma instituição.
O pacote de fontes é criado em `Scriptorium/Exportacoes/artigo-rev1/`.
O destino deve ser novo; escolha outro nome para uma revisão. A edição
anterior permanece intacta. No Compositio (STU143), **Y** abre STU185;
F2 instala um exemplo, I prepara a importação, c confere e Enter associa
uma revisão à obra. A ficha editorial e o formulário de exportação também
aceitam o identificador. F1 apresenta as operações e o destino.

```sh
studium -p can scriptorium composicao previa --obra manuscrito --autorizar-modelo --abrir
studium -p can scriptorium exportar-manuscrito --obra manuscrito --formato pdf \
    --pacote artigo-rev2 --autorizar-modelo
studium -p can scriptorium edicao congela submissao01 --obra manuscrito \
    --formato tex --autorizar-modelo
studium -p can scriptorium edicao confere submissao01 --obra manuscrito
```

A autorização vale só para a operação corrente: selecionar um modelo
não concede permissão persistente para executar TeX. A prévia não altera
o pacote exportado. Para retirar a associação, use
`scriptorium composicao ficha --obra manuscrito --exemplar ""`;
para usar o conversor padrão em uma única saída LaTeX/PDF, passe
`--exemplar ""` ao comando de exportação. Org, TXT, HTML, ODT e DOCX
conservam seu fluxo anterior. Modelos Word/OpenDocument não são TeX.

## Importar um template fornecido pelo pesquisador

Obtenha o arquivo oficial e verifique sua licença. Não há download
automático, nem autorização implícita de redistribuição. Informe a origem
real, mesmo quando o material é destinado apenas ao uso local.

```sh
studium scriptorium exemplaria importa revista/2026 ~/Downloads/modelo.zip \
    --nome "Modelo da revista" --principal main.tex --motor pdflatex \
    --tipo artigo --idioma pt-BR --licenca "Licença informada" \
    --origem "Endereço ou instituição de origem"
studium scriptorium exemplaria inspeciona revista/2026 --json
```

Aceita também um único .tex ou um diretório. Se há vários .tex,
`--principal` é obrigatório. Limites: 512 entradas, até oito níveis de
diretórios, 32 MiB por recurso, 128 MiB no conjunto. Nomes internos são
restritos a letras ASCII, números, ponto, hífen, sublinhado e espaço.
Recusa links simbólicos, arquivos especiais, caminhos absolutos, travessia,
arquivos ZIP criptografados e duplicados. ZIP usa Python 3 e prlimit, sem
executar conteúdo do arquivo. Arquivos importados são cópias; a alteração
subsequente da origem externa não altera a variante instalada.

O catálogo guarda `Templates/Exemplaria/<id>/<versao>/originais/`,
`manifesto.json` e `adaptadores/<revisao>/`. Não substitua os originais:
importe nova versão. A inspeção lexical registra classe, opções,
pacotes, comandos bibliográficos e referências a recursos. Não executa
macros; linhas muito longas, texto após o limite de inspeção e construções dinâmicas podem escapar à análise.
O comando confere verifica checksums, classe/pacotes estáticos detectados
(kpsewhich), motor e disponibilidade de isolamento. Dependências externas
não são instaladas automaticamente.

## Adaptar sem modificar o original

Copie o arquivo principal para fora dos originais e edite essa cópia no
Emacs ou Vim. Preserve a classe e as exigências do periódico. Retire o
conteúdo de demonstração e coloque marcadores precisos no template:

```tex
\documentclass{article}
\title{@@TITULO@@}
\author{@@AUTORES@@}
\begin{document}
\maketitle
@@AFILIACOES@@
\begin{abstract}
@@RESUMO@@
\end{abstract}
@@PALAVRAS_CHAVE@@
@@CORPO@@
\end{document}
```

Título, autores e corpo são obrigatórios; todo marcador ocorre uma só vez
fora de comentários. Os campos mapeados são texto escapado, não código TeX
arbitrário. Se resumo, afiliações ou palavras-chave não tiverem marcador,
continuam no corpo compilado. Se contiverem citações, mantenha-os no corpo.
O adaptador deve declarar a classe estática. Configure explicitamente os
comandos peculiares da classe (por exemplo, `\instituicao{@@AFILIACOES@@}`).
O que o corpo convertido pelo Pandoc usa e o modelo não conhece entra no
`manuscrito.tex` exportado como definições mínimas, logo antes de
`\begin{document}`: `\hypertarget`, `\href`, `\url`, `\tightlist`, listas
de conferência (amssymb), tabelas (longtable, booktabs, array, calc),
figuras (graphicx), notas tachadas (soul), comandos do natbib e o ambiente
`CSLReferences`. Cada definição vale só quando o modelo, ou um pacote que
ele carrega, não define o nome; nada do modelo é substituído, e os
originais não mudam. O bloco é comentado no próprio .tex exportado. Recursos estão
disponíveis em `modelo/`, também no TEXINPUTS/BIBINPUTS da compilação.
Caminhos em includegraphics devem ser adaptados de modo explícito.

Opcionalmente, `@@ANEXOS@@` recebe a sequência final de chamadas
classificadas como apêndice ou anexo e suas subárvores. Não reorganiza uma
obra que tenha outros elementos depois dessa sequência. Sem o marcador,
essas chamadas permanecem no corpo. O adaptador pode usar `\appendix`
se apropriado. As capas e listas definidas no Compositio permanecem no
corpo; confira se não duplicam comandos do template.

Bibliografia:
- `--bibliografia csl` usa citeproc e o CSL da obra (ou o padrão do Pandoc
  preservado no pacote). Quando a obra contém o elemento Referências, ele
  determina a posição; não combine com um marcador BIBLIOGRAFIA. Sem esse
  elemento, `@@BIBLIOGRAFIA@@` opcional recebe o bloco CSL reconhecido.
- `--bibliografia biblatex` exige que o adaptador configure biblatex e
  referencias.bib, acrescente `@@BIBLIOGRAFIA@@` e use Biber. Remova a
  norma CSL e o elemento Referências da obra para evitar dupla formatação.
- `--bibliografia bibtex` serve aos modelos de periódico que trazem o seu
  `.bst` (IEEEtran, elsarticle, abntex2 e semelhantes). O Pandoc escreve as
  citações com os comandos do natbib (`\citep`, `\citet`); sem natbib no
  modelo, elas caem em `\cite`. O adaptador declara `\bibliographystyle{...}`
  com o estilo do periódico e põe `@@BIBLIOGRAFIA@@` onde a lista deve sair;
  ali entra `\bibliography{referencias}`. A compilação roda BibTeX entre as
  passagens, com `BSTINPUTS` apontando também para `modelo/`. Como no
  BibLaTeX, retire a norma CSL e o elemento Referências da obra.

```sh
studium scriptorium exemplaria adapta revista/2026/revisao1 ~/adaptado.tex \
    --licenca "Licença da adaptação" --origem "Adaptação própria" \
    --bibliografia csl --divisao section
# Conferir mapa, classe e SHA-256 do PLANO devolvido; depois repetir:
studium scriptorium exemplaria adapta revista/2026/revisao1 ~/adaptado.tex \
    --licenca "Licença da adaptação" --origem "Adaptação própria" \
    --bibliografia csl --divisao section --confirmar --sha256 HASH_DO_PLANO
```

Escolha `section`, `chapter` ou `part` para a divisão de nível superior.
O SHA-256 do plano inclui a cópia, mapeamento, opções, revisão, licença e
proveniência. Uma alteração invalida a confirmação anterior. O registro
não executa TeX nem altera os textos. Para corrigir o adaptador, crie
`revisao2`.

## Prova sintética e situação

`scriptorium exemplaria confere <id/versao/adaptador>` confere originais,
selo dos metadados, mapa, dependências (por `kpsewhich`), ferramentas e
os conflitos que se conhecem pelo próprio adaptador. Com `--compilar`, compila
também um documento sintético em isolamento, sem ler projeto nenhum: título,
autoria, afiliação, resumo, palavras-chave, seções, lista, nota de rodapé,
endereço, fórmula, uma citação com a sua referência, uma tabela (exceto em
modelos de duas colunas) e um anexo, se o adaptador o mapeia. O resultado
fica em `Templates/Exemplaria/<id>/<versao>/validacoes/<adaptador>.json`,
com os hashes do adaptador e do modelo que provou, o motor, o modo
bibliográfico e a data, e aparece como situação em `lista` e em STU185:

| Situação | Quer dizer |
|---|---|
| `não conferido` | nunca provado, ou o registro é de outro adaptador ou modelo |
| `compatível dd/mm/aaaa` | o documento sintético inteiro compilou |
| `parcial dd/mm/aaaa` | compilou sem tabela: o modelo usa duas colunas |
| `falhou dd/mm/aaaa` | não compilou; `confere` mostra a causa provável |
| `sem adaptador`, `ilegível` | falta adaptador, ou o manifesto não se lê |

Em STU185, `p` na linha faz a prova; `c` confere sem compilar. Uma prova
que compila não certifica a norma do periódico: é a garantia de que o
adaptador recebe o que a composição escreve.

## Conflitos com a composição

Antes de escrever o pacote, a exportação diz o que o modelo e a composição
gerariam os dois, ou não podem combinar, e isso fica nos avisos do pacote:
sumário, listas de figuras e de tabelas e índice presentes no adaptador e
na obra; página de título do modelo (`\maketitle`, `titlepage`) com capa
ou folha de rosto da composição; resumo ou palavras-chave próprios do
modelo sem o marcador; comandos bibliográficos do modelo no modo CSL;
`--divisao chapter` em classe sem `\chapter` (article, IEEEtran,
elsarticle, llncs, revtex, acmart); tabela do corpo em modelo de duas
colunas, onde `longtable` não funciona. No PDF, uma compilação recusada
diz a causa provável antes do trecho do log: arquivo ausente, comando ou
ambiente que o modelo não define, definição repetida, opção conflitante,
tabela em duas colunas, BibTeX sem estilo. O log inteiro fica em
`.studium/exemplaria-falhas/`.

## Perfil editorial e regras

O modelo governa a diagramação; o perfil editorial da obra (Templates/Perfis,
`scriptorium perfil confere`) continua valendo pelas suas regras: com um
exemplar e um perfil na ficha da obra, a exportação conta as regras
automáticas do perfil (seções, palavras, palavras-chave, referências,
figuras, tabelas, metadados, anonimato) e diz cada violação nos avisos do
pacote. O CSL do perfil continua independente do modelo.

## Origem, licença e versão seladas

O manifesto de cada versão importada guarda `metadados_sha256`, o hash do
próprio manifesto: nome, tipo, idioma, motor, licença, origem, arquivo
principal, inspeção e os hashes dos originais. Trocar a licença ou a origem
à mão invalida o modelo, como trocar um arquivo dos originais; importe outra
versão. Manifestos gravados antes do selo continuam legíveis, e `confere`
diz `sem selo`. Os adaptadores já tinham o seu selo, `plano_sha256`.

## Compilação e auditoria

Dependências opcionais: Pandoc com citeproc, texlive-latex-extra, lmodern,
Bubblewrap, util-linux (prlimit); conforme o modelo, texlive-xetex,
texlive-luatex, biber e pacotes da classe. O PDF de Exemplaria nunca tem
fallback não isolado. O motor recebe apenas uma cópia mínima do pacote
em tmpfs de 512 MiB, sem acesso à pasta pessoal, rede, chaves ou árvore
de pesquisa, sem shell-escape, com limites de tempo, CPU, memória, tamanho
de arquivo e descritores. Usa três passagens TeX e, quando necessário,
Biber/makeindex. O modelo não é executado para exportar fontes .tex.
Um erro ou PDF inválido não substitui o destino. O log de compilação
bem-sucedida integra o pacote; erros retornam diagnóstico resumido e, quando possível, log privado em .studium/exemplaria-falhas.

O pacote inclui manuscrito.tex, fonte Org compilada, bibliografia restrita,
CSL quando aplicável, imagens retidas, modelo original, adaptação,
instruções de compilação, manifesto e SHA256SUMS; PDF e log, se solicitados.
Conferir em seu diretório com `sha256sum -c SHA256SUMS`. Os hashes detectam
alterações, mas não são assinaturas de autenticidade. Para retenção
editorial integrada à auditoria, use a edição congelada (STU184).

Limites: SVG de figura do manuscrito requer conversão prévia para PNG;
não se promete adaptação universal, reordenação arbitrária, compilação de
classes proprietárias ou compatibilidade com toda macro LaTeX. Modelos
de duas colunas podem exigir tratamento explícito de tabelas longas.
A saída requer revisão humana conforme as instruções de submissão;
um PDF compilado não é certificação da norma.

## Contribuição comunitária

Distribua ZIP/diretório **somente** quando a licença permitir, contendo
um arquivo exemplaria.json no nível de raiz, recursos e licença:

```json
{
  "schema": 1,
  "id": "revista",
  "versao": "2026",
  "nome": "Modelo de demonstração",
  "tipo": "artigo",
  "idioma": "pt-BR",
  "motor": "pdflatex",
  "principal": "main.tex",
  "licenca": "GPL-3.0-or-later",
  "origem": "Projeto e revisão de origem"
}
```

Use `scriptorium exemplaria importa revista/2026 arquivo.zip --manifesto`.
Quando presente, a lista arquivos do manifesto é conferida contra todos
os recursos exceto o próprio exemplaria.json: entradas ordenadas com
arquivo, bytes e sha256. Sem essa lista, o Studium calcula o inventário
local (não verifica autoria externa). Uma adaptação distribuída permanece
um .tex de origem e exige o registro explícito de revisão com seu plano.
Nunca é executada automaticamente. Inclua exemplos testáveis, requisitos
do motor e notas sobre opções, permissões e limitações.

## Homologação

```sh
ctest --test-dir build --output-on-failure
NO_COLOR=1 ctest --test-dir build -R '^(panels|design)$' --output-on-failure
STUDIUM_REQUIRE_EXEMPLARIA_PDF=1 build/tests/test_exemplaria exemplaria_pdf_isolado
```

O último teste exige PDF real no sandbox. Não publique a versão como
homologada sem executá-lo também em Linux Mint. A recusa segura quando
Bubblewrap está indisponível não equivale à homologação da compilação.

## Rastreabilidade dos requisitos

Situação de cada requisito da Exemplaria nesta versão, com o lugar onde se
cumpre e o teste que o confere (`tests/test_exemplaria.cpp`, salvo
indicação).

| Requisito | Prioridade | Situação | Onde | Teste |
|---|---|---|---|---|
| EXM-001 biblioteca editorial local | P0 | atendido | `Templates/Exemplaria`, `lista`, STU185 | `exemplaria_catalogo_e_adaptador` |
| EXM-002 conteúdo, estrutura, modelo e estilo separados | P0 | atendido | textos (Scriptorium), composição (STU143), adaptador, CSL, BibLaTeX ou BibTeX | `exemplaria_fontes_e_edicao` |
| EXM-003 importar arquivos e pacotes LaTeX | P1 | atendido | `importa`: .tex, diretório ou ZIP, com limites | `exemplaria_importacao_recusa_links_e_zip` |
| EXM-004 classes, estilos e dependências | P1 | atendido, por leitura lexical | `inspeciona`; `confere` procura cada arquivo com `kpsewhich` | `exemplaria_catalogo_e_adaptador` |
| EXM-005 adaptadores editoriais | P1 | atendido | `adapta`, com plano e SHA-256 conferidos | `exemplaria_catalogo_e_adaptador` |
| EXM-006 mapeamento manual de campos | P1 | atendido por marcadores | `@@CAMPO@@` na cópia adaptada; não há tela de mapeamento | `exemplaria_catalogo_e_adaptador` |
| EXM-007 documentos sintéticos de validação | P1 | atendido | `confere --compilar`; `p` em STU185 | `exemplaria_validacao_sintetica_e_estado` |
| EXM-008 conflitos entre modelo e Compositio | P0 | atendido para os casos da seção "Conflitos" | avisos da exportação, `confere`, causa provável da recusa | `exemplaria_conflitos_com_a_composicao`, `exemplaria_pdf_isolado` |
| EXM-009 compilação isolada | P0 | atendido | Bubblewrap obrigatório, sem alternativa; Pandoc isolado ou com `--sandbox` | `exemplaria_pdf_isolado` |
| EXM-010 origem, licença e versão preservadas | P0 | atendido | manifesto com hashes e `metadados_sha256` | `exemplaria_metadados_selados` |
| EXM-011 estados de compatibilidade | P1 | atendido | situação em `lista` e STU185 | `exemplaria_validacao_sintetica_e_estado` |
| EXM-012 mecanismos bibliográficos do LaTeX | P1 | atendido: CSL, BibLaTeX com Biber, BibTeX com natbib | `--bibliografia` | `exemplaria_csl_biblatex_e_anexos`, `exemplaria_bibtex_natbib` |
| EXM-013 projetos LaTeX completos e editáveis | P1 | atendido | pacote com `manuscrito.tex`, fontes, modelo, instruções e `SHA256SUMS` | `exemplaria_fontes_e_edicao` |
| EXM-014 modelos de referência DOCX e ODT | P2 | parcial | o Scriptorium aceita `--modelo` ODT ou DOCX na exportação, fora do catálogo: sem versão, licença nem selo | — |
| EXM-015 versões fixadas nas edições | P1 | atendido | `edicao congela --exemplar` guarda modelo, adaptador e hashes (STU184) | `exemplaria_fontes_e_edicao` |
| EXM-016 catálogo comunitário de adaptadores | P2 | parcial | `exemplaria.json` (esquema 1) e `importa --manifesto` descrevem e conferem um modelo; o pacote não traz adaptadores e não há índice de catálogos | `exemplaria_manifesto_comunitario` |
| EXM-017 perfis editoriais e regras de validação | P1 | atendido pelos Perfis | perfil com regras na ficha da obra, contado na exportação com modelo | `exemplaria_conflitos_com_a_composicao` |
