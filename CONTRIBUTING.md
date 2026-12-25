# Contribuição

O Studium é uma aplicação C++20 para Linux, local-first. Leia [DESIGN](docs/DESIGN.md),
[ARCHITECTURE](docs/ARCHITECTURE.md) e [SEGURANÇA](docs/SEGURANCA.md) antes de alterar o código.

```sh
cmake -S . -B build -DSTUDIUM_TESTS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
git diff --check
```

Use dados fictícios nos testes. Não inclua acervos, chaves privadas, backups, ou
arquivos gerados. Toda alteração de estado requer prova de recuperação e de
preservação de dados; alterações TUI precisam de ajuda operacional e testes de
redimensionamento. `draw()` não acessa disco. Não atualize snapshots para
ocultar regressões. Informe requisitos, testes realizados, limitações e impactos
de migração no pull request.

Python 3 é necessário apenas no build. Git e gzip são ferramentas básicas;
conversores, editores, TeX, Bubblewrap e outros recursos externos são opcionais
conforme o uso. A contribuição ao código original fica sob GPL-3.0-or-later;
não envie ativos de terceiros sem licença compatível.


Consulte [os contratos das camadas](docs/CONTRATOS.md) e
[os registros de decisões](docs/adr/README.md). Para uma decisão que altera
armazenamento, segurança ou compatibilidade, proponha um ADR antes de alterar
o contrato. Leia o [código de conduta](CODE_OF_CONDUCT.md). As contribuições e a
moderação devem respeitar suas disposições.
Use `bash tools/formata.sh --conferir` com clang-format 18 e não crie etiquetas
de release sem autorização. A [homologação](docs/HOMOLOGACAO_1.0.md) lista os
gates de distribuição e quais evidências ainda precisam ser produzidas.
