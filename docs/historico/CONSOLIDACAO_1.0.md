# Probatio — relatório de consolidação (1.0.0-rc.1)

> **Atualização de 25/12/2026:** consulte os [resultados consolidados de campo](HOMOLOGACAO_RESULTADOS_1.0.md) e a [matriz R4](../requisitos/INTERFACE_CONFORMIDADE_R4.md). Os ensaios executados foram aprovados; os registros, pendências e comandos abaixo preservam o contexto histórico e o roteiro reprodutível. A liberação estável ainda depende dos gates finais.

## Escopo e base

Base: `fb7aff0580a2d94f1aeb3ff77016c621d16710ca` (0.19.0, Editio),
branch de trabalho `release/consolidacao-1.0`.
Objetivo: reduzir riscos da transição para distribuição local Linux, sem
redesenhar a identidade IBM 3270/ISPF, alterar a paleta Gruvbox, retirar sinais do
calendário, introduzir uma GUI ou acrescentar rede e serviços de nuvem.

A matriz R3 foi produzida sobre 0.16.0; seus 85 itens parciais não representam
automaticamente o estado do HEAD 0.19.0. Nesta revisão foram verificados requisitos
de forma dirigida, não os 95 critérios na totalidade. O anúncio estável 1.0
permanece condicionado às verificações seguintes e à aprovação do mantenedor.

## Alterações e evidência

| Requisito (especificação/matriz) | Prioridade | Recorte | Implementação e teste |
|---|---|---|---|
| UI-ACS-003 / UX-010 | P1 | verificado | Terminal abaixo de 72x20 não encaminha operações ocultas; redimensionamento 40x12, 80x24, 200x50; teste janela_pequena e PTY ux_010_ciclo_de_vida_do_terminal, incluindo remoção pendente. |
| UI-LAY-003, UI-LAY-006 | P1 | parcial ampliado | Table limita colunas essenciais, preserva Op e primeiro identificador, recorta realces na célula e quebra mensagens vazias. Teste grade_unicode_e_colunas_essenciais e testes de design/painéis em várias larguras. Ainda falta inspeção humana de todas as famílias de tela. |
| UI-ACS-001 / UI-VIS-002 | P0 | parcial ampliado | Canvas preserva conteúdo científico no modo ASCII, combina sinais após glifos largos e recusa controles de direção; prefixos Erro/Aviso textuais. Sem mudança na paleta nem nos símbolos do calendário. Falta teste assistivo real. |
| UI-TXT-004 | P1 | parcial ampliado | Table centraliza apresentação e quebra dos estados vazios já presentes nos catálogos. Tutorial externo à pesquisa introduz o fluxo. Falta revisar todas as combinações de escopo. |
| UI-CMD-011 | P0 | parcial ampliado | Status de processo permanece durante navegação, retorno não-zero não recebe tinta de sucesso, sem porcentagens inventadas. Fluxos assíncronos existentes mantidos. Falta stress de tarefas simultâneas por módulo. |
| UI-CMD-008 / UI-CMD-010 | P0 | parcial ampliado | STU027 preserva a identidade do achado e executa a seleção anterior à atualização, filtrada por código e projeto. PTY protege Op durante resize. Desfazer e operações em lote precisam de auditoria completa. |
| INT-009 / INT-010 | P0 | parcial ampliado | Cópia concorrente de nome longo preservada, com criação que não substitui outra cópia; auditoria de conflitos e operações interrompidas separa as ativas. Teste conflito_com_nome_longo_preserva_ambas_as_versoes. Nenhuma resolução de conflito automática. |
| Integridade / espaço | P0 | verificado no caso reproduzido | Gravação automática sem original não é coletada; cópias .conflito- são protegidas; manifesto não pode apontar por traversal/link. Testes core e integridade. Ainda não cobre todas as corridas com edição externa. |
| REP-010 | P1 | verificado | Geração determinística de recursos com Python 3 de build, octais e comprimentos explícitos; teste embedding compila e confere bytes, inclusive aspas, newline, NUL, UTF-8 e rejeição de link. |
| REP-001 | P1 | parcial ampliado | GPL-3.0-or-later escolhida expressamente pelo mantenedor; LICENSE e metadados coerentes. Metadados AppStream sob CC0-1.0. Revisão integral de proveniência de terceiros pendente. |
| REP-002/003/004 | P1/P2 | parcial ampliado | CONTRIBUTING, SECURITY, templates de issues/PR e CITATION.cff. Não se inventou DOI, ORCID ou cadastro institucional. A política de conduta exige decisão do mantenedor. |
| REP-005 | P1 | parcial ampliado | man page, tutorial, migração e documentação. O tutorial imprime sete etapas, em projeto fictício privado independente; testes executam comandos básicos e provam separação. Não implementa uma sequência de orientações dentro do TUI. |
| REP-006/007 | P1 | parcial ampliado | CMake instala binário, completions, documentação, .desktop, ícone e AppStream; estrutura Debian, pacote experimental CPack amd64 e pipeline de validação. Falta executar debhelper, lintian, AppStream, instalação e remoção real em Mint. |
| QUA / UI-ACS-004 | P1 | verificado nas fixtures | 20 grupos CTest passaram, incluindo design, painéis e embedding; draw sem I/O e dentro de 4 ms. Testes extensivos de campo, fuzzing, sanitizadores e 10 mil registros ainda devem ser executados. |

Os estados acima qualificam apenas o recorte. Não se convertem os demais P da
matriz R3 em V. Preservou-se a confirmação na coluna Op. Não se criou uma
janela modal ou temporizador de desfazer: restauração explícita e histórico são
preferíveis a um prazo arbitrário. A ação `integridade repara` é uma prévia
por padrão, pode ser limitada por `--codigo` e só altera dados com confirmação.
Conflitos exigem comparação humana de ambas as versões.

## Evidência de execução

Ambiente: Linux Debian 13 amd64, GCC 14.2, CMake externo ao sistema, Pandoc
3.1.11.1. Release C++20, -O2, runtime dinâmico, sem LTO.
Base: 18/19 grupos passaram; o teste Editio tentava gerar PDF quando a
instalação TeX não possuía o formato pdflatex funcional. Após a consolidação:
20/20 grupos passaram em 14,04 s na execução paralela. O caso Editio continua
validando Org, texto, TeX e índice estrutural; PDF só é verificado com uma
compilação de sondagem válida. `STUDIUM_REQUIRE_PDF=1` exige a capacidade em CI;
não foi verificado o índice paginado PDF neste ambiente.

Medição de referência: abertura de projeto 0,36 ms; desenho STU100 0,13 ms;
resposta a tecla 0,13 ms. Todos os painéis medidos ficaram abaixo de 4 ms.
Executável local não despojado: 11.017.016 bytes. Executável do pacote
despojado: 9.830.408 bytes. O orçamento histórico de 4 MB não é um gate da
versão 0.19; permanece uma oportunidade de redução, não motivo para ocultar
tamanho.

Os snapshots alterados foram inspecionados; somente a nova versão, nome de
edição, espaçamento correspondente e hashes de commits fictícios mudaram.
Os hashes mudam porque a versão integra o registro de origem. As capturas
AppStream são renderizações reais de quatro painéis, com dados fictícios.

## Distribuição

Pacote CPack experimental em arquitetura amd64: **não** equivale a uma
aprovação pela loja do Mint. A inspeção `dpkg-deb -I/-c`, extração, execução do
binário extraído, iniciação de espaço e criação/auditoria de projeto sintético
passaram. A retirada dos arquivos extraídos preservou o projeto. Não foi
possível instalar/desinstalar pelo gerenciador real, nem executar lintian ou
appstreamcli: ambiente sem banco dpkg completo, debhelper e ferramentas de
validação. O pacote entregue declara dependências de bibliotecas
conservadoras verificadas contra os símbolos do binário (GLIBC 2.38,
libstdc++ compilado pelo GCC 14); a construção Debian formal deve obter as
dependências automaticamente via dpkg-shlibdeps no sistema alvo.
`desktop-file-validate` passou; XML analisado e capturas conferidas visualmente.
URLs AppStream somente estarão acessíveis após integração da branch em main.
Não são necessários scripts postinst/postrm específicos: o empacotador deve
cuidar de arquivos do sistema, nunca apagar o diretório de pesquisa do usuário.
O pipeline proposto ainda não foi executado pelo GitHub Actions.

## Gate antes do 1.0 estável (registro da consolidação inicial)

1. Validar instalação, upgrade de 0.19 e remoção em máquina virtual da série Linux Mint 22,
   na instalação Mint 27 (Adrien) relatada pelo mantenedor e em Debian/Ubuntu suportados, com pesquisa sintética e backup conferido.
2. Construir com Debian debhelper; tratar todos os avisos do lintian e validar
   AppStream, inclusive disponibilidade das capturas e procedência das licenças.
3. Executar PDF paginado e integração Emacs/Vim/Neovim real, e perfis de tecla
   dos emuladores de terminal do Cinnamon (incluindo Velocitty, relatado pelo mantenedor). Executar ASan/UBSan e fuzz; validar 100, 1.000 e
   10.000 registros, p50/p95 e consumo, além de build reproduzível.
4. Revalidar a matriz da interface inteira para a base atual com testes por
   requisito; revisar ação por tecla, estados vazios, leitores, acessibilidade
   sem cor e textos completos nos menores terminais.
5. Conferir os caminhos editoriais e de autoria, notadamente normas CSL,
   transclusões, notas de rodapé, equivalência entre formatos e perdas
   documentadas. A matriz de 0.16 é referência, não garantia.
6. Repetir recuperação de interrupções e desfazer em todas as operações
   críticas. Obter aprovação do mantenedor para release, tag e publicação.


Revisão posterior da candidata: veja [HOMOLOGACAO_1.0.md](HOMOLOGACAO_1.0.md). Os resultados acima são da primeira consolidação, não evidência de todos os gates posteriores.
