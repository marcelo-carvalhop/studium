# Studium — encerramento da homologação de campo de Probatio

Data de consolidação: 25/12/2026. Versão ensaiada: 1.0.0-rc.1.
Revisão da branch de campo: `0d8a4d8d60943c84f5cfcc70a5736f04b9e386a1`
(`release/homologacao-campo`). Base da main nessa conferência:
`b4618f089127de75be462f1030769bdb969df94b`.

Este documento registra os resultados comunicados pelo mantenedor e os gates
remotos conferidos. Não constitui certificação independente, não substitui
os logs locais e não autoriza a publicação da versão estável. Os dados usados
são sintéticos. Os relatórios privados das execuções devem permanecer com o
mantenedor; caminhos pessoais e conteúdo de pesquisa não integram a release.

## 1. Testes automatizados

| Verificação | Resultado | Evidência |
|---|---|---|
| CTest no THEO, branch de campo | Aprovado | 22/22 grupos, 49,04 s |
| Painéis e design, NO_COLOR=1 | Aprovado | 2/2 grupos, 20,09 s |
| Formatação e diff | Aprovado | tools/formata.sh --conferir e git diff --check sem diagnóstico |
| CI GCC e Clang | Aprovado | CTest; workflow exige PDF e os três editores |
| CI pacote Debian | Aprovado | debhelper, lintian, AppStream sem rede, desktop-file-validate, instalação e remoção |
| CI sanitizadores, análise estática e fuzzing | Aprovado | ASan, UBSan, LeakSanitizer, análise dos quatro arquivos críticos e fuzzing de leitores por 15 s/alvo |
| CI build reproduzível | Aprovado | Dois builds limpos com a mesma toolchain |

Os cinco jobs do GitHub Actions passaram na
[execução 51663965769](https://github.com/marcelo-carvalhop/studium/actions/runs/51663965769),
associada ao commit de campo identificado acima. A aprovação não demonstra
ausência universal de defeitos. Não foi comparada a identidade binária entre
toolchains distintas ou a reprodução byte a byte do pacote Debian.

## 2. Inspeção interativa

| Caso | Resultado | Evidência |
|---|---|---|
| Redimensionamento de janela do terminal | Aprovado | Mantenedor confirmou preservação de estado |
| Atalhos e navegação | Aprovado | Mantenedor confirmou funcionamento |
| Interface monocromática e ASCII | Aprovado | Inspeção humana e CTest sem cor |
| Menu do Cinnamon | Aprovado | Abertura pelo menu confirmada |
| Cancelamento de operações destrutivas pendentes | Aprovado | Mantenedor confirmou o cancelamento |
| Leitor de tela real | Aprovado no cenário relatado | Confirmação expressa do mantenedor |
| Emacs, Vim e Neovim | Aprovado | Abertura, edição e salvamento interativos; teste anterior de integração e linha também passou |

A confirmação final dos seis primeiros itens é de 25/12/2026. Não foram
informadas as versões do leitor de tela, as sequências exatas de teclas,
a lista de painéis percorridos ou as dimensões de cada resize manual.
Não se declara certificação de acessibilidade nem cobertura de todas as
combinações de TUI, terminais e preferências.

## 3. Desempenho e escala

Ambiente informado: THEO, AMD Ryzen 5 5500U. Roteiro de campo com 20 amostras
por consulta e 100, 1.000 ou 10.000 registros adicionais sintéticos, não
10.000 PDFs integrais. Tempo de CLI incluindo inicialização do processo:

| Registros | Bibliotheca p95 (ms) | Busca p95 (ms) | Notae p95 (ms) | RSS máximo dos três (KiB) |
|---:|---:|---:|---:|---:|
| 100 | 12,02 | 16,19 | 7,70 | 26.344 |
| 1.000 | 70,89 | 115,39 | 24,51 | 26.344 |
| 10.000 | 670,29 | 1.118,88 | 203,62 | 39.256 |

Duas execuções de acervo_100_1000_10000_registros na suíte Bibliotheca:

| Registros | Abertura, execução 1/2 (ms) | draw p50 (ms) | draw p95, execução 1/2 (ms) |
|---:|---:|---:|---:|
| 100 | 7,99 / 7,91 | 0,085 | 0,096 / 0,105 |
| 1.000 | 72,85 / 74,18 | 0,085 | 0,096 / 0,098 |
| 10.000 | 721,84 / 723,36 | 0,085 | 0,102 / 0,095 |

Ambas passaram. O maior p95 de draw (0,105 ms) representa 2,625% do
orçamento de 4 ms; o maior RSS (39.256 KiB) equivale a aproximadamente
38,34 MiB. A busca a 10 mil registros ultrapassa 1 s e a abertura de
Bibliotheca ultrapassa 720 ms: oportunidade de otimização de carregamento,
não falha de draw, e não atribuição de um novo limite arbitrário ao CLI.
A escala foi aprovada pelo mantenedor para essa carga. Não se extrapola
a todos os módulos, PDFs grandes, dispositivos ou projetos simultâneos.

## 4. Preservação e recuperação

| Caso | Resultado | Escopo |
|---|---|---|
| Operações interrompidas | Aprovado | Três pontos instrumentados (2, 3 e 4), SIGKILL e recuperação sem falha; não simula corte físico de energia |
| FAT | Aprovado | Mídia USB real vfat, duas propostas de conflito preservadas, ENOSPC injetado |
| exFAT | Aprovado | Imagem de 64 MiB montada via loop na VM, dois conflitos preservados, inclusive sufixo -2 |
| Disco cheio | Aprovado | ENOSPC real em volume FAT descartável de 12 MiB; original preservado e nenhum temporário residual |

O fallback de criação exclusiva em sistemas sem publicação atômica tem
limites de visibilidade durante a escrita; não se promete recuperação
infalível diante de qualquer interrupção, dano físico ou perda de energia.

## 5. Distribuição e migração

VM Linux Mint 22.3 Cinnamon amd64, VirtualBox. Pacote da candidata
`studium_1.0.0~rc1-1_amd64.deb`, construído com debhelper:
3.267.424 bytes; executável despojado de 8.032.288 bytes (aprox. 7,66 MiB);
Installed-Size: 8.678 KiB. Lintian sem erros/avisos; AppStream validado sem
rede (uma observação pedantic); desktop-file-validate aprovado.

- SHA-256 do pacote RC.1: `ff6935701054803e46b4b64923f278f61305bd7a81421fea6873e4dc2417f2ff`.
- SHA-256 do binário de destino registrado pelo ensaio de migração:
  `d03fb995cf916587b0afc2df7961726ec96b01dd0f7250e5e0c6c029bbf9b0de`.
- Migração do espaço sintético de 0.19.0 (base histórica
  `fb7aff0580a2d94f1aeb3ff77016c621d16710ca`) para RC.1: leitura,
  histórico Git, backup e exportação Org em cópia. Resultado preservado;
  alteracoes e alteracoes_backup vazias.
- Instalação, reinstalação e remoção reais via APT: aprovadas. Após limpar
  a cache de comandos do shell, o executável estava ausente. O snapshot
  da execução de migração não apresentou alterações em pesquisa ou backup.
- Ensaio adicional na localização padrão: o usuário fictício criou um
  espaço ~/Studium com o projeto homologacao-final, registrou SHA-256 de
  todos os arquivos regulares antes/depois de apt remove, e o diff ficou
  vazio. Aprovação da preservação integral dos arquivos comparados.

A versão histórica 0.19.0 utilizada no ensaio era um binário compilado,
não um pacote Debian oficial. Logo, a migração de dados foi comprovada;
um upgrade APT direto de um .deb 0.19.0 não foi comprovado. O aviso do
_apt sobre acesso à pasta privada do pacote local não impediu instalação.
O tamanho do executável supera a meta histórica de 4 MB; a especificação
de interface mais recente não a trata como limite obrigatório.
A homologação do pacote não é aceitação pela loja do Linux Mint. A
validação de URLs das capturas do AppStream em rede permanece a conferir.

## 6. Decisão de homologação e liberação

Os ensaios de campo executados foram aprovados. Não há falha bloqueante
reportada nesses cenários. Os resultados não aprovam automaticamente
a totalidade dos 95 requisitos da matriz de interface, nem de todos os
requisitos técnicos. A [matriz R4](../requisitos/INTERFACE_CONFORMIDADE_R4.md) mantém
a distinção entre a evidência histórica, os recortes reavaliados e as
lacunas de verificação.

Antes da publicação estável:

- [x] Verificações automatizadas da RC.1 na branch de campo.
- [x] Interação real, escala, preservação em FAT/exFAT, recuperação e ENOSPC.
- [x] Instalação e remoção em Mint e migração de dados 0.19.0.
- [x] Aprovação expressa do mantenedor do escopo de liberação e das
  limitações: requisitos críticos não integralmente reavaliados,
  upgrade APT legado não ensaiado, dimensões/versões de acessibilidade
  não registradas, AppStream com rede e cobertura de outras distros.
  Autorizada a preparação, não a publicação.
- [x] Revisão dirigida de P0 e correção dos defeitos reproduzidos. Ver
  [REVISAO_P0_1.0.md](REVISAO_P0_1.0.md) para os recortes e lacunas.
- [x] Decisão: código próprio, institucional e conciso; GPL-3.0-or-later.
- [ ] Revisão do [código de conduta](../../CODE_OF_CONDUCT.md) pelo mantenedor.
- [x] Preparar metadados 1.0.0, notas, capturas, snapshots e compilação local.
- [ ] Reexecutar a CI no commit final.
- [ ] Revalidar instalação e remoção do pacote final, gerar tarball e
  SHA-256 do novo commit; aprovação para tag e publicação.

A versão ensaiada em campo neste documento foi 1.0.0-rc.1. A árvore
de preparação passa a identificar-se como 1.0.0, ainda não publicada.
Os hashes acima identificam exclusivamente os artefatos ensaiados da RC.1
e não devem ser reutilizados para o pacote ou tarball estável.


## 7. Preparação da versão estável — 25/12/2026

Escopo aprovado pelo mantenedor para preparação: revisar P0, corrigir os
bloqueadores identificados e registrar explicitamente as limitações
remanescentes. Código de conduta próprio preparado para revisão.
A CI da base main `961374c4` também ficou verde nos cinco jobs
([execução 51726259596](https://github.com/marcelo-carvalhop/studium/actions/runs/51726259596)).

Na árvore de preparação 1.0.0, quatro regressões de identidade de registros
corrigidas, 22/22 grupos CTest passaram em 36,58 s e os dois grupos
panels/design com NO_COLOR=1 em 12,99 s. C++20/GCC 14.2, Release,
runtime dinâmico, binário despojado de 9.834.504 bytes. Não se trata de
uma nova homologação física. O modo obrigatório de PDF foi ensaiado
separadamente: 14/15 testes em editio passaram, mas o teste
scr_002_glossario_siglas_e_indice acusou compilador LaTeX indisponível
ou incompleto. Emacs, Vim e Neovim não estão instalados neste ambiente;
a integração obrigatória e o PDF devem passar na CI final. A instalação
em staging com CMake, XML, quatro PNGs e desktop-file-validate passaram.
O pacote formal Debian não foi construído neste ambiente (banco dpkg
indisponível); faltam também lintian e appstreamcli.
Os resultados da seção 5 continuam válidos exclusivamente para a RC.1.

O [roteiro final](../releases/LIBERACAO_1.0.md) separa a preparação da integração,
homologação do pacote e publicação. A tag, o pacote estável e seus
checksums públicos aguardam o commit definitivo e autorização de release.
