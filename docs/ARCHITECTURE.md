# Arquitetura e roteiro

Studium 1.5.0, Firmitas.

## Princípios

- **Arquivos são a fonte de verdade.** Org para o que a pessoa lê e escreve (notas, cartões, pautas), BibTeX para referências, JSON só para identificação, configuração, estado calculado e manifestos. O programa não guarda segunda cópia de nada; o que ele calcula, recalcula a partir dos arquivos.
- **Uma linguagem de comandos.** Interface, shell e editores executam os mesmos comandos, definidos em um só lugar.
- **Local.** A rede só é usada a pedido (DOI, acesso aberto, estilos CSL), e os experimentos isolados não a têm. Nada sai do projeto sem a pessoa escolher, e o que sai pela Praesentatio passa por auditoria.
- **Sem dependências de interface.** Compilador de C++20 e, para versões, o programa `git`; `gzip`, para a cópia do projeto e os backups. Opcionais: o Bubblewrap isola a execução, o `age` cifra backups, o `prlimit` aplica limites.
- **Sem login.** Cada usuário do sistema tem o seu espaço, e as permissões do sistema o protegem (abaixo).

## Regras do código

Valem para qualquer alteração. As das telas, das teclas e dos textos estão no [guia de design](DESIGN.md); estas são as do código.

- Sem `std::regex`, `std::filesystem` e streams em `src`: os padrões de texto estão em `src/core/markup`, os arquivos em `base/files`.
- Nenhum `new` nem `delete` à mão: cada recurso tem um dono que o libera também numa exceção.
- Nenhuma biblioteca nova. O que vem de fora é programa chamado com argumentos (`git`, `gzip`, `ssh-keygen`, `age`, `bwrap`), nunca por um shell, sempre por `process::run`: com tempo-limite, cancelamento e o grupo de processos encerrado junto. O Git, por `process::git`, sem as variáveis `GIT_*` de quem chamou.
- Código que a pessoa pede para rodar (experimentos, código e fórmulas das notas) passa por `isolamento::run`; rodar sem isolamento é `isolamento::run_local`, chamado só quando a pessoa pede o perfil local.
- O registro local (`base/log`) recebe códigos, módulos, operações, contagens e o erro do sistema; nunca um texto, um título, um caminho de conteúdo, uma chave ou uma senha.
- Os arquivos da pessoa são dela: altere só as linhas necessárias, preserve o que não conhece e nunca siga links simbólicos. Formato e estado de um texto se leem e se escrevem por `core/genres`.
- Toda alteração de dados é um comando (o `commands()` do módulo, registrado em `src/app/commands.cpp`), e a versão é registrada por `record_change()` (`core/alteracao`). O que um comando é (`Command`, `Arguments`, `Context`, `Result`) está em `core/command`; o que roda em segundo plano, o que pode ser cancelado e o que resume uma tabela num script, o próprio comando declara (`Course`), não uma lista na moldura ou no shell.
- Um arquivo de `src` tem no máximo 2.000 linhas e 160 colunas, e todo cabeçalho começa dizendo o que o módulo é (`codigo_enxuto_e_legivel`). Um módulo que cresce se divide em arquivos que partilham o primeiro nome (`bibliotheca_importacao.cpp`), com o que as partes dividem num cabeçalho interno (`bibliotheca_interno.hpp`); o cabeçalho público continua um só.
- Nenhuma exceção derruba a interface: o desenho de uma tela, uma tecla, a linha de comando e o que uma linha de execução entrega passam por `App::attempt` ou pelo seu equivalente na moldura (DESIGN 5.1), e uma linha de execução nunca deixa escapar uma.
- Autoria e datas de criação não mudam: a origem do projeto só recebe acréscimos, por `core/origem`.
- Temporários nascem na área privada (`files::Temporary`) e somem em toda saída; tudo o que o Studium cria é 0600 ou 0700; nada que venha de fora cresce na memória sem teto (`files::kMaxText`, os limites de `process::capture`, de `tar::Limits` e do JSON). Um leitor novo de dados de fora ganha um alvo em `tests/fuzz`.
- Nenhuma senha passa pelo Studium: um programa que pergunta uma roda por `process::with_terminal`, que empresta o terminal.
- Uma configuração nova é uma linha da tabela de `core/settings`, e a Configuração geral, `config define` e `config mostra` a mostram sozinhos.
- O Diarium não pertence a projeto nenhum: nada dele entra em versões, exportações, publicações ou na sessão de um projeto.
- Comandos, teclas e códigos de painel existentes não se renomeiam nem se removem.

## Camadas

```text
src/base     texto UTF-8, datas, JSON, arquivos, processos            não conhece o Studium
src/core     projetos, documentos, agenda em Org, versões em Git      não conhece a interface
src/term     teclado, tela em células, terminal real                  não conhece o Studium
src/ui       tema, campos, tabela, formulário, calendário, régua      conhece o domínio só pela agenda
src/app      moldura, navegação, comandos, shell, editores            junta tudo
src/panels   uma tela por arquivo ou família de telas                 usa ui e app
```

Uma camada só inclui as que estão acima dela nesta lista, com duas exceções: `src/term` desenha com os tokens de `ui/theme`, e a `App` (`app/app*.cpp`) monta as telas por `panels/panels.hpp`. `src/core` pode ser usado sem terminal, e é assim que os testes o usam.

Dentro de `src/core`, um módulo é um cabeçalho e os arquivos que partilham o seu primeiro nome. A fundação (`workspace`, `catalog`, `markup`, `history`, `command`, `alteracao`, `origem`, `assinatura`, `genres`, `settings`) só inclui a si mesma; o que amarra os módulos sobe para cima deles, como a criação de um projeto (`core/fundacao`). Os módulos não formam ciclos. No conhecimento, cada módulo vê só os que estão abaixo dele: a Bibliotheca não vê ninguém; as Notae veem a Bibliotheca; a Investigatio e a Memoria veem as Notae; o Scriptorium vê as Notae e a Bibliotheca; a promoção vê as Notae e o Scriptorium; as obras (`manuscript`) veem todos esses. O que um módulo mostra de outro acima dele chega como dado, reunido por `core/conhecimento`, que vê todos: as âncoras das notas para a auditoria e a conferência das fontes da Bibliotheca, as citações dos textos para a exportação e a auditoria por citação, as hipóteses, os cartões e os textos promovidos que levam a uma nota para a tabela dos seus vínculos. Os comandos que precisam disso (`referencia nota`, `referencia ensaio`, `referencia auditoria`, `referencia exporta`, `referencia fontes confere`, `notae vinculos`, `notae vinculos confere`) são declarados ali e voltam, no registro, ao lugar que sempre tiveram na ajuda; o trabalho de cada um continua no seu módulo, que recebe o que precisa como argumento e nunca o busca. As matrizes de literatura, cujas células podem levar uma nota como evidência, são um módulo próprio acima da Bibliotheca e das Notae (`core/matriz`). O teste `camadas_e_dependencias` confere tudo isso a cada compilação, e `registro_dos_comandos` guarda o registro inteiro em `tests/registro.txt`: um comando que muda de módulo mantém nome, apelidos, argumentos, opções e o modo de execução.

| Arquivo | Papel |
|---|---|
| `core/workspace` | Leitura e busca dos projetos e da configuração. Caminhos sempre verificados por `files::safe`. Não conhece nenhum módulo |
| `core/fundacao` | A criação de um projeto: as pastas de cada módulo, a ficha, a bibliografia, a agenda com os marcos pedidos e a origem, montados numa pasta própria e renomeados para o lugar no fim |
| `core/command` | O que é um comando: `Arguments`, `Context` (com `stop` e `step`), `Result`, `Option`, `Scope`, `Course` e `Command`. Cada módulo declara os seus com estes tipos; o registro está em `app/commands` |
| `core/alteracao` | `record_change()`: a origem de um projeto antigo fixada na primeira alteração, e a alteração registrada como versão quando o projeto tem histórico e o registro é automático |
| `core/markup` | Os padrões de Org, Markdown e LaTeX (citações, figuras, vínculos para notas, etiquetas, DOI), lidos à mão em tempo linear. O Studium não usa `std::regex` |
| `core/genres` | Formatos de texto (capítulo, seção de artigo, diário, ensaio, conto, poema, resumo, conclusão) e estado (em redação, em revisão, pronto): o cabeçalho de um texto, lido e alterado linha a linha, e a conferência do resumo pela NBR 6028 |
| `core/diarium` | O diário pessoal em `Diarium/`, fora dos projetos: entradas por data, materiais de todos os projetos, citações pelas bibliografias do cabeçalho, agenda pessoal |
| `core/fsrs` | O modelo FSRS-6 em números e o ajuste dos 21 parâmetros às revisões de uma pessoa (derivadas exatas em modo direto, Adam, penalidade L2); sem arquivo e sem relógio |
| `core/memoria` | Cartões em Org, com o identificador escrito (`:ID:`, `#+MEMORIA[id]:`), agendamento FSRS-6 com os parâmetros da pessoa, estado em `.studium/memoria_estado.json`, cartões gerados de fichamentos; `id_plan` e `write_ids` escrevem os identificadores que faltam (`memoria ids`) |
| `core/praesentatio` | Pacotes, modelos de pauta, composição seletiva, auditoria (com a conferência de cada figura pela limpeza e os possíveis identificadores de uma edição anônima), escrita em Markdown, LaTeX e HTML, citações pelo CSL do projeto (Pandoc), perfis de destinatário |
| `core/praesentatio_composicao` | A composição de um pacote: os itens lidos dos módulos (`Sources`), a conferência de cada figura, o que é privado deixado de fora e o que pode identificar a autoria |
| `core/praesentatio_escrita` | A escrita de um pacote composto em Markdown, LaTeX (artigo e Beamer) e HTML, com as citações pelo CSL do projeto ou na forma interna, numerada quando o próprio estilo diz `citation-format="numeric"` |
| `core/praesentatio_comandos` | Os comandos da Praesentatio: a prévia e a publicação dela, byte a byte, a verificação e a comparação de edições, o relatório de mudanças; o que eles e a composição partilham está em `core/praesentatio_interno.hpp` |
| `core/praesentatio_reunioes` | As reuniões de orientação em `Praesentatio/Reunioes/`, os compromissos que a agenda lê nelas e a ata publicada sem as notas privadas |
| `core/limpeza` | A limpeza dos metadados de uma figura, numa cópia: PNG, JPEG e GIF por blocos (só os que desenham ficam), SVG por texto (comentários, metadados, atributos de editor), com o conteúdo ativo e as buscas externas apontados; os formatos que ela não lê ficam como não verificáveis |
| `core/anonimato` | Os termos que identificam a autoria (nomes, sobrenomes, instituição, orientação, e-mail, ORCID) e a procura deles no texto e nos bytes de um arquivo, para a edição anônima |
| `core/revisao` | Comentários de revisão e pareceres de terceiros, fora do texto, em `Scriptorium/Revisao/comentarios.json`, com o trecho, a âncora e as respostas |
| `core/submissoes` | As submissões: o registro, as rodadas congeladas com as impressões digitais, os pareceres e as respostas, e a conferência de tudo |
| `core/perfis` | Os perfis de formatação (os embutidos e os da pessoa), as variáveis que eles dão ao LaTeX e a ficha de pré-verificação de uma obra |
| `core/bibliotheca_metadados` | A consulta de metadados por DOI, PMID, ISBN e arXiv e a fusão com o registro (`core/bibliotheca_interno.hpp`) |
| `core/bibliotheca_importacao` | As entradas: por identificador, com ou sem a fonte, de um PDF, de um arquivo inteiro de outro gerenciador (BibTeX, BibLaTeX, RIS, CSL JSON), e a localização aberta de um DOI |
| `core/bibliotheca_exportacao` | As saídas: CSL JSON e RIS de um registro, os estilos CSL (lista e instalação) e a exportação de uma seleção |
| `core/bibliotheca_auditoria` | A auditoria local (STU117): fontes, metadados, duplicatas e citações, sem a rede |
| `core/bibliotheca_fontes` | A conferência de cada versão das fontes pelo SHA-256, com as somas num cache descartável e as âncoras que recebe; a recuperação de uma versão de uma cópia de segurança; a captura de uma página com os seus recursos |
| `core/bibliotheca_cache` | As consultas bibliográficas guardadas no cache do usuário, com validade por tipo; a consulta que a usa (`lookup_kept`) |
| `core/bibliotheca_curadoria` | A origem de cada campo e as divergências, as duplicatas e a fusão reversível, a situação editorial, a fila de curadoria e a escolha do que uma exportação leva, com as citações que quem a chama encontra (`bib::Citing`) |
| `core/matriz` | As matrizes de literatura, uma por arquivo em `Bibliotheca/Matrizes/`: um módulo acima da Bibliotheca e das Notae, porque uma célula pode levar uma nota como evidência |
| `core/resultados` | O formato dos resultados de uma execução, conferido antes de publicar, e a estatística descritiva de referência |
| `core/investigatio_execucoes` | O manifesto de cada execução, a execução ativa e a sua atualidade, a lista, a comparação e a ativação de execuções, os lotes, o pacote reproduzível e a conferência dos vínculos (`core/investigatio_interno.hpp`) |
| `core/investigatio_protocolo` | O protocolo por seções e por tipo de investigação, a tabela de variáveis e os parâmetros de uma execução, o pré-registro e as emendas, a conferência do ambiente e as evidências das hipóteses |
| `core/notae_leitura` | A leitura de uma nota: o corpo como o editor o gravou, o texto publicável, o trecho de uma transclusão, a renderização com as citações e o estado epistêmico |
| `core/notae_comandos` | Os comandos das notas: nova, adota, altera, arquiva, liga, agenda, diário, âncora, evidência, versões, espelho, captura, decisão; as âncoras que deixaram de valer; a nota feita na pasta de uma referência (`core/notae_interno.hpp`) |
| `core/notae_execucao` | A execução dos blocos de código e das fórmulas de uma nota, pelo executor isolado (`core/notae_interno.hpp`) |
| `core/notae_conhecimento` | Os vínculos de uma nota nos dois sentidos, lidos uma vez por projeto, com o que os módulos acima dizem das notas (`notae::Outside`), e a sua conferência; as relações com tipo e motivo; mover uma nota reescrevendo os links para ela numa transação; a comparação de versões; os modelos da pessoa em `Templates/Notae`; a fila de revisão epistêmica; as decisões com alternativas e prazo (`core/notae_interno.hpp`) |
| `core/conhecimento` | O que atravessa os módulos do conhecimento: reúne o que a Investigatio, a Memoria, o Scriptorium e as Notae sabem e o entrega a quem o mostra; declara os sete comandos que precisam disso, cada um com o comando que ele segue na ajuda |
| `core/indice` | O índice da busca no cache do usuário (palavras e metadados de cada documento, relido só no que mudou), a gramática dos filtros e a busca, que lê sempre o arquivo atual; `indice reconstroi` e `indice situacao` |
| `core/scriptorium_compilacao` | A compilação de um texto do Scriptorium em blocos, linha a linha: versos, citações longas, cenas, objetos numerados, termos do glossário, marcas do índice, notas de rodapé e transclusões (`core/scriptorium_interno.hpp`) |
| `core/scriptorium_comandos` | Os comandos dos textos: texto, chamada, fragmento, leitura, transcrição, objetos |
| `core/scriptorium_citacoes` | O que os textos citam, para a escolha por citação da Bibliotheca: todos os textos, um deles, ou os de uma obra, compilada quando toma partes de textos |
| `core/manuscript` | As obras de um projeto: seções e chamadas, a ficha editorial de cada uma, a leitura e a gravação do arquivo de composição (`core/manuscript_interno.hpp`) |
| `core/manuscript_auditoria`, `_exportacao`, `_comandos` | A auditoria de uma obra por linha e os aceites; a exportação conferida (a auditoria, a composição, Pandoc e latexmk isolados, o que cada formato não leva); os comandos das obras |
| `core/scriptorium`, `core/manuscript` | Compilação dos textos (versos, citações longas, cenas, objetos numerados, termos do glossário, marcas do índice, transclusões vivas e fixadas), transcrição, bibliotecas de redação, a composição final como arquivo de `#+INCLUDE:`, com os elementos gerados, a sua auditoria por linha e os aceites, a comparação de versões e a exportação conferida, isolada pelo `core/isolamento` |
| `core/agenda` | Lê datas de todo `.org` do projeto; altera só as linhas envolvidas; o `:ID:` de um título é a identidade do compromisso; as gavetas `:PROPERTIES:` e `:LOGBOOK:`, as sessões `CLOCK:`, o `CLOSED:` e as datas de uma série, calculadas numa janela, nunca gravadas |
| `core/planejamento` | Séries (exceções, conclusão de uma ocorrência ou da série), dependências `:BLOCKER:` e ciclos, impacto, durações, datas reais, linha de base e desvios, o caminho crítico (CPM) e o replanejamento numa transação, a semana, o cronograma e as sessões de trabalho |
| `core/planejamento_ical` | iCalendar (RFC 5545) local: exportação com UID estável, importação com prévia, deduplicação pelo UID, conflitos e o que não é suportado |
| `core/history` | Chama o Git com argumentos, sem shell, sem ganchos e sem paginador; registra cada versão num índice próprio (`GIT_INDEX_FILE`), só com os arquivos da mudança, e só avança o histórico se ninguém o avançou no meio (`update-ref` com o valor anterior); antes de restaurar, guarda o estado atual numa versão ou numa cópia privada conferida; junta as versões num pacote quando os objetos soltos chegam ao limite da configuração, sem `prune` nem expiração do reflog (na interface, por `app/manutencao`), diz quanto o histórico ocupa, e deixa de fora o que uma linha do `.gitignore` manda (as fontes da Bibliotheca) |
| `core/origem` | A origem do projeto em `.studium/origem.json`: autoria original, data de criação, coautorias e eventos, só por acréscimo; conferida contra a cadeia de versões registradas |
| `core/copia` | A cópia do projeto inteiro (`.studium`): tar com gzip, manifesto com o SHA-256 de cada arquivo, histórico em pacote do Git; a conferência e a importação, que verificam tudo antes de tocar no espaço |
| `core/assinatura` | A assinatura das cópias com a chave SSH da pessoa, pelo `ssh-keygen` (`-Y sign` e `-Y verify`, uso `studium`); as chaves encontradas, a chave do Studium, as chaves conhecidas e como uma chave é conhecida. Nenhuma senha passa por ele |
| `core/lixeira` | A Lixeira dos projetos excluídos: levar um projeto inteiro (um `rename` no mesmo disco), listar, restaurar com outro identificador, apagar de vez, esvaziar, e o apagamento automático depois do prazo, chamado ao abrir o Studium e antes de cada comando do shell |
| `core/credito` | Os 14 papéis do CRediT (identificador, nome em português e em inglês, o que cada um quer dizer), os papéis em vigor de cada pessoa, lidos dos eventos da origem, a declaração de contribuição e os comandos `projeto papel` e `projeto papeis` |
| `core/settings` | A tabela das configurações do espaço: nome, chave guardada, rótulo, seção, opções e ajuda. A Configuração geral, `config define` e `config mostra` a leem; `review` confere o arquivo sem alterá-lo, e `trusted` só dá um valor que pode ser usado por quem apaga (a Lixeira) |
| `core/espaco` | A proteção do espaço: permissões, temporários de processos encerrados, cópias de editores, trocas, travas e vínculos; sem seguir vínculos e sem remover o que guarda algo da pessoa |
| `app/commands` | O registro de comandos: os gerais e os de cada módulo, na ordem em que a ajuda os lista; a busca por nome (`find_command`) e a leitura das opções (`parse_arguments`) |
| `app/commands_project`, `_agenda`, `_versions`, `_workspace` | Os comandos gerais: `ir`, `projeto`, `nota`, `busca`; a agenda do projeto; `versao` e `comandos`; `editor`, `config`, `tutorial`, `iniciar`, `indice`, `caminho`, `completar`, `tela`, `ajuda`, `sair` (`app/commands_interno.hpp`) |
| `app/commands_screens` | As telas e o que as abre: `panel_names`, os destinos do lançador e de `studium indice`, os grupos de comandos de cada tela (`command_groups`) e os comandos do que cada tela mostra (`screen_commands`, a ajuda STU091) |
| `app/cli` | O shell: as palavras viram um comando do registro, o resultado é impresso, e o andamento vai a uma linha da saída de erros num terminal |
| `app/app` | O ciclo de vida, o laço de eventos, o projeto aberto, a pilha de painéis e a navegação; a retomada ao fechar e ao abrir |
| `app/app_frame` | A moldura: as teclas antes e depois do painel, o cabeçalho, a linha de mensagem, a de comando, o rodapé e a linha de estado, a tela que falhou ao se desenhar, e `studium tela` |
| `app/app_execution` | O que a pessoa pede: a linha de comando, o comando lento na sua linha de execução com andamento e cancelamento, o que o resultado pede à interface, os editores e visualizadores |
| `app/retomada` | A tela e a linha em que se parou, em `$XDG_STATE_HOME/studium/sessao.json`, por identificador, nunca por texto. O arquivo e a configuração guardam o nome `sessao` |
| `app/teclas` | As ações gerais e as teclas próprias por perfil de terminal (`.studium/teclas.json`); `teclas` e `teclado testa` |
| `app/manutencao` | A compactação dos históricos numa linha de execução própria, em prioridade baixa: um trabalho por repositório, nunca duas vezes dentro de um minuto, cancelada ao fechar |
| `app/launcher` | A linha de comando da interface: candidatos, completar e o histórico, do qual só se guarda o que `keep_in_history` permite |
| `app/session` | O projeto aberto (a classe `Session`), carregado uma vez e compartilhado pelos painéis; inclui os cartões e o resumo do dia da Memoria |
| `app/editors` | Instala as integrações e monta a linha de comando do editor |
| `ui/theme` | Os tokens de cor e os sinais |
| `base/sha256` | SHA-256 para os manifestos de publicação e da cópia, também por partes, sem programa externo; o de um arquivo é `files::sha256_of` |
| `base/fuso` | Fusos horários pela base do próprio sistema (`/usr/share/zoneinfo`, TZif 1 a 4) e a regra POSIX do fim do arquivo, sem biblioteca e sem mudar o ambiente |
| `base/diff` | A diferença entre dois textos linha a linha (Myers), com o limite de mudanças que mantém a memória pequena, e a forma unificada (`-`, `+`, `@@`) |
| `base/csv` | CSV da RFC 4180 lido e escrito num só lugar: erros com a linha, modo bruto que conta o risco de fórmula e modo planilha que o neutraliza |
| `base/error` | `Error`, a falha esperada (saída 1), e `UsageError`, a linha não entendida (saída 2) |
| `base/tar` | Escrita e leitura de tar ustar e pax, em fluxo: a leitura recusa vínculos, dispositivos, nomes que saem da cópia, repetidos e tamanhos além dos limites; `Stream`, o único fluxo da cópia do projeto e do backup, relê cada arquivo enquanto ele sai e o confere com o tamanho e o SHA-256 tirados antes |
| `base/process` | Programas por `posix_spawn`, sem shell, cada um no seu grupo de processos: `run` com tempo-limite, cancelamento, saída limitada e o fim dito sem ambiguidade (`Ending`); o grupo é encerrado inteiro, com o que o programa começou, também numa sessão própria (procurado pelos pais com o grupo parado); `git` sem o ambiente `GIT_*` de quem chamou; `pipeline` passa um fluxo por vários programas (o `gzip`, o `age`) em memória limitada, com vigia de progresso; `restrict_self` fixa a máscara 077 e desliga a imagem de memória em erro grave; `with_terminal` empresta o terminal a um programa que pergunta uma senha (a interface sai da tela e volta) |
| `base/files` | Leitura tipada (`load`: cada motivo de não ter os bytes é um estado; só um arquivo vazio é sucesso vazio) e `load_for_change`, que recusa o que não leu inteiro; `load_beneath`, que lê um arquivo dentro de uma pasta sem passar por vínculo nenhum nem sair dela (`openat2`); gravação atômica com `fsync` do arquivo e da pasta, que recusa regravar um arquivo que não pôde ser lido; `replace`, que só troca o arquivo se ele não mudou desde a leitura (senão guarda a nova versão ao lado, num `.conflito` com `RENAME_NOREPLACE` ou criação exclusiva); arquivo novo inteiro ou nada nos sistemas que suportam publicação atômica (`link`); criação exclusiva sem sobrescrita no fallback; `copy_verified`, cópia lida de volta; `Input` e `Output`, o leitor de arquivos regulares sem vínculo e o arquivo novo removido se não for mantido, da cópia e do backup; `free_space`; o bloqueio de escrita do espaço (`WriteLock`); remoção por descritores sem seguir vínculos; `Temporary`; e pontos de injeção de falha para os testes. Contratos em [INTEGRIDADE.md](requisitos/INTEGRIDADE.md) |
| `base/transaction` | Vários arquivos como uma operação: conteúdo preparado ao lado e sincronizado, diário em `.studium/transacoes`, as trocas uma a uma; concluída ou desfeita depois de uma queda, sem nunca sobrescrever o que mudou depois |
| `core/recuperacao` | As operações interrompidas: o aviso ao abrir, `recuperacao lista`, `verifica` e `resolve`, e o registro privado do que foi feito |
| `core/isolamento` | O executor isolado: Bubblewrap sem rede, sem a pasta pessoal e com o sistema somente para leitura, só a pasta da execução gravável; os limites por `prlimit` e o tempo de parede; o perfil local, à parte; a medida do que a execução deixou. Usado pelo Investigatio e pela Notae |
| `core/backup` | Backup do espaço inteiro em `tar.gz`, com manifesto do SHA-256 de cada arquivo, cifrado pelo `age` quando pedido; conferência, restauração numa pasta nova, listagem, poda e a lista dos backups feitos (`.studium/backups.json`) |
| `core/integridade` | A auditoria do espaço (códigos estáveis, gravidade, caminho, impacto e ação) e os reparos que não pedem decisão |
| `app/diagnostico` | O que este Studium pode fazer aqui: programa, espaço, pendências, terminal, ferramentas e editores; o relatório exportável sem caminhos pessoais |
| `app/operacoes` | O que roda, o que parou no meio e os últimos backups, lidos do disco: STU010 e `tarefas lista`, `tarefas cancela` |
| `app/watcher` | O acompanhamento das pastas por `inotify`, que diz quando não pode acompanhar (limite, fila transbordada, sistema sem ele) |
| `base/log` | O registro local de falhas, `.studium/registro.log`: códigos, sem conteúdo, 0600, trocado aos 256 kB |

Modelos, integrações de editor e scripts de shell são embutidos no executável por `tools/embed.sh`.

## Fluxo da interface

1. `App::run` espera teclado, sinal, mudança no disco (`inotify`) ou resultado do Git. Parado, acorda uma vez por minuto.
2. A tecla vai ao painel. Se ele não a usa, a aplicação trata as teclas gerais.
3. Uma ação que altera dados executa um comando, grava o arquivo e registra a versão.
4. `Session::reload` relê os arquivos; cada painel da pilha recebe `refresh()`.
5. A moldura e o painel desenham em uma grade de células. Só as células que mudaram seguem para o terminal, em uma atualização sincronizada.

O histórico do Git é lido em outra linha de execução e entregue ao laço principal; a compactação dos históricos roda numa linha de execução própria (`app/manutencao`), que recebe só o caminho do projeto. Um comando lento da interface (o que declara `Course::background`) roda na sua, um de cada vez: o resultado volta por `post`, o pedido de cancelamento vai por `Context::stop` (só aos que declaram `Course::cancellable`: param sem deixar nada pela metade), e o passo que ele relata por `Context::step` fica numa cópia protegida por mutex, que o desenho lê e que acorda o laço no máximo cinco vezes por segundo. Nenhum outro dado é compartilhado entre linhas de execução. Uma fila de vários trabalhos ao mesmo tempo não existe de propósito: cada comando grava sob o bloqueio de escrita do espaço, e dois ao mesmo tempo só esperariam um pelo outro. O que uma linha de execução faz fica dentro de um `try`: uma exceção que escapasse dela encerraria o programa, e o que não pôde ser feito volta ao laço como mensagem (o histórico ilegível vira `History::unreadable`, e a linha de estado diz `versões ilegíveis`).

Fora dos projetos, derivados: o índice da busca em `$XDG_CACHE_HOME/studium/indice/` e a sessão em `$XDG_STATE_HOME/studium/sessao.json` (sem as variáveis, `~/.cache/studium` e `~/.local/state/studium`). Os dois podem ser apagados a qualquer momento; o Studium os faz de novo. Ver [ORDINATIO.md](requisitos/ORDINATIO.md).

## Formatos

**`project.json`, formato 2.** Acrescenta ao formato 1 os campos `nature`, `area`, `institution`, `department` (desde a 0.13.0), `programme` (o curso), `advisor`, `co_advisor`, `question`, `keywords`, `citation_style` e `start_date`. O formato 1 é lido como está e só muda quando a ficha é gravada. Chaves desconhecidas são preservadas.

**`Agenda/agenda.org`.** Cada entrada é um título com data:

```org
** TODO Exame de qualificação :marco:
DEADLINE: <2027-05-03 seg>
```

| Tipo | Forma |
|---|---|
| Entrega final | etiqueta `:entrega:`, com `DEADLINE` |
| Marco | etiqueta `:marco:`, com `DEADLINE` |
| Reunião | etiqueta `:reuniao:`, com a data no corpo |
| Tarefa | `TODO`, com `SCHEDULED` |
| Nota | etiqueta `:nota:`, sem `TODO` |
| Evento | qualquer título com data ativa e sem `TODO` |

A data da entrega existe só aqui. Títulos com data em outros documentos Org do projeto também entram na agenda. `#+TODO:` é respeitado.

**Versões.** Um repositório Git por projeto, em `Proiecta/<id>/.git`. Se o projeto já for um repositório seu, o Studium usa o que existe. Uma versão a cada mudança feita pelo Studium e a cada edição aberta por ele que mudou o arquivo; nada a cada abertura. As fontes da Bibliotheca ficam fora: a linha `/Bibliotheca/Referencias/*/Fontes/` do `.gitignore` (o Studium a escreve num projeto novo e a acrescenta, com um comentário, na primeira mudança da Bibliotheca de um projeto antigo, tirando do índice o que já estava registrado, sem tocar na pasta). O histórico não é reescrito: as versões antigas guardam as fontes que já tinham. Depois de cada versão, e ao fechar o projeto, `git gc` junta os arquivos soltos num pacote quando passam de 256 (configuração `compactacao`: 256, 1024 ou manual; `versao compacta` a qualquer hora), com `gc.pruneExpire=never` e o reflog sem expiração: nada se apaga. Na interface, isso roda em segundo plano.

**Memoria.** Cartões são títulos de `Memoria/*.org` com `:cartao:`, `:questao:` ou `:exercicio:`, e linhas `#+MEMORIA:` (ou `#+MEMORIA[id]:`, com o identificador) em Notae, Investigatio e Scriptorium. O estado de cada cartão (estabilidade, dificuldade, próxima revisão, histórico) fica em `.studium/memoria_estado.json`, chaveado pelo identificador do cartão: o escrito (`:ID:` da gaveta, `[id]` da linha), ou, sem ele, um feito da pergunta, até `memoria ids` escrevê-lo. Formato em [docs/modulos/MEMORIA.md](modulos/MEMORIA.md).

**Formato e estado de um texto.** Duas linhas do cabeçalho, `#+STUDIUM_FORMATO:` e `#+STUDIUM_ESTADO:`, lidas no bloco de palavras-chave que abre o arquivo. Sem elas, o texto é livre e está em redação. Um comando que as muda reescreve só a linha, ou a acrescenta logo depois de `#+TITLE:`.

**Composição final.** `Scriptorium/Estrutura/manuscrito.org` tem o título da obra e uma chamada por texto: `* Título` seguido de `#+INCLUDE: "../texto.org" :lines "N-" :minlevel 2`, em que `N` é a primeira linha depois do cabeçalho do texto. A lista de links da 0.7.0 continua sendo lida e vira chamadas na primeira mudança. Cada obra além da principal é outro arquivo da mesma pasta, `Scriptorium/Estrutura/<obra>.org`, com `#+STUDIUM_OBRA: artigo` (ou `livro`, `texto`) no cabeçalho; as retiradas vão para `Scriptorium/Estrutura/Retiradas/`.

**Origem.** `.studium/origem.json`, somente leitura (0400), formato 1: `projeto`, `titulo`, `autoria` (os nomes originais), `criacao`, `coautoria` (nome, data, quem acrescentou), `chaves` (as que assinaram cópias: nome, chave pública, impressão digital, data; um complemento dos eventos `chave`, que são o registro e que a 0.9.0 conserva) e `eventos` (entre eles `papel` e `papel retirado`, os papéis CRediT: "Supervisão (supervision): Heitor Lima"; `exclusão` e `restauração`, a ida e a volta da Lixeira) (criação, adoção, exportação, importação, coautoria; tipo, data, quem e detalhe). Só cresce. `project.json` repete a autoria, para leitura; a origem é que vale. Formato e regras em [docs/modulos/COPIA.md](modulos/COPIA.md).

**Cópia do projeto.** `~/Studium/Copias/<id>-<data>.studium`: tar (ustar com pax) comprimido por gzip. Primeiro `studium/manifesto.json` (formato `studium-copia`, versão 1, ou 2 quando assinada: quem e quando exportou, a origem, o histórico, cada arquivo com tamanho, SHA-256, data e a versão que o trouxe, e `assinatura`: nome, chave pública e impressão digital), depois `studium/manifesto.sig` (a assinatura SSH do manifesto, quando há), `studium/historico.bundle` (`git bundle --all`) e os arquivos do projeto em `projeto/`. Lê-se com qualquer `tar`.

**Lixeira.** `~/Studium/Lixeira/<projeto>-<aaaa-mm-dd-hhmm>/`: a pasta do projeto como estava, com o histórico, e `exclusao.json` (formato 1: projeto, título, autoria, quando e por quem foi excluído, arquivos e bytes, a versão do Studium). O prazo não é gravado: vale o da configuração `lixeira` no momento. A exclusão entra na origem e numa versão só depois que a entrada da Lixeira está pronta, e um `rename` leva a pasta; se ele falhar, o projeto fica onde estava, a entrada some, e a origem diz também que a exclusão não se completou (`restauração`).

**Chaves conhecidas.** `~/Studium/.studium/chaves.json` (0600), formato 2 (desde a 0.15.0): para cada chave, o nome com que assinou, a chave pública, a impressão digital, desde quando é conhecida, de onde veio, se é da própria pessoa, a decisão (`vista`, `confirmada`, `revogada`, `pendente`, e `anterior` para as que vieram do formato 1), se a impressão foi conferida, e os eventos (cada cópia vista, cada confirmação ou revogação, com data). O formato 1 é lido como "anterior à 0.15" e passa ao 2 na primeira mudança; a 0.14.1 lê o 2 como de uma versão mais nova e não o regrava.

**Execuções.** `Investigatio/experimentos/<exp>/execucoes/<id>/`: as entradas capturadas, as saídas, `execucao.log` e `estado.json` (execução, experimento, projeto, perfil `isolado` ou `local`, início, processo e o instante em que ele começou, estado `executando`, `executado`, `falhou`, `cancelado` ou `interrompido`, etapa `publicando` enquanto os resultados entram, fim e código). A reserva é `<exp>/.execucao`, com o identificador da execução.

**Manifesto de uma execução.** `execucoes/<id>/manifesto.json` (desde a 0.17.0), formato `studium-execucao`, versão 1: execução, experimento, projeto, situação, início, fim, duração, perfil, isolamento, entrada, semente, `parametros`, `interpretador` (programa e versão), `dependencias`, `git` (commit e alterações pendentes), sistema, `protocolo` (arquivo, SHA-256, pré-registro, análise e motivo), dados externos, `entradas` (caminho, tamanho, SHA-256, instante do arquivo de origem), `saidas` (caminho, tamanho, SHA-256), `resultados` (arquivo e versão do formato), código de saída, se foi publicado, lote e erro. Gravado na transação que publica. O protocolo diz a execução ativa em `#+EXECUCAO_ATIVA:`; `parametros.json` fica ao lado do manifesto quando há parâmetros.

**Resultados.** `resultados.json`, formato `studium-resultados`, versão 1, ou `estatisticas.csv`; sem `formato`, os das versões 0.6 a 0.16. Regras em [docs/requisitos/SCIENTIA.md](requisitos/SCIENTIA.md).

**Lotes e pré-registros.** `<exp>/lotes/loteNN.json` (formato `studium-lote`, versão 1: experimento, perfil, estado `em curso`, `pausado`, `cancelado` ou `concluído`, o processo que o executa, e os itens, cada um com parâmetros, semente, estado e execução). `<exp>/preregistros/pNN.org` (0444, o protocolo congelado) e `preregistros/registro.json` (formato `studium-preregistro`, versão 1: cada versão com SHA-256, data, autoria, a versão que emenda, a justificativa e o momento); `#+PREREGISTRO:` no protocolo diz a versão em vigor. Os pacotes reproduzíveis vão para `Investigatio/Pacotes/<exp>-<execução>.tar`.

**Matrizes de literatura.** `Bibliotheca/Matrizes/<id>.json`, formato `studium-matriz`, versão 1: título, colunas (identificador e rótulo) e linhas (chave, quando entrou, se foi tirada, células e evidências por coluna). Campos desconhecidos são conservados.

**Referências (0.17.0).** O `registro.json` de uma referência pode ter também `divergencias` (por campo: o valor da consulta, a fonte, quando e o identificador), `editorial` (situação, fonte, data, identificador do aviso, nota, origem), `fundida_em` (a principal em que foi incorporada) e `fusoes` (na principal: a secundária, quando, quem e os valores que a principal tinha). Em `provenance`, cada campo tem `source` (`manual`, o provedor, `fusão de <chave>`), `retrieved`, `original`, `identificador` e, quando conferido, `confirmado`. Uma versão de fonte web tem `url_final`, `tipo`, `copia_local`, `recursos`, `ausentes` e `parcial`. A 0.16.0 conserva esses campos.

**Caches.** Fora do espaço, descartáveis: `$XDG_CACHE_HOME/studium/fontes/<resumo do projeto>.tsv` (por fonte: caminho, tamanho, modificação, inode e SHA-256 já calculado) e `$XDG_CACHE_HOME/studium/bibliografia/<tipo>/<resumo>.json` (formato `studium-cache-bibliografico`, versão 1: tipo, identificador normalizado, provedor, quando e os dados encontrados). Ambos 0600.

**Backups.** `studium-backup-<aaaammdd-hhmmss>.tar.gz[.age]`, na pasta que a pessoa escolhe, fora do espaço: primeiro `backup.json` (formato `studium-backup`, versão 1: a versão do Studium que gravou, quando, se entraram o Diarium, a Lixeira e as cópias, as pastas, cada arquivo com tamanho, SHA-256 e data, o que ficou de fora e por quê), depois os arquivos em `espaco/`. Ao lado, `<arquivo>.sha256`, no formato do `sha256sum`. `~/Studium/.studium/backups.json` lista os últimos 20 feitos (arquivo, data, tamanho, SHA-256, se cifrado); não entra em backup nenhum.

**Registro.** `~/Studium/.studium/registro.log` (0600): uma linha por evento, `data nível código modulo=… operacao=… erro=… detalhe=…`; o anterior fica em `registro.log.1`.

**Configuração.** `~/Studium/.studium/config.json` (0600): as chaves da tabela de `core/settings` (`author`, `email`, `institution`, `department`, `programme`, `chave`, `editor`, `versoes`, `cache_metadados`, `cache_acesso_aberto`, `compactacao`, `historico_comandos`, `sessao`, `semana`, `retencao`, `caderno`, `rodape`, `cor`, `contraste`, `fundo`, `simbolos`, `mouse`).

**Teclas próprias.** `~/Studium/.studium/teclas.json` (0600), formato `studium-teclas`, versão 1: `perfis`, cada um (`padrao`, ou o `$TERM` de um terminal) com ação e tecla (`"novo": "ctrl+o"`).

**Histórico de comandos.** `~/Studium/.studium/historico` (0600): uma linha por comando, os 200 últimos, só os que `keep_in_history` permite.

**Índice e sessão.** Fora do espaço: `$XDG_CACHE_HOME/studium/indice/<resumo do espaço>/<projeto>.idx` (cabeçalho `studium-indice 1`, a pasta, e uma linha por documento: caminho, tamanho, modificação, inode, módulo, título, autoria, data, etiquetas, identificador, estado e palavras) e `$XDG_STATE_HOME/studium/sessao.json` (formato `studium-sessao`, versão 1: para cada espaço, por um resumo da sua pasta, o projeto, o código da tela e o identificador da linha). Ambos 0600, e descartáveis.

**Diarium.** `<espaço de trabalho>/Diarium/AAAA/AAAA-MM-DD[-nome].org`, pasta 0700, sem Git. As citações usam `#+BIBLIOGRAPHY:` com o caminho relativo da bibliografia de cada projeto; as notas, links relativos. As notas para uma data ficam em `Diarium/Agenda/agenda.org`, no formato das agendas.

**Parâmetros do FSRS.** `<espaço de trabalho>/.studium/memoria_parametros.json`: os 21 valores, o modo do ajuste (`iniciais` ou `completo`), a data, as revisões usadas e a perda e a calibração antes e depois. Valem para todos os projetos; sem o arquivo, ou se ele não pode ser lido, os publicados.

**Agenda, desde a 0.18.0.** Na gaveta `:PROPERTIES:` de um título: `:REPETE_ATE:`, `:EXCECOES:`, `:SERIE_INICIO:`, `:LAST_REPEAT:` (séries; a regra fica na data, `+1w`, como no Org), `:SERIE:` e `:OCORRENCIA_DE:` (uma ocorrência que saiu da série), `:BLOCKER:` e `:BLOQUEIO_MOTIVO:` (dependências, ids separados por espaço), `:INICIO:`, `:DURACAO:`, `:MODULO:`, `:INICIO_REAL:`, `:FIM_REAL:`, `:BASE_DATA:`, `:BASE_INICIO:`, `:ICAL_UID:`. Na `:LOGBOOK:`: `CLOCK:` (sessões, como o `org-clock`), "- Replanejado de … para …", "- Sessão corrigida …" e as conclusões de ocorrências no formato do Org. As sessões do projeto, sem atividade, ficam em `Agenda/tempo.org`, um título por módulo.

**Modelos de nota.** Os do Studium no código (`notae::builtin_body`); os da pessoa em `<espaço de trabalho>/Templates/Notae/<nome>.<org|md|tex>`: com o nome de um tipo, tomam o lugar do modelo daquele tipo; com outro nome, fazem notas do tipo declarado por `STUDIUM_MODELO_TIPO:` numa das cinco primeiras linhas. Campos `{{titulo}}`, `{{data}}`, `{{data_iso}}`, `{{autoria}}`, `{{tipo}}`, `{{referencia}}`, `{{etiquetas}}`, `{{pagina}}`, `{{projeto}}`; até 256 KiB, sem vínculo simbólico. O registro da nota feita de um deles guarda `model` (`name`, `file`, `sha256`).

**Registro de uma nota, desde a 0.18.0.** Além dos campos de antes: `relations` (`target`, que é `id` ou `projeto/id`, `type`, `label` para um tipo da pessoa, `author`, `reason`, `date`, `anchor`), `independent`, `captured_from` (o arquivo do projeto de onde veio uma captura), `model`, o `reason` de cada item de `snapshots`, e na `decision` os campos `alternatives`, `hypothesis`, `objective`, `experiment` e `due`. O manifesto de um espelho (`<espelho>.notae.json`) ganha `notas`: o `id` e o `sha256` do texto de cada nota chamada. Campos que o Studium não conhece são preservados.

**Modelos de pauta.** Embutidos em `templates/praesentatio/`; os da pessoa em `<espaço de trabalho>/Templates/Praesentatio/<nome>.org`, com `#+STUDIUM_MODELO`, `#+STUDIUM_INSTITUICAO`, `#+STUDIUM_DESTINO` e `#+STUDIUM_SAIDA` no cabeçalho.

**Praesentatio.** `Praesentatio/<pacote>.org` é a pauta; `Praesentatio/<pacote>.json`, o manifesto (destino, formato, estado, itens, publicações, histórico de estados). O prazo do pacote é um título `:praesentatio:` da pauta, e por isso a agenda o lê e o move. Publicações ficam em `Praesentatio/publicados/<AAAA-MM-DD>-<pacote>/`, somente leitura, com `manifesto.json` e o SHA-256 de cada arquivo; a agenda e a Memoria não leem essa pasta. Formato em [docs/modulos/PRAESENTATIO.md](modulos/PRAESENTATIO.md).

**Praesentatio, desde a 0.19.0.** A prévia fica em `Praesentatio/previas/<pacote>/`, fora do histórico (a linha `/Praesentatio/previas/` do `.gitignore`), refeita a cada preparo: os arquivos que sairiam e `manifesto.json` (título, pacote, projeto, destino, formato, `preparado_em`, a versão do Studium, `anonimo`, os itens, a auditoria, `arquivos` com tamanho e SHA-256, `limpeza`, `fontes` com o SHA-256 de cada fonte e `estados`, o formato e o estado de cada texto). A publicação copia esses bytes e acrescenta ao manifesto `aprovado` (a prévia, o SHA-256 do manifesto dela, quem aprovou e quando). Cada item de `limpeza` diz o arquivo, a origem, os dois SHA-256, se o formato é verificável, o leitor, o que foi retirado e, para o que não se verificou, a decisão (texto, quem, quando). Uma edição anônima leva os arquivos em `envio/`. Os perfis de destinatário são JSON (`id`, `nome`, `destino`, `formato`, `pauta`, `tipos`, `detalhe`, `anonimo`, `nota`), embutidos em `templates/destinatarios/` e os da pessoa em `Templates/Destinatarios/`. As reuniões são Org em `Praesentatio/Reunioes/<data>-<reuniao>.org` (`#+STUDIUM_REUNIAO:`, `#+STUDIUM_VISIBILITY: private`, `#+PARTICIPANTES:`, as seções de pauta, materiais, decisões, questões abertas, feedback, compromissos e `:privado:`); a ata, em `Praesentatio/publicados/<data>-ata-<reuniao>/`. Os relatórios de mudanças, em `Praesentatio/relatorios/`.

**Scriptorium, desde a 0.19.0.** Uma obra pode ter, além das chamadas, um título com `#+STUDIUM_ELEMENTO: <elemento>` para cada elemento gerado. Ao lado da composição, `Scriptorium/Estrutura/<obra>.aceites.json` (formato `studium-aceites`, versão 1: cada aceite com o identificador do achado, a categoria, o arquivo, o detalhe, o motivo, quem e quando). O glossário, em `Scriptorium/Glossario/glossario.org`, um título por termo, com `:ID:`, `:SIGLA:`, `:IDIOMA:`, `:SINONIMOS:`, `:FONTE:` e `:INCLUIR:` na gaveta. As cópias fixadas de arquivos, em `Scriptorium/Fixadas/<impressão>-<nome>`, somente leitura. Os comentários, em `Scriptorium/Revisao/comentarios.json` (formato `studium-comentarios`, versão 1: `id`, `alvo`, `arquivo`, `linha`, `trecho`, `secao`, `autor`, `data`, `categoria`, `estado`, `texto`, `resposta`, `respondido_por`, `respondido_em`, `evidencia`, `nota_interna`, `registrado_por`). Cada submissão, em `Scriptorium/Submissoes/<id>/`: `registro.json` (formato `studium-submissao`, versão 1: destino, tipo, obra, identificador, requisitos, estado, `rodadas`, cada uma com os arquivos e os seus SHA-256, a data do envio declarado e quem declarou, `correspondencia` e `historico`), `rodada-N/` e a correspondência, somente leitura. Os perfis de formatação são JSON (`id`, `nome`, `versao`, `norma`, `fonte`, `consultada_em`, `csl`, `papel`, `margens`, `tamanho`, `entrelinha`, `idioma`, `recuo` e `regras`, cada uma com `id`, `texto`, `tipo` e os seus limites), embutidos em `templates/perfis/` e os da pessoa em `Templates/Perfis/`, ao lado de um `<id>.docx` ou `<id>.odt` de referência. A exportação trabalha em `.studium/exportacao/`, apagada no fim; uma falha deixa em `Scriptorium/Exportacoes/falhas/<obra>.<formato>/` o `fonte.org` que o conversor recebeu e o `diagnostico.txt`. `.studium/transcricao.json` ganha, por sessão, `origem`, `linha` e `trecho`, que levam de volta ao bloco depois que o texto muda; as sessões de antes continuam valendo.

**Compositio, evolução para 1.1.0.** O marcador opcional `composition_explicit` em `project.json` distingue projetos novos (obra principal vazia até inclusão explícita) de projetos legados sem composição gravada. O esquema editorial 2 usa `#+STUDIUM_ESQUEMA: 2` e `#+STUDIUM_CHAMADA: ch-<24 hex>`. Identidade é local à obra e ao projeto; não é o nome corrente do arquivo. A primeira gravação fixa o identificador; título, papel, caminho e posição não o recalculam. Retiradas ficam no próprio Org como `#+STUDIUM_RETIRADA:` com o registro compacto da chamada, sem INCLUDE ativo. O leitor valida o esquema antes de qualquer reescrita; projeções Org permitidas são fechadas. `composicao migra --todas` planeja todas as obras ativas e `--confirmar` aplica as mudanças através de `Transaction`, com as pré-condições dos arquivos lidos. A recuperação continua sob o mecanismo de transações existente. Nenhum índice novo é fonte de verdade. Contrato e limites em [EVOLUCAO_EDITORIAL_1.1-1.4.md](requisitos/EVOLUCAO_EDITORIAL_1.1-1.4.md).

## Segurança e integridade

- Caminhos absolutos, `..` e links simbólicos são recusados.
- Programas externos recebem argumentos, nunca uma linha interpretada por shell.
- Arquivos existentes são substituídos por renomeação atômica, depois de `fsync`; arquivos novos aparecem inteiros ou não aparecem. Um arquivo que não pôde ser lido não é regravado, e um arquivo alterado por fora entre a leitura e a troca não é sobrescrito.
- Operações de vários arquivos passam por uma transação com diário: concluídas ou desfeitas depois de uma queda. Um só bloqueio de escrita por espaço, curto, coordena os processos do Studium; o editor da pessoa não participa dele, e por isso a troca confere o arquivo logo antes.
- Antes de alterar a agenda, o título é conferido de novo. Se o arquivo mudou por fora de forma ambígua, a operação é recusada.
- Restaurar uma versão guarda antes o estado atual, numa versão ou numa cópia privada conferida; sem isso, não restaura. Uma versão leva só os arquivos da mudança.
- Uma configuração que não pode ser lida, ou com um prazo inválido, não vira configuração vazia: valem os padrões, e a Lixeira não apaga nada.
- O leitor não executa código e não segue vínculos.
- Sem login: o espaço é de um usuário do sistema. A pasta é 0700, e tudo que o Studium e os seus programas criam nasce 0600 ou 0700 (máscara 077). Um erro grave não grava imagem da memória em disco. Temporários vivem numa área privada (`$XDG_RUNTIME_DIR/studium`, ou `~/.cache/studium`) e somem com o processo, também numa exceção; os de um processo que terminou mal são varridos na partida seguinte.
- A autoria original e a data de criação não se trocam: a origem só recebe acréscimos e é conferida contra as versões registradas; uma cópia cuja origem não bate com o próprio histórico é recusada.
- Com uma chave SSH, a cópia sai assinada; uma assinatura que não confere é recusada, e uma chave diferente da conhecida para um nome é dita. O Studium nunca vê uma senha: o `ssh-keygen` pergunta no terminal, ou o agente responde.

- Os experimentos e o código das notas rodam isolados pelo Bubblewrap, com limites; sem ele, só no perfil local, pedido a cada vez. Os detalhes, os limites e o que o isolamento não cobre estão em [TUTELA.md](requisitos/TUTELA.md).

Não há criptografia dos arquivos do espaço; só um backup pode ser cifrado, pelo `age`. Dois processos do Studium não perdem a gravação um do outro; um outro programa que grave o mesmo arquivo no mesmo milissegundo da troca ainda pode, e o que se garante, com os limites, está em [INTEGRIDADE.md](requisitos/INTEGRIDADE.md). `private` não é uma fronteira de segurança: é o que a Praesentatio e a exportação deixam de fora. O que se verificou, e como, está em [docs/SEGURANCA.md](SEGURANCA.md).

## Praesentatio

A proposta da 0.2.0 está implementada na 0.7.0:

1. A pessoa seleciona os itens um a um: objetivos e hipóteses, gráficos e tabelas de experimentos executados, textos e seções do Scriptorium, referências. Pastas são recusadas.
2. A composição limpa a pauta e cada trecho com a mesma limpeza da exportação do Notae (`notae::publishable`): comentários, regiões privadas, gavetas de propriedades, palavras-chave internas, etiquetas de título e vínculos para notas não passam. Subárvores `:noexport:` e o título de prazo também não.
3. A auditoria procura caminhos da máquina (no texto e nos bytes das figuras), notas privadas, especulação, `#+ANOMALIA:`, comentários internos, resultados não validados e fontes ausentes. Achados críticos bloqueiam a promoção e a publicação; nada é corrigido em silêncio.
4. STU175 mostra o texto final antes; a publicação é uma pasta nova, somente leitura, com manifesto e SHA-256. Nada é publicado automaticamente, e nada publicado é reescrito.

O PDF é compilado com `latexmk` ou `pdflatex`, sem `--shell-escape`, numa pasta temporária apagada no fim; uma falha não deixa publicação pela metade.

## Roteiro proposto

| Fase | Prioridade |
|---|---|
| 0.1 Fundamentum | Espaço de trabalho, modelos, comandos e interface. Concluída |
| 0.2 Fundamentum | Interface em C++, guia de design, agenda, versões, editores. Concluída |
| 0.3 Bibliotheca | Metadados por DOI, anexos, leitor de PDF externo |
| 0.4 Notae | Catálogo, registros, diário, tarefas, vínculos e reutilização textual. Concluída |
| 0.5 Scriptorium | Escrita estruturada, transcrição, composição. Concluída |
| 0.6 Investigatio | Objetivos, hipóteses, protocolos, execução e reprodução. Concluída |
| 0.7 Memoria et Praesentatio | Revisão espaçada; curadoria, auditoria e publicação seletiva. Concluída |
| 0.8 Diarium et Compositio | Diário e agenda pessoais fora dos projetos; formatos de texto e composição final de chamadas; FSRS ajustado à pessoa; cartões de fichamentos; CSL e modelos de pauta na Praesentatio. Concluída |
| 0.9 Transitus et Origo | Cópia do projeto inteiro para outra instância, com histórico e origem imutável; várias obras por projeto; busca no diário e trecho levado a um projeto; proteção do espaço, fuzzing e verificação de memória. Concluída |
| 0.10 Sigillum et Ordo | Cópia assinada pela chave SSH da pessoa, chaves na origem e chaves conhecidas; a Configuração geral reunida numa tabela, com a retenção da Memoria e o e-mail. Concluída |
| 0.11 Officia et Nomina | Papéis CRediT de cada pessoa, opcionais, como eventos da origem, e a declaração de contribuição em português e em inglês; o pacote só com o necessário. Concluída |
| 0.12 Abitus et Reditus | Exclusão de projetos para uma Lixeira, com restauração e apagamento automático depois do prazo. Concluída |
| 0.13 Accessio et Historia | Importação de um arquivo de Downloads para a Bibliotheca, movido para o projeto; fontes fora do histórico e histórico compactado; rodapé de quatro teclas e ajuda por função; F6 abre as Versões; documentos recentes em tela própria; departamento e curso na ficha. Concluída |
| 0.14 Integritas | Leitura tipada, gravação durável e conferida, transações com recuperação, bloqueio de escrita, histórico com índice próprio e restauração que guarda o estado atual, registros ilegíveis isolados, configuração conferida; na 0.14.1, projeto, publicação e resultados inteiros ou nada, versões dos arquivos conferidas e espaços das versões 0.6 a 0.13 testados. Concluída |
| 0.15 Tutela | Subprocessos supervisionados, execução isolada com limites e cancelamento, backups verificados e cifráveis, confiança nas chaves como decisão, diagnóstico, auditoria e reparo do espaço, operações em andamento, registro local sem conteúdo. Esta versão |
| 0.16 Ordinatio | Arquitetura, identificadores, índice da busca, sessão retomada, teclas próprias. Concluída |
| 0.17 Scientia | Manifestos de execução, resultados conferidos, pré-registro, parâmetros, lotes e pacote reproduzível; fontes conferidas, proveniência, fusão, matrizes de literatura. Concluída |
| 0.18 Eruditio | Vínculos das notas nos dois sentidos, FSRS-6 conferido, Anki, séries, dependências e cronograma, revisões do diário. Concluída |
| 0.19 Editio | Objetos numerados, glossário e índice, elementos gerados, auditoria por linha com rigor e aceites, transclusões fixadas, exportação conferida e isolada, comparação, comentários, submissões e perfis de formatação; prévia aprovada, limpeza de metadados, edição anônima, edições comparadas, perfis de destinatário, reuniões, pareceres e relatórios de mudanças. Concluída |
| 1.0 | Candidata e 1.0, conforme a especificação de consolidação |
| Depois | Versões assinadas pela mesma chave; os papéis por obra, quando um artigo e a tese do mesmo projeto dividem o trabalho de outro modo; cópia do diário para a própria pessoa; comparação entre duas cópias do mesmo projeto |

As fases são uma proposta, não um calendário. Se a busca direta deixar de bastar, uma base SQLite poderá servir de índice, sempre reconstruível a partir dos arquivos.


## Bibliotheca (0.3.2)

O catálogo gerenciado tem um diretório por chave em `Bibliotheca/Referencias/`, com `registro.json`, `historico.org` e versões binárias em `Fontes/`. O JSON é a fonte de verdade e preserva campos desconhecidos. O BibTeX do projeto continua sendo a interface para os editores: a região delimitada por marcadores STUDIUM é regenerada a partir dos registros ativos, preservando os demais bytes. O arquivo anterior de um registro legado incorporado fica em `legado.bib`. Não se modificam fontes anteriores.

Os comandos são registrados em `src/core/bibliotheca.cpp` e incorporados por `src/app/commands.cpp` ao registro comum; os da matriz, em `src/core/matriz.cpp`, e os que precisam de módulos acima da Bibliotheca, em `src/core/conhecimento.cpp`. A interface usa `ui::Table`, `ui::Form` e `ui::Pager` e lê informações apenas na atualização. Captura web, download de CSL e formatação Pandoc usam o executor em segundo plano no modo interativo; em CLI aguardam a conclusão. As operações são locais salvo solicitações explícitas de rede.

`Notae/Referencias/<chave>/Notas` e `Ensaios` são espaços distintos, vinculados por cabeçalhos Org. As edições feitas pelo editor aberto via Studium registram um evento bibliográfico. O histórico individual usa texto Org sem entradas de agenda ativas. A versão Git segue a configuração do projeto. Desde a 0.13.0, nenhuma fonte entra no histórico: ficam na pasta e na cópia do projeto, e o `registro.json`, que está no histórico, guarda o SHA-256 e, para um arquivo local, o nome que ele tinha (`original`). Com `--mover`, o arquivo de origem é removido depois que tudo foi gravado. A chave derivada de uma referência importada é sobrenome, ano e primeira palavra do título.

A captura web é uma cópia da resposta HTTP, não uma gravação WARC nem uma renderização do navegador. Em modo offline a leitura da cópia não altera `accessed`. Requisições mal-sucedidas não alteram registros existentes. Evite processos concorrentes modificando a mesma biblioteca, pois não há bloqueio transacional entre instâncias nesta versão.

### Aquisição, importação e consultas (0.3.1)

Os registros pendentes (sem `file` válido) podem ser criados pela importação de bibliotecas ou DOI, mas não pela criação manual comum. A ausência é derivada dos arquivos, não um estado permanente. O BibTeX ativo exclui pendentes e retiradas; a exportação tem opção explícita para pendentes. A importação arquiva os bytes originais e relatório em `Bibliotheca/Importacoes` e preserva o objeto convertido em cada registro. Os serviços DOI são consultados apenas a pedido, mediante curl, sem executar comandos de shell. Pendentes podem receber fontes pela atualização já existente.

A proveniência de campos preenchidos por extração/consulta está em `provenance`; edições manuais são prioridade. Formatos bibliográficos são convertidos por Pandoc com sandbox. As atividades de aquisição executam em segundo plano no TUI. Aberturas pelo comando fonte são registradas depois de sucesso do leitor interno ou entrega a xdg-open; a contagem e a última abertura derivam de `historico.org`, e os filtros do catálogo e da CLI usam o mesmo predicado. Não há monitoramento do tempo de leitura.


### Leitura, identificadores e auditoria (0.3.2)

O registro JSON ganha campos opcionais `reading`, `reading_changed` e `open_access`, sem migração dos registros anteriores. O estado de leitura é definido pelo comando registrado, não pelas aberturas. A consulta exata usa o mesmo fluxo de aquisição do DOI, com adaptadores PubMed e Open Library e arXiv via negociação DOI. A resposta é validada e a proveniência é preservada por campo. Unpaywall usa o DOI cadastrado e guarda uma observação datada; o e-mail de contato não integra o registro. A localização externa não é uma fonte anexada. Operações de rede são executadas fora da renderização.

A auditoria `bib::audit` é compartilhada entre CLI e STU117, lê o acervo e manuscritos compatíveis e retorna achados sem alteração, commit ou exclusão. A interface usa dados preparados em refresh(). Não há inferência por IA nem interpretação científica.

## Notae (0.4.0)

Cada nota gerenciada contém dois arquivos: `Notae/Registros/<id>.json` (ficha, vínculos direcionais e eventos) e um documento de texto, em `Notae/Acervo`, `Notae/Diario` ou `Notae/Referencias/<chave>/Notas|Ensaios`. Os IDs permanecem estáveis quando o título muda. Arquivos anteriores são apresentados como legados e só recebem a ficha por adoção explícita. O corpo continua editável independentemente do Studium. A data de criação original de legado não é inferida. Arquivamento altera estado, não apaga os arquivos. Referências e ensaios têm classificação explícita.

A agenda Org continua sendo a fonte de verdade para os prazos e tarefas. Links `[[file:../Notae/...][Notae: <id>]]` no corpo de uma entrada preservam a associação mesmo após alteração do título ou data. Consultas a Notae leem as entradas atuais da agenda. Edição, adiamento, conclusão e remoção pelo Studium registram eventos nas fichas associadas. Alterações externas de conteúdo precisam ser registradas explicitamente para compor a linha do tempo histórica. Não existe tarefa duplicada em JSON.

O Scriptorium possui apenas a primeira integração: o resolvedor de chamadas de linha isolada `{{notae:id}}` expande o trecho de mesmo formato, agrega a referência na sintaxe de citação pertinente e grava uma cópia nova em `Scriptorium/Exportacoes`. Notas arquivadas, ausentes e citações sem fonte válida são recusadas. Não avalia código, macros ou compiladores de documentos, nem conversão entre formatos. Os arquivos derivados são excluídos da leitura de compromissos pela Agenda para evitar duplicação de tarefas.

As telas STU120, 121, 122, 123, 124 e 126 usam a infraestrutura existente de tabela, formulário e pager. O leitor STU125 e o navegador de arquivos continuam compatíveis. O Notae usa o mesmo registro de versões do projeto; nenhuma nova dependência.

### Extensões Notae (0.4.1)

Os registros JSON de schema 1 recebem campos opcionais `epistemic`, `confirmed_sha256`, `anchor`, `snapshots`, `filter`, `decision` e `runs`; registros de 0.4.0 continuam legíveis sem migração destrutiva. A confirmação é um registro humano vinculado ao SHA-256 do texto avaliado; estado efetivo é derivado na leitura. Uma âncora identifica a versão gerenciada da fonte por caminho e hash. Snapshots e resultados ficam em diretórios próprios, excluídos da descoberta de notas legadas e das tarefas da Agenda. Os índices e decisões do diário são relações derivadas e não cópias do conteúdo. Manifestos de espelho ficam ao lado das cópias em Exportacoes e registram origem, destino, política epistêmica e hash do derivado; uma alteração externa do derivado bloqueia a sincronização. A resolução é textual, sem execução implícita. O executor opcional monta apenas runtime de sistema e entrada isolada, comunica resultados limitados via JSON e grava artefatos só após validação. A recusa de isolamento não possui fallback. Eventos e arquivos são incluídos no mecanismo existente record_change.

## Scriptorium

O compilador Org e a paginação física pertencem a core/scriptorium; os painéis STU140/141/144/145 usam modelos em memória. O estado por seção é persistido no projeto.

### Investigatio e publicação (0.6.0)

A camada `core/investigatio` mantém objetivos, hipóteses, protocolos e diário em Org. A execução separada do Studium principal usa o subcomando de worker e uma reserva exclusiva por experimento; o código tem ambiente de trabalho próprio e arquivos de entrada capturados antes de executar, lidos sem passar por vínculos. Desde a 0.15.0 a execução é isolada (`core/isolamento`): sem rede, sem a pasta pessoal, com o sistema e as entradas somente para leitura e limites de tempo e de recursos; o perfil local (`--local`) é uma escolha explícita, e num projeto recebido pede `--confirmar`. O estado de cada execução fica em `estado.json`, e uma reserva cujo processo sumiu (ou cujo número passou a outro processo) é órfã. Os resultados estruturados são lidos em refresh, e o evento de filesystem atualiza os painéis em aberto. A leitura de CSV é compartilhada com a compilação do Scriptorium.

A camada `core/manuscript` separa o inventário de textos do manifesto Org da composição, reúne materiais reutilizáveis e delega a conversão editorial a Pandoc, sem bibliotecas C++ adicionais. A área temporária da exportação é removida após sucesso ou falha; o arquivo publicado só é renomeado depois de produzido. A integração dos editores insere no buffer, não grava arquivos por fora do editor.


Contratos transversais e limites de recuperação: [CONTRATOS.md](CONTRATOS.md). Decisões arquiteturais: [ADRs](adr/README.md).
