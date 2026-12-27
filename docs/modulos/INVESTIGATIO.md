# Investigatio — investigação científica e experimentos

## Painéis

- STU130: painel geral. Tab alterna hipóteses/objetivos e experimentos; F2 cria registro, Enter lê ficha, F4 edita script, x executa, F6 registra versão, d/r com Enter retiram/restauram. D abre diário; P abre o navegador de arquivos.
- STU131: formulário. Natureza: objetivo, hipótese ou experimento. Vínculo O01 ou H01.
- STU132: protocolo, métricas, artefatos. Tab alterna tabelas; o/Enter abre artefato; x executa; F4 edita protocolo; E edita código; l abre leitura do protocolo, D diário.
- STU135: diário científico; n registra observação, F4 edita. Os quatro painéis têm F1 (ajuda).

## Fluxo mínimo

```sh
studium -p tcc investigatio objetivo novo "Caracterizar desvio de relógio"
studium -p tcc investigatio hipotese nova "O desvio permanece limitado" --objetivo O01
studium -p tcc investigatio experimento novo "Medição CAN FD" --hipotese H01 --prazo 2027-04-15 --seed 42
studium -p tcc investigatio experimento roda EXP01
studium -p tcc investigatio experimento lista --json
studium -p tcc investigatio diario registra "Recalibrar o instrumento" --experimento EXP01 --anomalia
studium -p tcc investigatio hipotese estado H01 "em aberto"   # ou corroborada, "não corroborada", refutada
```

Desde a 0.17.0: `--tipo` escolhe o protocolo (bancada, simulacao, secundaria, replicacao, qualitativo, teorico); `--parametros` dá os parâmetros de uma execução; `investigatio lote`, `investigatio execucao lista|mostra|compara|ativa`, `investigatio protocolo congela|emenda|confere|historico`, `investigatio ambiente confere`, `investigatio pacote` e `investigatio vinculos confere` estão em [SCIENTIA.md](../requisitos/SCIENTIA.md). O diário registra `--tipo observacao`, `anomalia`, `imprevisto`, `falha`, `negativo` ou `limitacao`.

A classificação epistêmica é humana: o programa não conclui que uma hipótese é corroborada com base em um p-valor. Datas de prazo são sincronizadas com a Agenda na interface e por `investigatio agenda sincroniza`.

## Arquivos e reprodução

`Investigatio/hipoteses.org` contém objetivos Oxx e hipóteses Hxx. Cada protocolo `Investigatio/experimentos/exp01.org` acompanha uma pasta `exp01/` com o script, dados, notebook e resultados.

O template Python usa a biblioteca padrão e espera **dados reais** em `entrada.csv` com coluna `valor`. A execução requer python3; o notebook requer Jupyter e nbconvert no ambiente Python escolhido. JupyterLab é necessário somente para abrir o notebook. Para NumPy, pandas, SciPy e Matplotlib, instale-os no ambiente virtual do próprio experimento conforme as necessidades científicas. Não são dependências do executável C++.

Resultados aceitos: `resultados.json` no formato `studium-resultados` (versão 1), com a lista `metricas` e, em cada uma, `metrica`, `unidade`, `n`, `faltantes`, `media`, `desvio_padrao`, `mediana`, `iqr`, `metodo`, `p_valor` e `distribuicao`; ou `estatisticas.csv` com essas colunas. Os arquivos sem `formato`, das versões anteriores, continuam lidos. Os resultados são conferidos antes de publicar: um p-valor fora de 0 a 1, um p-valor sem o `metodo` que o produziu, um desvio padrão com n = 1 ou um valor não finito fazem a execução falhar, com o arquivo e o lugar na mensagem. Um p-valor vazio significa que nenhum teste inferencial foi especificado. As regras e as convenções da estatística estão em [SCIENTIA.md](../requisitos/SCIENTIA.md). Gráficos PNG/SVG e arquivos canônicos são publicados somente após execução bem-sucedida. Guarde entradas gráficas em uma subpasta para distingui-las dos gráficos de saída.

Cada execução conserva uma cópia dos arquivos de entrada, o log, os artefatos, o seu estado e o manifesto em `execucoes/run01/`, e registra SHA-256, seed, HEAD Git, versão do Python e o perfil no protocolo. Os resultados do experimento são os da execução ativa (`#+EXECUCAO_ATIVA:`), trocados com o protocolo numa transação; uma execução que falha não os muda (0.17.0). O processo é independente da TUI. No shell, `--aguardar` fornece o código de sucesso/falha.

**Isolada por padrão (0.15.0).** A execução roda dentro do Bubblewrap: sem rede, sem a pasta pessoal, sem o agente SSH e sem os outros projetos, com o sistema e as entradas copiadas somente para leitura; só a pasta da execução se escreve. Um interpretador fora de `/usr` (um ambiente virtual) e os pacotes de `~/.local/lib` são vistos, somente para leitura. Limites: 2 horas de parede e de processador, memória, tamanho de arquivo, processos e descritores, e 4 GB ou 20 mil arquivos de saída; passou disso, ou deixou um vínculo na pasta, a execução falha sem publicar nada, e o último resultado bom continua no lugar.

Um experimento que precise da rede, de um dispositivo ou de algo fora da pasta dele roda no **perfil local**: `investigatio experimento roda EXP01 --local`, com as permissões da pessoa e os mesmos limites de tempo e recursos; num projeto que veio de uma cópia, pede também `--confirmar`. Sem o Bubblewrap (`sudo apt install bubblewrap`), ou num sistema que não o deixa isolar, só o perfil local roda, e a mensagem diz por quê.

**Acompanhar e cancelar.** `=010` (ou `studium tarefas lista`) mostra as execuções em curso, as que terminaram e as órfãs (a reserva `.execucao` ficou, e o processo dela já não existe). `investigatio experimento cancela EXP01 --confirmar`, `tarefas cancela tcc/EXP01/run03 --confirmar` ou `x` em STU010 encerram a execução e o que ela começou, sem publicar nada; numa órfã, só registram que ela foi interrompida e soltam a reserva. Quando o programa já terminou e os resultados estão entrando no projeto, a execução diz "publicando", e o cancelamento espera essa etapa acabar. Não é preciso remover o marcador `.execucao` à mão.

Integração com Scriptorium:

```org
#+TRANSCLUIR: Investigatio/experimentos/exp01/estatisticas.csv

#+CAPTION: Distribuição observada
#+LABEL: fig:distribuicao
[[file:../Investigatio/experimentos/exp01/grafico.svg]]
```

No protocolo use links Org para notas e citações `@chave_bib`. A atualização dos arquivos salvos é observada pelo mecanismo de atualização de projeto. As versões exigem Git habilitado no projeto; as retiradas preservam arquivos e resultados.

## Com a Memoria e a Praesentatio

Uma linha `#+MEMORIA: pergunta :: resposta` no protocolo cria um cartão de revisão, com o protocolo como origem. Gráficos e tabelas de experimentos **executados** podem entrar num pacote da Praesentatio (`praesentatio inclui <pacote> exp01/grafico.svg`); de experimentos não executados, a auditoria bloqueia. Uma anomalia registrada no diário para o experimento aparece como aviso na auditoria do pacote, para que a limitação acompanhe o resultado.
