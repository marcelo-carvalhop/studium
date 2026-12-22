# Arquitetura e roteiro

Studium 0.4.0, Notae.

## Princípios

- **Arquivos são a fonte de verdade.** Org para o que a pessoa lê e escreve, BibTeX para referências, JSON só para identificação e configuração. O programa não guarda segunda cópia de nada; o que ele calcula, recalcula a partir dos arquivos.
- **Uma linguagem de comandos.** Interface, shell e editores executam os mesmos comandos, definidos em um só lugar.
- **Local.** Nenhum código de rede.
- **Sem dependências de interface.** Compilador de C++20 e, para versões, o programa `git`.

## Camadas

```text
src/base     texto UTF-8, datas, JSON, arquivos, processos            não conhece o Studium
src/core     projetos, documentos, agenda em Org, versões em Git      não conhece a interface
src/term     teclado, tela em células, terminal real                  não conhece o Studium
src/ui       tema, campos, tabela, formulário, calendário, régua      conhece o domínio só pela agenda
src/app      moldura, navegação, comandos, shell, editores            junta tudo
src/panels   uma tela por arquivo ou família de telas                 usa ui e app
```

Uma camada só inclui as que estão acima dela nesta lista. `src/core` pode ser usado sem terminal, e é assim que os testes o usam.

| Arquivo | Papel |
|---|---|
| `core/workspace` | Criação, leitura e busca. Caminhos sempre verificados por `files::safe` |
| `core/agenda` | Lê datas de todo `.org` do projeto; altera só as linhas envolvidas |
| `core/history` | Chama o Git com argumentos, sem shell, sem ganchos e sem paginador |
| `app/commands` | O registro de comandos: nome, sinônimos, argumentos, ajuda e função |
| `app/app` | Laço de eventos, pilha de painéis, moldura |
| `app/session` | O projeto aberto, carregado uma vez e compartilhado pelos painéis |
| `app/editors` | Instala as integrações e monta a linha de comando do editor |
| `ui/theme` | Os tokens de cor e os sinais |

Modelos, integrações de editor e scripts de shell são embutidos no executável por `tools/embed.sh`.

## Fluxo da interface

1. `App::run` espera teclado, sinal, mudança no disco (`inotify`) ou resultado do Git. Parado, acorda uma vez por minuto.
2. A tecla vai ao painel. Se ele não a usa, a aplicação trata as teclas gerais.
3. Uma ação que altera dados executa um comando, grava o arquivo e registra a versão.
4. `Session::reload` relê os arquivos; cada painel da pilha recebe `refresh()`.
5. A moldura e o painel desenham em uma grade de células. Só as células que mudaram seguem para o terminal, em uma atualização sincronizada.

O histórico do Git é lido em outra linha de execução e entregue ao laço principal. Nenhum outro dado é compartilhado entre linhas de execução.

## Formatos

**`project.json`, formato 2.** Acrescenta ao formato 1 os campos `nature`, `area`, `institution`, `programme`, `advisor`, `co_advisor`, `question`, `keywords`, `citation_style` e `start_date`. O formato 1 é lido como está e só muda quando a ficha é gravada. Chaves desconhecidas são preservadas.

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

**Versões.** Um repositório Git por projeto, em `Proiecta/<id>/.git`. Se o projeto já for um repositório seu, o Studium usa o que existe.

## Segurança e integridade

- Caminhos absolutos, `..` e links simbólicos são recusados.
- Programas externos recebem argumentos, nunca uma linha interpretada por shell.
- Arquivos existentes são substituídos por renomeação atômica; arquivos novos usam criação exclusiva.
- Antes de alterar a agenda, o título é conferido de novo. Se o arquivo mudou por fora de forma ambígua, a operação é recusada.
- Restaurar uma versão registra antes o estado atual.
- O leitor não executa código e não segue vínculos.

Não há criptografia, controle de acesso nem proteção contra dois programas gravando o mesmo arquivo no mesmo instante. `private` não é uma fronteira de segurança.

## Praesentatio

Todo relatório é, hoje, um rascunho local, que pode conter material sensível e referências internas. Proposta para a exportação:

1. Selecionar manualmente resultados, figuras, trechos e referências a compartilhar.
2. Produzir uma versão independente e sanitizada, com lista explícita dos arquivos autorizados.
3. Mostrar a prévia do que será entregue e pedir aprovação.
4. Exportar só a seleção para PDF, HTML ou Markdown, em diretório fora da árvore privada.
5. Conferir referências internas, anexos, caminhos absolutos e metadados. Nenhuma publicação automática.

O modelo futuro precisa impedir cópias acidentais, oferecer revisão humana e testar a exclusão de conteúdo não autorizado.

## Roteiro proposto

| Fase | Prioridade |
|---|---|
| 0.1 Fundamentum | Espaço de trabalho, modelos, comandos e interface. Concluída |
| 0.2 Fundamentum | Interface em C++, guia de design, agenda, versões, editores. Concluída |
| 0.3 Bibliotheca | Metadados por DOI, anexos, leitor de PDF externo |
| 0.4 Notae | Catálogo, registros, diário, tarefas, vínculos e reutilização textual. Esta versão |
| Próxima: Investigatio | Diário científico, evidências, protocolos, reprodução |
| Scriptorium | Escrita estruturada, LaTeX e Pandoc, PDF |
| Praesentatio | Curadoria, revisão e exportação seletiva auditável |
| Memoria | Revisão espaçada, vínculos entre estudo e pesquisa |

As fases são uma proposta, não um calendário. Se a busca direta deixar de bastar, uma base SQLite poderá servir de índice, sempre reconstruível a partir dos arquivos.


## Bibliotheca (0.3.2)

O catálogo gerenciado tem um diretório por chave em `Bibliotheca/Referencias/`, com `registro.json`, `historico.org` e versões binárias em `Fontes/`. O JSON é a fonte de verdade e preserva campos desconhecidos. O BibTeX do projeto continua sendo a interface para os editores: a região delimitada por marcadores STUDIUM é regenerada a partir dos registros ativos, preservando os demais bytes. O arquivo anterior de um registro legado incorporado fica em `legado.bib`. Não se modificam fontes anteriores.

Os comandos são registrados em `src/core/bibliotheca.cpp` e incorporados por `src/app/commands.cpp` ao registro comum. A interface usa `ui::Table`, `ui::Form` e `ui::Pager` e lê informações apenas na atualização. Captura web, download de CSL e formatação Pandoc usam o executor em segundo plano no modo interativo; em CLI aguardam a conclusão. As operações são locais salvo solicitações explícitas de rede.

`Notae/Referencias/<chave>/Notas` e `Ensaios` são espaços distintos, vinculados por cabeçalhos Org. As edições feitas pelo editor aberto via Studium registram um evento bibliográfico. O histórico individual usa texto Org sem entradas de agenda ativas. A versão Git segue a configuração do projeto; fontes acima de 20 MB ficam fora dos registros Git conforme a regra anterior, mas permanecem armazenadas.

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

A camada `core/investigatio` mantém objetivos, hipóteses, protocolos e diário em Org. A execução separada do Studium principal usa o subcomando de worker e uma reserva exclusiva por experimento; o código tem ambiente de trabalho próprio e arquivos de entrada capturados antes de executar. Os resultados estruturados são lidos em refresh, e o evento de filesystem atualiza os painéis em aberto. A leitura de CSV é compartilhada com a compilação do Scriptorium. A execução não é sandbox: confie apenas em código que você próprio validou.

A camada `core/manuscript` separa o inventário de textos do manifesto Org da composição, reúne materiais reutilizáveis e delega a conversão editorial a Pandoc, sem bibliotecas C++ adicionais. A área temporária da exportação é removida após sucesso ou falha; o arquivo publicado só é renomeado depois de produzido. A integração dos editores insere no buffer, não grava arquivos por fora do editor.
