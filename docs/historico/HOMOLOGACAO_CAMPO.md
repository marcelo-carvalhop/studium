# Homologação de campo — Studium 1.0.0-rc.1

> **Atualização de 25/12/2026:** consulte os [resultados consolidados de campo](HOMOLOGACAO_RESULTADOS_1.0.md) e a [matriz R4](../requisitos/INTERFACE_CONFORMIDADE_R4.md). Os ensaios executados foram aprovados; os registros, pendências e comandos abaixo preservam o contexto histórico e o roteiro reprodutível. A liberação estável ainda depende dos gates finais.

Este roteiro executa a segunda etapa da consolidação. A CI anterior foi
informada como aprovada pelo mantenedor nos cinco jobs (GCC, Clang, pacote
Debian, sanitizadores/análise estática/fuzzing e build reproduzível).
Uma nova alteração exige nova CI. Este roteiro não altera a versão, não
publica uma release e não dá por concluído nenhum teste de campo.

## 1. Preparação e isolamento

No repositório, com o compilador e as dependências de desenvolvimento
instalados:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DSTUDIUM_TESTS=ON
cmake --build build -j"$(nproc)"
ctest --test-dir build --output-on-failure
NO_COLOR=1 ctest --test-dir build -R '^(panels|design)$' --output-on-failure
```

Crie uma execução em um **diretório que não exista**, fora do repositório.
O script precisa de Python 3 e Git, não de bibliotecas Python externas.

```sh
RUN="$HOME/studium-homologacao-$(date +%Y%m%d-%H%M%S)"
python3 tools/homologacao.py preparar --binario build/studium --saida "$RUN"
```

A casa sintética fica em `$RUN/casa`, com espaço
`$RUN/casa/Studium`. A preparação gera um projeto `campo` com fonte
local, nota vinculada, seção de manuscrito com texto, agenda, histórico e
backup verificado. O script define explicitamente --root, HOME e os
diretórios XDG; não usa a configuração Git pessoal. Não execute como root,
não faça links para seu espaço de trabalho ou para a configuração dos
editores. O script não elimina execuções anteriores. Os logs e hashes ficam
na execução, não em ~/Studium. Uma execução é de uso sequencial: feche a
TUI antes dos comandos de medição e não edite os manifestos.

A abertura com editores instalados via mecanismos que substituem HOME
(por exemplo, certos confinamentos Snap) pode divergir: confira a casa e
o arquivo efetivamente abertos. Para uma sessão de campo isolada previsível,
use os executáveis de distribuição. Não considere modo isolado uma sandbox
de segurança para código arbitrário: só use dados e executáveis confiáveis.

## 2. Verificações interativas

Abra no próprio Velocitty/Cinnamon (ou outro terminal a homologar):

```sh
python3 tools/homologacao.py abrir --execucao "$RUN"
```

| Caso | Ensaio | Critério de aprovação |
|---|---|---|
| terminal | Abrir `campo`; redimensionar para 40×12, 80×24, 100×30, 120×36, 200×50 e ultrawide; maximizar/restaurar rapidamente. | Abaixo do mínimo surge aviso; nenhuma ação encoberta é executada. Ao voltar, cabeçalho, Op, seleção, rodapé e foco mantêm coerência. |
| terminal | Na lista inicial de projetos, digitar `d` na coluna Op; reduzir a janela, pressionar Enter, restaurar e usar Esc. | Operação permanece pendente após Enter na janela pequena e é cancelada ao pressionar Esc. O projeto e sua fonte permanecem. |
| terminal | Testar F1, F3, F4 e os demais atalhos disponíveis; verificar a alternativa pela linha de comando e pela coluna Op. | Distinguir teclas capturadas pelo emulador de falhas do programa. Não alterar atalhos pessoais automaticamente. |
| emacs/vim/nvim | Abrir Scriptorium, entrar em seção e editar bloco/linha via F4 ou `e`. Digitar texto identificável, salvar, fechar, reabrir, conferir em Versões (F6). | Editor correto, arquivo e linha corretos, gravação preservada, retorno à TUI, versão registrada. |
| acessibilidade | Abrir sem cor, com ASCII e depois com um leitor de tela real (por exemplo Orca e o emulador compatível). Percorrer todos os módulos e estados vazios, avisos, erros e ações pendentes. | Significado compreensível sem cor; foco, ações ou alternativa CLI utilizáveis; documentar limitações de leitura da TUI, não inferir compatibilidade pelo snapshot. |

Os tamanhos são colunas × linhas, não resolução em pixels. Use as
propriedades de redimensionamento do emulador ou `stty size` no shell
quando a TUI estiver fechada. Para testar os três editores individualmente:

```sh
python3 tools/homologacao.py abrir --execucao "$RUN" --editor emacs
python3 tools/homologacao.py abrir --execucao "$RUN" --editor vim
python3 tools/homologacao.py abrir --execucao "$RUN" --editor nvim
python3 tools/homologacao.py abrir --execucao "$RUN" --sem-cor --ascii
```

Emacs: salvar com C-x C-s, sair com C-x C-c. Vim/Neovim: Esc, :wq,
Enter. Compare o texto e o estado de versões, e registre se houve
necessidade de configuração ou atalho alternativo. Para os testes, use
somente o projeto sintético. A opção sem --ascii restaura símbolos
automáticos nesse espaço, não na pesquisa real.

## 3. Integridade em mídias e interrupção

O binário de teste de campo utiliza as mesmas rotinas C++ de gravação do
Studium. O teste de recuperação é incluído em CTest. O de mídia é
deliberadamente manual.

```sh
build/tests/studium_campo recuperacao
lsblk -f
# Substituir pelo ponto de montagem conferido de um pendrive de teste:
findmnt -T "/media/$USER/PENDRIVE"
build/tests/studium_campo midia "/media/$USER/PENDRIVE"
```

A execução em pendrive exige FAT ou exFAT reconhecido por statfs. Cria uma
pasta exclusiva, preserva duas propostas conflitantes e a edição externa,
e verifica ENOSPC por injeção de falha. Não formata o volume, não elimina
os arquivos de outra pessoa, nem enche a mídia. Registre tipo, resultado
e caminho das evidências; confira o conteúdo dos três arquivos. Para
ensaiar apenas o roteiro em outro sistema de arquivos, use
`midia /tmp --simulacao` (não aprova o caso FAT).

**Disco cheio real:** somente numa VM descartável, crie um volume de teste
separado, montado, com no mínimo 64 KiB e menos de 16 MiB disponíveis.
Por exemplo, uma imagem de 12 MiB criada pelo próprio operador e formatada
em FAT, montada via loop dentro da VM; confirme a montagem e o espaço com
`findmnt` e `df -h`. Nunca use /, /home, um disco de pesquisa ou pendrive com
dados úteis. Não é necessário encher o disco do computador.

```sh
# VM: substituir por seu ponto de montagem de teste, não por um dispositivo.
findmnt -T /mnt/studium-descartavel
df -h /mnt/studium-descartavel
build/tests/studium_campo disco-cheio /mnt/studium-descartavel --volume-descartavel
```

O teste recusa uma pasta comum (deve ser a raiz de outro dispositivo),
verifica espaço disponível e tenta uma substituição de 16 MiB em um arquivo
que ele próprio criou. Deve observar ENOSPC, verificar o conteúdo anterior
e verificar ausência de temporário residual. Execute como usuário com
permissão de escrita no volume; não use sudo para o programa. ENOSPC
injetado e ENOSPC real são casos diferentes.

O ensaio de recuperação usa processo filho, EIO injetado em cada uma das
três fases de aplicação e SIGKILL sem desenrolar a pilha. O pai confere
journal inativo, plano, finalização das três alterações e ausência de
operações restantes. Isso comprova recuperação de morte de processo nos
pontos instrumentados; não equivale à perda física de energia. A interface
de recuperação pode ser conferida adicionalmente com os testes existentes
de painéis e de integridade. Caso a investigação encontre falha, arquive
logs e não conclua a homologação.

## 4. Escala

```sh
python3 tools/homologacao.py escala --execucao "$RUN" \
  --quantidades 100 1000 10000 --amostras 20
build/tests/test_bibliotheca acervo_100_1000_10000_registros
```

Cada quantidade cria um projeto separado com N referências adicionais
sem fonte e N documentos Org adicionais, além dos registros iniciais,
uma fonte real de aproximadamente 8 MiB e um manuscrito. Consultas de
Bibliotheca, Notae e busca global têm resultado esperado conferido; falhas
e timeouts não são tratados como medições bem-sucedidas. Cada consulta
tem primeira medição separada e 20 amostras subsequentes. Os dados brutos,
p50, p95 por nearest rank, pico de RSS do processo (KiB via wait4 no Linux)
e SHA-256 do binário são gravados em JSON. Inclui custo de lançamento
do processo e depende do cache de disco; não representa draw() nem uma
coleção de 10.000 PDFs. A medição de RSS inclui a imagem de processo
durante o lançamento e não mede a soma da memória de subprocessos.

O segundo comando usa o teste de draw existente, com p95 < 4 ms no Release.
Avalie as latências, evolução com N e memória em relação ao equipamento
de referência; não invente um limite universal para o tempo total do CLI.
Registre CPU, RAM, sistema, filesystem e versão, e guarde ambos os logs.
A execução do roteiro em si não aprova o caso escala; revise os resultados.
Para consulta rápida da configuração do equipamento, `lscpu` e `free -h`.

## 5. Pacote e migração numa VM Mint

Use uma VM limpa e snapshot. Distinga três resultados: instalação nova,
migração de pesquisa criada pela 0.19.0 e atualização **do pacote** antigo.
O último requer um .deb antigo real; não declare atualização APT quando
só houve leitura de dados antigos com o novo binário.

Construa e valide o .deb conforme HOMOLOGACAO_1.0.md. Selecione um único
arquivo pelo nome e confira `dpkg-deb -I`, `dpkg-deb -c`, lintian e AppStream.
Copie o roteiro Python para a VM ou execute no clone do repositório.
Use somente um usuário fictício da VM e não execute o estudo como root.

- Se já houver um pacote 0.19 original, instale-o primeiro e confira
  `/usr/bin/studium --version`. Se não houver, obtenha o commit 0.19.0
  verificado do histórico e compile em outro worktree; não invente uma tag.
- Prepare outra execução a partir do binário antigo:

```sh
MIG="$HOME/studium-migracao-$(date +%Y%m%d-%H%M%S)"
python3 tools/homologacao.py preparar --binario /caminho/para/studium-0.19 --saida "$MIG"
```

- Feche todos os Studium. Instale o candidato com
  `sudo apt install /caminho/para/studium_1.0.0~rc1-1_amd64.deb`
  (substitua pelo arquivo conferido). Verifique `dpkg-query -W studium`,
  `/usr/bin/studium --version`, `man -L pt_BR studium` e o lançador.
- Execute a conferência com o binário instalado:

```sh
python3 tools/homologacao.py migracao --execucao "$MIG" --binario /usr/bin/studium
```

A conferência checa CLI dos módulos, conteúdo por SHA-256, autoria/origem,
HEAD Git, integridade dos objetos, backup com o candidato e exportação
Org em uma cópia separada. Se a versão antiga não for 0.19.0 ou houver
divergências, isso deve estar explícito. Uma mudança legítima de formato
não é automaticamente aprovada: revise o diff e a equivalência semântica.
Teste também interativamente uma nova edição em uma execução separada
ou depois da migração, e confirme que foi registrada.

- Para avaliar remoção (e, se desejado, purge depois de repetir o snapshot
  numa nova execução), feche a TUI e capture o estado:

```sh
python3 tools/homologacao.py snapshot --execucao "$MIG" antes
sudo apt remove studium
python3 tools/homologacao.py snapshot --execucao "$MIG" depois
```

O snapshot de remoção compara **todos os arquivos regulares** da casa de
pesquisa (incluindo Git e metadados) e backups. A remoção não pode alterar
nenhum arquivo do espaço. Não execute novamente o Studium entre snapshots.
A casa sintética representa ~/Studium isolado; além disso, na VM com um
usuário fictício, confirme a localização padrão e a existência de seus
arquivos pessoais e de configuração após remoção. Não faça testes de
remoção no computador com o único exemplar da sua pesquisa.

## 6. Registro e decisão

Após cada caso, registre somente o resultado observado, com o caminho da
evidência ou uma descrição reprodutível da falha. Exemplo de sintaxe
(preencha com o que foi observado, não copie o resultado como aprovação):

```sh
python3 tools/homologacao.py registrar --execucao "$RUN" \
  --caso terminal --resultado pendente --observacao "Aguardando teste no Velocitty"
python3 tools/homologacao.py relatorio --execucao "$RUN"
```

Os identificadores válidos são: terminal, emacs, vim, nvim,
acessibilidade, fat, disco-cheio, recuperacao, escala, vm-instalacao,
vm-atualizacao, vm-remocao, matriz. Registros são manuais e guardam
histórico; uma execução sem registro permanece pendente. A pasta
`evidencias/` é privada; relatórios podem ter caminhos locais. Revise
antes de publicar qualquer arquivo. Gere relatório também na execução de
migração se ela for feita separadamente.

A revisão da matriz R3 deve separar verificação automatizada de observação
em campo. Fechamento da versão 1.0 ainda requer CI verde para a nova revisão,
resultados de campo, tarball/checksums, notas de release, decisão sobre
governança e aprovação expressa do mantenedor.

## 7. Ensaio preliminar do roteiro

A revisão foi testada sobre o executável Release RC.1 e a biblioteca
estática de uma compilação local anterior. A integração Python, o teste
C++ de recuperação em três pontos e a simulação de conflitos/ENOSPC
passaram. A verificação de migração usou a mesma versão nas duas pontas,
portanto não comprova a migração da 0.19.0.

Resultados de uma execução local com 20 amostras por consulta (tempo
total de CLI em ms; RSS máximo em KiB):

| Registros adicionais | Bibliotheca p95 | Busca p95 | Notae p95 | RSS máximo dos três |
|---:|---:|---:|---:|---:|
| 100 | 7,04 | 9,06 | 5,53 | 17.792 |
| 1.000 | 32,46 | 57,25 | 14,40 | 17.792 |
| 10.000 | 232,61 | 350,63 | 92,83 | 34.252 |

O teste existente de draw registrou p95 de 0,158 / 0,141 / 0,093 ms,
respectivamente, para 100, 1.000 e 10.000 metadados de referências.
Não houve teste físico de mídia, VM, editor interativo ou leitor de
tela nesta execução. A nova CTest integral e a formatação com clang-format
18 ainda precisam ser verificadas na árvore consolidada.
