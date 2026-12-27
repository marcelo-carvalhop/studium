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
Praesentatio/relatorio-parcial-de-progresso.json   manifesto: destino, formato, perfil, estado, itens, publicações
Praesentatio/previas/relatorio-parcial-de-progresso/
    …                                              a prévia: o que sairia, inteiro, fora do histórico
Praesentatio/publicados/2027-04-05-relatorio-parcial-de-progresso/
    relatorio-parcial-de-progresso.md              (ou .tex, .pdf, .html)
    figuras/exp01-desvio.svg                       a cópia limpa de metadados; o original não muda
    referencias.bib                                só em LaTeX e PDF: as referências usadas
    manifesto.json                                 o que saiu, de onde, a limpeza, a aprovação e o SHA-256 de cada arquivo
Praesentatio/publicados/2027-04-05-avaliacao/
    envio/avaliacao.md                             a edição anônima: só o que está em envio/ se envia
    manifesto.json                                 nomeia a autoria e o projeto: fica com a pessoa
Praesentatio/Reunioes/2027-03-24-orientacao.org    uma reunião: pauta, decisões, compromissos (na Agenda)
Praesentatio/relatorios/2027-04-05-relatorio-mudancas.md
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
| Caminho da máquina (`/home/…`, `C:\…`, `~/…`, `file://`) no texto, ou no desenho de uma figura | crítico |
| Figura que executaria ou buscaria algo ao ser aberta: script, `onload`, `foreignObject`, entidade, `href` ou `url()` para fora | crítico |
| Item de um tipo que o perfil de destinatário não leva | crítico |
| Na edição anônima, um nome da autoria dentro de um arquivo que o Studium não limpa (um PDF) | crítico |
| Figura num formato que o Studium não lê (PDF, por exemplo) | decisão: `--aceitar-sem-limpeza` |
| Nota privada incluída ou mencionada; nota em especulação | crítico |
| `#+ANOMALIA:` não tratada; marca `FIXME`, `XXX`, `TODO:` | crítico |
| Gráfico ou tabela de experimento não executado | crítico |
| Figura, seção, hipótese, citação ou referência ausente; referência retirada | crítico |
| Hipótese em aberto, anomalia registrada no diário, resultado fora de experimento, citação não autorizada, e-mail, vínculo local, seção vazia | aviso |

Um endereço da web (`https://exemplo.org/home/…`) não é caminho da máquina. Críticos aparecem em vermelho e bloqueiam a promoção; uma decisão pendente bloqueia a publicação até a pessoa decidir; avisos não bloqueiam e vão para o manifesto da publicação. Os metadados de uma figura (texto do PNG, EXIF com ou sem GPS, XMP, IPTC, comentários, os atributos do Inkscape com nomes de arquivo, o que vem depois do fim da imagem) não são achados: saem da cópia publicada, e o manifesto diz o que saiu de cada figura.

## Prévia e publicação

Publicar tem dois passos. `praesentatio prepara` (ou `publica` sem `--confirmar`, ou `c` em revisão) escreve em `Praesentatio/previas/<pacote>/` tudo o que sairia, com um manifesto das fontes e da impressão digital de cada uma. A pessoa abre e confere. `praesentatio publica --confirmar` (com a prévia pronta, `c` põe esse comando na linha de comando, e Enter o executa) publica os bytes dessa prévia, depois de conferir que a prévia não mudou, que nenhuma fonte mudou e que o que o pacote daria agora é o que foi aprovado. Qualquer diferença pede uma prévia nova. O manifesto da publicação guarda a aprovação: quando a prévia foi feita, a impressão digital do manifesto dela e quem aprovou.

## Edição anônima

`--anonimo` (no `prepara`, no `publica`, ou no pacote, com `praesentatio novo --anonimo` ou o perfil de avaliação anônima) faz a edição para avaliação cega: sem autoria no cabeçalho nem nos campos do PDF, figuras com nomes neutros (`figuras/figura-1.png`), tudo dentro de `envio/`. A prévia lista, arquivo e linha, o que ainda pode identificar: nomes da autoria e da orientação, instituição, e-mails, ORCID, agradecimentos, autocitações. `praesentatio audita --anonimo` mostra a mesma lista. Nenhum anonimato é absoluto: o texto e o assunto ainda podem dizer quem escreveu.

## Publicações congeladas

`praesentatio verifica [pacote]` confere cada publicação com o seu manifesto, arquivo por arquivo, e diz o que mudou, o que falta e o que sobra (código de saída 1). `praesentatio compara <pacote> [uma] [outra]` compara duas edições: itens que entraram e saíram, arquivos que mudaram e a diferença do texto. Uma edição nova nunca substitui a anterior. Permissão somente de leitura ajuda, mas não é proteção criptográfica.

## Perfis de destinatário

Um perfil diz para quem é o pacote: orientação, banca, coautoria, relatório técnico, avaliação anônima, instituição, ou um da pessoa em `~/Studium/Templates/Destinatarios/<id>.json`. Ele dá o destino, o formato, a pauta e a anonimidade que não forem escolhidos, oferece só os seus tipos de item e torna crítico um item de outro tipo. O detalhe resumido leva de cada texto os títulos e o primeiro parágrafo. O perfil nunca acrescenta um item: a escolha continua item por item. `praesentatio perfil <pacote> <perfil>` muda o perfil; as publicações anteriores ficam como foram feitas.

Um perfil é conferido pela sua forma antes de ser usado: só as chaves `id`, `nome`, `destino`, `formato`, `pauta`, `tipos`, `detalhe`, `anonimo` e `nota`; um destino, um formato e tipos de item que existam; `detalhe` completo ou resumido; `anonimo` verdadeiro ou falso. Um arquivo seu que não passa não é usado, e o embutido de mesmo nome não o substitui em silêncio: `praesentatio destinatarios` mostra o arquivo e o primeiro problema, `praesentatio perfil` recusa dizendo os dois, e `studium diagnostico` os aponta.

## Reuniões de orientação

`praesentatio reuniao nova` cria a reunião em `Praesentatio/Reunioes/`, com pauta, participantes, materiais, decisões, questões abertas, feedback, compromissos e uma seção de notas privadas (`:privado:`). A Agenda lê a reunião e os compromissos onde estão escritos: `praesentatio reuniao compromisso` acrescenta um, com prazo, e `agenda adia` muda o prazo nessa mesma linha; nada é copiado. `praesentatio reuniao ata` publica a ata, ou só as partes escolhidas (`--so pauta`); o que está sob `:privado:` nunca sai.

## Pareceres

Um parecer de orientador ou revisor sobre uma publicação entra por `praesentatio parecer importa <publicação> <arquivo.csv>` (colunas `linha`, `trecho`, `comentario` e, se houver, `categoria` e `autor`) ou um a um, com `praesentatio parecer novo`. Cada comentário guarda o trecho; `praesentatio pareceres <publicação> --contra <outra>` procura cada trecho na edição seguinte e diz se está no lugar, se mudou de linha ou se ficou deslocado, à espera de `praesentatio parecer reancora`. As respostas escolhidas saem por `praesentatio parecer exporta`, sem as notas internas. O projeto não é aberto a ninguém: o parecer chega num arquivo.

## Relatório de mudanças

`praesentatio mudancas <pacote>` diz o que mudou desde a última publicação, ou desde `--desde`: itens que entraram e saíram, fontes que mudaram, a diferença do texto, as execuções dos experimentos do pacote (falhas incluídas), os marcos concluídos, o estado dos textos e as notas do pacote que mudaram. Só do que o pacote leva: nada do projeto que ele não inclui. São fatos das versões, das execuções e da agenda; nenhum é julgado. `--grava` escreve o relatório em `Praesentatio/relatorios/`, com uma seção de contexto para a pessoa escrever, e `--inclui` escolhe as partes.

## Estados

`privado` → `revisão` (auditoria sem críticos) → `publicado` (auditoria sem críticos, prévia aprovada, publicação congelada). `c` faz cada passo: de privado, promove a revisão; em revisão, prepara a prévia; com a prévia pronta, põe na linha de comando a publicação dela, que Enter confirma. Publicar de novo, em outro formato, cria outra pasta (`…-2`); nada publicado é reescrito. `praesentatio reabre` devolve o pacote a privado para uma nova edição.

Formatos: Markdown; LaTeX relatório (`article`); Beamer, em que cada título abre um quadro; HTML de arquivo único. PDF compila o LaTeX com `latexmk` ou `pdflatex`, sem `--shell-escape`; figuras SVG passam por `rsvg-convert`.

## Citações e estilo CSL

Quando o estilo da norma do projeto está instalado na Bibliotheca (STU116, `Bibliotheca/Estilos/<estilo>.csl`) e o Pandoc está no sistema, citações e lista de referências saem por esse estilo: uma execução do `pandoc --citeproc` por pacote escreve cada citação na ordem do texto e a lista inteira, e o Studium põe o resultado no formato da publicação (ênfase, versalete, sobrescrito e links em Markdown, LaTeX e HTML). O resultado fica guardado enquanto bibliografia, estilo e citações não mudam.

Sem o estilo, ou sem o Pandoc, a forma interna continua: autor-data como a ABNT (`(LAMPORT, 1978)`) ou numerada. Quem diz qual é o próprio estilo, quando está instalado em `Bibliotheca/Estilos/` (`<category citation-format="numeric"/>`), também sem o Pandoc; sem o arquivo, a forma é numerada para IEEE, Vancouver, SBC e ACM. A ficha de STU175 diz qual das duas vale e, na interna, o que falta para o estilo: `ABNT, forma interna: STU116 instala o estilo CSL`.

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
studium -p tcc praesentatio prepara relatorio --formato pdf     # a prévia, em Praesentatio/previas
studium -p tcc praesentatio publica relatorio --formato pdf --confirmar
studium -p tcc praesentatio prepara avaliacao --anonimo         # e a lista de possíveis identificadores
studium -p tcc praesentatio verifica
studium -p tcc praesentatio compara relatorio
studium -p tcc praesentatio mudancas relatorio --grava
studium -p tcc praesentatio novo "Para a banca" --perfil banca
studium -p tcc praesentatio reuniao nova "Orientação" --data 24/03/2027 --hora 14:00 --participantes "Ana; Heitor"
studium -p tcc praesentatio reuniao compromisso 2027-03-24-orientacao Repetir a medição --prazo 02/04/2027
studium -p tcc praesentatio reuniao ata 2027-03-24-orientacao
studium -p tcc praesentatio parecer importa Praesentatio/publicados/2027-04-05-relatorio parecer.csv --autor "Revisora"
studium -p tcc praesentatio reabre relatorio
studium praesentatio modelos
studium praesentatio modelo novo "Defesa de mestrado" --instituicao UFSC --formato beamer
studium -p tcc praesentatio modelo novo "Como a qualificação" --de qualificacao   # das seções de um pacote
studium -p tcc praesentatio novo "Defesa" --modelo defesa-de-mestrado --data 30/06/2027
```
