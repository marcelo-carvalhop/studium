# Incremento de interface e composição editorial

Base: `35632571dc9f806750ca231af006fe53ed452a71` (Studium 0.16.0).
Este lote é independente do desenvolvimento da versão 0.17. Não altera a versão
declarada, não modifica o formato de origem histórica, não introduz dependências
C++ e não pressupõe a disponibilidade de conexão. A especificação de interface
(revisão 3, 95 requisitos) é o plano mais amplo; este é um registro de escopo
implementado, não uma declaração de conformidade integral.

## Alterações e relação com a especificação

| Requisito | Incremento | Limite |
|---|---|---|
| UI-ORG-001/002 | STU000 prioriza projetos e compromissos; não expõe pergunta de pesquisa antes de entrar no projeto. Configuração normal está em STU020; falhas de proteção, Git ou chave continuam visíveis. | Não reformula a agenda global nem elimina suas funções existentes. |
| UI-ORG-003 | STU100 simplifica a ficha a natureza, entrega, orientação, prazo, autoria e norma quando há espaço; STU103 mantém dados institucionais. | Calendário, régua, símbolos, acesso 1–7 e zonas continuam existentes. |
| UI-CMD-008/010, UI-ORG-009 | Identidade das linhas em composição, obras, bibliotecas e compromissos; ações pendentes desfeitas quando a lista esvazia. Obra retirada no disco não é substituída silenciosamente pela principal. | Revisão de identidade nos demais painéis permanece incremental. |
| UI-AUT-002/003/004 | STU148, cadastro existente de coautoria, lista ordenada por obra, herança compatível com obras antigas, histórico independente, confirmação de retirada editorial. | Nomes existentes servem como identidade provisória; falta ficha de pessoa com ID, ORCID, afiliação e autor correspondente (UI-AUT-001). |
| UI-AUT-005/006 | Autoria em Org compilado, metadados estruturados para Pandoc, validação de nomes e duplicidade, lista crítica na auditoria. | Não há anonimização, afiliações ou declaração de conformidade com critérios de autoria. |
| UI-ROD-001/002/003 | Rodapé Org nomeado, inserção explícita na posição de arquivo salvo, seleção de trecho publicável do Notae com fonte fixada e proveniência local. | Biblioteca dedicada, edição no buffer não salvo via integração, revisão de cópia viva e inspeção do estado da origem ainda não estão disponíveis. |
| UI-ROD-004/005/006/007 | Numeração pelo primeiro uso; escopo por arquivo; validação de ausentes, duplicados e órfãos; leitura/transcrição; exportação e histórico. | Rodapés repetidos exportam somente em Org, pois Pandoc replica notas nos outros formatos. Rodapés inline não recebem numeração na leitura e não podem coexistir com os nomeados nesta etapa. |
| UI-EDI-001/002/003/004/010/012 | Tipos semânticos pré e pós-textuais: dedicatória, epígrafe, agradecimentos, prefácio, resumo em outro idioma, lista de siglas, declarações, apêndice, anexo, glossário, posfácio. Ordenação inicial e propriedade de título não numerado. | São textos manuais; não há produção automática de conteúdo, formulário de declarações, lista de abreviaturas gerada, nem validação normativa especializada destes tipos. |
| UI-VER-003/005 | Testes de autoria, rodapés, notas privadas, reordenação, integridade histórica, ações pendentes e snapshots; STU148 em 80/100/120 colunas com NO_COLOR. | Não equivale a revisão completa dos 95 requisitos nem teste manual em todos os terminais. |

## Compatibilidade dos formatos

Inspeção em ambiente Linux com Pandoc instalado, usando uma obra sintética com
dois autores ordenados e um rodapé de uma chamada. A autoria é conservada
separadamente na entrada do conversor (o leitor Org do Pandoc por si só concatena
as linhas AUTHOR em um único campo). Os dados de proveniência ficam no projeto.

| Formato | Resultado observado |
|---|---|
| Org | Exportado; linhas AUTHOR e chamada/definição de rodapé preservadas. |
| LaTeX | Exportado; autores em ordem e comando de rodapé nativo. |
| TXT | Exportado; autoria e marcação textual numerada da nota. |
| HTML | Exportado; metadados e elementos separados de autoria, nota com âncora. |
| DOCX | Exportado; texto do rodapé em `word/footnotes.xml`. |
| ODT | Exportado; autores e conteúdo da nota em `content.xml`. |
| PDF | Não validado: o TeX do ambiente não contém `pdflatex.fmt`. A tentativa falhou sem criar um PDF apresentado como válido. |

A matriz não atesta conformidade integral ABNT/APA, nem fidelidade de estilos
de instituições específicas. A conversão que não preserve chamadas repetidas
é recusada em vez de exportar numeração diferente da apresentada na leitura.

## Integração futura com 0.17

A evolução técnica pode incorporar este lote por merge ou cherry-pick; não
substituir a estrutura de módulos nem criar segundo catálogo de autores.
Ao implementar IDs de pessoas, migrar referências a nomes com verificação
explícita de ambiguidades (não fundir homônimos). Ao introduzir o resolvedor
editorial comum, reaproveitar as chamadas Org, a origem por arquivo e a
numeração para não duplicar compiladores ou dados, e unificar auditoria e
verificação de privacidade entre Scriptorium e Praesentatio.

Prioridade restante: cadastro editorial persistente e anonimização, revisão de
trechos fixados e biblioteca de rodapés, exportação de chamadas repetidas com
numeração fiel, sumário/listas automáticas e referências cruzadas para todos os
objetos, semântica de listas/ênfase, notas finais e aparato crítico, revisão de
catálogos, mensagens, comandos e acessibilidade dos demais módulos.
