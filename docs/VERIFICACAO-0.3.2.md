# Verificação — Bibliotheca 0.3.2

Checklist de DESIGN.md:

- Catálogo e ficha preservam a moldura, hierarquia e componentes existentes. Estados do acervo e da leitura são distintos e textuais.
- STU117 descreve as constatações de auditoria em tabela, com resumo, posição, retorno e guia contextual. Enter abre a ficha ou o documento.
- A auditoria não modifica o acervo. Não interpreta a produção científica nem elimina referências.
- As teclas anteriores permanecem disponíveis, incluindo g/G; os atalhos adicionais são distinguidos pela maiúscula. Os comandos novos integram o registro único e a ajuda.
- O guia F1 foi verificado em cada endereço da suíte de design; foram acrescentados guias específicos às telas de histórico, estilos e auditoria.
- As dimensões 80×24, 100×30 e 120×36 são verificadas pela suíte de design. Figuras e referências textuais foram regeneradas. Nenhuma leitura de disco ou rede dentro de draw().
- O estado de leitura não é inferido por consultas. Registros anteriores não são reclassificados. A exportação bibliográfica permanece independente desse estado.
- Os testes de integração simulam PMID, ISBN, arXiv e Unpaywall; testam identificadores inválidos/incompatíveis, deduplicação, preservação de campos preenchidos, continuidade dos registros pendentes e histórico.
- A auditoria reconhece as formas delimitadas documentadas e comandos LaTeX comuns, sem alegar exaustividade. A verificação de ausência de arquivo e de metadados não substitui leitura científica.
- Unpaywall não transfere PDFs nem altera a data bibliográfica de acesso. O e-mail de contato não é armazenado no registro JSON. Abrir uma localização externa não equivale a uma consulta à fonte local.

Compilação GCC C++20 pelo tools/build.sh (CMake indisponível no ambiente), testes compilados diretamente: 14 base, 21 core, 18 painéis, 15 design e 11 Bibliotheca; total 79, sem falhas. As figuras foram regeneradas com tools/telas.sh, e o executável apresentou versão 0.3.2.

Limitações: as tentativas de conexão real aos serviços PubMed, Open Library e resolvedor DOI expiraram neste ambiente. Unpaywall requer o e-mail real do pesquisador. Não foram confirmadas respostas reais dos novos serviços nem a abertura de uma localização remota em navegador do usuário. Recomenda-se validar no Linux Mint com os exemplos do manual. Não há matriz de literatura ou IA nesta versão.

