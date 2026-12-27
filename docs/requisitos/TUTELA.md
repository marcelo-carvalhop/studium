# Tutela: execução isolada, backups, confiança e diagnóstico

A 0.15.0 cuida do que o Studium executa e do que sai dele: os programas que ele chama, o código que a pessoa pede para rodar, as cópias de segurança do espaço, a confiança nas chaves das cópias recebidas, e o que se pode conferir sem alterar nada. Este documento diz como cada parte funciona, os formatos, os limites e onde cada requisito da especificação está implementado e testado. O que protege o espaço em geral está em [SEGURANCA.md](../SEGURANCA.md); o que garante a gravação, em [INTEGRIDADE.md](INTEGRIDADE.md).

## Programas chamados

Todo programa externo passa por `process::run` (`src/base/process.cpp`):

| O que | Como |
|---|---|
| Sem shell | `posix_spawn` com a lista de argumentos; nada do projeto vira código de shell |
| Tempo-limite | 10 minutos por padrão, de parede; cada chamada pode pedir outro |
| Cancelamento | um sinalizador atômico, conferido enquanto o programa roda |
| Grupo de processos | cada programa começa o seu; no fim, por bem ou por mal, o grupo inteiro recebe `SIGTERM` e, dois segundos depois, `SIGKILL`. O que o programa começou numa sessão própria (um daemon) e o primeiro processo de um espaço de PIDs próprio (o isolamento do Bubblewrap, que ignora o `SIGTERM` de fora e pode sair do grupo depois) recebem `SIGKILL` na hora: o grupo é parado, os processos abaixo dele são procurados pelos pais, em `/proc`, e só então o grupo segue para o fim (desde a 0.19.0, `reg_tut_001_sessao_propria_encerrada`) |
| Fim sem ambiguidade | `Ending`: `exited` (com o código), `signaled` (com o sinal), `not_started`, `timed_out`, `cancelled`; e `truncated` quando a saída passou do teto |
| Terminal | um programa que pede o terminal sem ter sido chamado para isso (`SIGTTIN`) é encerrado e dito: "o programa pediu o terminal" |
| Entrada | escrita sem que um programa que fechou a entrada derrube o Studium (`SIGPIPE`) |
| Git | `process::git`, sem as variáveis `GIT_*` de quem abriu o Studium, exceto as de configuração (`GIT_CONFIG_GLOBAL`, `GIT_CONFIG_SYSTEM`, `GIT_CONFIG_NOSYSTEM`) |
| Fluxos | `process::pipeline` liga vários programas (`gzip`, `age`) num só grupo, em memória limitada, com um vigia que encerra tudo depois de dois minutos sem progresso |
| Pandoc | `--sandbox` quando a versão o tem (2.15 ou mais nova) |

Um programa que só se usa com o terminal (o editor, o `ssh-keygen` que pergunta a senha da chave, o `age` que pergunta a senha do backup) roda por `process::with_terminal`: a interface sai da tela e volta, e o que se digita não passa pelo Studium.

## Execução isolada

`core/isolamento` executa o que a pessoa pede para rodar: os experimentos do Investigatio e o código e as fórmulas da Notae.

```text
bwrap --unshare-all [--unshare-user --disable-userns] --die-with-parent --new-session --clearenv
      --ro-bind /usr /usr  (e /bin, /lib, /lib64, /etc/fonts, /etc/ssl/certs, /etc/localtime …)
      --proc /proc --dev /dev --size 512M --tmpfs /tmp
      --bind <pasta da execução> <pasta da execução>   --ro-bind <cada entrada> <cada entrada>
      --chdir <pasta da execução> --setenv PATH … --setenv HOME /tmp --setenv TMPDIR /tmp --setenv LANG C.UTF-8
      -- prlimit --cpu --as --fsize --nproc --nofile --core=0 -- <programa>
```

| Limite | Experimento | Nota |
|---|---|---|
| Tempo de parede | 2 horas | 15 segundos |
| Processador | 2 horas | 15 segundos |
| Memória por processo | 16 GB | 1 GB |
| Tamanho de um arquivo | 2 GB | 32 MB |
| Processos | 4096 | 4096 |
| Descritores | 1024 | 256 |
| Saídas, juntas | 4 GB, 20 mil arquivos | 8 MB de figuras |

`--disable-userns` entra quando o Bubblewrap instalado o aceita (0.8 ou mais novo); isso é tentado, não deduzido da versão. A falta do Bubblewrap, ou um sistema que não o deixa isolar (espaços de usuário desligados), é dita com o motivo e o que fazer, e nada roda isolado. O perfil local (`--local`) é `isolamento::run_local`: o programa roda com as permissões, os dispositivos e a rede da pessoa, na pasta da execução, com os mesmos limites.

### Uma execução do Investigatio

1. `investigatio experimento roda <id>` reserva o experimento (`<exp>/.execucao`, com o identificador da execução) e começa o trabalhador, um outro processo do Studium, que continua se a interface fechar. Com `--aguardar`, roda ali mesmo.
2. O trabalhador cria `execucoes/<id>/`, grava `estado.json` (`executando`, o perfil, o processo e o instante em que ele começou) e copia as entradas para lá, lidas sem passar por vínculo nenhum.
3. O programa roda isolado. Cancelado (`investigatio experimento cancela`, `tarefas cancela`, `x` em STU010, ou `Ctrl+C` no shell), ele e o que ele começou terminam, e a execução fica `cancelado`.
4. A pasta é medida; as saídas válidas são lidas.
5. `estado.json` passa a dizer `etapa: publicando`; o protocolo e os resultados entram no projeto numa transação. Essa etapa não se interrompe: o cancelamento espera.
6. Só então `estado.json` diz como a execução terminou (`executado`, `falhou`, `cancelado`), a reserva sai e a versão é registrada. Uma falha depois que os resultados entraram não os desfaz: a mensagem diz que entraram.

Uma reserva cujo processo sumiu, ou cujo número passou a outro processo (o instante de início não confere), é **órfã**: aparece assim em STU010 e na auditoria, e cancelá-la só a registra como interrompida.

## Cópias de segurança

```text
studium backup cria <pasta> [--diario] [--lixeira] [--copias] [--para <chave>] [--senha] [--prever]
studium backup verifica <arquivo> [--identidade <chave>]
studium backup restaura <arquivo> <pasta nova> [--identidade <chave>] [--so <caminho>] [--prever]
studium backup lista <pasta>
studium backup poda <pasta> [--manter 5] [--confirmar]
```

**Formato.** `studium-backup-<aaaammdd-hhmmss>.tar.gz`, ou `.tar.gz.age` quando cifrado. Dentro, primeiro `backup.json` (formato `studium-backup`, versão 1: a versão do Studium, quando, as escolhas, as pastas, cada arquivo com tamanho, SHA-256 e data, o que ficou de fora e por quê), depois os arquivos do espaço em `espaco/`. Ao lado, `<arquivo>.sha256`, no formato do `sha256sum`. Sem cifra, `tar -xzf` o abre em qualquer sistema; cifrado, `age -d` antes.

**O que vai.** Os projetos com o histórico, os modelos, a configuração e o que mais houver no espaço. O Diarium, a Lixeira e as cópias recebidas só com `--diario`, `--lixeira` e `--copias`.

**O que nunca vai**, e o backup diz cada um: chaves privadas (reconhecidas pelo conteúdo: PEM, OpenSSH, age, PuTTY), vínculos simbólicos, arquivos especiais, cópias de editores (`~`, `#…#`, `.swp`, `.#`), temporários do Studium, os diários das operações, o bloqueio de escrita, os registros (`*.log`), a lista dos backups e nomes fora do UTF-8 ou com caracteres de controle.

**Gravação.** Recusada com uma operação interrompida no espaço, com o destino dentro do espaço, sem espaço livre bastante ou, cifrada, sem o `age`. O arquivo é escrito como `.parcial` e só renomeado (sem nunca substituir outro) quando está inteiro; recusado ou falho, nada fica no destino. Cada arquivo é lido duas vezes: o SHA-256 do manifesto e o do que vai no arquivo têm de ser iguais, senão o arquivo mudou durante o backup e o backup falha.

**Cifra.** `--para` aceita chaves age (`age1…`), chaves públicas SSH (`ssh-ed25519 …`, `ssh-rsa …`) ou um arquivo delas, como um `.pub`. `--senha` pede ao `age` que pergunte a senha no terminal. O Studium nunca vê a senha nem a chave privada; para abrir, `--identidade` aponta a chave que o `age` lê.

**Restauração.** Numa pasta que não existe: tudo é extraído numa pasta temporária ao lado, conferido com o manifesto, e só então posto no lugar. `--so Proiecta/tcc` restaura uma parte; o arquivo inteiro é conferido mesmo assim.

**Poda.** Mantém os `N` backups íntegros mais novos da pasta (5 por padrão) e remove os outros íntegros, com o `.sha256`. Um backup danificado nunca é removido, e o último íntegro nunca sai. Sem `--confirmar`, só diz o que sairia.

**Lista dos feitos.** `~/Studium/.studium/backups.json` guarda os últimos 20 backups feitos por este Studium: arquivo, data, tamanho, SHA-256 e se cifrado. O diagnóstico diz quando foi o último (aviso depois de 30 dias, ou se ele não está mais onde foi gravado), e STU010 mostra os três mais recentes. A lista não vai em backup nenhum: ela aponta para discos deste computador.

## Confiança nas chaves

| Decisão | Quando | Em STU026 | Cópia assinada por ela |
|---|---|---|---|
| vista | a primeira cópia que confere de uma chave nova | `vista` | abre, e diz que a chave é conhecida |
| confirmada | `chave confirma <impressão> --confirmar`, ou `a` | `confirmada` | abre, e diz que a chave foi confirmada |
| revogada | `chave revoga <impressão> --confirmar`, ou `x` | `revogada` | recusada |
| pendente | outra chave para um nome conhecido, ou outro nome para uma chave conhecida | `aguarda confirmação` | abre, e diz a divergência |
| anterior | chaves conhecidas por uma versão anterior à 0.15.0 | `anterior à 0.15` | abre, como antes; confirme-a |

Cada decisão é um evento com data, guardado em `chaves.json` (formato 2). Só uma assinatura que confere faz uma chave ser vista. `d` esquece a chave (`chave esquece`): a próxima cópia dela será a de uma chave nova. A mesma cópia, importada outra vez depois de virar projeto, é recusada; `--de-novo` a importa de novo, sob outro identificador.

## Diagnóstico

`studium diagnostico` e STU027 (`=027`) listam, por grupo:

| Grupo | Itens |
|---|---|
| Programa | Studium (versão e nome), compilador |
| Espaço | permissão da pasta, espaço livre, configuração, projetos, perfis de formatação e de destinatário (o primeiro arquivo seu que não pode ser usado, e por quê), último backup |
| Pendências | operações interrompidas |
| Terminal | `TERM`, cores (`NO_COLOR`), codificação (a primeira de `LC_ALL`, `LC_CTYPE`, `LANG`) |
| Ferramentas | Git, gzip, curl, Pandoc, Poppler, LaTeX, rsvg-convert, Python 3, OpenSSH e a assinatura, age, prlimit, xdg-open, Bubblewrap, Jupyter |
| Editores | Emacs, Vim e Neovim: ausente, sem integração, integração a atualizar, em dia |

Cada item tem a situação (`ok`, `aviso`, `indisponível`, `erro`), o que foi encontrado, o que depende dele e o que fazer. O diagnóstico só lê: nenhum arquivo do espaço muda, nada é instalado, nada vai para a rede. Sai com 1 quando há um erro. `--exportar <arquivo>` grava o relatório em texto, num arquivo novo, trocando o caminho do espaço por `<espaço>` e a pasta pessoal por `~`.

## Integridade

`studium integridade verifica [-p projeto]` só lê, e sai com 1 quando há um erro. `studium integridade repara [-p projeto]` diz o que faria; com `--confirmar`, faz.

| Código | Gravidade | Reparo |
|---|---|---|
| `INT.CONFIG.ILEGIVEL` | erro | `studium config verifica` |
| `INT.CONFIG.VALOR` | aviso | `studium config repara` |
| `INT.TRANSACAO.PENDENTE` | aviso; erro, com o diário ilegível | `studium recuperacao verifica <id>` |
| `INT.PROJETO.ILEGIVEL` | erro | corrigir `project.json` ou restaurá-lo |
| `INT.ESPACO.TEMPORARIO` | informação | **automático**: temporários de processos que terminaram |
| `INT.ORIGEM.DIVERGENTE` | aviso | `studium projeto origem` |
| `INT.HISTORICO.ILEGIVEL` | erro | backup e `git fsck` |
| `INT.HISTORICO.PENDENTE` | informação | registrar uma versão |
| `INT.BIB.ILEGIVEL` | erro | corrigir o registro ou restaurá-lo |
| `INT.BIB.FONTE.AUSENTE` | aviso | restaurar a fonte de um backup |
| `INT.BIB.FONTE.ALTERADA` | erro | conferir o arquivo; restaurá-lo ou cadastrá-lo como outra versão |
| `INT.BIB.BIBTEX.DIVERGENTE` | aviso | **automático**: `referencias.bib` refeito dos registros, com as linhas escritas à mão |
| `INT.BIB.BIBTEX.ILEGIVEL` | erro | corrigir os marcadores do arquivo |
| `INT.CITACAO.SEM.REFERENCIA` | aviso | cadastrar a referência ou corrigir a chave |
| `INT.NOTAE.ILEGIVEL` | erro | corrigir o registro ou restaurá-lo |
| `INT.NOTAE.AUSENTE` | aviso | restaurar o texto de uma versão |
| `INT.MEMORIA.ARQUIVO` | aviso | corrigir o arquivo de cartões |
| `INT.AGENDA.ILEGIVEL` | erro | corrigir a agenda ou restaurá-la |
| `INT.PRAESENTATIO.MANIFESTO` | erro | corrigir o manifesto ou restaurá-lo |
| `INT.PRAESENTATIO.PUBLICACAO` | aviso; erro, com um arquivo que não confere | restaurar a publicação de uma versão |
| `INT.INVESTIGATIO.ORFA` | aviso | `investigatio experimento cancela <id> -p <projeto> --confirmar` |
| `INT.PROJETO.AUDITORIA` | erro | o que a mensagem aponta |

Os códigos não mudam entre versões; um código novo se acrescenta. Uma fonte que não confere com o SHA-256 da ficha quer dizer que o arquivo não é o que foi cadastrado, não que alguém fez algo. Um `referencias.bib` sem o bloco do Studium, num projeto que não tem nada para pôr nele, não é divergência. Cada reparo é uma versão do projeto; repetido, não encontra mais nada.

## Operações em andamento

STU010 (`=010`) e `studium tarefas lista` mostram, nesta ordem: o comando lento da interface (só na tela), as execuções em curso e as órfãs, as operações interrompidas, as cinco últimas execuções terminadas e os três últimos backups. Cada uma vem do disco: `estado.json` das execuções, os diários de `.studium/transacoes`, a lista dos backups. A situação no alto diz quantas estão em andamento e quantas esperam uma decisão.

| Identificador | Exemplo | Ação |
|---|---|---|
| comando da interface | `interface` | `x` cancela os que param sem deixar nada pela metade (backup, conferência e restauração, exportações, Exemplaria, ajuste da Memoria); o campo Andamento mostra o passo e, quando ele conta, um medidor |
| execução | `tcc/EXP01/run03` | `tarefas cancela <id> --confirmar`, `x`; o registro em `s` |
| operação interrompida | `20270321-221500-4242-1` | `recuperacao resolve <id> --confirmar`, `r`; o que faria em `s` |
| backup | `studium-backup-20270318-221500.tar.gz` | `studium backup verifica <arquivo>` |

## Saídas em JSON

As listagens novas são objetos com `formato` e `versao_formato`; os campos não mudam de nome entre versões.

| Comando | `formato` | Lista | Campos de cada item |
|---|---|---|---|
| `diagnostico --json` | `studium-diagnostico` | `itens` | `grupo`, `item`, `situacao`, `encontrado`, `afeta`, `acao` |
| `integridade verifica --json` | `studium-integridade` | `achados` | `codigo`, `gravidade`, `projeto`, `caminho`, `descricao`, `impacto`, `acao`, `reparavel` |
| `tarefas lista --json` | `studium-tarefas` | `tarefas` | `id`, `tipo` (`execucao`, `recuperacao`, `backup`), `projeto`, `operacao`, `situacao`, `inicio`, `fim`, `perfil`, `cancelavel`, `resolvivel`, `em_andamento`, `pede_decisao` |
| `backup lista --json` | `studium-backup-lista` | `backups` | `arquivo`, `criado`, `bytes`, `cifrado`, `integro`, `motivo` |

`backup cria --json` dá `arquivo`, `sha256`, `bytes`, `arquivos` e `cifrado`; `backup verifica --json`, `arquivo`, `sha256`, `arquivos`, `criado` e `studium`.

## Registro local

`~/Studium/.studium/registro.log`, 0600, uma linha por evento:

```text
2027-03-22T13:42:07-0300 erro comando.falhou modulo=notae operacao=notae_nova
2027-03-22T13:43:10-0300 aviso processo.tempo_limite modulo=processo operacao=pandoc
2027-03-22T13:44:02-0300 erro transacao.interrompida modulo=transacao operacao=20270322-134402-811-1 erro=Input/output_error
```

Só códigos, módulos, operações, contagens e o erro do sistema; os espaços de cada campo viram `_`, e nenhum campo passa de 120 bytes. Nunca é escrito através de um vínculo nem num arquivo que não seja comum; aos 256 kB, o atual passa a `registro.log.1` e outro começa. Uma falha ao registrar é descartada.

## Monitoramento das pastas

A interface acompanha a pasta do projeto aberto (ou a lista dos projetos) por `inotify`, sem o `.git` e as pastas ocultas além de `.studium`, e com o log do `HEAD`, para as versões feitas fora do Studium. Uma rajada de mudanças espera 90 ms depois da última, e nunca mais de um segundo depois da primeira. A cada atualização, as pastas novas passam a ser acompanhadas. Quando o sistema não consegue acompanhar (o limite `fs.inotify.max_user_watches`, a fila que transbordou, um sistema sem `inotify`), a linha de mensagem diz isso uma vez e pede `r`, e o registro local o anota.

## Voltar à 0.14.1

Os projetos não mudam de formato. Ao voltar:

- `chaves.json` no formato 2 é lido pela 0.14.1 como de uma versão mais nova: as chaves conhecidas aparecem como ilegíveis e o arquivo não é regravado. Ao voltar de novo à 0.15.0, tudo está lá.
- `estado.json` das execuções, `backups.json` e `registro.log` são ignorados pela 0.14.1.
- Um experimento roda, na 0.14.1, sem isolamento.

## Rastreabilidade da Tutela

| Requisito | Situação | Onde | Testes |
|---|---|---|---|
| TUT-001 Subprocessos | feito | `base/process`, `core/history`, `core/copia`, `core/bibliotheca`, `core/praesentatio` | `subprocessos_terminam_e_dizem_como`, `argumentos_chegam_literais`, `git_sem_o_ambiente_de_quem_chama`, `filtro_em_memoria_limitada` |
| TUT-002 Executor isolado comum | feito | `core/isolamento`, `core/investigatio`, `core/notae` | `tut_002_execucao_isolada`, `tut_002_notae_no_mesmo_executor` |
| TUT-003 Limites | feito; sem cota de disco durante a execução | `core/isolamento` | `tut_003_004_limites_e_execucoes_orfas` |
| TUT-004 Supervisão | feito | `core/investigatio`, `app/operacoes` | `tut_003_004_…`, `ux_009_operacoes_depois_de_reabrir`, `ux_009_execucao_real_cancelada`, `execucao_assincrona_real` |
| TUT-005 Caminhos | feito | `base/files` (`open_beneath`, `load_beneath`) | `caminhos_sob_a_pasta`, `caminhos_nao_escapam`, `remocao_nao_segue_vinculos` |
| TUT-006 Confiança nas cópias | feito | `core/assinatura`, `core/copia` | `tut_006_chave_nao_conferida_nunca_fica_conhecida`, `copia_assinada_alterada_e_recusada` |
| TUT-007 Importados e exportados | feito | `base/tar`, `core/copia` | `tar_recusa_o_que_nao_e_arquivo_nem_pasta`, `copia_alterada_e_recusada` |
| TUT-008 Backup completo | feito | `core/backup` | `tut_008_backup_completo_e_restaurado` |
| TUT-009 Backup cifrado | feito | `core/backup` (`age`) | `tut_009_backup_cifrado_com_age` |
| TUT-010 Política e retenção | feito | `core/backup` | `tut_010_backup_recusado_sem_rastro`, `tut_010_poda_dos_backups` |
| TUT-011 Diagnóstico | feito | `app/diagnostico`, STU027 | `tut_011_diagnostico_em_path_controlado`, `referencia_tutela` |
| TUT-012 Auditoria | feito | `core/integridade` | `tut_012_integridade_aponta_cada_categoria` |
| TUT-013 Reparação | feito | `core/integridade`, `core/recuperacao` | `tut_013_reparo_previsto_feito_e_repetido`, `reg_int_007_interrupcao_em_cada_fase` |
| TUT-014 Registro | feito | `base/log` | `tut_014_registro_sem_conteudo` |
| TUT-015 Monitoramento | feito | `app/watcher`, `app/app` | `tut_015_monitoramento_de_arquivos` |
| TUT-016 SHA-256 | feito | `base/sha256` | `sha256_vetores_conhecidos`, `sha256_por_partes` |
| TUT-017 JSON e bytes assinados | feito | `base/json` (`parse_strict`), `core/copia` | `json_estrito_para_o_que_se_confere`, `copia_assinada_vai_e_volta` |
| TUT-018 Extração sob limites | feito | `base/tar` | `tar_recusa_o_que_nao_e_arquivo_nem_pasta`, `tar_ida_e_volta` |
| TUT-019 Ciclo de confiança | feito | `core/assinatura`, STU026 | `tut_019_ciclo_de_confianca`, `tut_019_chaves_de_versao_anterior` |
| TUT-020 Renderização | feito | `core/praesentatio`, `core/notae` | `tut_020_publicacao_nao_executa_conteudo`, `tut_002_notae_no_mesmo_executor` |
| TUT-021 Segredos | feito | `tools/segredos.sh`, [SEGURANCA.md](../SEGURANCA.md) | `tut_021_inspecao_de_segredos` |
| UX-009 Operações | feito | `app/operacoes`, STU010 | `ux_009_operacoes_depois_de_reabrir`, `ux_009_execucao_real_cancelada`, `referencia_tutela` |

Os testes estão em `tests/test_tutela.cpp`, salvo os de `base` (`tests/test_base.cpp`), das cópias (`tests/test_copia.cpp`), da Investigatio (`tests/test_investigatio.cpp`), das transações (`tests/test_integridade.cpp`) e das telas (`tests/test_panels.cpp`).
