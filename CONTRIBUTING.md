# Contribuição

O Studium é uma aplicação C++20 para Linux, local-first. Leia [DESIGN](docs/DESIGN.md),
[ARCHITECTURE](docs/ARCHITECTURE.md) e [SEGURANÇA](docs/SEGURANCA.md) antes de alterar o código.

```sh
cmake -S . -B build -DSTUDIUM_TESTS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
git diff --check
```

Os presets (`CMakePresets.json`) dão o mesmo com nome: `cmake --preset padrao`, `clang`, `depuracao` e
`sanitizadores` (AddressSanitizer e UndefinedBehaviorSanitizer), cada um na sua pasta `build*`. A análise
estática usa o `.clang-tidy` da raiz: `clang-tidy-18 -p build src/base/files.cpp`.

Os testes também conferem a forma do código: as camadas e os ciclos entre os módulos
(`camadas_e_dependencias`), no máximo 2.000 linhas por arquivo e um comentário no início de cada cabeçalho
(`codigo_enxuto_e_legivel`), os links da documentação (`documentacao_sem_links_quebrados`), a página de
manual com todos os grupos de comandos (`manual_e_completacao_pelo_registro`) e o registro inteiro, com o modo de
execução de cada comando, contra `tests/registro.txt` (`registro_dos_comandos`; `ATUALIZAR=1` o regrava). Um módulo que cresce se divide
como a Bibliotheca: `bibliotheca_*.cpp` e o que as partes dividem em `bibliotheca_interno.hpp`.

Um pacote de fontes sai de `bash tools/release-fontes.sh`, que usa `git archive`: sai só o que o Git guarda,
sem `.git`, sem pastas de compilação nem arquivos da sua máquina. Não empacote a pasta de trabalho à mão.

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
de release sem autorização. A [homologação](docs/historico/HOMOLOGACAO_1.0.md) lista os
gates de distribuição e quais evidências ainda precisam ser produzidas.
