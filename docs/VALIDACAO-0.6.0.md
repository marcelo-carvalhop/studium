# Validação — Studium 0.6.0

Compilação C++20 com g++ e execução direta dos mesmos oito binários registrados em tests/CMakeLists.txt. CMake/CTest não estavam instalados neste ambiente; `tools/test.sh` reproduz a alternativa direta.

| Suíte | Testes | Falhas |
|---|---:|---:|
| base | 14 | 0 |
| core | 21 | 0 |
| panels | 20 | 0 |
| design | 15 | 0 |
| bibliotheca | 11 | 0 |
| notae | 16 | 0 |
| scriptorium | 5 | 0 |
| investigatio | 5 | 0 |
| Total | 107 | 0 |

Foram verificadas 21 referências de tela dos painéis STU130, STU131, STU132, STU135, STU142, STU143 e STU146 em 80x24, 100x30 e 120x36 com NO_COLOR=1. As referências estão em tests/telas. A suite de design verificou o orçamento de desenho, a ausência de acesso ao disco em draw(), os guias e os endereços. Os painéis novos ficaram entre 0,06 e 0,09 ms por frame na última execução; o executável otimizado e despojado mediu 3.937.584 bytes.

Testou-se a execução Python em processo separado, sincronização de prazos, preservação do resultado após falha, decimais JSON, CSV transcluído, composição e inserção em arquivo, exportação Org/TXT/LaTeX/ODT/DOCX/HTML e aplicação de um CSL local real pelo Pandoc. Nenhum dado científico sintético foi colocado nos templates; os dados de teste permanecem nas fixtures.

## Limitações verificadas

- A geração PDF foi implementada com Pandoc, porém o ambiente não tinha pdflatex.fmt. A tentativa de PDF retornou erro do mecanismo LaTeX; o teste de geração PDF é condicionado à presença desse formato.
- Jupyter, Emacs, Vim e Neovim não estavam instalados neste ambiente. Foram verificadas a criação do notebook, as chamadas de subprocesso e os comandos de integração, mas não a execução do notebook ou os atalhos dentro dos editores reais.
- A exportação bibliográfica usa CSL local; ABNT e APA possuem parâmetros de página aproximados para LaTeX/PDF. ODT/DOCX aceitam modelo de referência. A conformidade completa depende do regulamento e da revisão editorial.
- Subprocessos experimentais não são isolados em sandbox; execute código confiável.
