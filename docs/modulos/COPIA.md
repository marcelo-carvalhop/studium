# Cópia do projeto e origem

Um projeto do Studium vai inteiro para outra instância num só arquivo, `.studium`: todos os arquivos, o histórico de versões e a origem. Quem recebe abre a cópia como projeto do seu espaço e continua o trabalho. O texto pode ser editado à vontade; a autoria original e as datas de criação não mudam, e o que aconteceu ao projeto fica registrado. Com uma chave SSH, a cópia sai assinada: quem recebe sabe quem a gravou e que nada mudou depois.

Nada disso impede alguém de abrir, ler, editar ou repassar um projeto. A cópia não é cifrada, e a assinatura vai dentro dela: basta enviar o arquivo `.studium`. O que o Studium mantém é a autoria, a governança e a rastreabilidade: quem criou, quem continuou, quem exportou e quando, como pede a boa prática científica.

## O que a cópia leva

| Leva | Não leva |
|---|---|
| Todos os arquivos do projeto, também as notas privadas, a agenda, o diário científico e o estado da Memoria | O Diarium: é pessoal e fica fora dos projetos |
| O histórico inteiro das versões, com autor e data de cada uma (`git bundle --all`); as fontes da Bibliotheca, que não estão no histórico, vão como arquivos da pasta | Cópias de editores (`arquivo~`, `#arquivo#`), trocas do Vim, temporários |
| A origem (`.studium/origem.json`) e as cópias de que o projeto já veio | Vínculos simbólicos, que são listados antes de gravar |
| Um manifesto com tamanho, SHA-256, data e versão de criação de cada arquivo | A pasta `.git`, que volta a nascer do histórico ao importar |

A cópia é para outro Studium da mesma pessoa, ou de quem vai continuar o trabalho. Para mandar parte de um projeto a outras pessoas (o orientador, uma banca, uma revista), a Praesentatio escolhe o que sai e passa tudo por auditoria. A tela da cópia (STU107) diz isso antes de gravar.

## Telas e comandos

| | |
|---|---|
| STU107, Cópia do projeto | Projeto, autoria (e coautoria), criação, destino; o que a cópia leva; as cópias já gravadas. Enter ou Ctrl+S grava. Abre-se com `x` na linha do projeto em STU000, `X` na visão geral ou `=107`. |
| STU008, Cópias de projetos | As cópias em `~/Studium/Copias`, com projeto, autoria, quem exportou, quando e tamanho. `i` ou Enter confere e importa; `c` só confere. `I` em STU000 a abre. |

```text
studium projeto exporta -p tcc [--destino ~/pendrive]     grava ~/Studium/Copias/tcc-2027-03-22.studium
studium projeto confere tcc-2027-03-22.studium             confere tudo e diz a impressão digital
studium projeto importa tcc-2027-03-22.studium [--como tcc-marina]
studium projeto origem -p tcc                              autoria, criação, coautorias e eventos
studium projeto coautoria "Heitor Lima" -p tcc             acrescenta; nunca retira
studium copias lista
```

Duas cópias do mesmo dia não se sobrepõem: a segunda é `tcc-2027-03-22-2.studium`. A cópia nasce só do dono (0600), e a exportação vira um evento da origem e uma versão do projeto.

## Formato

Um fluxo tar (ustar, com registros pax para nomes longos ou acentuados) comprimido por gzip. Qualquer `tar` o lê:

```text
studium/manifesto.json      primeiro, para que a cópia se descreva sem ser aberta
studium/manifesto.sig       a assinatura do manifesto, quando a cópia é assinada
studium/historico.bundle    o histórico, num pacote do Git
projeto/…                   os arquivos, com os mesmos caminhos do projeto
```

O manifesto tem `"formato": "studium-copia"` e `"versao_formato": 1`, ou `2` quando a cópia é assinada (um Studium 0.9.0 abre as cópias do formato 1 e, diante de uma assinada, pede que se atualize o programa, em vez de chamá-la danificada), a versão do Studium que o escreveu, quando e por quem foi exportado (o nome configurado naquela instância), o projeto, a origem, os dados do histórico (tamanho e SHA-256 do pacote, última versão, primeiras versões, quantas versões e quantos arquivos alterados depois da última) e, para cada arquivo, `caminho`, `bytes`, `sha256`, `alterado_em`, `criado_em` e `criado_por`. Criação é a versão que trouxe o arquivo, lida do histórico.

## A conferência

`projeto confere` e `projeto importa` leem a cópia inteira antes de tocar no espaço. A importação acontece numa pasta temporária e só no fim vira projeto, por uma renomeação; uma recusa não deixa nada para trás.

- O formato e a versão do manifesto, que vem primeiro.
- Cada nome: relativo, UTF-8 válido, sem `..`, sem controle, sem repetição, dentro de `projeto/`; nenhum vínculo, dispositivo ou fifo. Nada chamado `.git`.
- Cada arquivo: o tamanho e o SHA-256 do manifesto; nenhum arquivo a mais nem a menos. O total descomprimido é limitado pelo que o manifesto declara.
- O histórico: o pacote do Git com o SHA-256 declarado, clonado e conferido (última versão, versões iniciais, quantidade), com `transfer.fsckObjects`.
- A origem: a de `projeto/.studium/origem.json` igual à do manifesto, e igual à que o próprio histórico registrou (abaixo).
- O espaço livre, e o identificador: se já existir um projeto `tcc`, a importação pede outro, com `--como`.

Uma cópia alterada depois de gravada, um arquivo trocado, acrescentado ou com um byte diferente, um caminho que sai da cópia, ou uma origem que não bate com o histórico: tudo é recusado, com o motivo.

## A assinatura

A cópia é assinada pela chave SSH de quem a exporta, a mesma família de chaves que o Git e o GitHub usam para assinar. O Studium chama o `ssh-keygen` (pacote `openssh-client`, presente nas distribuições comuns; OpenSSH 8.0, de 2019, ou mais novo) e nunca vê a senha da chave: quem pergunta é o próprio `ssh-keygen`, no terminal, ou o agente responde (`ssh-add`). Na interface, a tela sai por um instante para a pergunta e volta.

- **O que se assina.** O manifesto, que traz o SHA-256 de cada arquivo e do histórico: assinado o manifesto, está assinada a cópia inteira. A assinatura vai logo depois dele, em `studium/manifesto.sig` (formato `SSH SIGNATURE` do OpenSSH, para o uso `studium`), e o manifesto diz quem assinou, com que chave e com que impressão digital.
- **A chave fica na origem.** Na primeira cópia que uma chave assina, ela entra em `.studium/origem.json`, numa versão registrada antes de a cópia ser feita: um evento `chave` ("Marina Duarte assina com a chave SHA256:… (Ed25519)") e, na lista `chaves`, a chave pública inteira. Chaves só se acrescentam: quem troca de chave continua com a anterior no histórico do projeto.
- **Entre versões do Studium.** O evento é o registro, e toda versão o conserva; a lista é um complemento. Um Studium 0.9.0 que importe uma cópia sem assinatura reescreve a origem com o que conhece e deixa a lista de fora: a 0.10.0 continua lendo a chave pelo evento, a cópia que volta é aceita, e a próxima cópia assinada com aquela chave repõe a chave pública, numa versão própria ("Chave de assinatura reposta na origem").
- **Qual chave.** A escolhida na Configuração geral (STU020), ou, na automática, a chave do Studium (`~/.ssh/id_ed25519_studium`) e, sem ela, a padrão do sistema (`id_ed25519`, `id_ecdsa`, `id_rsa`). `chave usa nenhuma` desliga a assinatura.
- **Sem chave.** Quem não tem uma cria a do Studium com uma tecla na Configuração geral (ou `chave cria`): uma chave Ed25519 só para isso, com uma senha opcional que o `ssh-keygen` pergunta. Quem preferir seguir sem chave exporta como antes: a cópia vai sem assinatura, com a origem e os SHA-256 de sempre, e a tela diz por quê. O mesmo vale sem o `ssh-keygen`, ou com um OpenSSH anterior ao 8.0 (RHEL 7, Ubuntu 18.04), que não assina arquivos: a exportação não falha, sai sem assinatura e diz o motivo.

### Quem recebe

| A cópia chega | O Studium |
|---|---|
| Assinada, e a assinatura confere | Abre, e diz de quem é a chave: **a sua**, **confirmada** (por você), **conhecida** (vista antes: desde quando, de qual cópia), **nova** (a primeira desta chave aqui) ou **diferente da conhecida** para aquele nome |
| Assinada por uma chave que você revogou | Recusa, e diz como aceitá-la de novo (`chave confirma`) |
| Assinada, e a assinatura não confere | Recusa: o manifesto mudou depois de assinado, ou não foi assinado pela chave que declara. A chave não passa a conhecida |
| Assinada por uma chave que não está na origem | Recusa |
| Assinada, num computador sem `ssh-keygen`, ou com um anterior ao OpenSSH 8.0 | Abre, e diz que a assinatura não foi conferida, e por quê |
| Sem assinatura | Abre, como na 0.9.0, e diz que veio sem assinatura |

A primeira cópia de uma chave cuja assinatura confere a torna conhecida, pelo nome com que assinou, como o `~/.ssh/known_hosts` do SSH faz com servidores. Conhecida ainda não é confiável: é **vista**. Para saber que a chave é mesmo da pessoa, compara-se a impressão digital uma vez, por outro meio (uma mensagem, um telefonema): ela aparece em STU008, em `projeto confere` e em STU026. Conferida, você a **confirma** (`a` em STU026, ou `chave confirma`); se ela vazou ou não é de quem diz, você a **revoga** (`x`, ou `chave revoga`), e as cópias dela passam a ser recusadas. Uma cópia posterior com outra chave para o mesmo nome, ou com a mesma chave sob outro nome, deixa a chave **aguardando confirmação** e é dita em todas essas telas. Cada decisão fica registrada, com a data. A lista está em `~/Studium/.studium/chaves.json` (0600, formato 2 desde a 0.15.0); `chaves` a mostra e `chave esquece` tira uma delas. As chaves conhecidas por uma versão anterior aparecem como "anterior à 0.15" até serem confirmadas.

```text
studium chave mostra                    a chave que assina, a impressão digital e o que ela pede
studium chave cria [--sem-senha]        ~/.ssh/id_ed25519_studium
studium chave usa ~/.ssh/id_ed25519     ou: automatica, nenhuma
studium chaves                          as conhecidas, com a decisão sobre cada uma
studium chave confirma SHA256:… --confirmar
studium chave revoga SHA256:… --confirmar
studium chave esquece SHA256:… --confirmar
```

A mesma cópia (o mesmo SHA-256) importada uma segunda vez é recusada: o projeto já veio dela. `projeto importa <cópia> --de-novo --como <outro>` a importa de novo, como outro projeto.

## A origem

`.studium/origem.json` nasce com o projeto e só recebe acréscimos:

```json
{
  "formato": 1,
  "projeto": "tcc",
  "titulo": "IoT sobre CAN FD: sincronização lógica em redes veiculares",
  "autoria": ["Marina Duarte"],
  "criacao": "2027-02-01T09:10:00-03:00",
  "coautoria": [{"nome": "Heitor Lima", "data": "2027-04-02T10:00:00-03:00", "por": "Heitor Lima"}],
  "chaves": [{"nome": "Marina Duarte", "chave": "ssh-ed25519 AAAAC3Nz…", "impressao": "SHA256:0I9t…",
              "data": "2027-03-22T13:40:00-03:00", "por": "Marina Duarte"}],
  "eventos": [
    {"tipo": "criação", "data": "2027-02-01T09:10:00-03:00", "por": "Marina Duarte", "detalhe": "Studium 0.10.0"},
    {"tipo": "chave", "data": "2027-03-22T13:40:00-03:00", "por": "Marina Duarte",
     "detalhe": "Marina Duarte assina com a chave SHA256:0I9t… (Ed25519)"},
    {"tipo": "exportação", "data": "2027-03-22T13:40:00-03:00", "por": "Marina Duarte",
     "detalhe": "tcc-2027-03-22.studium · SHA-256 42e6… · assinada, SHA256:0I9t…"},
    {"tipo": "importação", "data": "2027-03-26T08:30:00-03:00", "por": "Heitor Lima", "detalhe": "…"},
    {"tipo": "papel", "data": "2027-03-27T10:00:00-03:00", "por": "Marina Duarte",
     "detalhe": "Supervisão (supervision): Heitor Lima"}
  ]
}
```

- **Autoria original e criação nunca mudam.** Nem pela ficha (STU103 as mostra como campos fixos), nem por comando, nem pela importação.
- **Coautoria só se acrescenta.** Retirar um nome seria trocar a autoria.
- **Chaves só se acrescentam:** as que assinaram cópias do projeto, com o nome com que assinaram.
- **Eventos só se acrescentam:** criação, adoção (um projeto anterior à 0.9.0 ganha a origem a partir do que `project.json` e o histórico dizem), exportação (com a chave que assinou, ou "sem assinatura"), importação (com quem assinou e como a chave era conhecida), coautoria, chave, papel e papel retirado, exclusão e restauração (a ida à Lixeira e a volta, quando o projeto foi excluído e trazido de volta).
- **Papéis (CRediT), se houver.** Cada papel dado a uma pessoa é um evento `papel` ("Supervisão (supervision): Heitor Lima": o nome em português, o identificador do CRediT e a pessoa), e cada papel retirado, um evento `papel retirado`; os papéis em vigor são o que os eventos dizem, na ordem. Quem deu ou tirou o papel, e quando, fica no próprio evento. São opcionais: nada é pedido, e um projeto sem papéis não tem falta de nada. As versões 0.9.0 e 0.10.0 conservam os eventos e os levam nas cópias.
- O arquivo é somente leitura (0400) e entra em cada versão. `project.json` repete a autoria, para quem lê; a origem é que vale.
- Os documentos novos, o `#+AUTHOR` da composição e o `{{autor}}` da Praesentatio usam a autoria do projeto, e não o nome de quem está usando aquela instância. As versões, essas, são assinadas por quem as faz.

### Alterada à mão

Cada versão registrada guarda a origem daquele momento, e a cadeia é conferida: uma versão posterior só pode acrescentar ao que a anterior tinha. Se alguém edita o arquivo (troca a autoria, a data, apaga um evento):

- `projeto origem` e STU107 dizem o que mudou, por exemplo `a autoria original mudou em relação às versões registradas`;
- a exportação é recusada até que a origem volte a ser a registrada (restaurar a versão, ou desfazer a edição);
- uma versão que registrou a alteração é ignorada na conferência seguinte, e a lista de `projeto origem` diz quais foram;
- se o arquivo some, volta do histórico na próxima mudança registrada.

### O limite da garantia

Sem assinatura, a origem é evidência de alteração, não impossibilidade: quem reescrever o histórico inteiro, a origem e o manifesto de forma coerente produz uma cópia que passa na conferência. Com a assinatura, essa cópia não sai em nome de outra pessoa sem a chave dela: ou a assinatura não confere, ou a chave é outra, e isso é dito.

O que nenhum programa resolve sozinho é saber, na primeira vez, de quem é uma chave: um nome é só um nome. Por isso a impressão digital da chave (e a da cópia, o SHA-256 do arquivo inteiro, que a exportação registra na origem) se confere uma vez com a pessoa, por outro meio. Depois disso, a chave fica conhecida, e uma cópia vinda de outra chave com o mesmo nome é apontada. Quem tem acesso à chave privada de alguém assina por ela: guarde a sua como guarda a da sua conta, e, se quiser, com senha.

## Importar

```text
$ studium projeto importa ~/Downloads/tcc-2027-03-22.studium
Projeto importado: tcc. Autoria original: Marina Duarte.
Projeto: IoT sobre CAN FD: sincronização lógica em redes veiculares (tcc)
Autoria original: Marina Duarte
Criação: 01/02/2027 09:10
Coautoria: Prof. Dr. Heitor Valadares, acrescentada por Marina Duarte em 22/03/2027 09:40
Chave de Marina Duarte: SHA256:0I9t… (Ed25519), desde 22/03/2027 13:40
  01/02/2027 09:10  criação, Marina Duarte: Studium 0.10.0
  22/03/2027 09:40  coautoria, Marina Duarte: Prof. Dr. Heitor Valadares
  22/03/2027 13:40  chave, Marina Duarte: Marina Duarte assina com a chave SHA256:0I9t… (Ed25519)
Exportada por Marina Duarte em 22/03/2027 13:40, Studium 0.10.0
58 arquivos, 41,6 kB, 79 versões de histórico
Assinatura: válida, de Marina Duarte, SHA256:0I9t…; chave nova, a primeira cópia dela aqui; confira a impressão digital com a pessoa
Impressão digital (SHA-256): 5230…
```

A exportação de uma cópia não está dentro dela (o SHA-256 do arquivo só existe depois de gravado): fica na origem de quem exportou. O projeto chega com o histórico de quem o fez. A importação acrescenta à origem um evento `importação` (quem, quando, de qual arquivo, com qual impressão digital e quem assinou), guarda uma cópia do manifesto em `.studium/copias/recebida-<data>-<impressão>.json` (0400) e registra uma versão, assinada por quem importou. Com `--como`, o identificador muda e a origem continua dizendo de que projeto ele veio.
