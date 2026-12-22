# Instruções para IAs

Você vai trabalhar no Studium, um ambiente de pesquisa acadêmica no terminal, em C++20. Interface, documentação e mensagens são em português do Brasil; identificadores e comentários de código, em inglês.

## Antes de escrever código

1. Leia `docs/DESIGN.md` por inteiro se a tarefa tocar qualquer tela, texto, tecla, cor ou comando. Ele tem força de regra.
2. Leia `docs/ARCHITECTURE.md` se a tarefa tocar dados, arquivos ou camadas.
3. Para uma tela nova, copie `src/panels/_modelo.cpp` e siga a seção 9 do guia, na ordem.

## Regras que não se negociam

- Cor e símbolo só por `Ink` e `glyphs()`. Nunca RGB, nunca sequência de escape fora de `src/term`.
- Todo elemento visual sai de `src/ui`. Se faltar um componente, crie-o lá e documente-o na seção 6 do guia.
- Um painel nunca desenha cabeçalho, linha de comando, teclas ou linha de estado: isso é da moldura.
- `draw()` não lê arquivos e não executa programas.
- Toda alteração de dados é um comando em `src/app/commands.cpp`, com a versão registrada por `record_change()`.
- Os arquivos da pessoa são dela: altere só as linhas necessárias, preserve o que não conhece, nunca siga links simbólicos.
- Nenhuma biblioteca nova sem autorização explícita.
- Sem emoji, sem exclamação, sem arte ASCII, sem janela modal, sem animação.
- Não renomeie nem remova comandos, teclas ou códigos de painel existentes.

## Como verificar o seu trabalho

Você não vê o terminal, mas o programa desenha qualquer tela em texto:

```bash
cmake -S . -B build && cmake --build build -j
bash tools/demo.sh /tmp/demo build/studium
export STUDIUM_HOME=/tmp/demo STUDIUM_AGORA=2027-03-22T13:42
build/studium tela 100 -p tcc --tamanho 80x24
build/studium tela 100 -p tcc --tamanho 120x36 --teclas "tab,j,d"
ctest --test-dir build --output-on-failure
```

Leia a saída linha por linha nos tamanhos 80x24, 100x30 e 120x36. Não declare uma tela pronta sem ter feito isso.

- Se `referencia_das_telas` falhar por uma mudança intencional: `ATUALIZAR=1 build/tests/test_panels referencia`, e releia os arquivos em `tests/telas`.
- Se `test_design` falhar, corrija o código. Só altere o teste se a regra mudou no guia, na mesma alteração e com o acordo de quem pediu.
- Depois de mudar uma tela mostrada na documentação: `bash tools/telas.sh`.
- Para procurar erros de memória: `cmake -S . -B build-asan -DCMAKE_BUILD_TYPE=Debug -DSTUDIUM_STATIC_RUNTIME=OFF -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined"`.

## Pronto quer dizer

- a lista da seção 13 do guia foi respondida item a item;
- todos os testes passam, e o que foi acrescentado tem teste;
- `README.md`, `docs/DESIGN.md` e a ajuda dizem o que o programa faz agora;
- o relato final diz o que mudou, o que não foi feito e o que você não conseguiu verificar.
