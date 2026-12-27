# Mudanças

## 1.5.0 — Firmitas

Consolidação: o que a 1.4 acrescentou fica mais firme por dentro, sem mudar
comandos, teclas, telas nem formatos; e a organização do texto na Compositio
fica mais simples, sem mudar o formato das obras nem dos textos.

- Compositio: um texto novo entra na obra que o formulário mostra (STU141): a
  principal, ou, vindo de STU143 (`n`), logo depois da chamada escolhida; nenhuma
  o deixa fora, como antes. STU140 diz onde cada texto está na obra (`2.1`, ou
  `fora`), lista os textos na ordem dela e põe um texto na obra com `i`; `M` abre
  a composição nele. Uma obra vazia abre nos textos disponíveis.
- Compositio: um grupo recebe o seu texto de introdução, que vem antes das
  seções (F4 no grupo, `scriptorium composicao introducao`), com a mesma chamada,
  o mesmo nível e as mesmas seções; `scriptorium composicao esqueleto` põe na
  obra o que o tipo dela pede para começar (NBR 14724, NBR 6022); a coluna Papel
  diz o que cada nível é na obra (capítulo, seção, subseção); `h` mostra o
  sumário, com os títulos de dentro de cada texto; a ajuda da STU143 agrupa as
  teclas pelo que se faz.
- Compositio no shell: `scriptorium nova --obra --depois`, e uma palavra para
  cada ação de `scriptorium compoe` (`scriptorium composicao inclui`, `exclui`,
  `sobe`, `desce`, `rebaixa`, `promove`, `move`), que diz onde a chamada ficou.
- Andamento dos comandos lentos (UI-CMD-011): o passo e, quando o comando conta,
  quantos de quantos, na linha de mensagem, no estado, em STU010 com medidor e,
  num terminal, na saída de erros do shell. Backup, conferência e restauração,
  importação de arquivo da Bibliotheca e ajuste da Memoria contam; exportações
  nomeiam o passo. STU010 cancela todo comando que para sem deixar nada pela
  metade, o backup inclusive.
- Estados vazios (UI-TXT-004): toda tabela diz o fato e o próximo passo, e um
  teste impede o texto padrão do componente.
- Bibliotheca dividida sem mudar comandos nem formatos: importações, exportações
  e auditoria em arquivos próprios.
- Uma tela que falha ao se desenhar, uma tecla, a linha de comando ou uma linha
  de execução não encerram mais a interface: o erro fica à vista, F3 volta; o
  histórico que não pôde ser lido aparece como `versões ilegíveis`.
- Perfis de formatação e de destinatário com forma estrita: o arquivo da pessoa
  que não pode ser usado é dito (listagens, o comando que o pede, o
  diagnóstico) e nunca é trocado em silêncio pelo embutido de mesmo nome; o
  papel, as medidas e as regras são conferidos. A numeração das citações da
  Praesentatio vem do próprio estilo CSL instalado.
- `indice reconstroi` roda em segundo plano e relata o índice e os documentos;
  a prévia e a publicação da Praesentatio nomeiam os seus passos.
- Organização interna sem mudar comandos, teclas, telas nem formatos: a
  linguagem de comandos no `core` (que deixa de incluir `app`), o curso de cada
  comando declarado no registro, a criação de projeto fora de `core/workspace`,
  `manuscript`, `scriptorium`, `praesentatio`, `notae`, `commands`, `app` e os
  painéis de obras divididos, os formulários junto das suas telas, a retomada
  (`app/retomada`) com nome próprio, e um só fluxo tar conferido para a cópia do
  projeto e o backup. Testes conferem camadas e ciclos, tamanho dos arquivos,
  links da documentação, a página de manual e figuras repetidas.
- Documentação em pastas (`docs/modulos`, `requisitos`, `releases`, `historico`,
  com um índice em `docs/README.md`); os relatórios históricos não são mais
  instalados. Página de manual com todos os grupos de comandos; `CMakePresets.json`,
  `.clang-tidy`, alvo `uninstall` e sementes novas para o fuzzing.
- Os módulos do conhecimento não formam mais ciclo: cada um vê só os que estão
  abaixo dele, e o que mostra de um módulo acima chega como dado, reunido por
  `core/conhecimento` (as âncoras das notas na auditoria da Bibliotheca, as
  citações dos textos na exportação, as hipóteses, os cartões e os textos
  promovidos nos vínculos de uma nota). As matrizes de literatura são um módulo
  próprio. O teste de camadas não admite mais exceção.
- O registro inteiro (nomes, apelidos, argumentos, escopo, curso e opções de
  cada comando) é conferido contra `tests/registro.txt`.
- Consulte as [notas de lançamento](docs/releases/RELEASE_NOTES_1.5.md).

## 1.4.0 — Exemplaria

- Catálogo local de modelos LaTeX, variantes, originais e adaptadores versionados.
- Importação limitada de arquivos, diretórios e ZIP; inspeção lexical e manifestos.
- Vínculo por obra, autorização explícita, conversão de fontes e PDF em isolamento.
- Pacotes editáveis e edições congeladas com insumos, checksums e logs.
- STU185 e integração com Compositio, ficha editorial e exportação.
- Revisão: definições mínimas para o corpo do Pandoc em modelos de terceiros;
  bibliografia BibTeX com natbib; prova sintética e situação dos adaptadores;
  conflitos entre modelo e composição; selo de origem, licença e versão;
  regras do perfil editorial com modelo; rastreabilidade EXM-001 a EXM-017.
- F1 abre a ajuda da tela (STU091), com teclas, campos e só os comandos dela;
  F1 outra vez, a referência (STU090). ← e → explicam as colunas das tabelas.
- Consulte [Exemplaria](docs/modulos/EXEMPLARIA.md) e [notas de lançamento](docs/releases/RELEASE_NOTES_1.4.md).

## 1.3.0 — Dictionarium

- Catálogo científico tipado, pesquisa local e situação textual dos materiais.
- API JSON v1, consulta inversa de chamadas e validação do buffer sem gravação.
- Seleção e completamento nativos em Emacs, Vim e Neovim.
- Inserção de citações com localizadores, referências cruzadas e rodapés
  com trecho publicável autorizado, sem copiar notas integrais.
- STU142 passa a mostrar disponibilidade, com categorias editoriais adicionais.
- Testes de privacidade, frescura, ambiguidades e integração dos editores.

## 1.2.0 — Compositio

Inclui os fundamentos editoriais da evolução 1.1, integrados à entrega 1.2.

- Pesquisa independente de suas obras; tipos, títulos, norma CSL e autoria por obra.
- Composição em árvore, chamadas persistentes, grupos sem arquivo e fragmentos por âncora Org.
- Sumários por profundidade, listas, índice, glossário e referências cruzadas recalculados na composição.
- Leitura por chamada, navegação a âncoras e prévias PDF privadas, sem substituir exportações.
- Ficha editorial por obra, idioma, afiliações, metas e prazo vinculado à Agenda.
- Promoção explícita de notas publicáveis do Notae, com proveniência e revisão.
- Edições congeladas com manifestos, SHA-256, insumos e versões de conversores.
- Auditoria integrada por obra, bibliografia seletiva e conferência de integridade das fontes.
- Preservação de exportações anteriores em caso de falha, perda de mídia ou conflito concorrente.
- Correções para sessões do editor Emacs e abertura de arquivos no ponto de leitura.
- Migração explícita e recuperável de composições legadas, sem reescrever os textos.
- Consulte [notas de lançamento](docs/releases/RELEASE_NOTES_1.2.md), [limites e procedimento de liberação](docs/releases/LIBERACAO_1.2.md).

## 1.0.0 — Probatio

- Consolidação da versão candidata após homologação de campo em Linux Mint 22.3.
- Registro de escala, recuperação, integração de editores, acessibilidade e migração de dados 0.19.
- Identificadores de versão, metadados Debian/AppStream, referências das telas e documentação alinhados.
- Código de conduta institucional e revisão dirigida dos critérios críticos de interface.
- Identidade estável para operações pendentes na Agenda, Lixeira e Praesentatio; recusa de identificadores ambíguos e preservação dos alvos em lote.
- Consulte [notas de lançamento](docs/releases/RELEASE_NOTES_1.0.md) e [resultados da homologação](docs/historico/HOMOLOGACAO_RESULTADOS_1.0.md) para conhecer o escopo e as limitações.

## 1.0.0-rc.1 — Probatio

Revisão de auditoria (não é uma publicação estável):

- Achados de conferência distinguem-se de falhas de execução na TUI, preservando os códigos no shell.
- Conflitos usam publicação sem substituição, com fallback de criação exclusiva para mídias sem a primitiva.
- A auditoria de fontes e publicações aponta caminhos inválidos individualmente e continua com os demais registros.
- Pontuação ASCII, grade de até 2048×512, manual pt_BR e tutorial sob XDG_STATE_HOME.
- Testes de regressão e escala de Bibliotheca; jobs de análise estática, sanitizadores, fuzzing, integração real com editores e reprodução do binário.
- Scripts de tarball e SHA-256 para um commit identificado, sem criar etiquetas.

- Proteção contra comandos invisíveis em terminais pequenos e contra operações pendentes redirecionadas por atualização.
- Grade adaptativa sob restrições, caracteres combinantes e conteúdo científico preservado em modo ASCII.
- Cópias de conflito com nomes longos, auditoria de conflitos sem remoção automática e recuperação seletiva.
- Tutorial local isolado, licença GPL-3.0-or-later, manual, lançador e empacotamento Debian.
- Candidata de consolidação: verificação de distribuição e revisão integral de conformidade ainda necessárias.

## 0.19.0 — Editio

O que sai do projeto, e como sai. Os projetos não mudam de formato; espaços das versões 0.6.0 a 0.18.0 abrem sem conversão. Detalhes e rastreabilidade em [docs/requisitos/EDITIO.md](docs/requisitos/EDITIO.md).

Scriptorium:

- Figuras, tabelas, equações e códigos com rótulo numerados pela ordem da obra, por capítulo num livro; chamadas `[[tab:]]`, `[[eq:]]`, `[[cod:]]` ao lado de `[[fig:]]`, resolvidas mesmo antes do objeto; rótulo repetido e chamada a nada são críticos na linha; `scriptorium objetos`; a biblioteca "Objetos" leva a chamada ao cursor do editor (SCR-001).
- Glossário da pessoa em `Scriptorium/Glossario/glossario.org`, `[[gls:id]]` com a primeira chamada por extenso, lista de siglas e glossário gerados, índice remissivo por `#+INDEX:` paginado pelo LaTeX, e por seções nos formatos sem páginas (SCR-002).
- Capa, folha de rosto, listas, sumário, referências, glossário e índice como elementos gerados que a obra põe na ordem da NBR 14724 (`G` na STU143, `scriptorium composicao elemento`); novos formatos de texto: capa, folha de rosto, introdução, contribuições (SCR-003).
- Auditoria por linha e categoria: chave ausente, retirada ou antiga, fonte ausente, figura ausente, nota não confirmada, transclusão quebrada, `#+PENDENTE:`; avisos aceitos com motivo; `--rigor`; a exportação pára nos críticos (SCR-004).
- Transclusões fixadas numa versão de nota ou numa cópia de arquivo, com o aviso do que é mais novo; `scriptorium transclusoes`, `scriptorium transclusao fixa|atualiza|viva` (SCR-005).
- A sessão de transcrição volta ao mesmo bloco depois que o texto muda (SCR-006).
- `scriptorium compara`, com `--conteudo`; comentários de revisão ancorados, fora do texto (SCR-007).
- Submissões com rodadas congeladas, envio declarado pela pessoa, pareceres e respostas (SCR-008).
- Perfis de formatação versionados, com a norma e a fonte lida (ABNT, APA, IEEE, Vancouver, Chicago, SBC, ACM, Abakós e os da pessoa) e `--perfil` na exportação (SCR-009); `scriptorium perfil confere`, a ficha de pré-verificação, que acha cada parte pelo formato ou pelo título (SCR-011).
- Exportação conferida por formato, isolada pelo Bubblewrap quando possível, que só troca a anterior por uma boa e guarda o que o conversor recebeu numa falha; perdas de representação ditas (SCR-010).

Praesentatio:

- A publicação é a prévia aprovada, byte a byte: `praesentatio prepara`, e `praesentatio publica --confirmar` depois de conferir prévia, fontes e o que o pacote daria agora (PRE-004).
- Figuras limpas de metadados numa cópia (PNG, JPEG, GIF, SVG); conteúdo ativo e buscas externas críticos; formatos sem leitor à espera de decisão (PRE-003).
- Edição anônima para avaliação cega, com a lista de possíveis identificadores (PRE-002).
- `praesentatio verifica` e `praesentatio compara` (PRE-005); perfis de destinatário (PRE-001); reuniões de orientação com compromissos na Agenda e atas sem o privado (PRE-006); pareceres de terceiros (PRE-007); relatório de mudanças (PRE-009).

Correções:

- O `@` de um e-mail num texto era lido como citação e bloqueava um pacote.
- Uma citação solta seguida de ponto (`@silva2024.`) levava o ponto na chave.
- Uma `#+LABEL:` acima de um parágrafo ficava esperando e ia para a figura seguinte.
- Um experimento cancelado, ou que passou do tempo, enquanto o Bubblewrap ainda preparava o isolamento podia continuar rodando sem que o Studium o visse: o isolamento ignora o `SIGTERM` de fora, sai do grupo que se encerrava (`--new-session`), e o Bubblewrap ainda não tinha armado o próprio fim. Agora o grupo é parado, o que saiu dele e o primeiro processo de um espaço de PIDs próprio são encontrados pelos pais e recebem `SIGKILL`, e só então o grupo termina. Vinha da 0.15.0; achado na verificação desta versão, numa em cinco rodadas com a máquina ocupada.
- Os comandos de pareceres da Praesentatio (`praesentatio parecer …`) não apareciam em `studium ajuda praesentatio`.
- Qualquer aviso do Pandoc fazia a exportação falhar (desde a 0.6.0): uma figura SVG num sistema sem o `rsvg-convert` perdia o DOCX inteiro. Agora o aviso sai na mensagem, com o remédio; as citações continuam conferidas antes, pela auditoria, que pára numa chave que a Bibliotheca não tem.

O Beamer novo (PRE-008) fica para depois da 1.0, como decidido.

## 0.18.0 — Eruditio

O conhecimento que se forma e se conserva. Os projetos não mudam de formato; espaços das versões 0.6.0 a 0.17.0 abrem sem conversão. Detalhes e rastreabilidade em [docs/requisitos/ERUDITIO.md](docs/requisitos/ERUDITIO.md).

Notae:

- Vínculos de uma nota nos dois sentidos, com a situação de cada um, em `notae vinculos` e na STU127 (G na ficha); `notae move` muda o texto de lugar e reescreve todos os links para ele numa transação (NOT-001).
- Conferência dos vínculos: órfãs (avisos), vínculos e relações para notas ausentes, referências ausentes, links quebrados, âncoras alteradas, chamadas aninhadas, ciclos e etiquetas escritas de dois modos; `notae vinculos corrige` com prévia; `notae independente` (NOT-002).
- Relações com tipo, sentido, autoria, data e motivo: fundamenta, contradiz, complementa, deriva de, exemplifica, exige verificação, sintetiza, ou um tipo da pessoa (NOT-003).
- Versões com motivo; `notae versao compara`, linha a linha; cada espelho guarda a versão de cada nota que usou, e `notae verifica` diz quais mudaram (NOT-004).
- Modelos da pessoa em `Templates/Notae`, com campos trocados como texto; `notae modelos`, `notae modelo copia`, `notae nova --modelo`; tipo novo: análise metodológica (NOT-005).
- `notae revisao`, a fila manual das afirmações a rever; `notae indice grupos` (NOT-006).
- Captura de fichamento com `--origem`, e Alt+n já com a referência ou o texto escolhido; decisões com alternativas, hipótese, objetivo, experimento e prazo na Agenda; `notae decisao altera`, `notae decisoes` e `notae lista --hipotese` (NOT-007).

Memoria:

- FSRS-6 conferido contra a referência (py-fsrs 6.3.4) em 48 históricos; estado gravado sem arredondar (MEM-001).
- Cartões com identidade e histórico preservados ao mudar, remover ou recomeçar (MEM-002); suspensão, retomada e cartões esquecidos (MEM-003); lacunas (MEM-004); ida e volta com o Anki (MEM-005); estatística e plano (MEM-006); ajuste dos parâmetros validado no tempo e cancelável (MEM-007).

Agenda:

- Séries com exceções e fim; concluir ou mudar só uma ocorrência ou a série inteira; fins de mês e 29/02 (AGE-001).
- Dependências de término a início em `:BLOCKER:`, com ciclos recusados e bloqueios ditos; `agenda impacto` (AGE-002).
- Cronograma (STU164), com zoom de dias e semanas (AGE-003); semana (STU165) (AGE-005).
- Tempo dedicado em linhas `CLOCK:`, com pausa, retomada, lançamento, correção auditável e relatório (AGE-004).
- Linha de base preservada, datas reais e desvios (AGE-006).
- iCalendar local, com UID estável, prévia, deduplicação e o que fica de fora (AGE-007).
- Caminho crítico e replanejamento com prévia e transação (AGE-008).

Diarium:

- Revisões da semana, do mês e do ano; índice pessoal e relações entre entradas; coleções; exportação e cópia só do diário; `diario leva` pede `--confirmar` e só guarda o vínculo com `--vinculo` (DIA-001 a DIA-004).

## 0.17.0 — Scientia

O que sustenta uma afirmação: no Investigatio, cada execução registrada por inteiro e os resultados do experimento sempre os de uma execução; na Bibliotheca, cada fonte conferida, cada campo com a sua origem e as consultas só quando pedidas. Os projetos não mudam de formato; espaços das versões 0.6.0 a 0.16.0 abrem sem conversão. Detalhes em [docs/requisitos/SCIENTIA.md](docs/requisitos/SCIENTIA.md). O OCR (BIB-004) fica para depois da 1.0.

Investigatio:

- Manifesto de cada execução (`execucoes/runNN/manifesto.json`, formato `studium-execucao`): entradas e saídas com tamanho e SHA-256, dependências declaradas, interpretador e versão, commit e alterações pendentes, sistema, protocolo e pré-registro, parâmetros, semente, perfil, duração e código de saída; sem variáveis de ambiente nem a pasta pessoal (INV-004).
- Execução ativa (`#+EXECUCAO_ATIVA:`), trocada com os resultados e o manifesto numa transação; uma execução que falha não muda os resultados; resultados desatualizados ditos em STU132, na lista e na Praesentatio; `investigatio execucao ativa` com prévia (INV-009).
- Resultados conferidos antes de publicar, no formato `studium-resultados` (tipos, faixas, n = 0 e n = 1, p-valor só com o teste); os arquivos das versões anteriores continuam lidos. Estatística de referência com convenções escritas (INV-008).
- Protocolos por tipo de investigação, `investigatio protocolo confere` (INV-001); pré-registro, emendas com justificativa e momento, análise confirmatória ou exploratória (INV-002); variáveis e parâmetros na tabela do protocolo, `--parametros`, `#+EXCLUI` (INV-003).
- `investigatio ambiente confere`, sem instalar nada (INV-005); lotes com grade, repetições e sementes, prévia com as entradas e o espaço estimado, confirmação acima de 50 execuções, pausa, retomada e cancelamento (INV-006); `investigatio execucao lista`, `mostra` e `compara` (n, média, desvio, mediana, IQR, p com o teste, distribuição; ausente, indefinido e não comparável ditos), com CSV e Org (INV-007).
- Diário com tipos (anomalia, imprevisto, falha, resultado negativo, limitação) e a situação “não corroborada” (INV-010); `investigatio pacote` com LEIA-ME e `SHA256SUMS` (INV-011); `investigatio hipotese evidencia` e `investigatio vinculos confere` (INV-012).

Bibliotheca:

- Cada versão das fontes conferida pelo SHA-256 na auditoria, na ficha e ao abrir; âncoras inválidas; `referencia fontes confere` e `referencia recupera` de uma cópia de segurança (BIB-006).
- Consultas guardadas em `~/.cache/studium/bibliografia`, com validade configurável, `--atualiza` e `--sem-rede`; falhas distinguidas (404, 429, outro HTTP, tempo, rede, TLS, JSON); `referencia cache situacao` e `limpa`; o estilo CSL exportado com o SHA-256 (BIB-010).
- Origem de cada campo, divergências guardadas ao lado, `referencia proveniencia`, `confirma`, `aceita`, `recusa`; alteração à mão marcada como manual (BIB-003).
- `referencia duplicatas`, `funde` com prévia e escolha de campos, `separa`; a chave antiga continua citável (BIB-002).
- `referencia editorial` e `referencia editorial consulta`, avisada na auditoria, na composição final e na Praesentatio (BIB-008).
- `referencia curadoria`; a lista com ordem, páginas, `--incompletas` e `--editorial`; a auditoria com o escopo da exportação (BIB-009); exportação por chaves, etiqueta, filtros e citações, com o que ficou de fora e o que o formato não guarda (BIB-007).
- Matrizes de literatura: `matriz nova`, `inclui`, `define`, `mostra`, `exporta` em CSV, Org e LaTeX (BIB-001); capturas web com os recursos da página e uma cópia que não usa a rede (BIB-005).

Telas e verificação:

- STU132 diz a situação da última execução e de qual execução são os resultados; colunas n, IQR e p com vírgula decimal. STU112 mostra cada versão das fontes com a sua situação, a situação editorial e a origem dos campos, com as datas como a tela as escreve. STU020 tem as validades das consultas guardadas.
- Fuzzing do leitor de resultados (`bash tools/fuzz.sh resultados`): o que ele aceita segue as regras, e o que ele recusa diz o arquivo.

Corrigido:

- A auditoria da Bibliotheca comparava cada referência com todas as outras: com 5.000 referências, levava 88 s; agora, 0,28 s. As duplicatas também.
- Abrir uma fonte que mudou desde a incorporação não dizia nada; agora diz, e a consulta fica registrada.
- `referencia completa` preenchia campos vazios e descartava em silêncio o que a consulta dizia de diferente dos campos já escritos.

## 0.16.0 — Ordinatio

Ordem no que já existia: identificadores que não mudam quando o texto muda, um índice para a busca, a volta ao ponto em que se parou, teclas próprias, ajuda que se procura e uma linha de comando que diz sempre como terminou. Os projetos não mudam de formato; espaços das versões 0.6.0 a 0.15.0 abrem sem conversão. Detalhes em [docs/requisitos/ORDINATIO.md](docs/requisitos/ORDINATIO.md).

Identidades (ORD-003, ORD-004):

- O identificador de um cartão vai escrito com ele: `:ID:` na gaveta do título, ou `#+MEMORIA[id]:` na linha. Editar a pergunta ou levar o cartão a outra nota mantém as revisões.
- `memoria ids` mostra os cartões sem identificador escrito, o que cada um usa hoje e as revisões guardadas nele; com `--confirmar`, escreve esse identificador em todos os arquivos numa transação, e registra uma versão. Uma pergunta repetida com revisões, um identificador escrito duas vezes e um inválido ficam para a pessoa, com o motivo; revisões sem cartão nunca passam a outro.
- O `:ID:` de um título datado (org-id) é a identidade do compromisso na agenda: o título, a data e o arquivo mudam, o compromisso é o mesmo. Um `:ID:` repetido vale só para o primeiro.

Busca (ORD-005, ORD-006):

- Um índice derivado, em `~/.cache/studium/indice` (0600), com as palavras e os metadados de cada documento; relido só no que mudou, refeito quando não pode ser lido. O texto encontrado é sempre o do arquivo como está.
- `busca` aceita filtros na expressão: `tipo:`, `etiqueta:`, `autor:`, `desde:`, `ate:`, `estado:`, `id:`, `em:`. Páginas (`--pagina`, `--limite`), todos os projetos (`--todos`), o Diarium só com `--diario` (e com os projetos só com os dois), `--sem-acentos`. STU190 usa a mesma gramática e mantém o índice aberto entre as teclas.
- As cópias que o Studium faz (`Notae/Versoes`, `Notae/Resultados`, as exportações, `Praesentatio/publicados`, as execuções) não entram mais na busca.
- `indice reconstroi` e `indice situacao`. `tools/desempenho.sh` mede a busca: 10.000 documentos em meio segundo do zero e 0,13 s com o índice pronto.

Sessão e seleção (ORD-007, UX-004):

- Ao abrir sem endereço, o Studium volta à tela e à linha em que se parou (configuração "Ao abrir"). A sessão fica em `~/.local/state/studium/sessao.json`, com identificadores, nunca textos; uma linha ou um projeto que não existe mais dá o começo, e o motivo.
- Quando uma lista se refaz, o cursor e as operações pendentes seguem a linha pela sua identidade; a linha que saiu é dita, e a operação pendente sobre ela é desfeita, nunca passada à vizinha. Ao limpar um filtro da Bibliotheca, o cursor fica na referência em que estava.

Teclas, ajuda e linha de comando (UX-001, UX-002, UX-003, UX-005, ORD-010):

- `teclas define <ação> <tecla>` dá a uma ação geral outra tecla (F1 a F12, Ctrl ou Alt com uma letra), por terminal; o rodapé a mostra. `teclas lista`, `teclas padrao`. `teclado testa` mostra os bytes de cada tecla e o que o Studium entende.
- `ajuda =112` explica uma tela; `ajuda telas` lista todas; `ajuda <palavra>` acha os comandos que falam dela. Em STU090, `b` filtra os comandos.
- O histórico da linha de comando guarda em `.studium/historico` só os comandos feitos de identificadores, chaves e códigos; nunca um título, uma busca, o Diarium ou a configuração. `comandos lista`, `comandos limpa`, configuração "Comandos guardados". O completar conhece os cartões, as notas, as hipóteses, os experimentos, os pacotes, as entradas do Diarium e da Lixeira, as operações e as tarefas.
- Códigos de saída: 0 feito, 1 falhou, 2 linha fora da gramática (comando ou opção desconhecidos, opção sem valor, argumento que falta). Corrigido: `-p projeto` antes do comando era tomado como valor da última opção quando ela ficava sem valor.

Versões (UX-006, ORD-011):

- `versao desfaz` mostra o que a última versão mudou; com `--confirmar`, devolve esses arquivos ao que eram, numa versão nova, e a desfeita continua no histórico. Recusado quando um deles mudou depois, quando a versão criou arquivos, tocou a origem ou a ficha, e na primeira versão.
- A compactação do histórico roda, na interface, numa linha de execução própria, em prioridade baixa, nunca no momento de uma tecla, e nunca apaga nada (`gc.pruneExpire=never`, reflog sem expiração). Configuração "Compactação" (256, 1.024, manual) e `versao compacta`.

CSV (ORD-012):

- Leitor e escritor de CSV da RFC 4180 num só lugar, com o erro na linha certa. `referencia exporta csv`: bruto, com os valores exatos e o risco de fórmula dito; `--planilha`, com o texto que pareceria fórmula neutralizado por um `'` (os números nunca), o BOM do UTF-8 e a quantidade de campos alterados; `--separador`.
- Novo alvo de fuzzing, `fuzz_csv`, com a ida e volta em cada separador.

Terminal e texto (UX-008, UX-010, ORD-009):

- Configuração "Contraste": alto, com os mesmos significados e cada texto mais claro sobre fundo preto.
- Com `TERM=dumb` ou vazio, a interface não abre e diz como ter o mesmo em texto.
- Uma sequência de terminal escrita num arquivo sai inteira do que se mostra, não só o ESC.
- O terminal volta como estava depois de `SIGTERM` e de um editor que falha; Ctrl+C diz como sair; uma nova dimensão é desenhada na hora. Testado num PTY.

Arquitetura (ORD-001, ORD-002):

- A Praesentatio, a Bibliotheca e a Notae foram divididas pelo que fazem (comandos, metadados, execução), sem mudar comando, formato ou tela.
- Uma só soma SHA-256 de arquivos (`files::sha256_of`), sem o `sha256sum` externo, que saiu do diagnóstico.

Corrigido:

- Em STU020, uma chave escolhida pelo caminho fora da pasta onde as chaves são procuradas (`chave usa <caminho>`) aparecia como "não está mais lá"; agora aparece com a impressão e o estado dela.
- Em STU190, uma expressão incompleta (`tipo:` sem valor) mostrava "Nenhuma ocorrência."; agora diz que ainda não pode ser procurada, e o motivo fica na linha de mensagem.
- `tools/demo.sh` falhava ao criar uma segunda demonstração na mesma pasta, porque a chave de demonstração já existia.

## 0.15.0 — Tutela

Proteção do que roda e do que sai: subprocessos supervisionados, experimentos isolados, cópias de segurança verificadas, confiança nas chaves como decisão da pessoa, diagnóstico e auditoria do espaço. Os projetos não mudam de formato; espaços das versões 0.6.0 a 0.14.1 abrem sem conversão.

Programas chamados pelo Studium (TUT-001):

- Todo programa externo tem tempo-limite e pode ser cancelado; o fim é dito sem ambiguidade (terminou com um código, recebeu um sinal, não pôde começar, passou do tempo, foi cancelado, saída cortada). Ao terminar, por bem ou por mal, vai junto tudo o que ele mesmo começou; nenhum processo fica para trás.
- Um programa que pede o terminal quando não deveria (uma senha num comando sem terminal) é encerrado e dito, em vez de deixar o Studium esperando para sempre.
- As chamadas ao Git não herdam variáveis `GIT_*` de quem abriu o Studium (um `GIT_DIR` ou `GIT_WORK_TREE` esquecido no shell apontaria as versões para outro repositório).
- O Pandoc roda com `--sandbox` quando a versão instalada o tem (2.15 ou mais nova): um BibTeX ou um estilo recebidos não leem outros arquivos nem a rede.

Execução isolada (TUT-002, TUT-003, TUT-004):

- Os experimentos do Investigatio rodam dentro do Bubblewrap: sem rede, sem a pasta pessoal, sem o agente SSH, sem os outros projetos, com o sistema somente para leitura e as entradas também; só a pasta da execução se escreve. Limites de tempo (2 horas), processador, memória, tamanho de arquivo, processos e descritores, e das saídas em conjunto (4 GB, 20 mil arquivos). Uma saída que passa do limite, ou um vínculo deixado na pasta, faz a execução falhar sem publicar nada; o último resultado bom continua no lugar.
- Sem o Bubblewrap, ou num sistema que não o deixa isolar, nada roda isolado e nada roda sem isolamento por conta própria: o perfil local é uma escolha dita a cada vez (`--local`), e num projeto que veio de uma cópia pede também `--confirmar`.
- O código e as fórmulas da Notae passam pelo mesmo executor. Com o Bubblewrap 0.8 ou mais novo, o código também não cria espaços de usuário próprios.
- Cada execução tem o seu estado em `execucoes/<id>/estado.json` (perfil, início, processo, situação, fim e código). Uma execução cujo processo sumiu, ou cujo número passou a outro processo, é órfã, nunca "em execução". `investigatio experimento cancela <id> --confirmar` encerra a execução e o que ela começou, sem publicar nada; a etapa em que os resultados entram no projeto não se interrompe.

Cópias de segurança (TUT-008, TUT-009, TUT-010):

- `backup cria <pasta>` grava o espaço de trabalho inteiro num arquivo `studium-backup-<data>.tar.gz` fora dele, com um manifesto do SHA-256 de cada arquivo e um `.sha256` ao lado. Vão os projetos com o histórico, os modelos e a configuração; o Diarium, a Lixeira e as cópias recebidas só quando pedidos (`--diario`, `--lixeira`, `--copias`). Ficam fora, e o backup diz por quê: chaves privadas, vínculos, temporários, restos de editores, registros do programa e nomes que não são UTF-8.
- Cifrado pelo `age`, para chaves age ou SSH (`--para`) ou por senha (`--senha`, pedida pelo próprio age no terminal). O Studium nunca vê a senha nem a chave privada.
- `backup verifica` lê o arquivo inteiro e confere cada arquivo com o manifesto; `backup restaura <arquivo> <pasta nova>` confere tudo antes de a pasta aparecer, e nunca escreve sobre uma pasta que existe (`--so Proiecta/tcc` restaura uma parte). `backup lista` e `backup poda --manter N --confirmar`, que nunca remove um backup danificado nem o último íntegro.
- Um backup é recusado com uma operação interrompida no espaço, num destino dentro do espaço e sem espaço livre bastante; recusado ou falho, não deixa nada no destino.

Confiança nas chaves e nas cópias (TUT-006, TUT-019):

- Cada chave conhecida tem uma decisão sua: vista (conhecida pelo primeiro uso), confirmada, revogada, ou aguardando confirmação (outra chave para o mesmo nome, ou outro nome para a mesma chave). `chave confirma <impressão> --confirmar` e `chave revoga <impressão> --confirmar`; em STU026, `a` confirma, `x` revoga e `d` esquece. Uma cópia assinada por uma chave revogada é recusada.
- Corrigido: uma chave podia passar a conhecida por uma cópia cuja assinatura não conferia. Agora só uma assinatura que confere a torna conhecida.
- A mesma cópia importada uma segunda vez é recusada, porque o projeto já veio dela; `--de-novo` a importa outra vez, sob outro identificador.
- As chaves das versões anteriores aparecem como "anterior à 0.15" até serem confirmadas. A lista de chaves passa ao formato 2 na primeira mudança.

Conferência (TUT-016, TUT-017, TUT-018, TUT-007):

- O que o Studium confere antes de confiar (o manifesto e a origem de uma cópia, as chaves conhecidas, o diário de uma operação, a configuração) é lido por um leitor de JSON estrito: chave repetida, texto fora do UTF-8 e excesso de valores são recusados, nunca resolvidos de um jeito ou de outro.
- O leitor de cópias recusa as extensões do tar que não implementa (arquivos esparsos do GNU, nomes em outra codificação), com o motivo.

Diagnóstico e integridade (TUT-011, TUT-012, TUT-013):

- `studium diagnostico` (STU027, `=027`) diz o que este Studium pode fazer aqui: a versão, o espaço (permissões, espaço livre, configuração, projetos, último backup), as pendências, o terminal e cada ferramenta que ele chama, com o que depende dela e o que fazer quando falta. Só lê; não instala nem envia nada. `--exportar <arquivo>` grava o relatório trocando a pasta pessoal e o espaço por nomes.
- `studium integridade verifica` confere o espaço inteiro (ou um projeto, com `-p`): configuração, operações interrompidas, projetos ilegíveis, temporários, origem, histórico, fontes ausentes ou alteradas, `referencias.bib`, citações sem referência, notas, cartões, agenda, publicações e execuções órfãs. Cada achado tem um código estável, a gravidade, o caminho, o que afeta e o que fazer. Uma fonte alterada é um arquivo que não confere, nunca uma acusação.
- `studium integridade repara` diz o que faria; com `--confirmar`, faz só o que tem uma resposta certa (`referencias.bib` refeito dos registros, com as linhas escritas à mão mantidas; temporários de processos que terminaram), cada reparo numa versão. Repetido, não encontra mais nada.

Operações em andamento (UX-009):

- STU010 (`=010`, `tarefas lista`) mostra o que roda, o que espera uma decisão e o que terminou: as execuções dos experimentos, as operações interrompidas, o comando lento da interface e os últimos backups. Tudo é lido do disco: depois de fechar e abrir o Studium, a tela diz o mesmo. `x` cancela uma execução (`tarefas cancela`), `r` conclui ou desfaz uma operação interrompida, `s` abre o registro.
- Na interface, um backup roda em segundo plano, como as exportações; a tela continua respondendo.

Registro, monitoramento e caminhos (TUT-005, TUT-014, TUT-015):

- `.studium/registro.log` guarda as falhas com data, nível, código, módulo, operação e erro do sistema, sem texto da pesquisa, nomes de arquivos de conteúdo ou senhas; só do dono, nunca por um vínculo, trocado aos 256 kB. Uma falha ao registrar nunca afeta a pesquisa.
- Quando o sistema não consegue acompanhar as pastas (limite de pastas acompanhadas, fila que transbordou, `inotify` ausente), a tela diz isso uma vez e pede `r` para atualizar, em vez de parecer atualizada. Uma sequência longa de mudanças atualiza a tela no máximo um segundo depois da primeira.
- As entradas de um experimento são lidas sem passar por vínculo nenhum e sem sair da pasta dele, mesmo que uma pasta no caminho seja trocada por um vínculo durante a leitura.

Desenvolvimento:

- `tools/segredos.sh` procura chaves privadas, tokens e caminhos pessoais nos arquivos do repositório e nas cópias de teste, dizendo onde sem repetir o valor; os exemplos fictícios conhecidos estão em `tools/segredos.permitidos`.
- A integração contínua instala o Bubblewrap e o `age`, e os testes de isolamento e de backup cifrado rodam lá.
- Telas de referência de STU010 e STU027 nos três tamanhos; o diagnóstico de referência roda com um PATH fixo.

## 0.14.1 — Integritas

Conclusão da Integritas: o que a 0.14.0 deixou parcial. Nenhum formato de arquivo muda; espaços das versões 0.6.0 a 0.14.0 abrem sem conversão.

Operações de vários arquivos, inteiras ou nada:

- Um projeto novo é montado numa pasta temporária ao lado dos outros e só então posto no lugar, sem nunca substituir uma pasta de mesmo nome. Uma criação interrompida não deixa projeto pela metade; o que uma queda deixa é um temporário que nunca aparece como projeto e que a proteção do espaço (STU025) remove.
- A publicação da Praesentatio é escrita e conferida numa pasta temporária e posta no lugar inteira: uma pasta de publicação que existe tem todos os arquivos do manifesto, com o SHA-256 listado, e uma publicação anterior nunca é tocada.
- Os resultados de uma execução do Investigatio e o protocolo do experimento mudam juntos, numa transação. Um resultado que a execução nova não produziu é antes copiado, conferido, para a pasta da execução, e só então sai do lugar.
- Corrigido: uma execução no shell (`--aguardar`) interrompida no meio da troca de arquivos tinha o protocolo marcado como "falhou" por cima da operação pendente, e a recuperação deixava protocolo e resultados em desacordo. Agora nada escreve sobre os arquivos de uma operação pendente; `recuperacao resolve` a conclui.
- Na Notae, restaurar uma versão troca o texto e o registro da nota juntos; atualizar um espelho troca o espelho e o manifesto juntos. Na Memoria, retirar um cartão retira o estado das revisões dele na mesma operação.
- A importação de uma cópia (`projeto importa`) nunca põe o projeto por cima de uma pasta criada durante a importação.

Leitura antes de gravar:

- Scriptorium (formato e estado do texto, progresso da transcrição, inserção de material), Investigatio (protocolo e situação das hipóteses) e o estado das revisões da Memoria passam a ler de forma estrita e a conferir, logo antes de gravar, que o arquivo não mudou por fora.

Registros ilegíveis e de versões mais novas:

- Um registro de nota ilegível não impede a listagem da Notae: aparece como "ilegível", com o motivo, e as outras notas seguem utilizáveis; nada é gravado sobre ele.
- Um arquivo de cartões que não pode ser lido é avisado na Memoria, em vez de seus cartões sumirem em silêncio.
- Registros de nota e de referência, manifestos de pacote, o estado das revisões, os parâmetros da Memoria e a lista de chaves conhecidas gravados por uma versão mais nova do Studium são lidos como ilegíveis por esta, com o motivo, e nunca regravados. Campos desconhecidos continuam preservados nas alterações.

Desenvolvimento:

- A integração contínua passou a rodar no GitHub e revelou que as telas de referência dependiam dos programas instalados (Emacs, Neovim, Pandoc, LaTeX). Os testes de tela agora rodam com um conjunto fixo de programas, e os 14 grupos passam também numa máquina sem esses programas.
- Espaços de teste gravados pelos executáveis das versões 0.6.0, 0.8.0, 0.10.0, 0.12.0 e 0.13.0 (`tests/fixtures/compat`, gerados por `tools/fixtures.sh`): abertos por esta versão, são lidos inteiros, a leitura não altera nenhum byte, e a primeira alteração preserva os campos desconhecidos (`tests/test_compatibilidade.cpp`).
- Testes de falha em cada gravação e em cada troca de arquivo da criação de projeto, da publicação, da execução de experimento e da restauração de nota.

## 0.14.0 — Integritas

Versão de correção e preservação de dados, a primeira da especificação de consolidação até a 1.0. Nenhuma tela nova; os arquivos dos projetos não mudam de formato.

Três falhas reproduzidas na 0.13.0, corrigidas e cobertas por testes de regressão:

- Uma agenda acima de 2 MB perdia o conteúdo ao receber uma tarefa: a leitura falhava em silêncio e a agenda era regravada só com a tarefa nova. Agora a leitura diz por que não leu (ausente, sem permissão, link, acima do limite, mudou durante a leitura, erro do sistema), e quem altera um arquivo recusa o que não pôde ler: "Nada foi alterado."
- `versao restaura` sobre um arquivo acima de 20 MB, fora do registro automático, perdia o estado atual. Agora o estado atual é guardado antes: numa versão, quando o Git pode levá-lo, ou numa cópia privada em `.git/studium/preservados`, lida de volta e com o SHA-256 ao lado. Sem isso, nada é restaurado. Vale também para as fontes da Bibliotheca, que ficam fora do histórico.
- Uma versão de um arquivo levava junto o que a pessoa tinha preparado com `git add`. Agora cada versão é feita num índice próprio do Studium, só com os arquivos da mudança; o índice da pessoa fica como estava, e o histórico só avança se ninguém registrou outra versão no meio.

Leitura, gravação e histórico:

- Gravar por cima de um arquivo que não pôde ser lido é recusado até que ele mude, em qualquer parte do programa.
- A gravação confere, logo antes de trocar o arquivo, que ele não mudou desde que foi lido; se mudou (um editor salvou), nada é substituído, e a versão do Studium fica ao lado, em `nome.conflito-<data>-<hora>`.
- Gravações tratam escrita parcial, disco cheio e falha de `fsync`, `close` ou `rename` sem deixar o arquivo antigo pela metade nem temporários para trás; um arquivo novo aparece inteiro ou não aparece. Quando o sistema não confirma que a pasta chegou ao disco, o Studium diz isso depois do comando, em vez de calar.
- Um erro do Git ao registrar uma versão nunca vira sucesso: a mensagem diz que a alteração foi gravada e que a versão ficou por registrar. Arquivos acima de 20 MB aparecem em Versões com o motivo.

Operações de vários arquivos:

- A Bibliotheca grava o registro, a linha do tempo e `referencias.bib` numa só transação, com diário em `.studium/transacoes`: se o processo cair no meio, a operação é concluída (se já começara a trocar arquivos) ou desfeita (se não), nunca deixada pela metade. `recuperacao lista`, `recuperacao verifica` e `recuperacao resolve --confirmar`; o Studium avisa ao abrir quando há uma pendente, e o que foi feito fica em `.studium/recuperacao.log`.
- Dois processos do Studium não trocam arquivos ao mesmo tempo no mesmo espaço (`.studium/escrita.lock`, por milissegundos, liberado pelo sistema mesmo numa queda); leituras nunca esperam.
- `--mover` só remove o original depois de o conteúdo estar no projeto, registrado, e se o arquivo de origem ainda for o mesmo que foi lido (identidade, tamanho, data e bytes); um arquivo posto no lugar durante a importação fica onde está, e a mensagem diz isso.

Registros e configuração:

- Um `registro.json` ilegível não impede a listagem da Bibliotheca: a referência aparece como "ilegível", com o motivo, e as outras seguem consultáveis. Enquanto houver uma assim, a Bibliotheca não grava, para que `referencias.bib` não perca a entrada dela.
- Um `project.json` ilegível não esconde os outros projetos: a tela inicial e `projeto lista` o mostram como "ilegível", com o motivo.
- `config verifica` confere a configuração sem alterá-la, e `config repara` mostra o que corrigiria e, com `--confirmar`, corrige guardando a anterior. Configuração ilegível, de formato mais novo ou com prazo da Lixeira inválido: valem os padrões, o Studium avisa ao abrir, e a Lixeira não apaga nada até a correção.

Desenvolvimento:

- Integração contínua no GitHub (GCC e Clang, Ubuntu 24.04), só leitura, com a ação de checkout fixada por commit.
- O código e os testes compilam com Clang 18 sem avisos (faltavam inclusões em quatro testes).
- Testes de regressão, de injeção de falhas (ENOSPC, EIO, fsync, rename, close), de interrupção em cada fase de uma transação, de dois processos no mesmo arquivo e de configuração inválida: `tests/test_integridade.cpp`. Os contratos e a tabela de requisitos estão em `docs/requisitos/INTEGRIDADE.md`.

## 0.13.0 — Accessio et Historia

Importar um arquivo baixado:

- STU118, importar arquivo: `i` (ou `p`) na Bibliotheca abre a pasta de downloads (`XDG_DOWNLOAD_DIR`, ou `~/Downloads`), com o arquivo mais recente primeiro; `Enter` entra numa pasta, `u` sobe, `~` vai à pasta pessoal. Nomes longos são cortados no meio, guardando o começo e a extensão, e o nome inteiro aparece na linha de mensagem.
- Sobre um arquivo, `Enter` o traz para o projeto: um PDF vira referência, com título, autoria e DOI lidos do arquivo (sem título no PDF, vale o nome do arquivo, para conferir na ficha); um BibTeX, RIS ou CSL JSON traz as referências; outro arquivo abre a nova referência com ele como fonte.
- O arquivo é movido: sai de Downloads e fica só no projeto, com nome curto (`Fontes/0001.pdf`); o nome de origem fica na ficha (`original`). Na ficha, `u` traz uma nova fonte do mesmo modo; no cadastro, o campo Procurar arquivo abre a mesma tela.
- No shell, `--mover` em `referencia nova`, `adota`, `atualiza`, `importa`, `importa-pdf`, `importa-doi` e `importa-id`; `--titulo-padrao` dá o título de um PDF que não tem um.
- A chave de citação de uma referência importada passa a ser sobrenome, ano e primeira palavra do título (`davis2007controller`), curta mesmo com um título longo; sem autoria, as quatro primeiras palavras do título, sem artigos nem preposições.

Versões:

- `F6` e `v` abrem as Versões (STU180), sobre a tela em que se estava; lá, `F6`, `v` ou `n` registram uma versão. A tela diz quando o Studium registra (a cada mudança feita por ele e a cada edição aberta com F4) e quanto o histórico ocupa.
- As fontes da Bibliotheca saem do histórico: ficam na pasta e na cópia, e a ficha guarda o SHA-256. Um projeto antigo passa a isso na primeira mudança da Bibliotheca, numa versão própria; uma fonte antiga restaurada das versões volta à pasta, fora do histórico. As versões antigas guardam as fontes que já tinham: o histórico não é reescrito.
- O histórico se compacta sozinho (`git gc --auto` com limite baixo), depois de cada versão e ao fechar o projeto: as 83 versões do projeto de exemplo foram de 2,7 MB no disco para 0,3 MB.
- STU186, recentes: os documentos alterados por último, de todos os módulos, com o que ainda não foi registrado (`R` na visão geral e nas Versões).
- No Scriptorium e no Investigatio, `v` deixou de registrar a versão de uma seção ou de um experimento, porque `v` e `F6` são as Versões em toda tela; os comandos `scriptorium versao` e `investigatio experimento versao` continuam.

Telas:

- O rodapé mostra no máximo quatro teclas: `F1`, `F3` e as duas ações principais da tela. `F1` abre a ajuda da tela com todas as teclas agrupadas por função e, ao lado, os comandos do módulo. A visão geral do projeto e a tela inicial mostram todas as que couberem.
- `Tab` e `Enter` saem do rodapé (continuam valendo); quando Enter tem letra equivalente, o rodapé mostra a letra.
- A visão geral perde as seções VERSÕES e RECENTES; a ficha mostra instituição, departamento e curso, um por linha, e a agenda cresce em janelas altas. Os módulos se arranjam em três ou quatro colunas em janelas estreitas.
- A ficha do projeto, o cadastro e a Configuração geral ganham Departamento; "Curso ou programa" passa a Curso.

Correções:

- No leitor do Scriptorium, `e` numa seção recém-criada, ainda vazia, abre o arquivo no editor (antes não fazia nada).
- `studium tela` com uma tecla que abriria o editor não espera mais por ele: diz o que abriria.

## 0.12.0 — Abitus et Reditus

Exclusão de projetos:

- Só projetos se excluem: o resto continua como estava (retirar, arquivar, remover), com as versões guardando o que mudou.
- `projeto exclui <projeto> --confirmar` leva o projeto inteiro, com o histórico, para a Lixeira (`~/Studium/Lixeira`); sem `--confirmar`, diz o que seria levado (versões, arquivos, tamanho) e como confirmar. Na tela inicial, `d` na linha do projeto e Enter.
- A Lixeira guarda o projeto pelo prazo da Configuração geral (`lixeira`: 30 dias; 7, 15, 60 ou 90; ou até esvaziar) e o apaga de vez ao abrir o Studium, ou antes de um comando do shell, passado o prazo. A tela inicial diz quantos estão lá.
- STU009, Lixeira (`L` na tela inicial, e na Configuração geral): o prazo, a pasta e, para cada projeto, quando ele se apaga de vez (a uma semana, em laranja); `r` traz de volta, `d` apaga de vez, `E` esvazia; `lixeira`, `lixeira restaura` (com `--como` quando o identificador já existe), `lixeira apaga` e `lixeira esvazia`.
- A origem do projeto registra a exclusão e a volta (eventos `exclusão` e `restauração`), cada uma numa versão: um projeto que volta diz onde esteve, com quem e quando.

Correções:

- STU102: a declaração em inglês passa a `i`; `t` é Hoje em todas as telas (guia de design, 8.1).
- Na tela inicial, uma operação pendente aparece na linha de mensagem, como nas outras tabelas.

## 0.11.0 — Officia et Nomina

Papéis de cada pessoa (CRediT), opcionais:

- Os 14 papéis da taxonomia CRediT (ANSI/NISO Z39.104-2022), com o nome em português (o da tradução que o CRediT lista), o nome em inglês, o identificador do padrão e uma linha que diz o que cada um quer dizer. `projeto papeis --lista` os mostra.
- `projeto papel <pessoa> <papel>…` registra papéis de uma pessoa da autoria ou da coautoria; `--retira` tira, `--apenas` deixa só os listados, `--colaborador` vale para quem colaborou sem autoria. Uma parte do nome basta quando só uma pessoa a tem, e o papel se escreve sem acento, pelo nome em inglês ou pelo começo ("revisao", "orientacao", "writing-review-editing"); "escrita" pergunta qual das duas.
- Cada papel dado ou retirado é um evento da origem do projeto (`papel`, `papel retirado`), com quem e quando, numa versão registrada: viaja com a cópia, aparece na importação e em `projeto origem`, e uma correção é um evento a mais. As versões 0.9.0 e 0.10.0 conservam esses eventos.
- `projeto papeis` lista as pessoas e os papéis; `--declaracao` dá o texto da declaração de contribuição, e `--ingles`, o mesmo em inglês, com os nomes do CRediT. Quem colaborou sem autoria vem por último, à parte.
- STU102, Contribuições: as pessoas, os papéis e a declaração, em português ou em inglês (`t`). STU108, os papéis de uma pessoa, agrupados (ideia e método, pesquisa, coordenação, escrita), com o que cada um quer dizer na linha de baixo. Na ficha do projeto (STU103), o campo Papéis (CRediT) leva às Contribuições; a ficha continua abrindo no título.
- Nada é pedido a quem não usar: sem papéis, a ficha diz "nenhum registrado; opcional", e nenhuma outra tela muda.

Pacote:

- Saem `AGENTS.md`, `CLAUDE.md` e os relatórios de verificação das versões passadas. As regras do código que valem para qualquer alteração passam a `docs/ARCHITECTURE.md`; as medidas de desempenho continuam na seção 10 do guia de design.

## 0.10.0 — Sigillum et Ordo

Assinatura das cópias:

- A cópia do projeto sai assinada pela chave SSH de quem exporta, pelo `ssh-keygen` (OpenSSH): a assinatura do manifesto, que traz o SHA-256 de cada arquivo e do histórico, vai dentro do `.studium` (`studium/manifesto.sig`). Assinar não cifra: qualquer pessoa abre, edita e repassa o projeto, e basta enviar o arquivo.
- A chave que assina entra na origem do projeto (`chaves`, só por acréscimo), numa versão registrada antes da cópia; a exportação registra na origem a impressão digital da chave, ou "sem assinatura".
- Quem recebe vê a assinatura conferida e como a chave é conhecida ali: a sua, conhecida, nova ou diferente da conhecida para o nome (STU008, `projeto confere`, a importação). A primeira cópia de uma chave a torna conhecida, como o `known_hosts` do SSH; STU026 e `chaves` as listam, `chave esquece` tira uma. Assinatura que não confere, ou de uma chave que não está na origem, é recusada; sem `ssh-keygen`, a cópia abre e diz que a assinatura não foi conferida.
- Qual chave: a escolhida na Configuração geral, ou a do Studium (`~/.ssh/id_ed25519_studium`), ou a padrão do sistema. Quem não tem cria a do Studium com uma tecla (`chave cria`), com senha opcional. `chave mostra`, `chave usa`.
- O Studium nunca vê uma senha: o `ssh-keygen` pergunta no terminal, que a interface empresta por um instante, ou o agente responde. Sem terminal, a exportação diz o que fazer.
- Sem o `ssh-keygen`, ou com um OpenSSH anterior ao 8.0 (que não tem `-Y`), a cópia sai sem assinatura e a recebida abre sem conferir: a exportação nunca falha por isso, e a tela inicial, STU020 e STU107 dizem o motivo. O instalador avisa quando falta o `ssh-keygen`.
- Cópias assinadas são do formato 2 do manifesto: a 0.9.0 pede para ser atualizada em vez de chamá-las danificadas. As sem assinatura continuam no formato 1, e a 0.9.0 as abre.
- Na origem, o evento `chave` (nome, impressão digital e tipo) é o registro da chave, e a lista `chaves` traz a chave pública inteira. A 0.9.0, que reescreve a origem sem a lista ao importar, não quebra mais a ida e volta de um projeto: a 0.10.0 lê a chave pelo evento e a próxima cópia assinada repõe a lista, numa versão própria.

Configuração geral:

- STU020 passa a ser a Configuração geral: identidade (com o e-mail), assinatura, edição, trabalho, aparência e espaço de trabalho numa tela, com campos de ação para o que não é configuração (criar a chave, listar as conhecidas, instalar as integrações dos editores, ajustar o FSRS, abrir a proteção e as cópias). `c` aparece no rodapé da tela inicial também em 80 colunas, e a tela inicial mostra a chave que assina e se o espaço é só do dono.
- Uma tabela única de configurações (`core/settings`): a tela, `config define` e `config mostra` a leem. `config define` valida o valor e aceita a forma escrita ("95 %", "monocromático"); `config mostra` lista tudo com o que cada uma faz.
- Configurações novas: `email` (o Unpaywall o usa quando `--email` não é dado), `chave`, `retencao` da Memoria (85, 90 ou 95 %), e na tela as que antes só existiam no arquivo, `caderno` e `simbolos`.
- O formulário ganha o campo de ação (`FormField::Action`), documentado no guia de design.

Correções:

- A mensagem de um manifesto ilegível não repete o ponto final.
- STU107: a coluna do SHA-256 das cópias gravadas mostra o começo da impressão digital, sem o espaço que a 0.9.0 deixava antes dele (o ponto separador ocupa dois bytes, e a conta era feita à mão).
- Os testes rodam num HOME próprio, com as variáveis XDG apagadas: uma ação alcançada por teclas ao acaso não instala nada fora da pasta do teste.

## 0.9.0 — Transitus et Origo

Cópia do projeto e origem:

- `projeto exporta` grava o projeto inteiro num arquivo `.studium` (tar com gzip, legível por qualquer `tar`): todos os arquivos, até as notas privadas, a agenda e o diário científico; o histórico de versões (`git bundle`); um manifesto com tamanho, SHA-256, data e versão de criação de cada arquivo. Cópias de editores, temporários e vínculos ficam de fora e são listados. STU107 (`x` em STU000, `X` em STU100).
- `projeto importa` e `projeto confere` leem a cópia inteira antes de tocar no espaço: nomes, vínculos, tamanhos, SHA-256, arquivos a mais ou a menos, o histórico (`fsck`), a origem contra o próprio histórico, o espaço livre e o identificador (`--como`). Uma recusa não deixa nada para trás. STU008 (`I` em STU000) lista as cópias recebidas.
- A origem do projeto, `.studium/origem.json` (0400): autoria original e data de criação que nunca mudam, coautorias que só se acrescentam (`projeto coautoria`), eventos de criação, adoção, exportação e importação. Cada versão registrada guarda a origem do momento, e a cadeia é conferida: uma origem alterada à mão é apontada (`projeto origem`, STU107) e a cópia é recusada até que volte a ser a registrada. Projetos anteriores ganham a origem a partir da ficha e do histórico.
- A ficha do projeto (STU103) mostra autoria original e criação como campos fixos; a visão geral, a autoria no alto. Documentos novos, o `#+AUTHOR` da composição e o `{{autor}}` da Praesentatio usam a autoria do projeto, e não o nome de quem usa a instância; as versões continuam assinadas por quem as faz. A ficha da nota diz quem a criou.
- A exportação diz a impressão digital SHA-256 da cópia, que a conferência repete: mandada por outro canal, ela prova que a cópia recebida é a que saiu.

Scriptorium, várias obras:

- Um projeto tem várias obras sobre os mesmos textos (`scriptorium composicao nova --tipo artigo --de manuscrito`), cada uma com a sua composição de `#+INCLUDE:` em `Scriptorium/Estrutura/`, o seu título e o seu tipo (`livro`, `artigo`, `texto`). STU147 lista as obras; `O` em STU143. `--obra` em todo comando de composição e na exportação. A auditoria confere cada obra pelo que ela é.

Diarium:

- Busca: `b` ou `/` em STU030 filtra por palavras (sem acento nem caixa) e campos (`etiqueta`, `formato`, `ano`, `de`, `ate`); a lista vira ENCONTRADAS e a leitura rápida desce até a palavra. `diario busca` no shell, com a linha de cada entrada.
- Trecho levado ao projeto: `diario leva` (STU033, `L` na leitura) faz da entrada, de uma seção ou de linhas uma nota privada do Acervo, com a bibliografia do projeto quando há citação e os blocos fechados. A nota guarda a entrada (`#+STUDIUM_DIARIO`, "Do Diarium" e `D` em STU122) e a entrada guarda a nota (`#+STUDIUM_LEVADO`, "Levada para" e `N` em STU035). Vim e Neovim: `:StudiumLevar`, também com as linhas marcadas; Emacs: `studium-take-to-project` (`C-c s L`), com a região.

Segurança, memória e privacidade:

- Sem login, por decisão: o espaço é de um usuário do sistema, e as permissões do sistema o protegem. Tudo que o Studium e os programas que ele chama criam nasce só do dono (máscara 077; 0600 e 0700). STU025 e `espaco verifica`, `protege` e `limpa` conferem a pasta, fecham o espaço a outros e removem os restos que nada guardam da pessoa (temporários de processos encerrados, cópias de editores); trocas do Vim, travas do Emacs e vínculos ficam, listados. A partida avisa quando a pasta está aberta.
- Temporários numa área privada (`$XDG_RUNTIME_DIR/studium` ou `~/.cache/studium`), apagados com o processo, também numa exceção; os de um processo que terminou mal são varridos na partida seguinte. A gravação atômica sincroniza também a pasta.
- Um erro grave não grava a imagem da memória em disco (`STUDIUM_DEPURA=1` permite). O Emacs e o Vim não fazem cópia de segurança nem desfazer persistente nos documentos do Studium (`studium-keep-backups`, `g:studium_manter_copias`); um documento retirado leva consigo as cópias do editor.
- Tetos para tudo que vem de fora: saída e erros dos programas chamados, colagem no terminal, sequências de escape, cópias (arquivos, nomes, tamanhos, total descomprimido), cache de figuras; a pilha de telas guarda as 48 mais recentes.
- Fuzzing dos leitores com libFuzzer (`tools/fuzz.sh`): JSON, cópia, manifesto e origem, Org, BibTeX e CSV, datas e filtros, texto, terminal. O leitor de JSON passa a recusar com o erro do programa.
- Correção, achada pelas teclas ao acaso sob AddressSanitizer: um nome do índice cuja tela não abria (um cartão num projeto sem cartões) fazia a busca recomeçar de si mesma até estourar a pilha.
- Os testes passam sob AddressSanitizer, UndefinedBehaviorSanitizer e Valgrind. Ver [docs/SEGURANCA.md](docs/SEGURANCA.md).

Desempenho:

- Sai o requisito de tamanho e de abertura instantânea: o C++ está pela eficiência do código. O CMake compila em `-O2`, sem a compilação por tamanho da 0.8.0; o instalador acrescenta a otimização no link. O tamanho do executável é medido e informado, sem limite.

## 0.8.0 — Diarium et Compositio

Diarium, escrita pessoal fora dos projetos:

- STU030 entradas, STU031 nova entrada, STU032 materiais dos projetos, STU035 leitura, STU036 agenda pessoal. `D` e `A` na tela inicial; `=030` de qualquer painel, sem fechar o projeto aberto.
- Em janelas de 30 linhas ou mais, STU030 mostra abaixo da lista a leitura rápida da entrada da linha, com as citações por extenso. A página de um dia aparece como "página do dia", sem repetir a data.
- Uma entrada Org por dia em `~/Studium/Diarium/AAAA/`, e outras com título no mesmo dia; formatos de diário, ensaio, conto, poema e texto livre. Pasta só do dono, sem Git: nada do diário entra em versões, exportações ou publicações.
- Referências e notas de todos os projetos entram numa entrada como Org comum: `[cite:@chave]` com a `#+BIBLIOGRAPHY` do projeto no cabeçalho, trechos de citação em bloco `QUOTE`, notas por link. A leitura escreve as citações por extenso; `C` (`diario completa`) acrescenta as bibliografias das citações escritas à mão.
- Agenda pessoal só com o diário: as entradas, com a barra do que se escreveu em cada dia, e as notas para uma data em `Diarium/Agenda/agenda.org`.
- Comandos `diario hoje`, `nova`, `lista`, `mostra`, `edita`, `materiais`, `insere`, `completa`, `retira`, `restaura` e `diario nota nova`, `lista`, `adia`, `remove`.
- Vim e Neovim: `:StudiumDiario`, e `:StudiumBiblioteca` numa entrada insere material de qualquer projeto. Emacs: `studium-diary` (`C-c s D`) e `studium-insert-material` nas entradas.

Scriptorium, formatos de texto e composição final:

- Formatos declarados no cabeçalho (`#+STUDIUM_FORMATO:`): texto livre, capítulo de livro, seção de artigo, entrada de diário, ensaio, conto, poema, resumo e conclusão. Cada um tem o seu esqueleto, conta o que importa (versos e estrofes, cenas) e tem lugar na obra: sem `--posicao`, o resumo entra no começo, a conclusão no fim e os demais antes da conclusão, na estrutura e na composição.
- Poemas conservam os versos, citações longas (`QUOTE`) entram quatro colunas e cenas (`-----`) são separadas por `·   ·   ·`, em todos os leitores: STU145, STU035, a leitura rápida das notas e a do diário.
- Estado do texto (`#+STUDIUM_ESTADO:`): em redação, em revisão, pronto. `S` e `F` em STU140 e STU143; comandos `scriptorium estado`, `formato` e `formatos`; campo Formato em STU141.
- STU143 passa a ser a composição final: o arquivo único `Scriptorium/Estrutura/manuscrito.org` é feito só de chamadas `#+INCLUDE:` (com `:lines` e `:minlevel`), que o Emacs e o Pandoc exportam como está; resumo e referências saem sem número (`:UNNUMBERED: t`), como pede a NBR 14724. Três zonas, como STU172: chamadas, auditoria e disponíveis. A auditoria avisa textos que não estão prontos, resumo depois do corpo, texto depois da conclusão, mistura de capítulos e seções, resumo fora da NBR 6028:2021 e chamadas desatualizadas.
- Comandos `scriptorium composicao intitula`, `grava` e `audita`; a lista de links da 0.7.0 continua sendo lida e vira chamadas na primeira mudança.

Memoria:

- `memoria ajusta` aproxima os parâmetros do FSRS-6 das revisões da pessoa, de todos os projetos: as estabilidades iniciais a partir de 8 revisões, os 21 parâmetros a partir de 64, como na implementação de referência, e só quando a previsão melhora. `memoria parametros` e `--padrao`; `A` em STU150, que mostra os parâmetros em uso.
- `memoria gera` cria cartões a partir de fichamentos: uma questão por seção com texto, um cartão por definição `- termo :: definição`. `M` na ficha bibliográfica (STU112). Linhas `#+MEMORIA:` também valem na Bibliotheca e já sabem a sua referência.
- Fidelidade ao FSRS-6 de referência: depois de um lapso, a estabilidade fica abaixo de S·e^(−w17·w18); no mesmo dia, ela não cai para bom e fácil.

Praesentatio:

- Citações e referências pelo estilo CSL da norma do projeto (STU116), com `pandoc --citeproc`, em Markdown, LaTeX, Beamer e HTML; a forma interna ABNT ou numérica fica de reserva. STU175 diz qual vale.
- Modelos de pauta: embutidos (defesa perante banca, qualificação, congresso) e os da instituição em `~/Studium/Templates/Praesentatio/`. Campo Modelo em STU171, que começa pelo modelo da instituição do projeto; `praesentatio modelos`, `modelo novo` (também a partir de um pacote) e `novo --modelo`.

Navegação e seriedade:

- Painéis do espaço de trabalho (STU0xx) sem projeto no cabeçalho e na linha de estado; sobre o Diarium, as teclas do projeto não agem e F3 volta ao painel de origem.
- Datas do diário olham para trás: `21/03` é o último 21 de março.
- O Diarium fala como o Notae: etiquetas, e não marcadores; são as do Org (`#+FILETAGS`), e `CAN-FD` vira `CAN_FD`.
- Correção: um parágrafo com recuo perdia o espaço depois de uma primeira palavra da largura do recuo.
- O código que roda uma vez por comando é compilado por tamanho, e o que desenha a tela continua em `-O2`, no CMake e no instalador: o executável caiu de 3,9 MB para 2,9 MB com os módulos novos.

## 0.7.0 — Memoria et Praesentatio

Memoria, consolidação e revisão espaçada:

- STU150 cartões, STU151 novo cartão, STU154 sessão de revisão, STU155 cartão com o histórico das avaliações.
- Cartões em Org: títulos de `Memoria/*.org` marcados com `:cartao:`, `:questao:` ou `:exercicio:`, e linhas `#+MEMORIA:` escritas dentro de Notae, Investigatio e Scriptorium, sem copiar a nota.
- Agendamento FSRS-6 com os parâmetros publicados e retenção desejada de 90 %. Notas 1 a 4; o cartão não lembrado volta ao fim da sessão. Vinte cartões novos por dia.
- O estado das revisões fica em `.studium/memoria_estado.json`; uma sessão registra uma única versão.
- STU100 e STU160 dizem, na linha de mensagem, quantos cartões há para hoje.
- Comandos `memoria novo`, `revisa`, `lista`, `avalia`, `mostra` e `remove`.

Praesentatio, comunicação científica:

- STU170 pacotes, STU171 novo pacote, STU172 composição e auditoria, STU175 prévia do texto final.
- Um pacote é uma pauta Org e um manifesto JSON. A data prevista é um prazo da própria pauta: a agenda a mostra e a move.
- Composição seletiva: objetivos e hipóteses, gráficos e tabelas de experimentos executados, textos e seções do Scriptorium, referências da Bibliotheca. Nunca uma pasta inteira.
- Auditoria que bloqueia a publicação: caminhos da máquina (no texto e nos metadados das figuras), notas privadas, especulação, `#+ANOMALIA:`, comentários internos, resultados não validados, figuras, citações e referências ausentes.
- Estados privado, revisão e publicado. Publicação congelada em `Praesentatio/publicados/<data>-<pacote>/`, somente leitura, com manifesto e SHA-256 de cada arquivo, em Markdown, LaTeX (relatório ou Beamer), PDF ou HTML.
- Comandos `praesentatio novo`, `lista`, `inclui`, `retira`, `audita`, `mostra`, `altera`, `promove`, `reabre`, `publica` e `remove`.

Continuidade, navegação e consistência:

- Uma tabela de painéis (`panel_names()`) serve o lançador, `=código`, `ir`, a ajuda e os testes; `App::build()` cria cada painel, e o subpainel abre sobre a lista do seu módulo.
- Rodapé em uma ordem só, com F1 e F3 sempre presentes; o título dos módulos diz o que eles guardam e nunca encosta no projeto nem no relógio.
- Contagens sem zeros, estados em minúsculas, formulários com as mesmas teclas e a mesma largura de rótulo, seções nos textos roláveis iguais às da tela.
- Sem `std::regex`, `std::filesystem` e streams: os padrões de Org, Markdown e LaTeX são lidos por `src/core/markup`. O executável caiu de 3,96 MB para 2,8 MB antes dos dois módulos novos, e tem 3,4 MB com eles.
- Formatação uniforme (`.clang-format`, `tools/formata.sh`) e compilação sem avisos. Otimização no link ligada por padrão, no CMake e no instalador: sem ela o executável passaria de 4 MB. `-DSTUDIUM_LTO=OFF` compila mais depressa durante o desenvolvimento.

## 0.6.0 — Investigatio e composição do manuscrito

- Investigatio: objetivos, hipóteses, protocolos, execução Python/Jupyter em subprocesso, registro de reprodução, resultados, diário e prazos.
- Scriptorium: biblioteca de materiais, criação múltipla, composição independente, leitor principal e exportação em formatos acadêmicos, integração de dados CSV experimentais.
- Emacs e Vim/Neovim: inserção de materiais no cursor do buffer.

## 0.5.0 — Scriptorium

- Estrutura do manuscrito, criação de seções, leitor compilado e sessão de transcrição A4/B5.
- Transclusões Org, figuras referenciadas, citações, progresso persistente e exportação limpa.

## 0.4.1 — Notae: rigor e rastreabilidade

- Estados epistêmicos explícitos e confirmação vinculada ao conteúdo.
- Âncoras com versão e SHA-256 da fonte, página PDF, parágrafo de texto e timestamp.
- Espelhos do Scriptorium verificáveis, sincronização explícita e exportação de trechos sem metadados internos reconhecidos.
- Versões nomeadas e restauração preservando a versão corrente.
- Índices vivos, captura rápida Alt+n e decisões metodológicas datadas.
- Execução Python/R e renderização LaTeX opcionais, isoladas por Bubblewrap; sem fallback fora da sandbox.
- Realce lexical no leitor Org/Markdown e guias contextuais atualizados.

## 0.4.0 — Notae

- Catálogo de notas com ficha, identificador estável, 17 tipos, etiquetas, filtros e arquivamento reversível.
- Conteúdo local em Org, Markdown e LaTeX com modelos; incorporação de documentos existentes sem alteração.
- Vínculos entre notas, backlinks, referências bibliográficas, histórico de criação/edição e diário por data.
- Tarefas, compromissos e prazos vinculados diretamente à Agenda Org, sem duplicar os dados.
- Chamadas por ID no manuscrito, expansão segura de trechos no mesmo formato e citação pela chave bibliográfica.
- Guias contextuais em todos os novos painéis; testes de persistência e integração.

## 0.3.2 — Bibliotheca: leitura e auditoria

- Consulta por PMID (PubMed), ISBN (Open Library) e arXiv (DOI/CSL JSON), apenas por identificadores exatos; sem buscador acadêmico.
- Complementação de campos vazios, preservando valores já inseridos; verificação do dígito ISBN e equivalência ISBN-10/13 na detecção de candidatos duplicados.
- Estado manual de leitura, com filtro, data e histórico; registros anteriores permanecem não informados.
- Consulta opcional Unpaywall pelo DOI já presente no acervo, sem download automático.
- STU117: auditoria local, somente leitura, de fontes, campos, duplicatas e chaves de citação reconhecidas nos manuscritos.
- Ajuda contextual dos painéis, inclusive histórico e estilos.

## 0.3.1 — Bibliotheca: aquisição e curadoria

- Consulta e importação por DOI: Crossref e negociação CSL JSON no resolvedor DOI, sem credencial; data e origem por campo.
- Extração de PDF local via Poppler, com complemento por DOI sob solicitação.
- Importação de BibTeX/BibLaTeX, RIS e CSL JSON, com arquivo original preservado, relatório, simulação e detecção de duplicatas.
- Registros sem fonte ficam pendentes; anexação posterior mantém a chave. Exportação inclui pendentes apenas com opção explícita.
- Filtros combináveis no catálogo e no CLI; última consulta e número de aberturas bem-sucedidas registradas.
- Acesso à web para metadados não altera a data bibliográfica de acesso à fonte.

## 0.3.0 — Bibliotheca

- Catálogo por projeto (STU110–STU114, STU116), com identidade visual da 0.2.0.
- Fonte obrigatória, cópias de arquivos, versões web e SHA-256.
- Metadados bibliográficos, etiquetas, prevenção de duplicatas e incorporação de registros legados com chave preservada.
- Retirada reversível, ocultação, linha do tempo e notas/ensaios vinculados no Notae.
- Exportação BibTeX, BibLaTeX, RIS, CSL JSON e bibliografia formatada via Pandoc; estilos CSL instaláveis por projeto.
- Consultas locais registradas separadamente do acesso efetivo à web; arquivos anteriores preservados.
- Documentação e testes específicos da Bibliotheca.

## 0.2.0

Reescrita em C++20, com novo design. Os arquivos em `~/Studium` continuam os mesmos.

- Interface de terminal institucional: painéis numerados, campos com pontilhado, coluna de operações, linha de comando permanente. Regras em `docs/DESIGN.md`.
- Tela do projeto com ficha, régua do tempo, calendário interativo, agenda, módulos e versões.
- Novo projeto com perguntas sobre natureza, vínculo, pesquisa, prazo e norma, e cronograma proposto.
- Agenda em Org: tarefas, reuniões, marcos, notas e entrega final.
- Registro de versões em um repositório Git local por projeto, refletido no calendário.
- Lançador de comandos na interface e os mesmos comandos no shell, com completar para bash, zsh e fish. `studium tcc` abre o projeto `tcc`; `=162` abre o painel de código STU162.
- Integrações com Emacs, Vim e Neovim, instaladas sem alterar a configuração da pessoa.
- Atualização automática da tela quando um arquivo muda fora do Studium.
- Os comandos da 0.1.1 continuam válidos.

Mudanças a observar:

- `project.json` passa ao formato 2 quando a ficha é gravada; a 0.1.1 não lê esse formato.
- Criar passou a ser `n`. As letras antigas, `a` (criar) e `o` (abrir), continuam valendo nos módulos e na tela inicial; na agenda, `a` adia.
- `i` (informações) deixou de existir: a versão está na linha de estado e na ajuda; o ambiente, em `studium diagnostico`.

## 0.1.1

Versão em Python, com Textual.
