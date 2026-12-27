# Notae — gestão de registros de pesquisa

Versão 0.4.0. A biblioteca organiza fontes; o Notae organiza a produção intelectual do pesquisador. Todo conteúdo é autoral e permanece no projeto. Nenhum recurso usa IA para produzir análise, comparar artigos ou interpretar resultados.

## Catálogo

![Catálogo Notae](../telas/stu120-notae.svg)

Abra o Notae a partir da visão geral por tecla de módulo ou com `studium tcc/notae` (substitua tcc pelo ID). Em qualquer tela, F1 explica a interação.

| Tela | Função |
|---|---|
| STU120 | Catálogo: F2 nova, Enter ler, e/F4 editar, f ficha, b filtro, d/r arquivar/restaurar, h visibilidade, P arquivos |
| STU121 | Nova nota: Tab muda campo, setas alteram escolhas, Ctrl+S grava, Esc cancela |
| STU122 | Ficha: s lê, e edita, M altera ficha, H histórico, T tarefas, L vínculo, A vincula agenda existente, N cria tarefa, P agenda compromisso, R fonte, V outra nota, C chamada |
| STU123 | Ficha em edição |
| STU124 | Linha do tempo: Enter abre ficha, F7/F8 páginas |
| STU125 | Leitor de arquivo (existente) |
| STU126 | Agenda vinculada: n nova tarefa, c conclui/reabre, e edita, a adia, d remove entrada, f ficha, o todas/abertas |
 
![Ficha de nota](../telas/stu122-nota-ficha.svg)

O identificador é composto de até 64 letras minúsculas sem acentos, números e hífens. Não muda com o título. Se omitido, é derivado do título; colisões recebem um sufixo. Etiquetas separadas por vírgulas são normalizadas e não duplicadas; os filtros não distinguem acentos nem maiúsculas. Exemplos de filtro na tela: `tipo=tecnica; etiqueta=CAN; formato=org`, `referencia=davis2007`, `arquivadas`, `legadas`, ou parte do título.

## Tipos de nota

| Código | Intenção |
|---|---|
| nota | Registro geral |
| atomica | Uma ideia única, a relacionar com outras |
| aleatoria | Captura avulsa |
| post-it | Lembrete rápido |
| citacao | Transcrição de uma fonte da Bibliotheca, com localização opcional |
| tabela | Tabela reutilizável |
| formula | Expressão matemática |
| codigo | Folha de código |
| ensaio | Texto autoral elaborado (tese, argumento, evidências, conclusão) |
| tecnica | Procedimento, contexto e observações |
| metodologia | Análise metodológica: pergunta, método, pressupostos, alternativas consideradas, limitações (0.18.0) |
| informacao | Informação relevante |
| pensamento | Reflexão ou hipótese informal |
| traducao | Texto original, tradução, observações |
| poema | Produção poética ou registro de estudo |
| fichamento | Síntese, evidências e análise crítica |
| tarefa | Contexto e ações |
| diario | Entrada por data, criada com o comando diario |

`studium notae tipos` lista esses códigos. A natureza dos textos estabelece uma distinção explícita entre, por exemplo, ensaio e nota breve. Não atribui qualidade, autoridade ou validade científica automaticamente.

## Criação e edição

```bash
studium notae nova "Análise de arbitragem" --id arbitragem --tipo tecnica --formato org --etiquetas "CAN, método" -p tcc
studium notae nova "Uma hipótese" --id hipotese --tipo atomica --formato markdown --texto "Texto inicial" -p tcc
studium notae edita arbitragem -p tcc
studium notae altera arbitragem --titulo "Arbitragem de mensagens" --etiquetas "CAN FD, resultados" -p tcc
studium notae lista --etiqueta CAN -p tcc
```

Use `--formato org|markdown|latex` (equivalentes md e tex). O conteúdo é um fragmento, não um documento LaTeX completo com preâmbulo. Os modelos são preenchidos em Emacs, Vim ou Neovim, via `notae edita` ou tecla e. `--abrir` abre o editor imediatamente após criação. A ficha é diferente do conteúdo. A mudança de formato e do vínculo bibliográfico não é automática, para preservar o caminho, identidade e fonte. Para outro formato, crie outra nota.

Para fichas de referências da Bibliotheca, N abre o formulário com a chave preenchida e V filtra as notas vinculadas. O caso de citações exige uma referência gerenciada (a fonte precisa estar disponível para expandir a citação). Os ensaios e notas ligados a uma referência aparecem nas respectivas seções da ficha bibliográfica.

```bash
studium notae nova "Citação sobre latência" --tipo citacao --id citacao-latencia --referencia davis2007 --pagina "p. 42" -p tcc
studium notae nova "Discussão crítica" --tipo ensaio --referencia davis2007 -p tcc
studium notae vincula arbitragem hipotese -p tcc
studium notae vincula arbitragem hipotese --remove -p tcc
```

O vínculo arbitragem → hipotese aparece na primeira ficha, e a segunda mostra o vínculo recebido. As referências e os links de notas não exigem que o conteúdo seja copiado.

## Agenda e diário

![Agenda vinculada](../telas/stu126-nota-tarefas.svg)

```bash
studium notae tarefa arbitragem "Revisar cálculo" --data 2027-04-01 --prazo -p tcc
studium notae tarefa arbitragem "Conferir medidas" --data 2027-03-27 -p tcc
studium notae agenda arbitragem "Discussão com orientação" --tipo reuniao --data 2027-03-30 --hora 14:00 -p tcc
studium agenda lista -p tcc
studium notae vincula-agenda arbitragem ID_DA_ENTRADA -p tcc
studium notae tarefas arbitragem -p tcc
studium notae historico arbitragem -p tcc
studium notae diario --abrir -p tcc
studium notae diario 2027-03-19 --formato markdown -p tcc
```

Uma nota do tipo tarefa pode ter várias tarefas vinculadas. Se desejar converter uma linha escrita informalmente no texto em tarefa de agenda, crie a entrada explicitamente; não há reconhecimento automático de caixas de seleção Markdown/LaTeX. A agenda principal e a lista do Notae exibem o mesmo registro. Concluir, reabrir, editar, adiar ou remover pelo programa mantém o vínculo e grava evento histórico. N/V nas entradas da agenda criam/consultam notas associadas. `--prazo` grava DEADLINE para tarefas; sem ele, SCHEDULED. A linha do tempo combina eventos registrados e compromissos atuais; as datas futuras não representam trabalho realizado.

D abre a entrada diária de hoje. Reabrir a mesma data não cria duplicata nem apaga texto. É possível registrar dias passados. O arquivo tem seções de atividades, observações, perguntas e próximos passos.

## Integração inicial com Scriptorium

O Scriptorium ainda não é um módulo de composição completa. Esta versão resolve inclusões de trechos com identificadores estáveis. Crie a nota (ex.: tabela, fórmula, código, citação), escreva o fragmento no formato escolhido e coloque a chamada em uma linha isolada no manuscrito no mesmo formato.

```bash
studium notae nova "Resultados da bancada" --tipo tabela --id tabela-bancada --formato latex -p tcc
studium notae edita tabela-bancada -p tcc
studium notae chamada tabela-bancada -p tcc
```

No arquivo `Scriptorium/artigo.tex`:
```latex
\section{Resultados}

{{notae:tabela-bancada}}

A análise dos dados é apresentada a seguir.
```

```bash
studium notae compila Scriptorium/artigo.tex --saida Scriptorium/Exportacoes/artigo-revisao-1.tex -p tcc
```

O arquivo de origem permanece inalterado; se a saída já existir, o comando recusa em vez de sobrescrevê-la. A inclusão de citações acrescenta automaticamente `[cite:@chave p. 42]` (Org), `[@chave, p. 42]` (Markdown/Pandoc) ou `\cite[p. 42]{chave}` (LaTeX) aos trechos. A Bibliotheca mantém o arquivo bibliográfico para utilização pelo editor ou ferramenta de compilação escolhida. CSL continua sob responsabilidade da Bibliotheca/Pandoc. `notae trecho ID` imprime o trecho sem precisar de manuscrito.

O resolvedor não traduz formatos, não expande chamadas recursivamente, não executa código nem roda LaTeX/Pandoc; reconhece os delimitadores comuns de blocos literais Org/Markdown/LaTeX e não interpreta chamadas nesses blocos. Verifique sempre o arquivo derivado no editor. Arquivos acima de 2 MiB são recusados pelo resolvedor. Notas arquivadas ou ausentes, chaves desconhecidas e citações sem fonte disponível impedem a geração.

## Histórico, arquivos anteriores e recuperação

`notae adota Notae/antiga.org --id antiga` gera ficha para um texto existente sem modificar um único byte. A ficha marca a criação original como não informada. Alterações feitas pelo editor aberto através do Studium são registradas quando o conteúdo realmente muda; após uma edição externa, rode `studium notae registra antiga -p tcc`.

`notae arquiva antiga` e `notae restaura antiga` preservam o documento e a ficha. A tela risca a linha arquivada; h oculta ou exibe. Não existe comando de exclusão definitiva no Notae.

Os registros de versões seguem a configuração do projeto. Os arquivos de texto e fichas JSON continuam legíveis sem o Studium. Para proteger a pesquisa como um todo, mantenha também um backup externo da árvore de projetos.

## Rigor, evidências e organização (0.4.1)

### Estado epistêmico

A classificação pertence ao pesquisador, nunca a uma IA. São estados distintos da situação de arquivamento:
`nao-classificada`, `hipotese`, `em-verificacao`, `confirmado`, `refutado` e `especulacao`.
A confirmação registra o SHA-256 do corpo avaliado. Se os bytes forem posteriormente alterados, o estado efetivo volta a Em verificação; ao registrar a edição, a alteração de estado é persistida. Alterar uma localização de citação ou reancorar invalida a confirmação. Um registro antigo permanece Não classificado; não se presume confirmação.

```bash
studium notae estados
studium notae estado conferencia-oscilador hipotese --motivo "Ainda sem medição" -p tcc
studium notae estado conferencia-oscilador confirmado --motivo "Conferido na bancada" -p tcc
studium notae lista --estado confirmado -p tcc
```

Na ficha STU122, S prepara a classificação; o motivo fica no histórico. A coluna Estado e a linha de informação do catálogo indicam o estado efetivo. A classificação não constitui validação objetiva por parte do software.

### Âncora de evidência

Crie a nota com `--referencia CHAVE`. B na ficha prepara a âncora; E abre a evidência.
Uma âncora registra o caminho de uma versão anexada, seu SHA-256, a localização e a data de criação. Não segue automaticamente a versão mais recente de uma página web. Uma versão anterior pode ser selecionada pelo nome do arquivo exibido na ficha da Bibliotheca.

```bash
studium notae ancora minha-nota --pagina 42 -p tcc
studium notae ancora minha-nota --paragrafo 3 -p tcc
studium notae ancora minha-nota --tempo 00:02:30 -p tcc
studium notae ancora minha-nota --pagina 7 --versao fonte-001.pdf -p tcc
studium notae evidencia minha-nota -p tcc
```

Cada nota tem uma âncora corrente. Mudar a âncora registra o evento; versões de fontes permanecem na Bibliotheca. Páginas são índices físicos (a primeira é 1, não necessariamente a numeração impressa). Se `pdfinfo` estiver instalado, o limite de páginas é verificado. Xreader ou Evince abre PDF; mpv posiciona áudio/vídeo em segundos, sujeito à precisão de busca da mídia. Parágrafos de TXT, Org, Markdown ou LaTeX são intervalos de linhas não vazias; a CLI imprime o trecho e o leitor navega até o início. Não há localização semântica de parágrafos em PDF/HTML ou transcrição automática. Uma fonte alterada, ausente ou de integridade incompatível é recusada. A consulta bem-sucedida alimenta o histórico bibliográfico.

### Espelhos e exportação limpa

```bash
studium notae espelha Scriptorium/artigo.org --rigor -p tcc
studium notae verifica -p tcc
studium notae sincroniza Scriptorium/artigo.org -p tcc
```

O comando cria `Scriptorium/Exportacoes/artigo-espelho.org` e o manifesto `.notae.json` correspondente. A verificação recalcula o conteúdo a partir do original e das notas atuais. A tela Scriptorium avisa ao ser atualizada/aberta quando há espelhos desatualizados, bloqueados ou editados fora do programa. `notae sincroniza` atualiza mediante comando explícito e preserva original; alterações manuais na cópia são recusadas. Não há processo permanente de monitoramento nem edição em tempo real do manuscrito. Para saídas alternativas, informe o mesmo `--saida` na criação e na atualização. `notae compila` continua gerando uma cópia pontual, sem sobrescrever.

Por padrão são recusadas notas marcadas como hipótese, em verificação, refutadas ou especulações, bem como material interno (diário, tarefa, índice, decisão e post-it). Notas antigas não classificadas continuam reutilizáveis; use `--rigor` para admitir somente confirmadas. `--provisorias` é uma opção deliberada de preparação de rascunho e não pode coexistir com `--rigor`.

A limpeza atua no fragmento da nota, não no manuscrito original. Etiquetas da ficha JSON, vínculos e histórico não são exportados. São removidos cabeçalhos Org TITLE, FILETAGS e STUDIUM_, gavetas PROPERTIES, tags no fim de títulos Org, comentários Org em linhas próprias, blocos COMMENT ou STUDIUM_PRIVATE, comentários Markdown iniciados em linha própria, comentários LaTeX em linha própria e ambiente comment. Links explícitos para caminhos Notae (Org, Markdown e LaTeX href) conservam somente o rótulo visível. Blocos literais mantêm seus comentários e código. Regiões privadas não encerradas bloqueiam a exportação. Não é um analisador completo de todos os dialetos; é recomendável revisar os derivados antes de publicação. Citações continuam na sintaxe nativa (a formatação CSL final depende do fluxo de composição).

### Versões nomeadas

```bash
studium notae versao salva conferencia-oscilador "v1 - cálculo inicial" -p tcc
studium notae versao lista conferencia-oscilador -p tcc
studium notae versao abre conferencia-oscilador v0001 -p tcc
studium notae versao restaura conferencia-oscilador v0001 --confirmar -p tcc
```

Desde a 0.18.0, `--motivo` diz por que a versão foi guardada, e a lista mostra o motivo, o SHA-256 e os espelhos feitos de cada texto (NOT-004):

```bash
studium notae versao salva conferencia-oscilador "Antes da medição nova" --motivo "Guardar o raciocínio antes de trocar o cristal" -p tcc
studium notae versao compara conferencia-oscilador v0001 -p tcc           # v0001 contra o texto atual
studium notae versao compara conferencia-oscilador v0001 v0002 -p tcc
```

A comparação mostra as linhas que saíram (`-`) e as que entraram (`+`), com três linhas em volta, à maneira do `diff -u`, e o SHA-256 dos dois textos; uma versão que não confere com o SHA-256 registrado não é comparada. Cada espelho (`notae espelha`) guarda no manifesto, em `notas`, o identificador e o SHA-256 do texto de cada nota chamada. `notae versao lista` diz assim que espelho usou que versão, e `notae verifica`, quando um espelho está desatualizado, diz que notas mudaram desde então e que versão delas o espelho tem. Nada sobrescreve o manuscrito: `notae sincroniza` continua sendo a única forma de refazer um espelho.

A ficha mostra as versões, K salva e W abre a indicada. A restauração salva automaticamente o conteúdo anterior, volta a Em verificação e registra a alteração. O corpo das versões fica em `Notae/Versoes/<id>/`, com SHA-256 na ficha. Versões são conteúdos textuais pontuais, não cópias de toda a ficha ou do projeto. Não entram nas notas nem na agenda.

### Índices vivos, captura e decisões

```bash
studium notae indice "Método CAN" --id metodo-can --filtro "etiqueta=CAN; estado=confirmado" -p tcc
studium notae indice lista metodo-can -p tcc
studium notae altera metodo-can --filtro "tipo=diario; de=2027-03-01; ate=2027-03-31" -p tcc
studium notae captura "Conferir hipótese sobre o cristal" --tipo pensamento -p tcc
studium notae captura "Rever tabela" --tipo tarefa --data 2027-03-29 --prazo -p tcc
studium notae decisao "Abandonar método X" --escolha descartar --motivo "Amostra insuficiente" --data 2027-03-22 --evidencia conferencia-oscilador -p tcc
studium notae lista --tipo decisao --escolha descartar --de 2027-03-01 -p tcc
```

I no catálogo prepara o índice vivo; sua ficha mostra membros gerenciados, não arquivados e atuais, sem duplicar conteúdo. Filtros de índice são combinados por E; a etiqueta é exata, e as datas referem-se ao diário ou, quando não há data de diário, à criação. V permite abrir uma ficha pelo ID, e I na ficha do índice prepara a alteração do filtro. Alt+n, em qualquer painel de projeto fora de um campo de edição, prepara a captura na barra de comandos. A nota não muda o painel de origem. No Emacs, C-c s c (ou M-x studium-quick-capture); no Vim/Neovim, :StudiumCaptura texto ou <LocalLeader>sc. Ambos preservam o buffer. A mesma CLI funciona no projeto, com `STUDIUM_PROJETO` e `STUDIUM_HOME` fornecidos pela integração existente. Tarefas com data usam a própria Agenda; decidir exige uma justificativa. J na ficha ou catálogo prepara uma decisão; o diário da data reúne as decisões em sua ficha. As escolhas são adotar, descartar e revisar. Registre uma nova decisão para rever uma anterior; a justificativa estruturada original permanece no registro.

Desde a 0.18.0 (NOT-007), a captura aceita também `--tipo fichamento` e `--origem <arquivo do projeto>`: Alt+n na Bibliotheca (STU110) já traz a referência escolhida, e no Scriptorium (STU140), o texto escolhido; a nota guarda de onde veio em `captured_from` e mostra isso entre os vínculos. Uma decisão registra também `--alternativas`, `--hipotese`, `--objetivo`, `--experimento` (identificadores do Investigatio, como H01) e `--prazo`, uma data para revê-la. O prazo vira uma tarefa na Agenda, "Rever a decisão: …", com vínculo para a nota; `notae decisao altera` muda o motivo, as alternativas, o que a decisão afeta ou o prazo, e move a mesma tarefa em vez de criar outra. No texto da nota, uma linha que `notae decisao` escreveu ("Motivo: …") só muda enquanto estiver como foi escrita; se a pessoa a reescreveu, fica como está, e a mensagem diz isso. O registro guarda o valor novo, e o anterior fica no histórico.

```bash
studium notae captura "O atraso do transceptor domina" --tipo fichamento --referencia davis2007 --origem Scriptorium/introducao.org -p tcc
studium notae decisao "Usar cristal de 20 ppm" --escolha adotar --motivo "Margem para 5 Mbit/s" --alternativas "Oscilador MEMS" --hipotese H01 --experimento EXP01 --prazo 2027-04-05 -p tcc
studium notae decisao altera usar-cristal-de-20-ppm --motivo "Margem confirmada na bancada" --prazo 2027-04-12 -p tcc
studium notae decisoes --hipotese H01 -p tcc        # linha do tempo
studium notae lista --hipotese H01 -p tcc
```

## Vínculos, relações e conferência (0.18.0)

Toda ligação entre notas é por identificador permanente: renomear uma nota, ou movê-la com `notae move`, não quebra nada (NOT-001). `notae vinculos <nota>`, e G na ficha (STU127), mostram numa só tabela o que sai dela e o que chega a ela, com o tipo, o título, o projeto, o alvo e a situação do outro lado:

| Sentido | Tipos |
|---|---|
| saída | vínculo (`notae vincula`), uma relação com tipo, referência, citação no texto (`[cite:@chave]`), âncora, chamada `{{notae:id}}`, link para arquivo, captura, tarefa da agenda, membro de índice, decisão do dia |
| entrada | as mesmas, vistas do outro lado: notas que a vinculam ou relacionam, textos do Scriptorium que a chamam ou têm link para o seu arquivo, evidências de hipóteses e objetivos do Investigatio, cartões da Memoria feitos dela, índices que a reúnem |

Uma referência ausente ou retirada, uma nota que já não existe, um arquivo que não está mais lá e uma âncora que não confere aparecem como quebrados. Outro projeto entra só quando escolhido: `--todos` mostra as relações escritas noutros projetos para esta nota. O Diarium não é lido. Na STU127, Enter abre o outro lado, x prepara a correção de um vínculo quebrado e o mostra também as relações dos outros projetos.

```bash
studium notae relaciona conferencia-oscilador hipotese-ressincronizacao --tipo fundamenta --motivo "A medição do cristal sustenta a hipótese" -p tcc
studium notae relaciona sobre-o-tempo-de-lamport hipotese-ressincronizacao --tipo contradiz --motivo "Relógios lógicos dispensam a ressincronização" --ancora "§ 2" -p tcc
studium notae relacoes hipotese-ressincronizacao -p tcc
studium notae vinculos hipotese-ressincronizacao -p tcc
studium notae vinculos confere -p tcc
studium notae vinculos corrige ensaio Notae/Acervo/sumiu.org Notae/Acervo/achado.org -p tcc     # mostra
studium notae vinculos corrige ensaio Notae/Acervo/sumiu.org Notae/Acervo/achado.org --confirmar -p tcc
studium notae independente para-lembrar -p tcc
studium notae move hipotese-ressincronizacao Notae/Temas/hipotese-ressincronizacao.md --confirmar -p tcc
```

Relações (NOT-003) têm tipo, sentido, autoria, data e motivo obrigatório; a âncora (página, parágrafo) é opcional. Os tipos são fundamenta, contradiz, complementa, deriva-de, exemplifica, exige-verificacao e sintetiza, e cada um tem a sua leitura do outro lado (fundamentada por, contradita por, complementada por, origina, exemplificada por, verificação pedida por, sintetizada por). Um tipo da própria pessoa fica como ela o escreveu, e do outro lado lê-se com "(recebida)". A relação é gravada na nota que a escreveu, em `relations`; nada é inferido de texto, e duas notas podem se relacionar de mais de um modo. Para mudar o motivo, a relação sai com `--remove` e é registrada de novo: o histórico guarda as duas. Uma relação para outro projeto exige `--projeto-alvo`.

A conferência (NOT-002) diz as órfãs (sem vínculo de entrada nem de saída), vínculos e relações para notas ausentes, referências ausentes ou retiradas, links quebrados, âncoras alteradas (e, numa nota confirmada, que a confirmação pede conferência), chamadas dentro de notas, ciclos de chamadas, chamadas de textos do projeto para notas ausentes e uma etiqueta escrita de dois modos. Órfã é aviso, não erro; `notae independente` diz que a nota fica de pé sozinha de propósito, e a conferência passa a chamá-la de independente. A saída é 1 quando há problema. A correção nunca é automática: `notae vinculos corrige` mostra as linhas que mudariam e só as muda com `--confirmar`, trocando apenas o destino do link. Um vínculo do registro para uma nota que já não existe se corrige para outra nota do mesmo modo.

`notae move` muda o texto de lugar dentro de Notae (fora de Registros, Versoes, Resultados e Diario), no mesmo formato, e reescreve, numa só operação, os links relativos do próprio texto, os links de outros textos do projeto para ele, os da Agenda e a `:ORIGEM:` dos cartões da Memoria. Sem `--confirmar`, mostra o que mudaria. Uma nota de uma referência fica em `Notae/Referencias/<chave>/`.

## Modelos da pessoa (0.18.0)

Cada tipo tem o seu modelo do Studium, em Org, Markdown e LaTeX (NOT-005). Um modelo da pessoa fica em `Templates/Notae/` do espaço (normalmente `~/Studium/Templates/Notae/`), como `<nome>.org`, `<nome>.md` ou `<nome>.tex`:

- com o nome de um tipo (`ensaio.org`), toma o lugar do modelo do Studium para esse tipo e formato;
- com outro nome (`entrevista.md`), é um modelo próprio, que faz notas do tipo declarado numa das primeiras linhas: `#+STUDIUM_MODELO_TIPO: tecnica` (Org), `<!-- STUDIUM_MODELO_TIPO: tecnica -->` (Markdown) ou `% STUDIUM_MODELO_TIPO: tecnica` (LaTeX). Sem a linha, o tipo é nota. Diário, índice e decisão têm comandos próprios e não têm modelos com outro nome.

Os campos `{{titulo}}`, `{{data}}` (dd/mm/aaaa), `{{data_iso}}`, `{{autoria}}`, `{{tipo}}`, `{{referencia}}`, `{{etiquetas}}`, `{{pagina}}` e `{{projeto}}` são trocados como texto (no LaTeX, com os caracteres especiais escapados); nada num modelo é executado. Os campos de controle (tipo, referência, estado, autoria, datas) continuam no registro, não no texto. Uma nota guarda em `model` o nome, o arquivo e o SHA-256 do texto do modelo que a fez: editar o modelo depois muda as notas novas, nunca as que já existem.

Um modelo que não pode ser usado (campo desconhecido, chamada `{{notae:…}}`, tipo desconhecido, texto que não é UTF-8, acima de 256 KiB, vínculo simbólico, nome fora de letras minúsculas, números e hífens) é recusado antes de qualquer gravação: nenhuma nota é criada, e a mensagem diz o que corrigir. `--texto` cria a nota sem modelo.

```bash
studium notae modelos -p tcc
studium notae modelo copia ensaio -p tcc                                  # Templates/Notae/ensaio.org
studium notae modelo copia tecnica --como entrevista --formato markdown -p tcc
studium notae modelo mostra entrevista -p tcc
studium notae nova "Entrevista com a equipe" --modelo entrevista -p tcc
```

## Revisão epistêmica (0.18.0)

`notae revisao` é a fila manual das afirmações a rever (NOT-006): hipóteses, verificações e especulações há mais de 30 dias no mesmo estado (`--estado`, `--dias`), e as confirmações cujo texto ou evidência ancorada mudou desde então. `--etiqueta` e `--capitulo <texto do Scriptorium>` limitam a fila. A idade conta da última mudança de estado no histórico. A fila só lista: a classificação continua sendo da pessoa, com `notae estado`, e nenhuma fonte, prazo ou evidência muda um estado sozinha. O estado fica na listagem (`notae lista --json`, campo `epistemic`) e na ficha; o texto científico (espelho, compilação) não leva metadados internos, e uma hipótese só sai num espelho com `--provisorias`.

`notae indice grupos <índice> --agrupar etiqueta|periodo|relacao` mostra os membros de um índice vivo agrupados por etiqueta, por mês do diário (ou da criação) ou pelas relações que escrevem.

```bash
studium notae revisao -p tcc
studium notae revisao --dias 60 --etiqueta CAN -p tcc
studium notae revisao --capitulo Scriptorium/fundamentacao-teorica.org -p tcc
studium notae indice grupos metodo-can --agrupar periodo -p tcc
```

### Código, fórmulas e resultados isolados (opcional)

O leitor colore lexicalmente blocos de código Org e Markdown, sem executar código. Emacs/Vim continuam sendo o espaço de edição e realce completo. Para execução explícita, instale os componentes opcionais do sistema (no Mint, procure `bubblewrap`, `python3`, `r-base-core`, `texlive-latex-base`, `texlive-latex-recommended`, `texlive-fonts-recommended`, `mpv` e `poppler-utils` conforme necessário). Nenhuma dessas ferramentas é dependência obrigatória da interface.

```bash
studium notae executa meu-codigo --linguagem python -p tcc
studium notae executa analise-r --linguagem r -p tcc
studium notae renderiza minha-formula --abrir -p tcc
studium notae resultado meu-codigo exec-1 stdout.txt -p tcc
studium notae resultado minha-formula exec-1 formula.pdf -p tcc
```

Código exige uma única região de código completa (Org begin_src, Markdown cercado ou LaTeX verbatim) na linguagem escolhida; fórmula exige uma expressão isolada entre delimitadores LaTeX de exibição ou dois cifrões no Markdown. X prepara a execução/renderização na ficha, O abre um resultado. Prévia gráfica é um PDF gerado sob demanda, não renderização contínua no terminal. É possível salvar um gráfico PNG no diretório corrente do programa executado; o executor retorna no máximo oito imagens, limitadas a 8 MiB no total. Os arquivos e logs são preservados em `Notae/Resultados/<id>/exec-N/`, vinculados ao estado do texto pela soma SHA-256, sem entrar no catálogo de notas. O pesquisador pode usar o caminho do PNG ou PDF no manuscrito. Não há inclusão automática de gráficos nem tradução de código.

Desde a 0.15.0, o código e as fórmulas rodam pelo mesmo executor isolado dos experimentos do Investigatio (`core/isolamento`): Bubblewrap sem rede, sem a pasta do projeto e sem o home, com o sistema somente para leitura e só uma pasta temporária gravável; 15 segundos de parede e de processador, 1 GB de memória por processo, LaTeX sem shell escape. Com o Bubblewrap 0.8 ou mais novo, o código também não cria espaços de usuário próprios. O processo não é iniciado diretamente no host se a preparação falhar, e não há perfil local para notas. Isso reduz riscos, mas não constitui garantia contra código hostil ou vulnerabilidades do kernel; execute apenas código de confiança. Não há instalação automática de pacotes nem busca na rede. Se o kernel bloquear namespaces, a execução é recusada, com o motivo. O teste `tut_002_notae_no_mesmo_executor` confere a execução positiva, a casa e a rede negadas.

## Com a Memoria e a Praesentatio

- `#+MEMORIA: pergunta :: resposta`, ou `#+MEMORIA: pergunta` seguida da resposta no parágrafo de baixo, cria um cartão de revisão sem copiar a nota. O cartão se altera na nota; a sessão de revisão abre a nota com `o`. Notas em `Notae/Versoes` e `Notae/Resultados` não são lidas.
- Notas são privadas. Na Praesentatio, uma nota incluída, ou mencionada pelo caminho no texto publicado, é um achado crítico da auditoria; uma nota em especulação também. O caminho é levar o conteúdo para um texto do Scriptorium.

### Promoção para a redação

`U` no STU120 ou STU122 abre a conferência (STU128) de uma cópia da
prosa autoral. `F2` grava um rascunho no Scriptorium; `R` renova a
conferência. O original, inclusive sua ficha e seu histórico, permanece no
Notae. A cópia fica fora das obras até inclusão deliberada. O STU127
apresenta sua proveniência. Ver *Promoção editorial de notas* em
[SCRIPTORIUM.md](SCRIPTORIUM.md) para os limites e os comandos do shell.
