# Contratos transversais de base e core

Leia junto com [ARCHITECTURE](ARCHITECTURE.md), [INTEGRIDADE](requisitos/INTEGRIDADE.md)
e [SEGURANCA](SEGURANCA.md). Este documento complementa os contratos dos
cabeçalhos; não substitui a especificação individual dos formatos de dados.

| Camada/API | Pré-condição e invariantes | Falha e recuperação |
|---|---|---|
| base/files: load, load_for_change | Leitura completa e tipada; vazio válido não equivale a erro. Respeitar limite de bytes e caminhos autorizados. | Arquivo ilegível ou alterado durante a leitura não autoriza regravação. |
| base/files: safe, load_beneath | Caminho relativo dentro da raiz. Não admitir caminho absoluto, .., NUL ou link simbólico de fuga. Abrir por descritores quando disponível. | Recusar o caminho; auditorias registram o achado sem ler conteúdo externo. |
| base/files: write_atomic, replace, write_new, copy_verified | Temporário e destino no mesmo sistema de arquivos; sincronizar e conferir. Replace usa versão observada. Nome de destino exclusivo não pode substituir o existente. | Antes de publicação, preservar anterior. Após publicação, reportar sincronização não confirmada. Conflito conserva as duas versões; não automatizar merge. Fallback em mídia sem primitiva atômica tem garantias mais limitadas (ADR-002). |
| base/files: WriteLock, Temporary | Lock reentrante impede dois escritores Studium no espaço; não bloqueia editores externos. Temporários comuns possuem nome com PID; tutorial tem diretório persistente separado. | Lock termina com processo; recuperar diário antes de nova escrita; não remover conflito como lixo. |
| base/transaction | Operações de múltiplos arquivos possuem estado recuperável, etapas e escopo; não escrever sobre transação pendente. | Conferir registro; só concluir/desfazer conforme recuperação explícita. |
| base/process | Argumentos são vetor, não comando concatenado de shell. Limite de saída, timeout e grupo de processo. Isolamento quando necessário. | Código e razão distinguem timeout, sinal, cancelamento e não iniciado; não publicar resultado incompleto. |
| base/json, text, date, csv | Parsers tratam conteúdo editável como entrada não confiável; UI conta colunas de exibição. | Erro tipado e limites de recursos; não inventar valor ausente nem reescrever fonte ilegível. |
| core/workspace, settings | Projetos independentes da interface; esquema desconhecido não é convertido silenciosamente. Configuração inválida usa padrão seguro conforme contrato de settings. | Diagnóstico e achados; nunca apagar pesquisa na instalação/remoção. |
| core/history, origem, copia | Histórico local e origem rastreável; backup é independente, identificado e verificado por digest. Índice derivado não é fonte. | Falhas de versionamento ou cópia são visíveis; restauração não sobrescreve silenciosamente projeto existente. |
| core/bibliotheca, notae | Identificadores e vínculos rastreáveis; referências faltantes legíveis; notas e citações preservadas. | Registro ilegível fica listado, não editado. Caminho inválido é achado; os demais registros devem continuar disponíveis. |
| core/investigatio, resultados | Execução separada, parâmetros e metadados de origem; publicar somente artefatos conferidos. | Falha/cancelamento não promove execução incompleta. |
| core/manuscript, scriptorium, perfis, submissoes | Arquivos originais permanecem; composição, exportação e submissão são verificáveis; norma não é certificação. | Achados críticos mantêm bloqueios. Avisos não são confundidos com falha operacional. |
| core/memoria, agenda, diarium, praesentatio | Agenda, revisões, diário e publicações mantêm seus próprios escopos. Publicação revela apenas itens autorizados. | Defeito em um registro é distinguido de falha total; não compartilhar a árvore de pesquisa. |
| app/commands, panels, ui | Core não depende do terminal. Result separa estado da operação de achados. Draw não faz I/O. | Na TUI, Aviso ou Erro com razão. No shell, contrato de status é estável. |

## Evidências mínimas para alterar um contrato

1. Teste do caso nominal e de invariantes de estado após falha injetada.
2. Teste da saída CLI, incluindo JSON e código de saída quando aplicável.
3. Teste da TUI com NO_COLOR e dimensões reduzidas quando houver alteração de interface.
4. Avaliação de retrocompatibilidade da pesquisa, migração e comportamento sem
   ferramenta opcional. Não alterar snapshots sem conferir diferenças.
5. Definir como verificar ausência de regressão, e declarar limites não testados.
