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
O adaptador deve declarar a classe estática e todos os pacotes/macros que o
fragmento Pandoc exige. Configure explicitamente os comandos peculiares da
classe (por exemplo, `\instituicao{@@AFILIACOES@@}`). Recursos estão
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
