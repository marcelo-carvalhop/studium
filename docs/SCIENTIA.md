# Scientia: execuções registradas e acervo conferido

A versão 0.17.0 trata do que sustenta uma afirmação científica no Studium: no Investigatio, o que cada execução teve, produziu e mostrou; na Bibliotheca, se cada fonte ainda é a que entrou, de onde veio cada metadado e o que mudou na literatura citada. O OCR (BIB-004) ficou para depois da 1.0, por decisão do mantenedor.

## Investigatio

### Manifesto de cada execução (INV-004)

Cada execução grava `execucoes/runNN/manifesto.json` (formato `studium-execucao`, versão 1), na mesma transação que o protocolo e os resultados. O manifesto registra:

| Campo | O que guarda |
|---|---|
| `entradas` | cada arquivo copiado para a execução: caminho, tamanho, SHA-256 e o instante do arquivo de origem |
| `saidas` | cada resultado publicado: caminho, tamanho e SHA-256 |
| `dependencias` | `requirements*.txt`, `pyproject.toml`, `environment.yml`, `Pipfile.lock`, `poetry.lock`, `uv.lock` encontrados entre as entradas |
| `interpretador` | o programa (com `~` no lugar da pasta pessoal) e a versão que ele declarou, perguntada dentro do isolamento |
| `git` | o commit do projeto e se havia alterações ainda não registradas |
| `sistema` | sistema, versão do núcleo e arquitetura |
| `protocolo` | o SHA-256 do protocolo no início, o pré-registro em vigor e se a análise é confirmatória |
| `parametros`, `semente`, `perfil`, `isolamento` | o que a execução recebeu e onde rodou |
| `inicio`, `fim`, `duracao_s`, `codigo_saida`, `situacao`, `erro` | como terminou |

O manifesto não guarda variáveis de ambiente, a pasta pessoal nem tokens. A semente fixa o gerador que o script usa; o manifesto diz que ela, sozinha, não garante o mesmo resultado em outra máquina ou versão das bibliotecas.

```sh
studium -p tcc investigatio execucao lista EXP01
studium -p tcc investigatio execucao mostra EXP01 run03 --json
```

### Resultados do experimento (INV-009)

Os resultados que o experimento mostra são os de uma execução, a ativa (`#+EXECUCAO_ATIVA:` no protocolo). O cabeçalho, os resultados canônicos e o manifesto trocam juntos, numa transação: uma falha no meio deixa o conjunto anterior inteiro. Uma execução que falha, é cancelada ou interrompida não muda os resultados; STU132 mostra a situação da última execução e, numa linha à parte, de qual execução são os resultados.

Os resultados ficam desatualizados quando uma entrada muda, entra ou sai da pasta do experimento depois da execução ativa, ou quando um resultado canônico é editado à mão. Isso aparece em STU132, em `investigatio execucao lista`, na auditoria da Praesentatio e em `investigatio vinculos confere`; nada é apagado.

Outra execução bem-sucedida se ativa explicitamente, com os arquivos da pasta dela conferidos contra o manifesto:

```sh
studium -p tcc investigatio execucao ativa EXP01 run02              # mostra o que entra e o que sai
studium -p tcc investigatio execucao ativa EXP01 run02 --confirmar
```

Um texto do Scriptorium pode usar o resultado vivo (`Investigatio/experimentos/exp01/estatisticas.csv`) ou o de uma execução (`Investigatio/experimentos/exp01/execucoes/run02/estatisticas.csv`); `investigatio vinculos confere` diz qual é qual, e quando a fixada não é a ativa.

### Resultados conferidos (INV-008)

Antes de publicar, a execução lê `resultados.json` (ou `estatisticas.csv`) e confere tipos e faixas. O formato novo é `studium-resultados`, versão 1:

```json
{"formato": "studium-resultados", "versao_formato": 1,
 "metricas": [{"metrica": "atraso", "unidade": "ms", "n": 30, "faltantes": 2,
               "media": 4.1, "desvio_padrao": 0.8, "mediana": 4.0, "iqr": 1.1,
               "metodo": "t de Welch", "p_valor": 0.031, "distribuicao": [3.9, 4.2]}]}
```

| Regra | Mensagem, com o arquivo e o lugar |
|---|---|
| números sem aspas, finitos; vazio ou `null` é o que não se calculou | `resultados.json, metricas[0].media: valor não finito` |
| `n` e `faltantes` inteiros, não negativos | `… n: 2,5 não é um número inteiro.` |
| com `n = 0`, nada a resumir; com `n = 1`, sem desvio padrão | `… n = 0: sem observações…` |
| desvio padrão e IQR não negativos; p-valor entre 0 e 1 | `… p_valor: 1,3 está fora de 0 a 1.` |
| um p-valor precisa de `metodo`, o teste que o produziu | `… precisa do teste que o produziu, em metodo.` |
| nomes de métrica não se repetem; até 500 métricas | `… “t” repete metricas[0].` |

Os arquivos sem `formato` (das versões 0.6 a 0.16) continuam lidos: um p-valor sem método é guardado e não aparece na tela; um valor não numérico da distribuição é deixado de fora, como antes. Na tela os números saem com vírgula decimal; nos arquivos, com ponto.

O Studium calcula estatísticas descritivas com convenções fixas, as mesmas do modelo de script: média por soma compensada, desvio padrão amostral (n − 1, em duas passagens), mediana dos valores ordenados, quartis por interpolação linear entre estatísticas de ordem (método inclusivo, o tipo 7 do R e o padrão do NumPy), IQR = Q3 − Q1; faltantes são contados e não entram.

### Protocolo por tipo de investigação (INV-001)

`investigatio experimento novo --tipo` escolhe as seções do protocolo: `bancada` (o padrão), `simulacao`, `secundaria`, `replicacao`, `qualitativo` e `teorico`. Um estudo qualitativo ou teórico nasce só com o protocolo, sem script, e não se executa. `investigatio protocolo confere EXP01` diz que seções o tipo pede e quais estão escritas; não pede ao estudo qualitativo uma tabela de variáveis.

### Variáveis e parâmetros (INV-003)

A seção “Variáveis e parâmetros” tem uma tabela Org:

```org
#+EXCLUI: taxa=1000 nos=2
* Variáveis e parâmetros
| variavel | valores   | unidade | papel        |
|----------+-----------+---------+--------------|
| taxa     | 500; 1000 | kbit/s  | independente |
| nos      | 2; 3      | nós     | controle     |
| atraso   |           | ms      | dependente   |
```

Cada execução recebe os parâmetros explicitamente (`--parametros "taxa=500;nos=3"`), conferidos antes de qualquer reserva: nome declarado, valor da lista, combinação não excluída, nenhuma escolha deixada em aberto. O script os lê em `parametros.json` (na pasta da execução, só para leitura), em `STUDIUM_PARAMETROS` (JSON) e em `STUDIUM_PARAM_TAXA`; o manifesto os registra.

### Lotes (INV-006)

```sh
studium -p tcc investigatio lote prever EXP01 --sementes 1,2,3
studium -p tcc investigatio lote inicia EXP01 --grade "taxa=500,1000" --repeticoes 3
studium -p tcc investigatio lote situacao EXP01 lote01
studium -p tcc investigatio lote pausa EXP01 lote01
studium -p tcc investigatio lote retoma EXP01 lote01
studium -p tcc investigatio lote cancela EXP01 lote01 --confirmar
```

Um lote é a grade dos valores (todos os do protocolo, ou os de `--grade`), menos as combinações excluídas, vezes as sementes; sem `--sementes`, a repetição k usa a semente do protocolo mais k − 1. A prévia lista cada item com os parâmetros e a semente, e diz as entradas que cada execução copia e o espaço estimado, pelas entradas e pelas saídas da última execução. Um lote de mais de 50 execuções só começa com `--confirmar`; o limite é 1.000. Os itens rodam um de cada vez, pelo mesmo executor isolado, num processo que não depende da tela. A falha de um item fica com ele (`--para-na-falha` pausa o lote); a pausa e o cancelamento valem entre itens; ao retomar, o que terminou não se repete e o que foi cortado roda de novo. As execuções de um lote não trocam os resultados do experimento: escolhe-se depois a que será ativa.

### Comparação (INV-007)

`investigatio execucao compara EXP01 run02 run03` põe lado a lado situação, parâmetros, semente, interpretador, protocolo, pré-registro, análise, commit, sistema, o SHA-256 de cada entrada e de cada arquivo de dependências, e as métricas pelo nome: n, média, desvio padrão, mediana, IQR, p (com o teste) e a distribuição (quantos valores, o mínimo e o máximo), cada valor com a unidade. Nada é preenchido: "ausente" diz que a execução não tem a métrica, "indefinido" que a tem sem aquele valor, e a linha fica "incompleto". Unidades diferentes, ou p-valores de testes diferentes, ficam "não comparável"; um n diferente é dito ao lado de "difere". Resultados que não se leem são ditos na mensagem, com o motivo. `--formato csv` ou `org` grava em `Investigatio/Exportacoes`. A comparação não conclui sobre as hipóteses.

### Pré-registro e emendas (INV-002)

`investigatio protocolo congela EXP01` guarda o protocolo como está em `exp01/preregistros/p01.org`, só para leitura, com o SHA-256 em `preregistros/registro.json`, e escreve `#+PREREGISTRO: p01` no protocolo. Pede o plano de análise e, quando o tipo os tem, os critérios de decisão. Uma mudança depois é uma emenda, com a justificativa e o momento:

```sh
studium -p tcc investigatio protocolo emenda EXP01 "Troca do teste pela distribuição observada" --momento depois
studium -p tcc investigatio protocolo historico EXP01
```

Cada execução registra a versão em vigor e se a análise é **confirmatória** (o plano e os critérios são os da versão congelada, feita antes dos resultados) ou **exploratória** (sem pré-registro, plano mudado, ou emenda feita depois de ver resultados). Um arquivo congelado alterado aparece no histórico e na conferência.

### Ambiente (INV-005)

`investigatio ambiente confere EXP01` pergunta ao interpretador declarado a versão, se é um ambiente virtual e que versão de cada pacote de `requirements*.txt` está instalada, sem instalar nada e sem rede; num notebook, confere o `nbconvert`. A pergunta roda dentro do isolamento; num projeto recebido, sem isolamento, só com `--confirmar`.

### Resultados negativos e limitações (INV-010)

O diário científico separa o que registra: `--tipo observacao`, `anomalia`, `imprevisto` (condição não prevista), `falha` (falha de procedimento), `negativo` (resultado válido que não sustenta a hipótese) e `limitacao`. Uma falha da execução é outra coisa: fica na execução. A hipótese ganha a situação `não corroborada`. A auditoria da Praesentatio avisa das anomalias, limitações e resultados negativos dos experimentos que o pacote usa.

### Pacote reproduzível (INV-011)

`investigatio pacote EXP01` lista o que entraria; com `--confirmar` grava `Investigatio/Pacotes/exp01-run03.tar`: o protocolo, os pré-registros íntegros, o manifesto, os parâmetros, as entradas e as saídas da execução, um LEIA-ME com o ambiente e o comando que repete a execução, e `SHA256SUMS`. O registro da saída do programa nunca entra; os arquivos de `#+DADOS_RESTRITOS:` ficam de fora, e `--sem-dados` deixa só o código. Um pacote existente não é sobrescrito.

### Vínculos (INV-012)

`investigatio hipotese evidencia H01 @lamport1978` (ou `nota:<id>`) liga a hipótese à evidência; `investigatio vinculos confere` diz se cada vínculo está vivo: referências retiradas ou com situação editorial, notas que saíram, hipóteses de experimentos, resultados desatualizados e os resultados que os textos usam, vivos ou fixados.

## Bibliotheca

### Fontes conferidas (BIB-006)

Cada versão de cada fonte é conferida pelo SHA-256 da ficha: na auditoria, ao abrir (`s` em STU112, `referencia fonte`) e em `referencia fontes confere`. A situação é íntegra, ausente, alterada ou ilegível; a ficha mostra cada versão com a sua. Uma fonte que mudou abre como está no disco, com o aviso na linha de mensagem (“Fonte alterada desde a incorporação: referencia fontes confere lamport1978.”), e a consulta fica registrada. Nada atualiza um SHA-256 registrado nem retira a referência. Uma nota ancorada a uma versão que mudou ou saiu aparece como âncora inválida. Para não ler de novo arquivos que não mudaram, as somas ficam num cache descartável (`~/.cache/studium/fontes`), pela identidade do arquivo.

Uma versão que mudou ou saiu volta de uma cópia de segurança, conferida pelo SHA-256; o que estava no lugar fica ao lado, com `.alterada-AAAA-MM-DD`:

```sh
studium -p tcc referencia recupera lamport1978 --versao 0001 --copia ~/Copias/studium-backup-2027-03-20.tar.gz
```

### Consultas guardadas (BIB-010)

As consultas de DOI, PMID, ISBN, arXiv e Unpaywall ficam em `~/.cache/studium/bibliografia`, pelo tipo e pelo identificador normalizado, com o provedor e o instante; o e-mail do Unpaywall não é guardado. Uma consulta pedida usa a guardada enquanto ela vale (90 dias para metadados, 7 para acesso aberto, em STU020); vencida, vai à rede, e se a rede falhar usa a guardada, dizendo a idade. `--atualiza` consulta de novo; `--sem-rede` usa só o cache. Nada consulta por conta própria: abrir telas, o projeto ou a Bibliotheca não chama a rede. Só respostas encontradas se guardam. As falhas se distinguem: não encontrado (404), consultas limitadas (429), outro estado HTTP, sem resposta em 15 s, sem rede, TLS, resposta grande demais, JSON inválido. `referencia cache situacao` e `referencia cache limpa --confirmar`; o acervo não muda.

Os estilos CSL usados nas exportações são só os instalados no projeto; a exportação diz o SHA-256 do estilo.

### Origem de cada campo (BIB-003)

A ficha e `referencia proveniencia <chave>` dizem, campo a campo, de onde veio o valor (manual, declarado, o provedor com o identificador consultado e a data) e o que a pessoa fez: conferido, extraído e a conferir, ou divergente. Uma consulta preenche só os campos vazios; o que difere do que a ficha já tem fica ao lado, e a pessoa decide com `referencia aceita`, `recusa` ou `confirma`. Uma alteração à mão marca o campo como manual.

### Duplicatas e fusão (BIB-002)

`referencia duplicatas` lista os pares que coincidem num identificador, no SHA-256 de uma fonte ou em título, autoria e ano. `referencia funde <principal> <outra>` mostra os campos lado a lado; com `--campos` a pessoa escolhe o que vem da outra; com `--confirmar` a outra fica incorporada: as notas, as fontes, o histórico e as citações dela continuam, e `referencias.bib` ganha uma entrada com a chave antiga. `referencia separa <outra> --confirmar` desfaz, devolvendo à principal o que ela tinha. Nada se funde sozinho.

### Situação editorial (BIB-008)

`referencia editorial <chave> retratacao --fonte <url> --data 2026-05-02` registra correção, errata, retratação, expressão de preocupação ou versão substituída, sempre com a fonte. `referencia editorial consulta <chave>` pergunta ao Crossref os avisos que atualizam a obra e só registra com `--registra`; nenhuma resposta não quer dizer que não haja aviso. A situação aparece na ficha, na auditoria da Bibliotheca, na auditoria da composição final (STU143) e na da Praesentatio, sempre que a referência é citada; nada é retirado nem reescrito.

### Curadoria e catálogo em escala (BIB-009)

`referencia curadoria` reúne o que precisa de conferência: fontes, divergências, campos extraídos, metadados incompletos, situação editorial e duplicatas; `--tipo` escolhe uma. `referencia lista` ganha `--ordem`, `--decrescente`, `--limite` e `--pagina`, `--incompletas` e `--editorial`, combinados com os filtros de antes. `referencia auditoria` aceita o escopo da exportação (`--chaves`, `--etiqueta`, `--citadas`, `--documento`, `--obra`, `--autor`, `--ano`, `--tipo`, `--leitura`) e diz quantas referências ele tem. Ao voltar da ficha (F3), o catálogo está com o mesmo filtro e na mesma linha. Com 5.000 referências, a lista leva 0,14 s; a auditoria, 0,28 s; a curadoria, 0,22 s.

### Exportação seletiva (BIB-007)

`referencia exporta` escolhe o que leva: `--chaves`, `--etiqueta`, os filtros do catálogo, `--citadas` (nos textos do Scriptorium), `--documento` ou `--obra`. A mensagem diz o que ficou de fora e por quê (retiradas, sem fonte, chaves citadas fora do catálogo) e os campos que o formato não guarda (RIS e CSL JSON). Uma referência incorporada citada sai pela principal. Caminhos, anexos e notas nunca saem. O CSL JSON exportado lê-se de volta pelo próprio Studium (`referencia importa`), sem Pandoc.

### Matriz de literatura (BIB-001)

```sh
studium -p tcc matriz nova "Revisão CAN FD" --colunas "Tema;Método;Resultados;Limitações"
studium -p tcc matriz inclui revisao-can-fd lamport1978 davis2007
studium -p tcc matriz define revisao-can-fd lamport1978 tema "Relógios lógicos"
studium -p tcc matriz define revisao-can-fd lamport1978 resultados --nota 7f3c
studium -p tcc matriz mostra revisao-can-fd --filtro "tema=relógio" --ordem tema
studium -p tcc matriz exporta revisao-can-fd latex
```

As linhas são referências do catálogo, incluídas uma a uma, na ordem da inclusão. As colunas são da pessoa; cada célula tem uma linha de até 500 caracteres, e o texto longo vai numa nota, ligada como evidência. Nenhuma célula é preenchida pelo programa. Uma referência retirada do catálogo, ou tirada da matriz, guarda o que foi escrito. A matriz fica em `Bibliotheca/Matrizes/<id>.json` e se exporta em CSV, Org e LaTeX.

### Capturas com recursos (BIB-005)

Uma captura web guarda a página como veio e, ao lado, `Fontes/NNNN-recursos/pagina.html`: uma cópia que aponta para as folhas de estilo, imagens e mídias trazidas (até 40, 8 MB cada, 32 MB juntas), sob uma política de segurança que não deixa o navegador buscar mais nada. Scripts e links nunca são trazidos. A versão registra a URL final, o tipo, cada recurso com o SHA-256, os que faltaram e por quê, e se a captura é parcial; abrir a fonte abre essa cópia. Recapturar é sempre um pedido da pessoa, e as versões anteriores ficam.

## Voltar à 0.16.0

Os projetos abrem. A 0.16.0 ignora os manifestos, os lotes, os pré-registros, as matrizes, o cache, a situação editorial, a fusão e as divergências; ela lê `#+EXECUCAO_ATIVA` como um cabeçalho qualquer. Os resultados no formato novo têm os campos de antes. Uma referência incorporada aparece como uma referência ativa.

## Rastreabilidade da Scientia

| Requisito | Prioridade | Situação | Teste |
|---|---|---|---|
| INV-001 | P2 | feito | inv_001_002_protocolo_e_preregistro |
| INV-002 | P2 | feito | inv_001_002_protocolo_e_preregistro |
| INV-003 | P2 | feito | inv_003_006_007_parametros_lote_e_comparacao |
| INV-004 | P1 | feito | inv_004_009_manifesto_e_execucao_ativa |
| INV-005 | P2 | feito, para Python | inv_005_ambiente_conferido |
| INV-006 | P2 | feito, uma execução de cada vez | inv_003_006_007_parametros_lote_e_comparacao |
| INV-007 | P2 | feito | inv_003_006_007_parametros_lote_e_comparacao |
| INV-008 | P1 | feito | inv_008_resultados_validados, inv_008_estatistica_de_referencia |
| INV-009 | P0 | feito | inv_004_009_manifesto_e_execucao_ativa, int_008_resultados_com_o_protocolo |
| INV-010 | P2 | feito | inv_010_resultados_negativos_e_limitacoes |
| INV-011 | P2 | feito | inv_011_pacote_reproduzivel |
| INV-012 | P2 | feito | inv_012_vinculos_entre_modulos |
| BIB-001 | P2 | feito, por comandos | bib_001_matriz_de_literatura |
| BIB-002 | P2 | feito | bib_002_fusao_e_reversao |
| BIB-003 | P2 | feito | bib_003_proveniencia_e_divergencias |
| BIB-004 | P3 | para depois da 1.0 | — |
| BIB-005 | P2 | feito | bib_005_captura_com_recursos |
| BIB-006 | P1 | feito | bib_006_fontes_conferidas |
| BIB-007 | P2 | feito | bib_007_exportacao_seletiva |
| BIB-008 | P2 | feito | bib_008_situacao_editorial |
| BIB-009 | P2 | feito | bib_009_curadoria_e_catalogo |
| BIB-010 | P1 | feito | bib_010_cache_e_erros |
