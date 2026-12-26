# Studium 1.2.0 — Compositio

Preparação da versão estável, 26/12/2026. Consolida os fundamentos 1.1 e
a composição avançada 1.2. GPL-3.0-or-later, C++20, Linux e arquivos locais.
Nenhuma nova dependência de serviço de rede ou inteligência artificial.

## O que mudou

- **Projeto e obra:** uma pesquisa pode sustentar artigo, monografia, capítulo
  de livro ou relatório; os campos editoriais pertencem a cada obra.
- **Árvore:** chamadas estáveis e hierárquicas, grupos sem arquivo e
  fragmentos Org por CUSTOM_ID; mover, retirar e restaurar preserva o texto.
- **Documento:** sumário, listas, glossário, índice e referências cruzadas
  calculados por obra. Leitura por chamada e prévia PDF sob demanda.
- **Ficha:** título, tipo, norma, autoria, idioma, afiliações, resumo,
  palavras-chave, perfil, objetivo editorial privado, meta e prazo vinculado.
- **Redação:** promoção explícita do conteúdo publicável do Notae, com
  revisão e proveniência.
- **Edição:** manifesto e SHA-256, bibliografia selecionada, figuras,
  insumos e versões das ferramentas preservados para conferência posterior.
- **Auditoria:** integridade das fontes, chaves, hierarquia, vínculos e
  conteúdos privados. Publicação não substitui resultado anterior quando
  há falha identificada na conversão ou alteração concorrente do destino.

## Compatibilidade

A instalação não deve alterar pesquisas existentes. Os arquivos legados
continuam legíveis; as composições podem ser adotadas explicitamente pelo
comando de migração em lote, com plano prévio e transação recuperável.
Novas pesquisas não têm chamadas implícitas. Os esquemas mais novos
podem não ser legíveis pela versão anterior: rollback de binário não
equivale a rollback dos dados. Faça backup verificado antes da migração.

## Limites

- Os mecanismos editoriais não certificam conformidade com uma norma,
  veracidade científica ou ausência de toda informação sensível.
- Edição congelada preserva insumos e evidências, não garante reprodução
  idêntica em versões diferentes de Pandoc e TeX.
- Conversão real exige as ferramentas do formato; PDF pede o motor LaTeX,
  DOCX/ODT com SVG podem precisar de librsvg2-bin. Revisar as figuras.
- Em exportação comum, o fallback local sem Bubblewrap é informado.
  Sob rigor ou para edições congeladas, somente mediante autorização
  explícita, para conteúdo confiável. Não desabilitar proteções do sistema.
- O dicionário unificado para editores e a importação de modelos de
  publicação externos estão fora desta versão (1.3 e 1.4).

## Evidências e estado de liberação

O mantenedor confirmou todos os testes da aplicação no THEO após a
correção da etapa 7. Os ensaios automatizados incluem legado, subárvores,
promoção, transclusões, edição congelada, privacidade e conflito durante
publicação; há testes reais de conversores e integração de editores
condicionados à disponibilidade das ferramentas. A homologação exata da
árvore com os metadados 1.2.0, a CI e a validação Debian final são gates
distintos. O status de publicação deve ser confirmado no
[roteiro de liberação](LIBERACAO_1.2.md).
