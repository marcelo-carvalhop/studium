# Registros de decisão de arquitetura

Estas decisões registram contratos já adotados e refinados na candidata 1.0;
não são uma reconstrução fictícia de decisões históricas.

| ADR | Decisão | Estado |
|---|---|---|
| [001](001-local-first.md) | Arquivos locais abertos e índices derivados | Adotada |
| [002](002-integridade.md) | Publicação sem sobrescrita e recuperação de conflitos | Adotada; restrição no fallback |
| [003](003-interface-resultados.md) | Separar resultado da conferência de falha operacional | Adotada |
| [004](004-distribuicao.md) | Distribuição Linux e gates verificáveis | Adotada; homologação pendente |

Um novo ADR deve identificar contexto, alternativas, decisão, consequências,
invariantes afetadas e os testes correspondentes. Não marcar uma proposta como
aprovada pelo mantenedor sem sua decisão.
