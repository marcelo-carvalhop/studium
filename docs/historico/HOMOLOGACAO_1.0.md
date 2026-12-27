# Homologação da candidata 1.0 — revisão de auditoria

> **Atualização de 25/12/2026:** consulte os [resultados consolidados de campo](HOMOLOGACAO_RESULTADOS_1.0.md) e a [matriz R4](../requisitos/INTERFACE_CONFORMIDADE_R4.md). Os ensaios executados foram aprovados; os registros, pendências e comandos abaixo preservam o contexto histórico e o roteiro reprodutível. A liberação estável ainda depende dos gates finais.

> Preparação de 1.0.0: ver [revisão P0](REVISAO_P0_1.0.md) e [roteiro final](../releases/LIBERACAO_1.0.md). O texto a seguir registra historicamente a candidata.

A versão continua `1.0.0-rc.1`. Trata-se de uma revisão da candidata, não
de uma release estável nem de uma nova etiqueta. O mantenedor escolheu
GPL-3.0-or-later, e essa identificação consta de README, CITATION, copyright
Debian e AppStream. O texto canônico de GPL-3.0 em LICENSE não reduz a escolha
da cláusula "ou posterior". A política formal de conduta continua pendente de
decisão do mantenedor. Não há promessa de compatibilidade com Windows nem
serviço de nuvem.

## Achados de auditoria e tratamento

| Ponto | Tratamento |
|---|---|
| Código de saída de conferências | `Result::findings` distingue achados de falhas e mantém a convenção do shell. STU027 abre a auditoria e usa Aviso quando há problemas; falhas não seguem ações de abertura/edição. |
| Conflitos sem hard links | Publicação com RENAME_NOREPLACE, fallback O_EXCL; teste de falha injetada e preservação de duas propostas. A visibilidade do fallback não é atômica perante queda, e teste FAT/exFAT real não foi executado. |
| Caminhos inválidos | Fonte de referência e arquivos/publicações são conferidos separadamente; caminho inseguro vira achado. Teste verifica que os outros registros e módulos ainda são auditados. |
| ASCII | Aspas curvas, setas e pontuação com substitutos de largura 1. Símbolos de conteúdo científico não são apagados. Conversão apenas visual; legibilidade deles depende da fonte. |
| Grade | 850×240 testado, máximo defensivo 2048×512 para dimensões de PTY anômalas. Terminal abaixo de 72×20 bloqueia operações ocultas. DESIGN atualizado; diffs das três telas de auditoria limitados ao prefixo Aviso. |
| Build | Release GCC/Clang -O2 por padrão, sem sobrescrever flags personalizadas; strip do binário autônomo configurável. Debian delega símbolos a dh_strip. Medição inicial, dinâmico, -O2, sem LTO: 11.017.016 bytes antes do strip, 9.830.408 bytes após; revisão final: 9.834.504 bytes. O orçamento histórico de 4 MB continua não alcançado. |
| Manutenção | clang-format 18 conferido, dimensões mínimas derivadas das constantes, tutorial persistente privado em XDG_STATE_HOME, manual pt_BR e inglês, ADRs e contratos. |
| Sistemas alvo | Mint 22/Cinnamon em VM a homologar. Mint 27 (Adrien) e Velocitty são o ambiente informado pelo mantenedor, não uma declaração de que sejam as versões públicas atuais. |

## Verificações funcionais locais

Ambiente de compilação: Linux Debian 13 amd64, GCC 14.2, CMake 4.5.1 externo,
Release -O2, runtime dinâmico, sem LTO. Testes sem dados reais.

- Release final: 20/20 suítes CTest (20,93 s); com NO_COLOR=1, 20/20
  (22,91 s).
- GCC ASan/UBSan: 20/20 suítes (40,34 s) com detect_leaks=0 e sem
  diagnóstico de ASan/UBSan. LeakSanitizer com detect_leaks=1 falhou
  por limitação de ptrace no ambiente de execução; verificação de
  vazamentos permanece pendente. O gate de CI mantém detect_leaks=1.
- A suíte Bibliotheca inclui 100, 1.000 e 10.000 registros de metadados sintéticos,
  sem documentos volumosos. Medição de uma execução, após criação das fixtures:

  | Registros | Lista | Abertura STU110 | draw p50 | draw p95 |
  |---:|---:|---:|---:|---:|
  | 100 | 1,36 ms | 3,45 ms | 0,071 ms | 0,115 ms |
  | 1.000 | 15,62 ms | 27,20 ms | 0,070 ms | 0,099 ms |
  | 10.000 | 157,53 ms | 361,08 ms | 0,071 ms | 0,153 ms |

  Aferição não equivale a carga de 10 mil PDFs, todos os módulos ou medir RSS.
  O orçamento de draw p95 < 4 ms permanece ativo em Release; testes com
  instrumentação não impõem o mesmo orçamento de latência.

- CPack gerou o .deb amd64 da candidata com dependências calculadas
  por dpkg-shlibdeps. Instalação CMake em diretório de staging conferida
  (executável, man pt_BR e metadados AppStream). Não equivale à construção
  com debhelper nem à instalação real na VM.
- desktop-file-validate passou; XML AppStream e dimensões das quatro imagens
  conferidos. Não substitui appstreamcli validate/lintian. O ambiente não tem
  banco dpkg completo, debhelper, lintian, appstreamcli ou editores reais.
  `dpkg-checkbuilddeps` falhou por ausência de /var/lib/dpkg/status.
- O teste de editores reais fica disponível, mas não foi executado neste
  ambiente. Em CI, STUDIUM_REQUIRE_EDITORS=1 exige Emacs, Vim e Neovim.

## Gates de CI e de campo

### Registro da execução de 24/12/2026

Na [execução 51647121343](https://github.com/marcelo-carvalhop/studium/actions/runs/51647121343),
da main após a correção da leitura de TERM (9ee3de38), passaram GCC, Clang,
construção Debian com debhelper, lintian, AppStream (`--no-net`), instalação e
remoção em Ubuntu 24.04, testes instrumentados (inclusive LeakSanitizer),
análise estática dos caminhos críticos e a comparação dos dois builds limpos.
O alvo de fuzzing `manifesto` falhou; os demais alvos terminaram sem falha
reportada. O log detalhado e a entrada do fuzzer não foram publicados nessa
execução, portanto a causa exata desse achado não está confirmada.

Uma falha independente e reproduzível foi descoberta no mesmo alvo:
uma origem com a mesma chave registrada em duas datas divergia de si
própria, porque a comparação considerava somente a primeira ocorrência.
A correção compara as ocorrências individualmente e preserva as verificações
de datas, material de chave e eventos. Caso de regressão:
`origem-chave-repetida.json`; teste convencional:
`origem_chave_repetida_compara_cada_ocorrencia`.
A entrada de regressão reproduziu a violação da propriedade na revisão
original (abort, código 134). Depois da correção, o replay determinístico
de todas as sementes JSON passou, inclusive com ASan e UBSan (detecção de
vazamentos desabilitada por limitação do ambiente), e as 24 verificações
da suíte copia passaram com GCC. Isso não substitui nova execução do
libFuzzer com Clang e sanitizadores na CI.

A CI passa a conservar logs e entradas que provocam falha no artefato
`studium-fuzz-achados` por 14 dias. Para reproduzir uma falha, compile o
alvo correspondente com `bash tools/fuzz.sh manifesto 60` e execute:

```sh
build/fuzz/tests/fuzz_manifesto /caminho/para/entrada-reprodutora
```

O mantenedor também informou aprovação dos 20 grupos de testes locais em
45,99 s, dos painéis sem cores e da verificação de linha e integração nos
três editores (Emacs via Snap, Vim e Neovim). A verificação interativa e a
atualização de uma instalação 0.19 em VM Mint continuam em aberto.

As instruções abaixo devem ser executadas em ambientes Linux confiáveis.
A edição do workflow não prova que um job remoto tenha passado.

### 1. Build e testes usuais

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DSTUDIUM_TESTS=ON
cmake --build build -j"$(nproc)"
ctest --test-dir build --output-on-failure
NO_COLOR=1 ctest --test-dir build -R '^(panels|design)$' --output-on-failure
bash tools/formata.sh --conferir
```

Com as dependências, executar também:

```sh
STUDIUM_REQUIRE_EDITORS=1 build/tests/test_core editores_reais_linha_e_integracao
STUDIUM_REQUIRE_PDF=1 build/tests/test_editio
build/tests/test_bibliotheca acervo_100_1000_10000_registros
```

### 2. Instrumentação e reproducibilidade

```sh
cmake -S . -B build-sanitized -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DSTUDIUM_STATIC_RUNTIME=OFF -DSTUDIUM_SANITIZE=ON -DSTUDIUM_TESTS=ON
cmake --build build-sanitized -j2
STUDIUM_INSTRUMENTED=1 ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
  UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
  ctest --test-dir build-sanitized --output-on-failure --timeout 180
bash tools/fuzz.sh todos 60
bash tools/reprodutibilidade.sh
```

O último script, ainda não executado neste ambiente, compara dois binários compilados do mesmo commit, em diretórios
distintos, com o mesmo compilador, ferramentas e SOURCE_DATE_EPOCH. Ainda
é preciso comparar pacotes Debian em builds independentes, idealmente com
reprotest; igualdade entre distribuições/toolchains diferentes não é garantida.
Configuração de CI inclui análise estática de quatro unidades críticas e
fuzzing dos leitores cadastrados; esses jobs não foram executados neste ambiente. Nenhuma dessas verificações deve ser tratada
como certificação integral de ausência de problemas.

### 3. Pacote em VM do Linux Mint

Usar uma VM descartável com snapshot, ferramentas da distribuição e projetos
sintéticos. Não executar testes de remoção na pesquisa real.

```sh
sudo apt install debhelper cmake g++ python3 git gzip lintian appstream desktop-file-utils
dpkg-checkbuilddeps
dpkg-buildpackage -b -us -uc
lintian --fail-on error,warning ../studium_*_amd64.deb
appstreamcli validate --no-net data/studium.metainfo.xml
desktop-file-validate data/io.github.marcelo_carvalhop.Studium.desktop
```

Selecione explicitamente o .deb recém-criado e confira os dados e dependências
com `dpkg-deb -I` e a lista de arquivos com `dpkg-deb -c`. Verifique também
AppStream sem --no-net depois que as capturas estiverem acessíveis, sem
enviar dados privados. Valide instalação local de uma candidata:

```sh
sudo apt install ../studium_1.0.0~rc1-1_amd64.deb
command -v studium
studium --version
man -L pt_BR studium
root="$(mktemp -d)"
studium --root "$root/Studium" iniciar --autor "Pessoa de homologação"
studium --root "$root/Studium" projeto novo "Pesquisa sintética"
studium --root "$root/Studium" integridade verifica
sudo apt remove studium
test -d "$root/Studium"
```

Para upgrade: antes da instalação anterior, crie outro espaço sintético usando
o binário 0.19.0 preservado e registre fonte, nota, manuscrito, agenda, histórico
e backup conferido. Feche todas as sessões. Instale a candidata no mesmo espaço
de pesquisa; compare os arquivos de fonte da verdade, verifique os módulos
e exporte. Se houver pacote .deb 0.19 original, instale-o primeiro e teste a
transição pelo apt; caso contrário, o teste é migração de dados de 0.19, não
uma atualização de pacote. Retire a candidata e confira que o espaço, backup
e arquivos pessoais permanecem. Registre distribuição, versão, logs, hashes,
estado anterior/posterior e eventuais limitações.

### 4. Interação e segurança

- [ ] Redimensionar um terminal Cinnamon real para abaixo do mínimo, voltar e
  cancelar uma remoção pendente; 40×12, 80×24, 100×30, 120×36 e ultrawide.
- [ ] Usar F1/F3 e atalhos alternativos no terminal disponível, inclusive
  Velocitty quando instalado; verificar ~/.config sem alterar configurações
  pessoais a partir do pacote.
- [ ] Testar Emacs, Vim e Neovim de modo interativo, abertura na linha,
  salvamento externo e registro de versão.
- [ ] Testar fonte em pendrive FAT/exFAT de teste, com backup, sem operações
  destrutivas na pesquisa real; confirmar ambas as versões e erro em disco cheio.
- [ ] Verificar recuperação de operação interrompida e conflitos. Conferir todos
  os P0/P1 e as famílias restantes da matriz R3; não declarar 95/95 sem evidência.
- [ ] Verificar leitores de tela, modo sem cores e estados vazios em todos os módulos.
- [ ] Teste de escala com arquivos grandes e múltiplos módulos; registrar RSS e p95.

### 5. Encerramento e publicação

```sh
bash tools/release-fontes.sh dist HEAD
cd dist
sha256sum -c studium-*.SHA256SUMS
```

O tarball identifica o commit; gzip sem timestamp e Git archive produzem fonte
repetível para a mesma revisão. SHA-256 verifica os bytes distribuídos, não
autenticidade do autor; assinatura de release exige chave e autorização próprias.
Não criar retroativamente etiquetas de versões históricas sem conferir seus
commits e sem aprovação do mantenedor. As notas de release devem refletir
somente testes e funcionalidades comprovados; aprovação do mantenedor é
condição obrigatória antes de atribuir a versão estável 1.0.0.

## Segunda etapa — instrumentos de homologação em campo

Após a aprovação dos cinco jobs de CI informada pelo mantenedor, foram
adicionados `tools/homologacao.py`, `studium_campo` e dois testes novos
(`campo_roteiro`, `campo_recuperacao`). O roteiro detalhado está em
[HOMOLOGACAO_CAMPO.md](HOMOLOGACAO_CAMPO.md). Ele usa dados sintéticos e
mede p95/RSS no CLI, preserva evidências, compara a pesquisa e o backup,
e separa o teste FAT/exFAT real de ENOSPC injetado e real.

No encerramento de 25/12/2026, os cenários executados de campo, instalação
e remoção na VM do Mint, migração de dados e leitor de tela foram aprovados.
A atualização APT de um pacote histórico 0.19 não foi ensaiada. Consulte
[HOMOLOGACAO_RESULTADOS_1.0.md](HOMOLOGACAO_RESULTADOS_1.0.md) para escopo,
evidências e gates restantes. A versão permanece 1.0.0-rc.1.
