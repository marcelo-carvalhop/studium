# Studium

Ambiente de pesquisa acadêmica no terminal. Versão 0.6.0, Investigatio e composição de manuscritos.

![Visão geral de um projeto](docs/telas/stu100-visao-geral.svg)

O Studium reúne referências, notas, experimentos, textos, agenda e versões de cada trabalho em arquivos de texto (Org e BibTeX), que continuam legíveis sem o programa. A interface é um terminal institucional, operado pelo teclado. A edição fica com o Emacs, o Vim ou o Neovim. Os arquivos permanecem locais; a captura web, as consultas DOI e a instalação de estilos CSL, quando solicitadas, acessam a rede.

É um só executável, em C++20, sem bibliotecas de interface. Abre em milissegundos e ocupa cerca de 4 MB de memória.

## Instalação

Requisitos: Linux e um compilador de C++20: GCC 10 ou mais novo, ou Clang 18. O Git é necessário para o registro de versões.

```bash
sudo apt install g++ git curl pandoc poppler-utils xdg-utils coreutils  # Mint, Ubuntu, Debian
bash install.sh
export PATH="$HOME/.local/bin:$PATH"
studium
```

O instalador compila, copia o programa para `~/.local/bin` e pergunta se deve instalar as integrações com os editores que encontrar. Não usa sudo, não altera o shell e não abre seus arquivos de configuração. Para desfazer tudo, sem tocar na sua pesquisa: `bash install.sh --remover`.

Na primeira vez, o Studium pergunta autoria, instituição e editor, e cria `~/Studium`.

### Quem vem das versões 0.3.x

Execute `bash install.sh --sem-editores` no diretório novo para atualizar o executável sem alterar a configuração dos editores. Os projetos existentes são mantidos. Não recrie `~/Studium`. A Bibliotheca lê os registros anteriores sem migração destrutiva. O Notae mostra arquivos antigos como legados; a incorporação é opcional e preserva seu conteúdo.

### Quem vem da versão 0.2.0

Execute `bash install.sh` no diretório novo. Não execute novamente `studium iniciar` nem copie o novo código por cima de `~/Studium`. O catálogo novo é criado dentro de cada projeto somente ao cadastrar a primeira referência. O BibTeX existente é preservado e os registros sem fonte gerenciada aparecem como legados.

### Quem vem da versão 0.1.1

Execute `bash install.sh` no diretório novo. O instalador substitui o comando antigo e indica como apagar o ambiente Python. Seus projetos abrem sem conversão, e todos os comandos antigos (`project new`, `note list`, `search`) continuam valendo.

Dois pontos a saber:

- Projetos antigos não têm histórico de versões. Tecle `v` no projeto para iniciar.
- Ao gravar a ficha de um projeto, o `project.json` passa ao formato 2, que a versão 0.1.1 não lê.

## Uso

### Criar um projeto

Tecle `n` na tela inicial. O painel pergunta título, natureza, instituição, orientação, pergunta de pesquisa, prazo e norma de citação. Só o título é obrigatório. Com a data de entrega, o Studium propõe marcos intermediários conforme a natureza do trabalho, e mostra o cronograma enquanto você digita.

![Novo projeto](docs/telas/stu001-novo-projeto.svg)

### A tela do projeto

É uma tela de informação: ficha, régua do tempo, calendário, agenda, módulos (os diretórios do projeto) e versões. Em janelas altas entram também o resumo, a área e as palavras-chave. O calendário mostra, à esquerda de cada dia, o que está planejado e, à direita, o volume do que foi feito. O dia da entrega fica em destaque.

- `h j k l` ou as setas movem o dia; `[` e `]` mudam o mês; `t` volta para hoje.
- `n` agenda no dia selecionado. Aceita tudo em uma linha: `Reunião de orientação 23/12 14h`.
- `Enter` abre o dia, com o que foi planejado e o que foi registrado.
- `Tab` passa para agenda, módulos e versões.

Na agenda, a coluna `Op` recebe a letra da operação: `c` conclui, `e` altera, `a` adia, `d` remove. Remover espera o Enter.

### Teclas

| Tecla | Ação | Tecla | Ação |
|---|---|---|---|
| `F1` `?` | Ajuda da tela atual | `F6` `v` | Registrar versão |
| `F2` `n` | Criar | `F7` `F8` | Página acima, abaixo |
| `F3` `q` | Voltar | `F9` `/` | Buscar no projeto |
| `F4` `e` | Editar | `:` `M-x` | Linha de comando |
| `F5` `6` | Calendário | `0` a `7` | Visão geral e módulos |

### Bibliotheca

Abra o projeto e pressione `1`. `F2` abre o cadastro manual com fonte obrigatória; `Enter` abre a ficha, `s` abre a fonte, `e` altera a ficha, `d` e Enter retiram, `r` e Enter restauram. `h` alterna a visibilidade das retiradas.

No catálogo STU110, `D` importa DOI, `p` extrai metadados de PDF, `i` importa BibTeX/BibLaTeX/RIS/CSL JSON, `b` combina filtros. Na ficha, `D` completa campos por DOI e `p` extrai do PDF associado. Os arquivos recebidos por importação bibliográfica sem anexo ficam pendentes até a vinculação de uma fonte.

Exemplo de filtro: `autor=Lamport; tipo=article; de=1970; ate=1990`. A ficha e a linha do tempo mostram as aberturas registradas pelo Studium, separadas da data de acesso web. A consulta de DOI não exige chave de API ou assinatura; a disponibilidade do serviço e a completude dos dados podem variar.

Em 0.3.2, `I` importa por DOI, PMID, ISBN ou arXiv exatos; na ficha, `I` completa campos vazios. `L` registra estado de leitura manual, e `b` aceita `leitura=em-leitura`. `A` abre a auditoria local (STU117). Na ficha, `O` consulta Unpaywall pelo DOI já cadastrado (e-mail exigido pelo serviço) e `U` abre a localização registrada; nenhuma fonte é baixada automaticamente. `F1` abre o guia contextual. 

Consulte [o manual da Bibliotheca](docs/BIBLIOTHECA.md) para os comandos, fontes de metadados, importação e limitações.

![Catálogo da Bibliotheca](docs/telas/stu110-modulo.svg)

### Linha de comando

`:` abre o lançador. Digite parte do nome de um comando, painel, documento, tarefa ou projeto, e Enter. `=160` vai direto ao painel de código STU160.

![Lançador](docs/telas/lancador.svg)

Os mesmos comandos funcionam no shell:

```bash
studium projeto novo "Protocolos de consenso" --natureza dissertacao --entrega 30/09/2027 --marcos
studium agenda nova Reunião de orientação 23/12 14h -p protocolos-de-consenso
studium agenda lista
studium agenda adia 3f2a1 +7d
studium nota nova "Relógios lógicos" --modelo fichamento --abrir
studium busca "sincronização"
studium versao registra "Primeira versão enviada à orientação"
studium protocolos-de-consenso    # abre o projeto; Tab completa o nome
studium ir agenda                 # abre a interface já no painel
studium ir metodologia            # ou no item mais próximo do que você escreveu
studium ir                        # abre com o lançador pronto para digitar
studium ajuda
```

Para chamar o lançador com `Ctrl+O` em qualquer ponto do shell:

```bash
bind -x '"\C-o": studium ir'         # ~/.bashrc
bindkey -s '^o' 'studium ir\n'       # ~/.zshrc
```

Dentro do diretório de um projeto, `-p` é dispensável. Toda listagem aceita `--json`; em um pipe, a saída vem separada por tabulação.

Completar com Tab: o bash e o fish são configurados na instalação. No zsh, acrescente ao `~/.zshrc`, depois de `compinit`:

```zsh
eval "$(studium completar zsh)"
```

### Versões

Cada projeto é um repositório Git local. Criar, editar e agendar pelo Studium registra uma versão com descrição; o que você altera por fora aparece como "não registrado" até que tecle `v`. Em Versões, `Enter` mostra o que mudou e `r` recupera um arquivo. O estado anterior é registrado antes, e nada se perde. Para registrar só quando quiser: `studium config define versoes manual`.

Arquivos acima de 20 MB ficam fora do registro automático, e o Studium avisa.

## Notae

![Catálogo de notas](docs/telas/stu120-notae.svg)

A partir de 0.4.0, o catálogo de notas pertence ao projeto. Use `N` na ficha de uma referência ou numa entrada da agenda para criar uma nota vinculada. No catálogo Notae, `F2` cria, `f` abre a ficha, `b` filtra, `H` mostra a linha do tempo, `T` a agenda vinculada e `D` o diário de hoje. A tecla `F1` abre o guia contextual de cada tela. A escrita ocorre no editor escolhido.

```bash
studium notae nova "Resultados preliminares" --id resultados --tipo tecnica --formato org --etiquetas "CAN FD, método" -p tcc
studium notae edita resultados -p tcc
studium notae tarefa resultados "Revisar medições" --data 2027-04-01 --prazo -p tcc
studium notae diario -p tcc
studium notae lista --tipo tecnica --etiqueta CAN -p tcc
```

Citações, tabelas, fórmulas e código são trechos de autoria do pesquisador, em arquivos separados. Insira a chamada `{{notae:resultados}}` numa linha isolada de um manuscrito Org. `studium notae compila Scriptorium/manuscrito.org -p tcc` gera uma nova cópia do texto em `Scriptorium/Exportacoes/`, sem executar código nem mudar o manuscrito. Use o mesmo formato na nota e no manuscrito.

Leia [o guia do Notae](docs/NOTAE.md) para os 17 tipos, as opções de vínculo, as instruções de expansão e as limitações.


## Editores

```bash
studium editor estado
studium editor instala todos       # ou: emacs, vim, nvim
studium editor remove todos
```

Aberto pelo Studium, o editor já vem integrado, mesmo sem instalação. Instalada, a integração funciona também quando você abre um documento por conta própria. Ela só age em arquivos de projetos; nos demais, nada muda.

| Vim e Neovim | Emacs | Ação |
|---|---|---|
| `\si` `:StudiumIr` | `C-c s i` | Abrir documento ou tarefa pelo nome |
| `\sn` `:StudiumNota` | `C-c s n` | Novo documento |
| `\sa` `:StudiumAgenda` | `C-c s a` | Agendar em uma linha |
| | `C-c s A` | Agenda do Org para o projeto; com `C-u`, para todos |
| `\sb` `:StudiumBusca` | `C-c s b` | Buscar no projeto |
| `\sv` `:StudiumVersao` | `C-c s v` | Registrar versão |
| `\st` | `C-c s t` | Concluir ou reabrir |
| `\sd` | `C-c s d` | Escrever ou trocar uma data |
| `C-x C-o` | `M-TAB` | Completar citação depois de `[cite:@` |
| `\ss` | `C-c s s` | Voltar ao painel |

Ao lado de cada data em aberto aparece quanto falta: *em 3 dias*, *há 2 dias*. O tema `studium` só é aplicado quando o editor foi aberto pelo painel e você não usa outro. Detalhes: `:help studium`, `:checkhealth studium` e `M-x customize-group RET studium`.

Quem não usa o `package.el` do Emacs (Doom, straight) pode carregar a integração com:

```elisp
(add-to-list 'load-path "~/.local/share/studium/editors/emacs")
(require 'studium)
```

Esse diretório é criado na primeira vez que o Studium abre o Emacs sem a integração instalada.

## Organização dos arquivos

```text
Studium/
├── .studium/config.json
├── Templates/                     modelos em Org, editáveis
├── Bibliotheca/referencias.bib    biblioteca compartilhada
└── Proiecta/tcc/
    ├── project.json               ficha do projeto
    ├── projeto.org                documento principal
    ├── Bibliotheca/               referências, fichamentos e anexos
    ├── Notae/                     notas de estudo
    ├── Investigatio/              hipóteses, experimentos e dados
    ├── Scriptorium/               textos em redação
    ├── Memoria/                   revisão de conceitos
    ├── Agenda/agenda.org          prazos e compromissos, no formato do Org
    └── Praesentatio/              relatórios, apresentações e defesa
```

**Privacidade.** O Studium não usa a rede. A marca `private` nos documentos é informativa: não é criptografia nem controle de acesso. Não envie o espaço de trabalho inteiro a um repositório público, e mantenha uma cópia de segurança em outro lugar: o histórico local não a substitui.

## Configuração

Pela interface (`c` na tela inicial) ou com `studium config define <chave> <valor>`:

| Chave | Valores |
|---|---|
| `autor`, `instituicao`, `programa` | preenchem os próximos projetos |
| `editor` | `nvim`, `vim`, `"emacs -nw"`; vazio detecta |
| `versoes` | `automatico`, `manual` |
| `semana` | `segunda`, `domingo` |
| `rodape` | `funcao` (F1, F2), `letras` |
| `cor` | `auto`, `24bit`, `256`, `16`, `mono` |
| `fundo` | `studium`, `terminal` (mantém a transparência) |
| `mouse` | `sim`, `não` |

Variáveis de ambiente: `STUDIUM_HOME` (espaço de trabalho), `STUDIUM_EDITOR`, `STUDIUM_PROJETO`, `NO_COLOR`.

## Alcance desta versão

| Módulo | Disponível |
|---|---|
| Bibliotheca | Catálogo versionado, fontes locais e web, histórico, retirada reversível, duplicatas, etiquetas, notas e ensaios vinculados; BibTeX, BibLaTeX, RIS e CSL |
| Notae | Catálogo, notas tipadas, etiquetas, vínculos, diário, tarefas e chamadas no manuscrito |
| Investigatio | Objetivos, hipóteses, experimentos executáveis, resultados e diário científico |
| Scriptorium | Redação, composição, biblioteca, transcrição e exportação |
| Memoria | Modelo de revisão; a repetição espaçada ainda não existe |
| Agenda | Calendário, régua, marcos propostos, tarefas, reuniões e notas em Org |
| Praesentatio | Rascunhos privados; a exportação seletiva ainda não existe |

Fontes não textuais na Bibliotheca são abertas pelo aplicativo associado no sistema (xdg-open); não há leitor PDF interno.

## Desenvolvimento

```bash
cmake -S . -B build && cmake --build build -j
ctest --test-dir build --output-on-failure
bash tools/demo.sh /tmp/demo build/studium                                # projeto de demonstração
STUDIUM_AGORA=2027-03-22T13:42 build/studium --root /tmp/demo             # na data da demonstração
```

- [Guia de design](docs/DESIGN.md): leitura obrigatória antes de alterar ou criar telas.
- [Arquitetura e roteiro](docs/ARCHITECTURE.md).
- [Instruções para IAs](AGENTS.md).

### Notae 0.4.1: rastreabilidade e rigor

Na ficha, S classifica a certeza (hipótese, em verificação, confirmado, refutado, especulação), B/E ancoram/abrem evidências, K/W preservam e consultam versões, J registra decisões e X/O preparam execução ou consulta a resultados isolados. Alt+n captura rapidamente no painel de projeto atual. I no catálogo cria índice vivo. `notae espelha`, `notae verifica` e `notae sincroniza` mantêm derivados de manuscritos rastreáveis; o original não é sobrescrito. `--rigor` exige notas confirmadas. A execução Python/R e renderização LaTeX são opcionais, exigem Bubblewrap funcional e não possuem fallback sem isolamento. Consulte o [guia Notae](docs/NOTAE.md) para exemplos e limites.

### Scriptorium

Ver [guia de redação e transcrição](docs/SCRIPTORIUM.md).

### Investigatio e publicação

Consulte [Investigatio](docs/INVESTIGATIO.md) para o ciclo experimental e a reprodução, e [Scriptorium](docs/SCRIPTORIUM.md) para composição, inserção de materiais e exportação. F1 abre o guia de cada painel. Em projetos existentes, os novos arquivos são criados apenas quando utilizados.
