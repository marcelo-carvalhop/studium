# Integridade dos dados

O que o Studium garante ao ler, gravar, registrar versões e recuperar operações interrompidas, a partir da 0.14.0 e da 0.14.1 (Integritas), com os limites de cada garantia e os testes que a conferem. A interface e o uso estão no [README](../../README.md); as regras do código, em [ARCHITECTURE.md](../ARCHITECTURE.md); o modelo de ameaça, em [SEGURANCA.md](../SEGURANCA.md).

## Leitura

`files::load(caminho, limite)` devolve um `Loaded`: os bytes e um estado. Só um arquivo vazio é um sucesso sem bytes.

| Estado | Quando | Motivo dito (`reason()`) |
|---|---|---|
| `ok` | lido inteiro; o tamanho e a data não mudaram durante a leitura | — |
| `missing` | não existe (`ENOENT`, `ENOTDIR`) | "não existe" |
| `denied` | `EACCES`, `EPERM` | "sem permissão de leitura" |
| `not_regular` | pasta, fila, dispositivo ou link simbólico (nunca seguido) | "não é um arquivo comum", "é um link simbólico" |
| `too_large` | acima do limite (2 MB por padrão; cada módulo diz o seu) | "tem 2,1 MB; o limite é 2,0 MB" |
| `incomplete` | menos ou mais bytes que o `fstat` prometeu, ou o arquivo mudou durante a leitura | "mudou durante a leitura" |
| `failed` | outro erro do sistema (`EIO`…) | "erro de leitura: …" |

- `files::load_for_change` é a leitura de quem vai alterar: devolve `ok` ou `missing`, e lança, para qualquer outro estado, "Não foi possível ler X (motivo). Nada foi alterado."
- `files::read` continua, só para mostrar: devolve "" em qualquer falha. Uma falha de leitura (exceto `missing` e `incomplete`) fica registrada pela identidade do arquivo (dispositivo e inode, com tamanho e data); enquanto o arquivo não mudar, `write_atomic` recusa regravá-lo: "Nada foi gravado em X: o arquivo não pôde ser lido (motivo), e gravar por cima perderia o que ele tem." É a proteção geral dos caminhos que ainda não usam `load_for_change`.
- Toda leitura abre com `O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC`: um link não é seguido e uma fila não trava a interface.

## Gravação

| Função | Garante | Não garante |
|---|---|---|
| `write_atomic` | Temporário exclusivo na mesma pasta; escrita inteira (repete em `EINTR` e escrita parcial; escrita sem progresso é disco cheio); `fchmod`; `fsync` do arquivo; `close`; `rename`; `fsync` da pasta. Qualquer falha antes do `rename` lança e deixa o arquivo antigo e nenhum temporário. Permissões de um arquivo que já existia são mantidas; um novo nasce 0600 | Que a pasta chegou ao disco quando o sistema não confirma: o arquivo novo está no lugar, o caminho vai para `take_unconfirmed()`, e o comando diz "O sistema não confirmou a gravação de X no disco" em vez de lançar depois da troca |
| `replace(caminho, conteúdo, antes)` | O mesmo, e mais: logo antes do `rename`, sob o bloqueio de escrita, confere que o arquivo ainda é o que `antes` leu (identidade, tamanho, data; se só a data mudou, os bytes). Se mudou, nada é substituído: o conteúdo novo vai para `nome.conflito-<data>-<hora><extensão>`, ao lado, sem substituir cópias concorrentes, e a exceção `files::Conflict` diz onde | Proteção contra um programa que grave o arquivo exatamente entre a conferência e o `rename` (microssegundos): o editor da pessoa não participa do bloqueio. Em sistemas sem RENAME_NOREPLACE, a cópia de conflito usa criação exclusiva; a visibilidade integral após queda não é atômica (ADR-002). |
| `write_new` | O arquivo aparece inteiro ou não aparece quando publicado por `link()`: escrito ao lado e sincronizado, sem substituir o que existe. Sem `link()`, criação exclusiva, com remoção do que ela mesma criou numa falha detectada | Atomicidade perante leitores ou queda abrupta no fallback de criação exclusiva |
| `write_replacing` | `write_atomic` sem a proteção geral, para quem guardou antes o que havia (a restauração) | — |
| `copy_verified` | Cópia por blocos para um nome novo, nunca por cima, nunca por um link; sincronizada, lida de volta e conferida pelo SHA-256. Origem que muda durante a cópia é recusada. Numa falha, nada fica | — |
| `rename`, `rename_new` | Uma troca de nome no mesmo disco, com as pastas sincronizadas. `rename_new` usa `RENAME_NOREPLACE`: nunca por cima de algo criado no meio (a Lixeira) | Atomicidade entre discos diferentes: ali o `rename` falha, e quem move copia |

Durabilidade depende do sistema de arquivos e do disco: o Studium pede o `fsync` e diz quando ele não é confirmado; não pode garantir o que o disco não garante.

## Bloqueio de escrita

`files::WriteLock` toma `.studium/escrita.lock` do espaço do arquivo (a pasta mais próxima com `.studium/config.json`), com `flock`.

- É tomado só para conferir e trocar arquivos: em `replace`, no `commit` de uma transação e na recuperação. Dura milissegundos. Leituras nunca o tomam.
- Reentrante no mesmo processo e na mesma thread; entre threads de um processo, e entre processos, exclusivo.
- Espera até 5 segundos por outro processo; depois disso, "Outro processo do Studium está gravando neste espaço de trabalho. Nada foi alterado; tente de novo em instantes."
- O sistema o solta quando o processo termina, também morto ou numa queda.
- Um bloqueio por espaço, não por projeto: com seções críticas tão curtas, um segundo nível só traria uma ordem de aquisição para errar.
- Com isso, duas alterações do mesmo arquivo por dois processos do Studium nunca perdem uma à outra: a segunda recebe o conflito (REG-INT-009).

## Transações

`Transaction` reúne várias gravações numa operação. Hoje: a gravação de uma referência da Bibliotheca (`registro.json`, `historico.org` e `referencias.bib`); a restauração de uma versão de nota (o texto e o registro) e a atualização de um espelho da Notae (o espelho e o manifesto); a retirada de um cartão da Memoria (o arquivo de cartões e o estado das revisões); o fim de uma execução do Investigatio (o protocolo e os resultados canônicos).

1. Cada arquivo é lido com `load_for_change`; o conteúdo novo é calculado em memória.
2. `commit()` cria `.studium/transacoes/<id>.lock` e o mantém com `flock` enquanto a operação dura.
3. Diário `<id>.json` no estado `preparando`: para cada arquivo, o caminho, se existia, o SHA-256 de antes e o de depois, e o nome do temporário (`.studium-tx-<id>-<n>`, na pasta do arquivo).
4. Os temporários são escritos e sincronizados.
5. Sob o bloqueio de escrita: cada arquivo é conferido contra o que foi lido; um que mudou para tudo, sem nenhuma troca ("Nada foi alterado; repita a operação").
6. Diário no estado `aplicando`; os `rename`, um a um.
7. O diário é removido.

Uma falha nas etapas 2 a 5 desfaz tudo ali mesmo (temporários e diário removidos). Uma falha na etapa 6 deixa o diário em `aplicando` e diz como concluir. Um processo que morre deixa o diário no estado em que estava.

`recuperacao resolve <id> --confirmar`:

| Estado do diário | O que faz, para cada arquivo |
|---|---|
| `preparando` | Descarta o temporário; o arquivo nunca foi tocado |
| `aplicando`, arquivo com o conteúdo de antes | Põe o temporário no lugar |
| `aplicando`, arquivo já com o conteúdo novo | Nada (a troca já tinha sido feita) |
| `aplicando`, arquivo com outro conteúdo | Não sobrescreve: o temporário vai para `nome.conflito-<data>-<hora>` |

Repetida, a recuperação não encontra mais o diário: não duplica nada. Uma operação cujo `.lock` ainda está preso (o processo vive) não é tocada. Um diário ilegível, ou que aponte um temporário fora da pasta do arquivo ou com outro nome, é recusado e fica para ser conferido. Nada é limpo por idade ou pelo número de um processo. O que foi feito fica em `.studium/recuperacao.log` (até 256 kB; as linhas mais antigas saem primeiro).

Atomicidade, aqui, é a de cada `rename`; a consistência do conjunto vem do diário. A versão do Git é registrada depois do `commit`. Uma operação concluída pela recuperação recebe essa versão ali, uma vez ("Recuperação: …"); se o processo cair depois de todas as trocas e antes da versão, não há diário, e os arquivos aparecem em Versões como não registrados.

## Operações críticas (INT-008)

O que cria uma pasta inteira não usa diário: monta tudo numa pasta temporária ao lado do destino (`.studium-tmp-<processo>-…`, no mesmo disco) e a põe no lugar com `rename_new`, que nunca substitui o que existe. Uma pasta que existe está completa. Uma falha remove a temporária; uma queda a deixa para trás, e ela nunca aparece como projeto ou publicação: a proteção do espaço (STU025) a mostra como removível, porque o processo que a criou não existe mais, e `L` a remove.

| Operação | Como | Teste de falha |
|---|---|---|
| Criar projeto (`projeto novo`, `Workspace::create`) | Pasta temporária em `Proiecta`, com ficha, origem e agenda; `rename_new` para `Proiecta/<id>` | `int_008_projeto_inteiro_ou_nada`: falha em cada gravação; pasta de mesmo nome criada à mão; temporário de um processo morto, removível em STU025 |
| Importar cópia (`projeto importa`) | Pasta temporária em `Proiecta`; conteúdo, histórico e origem conferidos antes; `rename_new` | Os testes de `test_copia` (cópia alterada, assinatura, espaço) |
| Publicar pacote (`praesentatio publica`, `promove`) | Pasta temporária em `Praesentatio/publicados`; arquivos, figuras convertidas, PDF e manifesto com SHA-256; `rename_new`; depois, manifesto do pacote e agenda | `int_008_publicacao_inteira_ou_nenhuma`: falha em cada gravação e em cada troca; a publicação anterior fica intacta |
| Executar experimento (`investigatio experimento roda`) | Entradas copiadas para `execucoes/<execução>`, que não muda mais; resultados validados; protocolo e resultados canônicos numa transação; resultado antigo que a execução não produziu é copiado, conferido, para `execucoes/<execução>/anteriores` e só sai do lugar se ainda for o copiado | `int_008_resultados_com_o_protocolo`: falha em cada troca de arquivo, seguida da recuperação |
| Restaurar versão de nota (`notae versao restaura`) | O texto atual vira uma versão; texto e registro numa transação | `int_008_restauracao_de_nota_inteira`: falha em cada gravação |
| Atualizar espelho (`notae sincroniza`) | Espelho e manifesto numa transação | Os testes de espelho de `test_notae` |
| Remover cartão (`memoria remove`) | Arquivo de cartões e estado das revisões numa transação | Os testes de `test_memoria` |
| Gravar referência | Registro, linha do tempo e `referencias.bib` numa transação | `reg_int_007_interrupcao_em_cada_fase` |

Enquanto uma operação está pendente, nada escreve sobre os arquivos dela: uma execução interrompida no meio das trocas não tem o protocolo marcado "falhou" por cima (o defeito que `int_008_resultados_com_o_protocolo` encontrou); `recuperacao resolve` a conclui. A origem de uma cópia importada só registra a importação depois de o projeto estar no lugar.

## Histórico

- `History::record` faz cada versão num índice próprio (`GIT_INDEX_FILE` numa área temporária): `read-tree` da última versão, `add -A` só dos arquivos da mudança (nomes literais, `GIT_LITERAL_PATHSPECS`, por `--pathspec-from-file` com NUL), `write-tree`, `commit-tree` e `update-ref HEAD <nova> <anterior>`. O histórico só avança se ninguém o avançou no meio; senão, nada é registrado e a mensagem diz isso. O índice da pessoa só muda nos arquivos registrados (`reset` desses caminhos), para concordar com a versão: o que ela preparou com `git add` fica preparado (REG-INT-005).
- Um erro do Git nunca vira sucesso: `record_change` diz "A alteração foi gravada, mas a versão não foi registrada", e o arquivo aparece em Versões como não registrado. Arquivos acima de 20 MB ficam fora do registro automático e aparecem em Versões com esse motivo.
- `History::restore` restaura um arquivo de cada vez, nunca um link ou uma pasta. Antes, guarda o estado atual: se ele já está na última versão, basta; senão, tenta registrá-lo (só esse arquivo); se não couber (acima de 20 MB, fora do histórico, Git com erro), copia-o com `copy_verified` para `.git/studium/preservados/<data>-<hora>/<caminho>`, com o SHA-256 ao lado. Se não conseguir guardá-lo, ou se o arquivo mudar entre a guarda e a troca, não restaura. Os bytes da versão vêm de `git cat-file blob` e vão para o lugar por `write_replacing`; `kept()` diz onde ficou o estado anterior (REG-INT-004).
- `History::leave_out` acrescenta uma linha ao `.gitignore` com `load_for_change` e `replace`, e faz a versão num índice próprio: tira do registro o que a linha manda, sem tocar na pasta nem no que a pessoa preparou.

## Configuração

`settings::review` confere `.studium/config.json` sem alterá-lo: arquivo ilegível, JSON inválido, formato de uma versão mais nova, valor que não é texto, escolha que não é uma das aceitas, chave desconhecida (só informativa). `settings::trusted` dá o valor de uma configuração só quando ele pode ser usado; quem apaga ou limpa (hoje, o prazo da Lixeira) pede esse valor e, sem ele, não faz nada (REG-INT-016). As demais usam o padrão em memória. O Studium avisa ao abrir; `config verifica` lista, `config repara` mostra o plano e, com `--confirmar`, corrige: um valor recusado sai do arquivo (vale o padrão), um arquivo ilegível fica ao lado como `config.json.ilegivel-<data>` e outro recomeça. A configuração anterior é sempre guardada. Uma configuração de formato mais novo não é reparada por esta versão.

## Registros ilegíveis

- Bibliotheca: um `registro.json` que não pode ser lido aparece na lista como "ilegível", com o motivo; `bib::get` dessa chave lança dizendo o arquivo e como recuperá-lo. Enquanto houver um assim, a Bibliotheca não grava, porque regenerar `referencias.bib` perderia a entrada dele (REG-INT-012).
- Projetos: `Workspace::projects()` devolve os legíveis; `unreadable_projects()`, os outros, com o motivo. A tela inicial e `projeto lista` os mostram como "ilegível".
- Notae: `notae::list` devolve as notas legíveis; `notae::unreadable`, os registros em `Notae/Registros` que não puderam ser lidos, com o motivo. STU120 e `notae lista` os mostram como "ilegível", com traço no que não se sabe (tipo, formato, estado); `notae::get` lança dizendo o arquivo e como recuperá-lo. O texto da nota continua acessível, como nota legada. Nada é gravado sobre o registro (`int_012_nota_ilegivel_isolada`).
- Memoria: um arquivo de cartões em `Memoria` que não pode ser lido (acima do limite, sem permissão) vira um aviso da Memoria, em vez de seus cartões sumirem (`int_012_arquivo_de_cartoes_ilegivel_e_dito`). Um estado das revisões ilegível impede só a revisão, com a mensagem; não é recriado vazio.
- Praesentatio: um manifesto de pacote ilegível deixa o pacote listado, com o motivo, e as alterações dele são recusadas.
- Lixeira: uma entrada sem registro ou sem o projeto dentro nunca é apagada pelo prazo.

## Versões dos arquivos (INT-013)

Cada arquivo estruturado diz o formato em que foi gravado. Um arquivo de formato mais novo que o desta versão é tratado como ilegível por ela, com o motivo ("é de uma versão mais nova do Studium"): é listado, nunca regravado, e a versão mais nova o lê como antes (`int_013_esquema_mais_novo_nao_e_sobrescrito`). Campos desconhecidos de um formato aceito são preservados nas alterações (`int_013_campos_desconhecidos_preservados`; para `project.json`, também `tests/test_compatibilidade.cpp`).

| Arquivo | Campo | Aceito | Mais novo |
|---|---|---|---|
| `.studium/config.json` | `schema_version` | 1 | configuração em modo seguro (`config verifica`) |
| `project.json` | `schema_version` | 1 e 2 (a 1 passa a 2 na primeira alteração da ficha) | projeto ilegível |
| `.studium/origem.json` | `formato` | 1 | origem recusada |
| `Notae/Registros/<id>.json` | `schema` | até 1 (ausente vale 1) | registro ilegível |
| `Bibliotheca/Referencias/<chave>/registro.json` | `schema` | até 1 (ausente vale 1) | registro ilegível; a Bibliotheca não grava |
| `Praesentatio/<pacote>.json` | `formato_manifesto` | até 1 | pacote com problema; alterações recusadas |
| `.studium/memoria_estado.json` | `formato` | até 1 | revisão recusada |
| `.studium/memoria_parametros.json` | `formato` | até 1 | parâmetros padrão; o ajuste não o regrava |
| `.studium/chaves.json` (chaves conhecidas) | `formato` | até 1 | lista recusada |
| Cópia `.studium` (manifesto) | `versao_formato` | 1 e 2 | cópia recusada |
| Diário de transação | `formato` | 1 | diário recusado, fica para ser conferido |

Limites de profundidade do JSON e de tamanho de cada campo ficam para a 0.15.0 (TUT-017).

## Importação com `--mover`

A fonte é lida uma vez (`load`), com a identidade guardada. O original só é removido depois de a referência estar gravada e registrada, e se ainda for o mesmo arquivo: identidade, tamanho, data e SHA-256 dos bytes. Um arquivo posto no lugar durante a importação fica, e a mensagem diz "O original continua em …: mudou durante a importação" (REG-INT-011). Entre discos diferentes não há `rename`: o conteúdo lido é gravado no projeto, sincronizado, e o SHA-256 do que ficou gravado vai para a ficha.

## Pontos de injeção de falha

Para os testes, sem encher um disco: `files::faults::arm(chamada, erro, depois)` faz a (depois + 1)-ésima chamada daquele tipo falhar com o erro, uma vez. O código de produção nunca o arma.

| Chamada | Onde | Testes |
|---|---|---|
| `open` | `load`, `write_atomic`, `write_new`, `copy_verified` | `leitura_tipada_distingue_os_estados`, `falhas_de_gravacao_preservam_o_anterior` |
| `read` | `load`, `copy_verified` | `leitura_tipada_distingue_os_estados`, `copia_verificada` |
| `write` | `write_atomic`, `write_new`, temporários de transação | `falhas_de_gravacao_preservam_o_anterior`, `arquivo_novo_inteiro_ou_nada`, `transacao_para_antes_de_mexer` |
| `chmod`, `fsync`, `close` | `write_atomic`, `write_new`, temporários de transação | `falhas_de_gravacao_preservam_o_anterior` |
| `rename` | `write_atomic`, `rename`, `rename_new`, as trocas da transação | `falhas_de_gravacao_preservam_o_anterior`, `reg_int_007_interrupcao_em_cada_fase` |
| `link` | `write_new` | `arquivo_novo_inteiro_ou_nada` |
| `directory_sync` | depois de cada troca | `falhas_de_gravacao_preservam_o_anterior` |
| `unlink` | `remove_file` (o fim de uma transação) | `reg_int_007_interrupcao_em_cada_fase` |

Concorrência entre processos é testada com `fork` (`reg_int_009_dois_processos_no_mesmo_arquivo`, `bloqueio_de_escrita_entre_processos`, `recuperacao_de_diario_preparando_ativo_e_ilegivel`). Permissão negada é simulada pela injeção, porque os testes podem rodar como root.

## Leituras seguidas de gravação (INT-002)

"Proteção geral": `write_atomic` recusa regravar um arquivo cuja última leitura falhou e que não mudou desde então. "Conferência": `replace` ou transação, que recusam um arquivo alterado por fora no meio.

| Onde | Arquivo | Tratamento |
|---|---|---|
| `core/agenda`: incluir, concluir, adiar, renomear, retirar, vincular nota, entrega | `Agenda/agenda.org` e os `.org` do projeto | `load_for_change` e `replace` |
| `core/bibliotheca`: gravar uma referência | `registro.json`, `historico.org`, `referencias.bib` | `load_for_change` e transação |
| `core/bibliotheca`: evento na linha do tempo | `historico.org` | `load_for_change` e `replace` |
| `core/bibliotheca`: fonte, importação de arquivo | o arquivo de origem | `load` tipado; identidade guardada para `--mover` |
| `core/bibliotheca`: adotar um registro legado | `referencias.bib` | leitura com conferência de tamanho; proteção geral |
| `core/history`: `leave_out` | `.gitignore` | `load_for_change` e `replace` |
| `core/history`: restaurar | o arquivo restaurado | estado atual guardado antes; `write_replacing` |
| `core/workspace`: `configure` | `.studium/config.json` | `load_for_change` e `replace` |
| `core/workspace`: criar projeto | a pasta do projeto | pasta temporária e `rename_new` (0.14.1) |
| `core/workspace`: ficha do projeto | `project.json` | leitura estrita (lança); `write_atomic`; sem conferência |
| `core/origem` | `.studium/origem.json` | leitura estrita (lança); `write_atomic` 0400; sem conferência |
| `core/diarium`: inserir material, completar citações | a entrada do diário | `load_for_change` e `replace` |
| `core/memoria`: cartões novos | `Memoria/cartoes.org` | `load_for_change` e `replace` |
| `core/memoria`: remover cartão | `Memoria/cartoes.org` e `.studium/memoria_estado.json` | `load_for_change` e transação (0.14.1) |
| `core/memoria`: revisão | `.studium/memoria_estado.json` | `load_for_change` e `replace`; formato mais novo recusado (0.14.1) |
| `core/memoria`: ajuste do FSRS | `.studium/memoria_parametros.json` | `load_for_change` e `replace`; formato mais novo recusado (0.14.1) |
| `core/praesentatio`: incluir, retirar, título, data | a pauta | `load_for_change` e `replace` |
| `core/praesentatio`: publicar | a pasta da publicação | pasta temporária e `rename_new` (0.14.1) |
| `core/praesentatio`: manifesto do pacote | `Praesentatio/<pacote>.json` | leitura estrita (lança); proteção geral |
| `core/lixeira`, `core/copia`: identificador novo | `project.json` | leitura que lança em falha; proteção geral |
| `core/copia`: importar | a pasta do projeto | pasta temporária e `rename_new` (0.14.1) |
| `core/notae`: restaurar versão | o texto e o registro da nota | `load_for_change` e transação (0.14.1) |
| `core/notae`: atualizar espelho | o espelho e o manifesto | `load_for_change` e transação (0.14.1) |
| `core/notae`: demais alterações do registro | `Notae/Registros/<id>.json` | leitura estrita (lança, com o motivo); proteção geral |
| `core/scriptorium`: formato e estado do texto | o texto | `load_for_change` e `replace` (0.14.1) |
| `core/scriptorium`: progresso da transcrição | `.studium/transcricao.json` | `load_for_change` e `replace` (0.14.1) |
| `core/manuscript`: inserir material | o texto | `load_for_change` e `replace` (0.14.1) |
| `core/manuscript`: compor a obra | a obra | gerada por inteiro; proteção geral |
| `core/investigatio`: protocolo, situação de hipótese | o protocolo, `hipoteses.org` | `load_for_change` e `replace` (0.14.1) |
| `core/investigatio`: fim de uma execução | o protocolo e os resultados canônicos | `load_for_change` e transação (0.14.1) |
| `config repara` | `.studium/config.json` | cópia conferida antes; `replace` |
| recuperação | `.studium/recuperacao.log` | `load_for_change` e `replace` |

O que resta sem conferência (ficha, origem, registros da Notae fora da restauração, obra composta) é gravado a partir de uma leitura estrita feita no mesmo comando, de arquivos que só o Studium escreve; a proteção geral impede gravar sobre o que não pôde ser lido.

## Conferência do espaço inteiro (0.15.0)

Os contratos acima valem a cada leitura e gravação. Para conferir o espaço de uma vez, sem alterar nada, `studium integridade verifica` percorre a configuração, as operações interrompidas, cada projeto (origem, histórico, fontes e o SHA-256 delas, `referencias.bib`, citações, notas, cartões, agenda, publicações, execuções) e dá um achado com código estável para cada divergência; `studium integridade repara --confirmar` faz só o que tem uma resposta certa. Os códigos, a gravidade de cada um e o que se repara estão em [TUTELA.md](TUTELA.md).

## Rastreabilidade da Integritas (0.14.0 e 0.14.1)

Estados: implementado e testado; parcial (o que falta está dito); pendente.

| Requisito | P | Estado | Onde | Testes e evidência |
|---|---|---|---|---|
| INT-001 Leitura tipada | P0 | Implementado e testado | `base/files` | `reg_int_001_agenda_acima_do_limite` (falhava na 0.13.0: 2.000.091 bytes regravados como a tarefa nova), `leitura_tipada_distingue_os_estados`, `gravacao_recusa_o_que_nao_foi_lido` |
| INT-002 Auditoria das leituras seguidas de gravação | P0 | Implementado e testado | tabela acima | Todos os caminhos auditados; os que alteram arquivos que a pessoa edita usam conferência; os restantes estão listados com o motivo. Testes: os de INT-001, INT-008 e INT-009 |
| INT-003 Escritas atômicas e duráveis | P0 | Implementado e testado | `base/files` | `falhas_de_gravacao_preservam_o_anterior`, `arquivo_novo_inteiro_ou_nada`, `copia_verificada` |
| INT-004 Restauração sem perda | P0 | Implementado e testado | `core/history` | `reg_int_004_restauracao_sobre_arquivo_grande` (falhava na 0.13.0), `restauracao_de_fonte_fora_do_historico`, `restauracao_recria_a_pasta` |
| INT-005 Registro seletivo isolado | P0 | Implementado e testado | `core/history` | `reg_int_005_registro_seletivo_isolado` (falhava na 0.13.0), `registro_seletivo_com_nomes_especiais`. Não testado: HEAD avançado por outro processo durante o registro (o `update-ref` com valor anterior recusa; conferido por leitura do código) |
| INT-006 Registro fiel | P1 | Parcial | `core/history`, `app/commands`, STU180 | Erro do Git declarado; arquivo grande listado com o motivo; histórico ilegível dito como tal (`historico_ilegivel_nao_e_historico_vazio`). Pendente: compactação fora da thread de interação (ORD-011, 0.16.0) |
| INT-007 Transações | P0 | Implementado e testado | `base/transaction` | `transacao_inteira`, `transacao_para_antes_de_mexer`, `reg_int_007_interrupcao_em_cada_fase` |
| INT-008 Transações nas operações críticas | P0 | Implementado e testado | seção "Operações críticas" | `int_008_projeto_inteiro_ou_nada`, `int_008_publicacao_inteira_ou_nenhuma`, `int_008_resultados_com_o_protocolo` (encontrou e corrigiu a escrita do protocolo sobre uma operação pendente), `int_008_restauracao_de_nota_inteira`, `reg_int_007_interrupcao_em_cada_fase`. Mover projeto entre espaços não existe como operação; a exclusão e a restauração da Lixeira já usavam `rename_new` |
| INT-009 Bloqueio e conferência otimista | P0 | Implementado e testado | `base/files` | `reg_int_009_dois_processos_no_mesmo_arquivo`, `bloqueio_de_escrita_entre_processos`, `substituicao_com_conflito_guarda_as_duas_versoes` |
| INT-010 Recuperação | P0 | Implementado e testado | `base/transaction`, `core/recuperacao` | `reg_int_007_interrupcao_em_cada_fase`, `recuperacao_respeita_o_que_mudou_depois`, `recuperacao_de_diario_preparando_ativo_e_ilegivel`; aviso ao abrir; `recuperacao lista`, `verifica`, `resolve` |
| INT-011 Importação com movimentação segura | P0 | Implementado e testado | `core/bibliotheca` | `reg_int_011_origem_trocada_durante_a_importacao`, `fonte_movida_para_o_projeto_e_fora_do_historico` |
| INT-012 Registros ilegíveis isolados | P1 | Implementado e testado | `core/bibliotheca`, `core/workspace`, `core/notae`, `core/memoria`, `core/praesentatio`; STU000, STU110, STU120 | `reg_int_012_registro_ilegivel_isolado`, `projeto_ilegivel_isolado`, `int_012_nota_ilegivel_isolada`, `int_012_arquivo_de_cartoes_ilegivel_e_dito`. O reparo é a recuperação da última versão boa (`versao restaura`), indicada na mensagem; um modo de reparo guiado fica para a 0.15.0 (TUT-017) |
| INT-013 Validação de estruturas | P1 | Parcial | seção "Versões dos arquivos" | `int_013_esquema_mais_novo_nao_e_sobrescrito`, `int_013_campos_desconhecidos_preservados`, `fixtures_das_versoes_anteriores`. Pendente: limites de profundidade e de tamanho por campo do JSON (TUT-017) |
| INT-014 Lixeira e operações destrutivas | P0 | Implementado e testado | `core/lixeira`, `base/files` | Expurgo ignora entradas ilegíveis (já na 0.12.0); falha fechada com configuração duvidosa (`reg_int_016_configuracao_invalida_falha_fechada`); movimentos com `RENAME_NOREPLACE` (`movimento_nunca_por_cima`) |
| INT-015 Testes e documentação | P0 | Implementado | `tests/test_integridade.cpp`, `tests/test_compatibilidade.cpp`, este documento | 34 testes de integridade e 1 de compatibilidade (cinco versões); os três de regressão falhavam no commit de referência |
| INT-016 Configuração validada | P0 | Implementado e testado | `core/settings`, `app/commands` | `reg_int_016_configuracao_invalida_falha_fechada`, `configuracao_reparada_com_previa` |
| QUA-001 Linha de base | P0 | Feito | — | Ver abaixo |
| QUA-002 Integração contínua | P1 | Implementado e executado | `.github/workflows/ci.yml` | GCC e Clang em Ubuntu 24.04, permissão só de leitura, ação fixada por commit. A primeira execução no GitHub (0.14.0) falhou de verdade: as telas de referência dependiam dos programas instalados. Corrigido na 0.14.1 (`fixture::Programs`); a suíte passa também com `PATH` sem Emacs, Neovim, Pandoc, LaTeX e leitores de PDF |
| QUA-007 Injeção de falhas | P0 | Feito | `base/files`, `base/transaction` | Tabela acima, e os testes de INT-008, que falham cada gravação e cada troca das operações críticas |
| QUA-008 Compatibilidade | P0 | Implementado e testado | `tests/fixtures/compat`, `tools/fixtures.sh` | `fixtures_das_versoes_anteriores`: espaços gravados pelos executáveis de 0.6.0, 0.8.0, 0.10.0, 0.12.0 e 0.13.0; relatório abaixo. Voltar a uma versão anterior: os executáveis da 0.13.0 e da 0.6.0 listaram e alteraram um espaço já alterado por esta versão (conferido à mão, fora da suíte), porque a 0.14 não muda formato; os arquivos novos dela (`.studium/transacoes`, `.studium/escrita.lock`) são ignorados por eles |
| QUA-009 Telas | P1 | Feito | STU000, STU009, STU110, STU120, STU180 | Lidas em 80×24, 100×30 e 120×36 com um projeto ilegível, um registro ilegível, uma nota ilegível, o prazo inválido e um arquivo acima de 20 MB; referências atualizadas e independentes dos programas da máquina |
| QUA-013 Rastreabilidade | P1 | Feito | esta tabela | — |

## Compatibilidade com as versões anteriores (QUA-008)

Cada espaço foi gravado pelo executável daquela versão, compilado do histórico do código (`bash tools/fixtures.sh <versão> <executável> <pasta>`): casa e autoria fictícias, relógio fixo, um projeto com ficha, agenda, nota, referência com fonte, objetivo, hipótese e texto; cartão, pacote e diário onde a versão os tinha; um projeto na Lixeira na 0.12.0 e na 0.13.0; e um campo desconhecido em `project.json`. O teste abre cada um com esta versão, lê todas as partes e as telas principais, confere que a leitura não alterou nenhum byte (só o índice do Git, que o Git atualiza ao olhar arquivos recém-extraídos, fica fora da conta) e faz uma alteração.

| Versão | O que o espaço tem | O que a primeira alteração muda além dela |
|---|---|---|
| 0.6.0 | ficha, agenda, nota, referência, Notae, Investigatio, Scriptorium | cria `.studium/origem.json` (adoção da autoria, registrada na versão); `project.json` ganha `authors` e `department` vazio; o campo desconhecido fica |
| 0.8.0 | o mesmo, mais Memoria, Praesentatio e Diarium | o mesmo que na 0.6.0 |
| 0.10.0 | o mesmo, com a origem já gravada | nada além dela |
| 0.12.0 | o mesmo, mais um projeto na Lixeira | nada além dela |
| 0.13.0 | o mesmo | nada além dela |

Em todas, `.studium/escrita.lock` (o bloqueio de escrita, vazio) aparece na primeira gravação. Nenhuma migração é automática: a única conversão (ficha de esquema 1 para 2, da 0.1.1) acontece quando a ficha é alterada, e fica numa versão.

## Linha de base (QUA-001)

Commit de referência: `c6364a389d79f31be9b5c63f040690cd8895a373` (0.13.0), árvore idêntica à cópia de trabalho. Ubuntu 24.04.5 LTS, x86_64, 2 núcleos; CMake 3.28.3; Git 2.43.0.

| Compilador | Compilação | Avisos | Testes |
|---|---|---|---|
| GCC 13.3.0 | 100 s | 0 | 12 de 12 grupos |
| Clang 18.1.3 | falhou em `tests/test_scriptorium.cpp` (`std::any_of` sem `<algorithm>`) | 2 (`manuscript.cpp`: variável sem uso; `praesentatio.cpp`: campo sem uso) | 7 de 12 grupos; os outros 5 não compilaram |

Na 0.14.0, os dois compiladores compilam sem avisos e passam os 13 grupos; na 0.14.1, os 14.
