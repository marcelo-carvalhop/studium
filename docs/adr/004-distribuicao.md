# ADR-004 — Candidatas Linux e gates de distribuição

Estado: adotada; homologação externa pendente. Contexto: binário C++20 local,
Linux Mint/Cinnamon e distribuição Debian. Não se pretende oferecer Windows.

Decisão: pacote Debian com dependências calculadas pelo empacotador, manual
localizado e AppStream; conversores e editores são ferramentas opcionais.
Release usa -O2 como padrão GCC/Clang e permite strip no binário independente;
a construção Debian delega a separação de símbolos a debhelper. Não impomos
strip a builds com sanitizadores. A CI valida a compilação, integridade,
formatador e pacote, executa instrumentação, análise e fuzzing. A reprodução
do binário é conferida pelo mesmo toolchain em dois diretórios independentes;
a reprodução de um .deb em distribuições distintas não é pressuposta.

Alternativas: instalador shell como único caminho; publicar 1.0 só por
aprovação dos testes unitários; incluir dependências de todos os módulos na
instalação mínima.

Consequências: nenhuma publicação ou etiqueta automática. Candidata não é
certificação da loja. A aprovação de instalação/atualização/remoção, a
proveniência de terceiros, a política de conduta e a aprovação do mantenedor
são gates explícitos: ver HOMOLOGACAO_1.0.md.
