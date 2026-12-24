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
