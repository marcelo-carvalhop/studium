# Praesentatio — comunicação científica

A Praesentatio monta o que sai do projeto para outra pessoa ler: o relatório de progresso para a orientação, o material de uma reunião, um relatório técnico, um portfólio. Nada sai por pasta. Sai o que a pauta escreve e o que ela inclui item por item, depois de uma auditoria que bloqueia vazamentos.

## Painéis

| Código | Painel | O que faz |
|---|---|---|
| STU170 | Pacotes | Ficha com os pacotes por estado, a próxima entrega e as publicações; tabela com destino, formato, prazo, estado e auditoria. Enter ou `s` abre a composição; `p` a prévia; `c` promove; `e` edita a pauta; `d` remove (Enter confirma); `n` cria. |
| STU171 | Novo pacote | Título, destinatário (orientador, reunião, relatório, portfólio), formato (Markdown, LaTeX relatório, Beamer, HTML estático), data prevista, que entra na agenda, e modelo de pauta. Um projeto de uma instituição que tem modelo próprio começa por ele. |
| STU172 | Composição | Três zonas, alternadas com Tab: os itens do pacote (`d` retira), a auditoria (Enter abre o local; `e` edita) e os itens disponíveis (Enter ou `i` inclui). `p` mostra a prévia, `c` promove, F4 edita a pauta. |
| STU175 | Prévia | O texto final, limpo, como sairá publicado, em até 92 colunas: títulos numerados, figuras e tabelas pelo número e pela legenda, referências com recuo. A ficha diz como as citações sairão. `c` promove. |

`=172` e `=175` abrem o pacote alterado por último.

## Arquivos

```text
Praesentatio/relatorio-parcial-de-progresso.org    pauta: o texto e a ordem, escritos pela pessoa
Praesentatio/relatorio-parcial-de-progresso.json   manifesto: destino, formato, estado, itens, publicações
Praesentatio/publicados/2027-04-05-relatorio-parcial-de-progresso/
    relatorio-parcial-de-progresso.md              (ou .tex, .pdf, .html)
    figuras/exp01-desvio.svg
    referencias.bib                                só em LaTeX e PDF: as referências usadas
    manifesto.json                                 o que saiu, de onde, e o SHA-256 de cada arquivo
```

A pauta é Org. Seções conforme o destinatário (para a orientação: destinatário e finalidade, período, objetivos e progresso, resultados selecionados, limitações, próximas atividades, referências). O título marcado com `:praesentatio:` traz o prazo, e por isso a agenda mostra o pacote e o move; publicar o conclui. Subárvores `:noexport:`, comentários `# `, blocos `#+BEGIN_COMMENT` e `#+BEGIN_STUDIUM_PRIVATE`, gavetas de propriedades e vínculos para notas nunca são publicados.

```org
* Resultados selecionados
#+INCLUIR: Investigatio/experimentos/exp01/desvio.svg
#+INCLUIR: Investigatio/experimentos/exp01/estatisticas.csv
```

Cada item incluído ganha uma linha `#+INCLUIR:` na seção que nomeia o seu tipo; a posição é da pessoa. Um item sem linha na pauta vai para o fim, e a auditoria avisa.

## Itens

| Item | Forma | Exemplo |
|---|---|---|
| Objetivo ou hipótese | `O01`, `H01` | o enunciado, a situação e os experimentos que a testam |
| Gráfico | caminho de `.svg`, `.png`, `.jpg`, `.pdf` | `exp01/desvio.svg` |
| Tabela | caminho de `.csv` | `Investigatio/experimentos/exp01/estatisticas.csv` (números com vírgula, quatro casas) |
| Trecho | texto ou seção do Scriptorium | `Scriptorium/metodo.org`, `Scriptorium/metodo.org::Medição` |
| Referência | `@chave` | `@lamport1978time` |
| Nota | caminho em `Notae/` | aceita, e auditada: notas são privadas |

Resultados vêm de experimentos executados. Pastas, arquivos fora do projeto e outros pacotes são recusados.

## Auditoria

| Achado | Nível |
|---|---|
| Caminho da máquina (`/home/…`, `C:\…`, `~/…`, `file://`) no texto ou nos metadados de uma figura | crítico |
| Nota privada incluída ou mencionada; nota em especulação | crítico |
| `#+ANOMALIA:` não tratada; marca `FIXME`, `XXX`, `TODO:` | crítico |
| Gráfico ou tabela de experimento não executado | crítico |
| Figura, seção, hipótese, citação ou referência ausente; referência retirada | crítico |
| Hipótese em aberto, anomalia registrada no diário, resultado fora de experimento, citação não autorizada, e-mail, vínculo local, seção vazia | aviso |

Um endereço da web (`https://exemplo.org/home/…`) não é caminho da máquina. Críticos aparecem em vermelho e bloqueiam a promoção; avisos não bloqueiam e vão para o manifesto da publicação.

## Estados

`privado` → `revisão` (auditoria sem críticos) → `publicado` (auditoria sem críticos, publicação congelada). `c` faz cada passo. Publicar de novo, em outro formato, cria outra pasta (`…-2`); nada publicado é reescrito. `praesentatio reabre` devolve o pacote a privado para uma nova edição.

Formatos: Markdown; LaTeX relatório (`article`); Beamer, em que cada título abre um quadro; HTML de arquivo único. PDF compila o LaTeX com `latexmk` ou `pdflatex`, sem `--shell-escape`; figuras SVG passam por `rsvg-convert`.

## Citações e estilo CSL

Quando o estilo da norma do projeto está instalado na Bibliotheca (STU116, `Bibliotheca/Estilos/<estilo>.csl`) e o Pandoc está no sistema, citações e lista de referências saem por esse estilo: uma execução do `pandoc --citeproc` por pacote escreve cada citação na ordem do texto e a lista inteira, e o Studium põe o resultado no formato da publicação (ênfase, versalete, sobrescrito e links em Markdown, LaTeX e HTML). O resultado fica guardado enquanto bibliografia, estilo e citações não mudam.

Sem o estilo, ou sem o Pandoc, a forma interna continua: autor-data como a ABNT (`(LAMPORT, 1978)`) ou numerada quando a norma é IEEE, Vancouver, SBC ou ACM. A ficha de STU175 diz qual das duas vale e, na interna, o que falta para o estilo: `ABNT, forma interna: STU116 instala o estilo CSL`.

## Modelos de pauta

Um modelo é uma pauta pronta para uma instituição ou uma ocasião: as seções que o regulamento pede, na ordem dele. Os embutidos são genéricos (defesa perante banca, exame de qualificação, comunicação em congresso); os da pessoa ficam em `~/Studium/Templates/Praesentatio/<nome>.org` e substituem um embutido de mesmo nome.

```org
#+TITLE: {{titulo}}
#+STUDIUM_MODELO: Defesa de mestrado
#+STUDIUM_INSTITUICAO: UFSC
#+STUDIUM_DESTINO: relatorio
#+STUDIUM_SAIDA: slides-beamer

* Apresentação
{{autor}}. {{programa}}, {{instituicao}}. Orientação: {{orientacao}}.

* Problema e justificativa
```

O cabeçalho descreve o modelo e não passa para a pauta; o corpo passa, com `{{titulo}}`, `{{autor}}`, `{{data}}`, `{{projeto}}`, `{{instituicao}}`, `{{programa}}`, `{{orientacao}}` e `{{coorientacao}}` preenchidos pela ficha do projeto. A pauta ganha a lista de revisão de divulgação quando o modelo não traz uma. O modelo também sugere destinatário e formato; o que se escolhe no formulário, ou nas opções do comando, prevalece.

## Comandos

```sh
studium -p tcc praesentatio novo "Relatório parcial de progresso" --destino orientador --data 05/04/2027
studium -p tcc praesentatio inclui relatorio H01
studium -p tcc praesentatio inclui relatorio exp01/desvio.svg --legenda "Desvio por intervalo de ressincronização"
studium -p tcc praesentatio inclui relatorio                 # sem item: o que ainda pode ser incluído
studium -p tcc praesentatio audita relatorio                 # código de saída 1 com críticos
studium -p tcc praesentatio promove relatorio
studium -p tcc praesentatio publica relatorio --formato pdf
studium -p tcc praesentatio reabre relatorio
studium praesentatio modelos
studium praesentatio modelo novo "Defesa de mestrado" --instituicao UFSC --formato beamer
studium -p tcc praesentatio modelo novo "Como a qualificação" --de qualificacao   # das seções de um pacote
studium -p tcc praesentatio novo "Defesa" --modelo defesa-de-mestrado --data 30/06/2027
```
