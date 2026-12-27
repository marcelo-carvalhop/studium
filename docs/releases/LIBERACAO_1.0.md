# Roteiro de liberação de Studium 1.0.0

Executar a partir de uma árvore Git real do repositório, sem dados pessoais
nos diretórios de teste. A autorização para preparar a versão não é autorização
para enviar tags ou publicar. A [revisão P0](../historico/REVISAO_P0_1.0.md) e os
[resultados da RC.1](../historico/HOMOLOGACAO_RESULTADOS_1.0.md) delimitam o escopo.
O [código de conduta](../../CODE_OF_CONDUCT.md) aguarda revisão do mantenedor.

## 1. Integrar e verificar

Na branch de preparação, confirmar que a versão é 1.0.0 (sem sufixo), que
a versão Debian é 1.0.0-1 e que os arquivos de release e licença estão coerentes.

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

Conferir o código de conduta, os diffs, capturas e limitações. Subir a branch
`release/1.0.0`, abrir PR e aguardar os cinco jobs. Após o merge, conferir
também a CI da main: o commit final deve ser exatamente o usado na construção.
Não usar snapshots gerados de uma outra revisão como prova do commit final.

## 2. Construir e testar o pacote definitivo

Na VM Linux Mint 22.3 amd64 de homologação (não no computador com pesquisas
reais), em checkout limpo do commit final:

```sh
git status --short
git rev-parse HEAD
sudo apt install build-essential debhelper cmake g++ python3 lintian \
    appstream desktop-file-utils git pandoc
desktop-file-validate data/io.github.marcelo_carvalhop.Studium.desktop
appstreamcli validate --no-net data/studium.metainfo.xml
dpkg-buildpackage -b -us -uc
PKG="../studium_1.0.0-1_amd64.deb"
lintian --fail-on error,warning "$PKG"
dpkg-deb -f "$PKG" Package Version Architecture
sha256sum "$PKG"
sudo apt install "$PKG"
hash -r
/usr/bin/studium --version
```

Se a VM ainda contém pesquisas sintéticas, preservá-las. Criar um espaço
sintético pela ferramenta de homologação ou, somente em um HOME de teste
descartável, executar `studium iniciar` e `studium projeto novo`.
Repetir as verificações de migração do binário 0.19.0, caso disponível;
isso não é ensaio de upgrade APT legado. Repetir abertura pelo menu,
redimensionamento, editor e uma exportação de teste. Verificar os arquivos
pessoais fictícios antes e depois da remoção, com a sessão fechada:

```sh
EVID="$(mktemp -d "$HOME/studium-release-1.0.XXXXXX")"
test -d "$HOME/Studium" || exit 1
find "$HOME/Studium" -type f -print0 | LC_ALL=C sort -z |
  xargs -0 -r sha256sum -- > "$EVID/antes.sha256"
sudo apt remove studium
hash -r
test ! -e /usr/bin/studium || exit 1
test -d "$HOME/Studium" || exit 1
find "$HOME/Studium" -type f -print0 | LC_ALL=C sort -z |
  xargs -0 -r sha256sum -- > "$EVID/depois.sha256"
diff -u "$EVID/antes.sha256" "$EVID/depois.sha256" &&
  echo "Arquivos pessoais preservados"
```

Os hashes de todos os arquivos regulares devem coincidir. Registrar o
commit, versão da distribuição, hash do pacote e resultados. Caso o pacote
seja reconstruído para publicação, conferir novamente seus bytes e não
reutilizar os hashes da RC.1. Quando as capturas estiverem publicamente
acessíveis, repetir `appstreamcli validate data/studium.metainfo.xml`
com rede e registrar os resultados.

## 3. Produzir artefatos sem publicar

No checkout do mesmo commit, após CI e ensaio em campo bem-sucedidos,
com árvore limpa, preparar um diretório novo de distribuição. Usar o
pacote exato ensaiado, não um .deb reconstruído posteriormente.

```sh
test -z "$(git status --porcelain)" || exit 1
COMMIT="$(git rev-parse HEAD)"
OUT="$(mktemp -d "$HOME/studium-dist-1.0.XXXXXX")"
bash tools/release-fontes.sh "$OUT" "$COMMIT"
cp -- ../studium_1.0.0-1_amd64.deb "$OUT/"
(
  cd "$OUT"
  sha256sum -- *.tar.gz *.deb > SHA256SUMS
  sha256sum -c SHA256SUMS
)
printf '%s\n' "$COMMIT"
ls -lh "$OUT"
```

Comparar o SHA-256 do .deb com o registrado na VM. Revisar notas,
licenças e conteúdo dos artefatos. A data da entrada AppStream e das notas
deve corresponder à liberação efetiva; se precisar alterá-la, fazer antes
da validação do commit final e repetir os gates necessários.

## 4. Tags e GitHub Release — somente após autorização

Conferir tags locais e remotas sem alterar nenhuma:

```sh
git tag --list
git ls-remote --tags origin
git log --oneline --decorate --all
```

Se o mantenedor aprovar explicitamente a publicação e o commit conferido,
criar a tag anotada `v1.0.0` apontando para esse SHA e conferi-la antes
do push. Não sobrescrever uma etiqueta preexistente. Tags de 0.14.0 até
1.0.0-rc.1 precisam de aprovação e mapeamento individual da revisão correta;
não inferir SHA apenas pela mensagem de commit. Publicar no GitHub a
release estável com as notas revisadas, arquivo de fontes, pacote e
SHA256SUMS conferidos, sem selecionar pre-release. Não anunciar aprovação
pela loja do Mint até existir decisão da distribuição.

Em caso de falha crítica em qualquer etapa, suspender o anúncio, corrigir
o achado e repetir os testes afetados e a validação do commit definitivo.
