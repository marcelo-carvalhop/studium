# Mudanças

## 0.5.0 — Scriptorium

- Estrutura do manuscrito, criação de seções, leitor compilado e sessão de transcrição A4/B5.
- Transclusões Org, figuras referenciadas, citações, progresso persistente e exportação limpa.

## 0.4.1 — Notae: rigor e rastreabilidade

- Estados epistêmicos explícitos e confirmação vinculada ao conteúdo.
- Âncoras com versão e SHA-256 da fonte, página PDF, parágrafo de texto e timestamp.
- Espelhos do Scriptorium verificáveis, sincronização explícita e exportação de trechos sem metadados internos reconhecidos.
- Versões nomeadas e restauração preservando a versão corrente.
- Índices vivos, captura rápida Alt+n e decisões metodológicas datadas.
- Execução Python/R e renderização LaTeX opcionais, isoladas por Bubblewrap; sem fallback fora da sandbox.
- Realce lexical no leitor Org/Markdown e guias contextuais atualizados.

## 0.4.0 — Notae

- Catálogo de notas com ficha, identificador estável, 17 tipos, etiquetas, filtros e arquivamento reversível.
- Conteúdo local em Org, Markdown e LaTeX com modelos; incorporação de documentos existentes sem alteração.
- Vínculos entre notas, backlinks, referências bibliográficas, histórico de criação/edição e diário por data.
- Tarefas, compromissos e prazos vinculados diretamente à Agenda Org, sem duplicar os dados.
- Chamadas por ID no manuscrito, expansão segura de trechos no mesmo formato e citação pela chave bibliográfica.
- Guias contextuais em todos os novos painéis; testes de persistência e integração.

## 0.3.2 — Bibliotheca: leitura e auditoria

- Consulta por PMID (PubMed), ISBN (Open Library) e arXiv (DOI/CSL JSON), apenas por identificadores exatos; sem buscador acadêmico.
- Complementação de campos vazios, preservando valores já inseridos; verificação do dígito ISBN e equivalência ISBN-10/13 na detecção de candidatos duplicados.
- Estado manual de leitura, com filtro, data e histórico; registros anteriores permanecem não informados.
- Consulta opcional Unpaywall pelo DOI já presente no acervo, sem download automático.
- STU117: auditoria local, somente leitura, de fontes, campos, duplicatas e chaves de citação reconhecidas nos manuscritos.
- Ajuda contextual dos painéis, inclusive histórico e estilos.

## 0.3.1 — Bibliotheca: aquisição e curadoria

- Consulta e importação por DOI: Crossref e negociação CSL JSON no resolvedor DOI, sem credencial; data e origem por campo.
- Extração de PDF local via Poppler, com complemento por DOI sob solicitação.
- Importação de BibTeX/BibLaTeX, RIS e CSL JSON, com arquivo original preservado, relatório, simulação e detecção de duplicatas.
- Registros sem fonte ficam pendentes; anexação posterior mantém a chave. Exportação inclui pendentes apenas com opção explícita.
- Filtros combináveis no catálogo e no CLI; última consulta e número de aberturas bem-sucedidas registradas.
- Acesso à web para metadados não altera a data bibliográfica de acesso à fonte.

## 0.3.0 — Bibliotheca

- Catálogo por projeto (STU110–STU114, STU116), com identidade visual da 0.2.0.
- Fonte obrigatória, cópias de arquivos, versões web e SHA-256.
- Metadados bibliográficos, etiquetas, prevenção de duplicatas e incorporação de registros legados com chave preservada.
- Retirada reversível, ocultação, linha do tempo e notas/ensaios vinculados no Notae.
- Exportação BibTeX, BibLaTeX, RIS, CSL JSON e bibliografia formatada via Pandoc; estilos CSL instaláveis por projeto.
- Consultas locais registradas separadamente do acesso efetivo à web; arquivos anteriores preservados.
- Documentação e testes específicos da Bibliotheca.

## 0.2.0

Reescrita em C++20, com novo design. Os arquivos em `~/Studium` continuam os mesmos.

- Interface de terminal institucional: painéis numerados, campos com pontilhado, coluna de operações, linha de comando permanente. Regras em `docs/DESIGN.md`.
- Tela do projeto com ficha, régua do tempo, calendário interativo, agenda, módulos e versões.
- Novo projeto com perguntas sobre natureza, vínculo, pesquisa, prazo e norma, e cronograma proposto.
- Agenda em Org: tarefas, reuniões, marcos, notas e entrega final.
- Registro de versões em um repositório Git local por projeto, refletido no calendário.
- Lançador de comandos na interface e os mesmos comandos no shell, com completar para bash, zsh e fish. `studium tcc` abre o projeto `tcc`; `=162` abre o painel de código STU162.
- Integrações com Emacs, Vim e Neovim, instaladas sem alterar a configuração da pessoa.
- Atualização automática da tela quando um arquivo muda fora do Studium.
- Os comandos da 0.1.1 continuam válidos.

Mudanças a observar:

- `project.json` passa ao formato 2 quando a ficha é gravada; a 0.1.1 não lê esse formato.
- Criar passou a ser `n`. As letras antigas, `a` (criar) e `o` (abrir), continuam valendo nos módulos e na tela inicial; na agenda, `a` adia.
- `i` (informações) deixou de existir: a versão está na linha de estado e na ajuda; o ambiente, em `studium diagnostico`.

## 0.1.1

Versão em Python, com Textual.

## 0.6.0 — Investigatio e composição do manuscrito

- Investigatio: objetivos, hipóteses, protocolos, execução Python/Jupyter em subprocesso, registro de reprodução, resultados, diário e prazos.
- Scriptorium: biblioteca de materiais, criação múltipla, composição independente, leitor principal e exportação em formatos acadêmicos, integração de dados CSV experimentais.
- Emacs e Vim/Neovim: inserção de materiais no cursor do buffer.
