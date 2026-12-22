# Verificação da versão 0.4.1

## Compilação e testes

Compilação C++20 pelo script tools/build.sh e execução dos seis binários de testes, com o mesmo conjunto de fontes e recursos embarcados utilizado pelo projeto CMake. CMake não estava disponível no ambiente de verificação.

| Grupo | Aprovados |
|---|---:|
| base | 14 |
| core | 21 |
| panels | 19 |
| design | 15 |
| bibliotheca | 11 |
| notae | 16 |
| Total | 96 |

Oito testes novos cobrem estado epistêmico, bloqueio de exportação, integridade de fontes, versões, espelhos, limpeza de conteúdo, índices vivos, decisões, captura, parâmetros de visualizador simulados e recusa ou execução explícita da sandbox. Não houve falhas. Os arquivos de referência de tela foram atualizados para as mudanças intencionais de interface e versão.

## Lista de verificação do guia de design (seção 13)

- Telas STU120 e STU122 (nota, índice e diário) e STU140 verificadas em 80x24, 100x30 e 120x36. A largura estreita usa a linha de informação para o estado epistêmico; a normal usa a coluna correspondente. IDs de membros de índices e decisões aparecem completos, com quebra de linha.
- A metade superior mantém identidade, natureza e estado da nota ou critérios do índice. Valores e títulos seguem as tintas existentes, sem sequências de escape ou novas cores. A representação textual não depende de cor; verificação adicional com NO_COLOR=1.
- Os principais estados e totais aparecem uma vez na área relevante. As seções vazias do catálogo e da agenda possuem orientação de próximo passo.
- Ações novas passam pela linha de comandos, com F1 contextual. Nenhuma tecla anterior foi removida ou repurposed; Alt+n captura somente em contexto de projeto e fora de campos ativos.
- Tabelas, formulários, pager, seções e linhas de informação preexistentes foram reutilizados. draw() não lê arquivos nem executa processos; o teste de desenho sem disco passou.
- As referências de tela e as figuras SVG foram regeneradas pelo próprio Studium. Testes de painel, gramática dos comandos, ajuda, esquemas de cores e desempenho passaram.

## Limitações e validação adicional no equipamento real

O kernel do ambiente de verificação recusou a preparação do namespace de rede pelo Bubblewrap (NETLINK_ROUTE: Operation not permitted). A recusa sem fallback foi testada. A execução positiva real de Python/R, a geração de gráficos e o PDF LaTeX precisam ser verificadas em Linux Mint com as dependências opcionais. Xreader/Evince/mpv foram simulados para validar os parâmetros de abertura; não houve verificação de interfaces gráficas reais. Parágrafos textuais e integridade SHA-256 foram testados com arquivos reais. O realce é lexical e não substitui um editor; a visualização LaTeX é sob demanda. A limpeza não cobre todos os dialetos de marcação. Os espelhos são verificados ao atualizar ou abrir a tela, sem monitor de arquivos em segundo plano. Não foram alterados dados ou configurações do computador do pesquisador.
