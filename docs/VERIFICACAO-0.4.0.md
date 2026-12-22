# Verificação — Notae 0.4.0

## Seção 13 de DESIGN.md

- [x] STU120, 121, 122, 123, 124 e 126 lidos em texto, linha por linha, em 80×24, 100×30 e 120×36. As tabelas reduzem colunas secundárias e abreviam texto longo; os valores permanecem acessíveis na ficha e no guia.
- [x] As telas respondem respectivamente quais são as notas, como registrar uma nota, quais são os vínculos, como alterar a ficha, quando ocorreram eventos e quais são os compromissos vinculados. Os dados principais ficam no início.
- [x] Cores semânticas por Ink, sem códigos cromáticos novos. A cor não é o único meio de identificar estados (arquivada, ausente, legada, concluída).
- [x] Os dados da ficha não são repetidos no corpo da mesma tela; cabeçalho, contagem e posição seguem a moldura comum. A linha de ajuda pode mostrar texto abreviado da linha selecionada, como nas demais tabelas.
- [x] Revisão em NO_COLOR=1; os estados são textuais.
- [x] Contagens flexionadas; datas e horas no padrão existente.
- [x] Estados vazios do catálogo, histórico e tarefas indicam o próximo passo. F1 explica cada formulário, ficha e listagem.
- [x] Operações têm comandos no registro único; edição de agenda usa o mecanismo anterior.
- [x] Teclas e códigos anteriores preservados; acessos novos usam N/V e atalhos contextuais.
- [x] Table, Form, Pager, seção e campos são reutilizados. Nenhuma leitura de disco/rede dentro de draw().
- [x] Testes automatizados e referências das telas atualizados; figuras geradas pelo executável.

## Testes

Compilação GCC C++20 por tools/build.sh (CMake não estava instalado no ambiente). As seis suítes foram compiladas e executadas diretamente:

| Suíte | Testes | Falhas |
|---|---:|---:|
| base | 14 | 0 |
| core | 21 | 0 |
| panels | 19 | 0 |
| design | 15 | 0 |
| bibliotheca | 11 | 0 |
| notae | 8 | 0 |
| Total | 88 | 0 |

Os casos novos abrangem cadastro e filtros, vínculos e backlinks, recuperação de notas, incorporação de documentos legados, diário por data, integração da Agenda com prazos e alterações, referências e ensaios da Bibliotheca, expansão de trechos nos três formatos, modelos de tabela/fórmula/código/citação, registro após edição e navegação contextual. A suíte de design percorre tamanhos de terminal menores e maiores, endereços numéricos e guias F1. A suíte de painéis inclui terminal real via PTY.

## Limites da verificação

O teste de edição usa um editor simulado que altera o conteúdo, não uma sessão interativa real de Emacs ou Vim. A instalação e o uso no Linux Mint do usuário ainda precisam ser verificados. Os serviços externos da Bibliotheca continuam simulados nos testes existentes; o Notae não introduz serviços externos. O resolvedor de trechos não é um compilador LaTeX/Pandoc e não avalia a qualidade científica nem executa código. A conversão de checklists em tarefas exige criação explícita. Edições externas devem ser registradas com notae registra para figurar no histórico próprio. A matriz de literatura manual permanece como possibilidade de evolução.
