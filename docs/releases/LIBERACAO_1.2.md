# Liberação 1.2.0 — Compositio

Este roteiro distingue preparação, homologação e publicação. A aprovação da
etapa 7 no THEO não substitui a execução dos testes na revisão final.

## 1. Revisão final

Trabalhar em uma branch de release, com a etapa 7 e sua correção registradas.
Conferir o diff e a versão antes de enviar ao GitHub:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DSTUDIUM_TESTS=ON
cmake --build build -j"$(nproc)"
build/studium --version
STUDIUM_REQUIRE_EDITORS=1 STUDIUM_REQUIRE_PDF=1 \
  ctest --test-dir build --output-on-failure
NO_COLOR=1 ctest --test-dir build -R '^(panels|design)$' --output-on-failure
bash tools/formata.sh --conferir
git diff --check
```

Instalar Pandoc, LaTeX, Emacs, Vim, Neovim e librsvg2-bin para os ensaios
reais. Verificar também o isolamento Bubblewrap em ambiente autorizado;
não alterar a política de segurança da máquina para forçar um teste.

Registrar o commit, resultados e ambiente. Enviar a branch e abrir uma
revisão para main. Exigir os cinco grupos da CI (GCC, Clang, Debian,
sanitizadores/análise/fuzzing e build reproduzível) e repetir a verificação
no commit integrado. Não criar a etiqueta definitiva antes disso.

## 2. Migração e pacote Debian

Em ambiente descartável, verificar uma cópia do acervo da versão 1.0.
O roteiro de campo em [HOMOLOGACAO_CAMPO.md](../historico/HOMOLOGACAO_CAMPO.md) permite
comparar os arquivos e o histórico antes e depois da leitura, backup e
exportação por outra versão. A adoção do novo esquema de composições é
explícita; ensaiar o plano de migração antes de confirmá-lo. Conservar
backup integral verificado e o executável anterior.

Na VM Linux Mint previamente usada na homologação, obter o commit
integrado exato, em checkout limpo. Com as dependências Debian de
construção e validação instaladas:

```sh
desktop-file-validate data/io.github.marcelo_carvalhop.Studium.desktop
appstreamcli validate --no-net data/studium.metainfo.xml
dpkg-buildpackage -us -uc -b
lintian --fail-on error,warning ../studium_1.2.0-1_amd64.deb
```

Instalar o pacote 1.0.0 homologado, se disponível, produzir uma pesquisa
sintética, registrar seus hashes e atualizar para o pacote 1.2.0:

```sh
sudo apt install ../studium_1.2.0-1_amd64.deb
studium --version
dpkg-query -W studium
sha256sum ../studium_1.2.0-1_amd64.deb /usr/bin/studium
```

Conferir abertura pelo menu Cinnamon, atalhos, editores e exportação
Org/PDF, incluindo obra com figuras. Verificar as pesquisas, remover o
pacote com APT e comparar novamente os hashes dos arquivos pessoais.
Se a atualização do pacote antigo não for ensaiada, registrar essa
limitação; não confundi-la com a migração lógica do acervo.

## 3. Artefatos e publicação

Somente após aprovação dos gates, usar o commit integrado e homologado.
Guardar o pacote efetivamente testado, não um novo build não validado.

```sh
COMMIT=$(git rev-parse HEAD)
OUT="$HOME/studium-release-1.2.0"
mkdir -p "$OUT"
bash tools/release-fontes.sh "$OUT" "$COMMIT"
cp ../studium_1.2.0-1_amd64.deb "$OUT/"
(cd "$OUT" && sha256sum -- *.tar.gz *.deb > SHA256SUMS &&
  sha256sum -c SHA256SUMS)
```

Usar um diretório de saída novo, sem artefatos de outros commits.
Conferir a etiqueta eventualmente existente, sem movê-la. Depois de
aprovada a publicação:

```sh
git tag -a v1.2.0 "$COMMIT" -m "Studium 1.2.0 — Compositio"
git push origin v1.2.0
```

Criar a release no GitHub para essa etiqueta, usando
[RELEASE_NOTES_1.2.md](RELEASE_NOTES_1.2.md), o .deb, o tarball de fontes
e SHA256SUMS. A história de desenvolvimento 1.1 permanece no Git;
não criar etiqueta histórica sem comprovação de sua publicação.

## Registro da preparação

- Etapa 7 corrigida: suíte completa aprovada pelo mantenedor no THEO.
- Revisão local de preparação: 22 grupos disponíveis aprovados;
  painéis e design também aprovados sem cor.
- Migração sintética 1.0.0 → 1.2.0: leitura, histórico, backup e exportação
  Org em cópia preservados, sem alterações nos arquivos auditados.
- Emacs, PDF com LaTeX e isolamento por Bubblewrap exigem conferência
  no ambiente habilitado; não certificados de novo neste ambiente.
- CI, validação AppStream/Lintian e homologação APT do pacote final:
  pendentes desta revisão. A versão não se considera publicada.
