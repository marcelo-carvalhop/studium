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
- As chaves conhecidas ficam em `~/Studium/.studium/chaves.json` (0600): só chaves públicas, nomes e datas.
- Assinar não cifra: uma cópia assinada se abre e se lê como uma sem assinatura. O que a assinatura dá é a autoria de quem exportou e a prova de que nada mudou depois ([COPIA.md](COPIA.md)).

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

## Memória

- Nenhum `new` nem `delete` à mão. Cada recurso do sistema tem um dono que o libera também numa exceção: a pasta temporária (`files::Temporary`), o processo filho e os seus descritores (`process::filter`), a pasta lida por descritor.
- Tudo que vem de fora tem teto. A leitura de um arquivo de texto, `files::kMaxText`; o JSON, 64 níveis de profundidade; a cópia, número de arquivos, tamanho de cada um, do total, de cada nome e profundidade de pastas, e o total descomprimido limitado pelo que o manifesto declara; o que um programa chamado escreve, 256 MiB (o Git, 64 MiB; uma comparação de versões, 32 MiB), e os erros dele, 1 MiB; uma colagem no terminal, 1 MiB; uma sequência de escape, 64 bytes. O que passa do teto é lido e descartado, para que o programa não fique preso.
- A compressão da cópia passa pelo `gzip` em fluxo: um projeto de vários gigabytes sai e entra sem que o Studium o tenha inteiro na memória.
- Nenhum padrão recorre sobre o texto da pessoa: os de Org, Markdown e LaTeX são lidos à mão, em tempo linear, sem `std::regex`.

### Como se verifica

| Verificação | O que pega |
|---|---|
| Os testes sob AddressSanitizer e UndefinedBehaviorSanitizer, com `_GLIBCXX_ASSERTIONS` | Leitura e escrita fora dos limites, uso depois de liberar, vazamentos (LeakSanitizer), estouro de inteiro com sinal, deslocamentos inválidos, índices fora dos contêineres |
| Valgrind (memcheck) sobre os comandos do shell: criar, registrar versões, exportar, conferir e importar uma cópia, compor, buscar no diário | Vazamentos e leituras de memória não inicializada no executável de verdade, sem instrumentação |
| Fuzzing com libFuzzer: `bash tools/fuzz.sh` | Os leitores do que vem de fora recebem bytes quaisquer: JSON, a cópia (tar), o manifesto e a origem, Org (cabeçalhos, formatos, agenda, citações, trechos do diário), BibTeX e CSV, datas e filtros, as funções de texto, as sequências do terminal. Além de não travar, cada alvo confere propriedades: o que se grava lê-se igual, o reader de tar entrega exatamente o tamanho declarado, um texto mostrado não leva escapes do terminal |
| Teclas ao acaso em todos os painéis, sob os sanitizadores | Estados que só uma sequência rara de teclas alcança |

```text
bash tools/fuzz.sh                 todos os alvos, 60 s cada (clang e libclang-rt)
bash tools/fuzz.sh tar 600         um alvo, dez minutos; achados em build/fuzz/achados/tar
```

As medidas de desempenho de cada versão estão no [guia de design](DESIGN.md), seção 10; o que mudou em cada uma, no [CHANGELOG](../CHANGELOG.md).

## O que a gravação garante

O detalhe, com os contratos de cada função e os testes que os conferem, está em [INTEGRIDADE.md](INTEGRIDADE.md).

- Um arquivo que não pôde ser lido inteiro (acima do limite, sem permissão, um link, um erro do disco) não é regravado: a operação para e diz qual arquivo e por quê. Uma falha de leitura nunca é tomada por um arquivo vazio.
- Uma gravação que falha antes da troca deixa o arquivo como estava e nenhum temporário; depois da troca, se o sistema não confirmar que a pasta chegou ao disco, o Studium diz isso ao terminar o comando.
- Uma restauração guarda antes o estado atual, numa versão ou numa cópia privada conferida byte a byte; sem isso, não restaura. Uma versão leva só os arquivos da mudança: o índice do Git da pessoa não é tocado, e o histórico não avança por cima de uma versão feita no meio por outro programa.
- Um arquivo de Downloads levado com `--mover` só sai de lá se ainda for o mesmo que foi lido: identidade, tamanho, data e bytes.
- Uma configuração ilegível, de uma versão mais nova ou com o prazo da Lixeira inválido não vira configuração vazia: valem os padrões, o Studium avisa, e a Lixeira não apaga nada até a correção (`studium config verifica`, `config repara`).

## O que está fora do alcance do programa

- **O histórico guarda tudo o que foi registrado.** Retirar ou apagar uma nota de um projeto não a tira das versões anteriores, nem da cópia do projeto, que leva o histórico. Para que algo nunca tenha existido no projeto, ele não pode ter sido registrado; o Diarium, que não tem histórico, é o lugar do que não deve ficar.
- **O próprio usuário e o administrador.** Um programa que rode como a pessoa lê o que ela lê, e pode alterar o que ela altera, inclusive no instante em que o Studium troca um arquivo; o administrador do sistema lê tudo. As conferências da gravação protegem contra falhas e descuidos, não contra quem quer enganar o programa com o mesmo usuário. O Studium não cifra os arquivos: para um computador que pode ser perdido, a cifra do disco do sistema (LUKS, FileVault) é a proteção certa.
- **Cópias de segurança do sistema** guardam o espaço como ele estava, também o que depois foi apagado.
- **As fontes da Bibliotheca não estão no histórico.** Desde a 0.13.0, os PDFs e as capturas ficam só na pasta da referência e na cópia do projeto; a ficha, que está no histórico, guarda o SHA-256 de cada uma. Uma fonte apagada à mão não volta pelas versões (só por uma cópia `.studium` ou pela cópia de segurança do sistema), e a auditoria da Bibliotheca acusa a falta ou a troca. As que um projeto antigo registrou continuam nas versões anteriores.
- **Um arquivo importado com a tela de escolha (STU118) é movido:** sai da pasta de downloads depois que a referência e a versão estão gravadas; se algo falhar antes, ele fica onde estava. O Studium não segue vínculos simbólicos nessa tela, e um vínculo não se importa.
- **Um projeto excluído** fica na Lixeira (`~/Studium/Lixeira`, só do dono) pelo prazo da Configuração geral, inteiro e com o histórico. Para dados sensíveis, `lixeira apaga <projeto> --confirmar` não espera o prazo. Apagar tira os arquivos do sistema de arquivos; não sobrescreve o disco, e um SSD ou um sistema com diário pode guardar blocos antigos: para isso, a cifra do disco é a proteção certa. As cópias `.studium` já gravadas e as cópias de segurança seguem existindo.
- **O que sai por outras portas:** a área de transferência, o histórico do terminal, uma cópia `.studium` mandada a alguém, um PDF exportado. A cópia é do dono ao nascer; para onde ela vai depois é decisão de quem a leva.
- **A autoria numa cópia sem assinatura** é evidência de alteração, não impossibilidade: quem reescrever o histórico inteiro de forma coerente engana a conferência. Assinada, a cópia não sai em nome de outra pessoa sem a chave dela; e de quem é uma chave, na primeira vez, se confere pela impressão digital, com a pessoa ([COPIA.md](COPIA.md)).
- **A chave privada de alguém** assina por esse alguém. Ela é protegida pelas permissões do sistema e, se a pessoa quiser, por uma senha.
