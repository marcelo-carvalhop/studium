# Verificação do módulo Bibliotheca

Checklist da seção 13 de DESIGN.md:

- Painéis STU110, STU111, STU112, STU113, STU114 e STU116 verificados por renderização textual em 80×24, 100×30 e 120×36. STU115 reutiliza o leitor já existente.
- A primeira seção responde à questão principal do painel: catálogo, fonte/cadastro, ficha, histórico ou estilos. Os formulários rolam, sem janelas modais.
- Cores, sinais, fonte, seleção e atributos são os tokens da infraestrutura existente. O risco de referências retiradas usa kStrike e a situação textual, não depende da cor.
- Contagens resumem o catálogo. A ficha mostra a origem atual uma única vez e as demais versões em separado. A barra de estado permanece comum.
- A saída textual funciona sem cor; a retirada continua identificada pela palavra “retirada”.
- Datas, contagens e estados têm rótulo; quando completa a data é exibida no formato brasileiro na ficha e no histórico.
- Estados vazios mostram ausência e acesso ao cadastro ou criação de textos; estilos não instalados são diferenciados.
- Os comandos de criação, alteração, abertura, captura, retirada, restauração, histórico, etiquetas, notas, ensaios, instalação e exportação pertencem ao registro comum. Ocultação e filtros também possuem opções da listagem CLI.
- Teclas de função de navegação, edição, novo, voltar e busca do projeto mantêm as convenções do guia. A Bibliotheca substitui o antigo painel genérico do módulo; fichamentos continuam acessíveis.
- Composição pela infraestrutura de Table, Form, Pager, field, section e field_lines. Não há uma segunda moldura ou cores literais.
- As telas de referência afetadas foram atualizadas junto ao código; os testes de regressão incluem os painéis novos.

O ambiente de implementação dispunha de GCC 14, mas não de CMake. O build nativo do repositório (tools/build.sh) foi utilizado, e as mesmas unidades de teste de tests/CMakeLists.txt foram compiladas e executadas diretamente com GCC. Também foram feitos testes de HTTP local real, falha simulada de curl e formatação de CSL local com Pandoc. Não foi testado download real dos estilos externos, nem a abertura por um visualizador gráfico em Linux Mint/Cinnamon.
