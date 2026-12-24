# ADR-001 — Arquivos locais abertos e índices derivados

Estado: adotada. Contexto: preservar pesquisa acadêmica durante décadas,
permitir editores externos e não depender de conta nem de servidor.

Decisão: manter os registros Org, BibTeX, JSON e artefatos locais como fonte da
verdade. Índices e caches são descartáveis; não os utilizar como único lugar
de informação. O Git registra versões, não substitui backups verificados.
Consultas externas são explicitamente solicitadas pelo usuário, principalmente
aquisição e identificação de fontes bibliográficas.

Alternativas descartadas: serviço de sincronização obrigatório, banco
proprietário como única fonte, reescrita em GUI ou tecnologia web.

Consequências: parsers e migração precisam lidar com arquivos editados fora do
Studium. Operações de escrita devem conferir a versão lida; arquivos futuros
ilegíveis não podem ser regravados automaticamente. O índice pode ser
reconstruído. Testes: integridade, compatibilidade, copia, bibliotheca.
