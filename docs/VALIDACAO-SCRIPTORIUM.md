# Validação — 0.5.0

Compilação C++20 em ambiente Linux, sem dependências novas, pelo script tools/build.sh (recompilação das unidades alteradas após os ajustes finais).

| Suíte | Testes | Falhas |
|---|---:|---:|
| base | 14 | 0 |
| core | 21 | 0 |
| panels | 19 | 0 |
| design | 15 | 0 |
| bibliotheca | 11 | 0 |
| notae | 16 | 0 |
| scriptorium | 5 | 0 |
| Total | 101 | 0 |

Medição final de referência (120×36, média de 100 quadros, sem terminal físico, ambiente de compilação):
- STU140: 0,07 ms
- STU145: 0,11 ms
- STU144: 0,10 ms

A referência mede o desenho em memória, não a compilação de documentos nem o tempo de abertura de um visualizador externo. A latência de edição e a aparência no terminal do pesquisador dependem do ambiente.

Verificações: inclusão nomeada com tabela e código multilinha, exclusão de regiões privadas, origem dos blocos, leitura de metadados PNG/SVG, cálculo de folhas, persistência e retomada do progresso, mudança do formato do caderno, rejeição de ciclos e figuras ausentes, retirada/restauração, criação e ordem de seções, guia F1 e endereçamento das telas. As telas de referência foram regeneradas com o executável.

Limites conhecidos: citações expandidas em autor-data, não um renderizador completo CSL; LaTeX permanece textual; dimensões SVG dependem de atributos numéricos ou viewBox; a paginação física é estimativa; a abertura de figuras em um visualizador real e a integração com os editores na máquina do pesquisador devem ser verificadas localmente. A compilação e a numeração de figuras operam por seção aberta. 
