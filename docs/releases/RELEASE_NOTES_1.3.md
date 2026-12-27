# Studium 1.3.0 — Dictionarium

Entrega de implementação, 26/12/2026. O catálogo científico do Scriptorium
é compartilhado pelo terminal e pelos três editores, sem novos serviços ou
dependências C++. Ver [DICIONARIO.md](../modulos/DICIONARIO.md) para o contrato v1,
comandos, atalhos, exemplos e limitações.

- Pesquisa local por metadados e identificadores tipados.
- Controle de disponibilidade, duplicatas e alterações de fontes.
- Inserção nativa no editor, com localizadores e rodapés autorizados.
- Validação de buffer e consulta inversa por texto e obra.
- Biblioteca STU142 ampliada preservando as regras de DESIGN.md.

Não há migração obrigatória de pesquisas 1.2. Reinstale os componentes
opcionais dos editores depois de atualizar o binário. Conservam-se os
formatos abertos, a estrutura de obras e a política de publicação.

A publicação da versão exige aprovação no THEO, CI e verificação do
pacote Debian. Não há alteração de tags ou publicação automática.
Exemplaria (modelos externos de publicação) continua no escopo 1.4.
