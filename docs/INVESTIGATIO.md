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
studium -p tcc investigatio hipotese estado H01 "em aberto"
```

A classificação epistêmica é humana: o programa não conclui que uma hipótese é corroborada com base em um p-valor. Datas de prazo são sincronizadas com a Agenda na interface e por `investigatio agenda sincroniza`.

## Arquivos e reprodução

`Investigatio/hipoteses.org` contém objetivos Oxx e hipóteses Hxx. Cada protocolo `Investigatio/experimentos/exp01.org` acompanha uma pasta `exp01/` com o script, dados, notebook e resultados.

O template Python usa a biblioteca padrão e espera **dados reais** em `entrada.csv` com coluna `valor`. A execução requer python3; o notebook requer Jupyter e nbconvert no ambiente Python escolhido. JupyterLab é necessário somente para abrir o notebook. Para NumPy, pandas, SciPy e Matplotlib, instale-os no ambiente virtual do próprio experimento conforme as necessidades científicas. Não são dependências do executável C++.

Resultados aceitos: `estatisticas.csv` com campos `metrica,media,desvio_padrao,mediana,iqr,p_valor` ou `resultados.json` com a lista `metricas` e esses mesmos campos, mais `distribuicao` (lista numérica opcional). Um p-valor vazio significa que nenhum teste inferencial foi especificado. Gráficos PNG/SVG e arquivos canônicos são publicados somente após execução bem-sucedida. Guarde entradas gráficas em uma subpasta para distingui-las dos gráficos de saída.

Cada execução conserva uma cópia dos arquivos de entrada, o log e os artefatos em `execucoes/run01/`, registra SHA-256, seed, HEAD Git e versão do Python no protocolo. O processo é independente da TUI. No shell, `--aguardar` fornece o código de sucesso/falha. **Execute somente código local confiável:** o subprocesso não é uma sandbox; tem as permissões do usuário. Se ocorrer uma interrupção abrupta, confirme que não há processo em execução antes de remover manualmente o marcador `.execucao`.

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
