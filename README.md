# Studium

Ambiente de pesquisa acadêmica no terminal. A versão **1.5.0 (Firmitas)** consolida a 1.4 (comandos lentos que dizem onde estão e podem ser cancelados, uma interface que sobrevive a uma tela que falha, perfis conferidos e módulos sem ciclos de dependência) e simplifica a organização do texto na Compositio: o texto nasce na obra, cada texto diz onde está nela, e um capítulo pode ter o seu texto de introdução. Nenhum comando, tecla ou formato saiu. Ela mantém o catálogo local de modelos LaTeX da 1.4 ([Exemplaria](docs/modulos/EXEMPLARIA.md)), o [Dictionarium](docs/modulos/DICIONARIO.md) e a Compositio. Consulte as [notas de lançamento](docs/releases/RELEASE_NOTES_1.5.md) e o [roadmap](ROADMAP.md). Licença GPL-3.0-or-later (veja [LICENSE](LICENSE)).

Da versão 0.19.0, Editio: a obra composta com figuras, tabelas, equações e códigos numerados, glossário, siglas, índice remissivo paginado pelo LaTeX e a capa, a folha de rosto, o sumário e as referências no lugar que a norma lhes dá; a auditoria diz, linha a linha, o que impede a exportação e o que é um aviso que você aceita com um motivo, e o rigor para submeter; transclusões fixadas numa versão; uma exportação conferida e isolada que nunca troca uma boa por uma vazia; comentários de revisão fora do texto, submissões com rodadas congeladas e perfis de formatação com a fonte de cada regra. Na Praesentatio, publica-se a prévia que você aprovou, byte a byte, com as figuras limpas de metadados, uma edição anônima para avaliação cega, edições comparadas, perfis de destinatário, reuniões de orientação e relatórios de mudanças. Da 0.18 (Eruditio) vêm os vínculos das notas nos dois sentidos, o FSRS-6 conferido, a agenda que planeja e acompanha e o diário com revisões. Da 0.17 (Scientia) vêm os manifestos de execução e os resultados conferidos do Investigatio, e as fontes conferidas, a proveniência dos campos e as matrizes de literatura da Bibliotheca. Da 0.16 (Ordinatio) vêm a busca com índice e filtros, os identificadores escritos dos cartões, a volta à tela em que se parou e as teclas próprias. Da 0.15 (Tutela) vêm os experimentos isolados, as cópias de segurança verificadas e cifráveis, a confiança nas chaves como decisão sua e o diagnóstico do espaço. Da 0.14 (Integritas) vêm a leitura estrita, gravação segura e transações recuperáveis: um arquivo cuja leitura crítica falhou não é regravado por esse fluxo, e operações transacionais interrompidas podem ser recuperadas nos cenários suportados. Da 0.13.0 vem a tela que traz arquivos de Downloads para a Bibliotheca; da 0.12.0, a Lixeira dos projetos excluídos; da 0.11.0, os papéis CRediT, opcionais; da 0.10.0, a cópia assinada pela chave SSH; da 0.9.0, a cópia do projeto inteiro, com autoria e datas de criação que não se trocam.

![Visão geral de um projeto](docs/telas/stu100-visao-geral.svg)

O Studium reúne referências, notas, experimentos, textos, revisão espaçada, agenda, relatórios e versões de cada trabalho em arquivos de texto (Org e BibTeX), que continuam legíveis sem o programa. Ao lado dos projetos, um diário pessoal cita o que eles guardam. A interface é um terminal institucional, operado pelo teclado. A edição fica com o Emacs, o Vim ou o Neovim. Os arquivos permanecem locais; a captura web, as consultas DOI e a instalação de estilos CSL, quando solicitadas, acessam a rede.

É um só executável, em C++20, sem bibliotecas de interface. Não tem login: cada usuário do sistema tem o seu `~/Studium`, protegido pelas permissões do próprio sistema, e nada é compartilhado pela rede.

## Instalação

Requisitos de compilação: Linux, Python 3 (apenas para embutir recursos) e um compilador de C++20: GCC 10 ou mais novo, ou Clang 18. O Git é necessário para o registro de versões, e o `ssh-keygen` do OpenSSH 8.0 ou mais novo (pacote `openssh-client`) para assinar e conferir cópias; sem ele, as cópias saem e abrem sem assinatura. O Bubblewrap isola os experimentos e o código das notas; sem ele, eles só rodam no perfil local, pedido a cada vez. O `age` cifra os backups, quando você quiser.

```bash
sudo apt install g++ python3 git curl pandoc librsvg2-bin poppler-utils xdg-utils coreutils bubblewrap age  # Mint, Ubuntu, Debian
bash install.sh
export PATH="$HOME/.local/bin:$PATH"
studium
```

O instalador compila, copia o programa para `~/.local/bin` e pergunta se deve instalar as integrações com os editores que encontrar. Não usa sudo, não altera o shell e não abre seus arquivos de configuração. Para desfazer tudo, sem tocar na sua pesquisa: `bash install.sh --remover`.

Na primeira vez, o Studium pergunta autoria, instituição e editor, e cria `~/Studium`.

Para experimentar sem criar ou modificar o espaço habitual: `studium tutorial iniciar`. O exemplo fica em `$XDG_STATE_HOME/studium/tutoriais` (por padrão, `~/.local/state/studium/tutoriais`), separado das pesquisas. Consulte `man -L pt_BR studium` após instalar o pacote.
Em uma instalação por pacote, use `man studium`.

### Quem vem da versão 0.18.0

Execute `bash install.sh` no diretório novo, ou `git pull` e `bash install.sh` na sua cópia do repositório. Os projetos não mudam. O que muda no uso:

- Publicar tem dois passos: `praesentatio publica` (ou `praesentatio prepara`) prepara a prévia em `Praesentatio/previas/`, e `praesentatio publica --confirmar` publica exatamente ela, depois de conferir que nada mudou. Na interface, `c` em revisão prepara a prévia; com ela pronta, `c` põe a publicação na linha de comando, e Enter a confirma.
- As figuras de um pacote saem sem metadados (EXIF, GPS, texto do PNG, comentários, o nome do arquivo do Inkscape); o original não muda. Um caminho que só estava nos metadados deixa de bloquear. Uma figura em PDF pede `--aceitar-sem-limpeza`, porque o Studium não a confere; um SVG que buscaria algo fora ao abrir bloqueia.
- Um e-mail num texto deixou de ser lido como citação.
- A exportação do Scriptorium pára nos críticos da auditoria, como chave ausente, e diz a linha. O Pandoc roda isolado quando o Bubblewrap pode; a exportação anterior só é trocada por uma conferida.
- Na composição (STU143), G põe um elemento gerado (capa, folha de rosto, listas, sumário, referências, glossário, índice), e `e` numa linha da auditoria abre o editor ali.

Detalhes em [docs/requisitos/EDITIO.md](docs/requisitos/EDITIO.md).

### Quem vem da versão 0.17.0

Execute `bash install.sh` no diretório novo, ou `git pull` e `bash install.sh` na sua cópia do repositório. Os projetos não mudam. O que muda no uso:

- `diario leva` pede `--confirmar`, e só grava o vínculo entre a nota e a entrada com `--vinculo`. O Emacs e o Vim perguntam.
- `agenda conclui` e `agenda adia` numa série perguntam qual: `--ocorrencia` ou `--serie`. Toda mudança de data guarda a data anterior como linha de base (`:BASE_DATA:`, uma vez) e uma linha no `:LOGBOOK:` da entrada; `--motivo` diz por quê.
- Um modelo seu em `~/Studium/Templates/Notae/<tipo>.org` passa a valer para as notas novas daquele tipo; um modelo que não pode ser usado é recusado, e nada é criado.
- O ajuste da Memoria (`memoria ajusta`) só aceita os parâmetros novos quando eles preveem melhor as revisões que ficaram de fora do treino; o piso de estabilidade passou a 0,001, o da referência.
- Na ficha de uma nota, G mostra os vínculos (STU127); no calendário, G abre o cronograma (STU164) e S a semana (STU165).

Detalhes em [docs/requisitos/ERUDITIO.md](docs/requisitos/ERUDITIO.md).

### Quem vem da versão 0.16.0

Execute `bash install.sh` no diretório novo, ou `git pull` e `bash install.sh` na sua cópia do repositório. Os projetos não mudam. O que muda no uso:

- Cada execução de experimento grava `execucoes/runNN/manifesto.json`: `investigatio execucao lista EXP01` e `investigatio execucao mostra EXP01 run03`. STU132 mostra de qual execução são os resultados e se estão desatualizados.
- Uma execução que escreve um resultado impossível (um p-valor fora de 0 a 1, um p-valor sem o teste que o produziu, um desvio padrão com n = 1) falha, e nada é publicado. Os resultados das versões anteriores continuam lidos. Na tela, os números saem com vírgula decimal.
- Os experimentos novos têm o protocolo do tipo de investigação (`--tipo simulacao`, `qualitativo`, `teorico`...), com uma tabela de variáveis; os parâmetros de cada execução vão em `--parametros "taxa=500;nos=3"`, e os lotes em `investigatio lote inicia`, depois de `investigatio lote prever` (um lote de mais de 50 execuções pede `--confirmar`). `investigatio execucao compara` põe execuções lado a lado e diz o que falta ou não se compara. O modelo de script novo escreve o formato `studium-resultados` e calcula os quartis pelo método inclusivo.
- `referencia completa` não escreve mais por cima de nada: o que a consulta diz de diferente fica ao lado (`referencia proveniencia`), e você aceita ou recusa. Uma alteração à mão marca o campo como manual.
- As consultas de DOI, PMID, ISBN, arXiv e Unpaywall ficam guardadas: a mesma consulta, dentro da validade, não vai à rede. `--atualiza` consulta de novo, `--sem-rede` usa só o que está guardado.
- `referencia auditoria` confere cada versão das fontes pelo SHA-256, as âncoras das notas, a situação editorial e as duplicatas, agora em tempo linear: com 5.000 referências, leva menos de meio segundo, onde antes levava mais de um minuto. Aceita o escopo da exportação (`--chaves`, `--etiqueta`, `--citadas`...).

### Quem vem da versão 0.15.0

Execute `bash install.sh` no diretório novo, ou `git pull` e `bash install.sh` na sua cópia do repositório. Os projetos não mudam. O que muda no uso:

- `studium busca` aceita filtros na expressão (`studium busca prioridade tipo:notae etiqueta:can`), páginas (`--pagina`), todos os projetos (`--todos`) e o Diarium (`--diario`). As cópias que o Studium faz (`Notae/Versoes`, as exportações, as publicações) não aparecem mais na busca. O índice fica em `~/.cache/studium/indice` e se refaz sozinho.
- `studium -p tcc memoria ids` mostra os cartões escritos à mão sem identificador, cujas revisões se perderiam ao editar a pergunta; com `--confirmar`, escreve o identificador em cada um. Uma linha `#+MEMORIA[id]:` não é lida como cartão pela 0.15.
- Ao abrir sem endereço, o Studium volta à tela e à linha em que você parou (configuração "Ao abrir").
- Uma linha que não segue a gramática no shell (comando ou opção desconhecidos, opção sem valor, argumento que falta) termina com o código 2, não 1. `-p projeto` antes do comando não é mais tomado como valor da última opção.
- Novos: `teclas` e `teclado testa`, `versao desfaz`, `versao compacta`, `comandos lista` e `comandos limpa`, `indice reconstroi`, `referencia exporta csv`, `ajuda =112`, configurações "Compactação", "Comandos guardados", "Ao abrir" e "Contraste".

### Quem vem da versão 0.14.1

Execute `bash install.sh` no diretório novo, ou `git pull` e `bash install.sh` na sua cópia do repositório, e instale o Bubblewrap (`sudo apt install bubblewrap`). Os projetos não mudam. O que muda no uso:

- `investigatio experimento roda` executa o experimento isolado: sem rede, sem a sua pasta pessoal, com o sistema somente para leitura e limites de tempo e de recursos. Um experimento que precise da rede, de um dispositivo ou de algo fora da pasta dele roda com `--local`, que é dito a cada vez. Sem o Bubblewrap, só o perfil local roda.
- As chaves das cópias recebidas aparecem em STU026 como "anterior à 0.15" até você confirmar cada uma (`a`, ou `studium chave confirma <impressão digital> --confirmar`), de preferência depois de conferir a impressão digital com quem a usa. Na primeira mudança, `.studium/chaves.json` passa ao formato 2, que a 0.14.1 lê como de uma versão mais nova e não regrava.
- Importar de novo uma cópia que já virou projeto pede `--de-novo`.
- Novos: `studium backup cria <pasta>` (cópia de segurança do espaço inteiro), `studium diagnostico` (`=027`), `studium integridade verifica`, `=010` e `studium tarefas lista` (o que roda ou parou no meio). As falhas ficam registradas, sem conteúdo, em `~/Studium/.studium/registro.log`.

### Quem vem da versão 0.14.0

Execute `bash install.sh` no diretório novo, ou `git pull` e `bash install.sh` na sua cópia do repositório. Nada muda nos arquivos. O que muda no uso:

- Criar um projeto, publicar um pacote da Praesentatio e terminar uma execução do Investigatio deixam de poder parar pela metade: o resultado aparece inteiro, ou nada aparece. Uma pasta `.studium-tmp-…` deixada por uma queda não é um projeto; a proteção do espaço (`P` na tela inicial, STU025) a mostra, e `L` a remove.
- Uma nota cujo registro não pode ser lido aparece na Notae como "ilegível", com o motivo, e as outras seguem utilizáveis. Um arquivo de cartões que não pode ser lido é avisado na Memoria.
- Registros gravados por uma versão mais nova do Studium são mostrados como ilegíveis por esta, e nunca regravados.

### Quem vem da versão 0.13.0

Execute `bash install.sh` no diretório novo, ou `git pull` e `bash install.sh` na sua cópia do repositório. Nada muda nos arquivos: a 0.14 lê os projetos como estão. O que muda no uso:

- Um arquivo que o Studium não consegue ler inteiro (acima do limite, sem permissão, um link) não é mais regravado: a operação para e diz qual arquivo e por quê, e nada é alterado.
- Um arquivo alterado por fora, por exemplo salvo no editor, enquanto o Studium o altera não é sobrescrito: a versão do Studium fica ao lado, num arquivo `nome.conflito-<data>-<hora>.org`, para você comparar e escolher.
- Uma operação interrompida no meio (o computador desligou, o processo foi encerrado) é anunciada ao abrir o Studium: `studium recuperacao lista` mostra o que ficou, `recuperacao verifica` diz o que aconteceu a cada arquivo, e `recuperacao resolve <identificador> --confirmar` conclui ou desfaz.
- `versao restaura` guarda antes o estado atual do arquivo: numa versão, quando dá, ou numa cópia privada em `.git/studium/preservados`, conferida byte a byte. Se não conseguir guardar, não restaura.
- Uma versão de um arquivo leva só esse arquivo: o que você tiver preparado com `git add` fica preparado.
- `studium config verifica` confere a configuração, e `config repara` a corrige guardando a anterior. Com a configuração ilegível ou com um prazo inválido, a Lixeira não apaga nada.

### Quem vem da versão 0.12.0

Execute `bash install.sh` no diretório novo, ou `git pull` e `bash install.sh` na sua cópia do repositório. O que muda no uso:

- `F6` (e `v`) abre as Versões (STU180), sobre a tela em que você estava; lá, `F6` de novo registra uma versão. No Scriptorium e no Investigatio, `v` deixou de registrar a versão de uma seção ou de um experimento: para isso, `scriptorium versao <arquivo>` e `investigatio experimento versao <id>`.
- O rodapé mostra no máximo quatro teclas: `F1`, `F3` e as duas ações principais da tela. As outras estão em `F1`, agrupadas por função. `Tab` e `Enter` não aparecem mais, mas valem como antes. A visão geral do projeto e a tela inicial continuam mostrando todas as que couberem.
- A visão geral não tem mais as seções VERSÕES e RECENTES: as versões estão em `F6`, e os documentos alterados por último em `R` (STU186).
- As fontes da Bibliotheca (PDFs e capturas) saem do histórico na primeira mudança que você fizer na Bibliotheca, numa versão própria: ficam na pasta e na cópia, e a ficha guarda o SHA-256 de cada uma. As versões antigas continuam com as fontes que já tinham, porque o histórico não é reescrito. O histórico passa a ser compactado sozinho.
- A ficha do projeto ganha Departamento, e "Curso ou programa" passa a se chamar Curso.

### Quem vem da versão 0.11.0

Execute `bash install.sh` no diretório novo, ou `git pull` e `bash install.sh` na sua cópia do repositório. Nada muda nos seus arquivos. Em Contribuições (STU102), a declaração em inglês passou de `t` para `i`, porque `t` é Hoje em todas as telas.

### Quem vem da versão 0.10.0

Execute `bash install.sh` no diretório novo. Nada muda nos seus arquivos, e nada novo é pedido: os papéis CRediT só existem se você os registrar. Os papéis são eventos da origem do projeto: as versões 0.10.0 e 0.9.0 conservam esses eventos e os levam nas cópias, só não têm a tela dos papéis.

### Quem vem da versão 0.9.0

Execute `bash install.sh` no diretório novo. Nada muda nos seus arquivos. Se você já tem uma chave SSH em `~/.ssh`, as próximas cópias saem assinadas com ela (a Configuração geral mostra qual, e `chave usa nenhuma` desliga); se não tem, as cópias continuam como antes, e a Configuração geral cria a do Studium quando você quiser. Uma cópia assinada pede a 0.10.0 para ser aberta; as sem assinatura continuam abrindo na 0.9.0, e um projeto que passe por uma instância 0.9.0 volta sem perder as chaves da origem.

### Quem vem das versões 0.4 a 0.8

Execute `bash install.sh` no diretório novo e deixe-o atualizar as integrações dos editores: elas trazem os comandos novos (levar um trecho do diário a um projeto) e deixam de fazer cópias de segurança ao lado dos textos do Studium. Nada muda nos seus arquivos ao instalar. Cada projeto ganha a sua origem (`.studium/origem.json`) na primeira mudança registrada, a partir da autoria e da data de criação da ficha, com um evento de adoção; `studium projeto origem -p <projeto>` a registra na hora. Arquivos criados por versões anteriores mantêm as permissões que tinham: `studium espaco verifica` mostra quais estão abertos a outros, e `studium espaco protege` os fecha.

### Quem vem das versões 0.3.x

Execute `bash install.sh --sem-editores` no diretório novo para atualizar o executável sem alterar a configuração dos editores. Os projetos existentes são mantidos. Não recrie `~/Studium`. A Bibliotheca lê os registros anteriores sem migração destrutiva. O Notae mostra arquivos antigos como legados; a incorporação é opcional e preserva seu conteúdo.

### Quem vem da versão 0.2.0

Execute `bash install.sh` no diretório novo. Não execute novamente `studium iniciar` nem copie o novo código por cima de `~/Studium`. O catálogo novo é criado dentro de cada projeto somente ao cadastrar a primeira referência. O BibTeX existente é preservado e os registros sem fonte gerenciada aparecem como legados.

### Quem vem da versão 0.1.1

Execute `bash install.sh` no diretório novo. O instalador substitui o comando antigo e indica como apagar o ambiente Python. Seus projetos abrem sem conversão, e todos os comandos antigos (`project new`, `note list`, `search`) continuam valendo.

Dois pontos a saber:

- Projetos antigos não têm histórico de versões. Tecle `v` no projeto para iniciar.
- Ao gravar a ficha de um projeto, o `project.json` passa ao formato 2, que a versão 0.1.1 não lê.

## Uso

### Criar um projeto

Tecle `n` na tela inicial. O painel pergunta título, área, instituição, departamento, curso, orientação, pergunta de pesquisa e prazo. Só o título é obrigatório. Com a data de entrega, o Studium propõe marcos intermediários independentes do tipo de publicação, e mostra o cronograma enquanto você digita.

![Novo projeto](docs/telas/stu001-novo-projeto.svg)

### A tela do projeto

É uma tela de informação: ficha (área, entrega, orientação, prazo, autoria e instituição; o departamento e o curso ficam na ficha completa, `f`, STU103), régua do tempo, calendário, agenda e módulos (os diretórios do projeto). Em janelas altas entram também o resumo e mais compromissos na agenda. As versões ficam em `F6` (STU180), e os documentos alterados por último em `R` (STU186). O calendário mostra, à esquerda de cada dia, o que está planejado e, à direita, o volume do que foi feito. O dia da entrega fica em destaque.

- `h j k l` ou as setas movem o dia; `[` e `]` mudam o mês; `t` volta para hoje.
- `n` agenda no dia selecionado. Aceita tudo em uma linha: `Reunião de orientação 23/12 14h`.
- `Enter` abre o dia, com o que foi planejado e o que foi registrado.
- `Tab` passa para agenda e módulos.

Na agenda, a coluna `Op` recebe a letra da operação: `c` conclui, `e` altera, `a` adia, `d` remove. Remover espera o Enter.

### O diário

`D` na tela inicial abre o Diarium (STU030), e `=030` o abre de qualquer painel, sem fechar o projeto. É escrita livre e pessoal, uma entrada Org por dia em `~/Studium/Diarium/`, fora dos projetos, das versões e das exportações. `E` escreve a página de hoje no seu editor; `n` cria outra entrada do dia, como ensaio, conto ou poema. `M` traz referências e notas de qualquer projeto: a citação entra com a bibliografia do projeto no cabeçalho, para que o Emacs a leia como está, e a leitura (STU035) a mostra por extenso. `A` abre a agenda pessoal (STU036), que tem só o diário: as entradas e as notas para uma data.

![Diarium](docs/telas/stu030-diarium.svg)

```bash
studium diario hoje --editar
studium diario nova "Sobre o tempo de Lamport" --formato ensaio --etiquetas "leitura, tempo"
studium diario insere hoje tcc/@lamport1978time
studium diario nota nova "Ligar para a editora" 29/03 15h
```

Em STU030, `b` ou `/` filtra as entradas (`lamport; formato=diario; ano=2027`). Uma ideia que vira trabalho vai para o projeto sem copiar o diário: `L` na leitura leva a entrada, ou uma seção dela, a uma nota privada do projeto (STU033), que passa a ter as versões e as cópias do projeto. Com o vínculo, que se escolhe, a nota guarda a entrada de onde veio (`D` na ficha volta a ela) e a entrada guarda a nota que fez (`N` a abre).

Desde a 0.18.0: `diario revisao semana` (ou `mes`, `ano`) abre a revisão do período com o que ele teve, e a síntese é sua; um índice pessoal de pessoas, lugares e temas, citados por `[[id:…]]`; relações entre entradas; coleções de escritos (`diario colecao`); `diario exporta` leva só as entradas e os campos escolhidos, e `diario backup` grava um backup só do diário, cifrável.

```bash
studium diario busca lamport --etiqueta leitura
studium diario leva 2027-03-21-sobre-o-tempo-de-lamport.org tcc --tipo ensaio --vinculo --confirmar
studium diario leva hoje tcc --secao "Para lembrar" --vinculo --confirmar
```

Detalhes em [docs/modulos/DIARIUM.md](docs/modulos/DIARIUM.md).

### Cópia do projeto

O projeto inteiro vai para outra instância do Studium num só arquivo `.studium`: todos os arquivos, até as notas privadas e a agenda, o histórico de versões e a origem. `x` na linha do projeto (ou `X` na visão geral) abre a cópia (STU107); `I` na tela inicial mostra as cópias recebidas (STU008), que se conferem por inteiro antes de virar projeto. Um arquivo alterado, acrescentado ou com um byte diferente é recusado.

A autoria original e a data de criação não se trocam: ficam em `.studium/origem.json`, que só recebe acréscimos (coautorias, exportações, importações) e é conferida contra as versões registradas. O texto se edita à vontade; uma origem alterada à mão é apontada, e a cópia de um projeto assim é recusada. A ficha do projeto mostra a autoria como campo fixo.

```bash
studium projeto exporta -p tcc                  # ~/Studium/Copias/tcc-2027-03-22.studium
studium projeto confere tcc-2027-03-22.studium  # tudo conferido, e a impressão digital SHA-256
studium projeto importa tcc-2027-03-22.studium  # em outra instância; --como dá outro identificador
studium projeto origem -p tcc
studium projeto coautoria "Heitor Lima" -p tcc  # acrescenta; nunca retira
```

Com uma chave SSH (a que você já usa no Git, ou a do Studium, criada com uma tecla na Configuração geral), a cópia sai **assinada**: quem recebe sabe quem a gravou e que nada mudou depois. Assinar não cifra nada e não impede ninguém de abrir, editar ou repassar o projeto; basta enviar o arquivo `.studium`. O Studium nunca vê a senha da chave: o `ssh-keygen` pergunta, ou o agente responde. A primeira cópia de uma chave a torna conhecida (STU026), e uma cópia de outra chave com o mesmo nome é apontada.

```bash
studium chave mostra                    # a chave que assina e a impressão digital dela
studium chave cria                      # ~/.ssh/id_ed25519_studium, para quem não tem uma
studium chaves                          # as conhecidas: a sua e as das cópias recebidas
```

Formato, conferência, assinatura e o limite da garantia (de quem é uma chave, na primeira vez, se confere pela impressão digital, com a pessoa) em [docs/modulos/COPIA.md](docs/modulos/COPIA.md).

### Excluir um projeto

Só projetos se excluem; dentro de um projeto, referências, notas, textos e entradas do diário se retiram ou se arquivam, e as versões guardam o que mudou. Na tela inicial, `d` na linha do projeto e Enter levam o projeto inteiro, com o histórico, para a **Lixeira** (`~/Studium/Lixeira`). Ele fica lá pelo prazo da Configuração geral (30 dias, a menos que você mude; ou até esvaziar) e depois se apaga sozinho, ao abrir o Studium ou antes de um comando do shell. `L` abre a Lixeira (STU009), que mostra quando cada projeto se apaga. Lá, `r` e Enter trazem o projeto de volta, `d` e Enter o apagam de vez, `E` esvazia tudo. A origem do projeto registra a exclusão e a volta, com quem e quando.

```bash
studium projeto exclui tcc                 # diz o que seria levado, e como confirmar
studium projeto exclui tcc --confirmar     # para a Lixeira
studium lixeira                            # o que está lá, e quando cada um se apaga
studium lixeira restaura tcc               # de volta; --como outro-id, se o nome já estiver tomado
studium lixeira apaga tcc --confirmar      # de vez, sem esperar o prazo
studium lixeira esvazia --confirmar
```

Para um projeto com dados sensíveis, apagar de vez não espera o prazo. Uma cópia `.studium` gravada antes, ou uma cópia de segurança do sistema, ainda guardam o projeto.

### Papéis de cada pessoa (CRediT), opcional

A taxonomia CRediT (ANSI/NISO Z39.104-2022) tem 14 papéis que dizem o que cada pessoa fez numa pesquisa: Conceitualização, Metodologia, Investigação, Análise formal, Curadoria de dados, Software, Validação, Visualização, Recursos, Administração do projeto, Supervisão, Aquisição de financiamento e Escrita (esboço original; revisão e edição). Muitas revistas pedem, na submissão de um artigo com mais de uma pessoa, a declaração de contribuição feita com esses papéis. Num trabalho só seu, como um TCC ou uma dissertação, ela não costuma ser pedida, e nada no Studium a exige.

Na ficha do projeto (STU103), Enter em Papéis (CRediT) abre as Contribuições (STU102): cada pessoa da autoria, os papéis dela e a declaração, em português ou em inglês (`i`). Enter numa pessoa marca os papéis (STU108), e a linha de baixo diz o que cada um quer dizer. Cada papel dado ou retirado é um evento da origem, com quem e quando: viaja com a cópia, e uma correção é um evento a mais, nunca um apagamento.

```bash
studium projeto papeis --lista                                # os 14 papéis, com o que cada um quer dizer
studium projeto papel "Marina Duarte" conceitualizacao metodologia esboco -p tcc
studium projeto papel Heitor supervisao revisao -p tcc        # uma parte do nome basta, se for de uma só pessoa
studium projeto papel "Ana Lima" recursos --colaborador -p tcc  # quem colaborou sem estar na autoria
studium projeto papeis --declaracao --ingles -p tcc           # o texto para a submissão
```

### Proteção do espaço

Não há login: o espaço é de um usuário do sistema, e as permissões do sistema o protegem. A pasta é só do dono, e tudo que o Studium (e os programas que ele chama) cria nasce só do dono. Temporários ficam numa área privada e somem com o processo; um erro grave não grava a memória em disco; o Emacs e o Vim não deixam cópias (`arquivo~`) ao lado dos textos. `P` na tela inicial abre STU025, que mostra a permissão do espaço e o que sobrou de editores e de trabalhos interrompidos; `P` fecha o espaço a outros e `L` limpa o que é removível.

```bash
studium espaco verifica
studium espaco limpa --confirmar
```

O que se verificou (sanitizadores, Valgrind, fuzzing dos leitores) e o que está fora do alcance do programa: [docs/SEGURANCA.md](docs/SEGURANCA.md).

### Cópias de segurança

O histórico de versões não é uma cópia de segurança: ele está no mesmo disco. `backup cria` grava o espaço de trabalho inteiro num só arquivo, numa pasta fora dele (um disco externo, de preferência), com o SHA-256 de cada arquivo num manifesto e o do arquivo inteiro ao lado, em `.sha256`. Vão os projetos com o histórico, os modelos e a configuração; o Diarium, a Lixeira e as cópias recebidas, só quando você pede. Chaves privadas, vínculos e restos de editores nunca vão, e o backup diz o que ficou de fora e por quê.

```bash
studium backup cria /media/disco/backups                     # studium-backup-20270322-134200.tar.gz e o .sha256
studium backup cria /media/disco/backups --diario --senha    # com o Diarium, cifrado por senha (o age pergunta)
studium backup cria /media/disco/backups --para ~/.ssh/id_ed25519.pub  # cifrado para uma chave age ou SSH
studium backup verifica /media/disco/backups/studium-backup-20270322-134200.tar.gz
studium backup restaura /media/disco/backups/studium-backup-20270322-134200.tar.gz ~/Studium-restaurado
studium backup lista /media/disco/backups
studium backup poda /media/disco/backups --manter 5 --confirmar
```

Num terminal, o backup, a conferência e a restauração dizem numa linha da saída de erros quantos arquivos de quantos já passaram; a linha some antes do resultado, e num script nada aparece. Na interface, o mesmo vai para a linha de mensagem e para `=010`, onde `x` cancela: nada fica no destino. A restauração confere todos os arquivos antes de a pasta aparecer, e nunca escreve sobre uma pasta que existe; `--so Proiecta/tcc` restaura uma parte. A poda nunca remove um backup danificado nem o último íntegro. O diagnóstico (`=027`) diz quando foi o último backup. Detalhes, formato e limites em [docs/requisitos/TUTELA.md](docs/requisitos/TUTELA.md).

### Diagnóstico, integridade e operações

`studium diagnostico` (ou `=027` na interface) diz o que este Studium pode fazer aqui: a versão, o espaço, o terminal e cada programa que ele chama, com o que depende de cada um e o que fazer quando falta, e os seus perfis de formatação e de destinatário que não podem ser usados, com o arquivo e o motivo. Só lê. `--exportar <arquivo>` grava o relatório para mandar a alguém, trocando os caminhos da sua pasta por nomes.

`studium integridade verifica` confere o espaço inteiro, ou um projeto com `-p`: fontes ausentes ou alteradas, `referencias.bib` diferente dos registros, notas e cartões ilegíveis, publicações que não conferem com o manifesto, execuções órfãs, operações interrompidas. Cada achado tem um código estável, o caminho, o que afeta e o que fazer; nada é alterado. `studium integridade repara` diz o que faria, e com `--confirmar` faz só o que tem uma resposta certa, cada reparo numa versão. Em STU027, `i` confere e `r` repara.

`=010` (ou `studium tarefas lista`) mostra o que roda, o que espera uma decisão sua e o que terminou: as execuções dos experimentos, as operações interrompidas e os últimos backups, lidos do disco, iguais depois de fechar e abrir o Studium. `x` cancela uma execução; `r` conclui ou desfaz uma operação interrompida.

```bash
studium diagnostico --json
studium integridade verifica --json
studium tarefas lista
studium tarefas cancela tcc/EXP01/run03 --confirmar
```

### Teclas

| Tecla | Ação | Tecla | Ação |
|---|---|---|---|
| `F1` `?` | Ajuda da tela: teclas, campos e comandos dela; outra vez, a referência completa | `F6` `v` | Versões, onde se registra uma |
| `F2` `n` | Criar | `F7` `F8` | Página acima, abaixo |
| `F3` `q` | Voltar | `F9` `/` | Buscar no projeto |
| `F4` `e` | Editar | `:` `M-x` | Linha de comando |
| `F5` `6` | Calendário | `0` a `7` | Visão geral e módulos |

O rodapé de cada tela mostra quatro teclas: `F1`, `F3` e as duas ações principais. `F1` abre a ajuda da tela (STU091): as teclas dela agrupadas por função, o que querem dizer seus campos e colunas e só os comandos do que ela mostra, cada um com a sua explicação. Escolha um comando e tecle `Enter`: ele vai para a linha de comando da tela de onde você veio, para completar e confirmar; nada é executado antes disso. `F1` outra vez abre a referência completa (STU090), com todos os comandos; lá, `b` mostra só os que têm uma palavra. Nas tabelas, `←` e `→` explicam a coluna na linha de mensagem. `Tab` (próxima zona) e `Enter` (abrir) valem em toda tela e não ocupam o rodapé.

![Ajuda da tela da composição final](docs/telas/stu091-ajuda-tela.svg)

**Teclas próprias.** Se o seu terminal guarda uma tecla de função para si (F10, F11), dê à ação outra tecla: `studium teclas define novo ctrl+o`, `studium teclas define ajuda f12`. Vale F1 a F12, Ctrl ou Alt com uma letra; as letras sozinhas são das telas e as combinações gerais (Ctrl+C, Ctrl+G, Ctrl+N…) ficam como estão. O rodapé passa a mostrar a sua tecla. `studium teclas lista` mostra tudo; `--perfil este` guarda só para este terminal (`$TERM`); `studium teclas padrao` volta ao começo. `studium teclado testa` mostra o que o terminal envia a cada tecla.

### Bibliotheca

Abra o projeto e pressione `1`. `F2` abre o cadastro manual com fonte obrigatória; `Enter` abre a ficha, `s` abre a fonte, `e` altera a ficha, `d` e Enter retiram, `r` e Enter restauram. `h` alterna a visibilidade das retiradas.

**Importar um arquivo baixado.** `i` (ou `p`) abre a escolha de arquivo (STU118) na sua pasta de downloads (a `XDG_DOWNLOAD_DIR`, ou `~/Downloads`), com o mais recente primeiro. `Enter` entra numa pasta e `u` sobe. Sobre um arquivo, `Enter` o traz: um PDF vira referência, com título, autoria e DOI lidos do arquivo (sem título no PDF, vale o nome do arquivo, para conferir na ficha); um BibTeX, RIS ou CSL JSON traz as referências dele; qualquer outro arquivo abre a nova referência com ele como fonte. O arquivo é **movido**: sai de Downloads e fica só no projeto, com nome curto (`Fontes/0001.pdf`); o nome longo de origem fica na ficha. Na ficha, `u` traz do mesmo modo uma nova fonte, e no cadastro o campo Procurar arquivo abre a mesma tela. No shell, `--mover` faz o mesmo em `referencia nova`, `importa`, `importa-pdf` e `atualiza`. A chave de citação de uma referência importada segue a forma usual, sobrenome, ano e primeira palavra do título (`davis2007controller`).

![Importar arquivo](docs/telas/stu118-importar.svg)

No catálogo STU110, `D` importa DOI, `I` um identificador exato, `b` combina filtros. Na ficha, `D` completa campos por DOI e `p` extrai do PDF associado. Os arquivos recebidos por importação bibliográfica sem anexo ficam pendentes até a vinculação de uma fonte.

Exemplo de filtro: `autor=Lamport; tipo=article; de=1970; ate=1990`. A ficha e a linha do tempo mostram as aberturas registradas pelo Studium, separadas da data de acesso web. A consulta de DOI não exige chave de API ou assinatura; a disponibilidade do serviço e a completude dos dados podem variar.

Em 0.3.2, `I` importa por DOI, PMID, ISBN ou arXiv exatos; na ficha, `I` completa campos vazios. `L` registra estado de leitura manual, e `b` aceita `leitura=em-leitura`. `A` abre a auditoria local (STU117). Na ficha, `O` consulta Unpaywall pelo DOI já cadastrado (e-mail exigido pelo serviço) e `U` abre a localização registrada; nenhuma fonte é baixada automaticamente. `F1` abre o guia contextual. 

**Conferir e cuidar do acervo (0.17.0).** A ficha mostra cada versão da fonte com a situação dela (íntegra, alterada, ausente) e de onde veio cada campo. `referencia fontes confere` confere as fontes pelo SHA-256; `referencia recupera` traz uma versão de volta de uma cópia de segurança. `referencia curadoria` lista o que precisa de conferência; `referencia duplicatas` e `referencia funde` cuidam das duplicatas, e `referencia separa` desfaz. `referencia editorial` registra uma correção ou retratação, avisada onde a referência é citada. `referencia exporta bibtex --citadas` leva só o que os textos citam. As matrizes de literatura (`matriz nova`, `matriz inclui`, `matriz define`, `matriz exporta`) organizam a leitura por colunas que você escolhe.

```bash
studium referencia fontes confere --problemas -p tcc
studium referencia proveniencia lamport1978 -p tcc
studium referencia funde lamport1978 lamport78 --campos "título" -p tcc
studium matriz nova "Revisão CAN FD" --colunas "Tema;Método;Resultados" -p tcc
```

Consulte [o manual da Bibliotheca](docs/modulos/BIBLIOTHECA.md) para os comandos, fontes de metadados, importação e limitações, e [docs/requisitos/SCIENTIA.md](docs/requisitos/SCIENTIA.md) para o que a 0.17.0 acrescentou à Bibliotheca e ao Investigatio.

![Catálogo da Bibliotheca](docs/telas/stu110-modulo.svg)

### Linha de comando

`:` abre o lançador. Digite parte do nome de um comando, painel, documento, tarefa ou projeto, e Enter. `=160` vai direto ao painel de código STU160.

![Lançador](docs/telas/lancador.svg)

Os mesmos comandos funcionam no shell:

```bash
studium projeto novo "Protocolos de consenso" --natureza dissertacao --entrega 30/09/2027 --marcos
studium agenda nova Reunião de orientação 23/12 14h -p protocolos-de-consenso
studium agenda lista
studium agenda adia 3f2a1 +7d --motivo "Equipamento atrasou"
studium agenda nova Seminário 24/03 10h --reuniao --repete semanal --ate 31/05   # uma série
studium agenda tempo inicia 3f2a1    # sessão de trabalho; agenda tempo encerra fecha
studium nota nova "Relógios lógicos" --modelo fichamento --abrir
studium busca "sincronização"
studium busca prioridade tipo:notae etiqueta:can desde:2027-01-01   # filtros; --todos, --diario, --pagina
studium versao registra "Primeira versão enviada à orientação"
studium versao desfaz                # mostra o que voltaria; com --confirmar, desfaz a última versão
studium protocolos-de-consenso    # abre o projeto; Tab completa o nome
studium ir agenda                 # abre a interface já no painel
studium ir metodologia            # ou no item mais próximo do que você escreveu
studium ir                        # abre com o lançador pronto para digitar
studium ajuda
```

Para chamar o lançador com `Ctrl+O` em qualquer ponto do shell:

```bash
bind -x '"\C-o": studium ir'         # ~/.bashrc
bindkey -s '^o' 'studium ir\n'       # ~/.zshrc
```

Dentro do diretório de um projeto, `-p` é dispensável. Toda listagem aceita `--json`; em um pipe, a saída vem separada por tabulação. O código de saída é 0 quando o comando fez o que se pediu, 1 quando a operação falhou (ou o que se conferiu tem problemas) e 2 quando a linha não segue a gramática (comando ou opção desconhecidos, opção sem valor, argumento que falta); os erros vão para a saída de erro. `studium ajuda =112` explica uma tela; `studium ajuda planilha`, os comandos que falam de uma palavra.

A linha de comando da interface lembra o que você digitou; guarda em `.studium/historico` só os comandos feitos de identificadores, chaves e códigos, nunca um título, uma busca ou o diário. `studium comandos limpa` apaga; a configuração "Comandos guardados" o desliga.

Uma operação que grava vários arquivos (uma referência: o registro, a linha do tempo e `referencias.bib`) é feita de uma vez: o conteúdo novo é preparado ao lado, um diário em `.studium/transacoes` diz o que vai aonde, e os arquivos trocam de lugar. Se o processo cair no meio, o Studium avisa ao abrir:

```bash
studium recuperacao lista                      # o que ficou interrompido
studium recuperacao verifica <identificador>   # o que aconteceu a cada arquivo
studium recuperacao resolve <identificador>    # diz o que faria; com --confirmar, faz
```

A conclusão nunca sobrescreve um arquivo que mudou depois: o conteúdo da operação fica ao lado, num `.conflito`. O que foi feito fica registrado em `.studium/recuperacao.log`.

Completar com Tab: o bash e o fish são configurados na instalação. No zsh, acrescente ao `~/.zshrc`, depois de `compinit`:

```zsh
eval "$(studium completar zsh)"
```

### Versões

Cada projeto é um repositório Git local. **Quando há versão:** cada mudança feita pelo Studium (uma nota, um compromisso, uma referência, a ficha) registra uma, com descrição; e, quando você volta do editor aberto pelo Studium (`F4`), a edição vira uma versão, se o arquivo mudou. Entrar e sair de um projeto não cria versão. O que você altera por fora do Studium aparece como "não registrado" até que você o registre: `F6` abre as Versões (STU180), e lá `F6` de novo pede a descrição. `Enter` mostra o que mudou numa versão, e `r` recupera um arquivo; o estado atual é guardado antes, numa versão ou, quando o arquivo é grande demais ou fica fora do histórico, numa cópia privada em `.git/studium/preservados`, conferida byte a byte; sem isso, nada é restaurado. Uma versão leva só os arquivos da mudança que a fez: o que você preparou com `git add` continua preparado. Para registrar só quando quiser: `studium config define versoes manual`. `studium versao desfaz` mostra o que a última versão mudou e, com `--confirmar`, devolve esses arquivos ao que eram antes dela, numa versão nova; a desfeita continua no histórico.

**Quanto ocupa:** a tela de Versões diz o tamanho do histórico. Texto pesa pouco: as 83 versões do projeto de exemplo cabem em 62 kB. O Git guarda cada versão nova em arquivos pequenos, que no disco ocupam bem mais do que o conteúdo; o Studium os junta num pacote depois de cada versão, quando são muitos, e ao fechar o projeto, em segundo plano e sem apagar nada (configuração "Compactação"; `studium versao compacta` faz agora). As fontes da Bibliotheca (PDFs, capturas) não entram no histórico: ficam na pasta e na cópia do projeto, e a ficha de cada referência guarda o SHA-256, que prova qual arquivo era e acusa uma troca. As fontes que já estavam em versões anteriores continuam nelas: o Studium não reescreve o histórico, para não apagar as autorias e as datas registradas. Outros arquivos acima de 20 MB também ficam fora do registro automático, e o Studium avisa.

## Notae

![Catálogo de notas](docs/telas/stu120-notae.svg)

A partir de 0.4.0, o catálogo de notas pertence ao projeto. Use `N` na ficha de uma referência ou numa entrada da agenda para criar uma nota vinculada. No catálogo Notae, `F2` cria, `f` abre a ficha, `b` filtra, `H` mostra a linha do tempo, `T` a agenda vinculada e `D` o diário de hoje. A tecla `F1` abre o guia contextual de cada tela. A escrita ocorre no editor escolhido.

```bash
studium notae nova "Resultados preliminares" --id resultados --tipo tecnica --formato org --etiquetas "CAN FD, método" -p tcc
studium notae edita resultados -p tcc
studium notae tarefa resultados "Revisar medições" --data 2027-04-01 --prazo -p tcc
studium notae diario -p tcc
studium notae lista --tipo tecnica --etiqueta CAN -p tcc
```

Citações, tabelas, fórmulas e código são trechos de autoria do pesquisador, em arquivos separados. Insira a chamada `{{notae:resultados}}` numa linha isolada de um manuscrito Org. `studium notae compila Scriptorium/manuscrito.org -p tcc` gera uma nova cópia do texto em `Scriptorium/Exportacoes/`, sem executar código nem mudar o manuscrito. Use o mesmo formato na nota e no manuscrito.

Desde a 0.18.0, `notae vinculos <nota>` (e G na ficha) mostra os vínculos nos dois sentidos, com a situação de cada um; `notae relaciona` registra uma relação com tipo e motivo; `notae vinculos confere` diz as órfãs e o que se quebrou; `notae move` muda o texto de lugar sem perder link; `notae versao compara` mostra o que mudou entre versões; e os seus modelos ficam em `~/Studium/Templates/Notae`.

Leia [o guia do Notae](docs/modulos/NOTAE.md) para os 18 tipos, as opções de vínculo, as instruções de expansão e as limitações, e [o guia da Agenda](docs/modulos/AGENDA.md) para séries, dependências, cronograma, semana, tempo dedicado, linha de base, iCalendar e caminho crítico.

## Memoria

![Sessão de revisão](docs/telas/stu154-revisao.svg)

Consolidação e revisão espaçada. Tecle `5` no projeto. Cartões são títulos de `Memoria/*.org` marcados com `:cartao:`, `:questao:` ou `:exercicio:`, ou uma linha dentro de qualquer nota, experimento ou texto:

```org
#+MEMORIA: Quem define a prioridade no barramento CAN? :: O identificador; o menor vence.
```

`r` abre a sessão de hoje (STU154): Espaço mostra a resposta e a fonte, `1` não lembrado, `2` difícil, `3` bom, `4` fácil, e o intervalo até a próxima revisão segue o FSRS-6. `o` abre a nota de origem para estudar de novo. A sessão inteira vira uma versão. A visão geral e a agenda dizem, na linha de mensagem, quantos cartões há para hoje.

```bash
studium memoria novo "Qual a taxa do CAN FD?" --resposta "Até 8 Mbit/s na fase de dados" --tipo questao -p tcc
studium memoria revisa -p tcc
studium memoria lista --dificeis -p tcc
```

`memoria ajusta` aproxima os parâmetros do FSRS das suas revisões, de todos os projetos, quando há revisões bastantes e só se a previsão melhora; `memoria gera` cria cartões a partir de um fichamento da Bibliotheca, uma questão por seção (`Qual é o método de Lamport (1978)?`) e um cartão por definição.

Detalhes em [docs/modulos/MEMORIA.md](docs/modulos/MEMORIA.md).

## Praesentatio

![Composição de um pacote](docs/telas/stu172-composicao.svg)

Comunicação científica: o relatório de progresso para a orientação, a pauta de uma reunião, um relatório técnico, um portfólio. Tecle `7` no projeto. Um pacote é uma pauta Org, escrita por você, e os itens que você escolhe um a um: objetivos e hipóteses, gráficos e tabelas de experimentos executados, seções do Scriptorium, referências. Nunca uma pasta inteira.

Antes de sair do projeto, tudo passa por uma auditoria que bloqueia caminhos da sua máquina, notas privadas, especulação, anomalias não tratadas, comentários internos, fontes ausentes e figuras que executariam ou buscariam algo ao abrir. Publicar tem dois passos: a prévia, em `Praesentatio/previas/`, mostra tudo o que sairia, com as figuras já limpas de metadados; a confirmação publica exatamente essa prévia, congelada em `Praesentatio/publicados/<data>-<pacote>/`, somente leitura, com o SHA-256 de cada arquivo, em Markdown, LaTeX (relatório ou Beamer), PDF ou HTML. Uma fonte que mudou entre os dois passos pede uma prévia nova.

```bash
studium praesentatio novo "Relatório parcial de progresso" --destino orientador --data 05/04/2027 -p tcc
studium praesentatio inclui relatorio H01 -p tcc
studium praesentatio inclui relatorio exp01/desvio.svg --legenda "Desvio por intervalo" -p tcc
studium praesentatio audita relatorio -p tcc
studium praesentatio promove relatorio -p tcc       # privado → revisão
studium praesentatio prepara relatorio --formato pdf -p tcc
studium praesentatio publica relatorio --formato pdf --confirmar -p tcc
```

Para avaliação cega, `--anonimo` faz a edição sem autoria, em `envio/`, e lista o que ainda pode identificar. `praesentatio verifica` e `praesentatio compara` conferem e comparam edições; `praesentatio novo --perfil banca` (ou orientação, coautoria, relatório técnico, avaliação anônima, instituição) dá ao pacote só os tipos de item daquele destinatário; `praesentatio reuniao nova` registra uma reunião de orientação, cujos compromissos entram na agenda sem cópia, e publica a ata sem as notas privadas; `praesentatio parecer importa` traz o parecer de um revisor; `praesentatio mudancas` diz, com fatos, o que mudou desde a última publicação.

Com o estilo CSL da norma do projeto instalado (STU116) e o Pandoc, citações e referências saem por esse estilo; sem eles, na forma interna ABNT ou numérica. Modelos de pauta dão a um pacote as seções que uma instituição pede: `praesentatio modelo novo "Defesa de mestrado" --instituicao UFSC`.

Detalhes em [docs/modulos/PRAESENTATIO.md](docs/modulos/PRAESENTATIO.md).

## Scriptorium

![Composição final](docs/telas/stu143-composicao-final.svg)

Cada texto novo na interface é uma unidade Org neutra. O formato registrado em textos legados continua legível; sua função editorial, título e nível agora podem ser escolhidos em cada Compositio, sem mudar o original. `S` marca o texto como em redação, em revisão ou pronto.

A Compositio (STU143, `M` nos textos) une os textos num arquivo único de chamadas `#+INCLUDE:` e grupos editoriais, sem copiar os originais. Um texto entra na obra de três modos: criado já nela (`n` na composição, logo depois da chamada escolhida; ou `n` em STU140, que pergunta a obra), posto nela depois (`i` em STU140, onde a coluna Obra diz o lugar de cada texto, ou `i` nos disponíveis da composição), ou pelo esqueleto do tipo da obra (`scriptorium composicao esqueleto`: capa, resumo, sumário, introdução, conclusão, referências, conforme a norma). Na árvore, `>` põe a chamada dentro da de cima (o capítulo vira seção dela), `<` a tira, `u` e `b` mudam a ordem entre irmãs; a coluna Papel diz o que cada nível é naquela obra, e `h` mostra o sumário, com os títulos de dentro de cada texto. Um capítulo cujas seções são textos próprios pode ter o seu texto de introdução: ou o capítulo é um texto, e as seções ficam abaixo dele, ou um grupo, e F4 nele lhe dá esse texto. A auditoria avisa o que ainda não está pronto, o resumo fora da NBR 6028, o resumo depois do corpo e o texto depois da conclusão. Grupos não exigem arquivos; chamadas podem selecionar fragmentos por CUSTOM_ID do Org. V gera a prévia PDF privada, D abre a ficha editorial e Z as edições congeladas.

Um projeto pode ter várias obras sobre os mesmos textos: o capítulo da tese e o artigo que sai dele, cada um com a sua composição e a sua exportação. `O` na composição abre as obras do projeto (STU147); a auditoria confere cada obra pelo que ela é (num artigo, seções; num livro, capítulos). Em STU143, F define o papel, L o título da chamada, K o tipo e J a norma da obra; < e > ajustam níveis, u e b movem subárvores entre irmãos. H cria grupos sem arquivo, M move subárvores; r confirma a retirada e i restaura. O comando `scriptorium composicao sumario` ajusta sua profundidade. Em uma obra antiga, `scriptorium composicao migra` registra os valores editoriais herdados sem mudar a ficha de pesquisa.

A auditoria diz cada achado no arquivo e na linha: chave que a Bibliotheca não tem, referência retirada, figura ausente, rótulo repetido, transclusão quebrada (críticos, que param a exportação); chave antiga, nota sem estado epistêmico, versão fixada com versão mais nova, `#+PENDENTE:` que você escreveu (avisos, que se aceitam com um motivo, menos a pendência). `--rigor`, para submeter, eleva as categorias de fundamentação e integridade definidas na auditoria; avisos meramente editoriais podem continuar sem bloquear. Fontes incorporadas alteradas, ausentes ou ilegíveis e vínculos privados indevidos bloqueiam também o Org. Figuras, tabelas, equações e códigos com rótulo são numerados pela obra (`[[fig:curva]]`, `[[tab:medidas]]`), o glossário dá a primeira chamada por extenso e as seguintes pela sigla, `#+INDEX:` faz o índice remissivo, e `G` põe na obra a capa, a folha de rosto, as listas, o sumário e as referências. Uma transclusão se fixa numa versão (`{{notae:id@v0002}}`); `scriptorium compara` compara versões; comentários de revisão ficam fora do texto; `scriptorium submissao` guarda as rodadas congeladas de uma submissão; `scriptorium perfil confere abnt` (ou APA, IEEE, Vancouver, Chicago, SBC, ACM, Abakós, ou um seu) é a ficha de pré-verificação, que nunca certifica.

Cada obra tem a sua lista ordenada de autores, escolhida entre a autoria do projeto: `C` na composição abre a autoria editorial (STU148). A ordem e a retirada valem só para a obra; a origem do projeto não muda. Rodapés são os nomeados do Org (`[fn:rotulo]` e a definição em parágrafo próprio), numerados pela primeira chamada na obra; `scriptorium rodape insere` põe a chamada e a definição num arquivo salvo.

```bash
studium scriptorium composicao esqueleto -p tcc
studium scriptorium nova "Método" --obra manuscrito --depois Scriptorium/introducao.org -p tcc
studium scriptorium nova "Amostras" --obra manuscrito --depois Scriptorium/metodo.org -p tcc
studium scriptorium composicao rebaixa Scriptorium/amostras.org -p tcc
studium scriptorium composicao grupo "Parte experimental" --papel capitulo -p tcc
studium scriptorium composicao introducao grupo:parte-experimental --abrir -p tcc
studium scriptorium composicao grava -p tcc
studium scriptorium composicao papel Scriptorium/introducao.org secao -p tcc
studium scriptorium composicao norma ABNT -p tcc
studium scriptorium estado Scriptorium/introducao.org pronto -p tcc
studium scriptorium composicao intitula "Sincronização lógica em redes CAN FD" -p tcc
studium scriptorium composicao audita -p tcc
studium scriptorium composicao nova "Ressincronização em CAN FD" --tipo artigo --de manuscrito -p tcc
studium scriptorium autoria define "Joana Lima" "Marina Duarte" --obra ressincronizacao-em-can-fd -p tcc
studium scriptorium exportar-manuscrito --formato pdf --obra ressincronizacao-em-can-fd -p tcc
studium scriptorium composicao audita --rigor -p tcc
studium scriptorium perfil confere abakos -p tcc
studium scriptorium exportar-manuscrito --formato pdf --perfil abnt --rigor -p tcc
```

A edição congelada guarda o manuscrito compilado, a bibliografia citada, figuras e insumos pertinentes, manifesto e SHA-256. Consulte `scriptorium edicao lista` e `scriptorium edicao confere`. Os insumos preservados não garantem reprodução bit a bit em ambientes diferentes. O comando de exportação com `--rigor` e a edição congelada exigem isolamento do conversor ou autorização explícita para execução local.

Detalhes em [docs/modulos/SCRIPTORIUM.md](docs/modulos/SCRIPTORIUM.md). A evolução editorial está em [ROADMAP.md](ROADMAP.md).


## Editores

```bash
studium editor estado
studium editor instala todos       # ou: emacs, vim, nvim
studium editor remove todos
```

Aberto pelo Studium, o editor já vem integrado, mesmo sem instalação. Instalada, a integração funciona também quando você abre um documento por conta própria. Ela só age em arquivos de projetos e nas entradas do diário; nos demais, nada muda.

| Vim e Neovim | Emacs | Ação |
|---|---|---|
| `\si` `:StudiumIr` | `C-c s i` | Abrir documento ou tarefa pelo nome |
| `\sn` `:StudiumNota` | `C-c s n` | Novo documento |
| `\sa` `:StudiumAgenda` | `C-c s a` | Agendar em uma linha |
| | `C-c s A` | Agenda do Org para o projeto; com `C-u`, para todos |
| `\sb` `:StudiumBusca` | `C-c s b` | Buscar no projeto |
| `\sv` `:StudiumVersao` | `C-c s v` | Registrar versão |
| `\st` | `C-c s t` | Concluir ou reabrir |
| `\sd` | `C-c s d` | Escrever ou trocar uma data |
| `\sm` `:StudiumCartao` | `C-c s m` | Cartão da Memoria, com o arquivo aberto como origem |
| `\sl` `:StudiumBiblioteca` | `C-c s l` | Inserir material no cursor; numa entrada do diário, de qualquer projeto |
| `\sD` `:StudiumDiario` | `C-c s D` | Página de hoje do diário pessoal |
| `C-x C-o` | `M-TAB` | Completar citação depois de `[cite:@` |
| `\ss` | `C-c s s` | Voltar ao painel |

Ao lado de cada data em aberto aparece quanto falta: *em 3 dias*, *há 2 dias*. O tema `studium` só é aplicado quando o editor foi aberto pelo painel e você não usa outro. Detalhes: `:help studium`, `:checkhealth studium` e `M-x customize-group RET studium`.

Quem não usa o `package.el` do Emacs (Doom, straight) pode carregar a integração com:

```elisp
(add-to-list 'load-path "~/.local/share/studium/editors/emacs")
(require 'studium)
```

Esse diretório é criado na primeira vez que o Studium abre o Emacs sem a integração instalada.

## Organização dos arquivos

```text
Studium/
├── .studium/config.json
├── .studium/memoria_parametros.json   parâmetros do FSRS ajustados às suas revisões
├── Templates/                     modelos em Org, editáveis
│   └── Praesentatio/              modelos de pauta das instituições
├── Bibliotheca/referencias.bib    biblioteca compartilhada
├── Copias/                        cópias .studium gravadas e recebidas
├── Lixeira/                       projetos excluídos, inteiros, à espera do prazo para sumir de vez
├── Diarium/                       diário pessoal, fora dos projetos e sem versões
│   ├── 2027/2027-03-22.org        uma entrada por dia, e outras com título
│   └── Agenda/agenda.org          notas para uma data: a agenda pessoal
└── Proiecta/tcc/
    ├── project.json               ficha do projeto
    ├── projeto.org                documento principal
    ├── Bibliotheca/               referências, fichamentos e anexos
    ├── Notae/                     notas de estudo
    ├── Investigatio/              hipóteses, experimentos e dados
    ├── Scriptorium/               textos em redação
    │   └── Estrutura/manuscrito.org   composição final: só chamadas aos textos; outras obras ao lado
    ├── Memoria/                   cartões de revisão, em Org
    ├── Agenda/agenda.org          prazos e compromissos, no formato do Org
    ├── Praesentatio/              pautas e manifestos dos pacotes
    │   └── publicados/            publicações congeladas, somente leitura
    └── .studium/                  estado calculado (Memoria, transcrição) e origem.json, a origem do projeto
```

**Privacidade.** O Studium não usa a rede sem pedido, e os experimentos isolados não a têm. O espaço é só do dono, pelas permissões do sistema (STU025 confere). A marca `private` nos documentos é informativa: não é criptografia; o que sai do projeto pela Praesentatio passa pela auditoria, e a cópia do projeto leva tudo, por ser para outra instância. O histórico guarda tudo o que foi registrado: o que não deve ficar tem lugar no Diarium, que não tem versões. A chave SSH e a senha dela ficam com você: o Studium não lê a chave privada nem a senha, e nas cópias vai só a chave pública. Não envie o espaço de trabalho inteiro a um repositório público, e mantenha uma cópia de segurança em outro lugar (`studium backup cria`): o histórico local não a substitui. Mais em [docs/SEGURANCA.md](docs/SEGURANCA.md).

## Configuração

Tudo o que se configura está num só lugar: a **Configuração geral** (STU020), `c` na tela inicial. Ela reúne, por seções, a identidade, a assinatura, a edição, o trabalho, a aparência e o espaço de trabalho; ao lado das configurações, campos de ação fazem o que não é uma configuração (Enter cria a chave do Studium, lista as chaves conhecidas, instala as integrações dos editores, ajusta o FSRS, abre a proteção, as cópias e a Lixeira). A tela inicial mostra só o que pede atenção: o espaço aberto a outros usuários, o Git ausente e a chave que falta para assinar; o resto está na Configuração geral.

![Configuração geral](docs/telas/stu020-configuracao.svg)

No shell, a mesma tabela: `studium config mostra` lista tudo, e `studium config define <nome> <valor>` altera. `studium config verifica` confere o arquivo `.studium/config.json` sem tocá-lo (um valor que não é aceito, um arquivo truncado, um formato de uma versão mais nova), e `studium config repara` diz o que corrigiria; com `--confirmar`, corrige e guarda a configuração anterior ao lado. Enquanto a configuração não puder ser lida ou o prazo da Lixeira não for um dos aceitos, valem os padrões e a Lixeira não apaga nada.

| Nome | Valores |
|---|---|
| `autor`, `instituicao`, `departamento`, `programa` | o nome que assina documentos, versões e cópias; a instituição, o departamento e o curso preenchem os próximos projetos |
| `email` | o e-mail do Unpaywall e da chave nova; fica só neste computador |
| `chave` | `automatica` (a do Studium, ou a padrão do sistema), `nenhuma`, ou o caminho de uma chave SSH |
| `editor` | `nvim`, `vim`, `"emacs -nw"`; vazio detecta |
| `versoes` | `automatico`, `manual` |
| `compactacao` | `256`, `1024` (objetos soltos), `manual`: quando o histórico se compacta |
| `consultas` | `90`, `30`, `365` (dias): quanto vale uma consulta de DOI, ISBN, PMID ou arXiv guardada no cache |
| `acesso-aberto` | `7`, `1`, `30` (dias): quanto vale uma consulta ao Unpaywall guardada no cache |
| `historico` | `filtrado`, `desligado`: os comandos que a linha de comando guarda |
| `sessao` | `retoma`, `inicio`: ao abrir sem endereço, a tela em que se parou ou o início |
| `semana` | `segunda`, `domingo` |
| `retencao` | `90`, `85`, `95`: a chance de lembrar no dia da revisão da Memoria |
| `caderno` | `A4`, `B5`: a folha da transcrição, quando o texto não diz |
| `lixeira` | `30` (dias), `7`, `15`, `60`, `90`, `manual`: quanto tempo um projeto excluído espera antes de sumir de vez |
| `rodape` | `funcao` (F1, F2), `letras` |
| `cor` | `auto`, `24bit`, `256`, `16`, `mono` |
| `contraste` | `normal`, `alto`: texto mais claro sobre fundo preto, com os mesmos significados |
| `fundo` | `studium`, `terminal` (mantém a transparência) |
| `simbolos` | `auto`, `ascii` |
| `mouse` | `sim`, `não` |

Variáveis de ambiente: `STUDIUM_HOME` (espaço de trabalho), `STUDIUM_EDITOR`, `STUDIUM_PROJETO`, `STUDIUM_SSH` (a pasta das chaves SSH; `~/.ssh` por padrão), `STUDIUM_UNPAYWALL_EMAIL`, `NO_COLOR`, `STUDIUM_DEPURA=1` (mantém a imagem de memória de um erro grave, para depurar).

## Alcance desta versão

| Módulo | Disponível |
|---|---|
| Bibliotheca | Catálogo versionado, fontes locais e web (fora do histórico, com o SHA-256 na ficha), importação de um arquivo de Downloads que é movido para o projeto, histórico, retirada reversível, duplicatas, etiquetas, notas e ensaios vinculados; BibTeX, BibLaTeX, RIS e CSL |
| Notae | Catálogo, notas tipadas, etiquetas, vínculos, diário, tarefas e chamadas no manuscrito; notas vindas do Diarium, com o vínculo de volta |
| Investigatio | Objetivos, hipóteses, protocolos por tipo de investigação, execuções com manifesto, parâmetros e lotes, pré-registro, resultados conferidos, pacote reproduzível e diário científico |
| Scriptorium | Redação por formatos, composição final de chamadas, várias obras por projeto, biblioteca, transcrição e exportação conferida e isolada; objetos numerados, glossário e índice, elementos gerados, auditoria por linha com rigor e aceites, transclusões fixadas, comparação, comentários de revisão, submissões e perfis de formatação |
| Memoria | Revisão espaçada FSRS-6, ajustada às revisões da pessoa; cartões de fichamentos |
| Agenda | Calendário, régua, marcos propostos, tarefas, reuniões e notas em Org |
| Praesentatio | Curadoria, auditoria e publicação seletiva em Markdown, LaTeX, PDF e HTML, com CSL e modelos de pauta; prévia aprovada e publicada byte a byte, figuras limpas de metadados, edição anônima, edições conferidas e comparadas, perfis de destinatário, reuniões, pareceres e relatórios de mudanças. Sem Beamer novo (para depois da 1.0) |
| Diarium | Diário e agenda pessoais fora dos projetos, busca, materiais dos projetos, trecho levado a um projeto |
| Cópia e origem | O projeto inteiro numa cópia `.studium`, conferida por inteiro ao importar e assinada pela chave SSH de quem exporta; autoria original e criação imutáveis; chaves conhecidas |
| Contribuições | Os papéis CRediT de cada pessoa, opcionais, registrados na origem, e a declaração de contribuição em português e em inglês |
| Lixeira | Projetos excluídos, inteiros e com o histórico, que voltam ou se apagam de vez; apagamento automático depois do prazo |
| Versões | Uma por mudança feita pelo Studium e por edição aberta com F4; histórico compactado sozinho, com o tamanho à vista; documentos alterados por último |
| Configuração | Uma tela e uma tabela para tudo: identidade, assinatura, edição, trabalho, aparência e espaço |
| Proteção | Espaço só do dono, temporários privados, restos de editores, sem imagem de memória em erro grave |
| Integridade | Nada se regrava sobre o que não foi lido; operações de vários arquivos concluídas ou desfeitas depois de uma queda (`recuperacao`); restauração que guarda o estado atual; versões que levam só o que lhes cabe; registros ilegíveis isolados; configuração conferida (`config verifica`); auditoria do espaço e reparo do que tem uma resposta (`integridade`) |
| Tutela | Experimentos e código das notas isolados pelo Bubblewrap, com limites e cancelamento; cópias de segurança do espaço inteiro, verificadas e cifráveis pelo `age`; confiança nas chaves confirmada ou revogada; diagnóstico (STU027); operações em andamento (STU010); registro local sem conteúdo |
| Ordinatio | Busca com índice, filtros, páginas e escopos; identificadores escritos nos cartões e nos compromissos; sessão retomada; teclas próprias e teste do teclado; ajuda por tela e por palavra; histórico de comandos filtrado; desfazer a última versão; CSV para planilha; contraste alto |
| Scientia | Manifesto de cada execução, execução ativa, resultados conferidos e estatística de referência, parâmetros, lotes, comparação, pré-registro, ambiente, pacote reproduzível e vínculos no Investigatio; fontes conferidas, cache bibliográfico, proveniência por campo, fusão de duplicatas, situação editorial, curadoria, exportação seletiva, matriz de literatura e capturas com recursos na Bibliotheca. Sem OCR (para depois da 1.0) |
| Editio | O que sai do projeto: a composição e a auditoria da obra, a exportação conferida, a revisão e a submissão; a prévia aprovada, a limpeza e a anonimização da Praesentatio |
| Eruditio | Vínculos das notas nos dois sentidos, relações com motivo, conferência, mover sem perder link, versões comparadas, modelos da pessoa, fila de revisão epistêmica, decisões com prazo; FSRS-6 conferido, lacunas, Anki, estatística e ajuste validado; séries, dependências, cronograma, semana, tempo dedicado, linha de base, iCalendar e caminho crítico; revisões, índice, coleções e exportação do diário |

Fontes não textuais na Bibliotheca são abertas pelo aplicativo associado no sistema (xdg-open); não há leitor PDF interno.

## Desenvolvimento

```bash
cmake -S . -B build && cmake --build build -j
ctest --test-dir build --output-on-failure
cmake --preset sanitizadores && cmake --build --preset sanitizadores && ctest --preset sanitizadores  # também: padrao, clang, depuracao
bash tools/demo.sh /tmp/demo build/studium                                # projeto de demonstração
STUDIUM_AGORA=2027-03-22T13:42 build/studium --root /tmp/demo             # na data da demonstração
```

```bash
bash tools/fuzz.sh                                                        # fuzzing dos leitores (clang)
python3 -I tools/sementes.py                                              # refaz as sementes de tar do fuzzing
cmake --build build --target uninstall                                    # desfaz um cmake --install
```

- [Guia de design](docs/DESIGN.md): leitura obrigatória antes de alterar ou criar telas.
- [Arquitetura e roteiro](docs/ARCHITECTURE.md): as camadas, os módulos e as regras do código, que os testes conferem (`camadas_e_dependencias`, `codigo_enxuto_e_legivel`, `documentacao_sem_links_quebrados`).
- [A documentação, por pasta](docs/README.md): os manuais dos módulos, os requisitos de cada tema, as notas das versões e o histórico das revisões.
- [Segurança, memória e privacidade](docs/SEGURANCA.md), [cópia do projeto e origem](docs/modulos/COPIA.md), [integridade dos dados](docs/requisitos/INTEGRIDADE.md), [execução isolada, backups e diagnóstico](docs/requisitos/TUTELA.md), [identidades, índice, busca, sessão e teclas](docs/requisitos/ORDINATIO.md), [execuções registradas e acervo conferido](docs/requisitos/SCIENTIA.md), [notas, memória, agenda e diário](docs/requisitos/ERUDITIO.md) e [composição, publicação e revisão](docs/requisitos/EDITIO.md).
- `bash tools/desempenho.sh` mede a busca em 1.000 e 10.000 documentos sintéticos.

### Notae 0.4.1: rastreabilidade e rigor

Na ficha, S classifica a certeza (hipótese, em verificação, confirmado, refutado, especulação), B/E ancoram/abrem evidências, K/W preservam e consultam versões, J registra decisões e X/O preparam execução ou consulta a resultados isolados. Alt+n captura rapidamente no painel de projeto atual. I no catálogo cria índice vivo. `notae espelha`, `notae verifica` e `notae sincroniza` mantêm derivados de manuscritos rastreáveis; o original não é sobrescrito. `--rigor` exige notas confirmadas. A execução Python/R e renderização LaTeX são opcionais, exigem Bubblewrap funcional e não possuem fallback sem isolamento. Consulte o [guia Notae](docs/modulos/NOTAE.md) para exemplos e limites.

### Scriptorium

Ver [guia de redação e transcrição](docs/modulos/SCRIPTORIUM.md).

### Investigatio e publicação

Consulte [Investigatio](docs/modulos/INVESTIGATIO.md) para o ciclo experimental e a reprodução, [Scientia](docs/requisitos/SCIENTIA.md) para o manifesto, os parâmetros, os lotes e o pré-registro, e [Scriptorium](docs/modulos/SCRIPTORIUM.md) para composição, inserção de materiais e exportação. F1 abre o guia de cada painel. Em projetos existentes, os novos arquivos são criados apenas quando utilizados.
