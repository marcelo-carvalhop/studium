# 0.18.0 — Eruditio

O conhecimento que se forma e se conserva: notas ligadas por identificadores permanentes, com relações que a pessoa escreve e uma conferência do que se quebrou; a revisão espaçada validada contra a referência e contra o próprio histórico; a agenda que planeja e acompanha, em Org; e o diário com revisões, índice pessoal, coleções e exportação. Os projetos não mudam de formato: espaços das versões 0.6.0 a 0.17.0 abrem sem conversão, e o que a 0.18.0 acrescenta são campos e propriedades novos, que as versões anteriores ignoram.

Os detalhes estão em [NOTAE.md](../modulos/NOTAE.md), [MEMORIA.md](../modulos/MEMORIA.md), [AGENDA.md](../modulos/AGENDA.md) e [DIARIUM.md](../modulos/DIARIUM.md).

## Rastreabilidade

| ID | Prioridade | Situação | Onde | Teste |
|---|---|---|---|---|
| NOT-001 | P1 | feito | `core/notae_conhecimento` (`link_table`), STU127, `notae vinculos`, `notae move` | `not_001_vinculos_nos_dois_sentidos_e_mover` |
| NOT-002 | P1 | feito | `notae vinculos confere`, `notae vinculos corrige`, `notae independente` | `not_002_auditoria_de_vinculos` |
| NOT-003 | P2 | feito | `notae relaciona`, `notae relacoes`, campo `relations` | `not_003_relacoes_tipadas` |
| NOT-004 | P2 | feito | `notae versao compara`, `--motivo`, `notas` no manifesto do espelho, `base/diff` | `not_004_versoes_comparadas_e_espelhos`, `not_004_diferenca_de_linhas` |
| NOT-005 | P2 | feito | `Templates/Notae`, `notae modelos`, `notae modelo copia`, `--modelo`, tipo metodologia | `not_005_modelos_da_pessoa` |
| NOT-006 | P2 | feito | `notae revisao`, `notae indice grupos` | `not_006_fila_de_revisao_epistemica` |
| NOT-007 | P2 | feito | captura com `--origem` e fichamento, Alt+n com a origem, decisões com alternativas e prazo, `notae decisoes` | `not_007_captura_e_decisoes` |
| MEM-001 | P1 | feito | `core/fsrs`, referência py-fsrs 6.3.4 em `tests/fixtures/fsrs` | `mem_001_fsrs6_contra_a_referencia`, `mem_001_estado_gravado_sem_arredondar` |
| MEM-002 | P1 | feito | identidade e histórico dos cartões, `memoria recomeca` | `mem_002_identidade_e_historico` |
| MEM-003 | P2 | feito | `memoria suspende`, `memoria retoma`, esquecidos (`lapsos`) | `mem_003_suspensao_e_esquecidos` |
| MEM-004 | P2 | feito | lacunas (`#+MEMORIA_LACUNAS:`) | `mem_004_lacunas` |
| MEM-005 | P2 | feito | `memoria exporta anki`, `memoria importa` | `mem_005_anki_ida_e_volta` |
| MEM-006 | P2 | feito | `memoria estatistica`, `memoria plano` | `mem_006_estatistica_e_plano` |
| MEM-007 | P2 | feito | ajuste validado no tempo, cancelável | `mem_007_ajuste_validado` |
| AGE-001 | P2 | feito | séries com exceções, ocorrência ou série, fins de mês | `age_001_series_excecoes_e_fins_de_mes` |
| AGE-002 | P2 | feito | `agenda depende`, `agenda dependencias`, `agenda impacto` | `age_002_dependencias_e_ciclos` |
| AGE-003 | P2 | feito | STU164, `ui::gantt_ruler`, `ui::gantt_bar`, `agenda cronograma` | `age_003_cronograma_em_tres_tamanhos` |
| AGE-004 | P2 | feito | `agenda tempo …`, `Agenda/tempo.org` | `age_004_sessoes_de_trabalho` |
| AGE-005 | P2 | feito | STU165, `agenda semana` | `age_005_semana_com_serie_marco_e_entrega` |
| AGE-006 | P2 | feito | `:BASE_DATA:`, replanejamentos no `:LOGBOOK:`, `agenda base`, `agenda real`, `agenda desvios` | `age_006_linha_de_base_e_desvios` |
| AGE-007 | P2 | feito | `core/agenda_ical`, `base/fuso` | `age_007_icalendar_ida_e_volta` |
| AGE-008 | P2 | feito | `agenda caminho`, `agenda replaneja` | `age_008_caminho_critico_e_replanejamento` |
| DIA-001 | P2 | feito | `diario revisao`, filtros de período | `dia_001_periodos_e_revisoes` |
| DIA-002 | P2 | feito | índice pessoal, `diario relaciona` | `dia_002_indice_pessoal_e_relacoes` |
| DIA-003 | P2 | feito | coleções | `dia_003_colecoes` |
| DIA-004 | P2 | feito | `diario exporta`, `diario backup`, `diario leva --confirmar` | `dia_004_exportacao_e_backup_do_diario` |

## Decisões

- Toda ligação entre notas é por identificador; nada é inferido do texto. Uma relação tem motivo obrigatório e fica na nota que a escreveu; o outro lado a lê ao contrário.
- Mover uma nota é uma transação: o texto novo, o registro e todos os links para ela, ou nada; o arquivo antigo só sai depois.
- Os modelos de nota são texto com campos trocados como texto; nenhum modelo é executado, e um modelo inválido não cria nada.
- A fila de revisão epistêmica só lista: a classificação é sempre da pessoa.
- O piso de estabilidade do FSRS passou de 0,01 para 0,001, o da referência; o intervalo depois de "errei" continua no mesmo dia, de propósito.
- As séries seguem o Org: a entrada é a próxima ocorrência e as seguintes são calculadas, nunca gravadas. Exceções e o fim da série são propriedades que o Emacs não conhece.
- Dependências são de término a início, em `:BLOCKER:`, como o `org-depend`. O caminho crítico usa dias inclusivos, corridos ou úteis, sem feriados; nenhuma data muda sem `--confirmar` e motivo.
- O tempo dedicado é o que a pessoa registra em `CLOCK:`; uma sessão aberta não conta até ser encerrada.
- A linha de base é escrita uma vez, na primeira mudança de data ou com `agenda base`, e nunca reescrita.
- iCalendar só em arquivos locais; horários exportados sem fuso; fusos importados pela base do próprio sistema.

## Limitações

- O Emacs não mostra as exceções de uma série nem respeita `:REPETE_ATE:`; o Studium, sim.
- Do `RRULE`, só `FREQ`, `INTERVAL`, `UNTIL`, `COUNT` e o que repete a própria data são entendidos; o resto é dito e fica de fora.
- O caminho crítico não conhece feriados nem recursos; é uma estimativa feita de estimativas.
- O cronograma não edita datas: a mudança é um comando, com prévia.
