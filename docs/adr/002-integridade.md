# ADR-002 — Conflito preservado, publicação sem substituição

Estado: adotada. Contexto: duas escritas concorrentes não podem destruir a
pesquisa, inclusive em mídias cujo sistema de arquivos não oferece hard links.

Decisão: escrever e sincronizar um temporário no mesmo diretório. Se a versão
original divergir, reservar um novo nome de conflito com
`renameat2(RENAME_NOREPLACE)`. Quando não houver suporte a essa operação,
usar abertura exclusiva (`O_CREAT|O_EXCL|O_NOFOLLOW`), escrita e fsync. Em
colisão de nome, tentar outro; nunca fazer rename comum sobre um destino
previamente declarado ausente. Uma falha deve ser comunicada ao usuário.
A versão externa fica intacta. Uma cópia de conflito não é lixo automático.

Alternativas: hard link obrigatório (incompatível com FAT/exFAT); teste de
existência seguido de rename simples (janela de corrida); merge automático
(não conhece a intenção científica do pesquisador).

Consequências: o fallback por criação exclusiva não é publicação atômica para
leitores; uma interrupção abrupta pode deixar uma cópia parcial, por isso
conferir ambas as versões antes da resolução. Nem todo sistema de arquivos
promete a mesma durabilidade de fsync. Simulação de ausência de
RENAME_NOREPLACE e contratos de preservação cobertos nos testes de integridade;
montagem FAT/exFAT real ainda exige homologação.
