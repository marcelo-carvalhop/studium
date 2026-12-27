# Guia de design do Studium

Versão 2, atualizada para o Studium 0.8.0. Vale para toda tela, comando, mensagem e integração do projeto, escritos por pessoas ou por IAs.

![Visão geral do projeto](telas/stu100-visao-geral.svg)

**Como usar.** Leia as seções 1 a 5 antes de desenhar qualquer coisa. Para criar uma sub-aplicação, siga a seção 9, que tem o passo a passo. Antes de entregar, passe pela seção 13. Quando este guia não responder a uma dúvida, a tela STU100, o arquivo `src/panels/_modelo.cpp` e os painéis de `src/panels/memoria.cpp` e `src/panels/praesentatio.cpp` são a referência.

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
4. **Vermelho é o que não espera:** a entrega final, o prazo que atrasou, o que falhou, a operação destrutiva pendente e o que vazaria numa publicação (os achados críticos da auditoria da Praesentatio). A cor fica no item, nunca na contagem: no título da agenda, "1 atrasada" é neutro; na linha, "atrasada 3 dias" é vermelho.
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
| Revisão da Memoria vencida | `atrasado 3 dias` | `Warn`: atraso de revisão não é prazo |
| Revisão da Memoria de hoje | `hoje` | `Focus` |
| Pacote da Praesentatio | `privado`, `revisão`, `publicado` | `Muted`, `Warn`, `Good` |
| Achado da auditoria | `crítico`, `aviso` | `Alert`, `Warn` |
| Não registrado | `1 arquivo não registrado` | `Warn` |
| Projeto na Lixeira (STU009) | `em 30 dias`, `amanhã`, `hoje`; sem prazo, `ao esvaziar` | `Label`; a 7 dias, `Warn`; hoje, `Focus`; sem prazo, `Muted` |
| Operação (STU010) | `em execução`, `publicando`, `em andamento`; `órfã`, `interrompida`, `fora do lugar`; `falhou`, `ilegível`; `executado`, `gravado`; `cancelado`, `interrompido` | `Text`: o que roda não é foco; `Warn`, pede decisão; `Alert`; `Good`; `Muted` |
| Diagnóstico (STU027) | `ok`, `aviso`, `indisponível`, `erro` | `Good`, `Warn`, `Muted`, `Alert` |
| Achado da integridade (STU027) | `erro`, `aviso`, `informação` | `Alert`, `Warn`, `Muted` |
| Chave conhecida (STU026) | `vista`, `anterior à 0.15`; `confirmada`; `aguarda confirmação`, `revogada` | `Muted`; `Text`; `Alert` |
| Ausente | `—` | `Faint` |

Use `ui::situation(entry, today)`, `ui::due(date, today)` e `ui::deadline_ink(days)`. Não reescreva esta lógica em um painel.

### 3.4 Contraste alto

A configuração "Contraste" (`config define contraste alto`) troca a paleta inteira por outra com os mesmos tokens e os mesmos significados, cada texto mais claro sobre fundo preto. Nenhuma tinta muda de sentido: o que é `Alert` na normal é `Alert` aqui. O teste `contraste` confere que cada tinta contrasta mais que na paleta normal, sobre a tela e sobre a linha selecionada. Os editores continuam com a paleta normal.

| Token | `Ink` | Cor | 256 | Contraste |
|---|---|---|---|---|
| `tela` | `Canvas` | #000000 | 16 | |
| `faixa` | `Band` | #1d2021 | 234 | |
| `campo` | `Field` | #282828 | 235 | |
| `selecao` | `Selected` | #3c3836 | 237 | |
| `fio` | `Trace` | #7c6f64 | 242 | 4,3 |
| `tenue` | `Faint` | #928374 | 244 | 5,7 |
| `discreto` | `Muted` | #bdae93 | 144 | 9,6 |
| `rotulo` | `Label` | #d5c4a1 | 187 | 12,2 |
| `texto` | `Text` | #fbf1c7 | 230 | 18,5 |
| `forte` | `Strong` | #ffffff | 231 | 21,0 |
| `foco` | `Focus` | #ffd75f | 221 | 15,1 |
| `vinculo` | `Link` | #9fc5b8 | 151 | 11,2 |
| `registro` | `Record` | #a9d88e | 150 | 12,9 |
| `concluido` | `Good` | #d0d33a | 185 | 13,1 |
| `atencao` | `Warn` | #ff9a3c | 209 | 9,9 |
| `prazo` | `Alert` | #ff6b5a | 203 | 7,5 |
| `citacao` | `Cite` | #e8a2b5 | 181 | 10,3 |

---

## 4. Sinais

O conjunto de sinais da interface é fechado. Cada sinal tem um substituto ASCII da mesma largura, usado no console do Linux e em terminais sem UTF-8. Na grade, a pontuação também recebe substitutos de uma coluna: `…` vira `~`, `–` e `—` viram `-`, `← → ↑ ↓` viram `< > ^ v`, e aspas curvas viram aspas retas. A conversão é somente visual; não altera os documentos nem translitera os símbolos científicos, como ∑ ou ₂, nem retira acentos. Em terminais sem Unicode, esses símbolos científicos podem depender da fonte.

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
| `–` | `-` | Item de lista no texto corrido (leitor, prévia) | `item` |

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

Durante uma operação em segundo plano, o estado à direita mostra `EM ANDAMENTO (=010)` e a linha de mensagem informa o comando e o passo em que ele está, enquanto não houver uma mensagem mais recente: `Em andamento: backup cria, gravação dos arquivos, 412 de 1.030 (40 %). =010 acompanha e cancela.` O passo vem do próprio comando (`Context::step`); a porcentagem só aparece quando ele conta (`EM ANDAMENTO 40 % (=010)`), e um passo sem contagem é só nomeado (`conversão pelo Pandoc`). STU010 repete o passo com um medidor (6.6). Não apresente porcentagem fictícia nem animação decorativa. O estado de andamento continua visível durante a navegação. No shell, num terminal, o mesmo passo ocupa uma linha da saída de erros, que se apaga antes do resultado; num script ou num cano, nada aparece.

Uma tela que falha ao se desenhar não leva a interface junto: o corpo diz `Esta tela não pôde ser desenhada.`, o motivo, e `F3 volta à tela anterior; r a lê de novo.`; a moldura continua, e as teclas vão direto para ela (F3, Esc, `r`, a linha de comando). Se o que falhou foi o rodapé, a linha de mensagem diz o erro e o rodapé fica com `F3=Voltar` e a linha de comando. O mesmo vale para o que uma tecla, a linha de comando ou uma operação em segundo plano lança: vira `Erro:` na linha de mensagem, e a tela continua. Quando o histórico não pôde ser lido, a linha de estado diz `versões ilegíveis`, e STU180, o motivo. O teste `tela_que_falha_nao_derruba_a_interface` confere isso nos três tamanhos.

Um painel do espaço de trabalho (STU0xx: início, configurações, Diarium, ajuda) não mostra projeto no cabeçalho nem na linha de estado, mesmo aberto sobre um projeto: a linha de estado diz `Studium` e a versão, e a pasta do espaço de trabalho. Sobre um painel do Diarium, as teclas do projeto (F5, F6, F9, `0` a `7`, Alt+n) não agem; F3 volta ao painel do projeto em que se estava.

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
| menor que 72×20 | Aviso com o tamanho necessário e o atual; somente q/F3 ou suspensão; comandos e operações ocultas não são encaminhados |
| 80×24 | Régua sai; módulos em três colunas, só nome e contagem; agenda com data curta, colorida pela situação |
| 100×30 | Régua entra; ficha de até três linhas (natureza, entrega, orientação, prazo, autoria e norma); ficha institucional em STU103; módulos compactos |
| 120×36 | Tela de referência: respiro acima e abaixo do corpo, módulos com descrição em duas colunas |
| 134 colunas ou mais | Leitura rápida ao lado da lista de documentos |
| 154 colunas ou mais | Segundo mês no calendário |
| 42 linhas ou mais | Resumo do projeto abaixo da pergunta |
| 36 linhas ou mais | A agenda ganha as linhas que sobram, até dezoito compromissos; os documentos recentes têm tela própria (STU186) |

`ui::distribute()` reparte a altura: cada bloco declara mínimo, ideal e prioridade, e os menos importantes saem primeiro. Em tabelas, a prioridade de cada coluna faz o mesmo com a largura. As colunas secundárias encolhem ou saem antes de `Op` e do primeiro identificador; nunca se desenha fora da célula. Textos longos são recortados pela largura de exibição, não por bytes. As tabelas que têm ficha ou leitor permitem conferir o conteúdo completo nessa tela. O tamanho máximo defensivo da grade é 2048×512 células (mais de um milhão de células podem comprometer a memória das duas grades); as dimensões absurdas de um PTY não comandam alocações ilimitadas.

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
Área  . . . . . : Engenharia Eletrônica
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
- Uma coluna de nomes de arquivo corta no meio (`middle`): o começo diz o que é, e o fim guarda o número da cópia e a extensão (`Davis_2007_Contr…revised (1).pdf`); o nome inteiro vai à linha de mensagem. É o caso de STU118, onde os nomes vêm da internet.
- Sem linhas, a tabela diz o fato e o próximo passo: "Nada agendado. Tecle n para agendar." Cada tabela de painel define o seu texto (`table.empty`); o teste `estados_vazios_dizem_o_proximo_passo` confere isso e que nenhuma tela, num projeto quase vazio e no completo, mostra o texto padrão do componente. Sem caixa em volta: o texto ocupa o lugar das linhas (5.4).
- Sem linhas de grade, sem zebra, sem ordenar por cor.
- **Explicação da coluna.** `table.explain("Situação", "...")` diz o que uma coluna quer dizer, em no máximo 76 caracteres. Numa tabela com explicações, ← e → levam o cursor de coluna às colunas visíveis que têm uma: o título dela fica amarelo, como o rótulo do campo atual (6.7), e a explicação vai à linha de mensagem (`column_help()`, que o `help()` do painel devolve antes do resumo da linha). Depois da última, nenhuma; uma tabela sem explicações deixa ← e → ao painel. `explained()` dá os pares para `fields()`, e STU091 os lista. Explique as colunas cujo nome não basta: situações, estados, papéis, contagens.
- Cada linha de uma lista principal leva a identidade do que mostra (`Row::key`: o identificador, a chave, o caminho). Quando a lista se refaz, o cursor e as operações pendentes seguem essa identidade, não a posição; a linha que saiu é dita na linha de mensagem (`pending_text`), e a operação pendente sobre ela é desfeita e dita, nunca passada à vizinha. Um cursor que o painel moveu ele mesmo fica onde o painel o pôs. `place()` e `restore()` do painel devolvem e escolhem essa identidade, para a sessão (ORD-007).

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
- O campo atual tem rótulo amarelo e fundo `campo`; a explicação dele aparece na linha de mensagem. `explained()` devolve rótulo e explicação de cada campo que recebe o cursor, para o `fields()` do painel: STU091 os lista.
- Datas e identificadores mostram, ao lado e **durante a digitação**, como foram entendidos: `30 set` vira `30/09/2027, quinta-feira, 192 dias`.
- O que se deduz de um campo preenche os outros, à vista: em STU161, digitar `Reunião com a banca 26/03 14h` já define tipo, data e hora. Um campo alterado à mão deixa de acompanhar.
- O erro aparece ao lado do campo, em `Alert`, e o cursor vai até ele.
- Pergunte pouco. Só o indispensável é obrigatório, e o texto de ajuda diz isso.
- O texto de ajuda de um campo cabe inteiro em 80 colunas: no máximo 76 caracteres.
- Um dado que não se altera ali entra como campo fixo (`FormField::Fixed`): aparece na mesma grade, em texto comum, e o cursor passa por cima. É o caso da autoria original e da data de criação na ficha do projeto (STU103): ficam à vista, e só a coautoria se acrescenta, por comando.
- O que se muda por uma ação, e não por uma resposta, entra como campo de ação (`FormField::Action`): mostra o estado, recebe o cursor como os outros, e Enter faz o que o verbo ao lado diz (`Enter cria`, `Enter abre`). É assim que a Configuração geral (STU020) reúne, num só lugar, o que não é uma configuração: a chave, as integrações, os parâmetros do FSRS, a proteção e as cópias. Ctrl+S continua gravando de qualquer campo.
- Toda configuração do espaço é uma linha da tabela de `core/settings`: a tela, `config define` e `config mostra` leem a mesma tabela, e uma configuração nova entra ali, com o nome, o rótulo, a seção, as opções e a ajuda.
- Um painel de formulário herda de `FormPanel` (`src/panels/formulario.hpp`), que dá a todos as mesmas teclas, o mesmo rodapé, o mesmo guia e a contagem `CAMPO 3/9`, e monta os campos com `text_field`, `choice_field`, `fixed_field`, `toggle_field` e `action_of`. Cada formulário mora ao lado das telas do seu módulo: STU001 em `home.cpp`, STU103 em `overview.cpp`, STU108 em `contribuicoes.cpp`, STU020 e STU021 em `configuracao.cpp`, STU1m1 em `module.cpp`, STU161 e STU163 em `agenda.cpp`.

### 6.8 Texto rolável: `ui::Pager`

Leitor, ajuda e comparação de versões. Títulos numerados como em um trabalho acadêmico (1, 1.1), no máximo 92 colunas, citações em `Cite`.

`ui::field_lines` compõe campos roláveis com a mesma coluna de líderes e valores usada em `ui::field`; a linha seguinte conserva o recuo. `ui::section_line` é a seção dentro do texto rolável, com o mesmo título, fio e contagem de `ui::section`. Usados na ficha bibliográfica (STU112), no cartão (STU155) e na prévia (STU175).

### 6.9 Lançador

![Lançador de comandos](telas/lancador.svg)

A lista abre para cima, presa à linha `Comando ===>`. Cada linha tem tipo, nome e detalhe, nesta ordem. Tab completa, Enter executa, Esc fecha. A linha de mensagem mostra a sintaxe do comando que está sendo digitado.

---

### 6.10 Cronograma: `ui::gantt_ruler` e `ui::gantt_bar`

```text
                   15/03  22/03  29/03  05/04  12/04
Atividade          ┴──────▲──────┴──┼───┴──────┴──── Situação
Coleta de dados      ━━━━━━━━──────────              em curso
Comprar peças       ─  ·                             atrasada
Qualificação                    ◆                    marco
```

Uma linha por atividade sobre colunas de dias (zoom semana) ou de semanas (zoom mês): o planejado com `glyphs().rule`, o realizado com `glyphs().heavy`, o marco com `glyphs().milestone`; a régua tem o rótulo de cada semana ou mês, os traços de `tick` e `major` e hoje com `glyphs().today`. A tinta diz a situação (Good concluída, Alert atrasada, Warn crítica), e a tela a repete em palavras numa coluna, para terminais sem cor; o traço fino e o grosso também se distinguem pela forma, e no modo ASCII viram `-` e `=`. Use-o só na STU164.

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

Na interface: prefixo textual `Erro:` (Alert) para falha operacional, `Aviso:` (Warn) para achados ou resultados que exigem atenção, inclusive quando a conferência terminou normalmente. Não se use apenas cor para transmitir essa distinção. Um relatório com achados pode continuar abrindo a ficha, o leitor ou a evidência; não se trata de autorização para uma ação destrutiva. No shell, os códigos de saída são mantidos: 1 para falha ou achados críticos, 2 para uso inválido (8.5).

### 7.4 Nomes

Os módulos têm nome latino, que é também o diretório no disco: Bibliotheca, Notae, Investigatio, Scriptorium, Memoria, Agenda, Praesentatio, e, fora dos projetos, o Diarium. **O nome latino nunca aparece sem dizer o que contém**, em português, na mesma linha ou na primeira seção da tela (`DIARIUM · ESCRITA PESSOAL`). Não crie outros termos em latim: comandos, seções e mensagens são em português.

O que cada módulo contém está em `kModules` (`src/core/catalog.hpp`): o rótulo, de até 22 colunas, vai para a lista de STU100; a descrição longa, quando existe, vai para o título do painel do módulo. O cabeçalho usa a descrição longa se ela couber entre o projeto e o relógio, depois o rótulo, depois só o nome: `MEMORIA · CONSOLIDAÇÃO E REVISÃO ESPAÇADA`, `PRAESENTATIO · COMUNICAÇÃO CIENTÍFICA`.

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
| formato do texto (capítulo, poema, resumo) | gênero, tipo de documento |
| em redação, em revisão, pronto | draft, WIP, final |
| composição final, chamada | build, master, include |
| entrada do diário, página do dia | post, journal |

---

## 8. Interação

### 8.1 Teclas

As teclas de função têm o mesmo significado em todos os painéis. Cada uma tem uma letra equivalente, porque alguns terminais capturam F1 e F10.

| Tecla | Letra | Emacs | Ação |
|---|---|---|---|
| F1 | `?` | | Ajuda da tela (STU091): suas teclas, seus campos e colunas e só os seus comandos; F1 outra vez, a referência completa (STU090) |
| F2 | `n` | | Criar o que a tela contém |
| F3 | `q`, Esc | `C-g` | Voltar |
| F4 | `e` | | Editar no Emacs, Vim ou Neovim |
| F5 | `6` | | Calendário |
| F6 | `v` | | Versões (STU180), sobre a tela atual; lá, F6 registra uma versão |
| F7, F8 | | `M-v`, `C-v` | Página acima, página abaixo |
| F9 | `/` | | Buscar no projeto |
| | `:` | `M-x` | Linha de comando |
| | `j` `k` | `C-n` `C-p` | Próxima linha, linha anterior |
| | `g` `G` | | Primeira, última |
| ← → | | | Nas tabelas, explicam a coluna na linha de mensagem (6.3) |
| Tab | | | Próxima zona |
| Enter | | | Abrir; ou executar as operações pendentes |
| Espaço | | | Marcar a linha |
| | `0` a `7` | | Visão geral e módulos |
| | `[` `]` | | Mês, ou dia, anterior e próximo |
| | `t` | | Hoje |

- **Teclas próprias.** Um terminal que guarda F2 ou F10 para si não envia nada por elas. `teclas define novo ctrl+o` dá à ação outra tecla: F1 a F12, Ctrl ou Alt com uma letra, nunca uma letra sozinha nem as combinações gerais (Ctrl+C, G, L, N, P, V, Z e as de editar; Alt+N, V, X). A tecla própria vira a tecla de função antes de qualquer painel, exceto onde se digita, e o rodapé a mostra no lugar dela. Perfis por `$TERM`, com `padrao` para os demais; `teclado testa` mostra o que o terminal envia. As ações: `ajuda`, `novo`, `voltar`, `editar`, `calendario`, `versoes`, `acima`, `abaixo`, `busca`, `comando`.
- F7 e F8 percorrem o que a zona mostra em páginas: linhas em uma tabela, meses no calendário, dias em STU162.
- Um painel pode acrescentar letras. **Nunca** pode mudar o significado das que estão acima.
- A exceção é a sessão de trabalho (função 4), que toma as teclas do seu ritmo enquanto dura: em STU144, Espaço e `j` avançam e `v` conclui a folha; em STU154, Espaço mostra a resposta e `1` a `4` avaliam. O rodapé mostra essas teclas enquanto valem, e F3 encerra a sessão.
- O rodapé mostra só o que funciona agora, e no máximo quatro teclas: F1, F3 (ou Esc) e as duas primeiras ações que o painel lista em `hints()`; por isso cada painel põe ali primeiro o que mais se faz nele. As outras teclas estão em F1, agrupadas por função (STU091, e por inteiro em STU090). A visão geral do projeto (STU100) e a tela inicial (STU000), onde o trabalho começa, mostram todas as que couberem. O teste `rodape_enxuto` confere.
- **Ajuda da tela (STU091).** F1 abre, sobre a tela atual, três listas: as teclas que ela declara em `guide()`, o que seus campos e colunas querem dizer (`fields()`) e os comandos do que ela mostra, cada um com a sua explicação. Os comandos vêm da tabela `screen_commands` (`app/commands_screens.cpp`), que diz, por código de painel, quais comandos agem sobre o que a tela mostra; o teste `comandos_de_cada_tela_existem` confere que cada entrada aponta para comandos que existem. Enter leva o comando escolhido à linha de comando da tela de onde se veio, sem executar nada; a pessoa completa e confirma. F1 outra vez abre a referência completa (STU090), com os mesmos comandos primeiro, depois os do módulo e os demais.

  ![Ajuda da tela STU143](telas/stu091-ajuda-tela.svg)
- Tab e Enter não aparecem no rodapé: valem em toda tela (próxima zona; abrir ou executar). Quando Enter tem uma letra equivalente, o rodapé mostra a letra (`s=Ler`, `i=Importar`).
- No guia do painel (`guide()`), um par sem tecla é o título de um grupo (`{"", "IMPORTAR"}`): é assim que STU091 e STU090 separam as teclas por função.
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
| `i` | incluir, em STU172 | não |
| `p` | prévia, em STU170 | não |

Reaproveite estas letras antes de inventar outras. Na Praesentatio, `c` promove o pacote (privado, revisão, prévia, publicado): é o "concluir" daquele painel, e a publicação espera o Enter na linha de comando. Em STU172, `d` retira um item do pacote; o item continua no seu módulo.

### 8.3 Códigos dos painéis

Todo painel tem um endereço de três algarismos. Ele aparece no alto da tela, na ajuda, nos testes e em `=160`.

```text
STU 1 6 2
    │ │ └─ função: 0 lista, 1 criar, 2 detalhe, 3 alterar, 4 sessão de trabalho, 5 leitura, 6 agenda
    │ └─── área: no projeto, 0 visão geral, 1 a 7 módulos, 8 versões, 9 busca;
    │            no espaço de trabalho, 0 início e cópias, 1 operações, 2 configurações, proteção e
    │            diagnóstico, 3 Diarium, 9 ajuda
    └───── contexto: 0 espaço de trabalho, 1 projeto
```

| Código | Painel | Código | Painel |
|---|---|---|---|
| STU000 | Início | STU110 a STU170 | Módulos 1 a 7 |
| STU001 | Novo projeto | STU1m1 | Novo documento do módulo m |
| STU008 | Cópias de projetos recebidas | STU1m5 | Leitura de um documento do módulo m |
| STU009 | Lixeira: projetos excluídos | | |
| STU010 | Operações: o que roda, o que parou no meio, os últimos backups | | |
| STU020 | Configuração geral | STU160 | Agenda |
| STU021 | Primeira configuração | STU161, STU163 | Novo agendamento, alterar |
| STU025 | Proteção do espaço | STU162 | Um dia |
| STU026 | Chaves conhecidas | | |
| STU027 | Diagnóstico e integridade do espaço | | |
| STU030 | Diarium | STU031, STU032, STU033 | Nova entrada, materiais dos projetos, levar ao projeto |
| STU035 | Entrada do diário | STU036 | Agenda pessoal |
| STU090 | Ajuda: referência completa | STU180, STU182, STU184, STU185, STU186 | Versões, uma versão, edições congeladas, Exemplaria, recentes |
| STU091 | Ajuda da tela: teclas, campos e comandos dela (F1) | | |
| STU100 | Visão geral | STU190 | Busca |
| STU102 | Contribuições (papéis CRediT) | STU103 | Ficha do projeto |
| STU105 | Leitura de projeto.org | STU107 | Cópia do projeto |
| STU108 | Papéis de uma pessoa | | |

Todo código que aparece no alto da tela pode ser digitado. Quando o painel mostra uma só coisa, abre a mais natural: `=162`, o dia de hoje; `=182`, a versão mais recente; `=145`, o texto alterado por último em Scriptorium.

Cada módulo ocupa a sua dezena. O código sem identificador abre o mais natural: `=112`, o primeiro registro; `=155`, o cartão avaliado por último; `=172` e `=175`, o pacote alterado por último; `=035`, a página de hoje, ou a entrada mais recente.

| Módulo | Painéis |
|---|---|
| Bibliotheca | STU110 catálogo, STU111 cadastro, STU112 ficha, STU113 alteração, STU114 histórico, STU115 leitura da fonte, STU116 estilos CSL, STU117 auditoria, STU118 importar arquivo |
| Notae | STU120 catálogo, STU121 nova nota, STU122 ficha, STU123 alteração, STU124 linha do tempo, STU125 leitura, STU126 agenda da nota, STU127 vínculos da nota, STU128 conferência da promoção editorial |
| Investigatio | STU130 painel geral, STU131 novo registro, STU132 ficha experimental, STU135 diário científico |
| Scriptorium | STU140 estrutura, STU141 nova seção, STU142 Dictionarium (dicionário científico), STU143 Compositio (composição final), STU144 sessão de transcrição, STU145 leitor, STU146 exportação, STU147 obras do projeto, STU148 autoria editorial, STU149 ficha editorial; STU184 edições congeladas por obra; STU185 Exemplaria (modelos locais) |
| Memoria | STU150 cartões, STU151 novo cartão, STU154 sessão de revisão, STU155 cartão |
| Agenda | STU160 agenda, STU161 novo agendamento, STU162 um dia, STU163 alteração, STU164 cronograma, STU165 semana |
| Praesentatio | STU170 pacotes, STU171 novo pacote, STU172 composição e auditoria, STU175 prévia |
| Diarium (fora dos projetos) | STU030 entradas, STU031 nova entrada, STU032 materiais dos projetos, STU033 levar ao projeto, STU035 leitura, STU036 agenda pessoal |

Todo endereço está em `panel_names()` (`src/app/commands_screens.cpp`), com a palavra de `ir` e o painel que fica embaixo (`below`, a lista do módulo); `App::build()` cria o painel. O lançador, `=código`, a ajuda e os testes leem a mesma tabela.

### 8.4 Teclas próprias dos módulos

Letras que um painel acrescenta, além das de 8.1 e da coluna `Op`. Maiúsculas são ações raras, que pedem atenção.

| Painel | Teclas |
|---|---|
| STU000 | `c` configuração geral (STU020); `D` Diarium; `A` agenda pessoal; `I` cópias recebidas (STU008); `P` proteção do espaço (STU025); `L` Lixeira (STU009); `x` na linha, cópia do projeto (STU107); `d` na linha exclui o projeto, para a Lixeira (Enter confirma) |
| STU009 | `r` traz o projeto de volta e `d` o apaga de vez (os dois esperam Enter); `E` esvazia (a linha de comando mostra `lixeira esvazia --confirmar`); `c` configuração geral, onde fica o prazo |
| STU102 | Enter marca os papéis da pessoa (STU108); `i` a declaração em inglês ou em português; `n` alguém que colaborou sem autoria |
| STU020 | Enter num campo de ação faz o que ele diz: cria a chave do Studium, lista as chaves conhecidas (STU026), instala as integrações, ajusta o FSRS, abre a proteção e as cópias |
| STU090 | `b` mostra só os comandos com uma palavra no nome, na descrição ou nas opções; Esc mostra todos |
| STU091 | Enter leva o comando da linha à linha de comando da tela anterior; Tab alterna teclas e comandos; F1 abre STU090 |
| STU026 | Na linha, `a` confirma a chave, `x` a revoga e `d` a esquece (cada uma espera Enter); `c` configuração geral |
| STU010 | Na linha, `x` cancela uma execução (ou registra a órfã como interrompida), `r` conclui ou desfaz uma operação interrompida, `s` e Enter abrem o registro da execução ou dizem o que a recuperação faria |
| STU027 | `i` confere a integridade do espaço; `Tab` alterna o diagnóstico e a integridade; na linha de um achado, `r` faz o reparo que não pede decisão (Enter confirma) |
| STU008 | `i` (Enter) confere e importa a cópia; `c` só confere |
| STU025 | `P` tira de outros toda permissão; `L` remove os restos removíveis (a linha de comando mostra `espaco limpa --confirmar`; Enter confirma) |
| STU030 | `E` escreve a página de hoje; `M` materiais dos projetos; `A` agenda pessoal; `t` a entrada de hoje; `R` prepara a revisão do período na linha de comando; `b` e `/` filtram (Enter aplica, Esc limpa; `colecao=` entre os campos) |
| STU035 | `[` `]` entrada anterior e seguinte; `M` insere material; `C` completa as bibliografias do cabeçalho; `L` leva a entrada a um projeto (STU033, que diz antes que o trecho passa a ter as versões do projeto, e guarda o vínculo só quando se escolhe); `N` abre a nota que veio dela. Mostra as coleções e as relações da entrada |
| STU100 | `X` cópia do projeto (STU107); `R` documentos alterados por último (STU186) |
| STU107 | Enter e Ctrl+S gravam a cópia; `I` cópias recebidas |
| STU036 | `E` escreve a página do dia selecionado; `n` nota para uma data |
| STU110 | `b` filtro; `i` e `p` importam um arquivo de Downloads (STU118); `D` importa por DOI; `I` identificador exato; `L` leitura; `A` auditoria (STU117); `h` mostra retiradas |
| STU112 | `u` nova fonte, de Downloads (STU118), ou de novo a página numa captura web; `D` completa campos; `p` extrai do PDF; `O`, `U` acesso aberto; `V` notas; `n` nota; `a` ensaio; `o` pasta da referência; `M` cartões dos fichamentos. A ficha mostra cada versão das fontes com a sua situação (íntegra, alterada, ausente), a situação editorial e a origem dos campos; abrir uma fonte que mudou deixa o aviso na linha de mensagem |
| STU118 | `i` e Enter trazem o arquivo da linha (numa pasta, entram nela); `u` e Backspace sobem; `~` pasta pessoal; `D` volta à de downloads |
| STU120, STU122 | `S` estado; `B`, `E` âncora e evidência; `K`, `W` versão; `J` decisão; `X`, `O` execução e resultado; `I` índice vivo; `P` arquivos; `D` (STU122) a entrada do Diarium de onde a nota veio; `G` (STU122) os vínculos da nota; `U` confere a promoção editorial; Alt+n captura em qualquer painel, com a referência escolhida na STU110 e o texto escolhido na STU140 |
| STU160 | `G` cronograma (STU164); `S` semana (STU165) |
| STU164 | `j k` atividade; `h l` tempo; `z` dias ou semanas; `t` hoje; Enter abre o dia |
| STU165 | `h l` semana anterior e seguinte; `t` esta semana |
| STU128 | F2 grava o rascunho independente após conferência; `R` renova a prévia; F3 volta |
| STU127 | Enter abre o outro lado (ficha, texto, referência, dia); `x` prepara a correção de um vínculo quebrado; `o` mostra também as relações de outros projetos |
| STU130, STU132 | `x` executa; `D` diário; `P` arquivos; `E` código; `l` leitura do protocolo. STU132 mostra a situação da última execução e, numa linha à parte, de qual execução são os resultados e se estão desatualizados; o p-valor só aparece com o teste que o produziu, dito na linha de mensagem |
| STU140 | `i` põe o texto na obra principal; `S` estado do texto; `M` composição final, no texto da linha; `B` bibliotecas de redação; `N` vários arquivos. A coluna Obra diz o lugar do texto na obra principal ou `fora`. `v` e F6 são as versões do projeto, como em toda tela; a versão de uma só seção é `scriptorium versao` |
| STU143 | Tab alterna chamadas, auditoria e disponíveis (uma obra vazia abre nos disponíveis); `n` e F2 criam um texto logo depois da chamada da linha; F4 edita o texto e, num grupo, prepara o texto de introdução dele; `h` alterna as chamadas e o sumário, com os títulos de dentro de cada texto (só leitura; F4 num título abre o texto na linha dele), como `h` mostra e esconde nos catálogos; `S` estado; `F` papel editorial por obra; `L` título da chamada; `K` tipo da obra; `J` norma CSL; `<` promove; `>` rebaixa; `u/b` move subárvores entre irmãos; `H` cria grupo editorial; `P` alterna entre textos disponíveis e âncoras CUSTOM_ID públicas do texto selecionado; `I` prepara inclusão por comando; `M` move a subárvore para um pai ou raiz; `r` confirma retirada da subárvore; `i` restaura suas chamadas; `T` título da obra; `G` elemento gerado (capa, folha de rosto, listas, sumário, referências, glossário, índice), na linha de comando; `C` autoria editorial (STU148); `D` ficha editorial (STU149); `A` grava as chamadas; `E` edita o arquivo único; `O` obras do projeto (STU147); `V` gera prévia PDF em área privada, sem alterar a exportação; `Z` abre edições congeladas (STU184); `Y` abre Exemplaria (STU185); Enter lê a obra na chamada selecionada. Na auditoria, R alterna a conferência comum e rigorosa; a prepara o aceite motivado; cada achado diz arquivo e linha; Enter e `s` leem o texto, `e` e F4 abrem o editor na linha; um aviso aceito aparece como "aceito", com o motivo. Um elemento gerado aparece como "gerado"; um grupo editorial como "grupo", com estado "estrutura", ambos sem arquivo |
| STU148 | `i` inclui autor da obra; `u` e `b` ordenam; `r` retira da obra (Enter confirma), sem alterar a origem; `n` cadastra coautoria histórica; `H` propõe restabelecer a autoria herdada; `a` define afiliação pública e `A` prepara sua retirada. |
| STU149 | Ficha por obra: Tab percorre campos; Ctrl+S grava somente alterações; F3 cancela. Dados públicos e planejamento privado em seções distintas; revisão da composição evita sobrescrita concorrente. |
| STU147 | `n` (F2) nova obra; Enter abre a composição da obra; `s` composição; `e` exportação; `d` retira a obra (a principal não sai) |
| STU144 | Espaço e `j` avançam; `k` recua; `v` conclui a folha; `[` `]` folhas; `m` A4 ou B5 |
| STU145 | `[` e `]` saltam entre cabeçalhos; `c` transcreve a partir do bloco; `x` exporta; `B` insere material antes do bloco |
| STU150 | `r` revisa os cartões de hoje; Enter revisa a partir do cartão da linha; `p` suspende ou retoma; `A` ajusta o FSRS às revisões, em segundo plano. A linha de mensagem diz quando o cartão não tem identificador escrito (`memoria ids`), quando está suspenso e quando foi esquecido tantas vezes quanto a configuração Lapsos |
| STU154 | Espaço mostra a resposta; `1` a `4` avaliam; `o` abre a origem |
| STU155 | `r` revisa o cartão agora; `o` abre a origem |
| STU172 | Tab alterna itens, auditoria e disponíveis; `p` prévia; `c` promove: de privado a revisão; em revisão, prepara a prévia em `Praesentatio/previas/`; com a prévia pronta, põe na linha de comando a publicação dela (`praesentatio publica … --confirmar`), que Enter confirma; F4 edita a pauta |
| STU180 | F6, `v` e `n` registram uma versão (a linha de comando mostra `versao registra`); Enter mostra a versão; `R` recentes (STU186); `i` inicia o histórico |
| STU184 | `n` ou F2 prepara congelamento na linha de comando; `c` confere SHA-256; `o` ou Enter confere e abre a edição; não há operação de editar ou retirar |
| STU185 | F2 ou `n` instala exemplo livre; `I` prepara importação; `c` confere; `a` prepara adaptação; Enter vincula revisão à obra; `r` prepara retirada do vínculo; `V` prepara prévia com autorização explícita. Catálogo sem I/O em draw |
| STU186 | `s` e Enter leem o documento; `e` e F4 editam |
| STU175 | `c` promove, como em STU172 |

### 8.5 Linguagem de comandos

A mesma frase funciona no shell e na linha de comando:

```text
studium agenda nova Reunião de orientação 23/12 14h
Comando ===> agenda nova Reunião de orientação 23/12 14h
```

- A forma é **objeto, ação, argumentos**: `agenda nova`, `versao registra`, `nota abre`. A ação fica na terceira pessoa do presente; "novo" e "nova" criam.
- Sem acento e sem maiúscula nos nomes. Nos argumentos, acento é bem-vindo.
- Opções longas em português (`--entrega 30/06/2027`). A única curta é `-p`, de projeto.
- Toda listagem aceita `--json`. No terminal ela sai alinhada; em um pipe, separada por tabulação e sem cabeçalho.
- O código de saída diz como o comando terminou: 0, feito; 1, a operação falhou, ou o que se conferiu tem problemas; 2, a linha não segue a gramática (comando ou opção desconhecidos, opção sem valor, argumento que falta), e nada foi feito. Um valor que o próprio comando recusa (uma data inexistente, uma tecla reservada, um filtro vazio) é falha da operação: 1. O erro vai para a saída de erro, com `studium:` na frente; a saída padrão fica só com os dados. Um erro de uso é `UsageError`, em `base/error.hpp`.
- `busca` aceita filtros na própria expressão (`tipo:`, `etiqueta:`, `autor:`, `desde:`, `ate:`, `estado:`, `id:`, `em:`), os mesmos no shell, na linha de comando e em STU190 ([ORDINATIO.md](requisitos/ORDINATIO.md)).
- `ajuda` acha um comando pelo nome, uma tela pelo código (`ajuda =112`) e, sem nome que case, os comandos que falam de uma palavra (`ajuda planilha`).
- Um comando novo entra no `commands()` do seu módulo; `commands()`, em `src/app/commands.cpp`, junta os gerais (`app/commands_project.cpp`, `_agenda`, `_versions`, `_workspace`) e os de cada módulo. Os módulos registram os seus (`bib::commands()`, `matriz::commands()`, `notae::commands()`, `investigatio::commands()`, `scriptorium::commands()`, `revisao::commands()`, `submissoes::commands()`, `perfis::commands()`, `memoria::commands()`, `praesentatio::commands()`, `diarium::commands()`, `copia::commands()`, `espaco::commands()`, `assinatura::commands()`, `credito::commands()`, `lixeira::commands()`, `recuperacao::commands()`, `backup::commands()`, `integridade::commands()`, `diagnostico::commands()`, `operacoes::commands()`, `indice::commands()`, `teclas::commands()`) no mesmo registro; não há segundo interpretador. Um módulo dividido em arquivos junta as partes no seu `commands()`: a Bibliotheca, as fontes, o cache e a curadoria; o Investigatio, o protocolo e as execuções; a Praesentatio, os pacotes e as reuniões (`meeting_commands()`). Um comando que existe com dois nomes (`praesentatio parecer novo` e `scriptorium comentario novo`, `praesentatio prepara` e `praesentatio previa`) é um só, com sinônimos; `studium ajuda praesentatio` mostra também os sinônimos que começam por "praesentatio", com "o mesmo que" e o nome de origem.
- O curso de um comando é dele (`Course`, em `core/command.hpp`), declarado no registro: `{.background = always}` para o que demora sempre, ou uma função dos argumentos (`backup cria` sem `--senha`); `.cancellable = true` só para o que para no meio sem deixar nada pela metade, e então lê `Context::stop` entre os passos e relata cada um por `Context::step` (5.1); `.summary = true` para a mensagem que fecha uma tabela também num script. A moldura e o shell leem o curso; nenhuma lista de nomes de comandos fica neles. O teste `ui_cmd_011_andamento_contado_e_cancelamento` confere que todo comando cancelável roda em segundo plano.
- Um comando de um módulo que precisa de outro acima dele (`referencia auditoria` mostra as âncoras das notas; `notae vinculos`, os cartões e as hipóteses que levam à nota) é declarado em `core/conhecimento`, com o comando que ele segue na ajuda (`conhecimento::Placed`); o registro o põe ali, e a ajuda, a referência (STU090) e o manual não mudam. O trabalho continua no módulo do comando, que recebe o que precisa como argumento (ARCHITECTURE, Camadas). O teste `registro_dos_comandos` guarda nome, apelidos, argumentos, escopo, curso e opções de cada comando em `tests/registro.txt`; depois de uma mudança intencional, `ATUALIZAR=1 build/tests/test_design registro`, e releia o arquivo.
- A saída `--json` de uma listagem nova é um objeto com `formato` (`"studium-tarefas"`) e `versao_formato`, e os nomes dos campos não mudam entre versões; um campo novo se acrescenta, um antigo não sai. A partir daí ele aparece sozinho no lançador, na ajuda e no completar do bash, zsh e fish.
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
   | `fields()` | O que querem dizer os campos e as colunas? `table.explained()` ou `form.explained()` (6.3, 6.7) |
   | `status()`, `help()` | Onde está o cursor e o que ele significa? `help()` devolve primeiro `table.column_help()` |

6. **Toda alteração de dados é um comando.** Crie-o no `commands()` do módulo e chame-o do painel com `run_command(app, "memoria avalia", {id, "3"})` (`src/panels/common.hpp`). Assim ele existe também no shell, no lançador e nos editores, e a falha aparece na linha de mensagem sem código a mais no painel.
7. **Registre a versão.** Depois de gravar, `record_change(context, "Módulo: o que mudou", {arquivos})` (`core/alteracao.hpp`). A mensagem começa pelo módulo.
8. **Dê um endereço ao painel** em `panel_names()` (`app/commands_screens.cpp`), com `below` apontando a lista do módulo, e crie-o em `App::build()`. Ponha em `screen_commands`, no mesmo arquivo, os comandos que agem sobre o que a tela mostra: é o que F1 lista nela (STU091).
9. **Guarde os dados em texto.** Org para o que a pessoa lê e escreve (notas, cartões, pautas), BibTeX para referências, JSON só para identificação, configuração, estado calculado (`memoria_estado.json`) e manifestos. Se a pessoa não puder ler o arquivo sem o Studium, o formato está errado.
10. **Teste.** Acrescente a tela a uma referência de `tests/test_panels.cpp`, em 80×24, 100×30 e 120×36 com `NO_COLOR=1`, gere-a (`ATUALIZAR=1 build/tests/test_panels referencia`) e **leia o arquivo gerado**. Acrescente o endereço a `kAddresses` e o código a `todo_codigo_se_digita` em `tests/test_design.cpp`, e o painel ao `orcamento_de_desempenho`.

Um corpo típico, em ordem: ficha (até 3 linhas), uma linha em branco, seção principal com tabela, e no máximo mais uma seção. Painéis completos para consultar: `src/panels/memoria.cpp` (lista, formulário, sessão e leitura) e `src/panels/praesentatio.cpp` (três zonas com Tab).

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

O C++ está aqui pela eficiência do código, não por um número de bytes. O que se testa é o que a pessoa sente: desenhar uma tela e responder a uma tecla (`orcamento_de_desempenho`). Abrir um projeto tem só um limite de sanidade, contra um custo que cresça por engano; o tamanho do executável é medido e informado, sem limite. Desde a 0.9.0 nenhum dos dois é requisito.

| Medida | Limite no teste | Medido em 0.7.0 | Medido em 0.8.0 | Medido em 0.9.0 | Medido em 0.10.0 | Medido em 0.11.0 | Medido em 0.12.0 | Medido em 0.13.0 | Medido em 0.14.0 | Medido em 0.15.0 | Medido em 0.16.0 | Medido em 0.17.0 | Medido em 0.18.0 | Medido em 0.19.0 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Desenhar a visão geral, 120×36 | 4 ms | 0,14 ms | 0,15 a 0,3 ms | 0,13 a 0,14 ms | 0,14 a 0,15 ms | 0,13 a 0,16 ms | 0,11 a 0,12 ms | 0,11 a 0,15 ms | 0,09 ms | 0,09 ms | 0,09 ms | 0,09 a 0,12 ms | 0,09 ms | 0,09 ms |
| Responder a uma tecla | 6 ms | 0,16 ms | 0,15 a 0,35 ms | 0,13 ms | 0,13 a 0,14 ms | 0,12 a 0,13 ms | 0,10 a 0,11 ms | 0,11 a 0,15 ms | 0,09 ms | 0,09 ms | 0,09 ms | 0,09 a 0,12 ms | 0,09 ms | 0,09 ms |
| Desenhar os painéis dos módulos | 4 ms | 0,05 a 0,08 ms | 0,05 a 0,2 ms | 0,05 a 0,08 ms | 0,05 a 0,09 ms | 0,05 a 0,09 ms | 0,04 a 0,06 ms | 0,05 a 0,09 ms | 0,04 a 0,05 ms | 0,04 a 0,06 ms | 0,04 a 0,05 ms | 0,04 a 0,07 ms | 0,04 a 0,05 ms | 0,04 a 0,05 ms |
| Abrir um projeto | 250 ms, sanidade | 0,4 ms | 0,4 a 1 ms | 0,4 a 0,5 ms | 0,4 a 0,65 ms | 0,37 a 0,45 ms | 0,31 a 0,36 ms | 0,35 a 0,36 ms | 0,26 a 0,27 ms | 0,27 a 0,42 ms | 0,27 ms | 0,27 a 0,31 ms | 0,27 a 0,29 ms | 0,28 a 0,29 ms |
| Tamanho do executável | sem limite | 3,4 MB | 2,9 MB | 4,4 MB | 4,6 MB | 4,6 MB | 4,7 MB | 4,8 MB | 4,9 MB | 5,4 MB | 5,6 MB | 6,5 MB | 7,6 MB | 8,2 MB |

Medido em uma máquina virtual de dois núcleos, que varia duas vezes entre uma rodada e outra. Parado, o Studium acorda uma vez por minuto, para o relógio. A busca em 1.000 e 10.000 documentos sintéticos (`tools/desempenho.sh`) está em [ORDINATIO.md](requisitos/ORDINATIO.md); o catálogo com 5.000 referências, em [SCIENTIA.md](requisitos/SCIENTIA.md).

Regras:

- `draw()` não lê arquivos, não executa programas e não ordena listas grandes. Isso é trabalho de `refresh()`. O teste `desenho_sem_disco` confere.
- O que pode demorar (Git) roda em segundo plano; a tela aparece antes e se completa depois. Enquanto isso, a tela diz "lendo versões". Sem barra de progresso: o Git não diz quanto falta. Um comando lento que sabe contar (arquivos de um backup, registros de uma importação, passos do ajuste da Memoria) conta, e só ele (5.1). A compactação do histórico também: um trabalho por repositório, em prioridade baixa, nunca no momento de uma tecla (`app/manutencao`).
- A busca de STU190 mantém o índice aberto: cada tecla só consulta a memória; o índice é relido quando o disco muda, e só no que mudou.
- Só as células que mudaram são enviadas ao terminal. Não escreva direto na saída.
- Nada cresce sem limite: leituras de arquivo têm teto (`files::kMaxText`), os leitores de JSON e de cópias limitam profundidade, quantidade e tamanho, e os caches em memória têm tamanho máximo. Um custo quadrático sobre o texto da pessoa é um defeito, mesmo que hoje seja rápido.
- Nenhuma dependência nova sem necessidade demonstrada. Hoje são: compilador de C++20, o Git para versões e o `gzip` para a cópia do projeto e os backups, presentes em toda distribuição Linux. LaTeX, `rsvg-convert`, Pandoc e Python são opcionais e só são chamados quando a pessoa pede o que depende deles. O Bubblewrap isola os experimentos e o código das notas (sem ele, só o perfil local, pedido a cada vez), o `age` cifra os backups e o `prlimit` (util-linux) aplica os limites das execuções; os três são opcionais, e o diagnóstico (STU027) diz o que depende de cada um.
- Todo programa externo passa por `process::run`, com tempo-limite, cancelamento e o grupo de processos encerrado junto; o que pode demorar na interface roda em segundo plano e aparece em STU010.
- Sem `std::regex`, `std::filesystem` nem streams no programa: um só modo de ler e gravar arquivos, por `files::`, que recusa vínculos simbólicos e grava de modo atômico; e nenhum padrão que recorra sobre o texto da pessoa até estourar a pilha. Os padrões de Org, Markdown e LaTeX estão em `src/core/markup`. O teste `codigo_enxuto_e_legivel` confere.
- A revisão espaçada e a auditoria da Praesentatio são calculadas em `refresh()`; `draw()` só lê o resultado.
- O CMake compila em `-O2`, sem otimização no link, para que os testes compilem depressa; o instalador (`tools/build.sh`) acrescenta a otimização no link ao executável que a pessoa usa. `-DSTUDIUM_LTO=ON` e `STUDIUM_LTO=0` invertem cada um.
- Memória: nenhum `new` nem `delete` à mão; cada recurso do sistema (descritor, pasta temporária, processo filho) tem um dono que o libera também numa exceção (`files::Temporary`, o `Reaper` de `process::filter`). Os testes passam sob AddressSanitizer, UndefinedBehaviorSanitizer e Valgrind, e os leitores do que vem de fora (JSON, cópias, Org, BibTeX, datas, terminal) passam por fuzzing (`tools/fuzz.sh`). Ver [SEGURANCA.md](SEGURANCA.md).
- Sem consulta periódica ao disco. As mudanças chegam por `inotify`.

---

## 11. Terminais e acessibilidade

- **Cores:** 24 bits, 256, 16 ou nenhuma, reconhecidas pelo ambiente. `NO_COLOR` é respeitada; nesse caso a seleção vira vídeo reverso e nada se perde.
- **Símbolos:** no console do Linux e sem UTF-8, valem os substitutos ASCII da seção 4.
- **Fundo:** a configuração `fundo = terminal` preserva transparência e cor de fundo da pessoa.
- **Mouse:** clique seleciona, duplo clique abre, roda rola. É conveniência, nunca o único caminho.
- **Saída limpa:** ao terminar, falhar ou ser suspenso (`Ctrl+Z`), o programa devolve o terminal como o encontrou.
- **Contraste alto:** a seção 3.4; os mesmos significados, cada texto mais claro.
- **Terminal sem cursor:** com `TERM=dumb`, `TERM` vazio ou sem terminal nos dois lados, a interface não abre e diz como ter o mesmo em texto. Sem certificação de leitor de tela: o que existe é o texto puro.
- **Leitor de tela:** o comando `studium tela 100 -p tcc` e as listagens do shell dão o mesmo conteúdo em texto puro, sem sequência de terminal; `--json` também.
- **Texto que vem de arquivos:** uma sequência de terminal escrita num arquivo sai inteira do que se mostra (`text::printable`), e o arquivo não muda.

---

## 12. Editores

O Studium não edita texto: chama o Emacs, o Vim ou o Neovim. O editor aberto por ele deve parecer a continuação do painel.

- As cores são as mesmas, pelos mesmos nomes: `editors/vim/colors/studium.vim` e `editors/emacs/studium-theme.el`. O teste `tokens_iguais_nos_editores` compara os três.
- **A escolha da pessoa prevalece.** O tema só é aplicado quando o editor foi aberto pelo painel e não há outro tema. A linha de estado, só quando não há outra.
- Fora de um projeto, nenhuma tecla, cor ou opção do editor muda.
- Nunca se edita um arquivo de configuração da pessoa. A integração vive no diretório de pacotes de cada editor, e removê-la é apagar um diretório.
- Data, busca, agenda e referências passam sempre pelo programa `studium`. Não reimplemente uma regra em Vimscript, Lua ou Lisp. A linha de modo do Emacs lê apenas a ficha em memória: a consulta ocorre em segundo plano ao abrir ou gravar o documento e termina após cinco segundos. Erros de consulta não impedem a edição nem são repetidos a cada atualização da tela.
- As letras são as mesmas nos três, depois do prefixo (`\s` no Vim e Neovim, `C-c s` no Emacs): `i` ir, `n` nota, `c` capturar post-it, `m` cartão da Memoria, `a` agendar, `b` buscar, `v` versão, `t` concluir, `d` data, `l` inserir material, `u` usos, `f` validar buffer, `D` diário de hoje, `s` voltar ao painel.
- Dictionarium usa a API local versionada; a consulta é explícita, a inserção ocorre no buffer corrente e a validação lê stdin. Não escrever o manuscrito nem iniciar outro editor. O catálogo no STU142 só é atualizado em refresh; estados textuais precedem a cor. Ver [DICIONARIO.md](modulos/DICIONARIO.md).
- Uma entrada do Diarium é reconhecida pelo caminho (`Diarium/AAAA/AAAA-MM-DD….org`) e não pertence a projeto nenhum: valem `l`, `D`, `d` e `s`, a linha de estado diz `Diarium`, e o editor aberto para ela não recebe `STUDIUM_PROJETO`.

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
- [ ] Amarelo só na zona ativa, no cursor e em hoje. Vermelho só na entrega final, no prazo que atrasou, no que falhou, na operação destrutiva pendente e no achado crítico da auditoria.
- [ ] Nenhuma contagem, estado ou metadado aparece duas vezes na tela.
- [ ] Sem cor (`NO_COLOR=1`), a tela continua completa.
- [ ] Todo número tem unidade e toda quantidade está flexionada.
- [ ] O estado vazio diz o fato e o próximo passo.
- [ ] Toda ação do painel existe também como comando.
- [ ] Nada sai do projeto (exportação, publicação) sem passar pela limpeza e pela auditoria que o módulo já tem.
- [ ] Nenhuma tecla da seção 8.1 mudou de significado.
- [ ] Nada foi desenhado à mão que já exista em `src/ui`.
- [ ] Os testes passam. Se uma tela de referência mudou, a mudança era a intenção, e a referência foi atualizada na mesma alteração.

---

## 14. Decisões registradas

Para que ninguém as desfaça sem saber por que foram tomadas.

| Decisão | Motivo |
|---|---|
| C++20 sem bibliotecas de interface | Eficiência do código, um só arquivo executável, controle total de cada célula |
| Fundo `#1d2021` em vez de `#282828` | Mesma paleta, tela mais escura; o texto discreto passa a ter contraste suficiente (4,5) |
| Semana começando na segunda-feira | A numeração das semanas segue a ISO 8601 e o fim de semana fica junto. Quem preferir usa `config define semana domingo` |
| A agenda é `Agenda/agenda.org` | Uma só fonte: o calendário, o org-agenda e qualquer editor leem e gravam as mesmas linhas |
| A data de entrega não está em `project.json` | Estaria em dois lugares, e um deles ficaria errado |
| Uma versão a cada edição feita pelo Studium | O calendário mostra o trabalho real, e nada depende de lembrar de salvar. `config define versoes manual` desliga |
| Autoria das versões: a do Git, se existir | Quem já usa Git mantém sua identidade |
| Confirmação na coluna `Op`, e não em janela | A pessoa vê sobre o que está decidindo, e pode decidir sobre várias linhas de uma vez |
| Comandos em português, com os nomes da 0.1.1 mantidos | A interface tem uma só língua, e nenhum script antigo quebra |
| FSRS-6 com os parâmetros publicados e retenção de 90 % | É o algoritmo aberto mais estudado; os parâmetros padrão valem sem histórico de quem revisa, até `memoria ajusta` |
| Revisão atrasada em laranja, não em vermelho | Esquecer uma revisão não é perder um prazo; o vermelho perderia o sentido |
| Cartões em Org, estado em JSON | A pessoa escreve e lê os cartões; o estado é cálculo do programa e muda a cada avaliação |
| Uma versão por sessão de revisão | O histórico mostra o trabalho do dia sem cinquenta versões de uma linha |
| A data de um pacote fica na pauta | A agenda já lê todos os `.org`: a data aparece no calendário e muda de lá sem segunda cópia |
| Publicação em pasta nova, somente leitura, com SHA-256 | O que foi enviado ao orientador não muda depois; uma nova edição é outra pasta |
| A auditoria bloqueia, não corrige | Apagar um caminho ou uma nota em silêncio mudaria o texto da pessoa sem que ela visse |
| O Diarium fica fora dos projetos e sem Git | Um diário é de quem escreve: não entra em versões, exportações nem publicações, e o que se apaga dele não fica guardado |
| O diário cita pelos arquivos do próprio projeto | `#+BIBLIOGRAPHY` e links relativos: o Emacs lê a entrada como está, e nenhuma cópia das referências envelhece |
| A composição final é um arquivo de chamadas e grupos editoriais | Só chamadas: nenhum texto é copiado, e o Emacs e o Pandoc exportam o arquivo como ele está |
| Formato e estado são linhas do cabeçalho | O texto continua sendo Org comum; nenhum exportador publica `#+STUDIUM_…`, e o editor mostra o que o Studium lê |
| O FSRS se ajusta ao histórico de todos os projetos, e só quando prevê melhor | A memória é de uma pessoa; um ajuste que piora a previsão nunca muda o agendamento |
| Citações da Praesentatio pelo CSL do projeto, com a forma interna de reserva | O estilo instalado vale também na comunicação; sem o Pandoc, a publicação não para |
| A cópia assinada pela chave SSH da pessoa | Assinar não cifra nem impede ninguém de abrir, editar ou repassar: prova quem exportou e que nada mudou depois. A chave SSH é a que a pessoa já tem (a do Git e do GitHub), sem servidor; quem não tem cria a do Studium com uma tecla. O `ssh-keygen` assina e confere; o Studium nunca vê a senha |
| Chaves conhecidas pelo primeiro uso | Como o `known_hosts` do SSH: a primeira cópia de uma chave a torna conhecida pelo nome com que assinou, e outra chave para o mesmo nome é dita, nunca escondida. Um nome não é uma identidade; a impressão digital, conferida uma vez com a pessoa, é |
| Assinatura que não confere é recusada; sem assinatura, abre | Uma assinatura quebrada quer dizer manifesto alterado depois de assinado, o que a rastreabilidade não admite. Uma cópia sem assinatura, ou num computador sem `ssh-keygen`, abre como antes e diz isso |
| Só projetos se excluem, e para uma Lixeira | Dentro de um projeto, o que sai se retira ou se arquiva, e as versões guardam o que houve: a rastreabilidade não perde nada. O projeto inteiro é a única coisa que sai do Studium, e vai com o histórico para a Lixeira, que o guarda pelo prazo da Configuração geral (30 dias) e o apaga ao abrir o programa depois disso. A origem registra a exclusão e a volta |
| Papéis CRediT opcionais, como eventos da origem | Nada os pede: a ficha abre no título, como antes, e os papéis estão a um Enter. Cada papel dado ou retirado é um evento, com quem e quando, que viaja com a cópia e que as versões anteriores conservam; os papéis em vigor se leem dos eventos. Os nomes em português são os da tradução que o CRediT lista, e a declaração sai também em inglês, com os nomes do padrão |
| Quatro teclas no rodapé; as outras em F1, por função | Uma linha com dezesseis teclas não ajuda a escolher nenhuma. O rodapé mostra a volta, a ajuda e as duas ações que mais se fazem ali; F1 mostra todas, agrupadas pelo que fazem, com os comandos do módulo ao lado. A visão geral e a tela inicial ficam com todas, porque são telas de partida |
| F1 abre a ajuda da tela (STU091) antes da referência (STU090) | Na 1.4.0, os comandos de cada tela se perdiam entre os do módulo inteiro e os demais: o Scriptorium sozinho tem noventa. STU091 mostra só as teclas, os campos e os comandos do que a tela mostra, cada um explicado, e leva o comando escolhido à linha de comando; a referência inteira continua a uma tecla, F1 outra vez. A tabela `screen_commands` é revista com o painel, e um teste impede entrada órfã |
| O texto nasce na obra | Quem escrevia um texto em STU140 o via numa "estrutura do manuscrito" com ordem própria e não o achava na obra: ele nascia fora dela, e incluí-lo era outro passo, noutra tela. Um texto novo entra na obra que o formulário mostra (a principal, ou a da composição de onde veio, logo depois da chamada escolhida), e "nenhuma" o deixa fora; STU140 diz, de cada texto, onde ele está na obra. O arquivo da obra continua só com chamadas |
| Um grupo recebe o seu texto | Escrever a introdução de um capítulo debaixo do título do grupo, no arquivo da obra, tornava a obra inválida: ali só cabem chamadas. F4 num grupo prepara `scriptorium composicao introducao`, e o grupo passa a ser um texto com a mesma chamada, o mesmo nível e as mesmas seções |
| Colunas explicadas com ← e → | O nome de uma coluna nem sempre basta (Situação, Papel, Lapsos). A explicação vai à linha de mensagem, como a do campo de formulário, e não ocupa a tela; quem não precisa não vê nada a mais |
| Tab e Enter fora do rodapé | Valem em toda tela, como num terminal qualquer; o espaço vai para o que é próprio da tela |
| F6 abre as Versões | "Registrar versão" numa tecla não dizia o que era uma versão nem quando ela se faz. A tela das versões mostra o histórico, quando uma versão é registrada e quanto ele ocupa; F6 de novo registra. Abre sobre a tela atual, e F3 volta a ela |
| Versões e documentos recentes em telas próprias | A visão geral responde onde o projeto está; o que mudou e quando tem as suas telas (STU180, STU186), e o espaço vai para a ficha e a agenda |
| Fontes da Bibliotheca fora do histórico | Um PDF no Git ficava duas vezes no projeto e duas vezes na cópia. A fonte fica na pasta e viaja na cópia; a ficha, que está no histórico, guarda o SHA-256, que prova qual arquivo era e acusa uma troca. Um projeto antigo passa a isso numa versão própria |
| O histórico se compacta sozinho, em segundo plano | O Git guarda cada versão em arquivos pequenos até milhares deles, e cada um ocupa um bloco do disco: 83 versões ocupavam 2,7 MB soltas e 62 kB num pacote. O Studium pede o pacote quando há mais de 256 (configurável), depois de uma versão e ao fechar o projeto; na interface, numa linha de execução própria, em prioridade baixa; nunca com `prune` nem expiração do reflog, para que toda versão continue recuperável |
| O arquivo importado é movido | Quem baixa um PDF para a pesquisa o quer no projeto, não em dois lugares; o nome longo da internet fica na ficha, e a pasta guarda um nome curto. No shell, `--mover` é opcional, e sem ela o arquivo é copiado |
| Uma falha de leitura nunca é um arquivo vazio | Uma agenda acima de 2 MB voltou vazia da leitura e foi regravada só com a tarefa nova. `files::load` dá um estado para cada motivo; quem altera usa `load_for_change`, que recusa, e `write_atomic` recusa regravar o que não pôde ser lido, em qualquer módulo |
| A versão do Studium ao lado, não por cima | Quando o arquivo muda por fora entre a leitura e a troca (um editor salvou), juntar textos científicos sozinho seria decidir pela pessoa. A versão do Studium vai para `nome.conflito-<data>-<hora>`, com o mesmo final, e a pessoa escolhe |
| Um bloqueio de escrita por espaço, curto | A conferência e a troca dos arquivos duram milissegundos; um bloqueio por projeto e outro global pediriam uma ordem de aquisição para nada. Leituras nunca esperam, e o sistema solta o bloqueio de um processo que caiu |
| Transação: concluída depois que começou a trocar | Antes da primeira troca, desfazer é só apagar o que foi preparado; depois dela, o conteúdo novo de cada arquivo já está pronto e sincronizado, e concluir não perde nada. A recuperação é pedida pela pessoa (`recuperacao resolve --confirmar`), nunca por idade |
| Versão num índice próprio | O `git add` da pessoa é dela: uma versão do Studium leva só os arquivos da mudança, e o índice da pessoa só muda nesses arquivos, para concordar com a versão |
| Restaurar guarda antes, ou não restaura | Um arquivo grande ou fora do histórico não cabia na versão do estado anterior. A cópia privada fica em `.git/studium/preservados`, fora da cópia `.studium`, lida de volta antes da troca |
| Configuração duvidosa não apaga nada | Um prazo da Lixeira ilegível valia 30 dias em silêncio. O que apaga ou limpa só usa um valor lido e aceito; o resto usa o padrão e avisa |
| Uma pasta nova aparece inteira | Um projeto, uma publicação ou uma cópia importada são montados numa pasta temporária ao lado e postos no lugar com `RENAME_NOREPLACE`. Uma pasta que existe está completa; o que uma queda deixa é um temporário que nunca aparece como projeto e que STU025 mostra como removível |
| Nada escreve sobre uma operação pendente | Marcar o protocolo como "falhou" por cima de uma execução interrompida no meio das trocas deixava protocolo e resultados em desacordo depois da recuperação. Os arquivos de uma operação pendente esperam `recuperacao resolve` |
| Formato mais novo é só leitura | Um registro gravado por um Studium mais novo pode dizer o que esta versão não sabe. Ele aparece como ilegível, com o motivo, e nunca é regravado; campos desconhecidos de um formato aceito continuam nas alterações |
| De um registro ilegível, só o nome | Tipo, formato e estado de uma nota cujo registro não pôde ser lido seriam palpites. A linha mostra o nome e "ilegível", e traço no resto |
| As telas de referência não dependem da máquina | Uma tela que diz se o Pandoc ou o Neovim estão instalados mudava de uma máquina para outra. Os testes de tela rodam com um conjunto fixo de programas: os editores como substitutos que só respondem a ser encontrados, e sem os conversores opcionais |
| Uma tabela de configurações | A Configuração geral, `config define` e `config mostra` leem a mesma tabela: nada configurável fica perdido numa tela, e cada configuração diz para que serve |
| Sem login | O Studium serve a um usuário do sistema por vez, no `~/Studium` dele, sem rede nem compartilhamento. Quem protege o espaço é o próprio sistema: a pasta é 0700, tudo nasce 0600 e 0700 (máscara 077), e STU025 confere. Uma senha do programa protegeria menos que isso e esqueceria-se mais |
| A cópia do projeto leva tudo, até as notas privadas | Ela vai de um Studium a outro da mesma pessoa ou de quem continua o trabalho; a Praesentatio é que escolhe o que sai para outros. A tela da cópia diz isso antes de gravar |
| A origem é só acréscimo, e confere-se pelo histórico | Autoria original e data de criação não mudam: `origem.json` só ganha eventos e coautorias, e cada versão registrada guarda a origem daquele momento. Uma origem alterada à mão é apontada, e a cópia de um projeto assim é recusada. Sem assinatura digital, é evidência de alteração, não impossibilidade: a impressão digital SHA-256 da cópia, mandada por outro canal, completa a garantia |
| Coautoria se acrescenta e nunca se retira | Retirar um nome seria trocar a autoria; acrescentar é reconhecer quem chegou depois |
| A identidade das versões é a de cada instância | Quem continua o projeto em outro Studium assina as versões que faz; as anteriores ficam com quem as fez |
| Várias obras sobre os mesmos textos | Um artigo e o capítulo da tese saem das mesmas seções, cada um com a sua composição de `#+INCLUDE:`; nenhum texto é copiado |
| O trecho levado do diário nasce privado | A escrita pessoal só chega a uma publicação por decisão explícita na ficha da nota |
| Editores sem cópia ao lado do texto | `arquivo~` guardaria o texto inteiro de uma entrada retirada; o histórico do projeto já guarda as versões. `studium-keep-backups` e `g:studium_manter_copias` devolvem o comportamento do editor |
| Experimentos isolados por padrão; o perfil local é dito a cada vez | Um experimento, principalmente o de um projeto recebido, é código de outra pessoa ou de outra época. Isolado, ele não lê a pasta pessoal, não usa a rede nem escreve fora da pasta dele. Sem o Bubblewrap, nada roda "isolado" sem estar: o perfil local é outra opção (`--local`), e num projeto recebido pede `--confirmar` |
| Um só executor isolado | O Investigatio e a Notae rodam código pelo mesmo `isolamento::run`: uma regra de isolamento, um teste, uma lista de limites. A Notae tinha o seu, com outra lista de pastas e de limites |
| Publicar não se interrompe | O cancelamento encerra o programa e o que ele começou; quando o programa já terminou e os resultados estão entrando no projeto, cortar deixaria a troca pela metade para a recuperação. A execução diz "publicando" e o cancelamento espera |
| As operações vêm do disco | STU010 lê o estado de cada execução, os diários das operações interrompidas e a lista dos backups: a tela diz o mesmo depois de fechar e abrir o Studium, e nada depende de um processo que já não existe. Só o comando lento da própria interface é lembrado em memória |
| Backup em `tar.gz`, cifrado pelo `age` | Um formato que qualquer sistema abre sem o Studium (`tar -xzf`), com o SHA-256 de cada arquivo num manifesto e o do todo ao lado. O `age` cifra para chaves age ou para a chave SSH que a pessoa já tem, ou por senha; o Studium nunca vê a senha nem a chave privada. Restaurar só numa pasta nova, conferida antes de aparecer |
| O Diarium fica fora do backup, a menos que se peça | O diário é pessoal; um backup levado a um disco compartilhado não deve levá-lo sem que a pessoa diga |
| Confiar numa chave é uma decisão | A primeira cópia de uma chave a torna vista, não confiável: confirmar (de preferência depois de conferir a impressão digital com a pessoa) e revogar são decisões registradas, com data, que a tela mostra. Uma chave revogada recusa as cópias; uma divergência de nome ou de chave espera a decisão |
| O diagnóstico só lê | Ele pergunta a versão de cada programa e confere o espaço, sem instalar, criar ou enviar nada. O relatório exportado troca a pasta pessoal e o espaço por nomes, para ser mandado a alguém |
| A auditoria aponta; o reparo faz só o que tem uma resposta | Refazer `referencias.bib` dos registros (as linhas escritas à mão ficam) e remover temporários de processos que terminaram não pedem decisão. Uma fonte alterada, uma nota ilegível ou uma origem divergente pedem: a auditoria diz o código, o caminho, o que afeta e o que fazer, e nunca chama uma divergência de fraude |
| O identificador vai escrito com o cartão | Um identificador feito da pergunta mudava quando a pergunta mudava, e as revisões ficavam sem dono. `#+MEMORIA[id]:` e `:ID:` levam o identificador com o cartão para onde ele for; `memoria ids` os escreve depois de mostrar, e o que é ambíguo fica com a pessoa, nunca adivinhado |
| O índice da busca fica fora do projeto | É derivado e descartável: no cache do usuário, nunca numa versão, numa cópia ou num backup. O texto encontrado é sempre o do arquivo; o índice só escolhe onde procurar |
| A sessão guarda identificadores, não textos | Voltar à linha em que se parou pede o identificador da linha, não o título nem a busca; o estado da tela de uma pessoa não é pesquisa e não vira versão |
| Uma tecla própria vira a tecla de função | Os painéis continuam conhecendo só F1 a F12 e as letras; a tradução fica antes deles, e o rodapé mostra a tecla que funciona naquele terminal |
| Código 2 para o que não foi entendido | Um script distingue "não fiz porque a linha estava errada" de "tentei e falhou", como nos utilitários do sistema |
| Registro local de falhas, sem conteúdo | Para entender uma falha é preciso saber o que falhou, não o que a pessoa escrevia. O registro guarda códigos, módulos, operações e o erro do sistema; nunca títulos, textos, caminhos de conteúdo, chaves ou senhas |
| Os resultados são os de uma execução | Mostrar os arquivos da última execução que deu certo, misturados aos de outra, tirava a quem lê a pergunta "de onde veio este número". A execução ativa troca com o protocolo e o manifesto numa transação, e uma falha não a muda |
| Um p-valor só com o teste que o produziu | Um número sem o método parece um resultado e não é; nos arquivos antigos ele fica guardado e não aparece |
| Números dos resultados com vírgula decimal na tela | A tela fala português (seção 4); os arquivos de resultado ficam com ponto, como os programas os escrevem |
| A consulta só preenche o vazio | O que a pessoa escreveu é dela. O que um serviço diz de diferente fica ao lado, com a fonte e a data, até ela decidir |
| Consultas guardadas não se renovam sozinhas | Abrir uma tela não é pedir uma consulta. Um cache vencido serve, com a idade dita, quando a rede falha; só um pedido vai à rede |
| Um lote roda uma execução de cada vez | A reserva por experimento é a garantia de que duas execuções não publicam ao mesmo tempo; o lote passa por ela, item a item, e não troca os resultados do experimento |
| A matriz de literatura é escrita pela pessoa | Nenhuma célula é preenchida pelo programa. A matriz se mostra e se exporta por comandos; uma tela própria fica para uma versão seguinte |
| Os vínculos de uma nota são uma tabela, nos dois sentidos (STU127) | O que se apoia numa nota e em que ela se apoia é uma pergunta só; a situação do outro lado (ativa, ausente, quebrada) fica na mesma linha, em palavras. |
| O cronograma não edita datas (STU164) | Arrastar uma barra mudaria o compromisso da pessoa sem prévia; a mudança é um comando (`agenda adia`, `agenda replaneja`), que mostra antes e registra o motivo. |
| A semana mostra contagens, não notas (STU165) | "N de M atividades previstas concluídas" é um fato; uma nota de produtividade seria um juízo que o programa não tem como fazer. |
| Planejado e realizado se distinguem pela forma, não só pela cor | Traço fino e traço grosso, e a situação escrita ao lado: sem cor (`NO_COLOR`), o cronograma continua completo. |
| Publica-se a prévia aprovada, byte a byte | O que a pessoa viu é o que sai. A confirmação confere a prévia, as fontes e o que o pacote daria agora; se algo mudou, pede uma prévia nova, em vez de publicar o que ninguém viu |
| A limpeza de uma figura é numa cópia | O original da pessoa não muda; o pacote leva a cópia limpa, e o manifesto diz o que saiu de cada uma, com as duas impressões digitais. Um formato que o Studium não sabe ler (PDF, TIFF) não passa por "limpo": espera uma decisão escrita (`--aceitar-sem-limpeza`), que fica no manifesto |
| A edição anônima lista, não apaga | O nome num agradecimento ou numa autocitação é um juízo da pessoa: o Studium tira a autoria e os metadados que são dele e diz o que no texto ainda pode identificar, na linha. Nenhuma anonimização automática é garantida, e a mensagem diz isso |
| Um aviso se aceita com motivo; um crítico, nunca | Uma chave antiga pode estar certa; uma chave que a Bibliotheca não tem não está. O aceite fica num arquivo ao lado da obra, com quem e quando, e o texto não muda |
| A pendência de fundamentação é escrita pela pessoa | Decidir que uma frase sem citação precisa de uma seria julgar o conteúdo. `#+PENDENTE:` é a marca que ela põe e tira; nunca sai na exportação |
| Elementos gerados ficam na composição, não nos textos | A capa, o sumário e as listas se fazem na exportação, da ficha e da obra; escrevê-los num texto da pessoa os deixaria velhos na primeira mudança |
| Transclusão fixada pela versão guardada da nota | A versão fixada é a que as versões da nota já guardam, julgada pelo estado epistêmico que tinha; só um arquivo sem versões ganha uma cópia, em `Scriptorium/Fixadas/`, com a impressão digital que a chamada carrega |
| Comentários de revisão fora do texto | Um comentário dentro do Org iria para a exportação, ou exigiria uma limpeza que poderia errar. Fora, ancorado pelo trecho e pela linha, ele diz quando o texto se moveu |
| O Studium não envia nada | Uma submissão é registrada, congelada e conferida, mas a pessoa é que envia: nenhuma rede, nenhuma conta, nenhum "enviado" sem ela dizer |
| A ficha de pré-verificação não certifica | Cada regra diz se o Studium a confere, se a exportação a aplica ou se fica à mão, e de onde veio; quem aceita ou recusa é o periódico, a banca ou a instituição |
| O conversor roda isolado quando pode | Um texto Org pode pedir ao Pandoc que leia outros arquivos; isolado, ele só lê o projeto e os modelos do TeX, sem a pasta pessoal nem a rede. As diretivas que leem fora são recusadas antes, isolado ou não |
| Revisão, submissões, perfis e reuniões sem tela nova na 0.19 | São registros que se fazem uma vez por rodada ou por reunião, e os comandos já mostram o que há; uma tela própria espera o uso dizer o que ela deve responder. Tudo está no lançador e na ajuda |
| Uma tela que falha não leva a interface junto | Um erro num painel é de um painel: a moldura continua, a pessoa volta com F3 e o motivo fica à vista. Encerrar o programa perderia o que estava na linha de comando e a posição em todas as telas abertas (5.1) |
| Um perfil da pessoa que não se lê é dito, nunca trocado | Um `Templates/Perfis/abnt.json` com um erro de digitação não pode fazer a exportação usar em silêncio o perfil embutido de mesmo nome: a pessoa pensaria que as margens dela foram aplicadas. A listagem, o comando que o pede e o diagnóstico dizem o arquivo e o primeiro problema |
| Sem `IFileSystem` nem `Result<T, E>` | As garantias que importam (não seguir vínculos, gravar de forma atômica e durável, `openat2`, permissões) só existem no sistema de arquivos de verdade, e os testes rodam nele, em pastas temporárias, com pontos de injeção de falha (`files::faults`). As exceções carregam a frase que a pessoa lê; a fronteira (interface e shell) as converte, e o teste `tela_que_falha_nao_derruba_a_interface` confere a da interface |

### Notae

- STU120 é o catálogo do projeto, com leitura rápida quando há largura e o navegador de arquivos em `P`. STU121 e STU123 são formulários (Ctrl+S); STU122, a ficha somente de leitura; STU124, a linha do tempo; STU126, a agenda das entradas vinculadas; STU127, os vínculos da nota nos dois sentidos, com a situação de cada um. O filtro segue a sintaxe da Bibliotheca.
- Operações destrutivas não excluem notas: `d` e `r` arquivam e restauram, com confirmação; a nota arquivada aparece riscada e também escrita.
- O estado epistêmico (não classificada, hipótese, em verificação, confirmado, refutado, especulação) é texto, separado do arquivamento; nenhuma cor é a única indicação de certeza.
- Ações específicas passam pela linha de comando (8.4); não há diálogo. Alt+n prepara uma captura em qualquer painel do projeto, fora de campos ativos.
- O leitor mostra os blocos de código com as tintas da paleta. A verificação de espelhos do Scriptorium e a sincronização são comandos explícitos; a tela só avisa.
