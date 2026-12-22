# Guia de design do Studium

Versão 1, atualizada para o Studium 0.4.0. Vale para toda tela, comando, mensagem e integração do projeto, escritos por pessoas ou por IAs.

![Visão geral do projeto](telas/stu100-visao-geral.svg)

**Como usar.** Leia as seções 1 a 5 antes de desenhar qualquer coisa. Para criar uma sub-aplicação, siga a seção 9, que tem o passo a passo. Antes de entregar, passe pela seção 13. Quando este guia não responder a uma dúvida, a tela STU100 e o arquivo `src/panels/_modelo.cpp` são a referência.

**O que tem força de regra.** "Sempre" e "nunca" são regras. As que podem ser verificadas por programa estão em `tests/test_design.cpp`, e o teste cita a seção que protege. Para mudar uma regra, mude o guia, o código e o teste na mesma alteração.

1. [Caráter](#1-caráter)
2. [Referências](#2-referências)
3. [Cor](#3-cor)
4. [Sinais](#4-sinais)
5. [Moldura e grade](#5-moldura-e-grade)
6. [Componentes](#6-componentes)
7. [Texto](#7-texto)
8. [Interação](#8-interação)
9. [Como criar uma sub-aplicação](#9-como-criar-uma-sub-aplicação)
10. [Desempenho](#10-desempenho)
11. [Terminais e acessibilidade](#11-terminais-e-acessibilidade)
12. [Editores](#12-editores)
13. [Verificação antes de entregar](#13-verificação-antes-de-entregar)
14. [Decisões registradas](#14-decisões-registradas)

---

## 1. Caráter

O Studium é um **terminal institucional**: parece o sistema de uma biblioteca, de um laboratório ou de um arquivo, no qual cada campo tem lugar fixo e nada está ali para agradar. O comportamento é atual: responde no mesmo instante, encontra qualquer coisa pelo nome e se atualiza sozinho quando um arquivo muda.

A forma é institucional. O comportamento é moderno. Se um dos dois faltar, a tela está errada.

### Princípios

1. **O conteúdo da pesquisa é o assunto.** O programa fala o mínimo sobre si mesmo. Título, pergunta, prazo e agenda vêm antes de versão, caminho e configuração.
2. **Tudo tem lugar fixo.** Código no alto à esquerda, título no centro, data à direita, comando e teclas embaixo. Quem aprendeu uma tela sabe usar todas.
3. **Destaque é escasso.** Se tudo chama atenção, nada chama. Amarelo diz onde estou e que dia é hoje; vermelho, o que não espera. Nenhum dos dois enfeita.
4. **A tela mostra fatos.** Datas, quantidades, nomes, situações. Nunca adjetivos, incentivos ou decoração.
5. **O teclado basta.** Toda ação tem tecla, comando e, quando altera dados, forma equivalente no shell.
6. **Nada se perde.** Operação destrutiva espera confirmação na própria linha, e toda alteração vira uma versão recuperável.
7. **Instantâneo.** Se a pessoa percebe a espera, há um defeito.

### O que fazia a versão 0.1.1 parecer amadora

| O que se via | Causa | Regra que corrige |
|---|---|---|
| Dezesseis teclas `[a]` `[o]` `[e]` em amarelo negrito na mesma tela | Destaque aplicado ao que é fixo | Teclas em tinta neutra; amarelo só para o foco (3.2) |
| Caixa arredondada dourada sobre fundo escurecido | Janela modal da web transposta para o terminal | Não há janelas: formulário é um painel (5.4) |
| Menu pequeno em uma tela quase vazia | Tela inicial sem informação | A tela inicial mostra projetos e prazos (1, princípio 1) |
| "8 item(ns)" | Texto escrito para o programa, não para o leitor | `text::count()` flexiona sempre (7.2) |
| Lista de módulos repetida em três lugares | Falta de hierarquia | Cada informação aparece uma vez (5.3) |
| Nomes em latim sem explicação | Ornamento | Nome latino sempre com o que contém, em português (7.4) |

### O que o Studium nunca faz

Estas são as formas comuns de cair na caricatura:

- logotipo em arte ASCII, tela de abertura, mensagem de boas-vindas;
- verde fosforescente, linhas de varredura, cintilação ou qualquer imitação de monitor antigo;
- texto que finge ser máquina: "SYSTEM READY", "ACCESS GRANTED", barras de carregamento falsas;
- emoji, ícones de fontes especiais (Nerd Fonts), setas decorativas;
- animação, transição, cursor piscando por estilo, som;
- ponto de exclamação, elogio, frase motivacional, sequência de dias, pontuação ou medalha.

---

## 2. Referências

De cada sistema adotamos uma ideia e recusamos outra. Ao buscar inspiração, volte a esta tabela antes de copiar.

| Referência | O que adotamos | O que recusamos |
|---|---|---|
| IBM 3270 e ISPF | Painel numerado, campos com pontilhado, coluna `Op`, `Comando ===>`, teclas de função, salto direto `=160` | Tudo em maiúsculas, mensagens em código, campos sem explicação |
| k9s | Navegar pelo nome com `:`, estado vivo na tela, tabela como centro | Cabeçalho com logotipo, muitas cores por linha |
| Midnight Commander | Linha de comando sempre presente, rodapé de teclas, lista de arquivos legível | Fundo azul, dois painéis obrigatórios, caixas com sombra |
| ctop | Uma linha por item, medidor fino, cabeçalho enxuto | Gráficos sem unidade |
| Vim e Neovim | Teclas de movimento, linha de estado, comando com completar | Modos que mudam o significado de tudo |
| Emacs | `C-n`, `C-p`, `C-g`, `M-x`, minibuffer que explica o que espera | Atalhos longos como único caminho |
| eDEX-UI | Densidade: tudo que importa visível ao mesmo tempo | Molduras luminosas, animação, som, telemetria decorativa |

---

## 3. Cor

### 3.1 Tokens

A paleta é o Gruvbox escuro de contraste alto. **As cores existem em um só lugar**, `src/ui/theme.cpp`. Um painel escolhe um significado (`Ink::Label`), nunca uma cor. A API de desenho não aceita RGB.

| Token | `Ink` | Cor | 256 | Contraste | Uso |
|---|---|---|---|---|---|
| `tela` | `Canvas` | #1d2021 | 234 | | Fundo de tudo |
| `faixa` | `Band` | #282828 | 235 | | Linha de estado e lista do lançador |
| `campo` | `Field` | #32302f | 236 | | Campo que está sendo preenchido |
| `selecao` | `Selected` | #3c3836 | 237 | | Linha atual |
| `fio` | `Trace` | #504945 | 239 | 1,9 | Fios |
| `tenue` | `Faint` | #665c54 | 241 | 2,5 | Pontilhado, `____`, dias fora do projeto |
| `discreto` | `Muted` | #928374 | 245 | 4,5 | Metadados: tamanho, dica, cabeçalho de coluna |
| `rotulo` | `Label` | #a89984 | 246 | 5,9 | Rótulo de campo, título de seção, dado secundário |
| `texto` | `Text` | #ebdbb2 | 223 | 12,0 | Valores e conteúdo |
| `forte` | `Strong` | #fbf1c7 | 229 | 14,5 | Título do painel, título do projeto, campo ativo |
| `foco` | `Focus` | #fabd2f | 214 | 9,7 | Aqui e agora |
| `vinculo` | `Link` | #83a598 | 109 | 6,1 | O que se abre: identificador, módulo, caminho |
| `registro` | `Record` | #8ec07c | 108 | 7,8 | O que foi feito: versões e volume de mudanças |
| `concluido` | `Good` | #b8bb26 | 142 | 7,9 | Concluído, gravado, linha acrescentada |
| `atencao` | `Warn` | #fe8019 | 208 | 6,5 | Marco, prazo em até sete dias, trabalho não registrado |
| `prazo` | `Alert` | #fb4934 | 167 | 4,8 | Entrega final, atraso, erro, linha removida |
| `citacao` | `Cite` | #d3869b | 175 | 6,0 | Referências e chaves de citação |

O contraste é medido sobre `tela`. `fio` e `tenue` não chegam ao mínimo de leitura (4,5) e por isso **nunca carregam informação**.

### 3.2 Regras

1. **Nove décimos da tela em tinta neutra.** Ao olhar de longe, a tela é cinza e creme, com poucos pontos de cor.
2. **Uma cor, um significado.** Se um elemento novo não cabe em nenhum significado da tabela, ele é neutro. Não se cria cor para distinguir módulos.
3. **Amarelo é aqui e agora:** a zona ativa, a coluna `Op` da linha atual, o cursor, o dia de hoje. Nada mais. Uma tecla no rodapé não é foco.
4. **Vermelho é o que não espera:** a entrega final, o que atrasou, o que falhou. A cor fica no item, nunca na contagem: no título da agenda, "1 atrasada" é neutro; na linha, "atrasada 3 dias" é vermelho.
5. **Cor nunca informa sozinha.** Atraso é vermelho e também está escrito: "atrasada 3 dias". A tela em preto e branco precisa continuar completa.
6. **Cor viva como fundo, só no calendário:** cursor (amarelo) e dia da entrega (vermelho). Nas demais telas, o fundo é uma das quatro superfícies.
7. **À esquerda o plano, à direita o registro.** Laranja, azul e vermelho falam do que está previsto; verde-água fala do que foi feito. Vale dentro de cada dia do calendário e na tela STU162 (Planejado, Realizado).

### 3.3 Situação e tinta

| Situação | Texto | Tinta |
|---|---|---|
| Atrasada | `atrasada 3 dias`; em coluna estreita, `atraso 3 d` | `Alert` |
| Vence hoje | `hoje` | `Focus` |
| Vence em até 7 dias | `em 4 dias` | `Warn` |
| Vence depois | `em 46 dias` | `Label` |
| Entrega final, em qualquer data | `em 100 dias` | `Alert` |
| Prazo do projeto (STU000, STU100) | `100 dias` | `Text`; a 45 dias, `Warn`; a 14, `Alert` |
| Concluída | `concluída` | `Good`, com o restante da linha em `Muted` |
| Não registrado | `1 arquivo não registrado` | `Warn` |
| Ausente | `—` | `Faint` |

Use `ui::situation(entry, today)` e `ui::deadline_ink(days)`. Não reescreva esta lógica em um painel.

---

## 4. Sinais

O conjunto é fechado. Cada sinal tem um substituto ASCII da mesma largura, usado no console do Linux e em terminais sem UTF-8.

| Sinal | ASCII | Significado | Em `glyphs()` |
|---|---|---|---|
| `■` | `#` | Entrega final | `delivery` |
| `◆` | `*` | Marco do cronograma | `milestone` |
| `●` | `o` | Tarefa, reunião ou evento | `entry` |
| `○` | `.` | Nota em uma data | `note` |
| `▁▂▃▄▅▆▇█` | `..::==%%` | Volume de mudanças no dia | `volume[0..7]` |
| `▲` | `^` | Hoje, sob a régua | `today` |
| `─` | `-` | Fio | `rule` |
| `━` | `=` | Parte decorrida de um medidor | `heavy` |
| `├ ┼ ┴` | `\| + '` | Início, mês e semana na régua | `start`, `major`, `tick` |
| `│` | `\|` | Margem de citação e de código | `bar` |
| `·` | `-` | Separador entre metadados | `dot` |
| `—` | `-` | Valor ausente | `dash` |
| `−` | `-` | Linhas removidas | `minus` |

Regras:

- Um sinal significa a mesma coisa no calendário, na régua, nas tabelas e na ajuda. Use `ui::kind_glyph()` e `ui::entry_ink()`, que já troca a tinta quando a entrada atrasa ou é concluída.
- O sinal acompanha uma palavra na primeira vez que aparece na tela. Em STU100, `■` está ao lado de "Entrega final", e por isso dispensa legenda.
- Para acrescentar um sinal: ele precisa existir na DejaVu Sans Mono, ocupar uma coluna, ter substituto ASCII e entrar nesta tabela.

---

## 5. Moldura e grade

### 5.1 A moldura

Toda tela tem a mesma moldura, desenhada por `App`. **Um painel recebe só o corpo e não consegue desenhar fora dele.**

```text
linha 0      STU100  tcc              VISÃO GERAL DO PROJETO         seg 22/03/2027  13:42   cabeçalho
linha 1      ──────────────────────────────────────────────────────────────────────────────   fio
             (uma linha em branco, em janelas de 32 linhas ou mais)
             corpo do painel
             (uma linha em branco, em janelas de 32 linhas ou mais)
linha h-4    22/03/2027, segunda-feira, hoje.                                                 mensagem
linha h-3    Comando ===> ________________________________________________________________    comando
linha h-2    F1=Ajuda  F2=Agendar  F3=Fechar  F4=Editar  F5=Calendário                        teclas
linha h-1    tcc   main   1 arquivo não registrado                        CALENDÁRIO 22/03   estado
```

| Zona | Conteúdo | Tinta |
|---|---|---|
| Código | `STU` e três algarismos (8.3) | `Muted` |
| Projeto | Identificador do projeto aberto | `Link` |
| Título | Nome do painel, em maiúsculas, centralizado | `Strong` negrito |
| Data | Dia da semana, data e hora | `Label` |
| Mensagem | Resultado da última ação; sem ação, a dica do campo ou o resumo da linha atual | tom da mensagem, ou `Muted` |
| Comando | `Comando ===>` | `Muted`; ativo, seta em `Focus` |
| Teclas | `F1=Ajuda`, nesta grafia, separadas por dois espaços | tecla em `Text`, rótulo em `Label` |
| Estado | Projeto, ramo, trabalho não registrado; à direita, zona e posição | sobre `faixa` |

### 5.2 Medidas

- Margem lateral: 2 colunas. É da moldura; o corpo começa em `(0, 0)`.
- Entre colunas de texto: 4 ou 5 colunas em janelas de 100 ou mais; 3 nas menores.
- Entre colunas de tabela: 2 colunas.
- Entre blocos: 1 linha em branco. Nunca duas.
- Medida de leitura: 92 colunas. Texto corrido não passa disso, por maior que seja a janela.
- Rótulo de campo: 16 colunas em telas de consulta, 22 em formulários, 13 em janelas estreitas.

### 5.3 Hierarquia

Do mais forte para o mais discreto:

1. título do projeto ou do documento: `Strong`, negrito, uma linha;
2. título de seção: maiúsculas, negrito, `Label`, seguido de fio até a borda; na zona ativa, `Focus`;
3. valor: `Text`;
4. rótulo, dado secundário: `Label`;
5. metadado, dica, cabeçalho de coluna: `Muted`.

**Contagem, estado e metadado aparecem uma vez por tela.** O que já está no cabeçalho ou na linha de estado não se repete no corpo, salvo na tela que trata daquilo: a contagem de arquivos não registrados fica na linha de estado, e a lista deles, só em STU180. Um compromisso pode aparecer na régua, no calendário e na agenda, porque cada um responde a uma pergunta: em que ponto do projeto, em que dia, o que é.

### 5.4 Sem caixas e sem janelas

- Blocos se separam por espaço e por um fio horizontal. **Nunca** por molduras fechadas.
- Não existe janela modal. Formulário, confirmação e escolha acontecem em um painel próprio, na coluna `Op` ou na linha de comando.
- A única superfície que se sobrepõe é a lista do lançador, presa à linha de comando.

### 5.5 Tamanhos de janela

Projete para 80×24, 100×30 e 120×36, nesta ordem. Acima disso, use o espaço para mostrar **mais dados**, nunca para aumentar os mesmos.

| Janela | O que muda |
|---|---|
| menor que 72×20 | Aviso com o tamanho necessário |
| 80×24 | Régua sai; módulos em duas colunas; agenda com data curta, colorida pela situação |
| 100×30 | Régua entra; ficha com três linhas |
| 120×36 | Tela de referência: respiro acima e abaixo do corpo, módulos com descrição |
| 134 colunas ou mais | Leitura rápida ao lado da lista de documentos |
| 154 colunas ou mais | Segundo mês no calendário |
| 42 linhas ou mais | Resumo, área e palavras-chave na ficha |
| 46 linhas ou mais | Documentos recentes; listas mais longas |

`ui::distribute()` reparte a altura: cada bloco declara mínimo, ideal e prioridade, e os menos importantes saem primeiro. Em tabelas, a prioridade de cada coluna faz o mesmo com a largura.

### 5.6 Tipografia

O terminal tem uma fonte e um corpo. A hierarquia vem de cinco recursos, cada um com uso definido:

| Recurso | Uso | Nunca |
|---|---|---|
| MAIÚSCULAS | Título de painel e de seção, zona na linha de estado | Frases, rótulos, avisos |
| **Negrito** | Títulos, entrega final, dia de hoje, operação pendente | Frase de corpo; dois valores na mesma ficha |
| *Itálico* | Pergunta de pesquisa, estado vazio, itálico do próprio documento | Ênfase |
| Sublinhado | Vínculo em texto corrido | Título, tecla |
| `____` | Posições vazias de um campo | Enfeite |

Texto alinha à esquerda; números e quantidades, à direita. Texto da pessoa que não cabe é cortado com `…`. Texto composto pelo programa perde partes inteiras, com `text::fit()`: "100 dias, 14 semanas" vira "100 dias".

Fontes recomendadas a quem perguntar: IBM Plex Mono, JetBrains Mono, Iosevka, Terminus ou 3270. O Studium não depende de nenhuma.

---

## 6. Componentes

Use os componentes de `src/ui`. Desenhar à mão algo que já existe é erro, mesmo que o resultado pareça igual.

### 6.1 Seção: `ui::section`

```text
AGENDA ────────────────────────────── 9 abertas, 1 atrasada
```

Título à esquerda, fio, e à direita a contagem do que a seção lista, sempre em tinta neutra (3.2, regra 4). Se não couber, ela perde partes inteiras, da esquerda para a direita ("1 atrasada"); nunca é cortada no meio. Na zona ativa o título fica amarelo; é assim que se sabe onde o teclado age.

```cpp
ui::section(a, 0, 2, a.w(), "FILA DE REVISÃO", text::count(n, "conceito", "conceitos"), zone_ == Fila);
```

### 6.2 Campo: `ui::field`

```text
Natureza  . . . : Trabalho de conclusão de curso
Prazo . . . . . : 100 dias, 14 semanas
Instituição . . : —
```

O pontilhado se conta a partir dos dois-pontos, de modo que os pontos de linhas vizinhas se alinham na vertical. Campo vazio mostra `—`, nunca some: a ausência também é informação.

### 6.3 Tabela: `ui::Table`

```text
Op     Data        Assunto                     Situação
__  ●  19/03/2027  Comprar transceptores       atrasada 3 dias
d_  ●  24/03/2027  Reunião de orientação       em 2 dias
__  ◆  01/04/2027  Metodologia definida        em 10 dias
```

- A primeira coluna é `Op`. Nela se digita a letra da operação (8.2).
- A linha atual recebe `selecao` de ponta a ponta, e só na zona ativa.
- Cada coluna declara uma prioridade de saída. A que identifica o item nunca sai.
- A coluna que repetiria o título do painel ou a linha de mensagem é ocultada (`hidden`): em STU162, a data; ao lado da leitura rápida, o nome do arquivo.
- Sem linhas, a tabela diz o fato e o próximo passo: "Nada agendado. Tecle n para agendar."
- Sem linhas de grade, sem zebra, sem ordenar por cor.

#### Estado reversível de um registro

`ui::Table` aceita `kStrike` nos valores de um registro retirado, renderizado por SGR 9 ou decoração SVG. O texto explícito “retirada” permanece legível em terminais que não renderizam o atributo. Use a coluna Op: d e r são operações confirmadas por Enter. Não se apagam dados. A opção h alterna sua visibilidade.

### 6.4 Calendário: `ui::calendar`

```text
MARÇO 2027 ────────────────────────────────
     seg  ter  qua  qui  sex  sáb  dom
S11  15   16▁  17   18▃ ●19▂  20   21
S12 ○22▁  23  ●24   25  ●26   27   28
```

Cada dia ocupa cinco colunas: **sinal do que está planejado, número, volume do que foi feito**. Um dia mostra só o sinal mais importante, na ordem entrega, marco, reunião, tarefa, evento, nota. O número da semana segue a ISO 8601. Dias antes do início e depois da entrega ficam em `tenue`: o tempo do projeto é finito, e a tela mostra isso.

O volume usa oito níveis, por linhas alteradas: 1, 6, 16, 41, 91, 181, 361 e 721 ou mais.

### 6.5 Régua: `ui::ruler`

```text
fev 2027            mar                   abr                  mai                   jun
├────┴────┴────┴────┼────┴◆───┴─●──┴●●─┴──◆─┴────┴────┴────┴───┼┴──◆─┴──◆─┴────┴────◆┼───┴────◆────┴────┴■
                          10/03    ▲ hoje                          Experimentos concluídos  Entrega do TCC
```

É a assinatura visual do Studium: a vida do projeto em uma linha graduada, do início à entrega. A parte decorrida é mais clara que a restante, e por isso a régua também mede o progresso. Os nomes vão primeiro para a entrega, depois para o que vem pela frente; o que não cabe vira data ou some.

Use-a onde o tempo do projeto inteiro importa: STU001, STU100, STU160. Não a use como enfeite de cabeçalho.

### 6.6 Medidor: `ui::gauge`

`━━━━━━━━────────────`, fino, sem número dentro, sempre ao lado do valor que ele representa. Acima de 85 % passa a `Warn` quando mede tempo.

### 6.7 Formulário: `ui::Form`

![Novo projeto](telas/stu001-novo-projeto.svg)

- É um painel inteiro, com seções. Nunca uma janela.
- A linha `____` mostra o tamanho esperado da resposta. Em repouso, o campo mostra o começo do texto, e `…` avisa que há mais.
- O campo atual tem rótulo amarelo e fundo `campo`; a explicação dele aparece na linha de mensagem.
- Datas e identificadores mostram, ao lado e **durante a digitação**, como foram entendidos: `30 set` vira `30/09/2027, quinta-feira, 192 dias`.
- O que se deduz de um campo preenche os outros, à vista: em STU161, digitar `Reunião com a banca 26/03 14h` já define tipo, data e hora. Um campo alterado à mão deixa de acompanhar.
- O erro aparece ao lado do campo, em `Alert`, e o cursor vai até ele.
- Pergunte pouco. Só o indispensável é obrigatório, e o texto de ajuda diz isso.
- O texto de ajuda de um campo cabe inteiro em 80 colunas: no máximo 76 caracteres.

### 6.8 Texto rolável: `ui::Pager`

Leitor, ajuda e comparação de versões. Títulos numerados como em um trabalho acadêmico (1, 1.1), no máximo 92 colunas, citações em `Cite`.

`ui::field_lines` compõe campos roláveis com a mesma coluna de líderes e valores usada em `ui::field`; a linha seguinte conserva o recuo. É usado na ficha bibliográfica.

### 6.9 Lançador

![Lançador de comandos](telas/lancador.svg)

A lista abre para cima, presa à linha `Comando ===>`. Cada linha tem tipo, nome e detalhe, nesta ordem. Tab completa, Enter executa, Esc fecha. A linha de mensagem mostra a sintaxe do comando que está sendo digitado.

---

## 7. Texto

### 7.1 Voz

Impessoal, exata, em português do Brasil. O tom é o de um bom regulamento de biblioteca: claro, breve, sem intimidade e sem rispidez.

- Comandos e rótulos de ação no infinitivo: "Registrar versão", "Agendar". Instrução ao leitor no imperativo: "Tecle n para agendar."
- Sem primeira pessoa, sem "por favor", sem "ops", sem exclamação.
- Sem adjetivo sobre o próprio programa ou sobre o desempenho da pessoa.

### 7.2 Formas

| Elemento | Forma | Exemplo |
|---|---|---|
| Data em tabela e campo | `dd/mm/aaaa` | `24/03/2027` |
| Data em espaço curto | `dd/mm` | `24/03` |
| Data em arquivo, JSON e Org | ISO 8601 | `2027-03-24` |
| Hora | 24 horas | `14:00` |
| Momento recente | relativo e hora | `hoje 11:20`, `ontem 22:03`, `18/03 22:30` |
| Duração | dias; a partir de 14, também semanas | `100 dias, 14 semanas` |
| Milhar e decimal | ponto e vírgula | `4.210 palavras`, `1,2 kB` |
| Quantidade | flexionada, com `text::count()` | `1 documento`, `7 documentos` |
| Mudança | acréscimo e remoção | `+22 −0` |

Nunca escreva "item(ns)" ou "arquivo(s)".

### 7.3 Mensagens

Uma frase com o que aconteceu; se for o caso, outra com o que fazer. Sempre com o nome da coisa.

| Em vez de | Escreva |
|---|---|
| Sucesso! | `Concluída: Reunião de orientação.` |
| Erro ao salvar | `Não foi possível gravar ~/Studium/…/agenda.org: disco cheio.` |
| Data inválida | `Data não reconhecida: 30/02. Exemplos: 30/06/2027, 30 jun, sexta, +10d, +3s` |
| Tem certeza que deseja excluir? | `1 operação pendente. Enter executa, Esc desfaz.` |
| Nenhum resultado encontrado :( | `Nenhuma ocorrência.` |

No shell, o erro vai para a saída de erro com o prefixo `studium:` e código de saída 1.

### 7.4 Nomes

Os módulos têm nome latino, que é também o diretório no disco: Bibliotheca, Notae, Investigatio, Scriptorium, Memoria, Agenda, Praesentatio. **O nome latino nunca aparece sem dizer o que contém**, em português, na mesma linha ou na primeira seção da tela. Não crie outros termos em latim: comandos, seções e mensagens são em português.

| Use | Não use |
|---|---|
| versão, registrar versão | commit, snapshot, salvar versão |
| não registrado | dirty, modificado, uncommitted |
| entrega final | deadline, due date |
| marco | milestone |
| agendar, entrada | criar task, to-do |
| painel | tela modal, view, página |
| espaço de trabalho | workspace |
| ficha | metadados, settings do projeto |

---

## 8. Interação

### 8.1 Teclas

As teclas de função têm o mesmo significado em todos os painéis. Cada uma tem uma letra equivalente, porque alguns terminais capturam F1 e F10.

| Tecla | Letra | Emacs | Ação |
|---|---|---|---|
| F1 | `?` | | Ajuda, começando pelas teclas da tela atual |
| F2 | `n` | | Criar o que a tela contém |
| F3 | `q`, Esc | `C-g` | Voltar |
| F4 | `e` | | Editar no Emacs, Vim ou Neovim |
| F5 | `6` | | Calendário |
| F6 | `v` | | Registrar versão |
| F7, F8 | | `M-v`, `C-v` | Página acima, página abaixo |
| F9 | `/` | | Buscar no projeto |
| | `:` | `M-x` | Linha de comando |
| | `j` `k` | `C-n` `C-p` | Próxima linha, linha anterior |
| | `g` `G` | | Primeira, última |
| Tab | | | Próxima zona |
| Enter | | | Abrir; ou executar as operações pendentes |
| Espaço | | | Marcar a linha |
| | `0` a `7` | | Visão geral e módulos |
| | `[` `]` | | Mês, ou dia, anterior e próximo |
| | `t` | | Hoje |

- F7 e F8 percorrem o que a zona mostra em páginas: linhas em uma tabela, meses no calendário, dias em STU162.
- Um painel pode acrescentar letras. **Nunca** pode mudar o significado das que estão acima.
- O rodapé mostra só o que funciona agora, com F1 e F3 (ou Esc) sempre presentes.
- Em um campo de texto, letras escrevem. Valem as teclas de edição do Emacs: `C-a`, `C-e`, `C-w`, `C-k`, `C-u`, `M-b`, `M-f`.

### 8.2 Operações na linha

A coluna `Op` vem do ISPF e substitui os menus e as janelas de confirmação.

- **Operação inofensiva ou reversível** (concluir, editar, adiar): age no instante em que a letra é digitada.
- **Operação que remove ou sobrescreve** (remover, restaurar): a letra fica escrita na linha, em vermelho, e o cursor desce. Enter executa todas as pendentes; Esc desfaz todas; a mesma letra outra vez desfaz aquela.
- Espaço marca linhas; a próxima letra vale para todas as marcadas.
- A linha de mensagem sempre diz quantas operações estão pendentes.

| Letra | Operação | Confirma |
|---|---|---|
| `s` | abrir | não |
| `e` | editar | não |
| `c` | concluir ou reabrir | não |
| `a` | adiar | não |
| `f` | ficha | não |
| `r` | restaurar | sim |
| `d` | remover | sim |

Reaproveite estas letras antes de inventar outras.

### 8.3 Códigos dos painéis

Todo painel tem um endereço de três algarismos. Ele aparece no alto da tela, na ajuda, nos testes e em `=160`.

```text
STU 1 6 2
    │ │ └─ função: 0 lista, 1 criar, 2 detalhe, 3 alterar, 4 sessão de trabalho, 5 leitura
    │ └─── área: no projeto, 0 visão geral, 1 a 7 módulos, 8 versões, 9 busca
    └───── contexto: 0 espaço de trabalho, 1 projeto
```

| Código | Painel | Código | Painel |
|---|---|---|---|
| STU000 | Início | STU110 a STU170 | Módulos 1 a 7 |
| STU001 | Novo projeto | STU1m1 | Novo documento do módulo m |
| STU020 | Configurações | STU1m5 | Leitura de um documento do módulo m |
| STU021 | Primeira configuração | STU160 | Agenda |
| STU090 | Ajuda | STU161, STU163 | Novo agendamento, alterar |
| STU100 | Visão geral | STU162 | Um dia |
| STU103 | Ficha do projeto | STU180, STU182 | Versões, uma versão |
| STU105 | Leitura de projeto.org | STU190 | Busca |

Todo código que aparece no alto da tela pode ser digitado. Quando o painel mostra uma só coisa, abre a mais natural: `=162`, o dia de hoje; `=182`, a versão mais recente; `=145`, o texto alterado por último em Scriptorium.

A Bibliotheca utiliza STU110 (catálogo), STU111 (cadastro), STU112 (ficha), STU113 (alteração), STU114 (histórico), STU115 (leitura textual da fonte, já existente) e STU116 (estilos CSL) e STU117 (auditoria). O código da ficha/alteração/histórico sem chave abre o primeiro registro aplicável. Na versão 0.3.1, STU110 mantém a tabela e o filtro em uma linha: `b` permite condições separadas por ponto e vírgula; `D` importa DOI, `i` importa biblioteca e `p` importa PDF. STU112 usa `D` para completar campos e `p` para extrair do PDF associado. `g` e `G` continuam navegando. Na 0.3.2, `I` importa/completa por identificador exato, `L` define leitura manual, `A` abre STU117 e `O`/`U` na ficha consultam/abrem localização de acesso aberto. STU117 utiliza a mesma Table, campos e seção, sem alteração automática de dados. Todos os painéis possuem guia contextual. Os estados “sem fonte” e “retirada” são textuais; o campo de última consulta pode sair em larguras reduzidas, mas a ficha conserva os dados.

Investigatio: STU130 painel geral, STU131 novo objetivo/hipótese/experimento, STU132 ficha experimental e STU135 diário científico.

Scriptorium: STU140 arquivos de redação, STU141 nova seção, STU142 bibliotecas de materiais, STU143 composição principal, STU144 sessão de transcrição, STU145 leitura compilada e STU146 exportação. Por especificação desta sessão, Espaço e j avançam blocos; k recua; v conclui a folha (F6 mantém registro de versão); colchetes percorrem folhas; m alterna o formato. No leitor, c inicia transcrição no bloco ativo. Estas operações contextuais não alteram as demais telas.

Uma sub-aplicação nova ocupa a dezena do seu módulo. A sessão de revisão da Memoria, por exemplo, será STU154.

### 8.4 Linguagem de comandos

A mesma frase funciona no shell e na linha de comando:

```text
studium agenda nova Reunião de orientação 23/12 14h
Comando ===> agenda nova Reunião de orientação 23/12 14h
```

- A forma é **objeto, ação, argumentos**: `agenda nova`, `versao registra`, `nota abre`. A ação fica na terceira pessoa do presente; "novo" e "nova" criam.
- Sem acento e sem maiúscula nos nomes. Nos argumentos, acento é bem-vindo.
- Opções longas em português (`--entrega 30/06/2027`). A única curta é `-p`, de projeto.
- Toda listagem aceita `--json`. No terminal ela sai alinhada; em um pipe, separada por tabulação e sem cabeçalho.
- Um comando novo entra em `commands()`, em `src/app/commands.cpp`. A Bibliotheca registra seus comandos por `bib::commands()`, incorporados ao mesmo registro; não há segundo interpretador. A partir daí ele aparece sozinho no lançador, na ajuda e no completar do bash, zsh e fish.
- Os nomes em inglês da versão 0.1.1 (`project new`, `note list`, `search`) são sinônimos permanentes. Não os remova.

---

## 9. Como criar uma sub-aplicação

O caminho completo, do arquivo vazio ao teste. O modelo comentado é `src/panels/_modelo.cpp`.

1. **Escreva a pergunta que a tela responde.** Uma frase. "O que devo revisar hoje?" Se houver duas perguntas, são dois painéis.
2. **Escolha o código** (8.3) e o nome.
3. **Desenhe em texto, em 80 por 24**, antes de programar. Se não couber, há informação demais.
4. **Copie `_modelo.cpp`** para `src/panels/<nome>.cpp` e declare o construtor em `src/panels/panels.hpp`.
5. **Preencha os métodos**, nesta ordem:

   | Método | Responde |
   |---|---|
   | `code()`, `title()` | Onde estou? |
   | `refresh()` | Que dados mostro? Lê os arquivos; é chamado de novo quando algo muda no disco |
   | `draw(Area a)` | Como se organizam? Só desenha; nunca lê arquivo nem executa programa |
   | `key(const Key&)` | O que acontece? Devolve `false` para o que não for do painel |
   | `hints()`, `guide()` | O que posso fazer? Rodapé e ajuda |
   | `status()`, `help()` | Onde está o cursor e o que ele significa? |

6. **Toda alteração de dados é um comando.** Crie-o em `src/app/commands.cpp` e chame-o do painel com `app.execute("…")`. Assim ele existe também no shell, no lançador e nos editores. Um formulário, que já tem os valores separados, chama a mesma função de `src/core` que o comando usa e registra com `app.record()`.
7. **Registre a versão.** Depois de gravar, `record_change(context, "Módulo: o que mudou", {arquivos})`. A mensagem começa pelo módulo.
8. **Dê um endereço ao painel** em `panel_names()` e abra-o em `App::go_inside()`.
9. **Guarde os dados em texto.** Org para o que a pessoa lê, BibTeX para referências, JSON só para identificação e configuração. Se a pessoa não puder ler o arquivo sem o Studium, o formato está errado.
10. **Teste.** Acrescente a tela a `referencia_das_telas` em `tests/test_panels.cpp`, gere a referência e **leia o arquivo gerado**. Acrescente o endereço a `kAddresses` em `tests/test_design.cpp`.

Um corpo típico, em ordem: título ou ficha (até 4 linhas), uma linha em branco, seção principal com tabela, e no máximo mais uma seção.

```cpp
void draw(Area a) override {
    ui::field(a, 0, 0, 16, a.w() / 2 - 2, "Última revisão", when(last, app.today()));
    ui::section(a, 0, 2, a.w(), "FILA DE REVISÃO", text::count(n, "conceito", "conceitos"), true);
    table_.draw(a.sub(0, 3, a.w(), a.h() - 3), true, [this](int row) { table_.cursor = row; });
}
```

Para ver a tela sem abrir o terminal, em texto ou em imagem:

```bash
studium tela 154 -p tcc --tamanho 80x24
studium tela 154 -p tcc --tamanho 120x36 --formato svg > tela.svg
studium tela 100 -p tcc --teclas "tab,j,d"          # depois de algumas teclas
```

---

## 10. Desempenho

Eficiência é requisito. Os limites abaixo são testados (`orcamento_de_desempenho`), e ultrapassá-los reprova a alteração.

| Medida | Limite no teste | Medido em 0.2.0 |
|---|---|---|
| Abrir um projeto | 10 ms | 0,2 ms |
| Desenhar a visão geral, 120×36 | 4 ms | 0,1 ms |
| Responder a uma tecla | 6 ms | 0,1 ms |
| Tamanho do executável | 4 MB | 1,7 MB |

Medido em uma máquina virtual de dois núcleos. Do lado de fora, em um terminal, a primeira tela aparece em 3 a 5 ms, uma tecla é respondida em até 1 ms e o programa ocupa 4 MB. A versão em Python levava 240 ms, 13 ms e 35 MB. Parado, o Studium acorda uma vez por minuto, para o relógio.

Regras:

- `draw()` não lê arquivos, não executa programas e não ordena listas grandes. Isso é trabalho de `refresh()`. O teste `desenho_sem_disco` confere.
- O que pode demorar (Git) roda em segundo plano; a tela aparece antes e se completa depois. Enquanto isso, a tela diz "lendo versões". Sem barra de progresso.
- Só as células que mudaram são enviadas ao terminal. Não escreva direto na saída.
- Nenhuma dependência nova sem necessidade demonstrada. Hoje são: compilador de C++20 e, para versões, o Git.
- Sem consulta periódica ao disco. As mudanças chegam por `inotify`.

---

## 11. Terminais e acessibilidade

- **Cores:** 24 bits, 256, 16 ou nenhuma, reconhecidas pelo ambiente. `NO_COLOR` é respeitada; nesse caso a seleção vira vídeo reverso e nada se perde.
- **Símbolos:** no console do Linux e sem UTF-8, valem os substitutos ASCII da seção 4.
- **Fundo:** a configuração `fundo = terminal` preserva transparência e cor de fundo da pessoa.
- **Mouse:** clique seleciona, duplo clique abre, roda rola. É conveniência, nunca o único caminho.
- **Saída limpa:** ao terminar, falhar ou ser suspenso (`Ctrl+Z`), o programa devolve o terminal como o encontrou.
- **Leitor de tela:** o comando `studium tela 100 -p tcc` e as listagens do shell dão o mesmo conteúdo em texto puro.

---

## 12. Editores

O Studium não edita texto: chama o Emacs, o Vim ou o Neovim. O editor aberto por ele deve parecer a continuação do painel.

- As cores são as mesmas, pelos mesmos nomes: `editors/vim/colors/studium.vim` e `editors/emacs/studium-theme.el`. O teste `tokens_iguais_nos_editores` compara os três.
- **A escolha da pessoa prevalece.** O tema só é aplicado quando o editor foi aberto pelo painel e não há outro tema. A linha de estado, só quando não há outra.
- Fora de um projeto, nenhuma tecla, cor ou opção do editor muda.
- Nunca se edita um arquivo de configuração da pessoa. A integração vive no diretório de pacotes de cada editor, e removê-la é apagar um diretório.
- Data, busca, agenda e referências passam sempre pelo programa `studium`. Não reimplemente uma regra em Vimscript, Lua ou Lisp.
- As letras são as mesmas nos três, depois do prefixo (`\s` no Vim e Neovim, `C-c s` no Emacs): `i` ir, `n` nota, `c` capturar post-it, `a` agendar, `b` buscar, `v` versão, `t` concluir, `d` data, `s` voltar ao painel.

---

## 13. Verificação antes de entregar

Para pessoas e IAs. Execute e responda a cada item.

```bash
cmake -S . -B build && cmake --build build -j
ctest --test-dir build --output-on-failure
for t in 80x24 100x30 120x36; do build/studium tela <código> -p <projeto> --tamanho $t; done
```

- [ ] Li a tela gerada em texto nos três tamanhos, linha por linha.
- [ ] A tela responde a uma pergunta, e a resposta está na metade de cima.
- [ ] Amarelo só na zona ativa, no cursor e em hoje. Vermelho só na entrega final e no que atrasou ou falhou.
- [ ] Nenhuma contagem, estado ou metadado aparece duas vezes na tela.
- [ ] Sem cor (`NO_COLOR=1`), a tela continua completa.
- [ ] Todo número tem unidade e toda quantidade está flexionada.
- [ ] O estado vazio diz o fato e o próximo passo.
- [ ] Toda ação do painel existe também como comando.
- [ ] Nenhuma tecla da seção 8.1 mudou de significado.
- [ ] Nada foi desenhado à mão que já exista em `src/ui`.
- [ ] Os testes passam. Se uma tela de referência mudou, a mudança era a intenção, e a referência foi atualizada na mesma alteração.

---

## 14. Decisões registradas

Para que ninguém as desfaça sem saber por que foram tomadas.

| Decisão | Motivo |
|---|---|
| C++20 sem bibliotecas de interface | Partida e resposta imediatas, um só arquivo executável, controle total de cada célula |
| Fundo `#1d2021` em vez de `#282828` | Mesma paleta, tela mais escura; o texto discreto passa a ter contraste suficiente (4,5) |
| Semana começando na segunda-feira | A numeração das semanas segue a ISO 8601 e o fim de semana fica junto. Quem preferir usa `config define semana domingo` |
| A agenda é `Agenda/agenda.org` | Uma só fonte: o calendário, o org-agenda e qualquer editor leem e gravam as mesmas linhas |
| A data de entrega não está em `project.json` | Estaria em dois lugares, e um deles ficaria errado |
| Uma versão a cada edição feita pelo Studium | O calendário mostra o trabalho real, e nada depende de lembrar de salvar. `config define versoes manual` desliga |
| Autoria das versões: a do Git, se existir | Quem já usa Git mantém sua identidade |
| Confirmação na coluna `Op`, e não em janela | A pessoa vê sobre o que está decidindo, e pode decidir sobre várias linhas de uma vez |
| Comandos em português, com os nomes da 0.1.1 mantidos | A interface tem uma só língua, e nenhum script antigo quebra |

### Notae

STU120 apresenta o catálogo do projeto, com leitura rápida somente em largura suficiente e o navegador de arquivos preservado em `P`. STU121 e STU123 são formulários de registro e alteração de ficha, com Ctrl+S. STU122 é a ficha somente de leitura, STU124 a linha do tempo, STU125 o leitor existente e STU126 a agenda de entradas vinculadas. O filtro segue a sintaxe da Bibliotheca. Operações destrutivas não excluem notas: d e r arquivam/restauram com confirmação; o estado arquivado é visualmente riscado e também textual. Os atalhos N/V nas fichas bibliográficas e entradas de agenda criam/consultam notas ligadas. Todos os painéis têm F1 contextual, barra de comando e navegação por teclado.

### Notae: rastreabilidade e transclusão (0.4.1)

O estado epistêmico é textual e separado do arquivamento; nenhuma cor é a única indicação de certeza. STU120 mantém a tabela de notas e exibe o estado na coluna quando há espaço e na linha de informação da nota selecionada. STU122 mantém o pager, incluindo evidência, estado efetivo, índice vivo, decisões, versões e resultados conforme aplicável. Ações específicas usam a linha de comando, a partir de S (estado), B/E (âncora/evidência), K/W (versão), J (decisão), X/O (execução/resultado). I cria índice vivo no catálogo. Alt+n prepara uma captura na barra de comandos de qualquer painel de projeto, fora de campos ativos, sem trocar o painel. O guia F1 e o registro de comandos documentam as ações; não são usados diálogos modais. O leitor indica blocos de código com as tintas semânticas existentes. Na tela Scriptorium, a linha de informação avisa sobre espelhos desatualizados ao atualizar o painel; a verificação detalhada e a sincronização são comandos explícitos. Nenhum arquivo é lido nem programa executado dentro de draw().
