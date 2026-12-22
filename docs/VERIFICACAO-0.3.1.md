# Verificação — Bibliotheca 0.3.1

Checklist da seção 13 de DESIGN.md:

- As telas de catálogo e ficha pendente foram lidas em texto nos tamanhos 80×24, 100×30 e 120×36; os testes de design exercitam todos os painéis.
- STU110 responde quais referências existem e se têm fonte; STU112 responde o que são, o que falta e quando foram consultadas. A situação e os campos essenciais estão no início.
- Usa exclusivamente cores, atributos e símbolos do tema existente. O estado pendente independe da cor.
- O resumo apresenta contagem por situação; as linhas identificam registros. O histórico e a ficha separam acesso web de abertura local. A ficha identifica a proveniência por campo, sem repetir valores bibliográficos nela.
- A renderização textual é compreensível sem cores.
- Número de consultas e estados têm rótulos; as datas resumidas do catálogo têm formato dia/mês/ano. O instante integral permanece no JSON e no histórico.
- O catálogo vazio orienta o cadastro; o filtro sem resultados orienta a alteração; fonte pendente orienta atualização.
- Os comandos bibliográficos estão no registro comum; a filtragem de STU110 e da CLI usa o mesmo predicado.
- F1–F9, g/G de navegação e as teclas anteriores foram preservadas conforme as regras do guia. DOI usa D maiúsculo.
- Table, field, section, Pager e LineEdit são os componentes existentes. Nenhum acesso à rede ou ao disco foi introduzido em draw().
- As referências textuais e as figuras de documentação foram regeneradas para a versão nova. A suíte contém 75 testes.

Ambiente: GCC, compilação pelo script tools/build.sh (CMake indisponível), cinco executáveis de teste compilados diretamente. Testou-se a conversão real de BibTeX e RIS com Pandoc, a extração de título, autoria e DOI de um PDF real sintético com Poppler, importação CSL JSON, duplicatas, anexação posterior, filtragem, proveniência, consulta local, respostas Crossref/DOI simuladas e falha do serviço. Não houve conexão real com a API Crossref (timeout de rede neste ambiente); a requisição real e o visualizador externo precisam de validação no computador do usuário. OCR, extração HTML e importação dos bancos nativos dos gerenciadores não fazem parte da versão. Registros de simples solicitação anteriores não são considerados aberturas confirmadas.
