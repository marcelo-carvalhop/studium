# Segurança, memória e privacidade

O Studium guarda o que uma pessoa pesquisa e escreve, inclusive o que ela não mostraria a ninguém: um diário, notas privadas, hipóteses abandonadas. Este documento diz o que protege esse material, o que não fica para trás depois do trabalho, como a memória do programa foi verificada e o que está fora do alcance do programa.

## Sem login

O Studium serve a um usuário do sistema por vez. Cada pessoa tem o seu `~/Studium`, não há servidor, conta nem compartilhamento pela rede, e a cópia de um projeto só sai por um arquivo que a própria pessoa leva. Uma senha do programa protegeria menos do que o sistema já protege (quem tem a sessão da pessoa lê os arquivos com qualquer editor) e seria mais uma coisa a esquecer. Quem protege o espaço são as permissões do sistema operacional, e o Studium cuida de que elas estejam certas.

## O que protege o espaço

- A pasta do espaço é criada 0700: só o dono entra. O Diarium também.
- Tudo que o Studium cria nasce só do dono, arquivos 0600 e pastas 0700, também o que os programas que ele chama criam (Git, Pandoc, LaTeX, o editor): o processo fixa a máscara 077 ao começar. Um arquivo que já existia mantém as permissões que tinha.
- A cópia do projeto nasce 0600, e os arquivos dentro dela dizem 0600 e 0700, para que um `tar -x` feito à mão também os extraia privados.
- A origem do projeto e as publicações da Praesentatio são somente leitura do dono (0400).
- Na partida, se a pasta do espaço estiver aberta a outros usuários, a linha de mensagem avisa e aponta STU025.

STU025, **Proteção do espaço** (`P` na tela inicial, ou `=025`), mostra a permissão da pasta, quantos itens têm permissão para outros, a máscara dos arquivos novos, se um erro grave gravaria a memória em disco, e o que sobrou do trabalho. `P` tira de outros toda permissão dentro do espaço; `L` remove os restos removíveis.

```text
studium espaco verifica             permissões e restos
studium espaco protege              tira de outros toda permissão (nunca através de um vínculo)
studium espaco limpa [--confirmar]  sem --confirmar, só lista
```

## Chaves e senhas

O Studium não tem senha própria e nunca lê uma senha. A assinatura das cópias usa a chave SSH da pessoa, pelo `ssh-keygen`:

- A chave privada não sai de onde está (`~/.ssh`), não é copiada nem lida pelo Studium: quem a usa é o `ssh-keygen`.
- Se a chave tem senha, quem pergunta é o `ssh-keygen`, no terminal. Na interface, a tela sai por um instante, diz para que é a pergunta e volta; o que se digita não passa pelo Studium. Com a chave no agente (`ssh-add`), nada é perguntado. Sem terminal (um script, um teste), a exportação diz o que fazer, e nada é assinado.
- A chave que o Studium cria (`~/.ssh/id_ed25519_studium`, Ed25519) nasce 0600, como as do próprio `ssh-keygen`; a senha é opcional e escolhida pela pessoa.
- As chaves conhecidas ficam em `~/Studium/.studium/chaves.json` (0600): só chaves públicas, nomes, datas e as suas decisões sobre cada uma.
- Uma chave passa a conhecida só por uma cópia cuja assinatura confere. Ela entra como **vista**: o Studium a reconhece da próxima vez, mas confiar nela é uma decisão sua, que se registra com `chave confirma` (de preferência depois de conferir a impressão digital com a pessoa, por outro canal) e se desfaz com `chave revoga`. Uma cópia assinada por uma chave revogada é recusada; outra chave para um nome conhecido, ou outro nome para uma chave conhecida, fica **aguardando confirmação** e é dita a cada cópia.
- Assinar não cifra: uma cópia assinada se abre e se lê como uma sem assinatura. O que a assinatura dá é a autoria de quem exportou e a prova de que nada mudou depois ([COPIA.md](modulos/COPIA.md)).
- A senha de um backup cifrado é pedida pelo próprio `age`, no terminal; a chave que o abre (age ou SSH) é lida pelo `age`. O Studium não vê nenhuma das duas.

## Programas chamados

- Nenhum programa passa por um shell: cada um recebe os argumentos como estão, e o que vem de um projeto nunca vira código de shell nem opção (`process::run`, teste `argumentos_chegam_literais`).
- Todo programa tem tempo-limite e pode ser cancelado; ao terminar, por bem ou por mal, o grupo de processos dele vai junto, e nenhum filho fica (`subprocessos_terminam_e_dizem_como`), nem o que ele começou numa sessão própria, como o isolamento do Bubblewrap (`reg_tut_001_sessao_propria_encerrada`). Um programa que pede o terminal sem ter sido chamado para isso é encerrado e dito.
- O Git roda sem as variáveis `GIT_*` de quem chamou, sem ganchos, sem paginador e sem pedir senha (`git_sem_o_ambiente_de_quem_chama`).
- O Pandoc roda com `--sandbox` quando a versão instalada o tem (2.15 ou mais nova): um BibTeX, um RIS ou um estilo CSL recebidos não leem outros arquivos nem a rede. Numa versão mais antiga, o Pandoc lê como sempre leu.
- A exportação do Scriptorium (desde a 0.19.0) passa o Pandoc e o LaTeX pelo executor isolado: as pastas dos textos e da Bibliotheca e as árvores do TeX do sistema só para leitura, sem a pasta pessoal nem a rede, com a pasta de trabalho em `.studium/exportacao/` como único lugar gravável, e o LaTeX sem `--shell-escape`. Ali não se usa o `--sandbox`, que numa distribuição que guarda os modelos do Pandoc em arquivos o impede de ler os próprios modelos. Antes do conversor, um texto que peça a inclusão de outro arquivo (`#+INCLUDE`, `#+SETUPFILE`) fora de um bloco de exemplo, ou um vínculo para um arquivo fora do projeto, é recusado, isolado ou não. Sem o Bubblewrap, ou com um conversor instalado fora das pastas do sistema (na pasta pessoal, em `/opt`), o conversor roda como a pessoa, e a mensagem da exportação diz isso. Uma classe ou um pacote do LaTeX instalado só em `~/texmf` não é visto pela exportação isolada: instale-o no sistema (`/usr/local/share/texmf`).

## Execução isolada

O código que a pessoa pede para rodar (um experimento do Investigatio, o código e as fórmulas de uma nota) roda pelo mesmo executor, `isolamento::run`, dentro do Bubblewrap:

- sem rede, sem a pasta pessoal, sem o agente SSH, sem os outros projetos e sem nenhuma variável do ambiente além de `PATH`, `HOME=/tmp`, `LANG` e `TMPDIR`;
- o sistema (`/usr`, as bibliotecas, alguns arquivos de `/etc`) somente para leitura, as entradas do experimento também; só a pasta da execução se escreve, e `/tmp` é uma área em memória de 512 MB que some com a execução;
- limites de tempo de parede (2 horas para um experimento, 15 segundos para uma nota), processador, memória por processo, tamanho de arquivo, processos e descritores, aplicados pelo `prlimit` ao programa e a tudo o que ele começa; com o Bubblewrap 0.8 ou mais novo, o código também não cria espaços de usuário próprios;
- no fim, a pasta da execução é medida: mais de 4 GB ou 20 mil arquivos, um vínculo ou um arquivo especial fazem a execução falhar sem publicar nada.

Sem o Bubblewrap, ou num sistema que não o deixa isolar, nada roda isolado e nada roda sem isolamento em silêncio. O **perfil local** (`--local`) roda o código com as permissões, os dispositivos e a rede da pessoa, na pasta da execução, com os mesmos limites de tempo e recursos; é pedido a cada vez, e num projeto recebido de outra pessoa pede também `--confirmar`. Testes: `tut_002_execucao_isolada`, `tut_002_notae_no_mesmo_executor`, `tut_003_004_limites_e_execucoes_orfas`, `ux_009_execucao_real_cancelada`.

O que o isolamento não cobre:

- O que fica no sistema é legível de dentro: o código vê os programas e as bibliotecas instalados, e os poucos arquivos de `/etc` montados (fontes, certificados, fuso horário).
- O espaço em disco não tem cota durante a execução: um programa pode escrever muito antes de terminar, até o limite de tamanho de cada arquivo, e só no fim as saídas são medidas. Num disco quase cheio, rode experimentos de terceiros numa partição à parte.
- Sem o `prlimit` (pacote `util-linux`), só o tempo de parede é limitado; o diagnóstico (STU027) diz se ele está presente.
- O Bubblewrap depende dos espaços de nomes do núcleo; uma falha do próprio núcleo está fora do alcance do Studium.

## Cópias de segurança

- `backup cria` grava o espaço inteiro num arquivo 0600, fora dele, com o SHA-256 de cada arquivo no manifesto e o do arquivo inteiro num `.sha256` ao lado (`tut_008_backup_completo_e_restaurado`).
- Nunca vão: chaves privadas (reconhecidas pelo conteúdo, qualquer que seja o nome), vínculos, arquivos especiais, temporários, restos de editores, os diários das operações e os registros do programa. O Diarium, a Lixeira e as cópias recebidas só vão quando pedidos.
- Cifrado pelo `age` (`--para` uma chave age ou SSH, ou `--senha`), o backup só se abre com aquela chave ou senha (`tut_009_backup_cifrado_com_age`). Sem cifra, quem tiver o arquivo lê tudo o que ele leva.
- A restauração confere cada arquivo antes de a pasta nova aparecer, e nunca escreve sobre uma pasta que existe; um backup danificado, com um byte trocado, é recusado (`tut_010_backup_recusado_sem_rastro`). A poda nunca remove um backup danificado nem o último íntegro (`tut_010_poda_dos_backups`).
- O `.sha256` acusa um dano acidental, não uma substituição feita de propósito: quem troca o backup pode trocar o `.sha256` junto. Um backup não é assinado.

## Diagnóstico, auditoria e registro

- O diagnóstico (`studium diagnostico`, STU027) só lê: pergunta a versão de cada programa e confere o espaço, sem instalar, criar, alterar ou enviar nada (`tut_011_diagnostico_em_path_controlado`, que confere cada arquivo do espaço antes e depois). O relatório exportado troca a pasta pessoal e o espaço por nomes.
- A auditoria (`studium integridade verifica`) também só lê (`tut_012_integridade_aponta_cada_categoria`); o reparo faz só o que tem uma resposta, e repetido não faz mais nada (`tut_013_reparo_previsto_feito_e_repetido`).
- O registro local, `.studium/registro.log`, guarda as falhas com data, nível, código, módulo, operação e erro do sistema: nunca um texto, um título, um caminho de conteúdo, uma chave ou uma senha. É 0600, nunca é escrito através de um vínculo, e se troca aos 256 kB, ficando o anterior como `.1`. Uma falha ao registrar não muda nada (`tut_014_registro_sem_conteudo`).

## O que não fica para trás

Um resto do trabalho guarda o texto inteiro de onde veio, e continua lá quando o documento sai: é o lixo que enfraquece a privacidade de um diário.

| Resto | O que o Studium faz |
|---|---|
| Arquivos temporários (exportação, compilação, execução de experimentos, importação de cópias) | Nascem numa área privada, `$XDG_RUNTIME_DIR/studium` (memória do usuário, esvaziada ao sair da sessão) ou `~/.cache/studium`, 0700, e somem com o processo, também numa exceção. Os de um processo que terminou mal levam o número dele no nome e são varridos na partida seguinte |
| Gravação pela metade | Toda gravação escreve um temporário ao lado, sincroniza com o disco e o renomeia; o arquivo é o antigo ou o novo, nunca meio. O temporário de uma queda de energia é um resto removível |
| Operação interrompida (`.studium/transacoes`, `.studium-tx-*`) | O conteúdo preparado de uma operação de vários arquivos espera ao lado de cada arquivo, com o nome `.studium-tx-`, e o diário diz o que vai aonde. Não é varrido por idade nem pelo número do processo: só `recuperacao resolve` o usa ou o descarta, e nunca enquanto o processo que o fez está vivo |
| Versão do Studium em conflito (`nome.conflito-<data>-<hora>`) | Quando um arquivo muda por fora no instante em que o Studium o altera, a versão do Studium fica ao lado com esse nome, para a pessoa comparar; nada a apaga sozinho |
| Estado anterior a uma restauração (`.git/studium/preservados`) | A cópia do arquivo que uma restauração substituiu, quando ele não cabia numa versão: dentro da pasta do Git do projeto, só do dono, fora da cópia `.studium`. Fica até a pessoa apagá-la |
| Cópia de segurança do editor (`arquivo~`) | O Emacs (`backup-inhibited`) e o Vim (`nobackup` ao gravar) não a fazem nos documentos do Studium; o histórico do projeto já guarda as versões. `studium-keep-backups` e `g:studium_manter_copias` devolvem o comportamento do editor |
| Desfazer persistente do editor | Fica fora do espaço (`undodir`, `undo-tree`): desligado nos documentos do Studium, pelos mesmos ajustes |
| Gravação automática do Emacs (`#arquivo#`) | O Emacs a apaga ao gravar. Uma mais antiga que o arquivo, ou de um arquivo que saiu, é removível; uma mais nova guarda alterações não gravadas e fica (`M-x recover-this-file`) |
| Troca do Vim (`.arquivo.swp`) e trava do Emacs (`.#arquivo`) | Ficam: só o editor sabe se ainda servem. STU025 as lista |
| Um documento retirado | Leva consigo a cópia do editor e a gravação automática que estivessem ao lado |
| Imagem da memória num erro grave (*core dump*) | Desligada: o limite é 0 para o processo. `STUDIUM_DEPURA=1` mantém o limite do sistema, para depurar |
| Índice da busca (`$XDG_CACHE_HOME/studium/indice/`) | Guarda as palavras dos documentos dos projetos, sem acento, para escolher onde procurar: 0600 em pastas 0700, um arquivo por projeto, sem o caminho do espaço no nome. Nunca indexa `.studium`, vínculos, temporários, as cópias do Studium nem `Diarium/Retiradas`; o Diarium tem índice à parte, usado só com `--diario`. Apagar a pasta não perde nada: o índice se refaz |
| Sessão (`$XDG_STATE_HOME/studium/sessao.json`) | Só o projeto, o código da tela e o identificador da linha em que se parou, nunca um texto; 0600 |
| Histórico de comandos (`.studium/historico`) | Só os comandos feitos de nomes que o Studium deu (identificadores, chaves, códigos); nunca um título, uma pergunta, uma busca, o Diarium ou a configuração. `comandos limpa` apaga; a configuração "Comandos guardados" o desliga |
| Consultas bibliográficas (`$XDG_CACHE_HOME/studium/bibliografia/`) | Só o tipo, o identificador normalizado (DOI, PMID, ISBN, arXiv), o provedor, a data e os metadados encontrados; nunca o e-mail do Unpaywall, um token ou um texto do projeto. 0600; `referencia cache limpa` apaga sem mudar o acervo |
| Somas das fontes (`$XDG_CACHE_HOME/studium/fontes/`) | O SHA-256 já calculado de cada fonte, pela identidade do arquivo, para não ler de novo; nunca toma o lugar do SHA-256 da ficha. 0600, descartável |
| Manifesto de execução (`execucoes/runNN/manifesto.json`) | Caminhos relativos ao experimento, o interpretador com `~` no lugar da pasta pessoal, versões e somas; nunca as variáveis de ambiente nem tokens |
| Pacote reproduzível (`Investigatio/Pacotes/`) | Só o que a lista mostrou: nunca o registro da saída do programa, nem os arquivos de `#+DADOS_RESTRITOS`; `--sem-dados` deixa só o código |
| Captura web | A página como veio e uma cópia que aponta só para os recursos trazidos, sob `Content-Security-Policy: default-src 'none'`: abrir a cópia não busca nada na rede. Scripts não são trazidos |

## O que sai do projeto

Desde a 0.19.0, o que a Praesentatio publica é a prévia que a pessoa viu, byte a byte: a publicação confere o SHA-256 de cada arquivo da prévia, das fontes e do que o pacote daria agora, e recusa se algo mudou. Detalhes em [PRAESENTATIO.md](modulos/PRAESENTATIO.md) e [EDITIO.md](requisitos/EDITIO.md).

- **Metadados das figuras.** PNG, JPEG, GIF e SVG passam por uma limpeza numa cópia (`core/limpeza`): saem EXIF (com o GPS), XMP, IPTC, comentários, os blocos de texto do PNG, a data, os atributos e os metadados de editores do SVG e o que vem depois do fim da imagem; ficam o perfil de cor, a orientação e o que desenha. O original não muda; o manifesto diz o que saiu de cada uma, com as duas impressões digitais. Um formato que a limpeza não lê (PDF, TIFF, WebP) não passa por limpo: espera `--aceitar-sem-limpeza`, que fica escrito no manifesto. Um SVG com script, `foreignObject`, entidades, `javascript:`, atributos de evento ou buscas externas (`href`, `src`, `url()`, `@import` para fora) bloqueia: abrir a figura executaria ou buscaria algo.
- **Edição anônima.** Sem autoria no documento nem nos metadados do PDF (sem data, sem identificador do arquivo), as figuras renomeadas e a lista do que no texto ainda pode identificar quem escreveu (nomes, sobrenomes, instituição, orientação, e-mail, ORCID, agradecimentos, autocitações), também nos bytes de arquivos que a limpeza não lê. É uma lista para conferir, não uma garantia: o texto e o assunto ainda podem dizer quem escreveu.
- **Comentários e notas internas** de uma revisão ficam fora do texto (`Scriptorium/Revisao/comentarios.json`) e nunca saem numa exportação; a nota interna de um comentário não sai nem nas respostas exportadas. A ata de uma reunião não leva as notas `:privado:`.
- **Nada é enviado.** Uma submissão é registrada e congelada; quem envia é a pessoa, pelo meio que o periódico pede.

## Memória

- Nenhum `new` nem `delete` à mão. Cada recurso do sistema tem um dono que o libera também numa exceção: a pasta temporária (`files::Temporary`), o processo filho, o grupo dele e os seus descritores (`process::run`, `process::pipeline`), a pasta lida por descritor.
- Tudo que vem de fora tem teto. A leitura de um arquivo de texto, `files::kMaxText`; o JSON, 64 níveis de profundidade; a cópia, número de arquivos, tamanho de cada um, do total, de cada nome e profundidade de pastas, e o total descomprimido limitado pelo que o manifesto declara; o que um programa chamado escreve, 256 MiB (o Git, 64 MiB; uma comparação de versões, 32 MiB), e os erros dele, 1 MiB; uma colagem no terminal, 1 MiB; uma sequência de escape, 64 bytes. O que passa do teto é lido e descartado, para que o programa não fique preso.
- A compressão da cópia passa pelo `gzip` em fluxo: um projeto de vários gigabytes sai e entra sem que o Studium o tenha inteiro na memória.
- Nenhum padrão recorre sobre o texto da pessoa: os de Org, Markdown e LaTeX são lidos à mão, em tempo linear, sem `std::regex`.

### Como se verifica

| Verificação | O que pega |
|---|---|
| Os testes sob AddressSanitizer e UndefinedBehaviorSanitizer, com `_GLIBCXX_ASSERTIONS` | Leitura e escrita fora dos limites, uso depois de liberar, vazamentos (LeakSanitizer), estouro de inteiro com sinal, deslocamentos inválidos, índices fora dos contêineres |
| Valgrind (memcheck) sobre os comandos do shell: criar, registrar versões, exportar, conferir e importar uma cópia, compor, buscar no diário | Vazamentos e leituras de memória não inicializada no executável de verdade, sem instrumentação |
| Fuzzing com libFuzzer: `bash tools/fuzz.sh` | Os leitores do que vem de fora recebem bytes quaisquer: JSON, a cópia (tar), o manifesto e a origem, Org (cabeçalhos, formatos, agenda, citações, trechos do diário), BibTeX e CSV, datas e filtros, as funções de texto, as sequências do terminal. Além de não travar, cada alvo confere propriedades: o que se grava lê-se igual, o reader de tar entrega exatamente o tamanho declarado, um texto mostrado não leva escapes do terminal; desde a 0.18.0, o iCalendar, os arquivos de fuso (TZif) e a regra POSIX de fuso (`fuzz_agenda`, que achou e levou a corrigir quatro defeitos antes da versão sair); desde a 0.19.0, a limpeza das figuras e a procura dos identificadores (`fuzz_limpeza`: PNG, JPEG, GIF e SVG quaisquer; a cópia limpa nunca cresce, um PNG, JPEG ou GIF limpo de novo não muda, e o que não se lê sai como veio, sem nada dito retirado) |
| Teclas ao acaso em todos os painéis, sob os sanitizadores | Estados que só uma sequência rara de teclas alcança |

```text
bash tools/fuzz.sh                 todos os alvos, 60 s cada (clang e libclang-rt)
bash tools/fuzz.sh tar 600         um alvo, dez minutos; achados em build/fuzz/achados/tar
```

As medidas de desempenho de cada versão estão no [guia de design](DESIGN.md), seção 10; o que mudou em cada uma, no [CHANGELOG](../CHANGELOG.md).

## O que a gravação garante

O detalhe, com os contratos de cada função e os testes que os conferem, está em [INTEGRIDADE.md](requisitos/INTEGRIDADE.md).

- Um arquivo que não pôde ser lido inteiro (acima do limite, sem permissão, um link, um erro do disco) não é regravado: a operação para e diz qual arquivo e por quê. Uma falha de leitura nunca é tomada por um arquivo vazio.
- Uma gravação que falha antes da troca deixa o arquivo como estava e nenhum temporário; depois da troca, se o sistema não confirmar que a pasta chegou ao disco, o Studium diz isso ao terminar o comando.
- Uma restauração guarda antes o estado atual, numa versão ou numa cópia privada conferida byte a byte; sem isso, não restaura. Uma versão leva só os arquivos da mudança: o índice do Git da pessoa não é tocado, e o histórico não avança por cima de uma versão feita no meio por outro programa.
- Um arquivo de Downloads levado com `--mover` só sai de lá se ainda for o mesmo que foi lido: identidade, tamanho, data e bytes.
- Uma configuração ilegível, de uma versão mais nova ou com o prazo da Lixeira inválido não vira configuração vazia: valem os padrões, o Studium avisa, e a Lixeira não apaga nada até a correção (`studium config verifica`, `config repara`).

## O que está fora do alcance do programa

- **O histórico guarda tudo o que foi registrado.** Retirar ou apagar uma nota de um projeto não a tira das versões anteriores, nem da cópia do projeto, que leva o histórico. Para que algo nunca tenha existido no projeto, ele não pode ter sido registrado; o Diarium, que não tem histórico, é o lugar do que não deve ficar.
- **O próprio usuário e o administrador.** Um programa que rode como a pessoa lê o que ela lê, e pode alterar o que ela altera, inclusive no instante em que o Studium troca um arquivo; o administrador do sistema lê tudo. As conferências da gravação protegem contra falhas e descuidos, não contra quem quer enganar o programa com o mesmo usuário. O Studium não cifra os arquivos do espaço (só um backup, se pedido): para um computador que pode ser perdido, a cifra do disco do sistema (LUKS, FileVault) é a proteção certa.
- **Um experimento no perfil local** roda com tudo o que a pessoa tem: a pasta pessoal, a rede, as chaves no agente SSH. É para o código que a própria pessoa escreveu e conhece.
- **Cópias de segurança do sistema** guardam o espaço como ele estava, também o que depois foi apagado.
- **As fontes da Bibliotheca não estão no histórico.** Desde a 0.13.0, os PDFs e as capturas ficam só na pasta da referência e na cópia do projeto; a ficha, que está no histórico, guarda o SHA-256 de cada uma. Uma fonte apagada à mão não volta pelas versões (só por uma cópia `.studium` ou pela cópia de segurança do sistema), e a auditoria da Bibliotheca acusa a falta ou a troca. As que um projeto antigo registrou continuam nas versões anteriores.
- **Um arquivo importado com a tela de escolha (STU118) é movido:** sai da pasta de downloads depois que a referência e a versão estão gravadas; se algo falhar antes, ele fica onde estava. O Studium não segue vínculos simbólicos nessa tela, e um vínculo não se importa.
- **Um projeto excluído** fica na Lixeira (`~/Studium/Lixeira`, só do dono) pelo prazo da Configuração geral, inteiro e com o histórico. Para dados sensíveis, `lixeira apaga <projeto> --confirmar` não espera o prazo. Apagar tira os arquivos do sistema de arquivos; não sobrescreve o disco, e um SSD ou um sistema com diário pode guardar blocos antigos: para isso, a cifra do disco é a proteção certa. As cópias `.studium` já gravadas e as cópias de segurança seguem existindo.
- **O que sai por outras portas:** a área de transferência, o histórico do terminal, uma cópia `.studium` mandada a alguém, um PDF exportado. A cópia é do dono ao nascer; para onde ela vai depois é decisão de quem a leva.
- **A autoria numa cópia sem assinatura** é evidência de alteração, não impossibilidade: quem reescrever o histórico inteiro de forma coerente engana a conferência. Assinada, a cópia não sai em nome de outra pessoa sem a chave dela; e de quem é uma chave, na primeira vez, se confere pela impressão digital, com a pessoa ([COPIA.md](modulos/COPIA.md)).
- **A chave privada de alguém** assina por esse alguém. Ela é protegida pelas permissões do sistema e, se a pessoa quiser, por uma senha.

## Inspeção do que se distribui

Antes de uma versão ir para o repositório, `bash tools/segredos.sh` procura nos arquivos do repositório, e dentro das cópias de teste, chaves privadas (SSH, PEM, age), tokens (GitHub, GitLab, AWS, Slack, Google), senhas em configuração e caminhos pessoais (`/home/<nome>`, `/Users/<nome>`). O resultado diz o arquivo, a linha e o tipo, nunca o valor. Os exemplos fictícios que os testes usam de propósito (os caminhos que a auditoria da Praesentatio deve achar, o cabeçalho de chave plantado no teste do backup) estão listados em `tools/segredos.permitidos`, com o motivo. Achado um segredo real, a publicação para e a chave se revoga; o histórico não é reescrito por conta própria (`tut_021_inspecao_de_segredos`).

## Garantias e onde se conferem

| Garantia | Onde está | Teste |
|---|---|---|
| Espaço 0700, tudo novo 0600 e 0700 | `files`, `process::restrict_self`, `core/espaco` | `espaco_privado`, `protecao_e_restos_do_espaco` |
| Temporários privados, varridos na partida seguinte | `files::Temporary`, `files::sweep` | `area_temporaria_privada` |
| Caminhos fora do projeto e vínculos recusados | `files::safe`, `files::load_beneath`, `remove_tree` | `caminhos_nao_escapam`, `caminhos_sob_a_pasta`, `remocao_nao_segue_vinculos`, `links_e_caminhos_recusados` |
| Programas sem shell, com tempo-limite e grupo encerrado | `process::run`, `process::pipeline` | `argumentos_chegam_literais`, `subprocessos_terminam_e_dizem_como` |
| Git sem o ambiente de quem chama | `process::git` | `git_sem_o_ambiente_de_quem_chama` |
| Código isolado, sem fallback silencioso | `core/isolamento` | `tut_002_execucao_isolada`, `tut_002_notae_no_mesmo_executor` |
| Limites e execuções órfãs | `core/isolamento`, `core/investigatio` | `tut_003_004_limites_e_execucoes_orfas`, `ux_009_operacoes_depois_de_reabrir` |
| Cópia conferida por inteiro, assinatura que não confere recusada | `core/copia`, `core/assinatura`, `base/tar` | `copia_alterada_e_recusada`, `copia_assinada_alterada_e_recusada`, `tar_recusa_o_que_nao_e_arquivo_nem_pasta` |
| Chave conhecida só por assinatura que confere; revogada recusa | `core/assinatura`, `core/copia` | `tut_006_chave_nao_conferida_nunca_fica_conhecida`, `tut_019_ciclo_de_confianca` |
| JSON conferido sem chave repetida nem texto fora do UTF-8 | `Json::parse_strict` | `json_estrito_para_o_que_se_confere` |
| SHA-256 correto | `base/sha256` | `sha256_vetores_conhecidos`, `sha256_por_partes` |
| Backup íntegro, cifrável, restaurado só numa pasta nova | `core/backup` | `tut_008_…`, `tut_009_…`, `tut_010_…` |
| Diagnóstico e auditoria só leem | `app/diagnostico`, `core/integridade` | `tut_011_…`, `tut_012_…` |
| Registro sem conteúdo | `base/log` | `tut_014_registro_sem_conteudo` |
| Publicação que não executa conteúdo | `core/praesentatio` | `tut_020_publicacao_nao_executa_conteudo` |
| Sem imagem de memória num erro grave; máscara 077 | `process::restrict_self` | `sem_imagem_de_memoria_e_mascara_077` |
| Origem só por acréscimo, conferida pelo histórico | `core/origem` | `origem_alterada_a_mao_e_apontada`, `reg_int_011_origem_trocada_durante_a_importacao` |
| Configuração duvidosa não apaga nada | `core/settings`, `core/lixeira` | `reg_int_016_configuracao_invalida_falha_fechada` |
| Sequência de terminal de um arquivo não chega ao terminal | `text::printable` | `ord_009_texto_na_tela` |
| Fonte alterada nunca tem o SHA-256 atualizado | `core/bibliotheca_fontes` | `bib_006_fontes_conferidas` |
| Nenhuma consulta à rede sem pedido | `core/bibliotheca_cache` | `bib_010_cache_e_erros` |
| Resultado impossível não é publicado | `core/resultados`, `core/investigatio` | `inv_004_009_manifesto_e_execucao_ativa`, `inv_008_resultados_validados` |
| A pergunta ao interpretador roda isolada | `core/investigatio_protocolo` | `inv_005_ambiente_conferido` |
| Índice, sessão e histórico sem texto indevido, 0600 | `core/indice`, `app/sessao`, `app/launcher` | `ord_005_indice_descartavel`, `ord_007_sessao_retomada`, `ux_003_historico_de_comandos` |
| Compactação do histórico nunca apaga | `core/history` | `ord_011_manutencao_do_historico` |
| CSV para planilha não executa fórmula | `base/csv` | `ord_012_csv_de_ida_e_volta`, `ord_012_catalogo_em_csv` |
| Modelos de nota não executam nada; um vínculo simbólico é dito, não seguido | `core/notae_conhecimento` | `not_005_modelos_da_pessoa` |
| Mover uma nota não perde link: tudo numa transação | `core/notae_conhecimento`, `base/transaction` | `not_001_vinculos_nos_dois_sentidos_e_mover` |
| Importar `.ics` mostra antes, não duplica e diz o que fica de fora; só arquivos locais | `core/agenda_ical` | `age_007_icalendar_ida_e_volta` |
| Exportar `.ics` não leva as notas do dia nem as observações sem `--notas` | `core/agenda_ical` | `age_007_icalendar_ida_e_volta` |
| Um fuso é lido só pelo nome simples, dentro de `/usr/share/zoneinfo` | `base/fuso` | `age_007_icalendar_ida_e_volta` |
| O replanejamento pelo caminho crítico só grava com motivo, numa transação | `core/planejamento` | `age_008_caminho_critico_e_replanejamento` |
| O tempo dedicado só conta o que a pessoa registrou; nada é medido do sistema | `core/planejamento` | `age_004_sessoes_de_trabalho` |
| Publica-se a prévia aprovada, byte a byte; uma fonte mudada pede prévia nova | `core/praesentatio_comandos` | `pre_004_previa_aprovada_e_publicacao_identica`, `reg_pre_004_nota_privada_transcluida`, `pre_005_edicoes_congeladas_e_comparadas` |
| Figuras sem metadados, numa cópia; conteúdo ativo bloqueia; formato não lido espera decisão | `core/limpeza`, `core/praesentatio` | `pre_003_jpeg_sem_exif_gps`, `pre_003_png_e_gif`, `pre_003_svg_metadados_e_conteudo_ativo`, `pre_003_ativos_limpos_e_decisao` |
| Edição anônima sem autoria, com a lista do que identifica | `core/anonimato`, `core/praesentatio` | `pre_002_possiveis_identificadores`, `pre_002_edicao_anonima` |
| Exportação isolada, sem inclusões nem vínculos para fora; uma falha não troca a anterior | `core/manuscript`, `core/isolamento` | `scr_010_exportacao_robusta` |
| Comentários e notas internas nunca saem | `core/revisao` | `scr_007_comparacao_e_comentarios`, `pre_007_pareceres_de_terceiros` |
| A ata não leva o privado | `core/praesentatio_reunioes` | `pre_006_reunioes_de_orientacao` |
