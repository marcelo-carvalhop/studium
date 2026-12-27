# 0.19.0 — Editio

O que sai do projeto, e como sai: a obra composta com os seus objetos numerados, glossário, índice e os elementos que a norma pede; a auditoria que diz, linha a linha, o que impede a exportação e o que é um aviso que se aceita com um motivo; transclusões que se fixam numa versão; uma exportação conferida, isolada quando o sistema permite, que nunca troca uma boa por uma vazia; comentários de revisão fora do texto; submissões com rodadas congeladas; perfis de formatação com a fonte de cada regra. Na Praesentatio, a publicação passa a ser a prévia aprovada, byte a byte, com as figuras limpas de metadados, uma edição anônima para avaliação cega, a comparação de edições, perfis de destinatário, reuniões de orientação e relatórios de mudanças.

Os projetos não mudam de formato: espaços das versões 0.6.0 a 0.18.0 abrem sem conversão. O que a 0.19.0 acrescenta são arquivos novos (`Scriptorium/Revisao/`, `Scriptorium/Submissoes/`, `Scriptorium/Fixadas/`, `Scriptorium/Glossario/`, `Praesentatio/previas/`, `Praesentatio/Reunioes/`, `Praesentatio/relatorios/`) e campos novos, que as versões anteriores ignoram. A única mudança de uso: `praesentatio publica` sem `--confirmar` agora prepara a prévia e para (PRE-004).

Os detalhes estão em [SCRIPTORIUM.md](../modulos/SCRIPTORIUM.md) e [PRAESENTATIO.md](../modulos/PRAESENTATIO.md).

## Rastreabilidade

| ID | Prioridade | Situação | Onde | Teste |
|---|---|---|---|---|
| SCR-001 | P2 | feito | rótulos e legendas de tabelas, equações e códigos; numeração pela obra, por capítulo num livro; chamadas `[[fig:]]`, `[[tab:]]`, `[[eq:]]`, `[[cod:]]`; `scriptorium objetos`; biblioteca "Objetos" para os editores | `scr_001_objetos_e_numeracao` |
| SCR-002 | P2 | feito | `Scriptorium/Glossario/glossario.org`, `[[gls:id]]`, lista de siglas, glossário, `#+INDEX:` paginado pelo LaTeX (`makeidx`, `latexmk`); `scriptorium glossario`, `scriptorium indice` | `scr_002_glossario_siglas_e_indice` |
| SCR-003 | P2 | feito | formatos capa, folha de rosto, introdução, contribuições; elementos gerados (`elemento:…`) postos pela obra na ordem da NBR 14724; `scriptorium composicao elemento`, `G` na STU143; referências no lugar escolhido | `scr_003_estrutura_academica` |
| SCR-004 | P1 | feito | auditoria com categoria e linha: chave ausente, retirada, antiga, fonte ausente, figura ausente, nota não confirmada, `#+PENDENTE:`; `--rigor`; `scriptorium composicao aceita`; a exportação pára nos críticos | `scr_004_auditoria_de_citacoes_e_afirmacoes`, `reg_pre_002_email_nao_e_citacao` |
| SCR-005 | P1 | feito | `{{notae:id@v0002}}`, `#+TRANSCLUIR: … :fixada <hash>`, cópias em `Scriptorium/Fixadas`; `scriptorium transclusoes`, `scriptorium transclusao fixa|atualiza|viva` | `scr_005_transclusoes_vivas_e_fixadas` |
| SCR-006 | P2 | feito | âncora da sessão de transcrição pelo começo do texto e pela linha; peças nunca repetidas; o que excede a folha é dividido, o resto não | `scr_006_sessao_de_transcricao` |
| SCR-007 | P2 | feito | `scriptorium compara` (versões de um texto ou da obra, `--conteudo`); `core/revisao`: comentários ancorados fora do texto, `scriptorium comentario …` | `scr_007_comparacao_e_comentarios` |
| SCR-008 | P2 | feito | `core/submissoes`: rodadas congeladas com SHA-256, envio declarado, pareceres, respostas, `scriptorium submissao …` | `scr_008_gestao_de_submissoes` |
| SCR-009 | P2 | feito | `core/perfis`, `templates/perfis/` (ABNT, APA, IEEE, Vancouver, Chicago, SBC, ACM, Abakós), `Templates/Perfis/`, `scriptorium exportar-manuscrito --perfil` | `scr_009_011_perfis_e_pre_verificacao` |
| SCR-010 | P1 | feito | Pandoc isolado pelo Bubblewrap quando possível; diretivas `#+INCLUDE` e arquivos fora do projeto recusados; saída conferida por formato; perdas de representação ditas; falhas guardadas em `Scriptorium/Exportacoes/falhas/`; versão do Pandoc e do citeproc conferida | `scr_010_exportacao_robusta` |
| SCR-011 | P2 | feito | `scriptorium perfil confere`: verificação automática, aplicada na exportação ou à mão, com a violação exata | `scr_009_011_perfis_e_pre_verificacao` |
| PRE-001 | P2 | feito | `templates/destinatarios/`, `praesentatio destinatarios`, `praesentatio novo --perfil`, `praesentatio perfil`; tipos fora do perfil são críticos; detalhe resumido | `pre_001_perfis_de_destinatario` |
| PRE-002 | P1 | feito | `core/anonimato`; `--anonimo`; edição em `envio/`, figuras renomeadas, PDF sem campos; lista de possíveis identificadores; identificador dentro de um arquivo que não se limpa é crítico | `pre_002_edicao_anonima`, `pre_002_possiveis_identificadores` |
| PRE-003 | P1 | feito | `core/limpeza`: PNG, JPEG, GIF e SVG limpos numa cópia; conteúdo ativo e busca externa críticos; formato sem leitor pede `--aceitar-sem-limpeza`, que fica no manifesto | `pre_003_ativos_limpos_e_decisao`, `pre_003_jpeg_sem_exif_gps`, `pre_003_png_e_gif`, `pre_003_svg_metadados_e_conteudo_ativo`, `fuzz_limpeza` |
| PRE-004 | P0 | feito | `praesentatio prepara`; `praesentatio publica --confirmar` publica os bytes da prévia, depois de conferir prévia, fontes e o que o pacote daria agora | `pre_004_previa_aprovada_e_publicacao_identica`, `reg_pre_004_nota_privada_transcluida` |
| PRE-005 | P2 | feito | `praesentatio verifica`, `praesentatio compara` | `pre_005_edicoes_congeladas_e_comparadas` |
| PRE-006 | P2 | feito | `Praesentatio/Reunioes/`, `praesentatio reuniao nova|compromisso|ata`, `praesentatio reunioes`; compromissos lidos pela Agenda onde estão | `pre_006_reunioes_de_orientacao` |
| PRE-007 | P2 | feito | os comentários de revisão em publicações: `praesentatio parecer importa|responde|resolve|exporta`, `praesentatio pareceres --contra` | `pre_007_pareceres_de_terceiros` |
| PRE-008 | P3 | adiado | Beamer: depois da 1.0, como decidido | — |
| PRE-009 | P2 | feito | `praesentatio mudancas`, estados dos textos no manifesto da prévia | `pre_009_relatorio_de_mudancas` |

## Decisões

- A publicação é a prévia que a pessoa viu: os bytes dela, conferidos. Se uma fonte, a prévia ou o que o pacote daria agora mudou, é preciso preparar de novo. Um crítico não tem atalho, na linha de comando nem na interface.
- O original de uma figura nunca muda: sai uma cópia sem metadados, com a impressão digital do original e da cópia no manifesto. O Studium lê PNG, JPEG, GIF e SVG com leitores próprios, limitados e testados com fuzzing; para os outros formatos não promete nada: a pessoa decide, e a decisão fica escrita.
- Nenhum anonimato é absoluto. A edição anônima tira os campos que o Studium escreve e lista o que pode identificar no texto; o texto e o assunto continuam a dizer coisas que só a pessoa pode julgar. O manifesto, que nomeia a autoria, fica ao lado da pasta `envio/`, nunca dentro.
- O `@` de um e-mail não é uma citação. Até a 0.18.0, um endereço num texto bloqueava um pacote como "citação sem referência".
- Um aviso se aceita com um motivo, que fica em `Scriptorium/Estrutura/<obra>.aceites.json`; um crítico não se aceita, e uma pendência de fundamentação se resolve no texto. A auditoria mostra primeiro o que impede, depois o que pede atenção, e por último o que foi aceito.
- Os arquivos que a 0.19.0 escreve dizem o formato e a versão (`studium-aceites`, `studium-comentarios`, `studium-submissao`, versão 1), como os da 0.17.0: um arquivo de um Studium mais novo é mostrado e nunca alterado, e o que esta versão não conhece num comentário ou numa submissão continua nas alterações.
- Uma versão fixada de nota é julgada pelo estado epistêmico que o texto dela tinha quando foi guardada; cada versão guarda esse estado.
- A exportação nunca troca uma exportação boa por uma pior: o conversor trabalha numa pasta à parte, a saída é conferida, e só então substitui a anterior. O que o conversor recebeu e disse fica para ver.
- Na exportação, o `--sandbox` do Pandoc não serve: com ele, a versão dos pacotes do Debian e do Ubuntu deixa de ler os próprios modelos. O isolamento é o do Bubblewrap, o mesmo dos experimentos; sem ele, ou com o Pandoc ou o LaTeX instalados fora das pastas do sistema (na pasta pessoal, em `/opt`), o conversor roda como a pessoa, e a mensagem diz, em vez de falhar como se o programa não existisse. O `--sandbox` continua onde o Pandoc só lê uma bibliografia ou um estilo.
- Os elementos gerados (capa, folha de rosto, listas, sumário, referências, glossário, índice) entram na obra como um texto, na ordem da NBR 14724, e a pessoa os move como move os textos; nenhum é escrito num texto dela.
- Os compromissos de uma reunião são tarefas da Agenda escritas na própria ata: nunca copiados, nunca duplicados.
- Um perfil de formatação cita a norma, a versão e onde foi lida. Os embutidos dizem que os seus valores são da prática corrente; o da Abakós vem do modelo LaTeX publicado pela revista no Overleaf, e pede que as diretrizes vigentes sejam conferidas. Nenhuma ficha certifica conformidade.
- Um perfil de destinatário é uma conveniência: nunca acrescenta um item; só recusa os tipos que não leva.
