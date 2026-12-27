# Matriz de interface — revisão 4: atualização de evidências

Base histórica R3: 0.16.0, commit 3563257. Base dos ensaios de campo:
1.0.0-rc.1, commit 0d8a4d8d60943c84f5cfcc70a5736f04b9e386a1.
Data: 25/12/2026. Fonte dos resultados:
[homologação consolidada](../historico/HOMOLOGACAO_RESULTADOS_1.0.md) e relatório
histórico de [consolidação](../historico/CONSOLIDACAO_1.0.md).

A primeira coluna de estado conserva os **95 critérios da R3**
(8 V, 85 P, 2 N). Esse inventário histórico não é uma aferição da
implementação atual. A coluna R4 informa somente evidência nova de
consolidação/campo, não uma classificação de conformidade integral:

- **Verificado no recorte:** o cenário avaliado passou; não equivale ao
  fechamento de todos os critérios do requisito.
- **Parcial reforçado:** há evidência atual adicional, mas a aceitação
  completa não foi demonstrada.
- **Não reavaliado:** o estado anterior é histórico, sem juízo novo
  específico. Os testes gerais não promovem automaticamente o requisito.

A aprovação do operador encerra os testes manuais relatados, inclusive
leitor de tela real. Não há certificação assistiva nem revisão integral
dos requisitos editoriais e de privacidade. As prioridades são as da R3.
Não se altera a paleta, tipografia ou sinais do calendário. Antes da
publicação, priorizar confirmação de P0 (integridade, autoria,
anonimização, exportação, comandos destrutivos, estados e acessibilidade)
e corrigir falhas críticas encontradas. P1/P2 ainda abertos devem permanecer
rastreáveis; não implicam por si só defeito ou impedimento de lançamento.

A revisão dirigida para a árvore estável é registrada separadamente em [REVISAO_P0_1.0.md](../historico/REVISAO_P0_1.0.md). Os estados históricos desta matriz não foram promovidos automaticamente.

## Inventário e atualização por requisito

Atualização dirigida: 2 requisitos com recorte verificado, 19 com
evidência parcial reforçada e 74 sem reavaliação específica. Não se
calcula percentual global de conformidade a partir dessas categorias.


| Requisito | Prioridade | R3 | Evidência histórica R3 | R4 | Evidência nova | Lacuna de aceitação |
|---|---|---|---|---|---|---|
| UI-VIS-001 — Preservação da paleta e das fontes | P1 | V | Paleta e fontes originais, testes contraste/cor_somente_no_tema/tokens_iguais_nos_editores. | Não reavaliado | — | Revalidar o recorte histórico na versão atual. |
| UI-VIS-002 — Cor como dado, não prêmio | P1 | P | Ink semântico; ausências em Bibliotheca viram Alert. | Parcial reforçado | Inspeção humana sem cor/ASCII; prefixos Erro/Aviso na consolidação. | Cobertura sem cor em cada estado e módulo ainda não demonstrada. |
| UI-VIS-003 — Proteção da gramática cromática do calendário | P1 | V | Calendário e símbolos preservados; snapshots Agenda, DESIGN. | Não reavaliado | — | Revalidar o recorte histórico na versão atual. |
| UI-VIS-004 — Tipografia editorial | P1 | P | Leitores e fichas conservam tipografia; STU100/STU148. | Não reavaliado | — | Comparação qualitativa de todas as telas. |
| UI-VIS-005 — Fios, líderes e superfície contidos | P1 | P | Fios e líderes originais; ui::section/field. | Não reavaliado | — | Revisão visual com mantenedor. |
| UI-VIS-006 — Visualização quantitativa sem gamificação | P1 | P | Gauges e gráficos existentes não redesenhados. | Não reavaliado | — | Inventário quantitativo completo. |
| UI-VIS-007 — Contraste no contexto real | P1 | V | Teste contraste e modo alto contraste; tema normal intacto. | Não reavaliado | — | Revalidar o recorte histórico na versão atual. |
| UI-LAY-001 — Moldura estável | P1 | V | Teste moldura_constante; moldura não modificada. | Não reavaliado | — | Revalidar o recorte histórico na versão atual. |
| UI-LAY-002 — Hierarquia de quatro funções, não quatro tokens | P1 | P | STU000/STU100 anteriores e novas fichas. | Não reavaliado | — | Revisar hierarquia em cada tela. |
| UI-LAY-003 — Grade adaptativa por capacidade | P1 | P | ui::Table/Form adaptáveis; STU146/STU148 testados 80/100/120. | Parcial reforçado | Grade adaptativa; resize em testes PTY e terminal real. | Inspecionar todas as famílias de painel, extremos e truncamentos. |
| UI-LAY-004 — Ritmo vertical e orçamento de linhas | P1 | P | Componentes existentes e ficha compacta. | Não reavaliado | — | Orçamento individual de cada painel. |
| UI-LAY-005 — Largura de leitura | P1 | P | Leitor mantém ui::kReadingWidth e índice próprio. | Não reavaliado | — | Inspecionar largura de todos os leitores. |
| UI-LAY-006 — Tabelas com prioridades explícitas | P1 | P | Colunas prioritárias STU148 e catálogos existentes. | Parcial reforçado | Table preserva Op/identificador; grade_unicode_e_colunas_essenciais. | Títulos longos, Unicode e colunas essenciais em todos os catálogos. |
| UI-LAY-007 — Contexto único e mensagens com prioridade | P1 | P | Contexto por obra; mensagens de erros localizadas. | Não reavaliado | — | Auditoria de prioridade das mensagens global. |
| UI-ORG-001 — Separação entre espaço e projeto | P0 | V | Separação STU000/STU100 existente, simplificada no primeiro lote. Teste cada_fato_uma_vez. | Não reavaliado | — | Revalidar o recorte histórico na versão atual. |
| UI-ORG-002 — STU000 como início operacional | P1 | P | STU000 projetos e compromissos; alertas reais mantidos. | Não reavaliado | — | Métricas comparativas de tarefas. |
| UI-ORG-003 — STU100 como rosto intelectual do projeto | P1 | P | STU100 simplificado; STU103 mantém ficha. | Não reavaliado | — | Resumo editorial de primeira autoria com contagem e revisão do layout. |
| UI-ORG-004 — Catálogos orientados a localizar e decidir | P1 | P | Catálogos com filtros; seleção de Notae/Bibliotheca mantida por registro. | Não reavaliado | — | Unificar ordenação/pesquisa por família. |
| UI-ORG-005 — Fichas de detalhe como documentos administrativos | P1 | P | Fichas e formulários existentes; STU148 ganhou edição contextual. | Não reavaliado | — | Revisão das demais fichas. |
| UI-ORG-006 — Sessões de leitura e trabalho não são dashboards | P1 | P | STU145 índice alternável, leitura e transcrição existentes. | Não reavaliado | — | Navegação integral por referências e auditoria de sessões. |
| UI-ORG-007 — Estados de lista e abrangência | P0 | P | Bibliotheca/Notae distinguem filtro e ocultação de arquivados; chaves estáveis. | Não reavaliado | — | Estados incompletos/ilegíveis de todos os catálogos. |
| UI-ORG-008 — Organização de configurações | P1 | P | Configuração central e contraste existentes. | Não reavaliado | — | Revisão de grupos/descrições, sem nova tela. |
| UI-ORG-009 — Relações entre módulos e volta ao ponto de origem | P1 | P | Chaves em cópias/Lixeira/Notae/Praesentatio/Scriptorium; retorno de índice. | Não reavaliado | — | Verificar todas as rotas e links intermodulares. |
| UI-CMD-001 — Registro de ações como fonte única | P1 | P | Registro commands(), novos comandos e opções; ajuda. | Não reavaliado | — | Registro único de todas as ações TUI ainda não consolidado. |
| UI-CMD-002 — Gramática canônica em português | P1 | P | Comandos adicionados em português; teste gramática_dos_comandos. | Não reavaliado | — | Matriz de verbos e aliases de todos os módulos. |
| UI-CMD-003 — Teclas básicas estáveis | P0 | P | F1/F3/F4 e letras conservadas; teclado existente. | Parcial reforçado | Atalhos e navegação aprovados em campo; CTest panels passou. | Inventário tecla × contexto e teste de todos os alternativos. |
| UI-CMD-004 — Velocitty e perfil alfabético | P1 | P | Perfis em app/teclas.cpp; n na mensagem vazia. | Parcial reforçado | Atalhos e navegação aprovados no ambiente relatado. | Perfil alfabético isolado e teclas interceptadas não enumerados no ensaio manual. |
| UI-CMD-005 — Rodapé editorial seletivo | P1 | V | Teste rodape_enxuto; limites existentes preservados. | Não reavaliado | — | Revalidar o recorte histórico na versão atual. |
| UI-CMD-006 — Linha de comando como assinatura funcional | P1 | P | Linha de comando existente, sem alteração de moldura. | Não reavaliado | — | Comparação repouso/ativa aprovada pelo mantenedor. |
| UI-CMD-007 — Lançador como índice de ações, não chat | P1 | P | Lançador e registry existentes. | Não reavaliado | — | Auditoria de ambiguidades, resultados e escopo. |
| UI-CMD-008 — Op como operação de registro | P0 | P | Table com Row::key, confirmação e remoção de operação ausente; chaves novas em listas críticas. | Parcial reforçado | Cancelamento de operações destrutivas aprovado; PTY protege Op no resize. | Cobrir lotes, reordenação e confirmação por IDs em cada catálogo. |
| UI-CMD-009 — Pesquisa, filtro e ordenação consistentes | P1 | P | Filtros Bibliotheca/Notae existentes, biblioteca por tipo. | Não reavaliado | — | Busca e ordenação consistentes nas novas categorias. |
| UI-CMD-010 — Retomada e volta contextual | P0 | P | Volta por chave em listas; índice STU145 com R; seleção de obra mantida. | Parcial reforçado | Estado preservado no resize e navegação aprovada. | Retorno por todos os links, escopos, editores e filtros. |
| UI-CMD-011 — Feedback de processamento, conflitos e tarefas | P0 | P | Conflitos files::replace, exportação não substitui destino alterado, diagnósticos em core. | Parcial reforçado | Status factual/achados versus erros; gates da consolidação passaram. | Stress de tarefas assíncronas simultâneas por módulo. |
| UI-CMD-012 — Ajuda contextual como referência operacional | P1 | P | Guia nos novos recursos e teste guias_em_todos_os_paineis. | Não reavaliado | — | Revisão humana de todos os guias e aliases. |
| UI-CMD-013 — CLI, scripts e editores | P1 | P | CLI/JSON e integração de biblioteca Vim/Emacs mantida. | Parcial reforçado | Integração real com três editores, linha e salvamento verificados; CLI de campo funcionou. | Equivalência por comando, aliases, integração e saída de todos os módulos. |
| UI-TXT-001 — Voz editorial, institucional e humana | P1 | P | Microcopy revisada nas listas e ficha editorial. | Não reavaliado | — | Revisão humana de todas as mensagens. |
| UI-TXT-002 — Eliminação de fórmulas retóricas | P1 | P | Estilo institucional; auditado pelo teste texto_da_interface. | Não reavaliado | — | Inventário de fórmulas discursivas e exceções. |
| UI-TXT-003 — Formas e gramática consistentes | P1 | P | text::count/tally e termos preservados. | Não reavaliado | — | Revisão de flexões e datas por módulo. |
| UI-TXT-004 — Estados vazios com utilidade | P1 | P | Listas vazias agora indicam ausência, filtro ou arquivo retirado. | Parcial reforçado | Table trata estados vazios; tutorial privado. | Auditoria de cada estado e ação primária; campo não enumerou todos os vazios. |
| UI-TXT-005 — Mensagens de resultado precisas | P1 | P | Mensagens de autoria/rodapé/anonimato e conflitos específicas. | Parcial reforçado | Achados como Aviso; ENOSPC real informa causa; verificações passaram. | Revisão de mensagens de todos os handlers. |
| UI-TXT-006 — Vocabulário de domínio e ausência de equivalência falsa | P0 | P | Separação explícita de autoria, origem, atribuição, revisão, nota e hipótese. | Não reavaliado | — | Matriz de termos críticos global. |
| UI-TXT-007 — Microcopy localizada por componente | P1 | P | Rodapé seletivo e form help; snapshots conferidos. | Não reavaliado | — | Inspeção de truncamentos das mensagens em 80. |
| UI-TXT-008 — Auditoria lexical com escopo e exceções | P1 | P | Teste texto_da_interface analisa mensagens próprias nas fixtures; novo teste ASCII textual. | Não reavaliado | — | Auditoria lexical com corpus de títulos do usuário e exceções. |
| UI-FRM-001 — Formular apenas a decisão necessária | P1 | P | ui::Form; perfil de pessoa editável no contexto; opções de exportação explícitas. | Não reavaliado | — | Esconder campos inaplicáveis conforme gênero/perfil. |
| UI-FRM-002 — Campo ativo, erro e preenchimento automático | P0 | P | Validação ORCID, erro focalizado e dados retidos; teste cadastro_editorial_e_saida_anonima. | Não reavaliado | — | Revisar campos e autopreenchimento de todos os módulos. |
| UI-FRM-003 — Edição externa no ponto correto | P1 | P | Editor externo e mapa de origem existentes, inserção no buffer por integrações. | Parcial reforçado | Emacs, Vim, Neovim: teste de linha e integração e edição/salvamento reais. | Cobrir pontos de origem, inserções via marcadores e casos especiais de cada editor. |
| UI-MOD-001 — Bibliotheca: catálogo, fonte, ficha | P1 | P | Bibliotheca catálogo, filtros, ausência/ocultação; Row::key. | Parcial reforçado | Bibliotheca: escala sintética 100/1.000/10.000 e draw p95 ≤0,105 ms. | Catálogos, fonte, ficha e ações em todos os estados, consultas com arquivos volumosos. |
| UI-MOD-002 — Notae: acervo, síntese, evidência | P1 | P | Notae tipo rodape e filtros, chaves de legado, vínculo/proveniência. | Parcial reforçado | Notae: consulta de escala concluída; CTest notae aprovado. | Revalidação de síntese, evidência, anexos e vínculos. |
| UI-MOD-003 — Investigatio: investigação, não placar | P1 | P | Investigatio chaves dos artefatos; painel existente conservado. | Não reavaliado | — | Revisão qualitativa de estatística e ficha. |
| UI-MOD-004 — Scriptorium: estrutura e redação | P1 | P | Scriptorium compilador, índice, autoria, biblioteca e exportação. | Não reavaliado | — | Prévia completa e perfis especializados. |
| UI-MOD-005 — Scriptorium: sessão de transcrição | P1 | P | Transcrição usa mesmos blocos e referências; regras de folhas originais. | Não reavaliado | — | Verificar fórmulas/notas extensas e retoma após alterações. |
| UI-MOD-006 — Memoria: revisão sem gamificação | P1 | P | Memoria existente, design e snapshots preservados. | Não reavaliado | — | Teste de usabilidade das sessões de revisão. |
| UI-MOD-007 — Agenda: continuidade da linguagem visual | P1 | V | Agenda e seus sinais permanecem intactos; snapshots existentes. | Não reavaliado | — | Revalidar o recorte histórico na versão atual. |
| UI-MOD-008 — Praesentatio: composição local e auditoria legível | P0 | P | Praesentatio auditoria existente; identidade por alvo na composição local. | Não reavaliado | — | Ensaio integral das relações com elementos editoriais novos. |
| UI-MOD-009 — Diarium, versões, cópias e proteção | P0 | P | Chaves das cópias/Lixeira/versões; sem mudança da política histórica. | Parcial reforçado | Recuperação SIGKILL, conflitos FAT/exFAT, ENOSPC real e snapshots de migração/remoção. | Demais operações críticas, histórico, undo e lixeira em todos os estados. |
| UI-AUT-001 — Cadastro local de pessoas e autoria do projeto | P0 | P | Cadastro local com ID derivado da origem, ORCID, nome, forma bibliográfica, afiliações e contato; teste cadastro_editorial_e_saida_anonima. | Não reavaliado | — | Origem legada não distingue homônimos literalmente idênticos; afiliações em texto sem esquema de unidade/país; inclusão inicial avançada. |
| UI-AUT-002 — Autoria histórica, papéis e responsabilidade editorial | P0 | P | Perfil não altera origem; teste compara bytes de origem, ordem e correção. | Não reavaliado | — | Migração de homônimos, inativação e falha de I/O específica. |
| UI-AUT-003 — Lista de autores por obra e ordem de publicação | P1 | P | Lista por obra, IDs persistentes, correspondência, afiliação específica e nota publicável; teste de composição. | Não reavaliado | — | Prévia de diferenças de herança e regras de gênero/perfil. |
| UI-AUT-004 — Ficha e mesa de autoria na TUI | P1 | P | STU148 ficha e colunas; e/c/A/i/u/b/r, form ORCID, snapshots 80/100/120 NO_COLOR. | Não reavaliado | — | Gestão de pessoas a partir de STU103, TUI integral de afiliação por obra e dados extremos. |
| UI-AUT-005 — Composição e exportação estruturada da autoria | P0 | P | Metadado de nomes estruturado no Pandoc, associação textual de afiliações, notas, opt-in ORCID/contato; exportações reais. | Não reavaliado | — | Folha de rosto, modelos de periódicos e campos nativos de afiliação. |
| UI-AUT-006 — Auditoria de autoria e exportação anônima | P0 | P | Auditoria conservadora, digest, arquivos anônimos Org/TXT/HTML separados, sem cadastro/metadados de autor; teste de alteração posterior. | Não reavaliado | — | PDF/ODT/DOCX anônimo não permitido; ativos, identidades indiretas e perfis não verificados; prévia exata por formato. |
| UI-ROD-001 — Modelo de nota de rodapé e vínculo com Notae | P0 | P | Org nomeado e inline, escopo por arquivo, categoria Notae rodape e trecho explicitamente escolhido. | Não reavaliado | — | Markdown importado e vínculo persistente por ID no buffer do editor. |
| UI-ROD-002 — Controle de revisão e privacidade do conteúdo | P0 | P | Revisão fixada por digest, comando revisoes, trecho autorizado; comentários de fonte não exportados. | Não reavaliado | — | Comparar/atualizar seletivamente em TUI, modo vivo opcional, fonte arquivada e revisão completa. |
| UI-ROD-003 — Biblioteca de rodapés e inserção no ponto de redação | P1 | P | STU142 categoria rodapé, inserção inline em editor e nomeada no arquivo salvo, comandos. | Não reavaliado | — | Busca/tag/origem, preview do trecho e revisão do vínculo no editor real. |
| UI-ROD-004 — Resolução, numeração e integridade da composição | P0 | P | Numeração primeira chamada, multi-parágrafo, inline e nomes mistos, erros de rótulo/órfão/aninhamento; testes específicos. | Não reavaliado | — | Chamadas entre arquivos por ID e séries de capítulo. |
| UI-ROD-005 — Leitura, inspeção e transcrição | P1 | P | Leitura/transcrição numeradas, mapa de origem. | Não reavaliado | — | Navegação chamada ↔ definição e inspeção de revisão. |
| UI-ROD-006 — Exportação nativa de notas de rodapé | P0 | P | Native em LaTeX/HTML/DOCX/ODT para uma chamada; Org e TXT; notas finais estruturais opcionais. | Não reavaliado | — | Repetição nativa em formatos não Org, PDF indisponível. |
| UI-ROD-007 — Auditoria, interoperabilidade e integração com versões | P0 | P | Histórico de inserção; auditoria de definição e revisoes em CLI; exportações testadas. | Não reavaliado | — | Interoperabilidade avançada e integração de auditoria na TUI. |
| UI-EDI-001 — Modelo semântico de elementos editoriais e estrutura da obra | P1 | P | Tipos semânticos pré/pós, composição e títulos não numerados; teste elementos_editoriais_e_ordenacao. | Não reavaliado | — | Perfis completos, políticas de gênero versionadas. |
| UI-EDI-002 — Elementos de identificação, resumo e indexação linguística | P1 | P | Resumo/abstract como tipos existentes, título por obra. | Não reavaliado | — | Ficha de identificação completa, idiomas/keywords, capas e folha de rosto. |
| UI-EDI-003 — Dedicatória, epígrafe, prefácio e agradecimentos | P2 | P | Dedicatória, epígrafe, prefácio e agradecimentos como textos tipados. | Não reavaliado | — | Modelos e parâmetros específicos conforme gênero. |
| UI-EDI-004 — Declarações de integridade, ética e transparência científica | P1 | P | Declarações editoriais manuais; anonimato bloqueia elementos identificadores. | Não reavaliado | — | Ficha para ética/confli­tos/financiamento e exigências por perfil. |
| UI-EDI-005 — Citações textuais, excertos, tradução e voz editorial | P1 | P | QUOTE, citações existentes e transclusões; preserva texto. | Não reavaliado | — | Modelo específico de excertos, traduções e atribuições editoriais. |
| UI-EDI-006 — Semântica tipográfica, caracteres e listas estruturadas | P1 | P | Org de origem, listas e ênfase preservadas por exportação; ASCII não altera texto científico. | Não reavaliado | — | Semântica tipográfica completa na TUI, listas aninhadas e matriz de destinos. |
| UI-EDI-007 — Notas finais, notas de capítulo e comentários marginais | P1 | P | Notas finais estruturais contínuas em escolha de exportação, sem duplicar calls. | Não reavaliado | — | Modo persistente por obra, série por capítulo, notas marginais e endnotes nativas. |
| UI-EDI-008 — Referências cruzadas e numeração de elementos | P0 | P | Resolvedor tipado central, validação de rótulos, ordem, rótulo em CUSTOM_ID, índice de objetos; teste referencias_editoriais_e_listas. | Não reavaliado | — | Numeração hierárquica e políticas por capítulo, links nativos/página e navegação direta chamada-destino. |
| UI-EDI-009 — Sumário, listas automáticas e navegação estrutural | P1 | P | Sumário opcional 1–6, listas de objetos identificados, índice STU145 com retorno; exportação real. | Não reavaliado | — | Campos e hyperlinks nativos, títulos curtos e política de exclusões. |
| UI-EDI-010 — Glossário, siglas, abreviaturas e símbolos científicos | P2 | P | Tipos glossário/siglas manuais existentes. | Não reavaliado | — | Registro de termos, variantes, símbolos e listas geradas por marcação. |
| UI-EDI-011 — Índice remissivo, onomástico e entradas hierárquicas | P2 | N | Não implementado. | Não reavaliado | — | Índice remissivo/onomástico explícito e paginação real do artefato. |
| UI-EDI-012 — Apêndices, anexos, suplementos e materiais de apoio | P1 | P | Apêndices e anexos como tipos manuais, ordem/retirada não elimina texto. | Não reavaliado | — | Manifesto/seleção de suplementos, ativos congelados, verificação de licenças. |
| UI-EDI-013 — Blocos formais: definições, proposições, teoremas e demonstrações | P2 | P | Blocos formais Org, rótulos por tipo, sem execução, leitor e paginação; teste blocos_formais_e_navegacao_editorial. | Não reavaliado | — | Ambientes LaTeX especializados, regra por tipo, vínculo demonstração e blocos aninhados. |
| UI-EDI-014 — Legendas, créditos, fontes e notas específicas de objetos | P1 | P | Legendas/fontes e metadados de figura; rótulo e legenda em tabela/fórmula/código e transclusão unitária. | Não reavaliado | — | Notas de objeto/célula, subfiguras, descrição alternativa e créditos estruturados. |
| UI-EDI-015 — Comentários editoriais, erratas e aparato crítico | P1 | P | Comentários privados omitidos pelo compilador; histórico existente. | Não reavaliado | — | Errata versionada, aparato crítico e pendências editoriais estruturadas. |
| UI-EDI-016 — Integração de interface, matriz de formatos e verificação | P0 | P | Modelo compartilhado de composição, formulário, biblioteca e matriz de formatos testados no recorte. | Não reavaliado | — | Fixture integral, manifesto/snapshot por perfil, prévia e aprovação de perdas, todos os elementos. |
| UI-ACS-001 — Modos independentes e redundância | P0 | P | NO_COLOR independente, glyphs fallback, contraste; teste ascii_preserva_texto_cientifico. | Parcial reforçado | NO_COLOR, ASCII e leitor de tela real aprovados; preservação de texto científico nos testes. | Cobrir todas as profundidades de cor, TERM=dumb, TTY ausente e semântica em cada painel; identificar tecnologia assistiva. |
| UI-ACS-002 — Interação completa por teclado | P0 | P | Teclado existente e alternativas, novos controles e/c/A/I/R. | Parcial reforçado | Atalhos, navegação e cancelamento aprovados em campo. | Todas as operações apenas por teclado alfabético/comandos, em todas as zonas. |
| UI-ACS-003 — Terminal pequeno e redimensionamento | P1 | P | Testes janela_pequena e terminal_real existentes; índice e foco persistem. | Verificado no recorte | PTY e janela pequena; resize manual sem perda de estado, cancelamento aprovado. | Comprovar toda a sequência normativa de dimensões e estados de formulário/leitor antes de promover aceitação integral. |
| UI-ACS-004 — Ciclo de vida e latência | P1 | V | Testes desenho_sem_disco, orcamento_de_desempenho, terminal_real e ciclo de vida. | Verificado no recorte | CTest design/panels, ciclo de vida PTY; draw p95 máximo de 0,105 ms nas duas medições da Bibliotheca. | Abertura de acervo em 720+ ms e consulta de busca em 1,1 s; medir outras famílias e cargas. |
| UI-VER-001 — Inventário por painel e por ação | P1 | P | Matriz de requisitos, código e testes; inventário focal de STU110/142/145/146/148. | Não reavaliado | — | Inventário completo de painel × ação × screenshot. |
| UI-VER-002 — Protótipos e comparação controlada | P1 | P | Snapshots anteriores e novos em 80/100/120; comparação do diff. | Não reavaliado | — | Protótipos pareados em todos os pilotos, aprovação humana de estilo. |
| UI-VER-003 — Gates automatizados de design e painéis | P1 | P | CTest existente mantido, testes de domínio/ASCII/novas telas adicionados. | Parcial reforçado | 22/22 grupos CTest, NO_COLOR 2/2; cinco jobs de CI passaram. | Inventariar cobertura e testes que falham ante cada regressão deliberada. |
| UI-VER-004 — Medidas de usabilidade úteis | P1 | N | Não realizada medição humana controlada de tarefas. | Não reavaliado | — | Testes de usabilidade com mantenedor. |
| UI-VER-005 — Cenários de regressão e dados extremos | P0 | P | Testes autoria múltipla, fonte privada, rodapé, rótulo ausente, erro e anonimização; suíte anterior. | Parcial reforçado | Escala, resize, FAT/exFAT, ENOSPC e recuperação testados; demais testes de domínio passaram. | Fixture editorial integrada e cobertura explícita de todos os cenários de aceitação. |
| UI-VER-006 — Artefatos e ajuda sincronizados | P1 | P | Documentação atualizada, guia de painel e registro CLI. | Não reavaliado | — | Sincronização/revisão de todo manual e mídia do projeto. |

## Atualização na revisão da 1.4.0

| Requisito | Situação | Evidência | Lacuna |
|---|---|---|---|
| UI-CMD-011 — Feedback de processamento | Atendido para os comandos que contam | `Context::step` e `ProgressReport`; linha de mensagem, estado (`EM ANDAMENTO 40 % (=010)`) e STU010 com medidor; no shell, uma linha da saída de erros só num terminal. Contam: backup cria, verifica e restaura (arquivos), importação de arquivo da Bibliotheca (registros), ajuste da Memoria (passos); nomeiam o passo: exportação do manuscrito, Exemplaria e prova sintética. Cancelamento em STU010 estendido a todo comando que lê `Context::stop`, com o backup parado em poucos megabytes. Testes `ui_cmd_011_andamento_contado_e_cancelamento`, `mem_007_ajuste_validado` e ensaio manual em PTY (backup de 200 MB cancelado sem rastro no destino). | Indexação, publicação da Praesentatio e consultas de rede ainda não relatam passos. |
| UI-TXT-004 — Estados vazios com utilidade | Atendido para as tabelas | Toda tabela de painel tem texto próprio com o fato e o próximo passo; teste `estados_vazios_dizem_o_proximo_passo`, que encontrou e corrigiu STU114, STU116 e STU147 sem texto e melhorou seis outros (STU000, STU027, STU102, STU132, STU165, módulos). | Campos vazios de fichas continuam com o traço da seção 6.2, sem próximo passo. |

