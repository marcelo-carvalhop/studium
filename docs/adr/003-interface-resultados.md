# ADR-003 — Separar achados de falhas operacionais

Estado: adotada. Contexto: uma auditoria pode terminar com sucesso e indicar
dados problemáticos, e o shell precisa distinguir ausência de problemas.

Decisão: manter os códigos de saída da CLI (0, 1 e 2). O contrato de Result
distingue achados de execução malsucedida. Na TUI, achados levam a Aviso
(Warn), falhas levam a Erro (Alert) e não seguem navegação ou edição devolvidas
por uma operação que falhou. A classificação não altera a severidade de cada
achado na tabela e não libera exportações bloqueadas. STU027 mostra a auditoria
sem uma janela modal.

Alternativas: todo retorno 1 como erro; todo retorno 1 como sucesso; suprimir o
código de saída de auditoria. As três alternativas quebram contratos.

Consequências: um comando de escrita que falha continua falhando; uma
verificação com achados continua retornando 1 no shell se esse era o seu
contrato. Novos comandos que conferem dados devem declarar achados
explicitamente. Testes: painéis, tutela, editio, design.
