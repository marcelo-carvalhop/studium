# Studium 1.0.0 — minuta de notas de release

**Minuta, não publicada.** Versão em validação: 1.0.0-rc.1 (Probatio).
Atualizar a data, commit, versão do pacote, links e checksums após os gates
do commit estável. A publicação depende de aprovação do mantenedor.

## Escopo

Ambiente de pesquisa científica em terminal para Linux, local-first,
com arquivos em formatos abertos e integração com editores externos.
A interface conserva a linguagem institucional IBM 3270/ISPF e a paleta
Gruvbox. Não exige nuvem, conta remota ou IA generativa; consultas
bibliográficas externas ocorrem sob solicitação.

## Destaques da consolidação

- Fluxo integrado de fontes, notas, investigação, redação, revisão
  espaçada, agenda e comunicação científica, com histórico local.
- Redação com autoria múltipla, transclusões, elementos editoriais,
  referências cruzadas e exportação por formatos e ferramentas disponíveis.
- Auditorias distinguem achados de falhas; gravações concorrentes preservam
  propostas, caminhos inválidos são apontados sem abortar toda a auditoria.
- Grade adaptativa, proteção contra comandos invisíveis, cancelamento
  de operações pendentes e alternativas aos atalhos de função.
- Modo sem cores e fallback ASCII, manual pt_BR, tutorial em espaço
  privado, documentação de contratos e decisões de arquitetura.
- Distribuição Debian amd64, lançador desktop, AppStream, páginas de
  manual e completions. Licença GPL-3.0-or-later.

## Verificações e compatibilidade

A candidata foi homologada nos cenários registrados em
[HOMOLOGACAO_RESULTADOS_1.0.md](HOMOLOGACAO_RESULTADOS_1.0.md).
Na RC.1 passaram 22 grupos CTest locais, cinco jobs de CI, ensaios de
integridade em FAT e exFAT, disco cheio real, recuperação, editores e
inspeção interativa. A instalação/remoção em Mint 22.3 e a migração
de dados 0.19.0 tiveram resultados preservados.

Antes de migrar pesquisas reais, preparar backup verificado, fechar
as sessões do Studium e consultar o roteiro de homologação. A confirmação
de migração da 0.19.0 não implica upgrade APT de pacote histórico.

As dependências opcionais de conversão, editores e execução científica
condicionam as capacidades respectivas. A validação de autoria, normas,
rodapés, anonimização e semântica não é uma certificação geral de todos
os formatos ou normas institucionais. A matriz de interface registra
recortes e lacunas de aceitação. Não há alegação de certificação
assistiva nem aprovação pela loja do Linux Mint.

## Artefatos a publicar (após aprovação)

- Tarball de fontes gerado do commit definitivo.
- Pacote Debian amd64 produzido e homologado a partir da versão definitiva.
- SHA256SUMS verificado para os artefatos efetivamente publicados.
- Tag anotada v1.0.0 apontando para o commit validado.

## Roteiro técnico de preparação

1. Integrar a documentação de encerramento; conferir a CI.
2. Após autorização para preparar a versão estável, remover o sufixo
   de candidata de STUDIUM_VERSION_SUFFIX em CMakeLists.txt, alinhar a
   versão Debian/CPack (1.0.0-1 quando cabível) e o fallback de versão
   em src/core/catalog.hpp. Decidir se o nome Probatio será preservado
   ou substituído de forma consistente.
3. Conferir README, CHANGELOG, ROADMAP, CITATION.cff, SECURITY.md,
   debian/changelog, data/studium.metainfo.xml e demais metadados;
   mudar o tipo de release AppStream para stable com data efetiva.
   Preservar registros RC.1 históricos.
4. Identificar referências a 1.0.0-rc.1, 1.0.0~rc1 e Probatio nos fontes,
   testes, scripts, documentação e snapshots. Regerar só referências
   dependentes da versão/commit, inspecionando os diffs; não promover
   automaticamente qualquer alteração de comportamento.
5. Compilar, executar CTest, NO_COLOR=1, formatação e CI completa;
   construir e validar novamente o .deb no sistema alvo. Rever as
   limitações e os P0 ainda sem evidência suficiente.
6. Com árvore limpa e commit validado, gerar os arquivos sem publicar:

   ```sh
   bash tools/release-fontes.sh dist HEAD
   ```

   Conferir os arquivos de SHA-256 produzidos no diretório dist;
   calcular separadamente o SHA-256 do pacote estável e validar os
   arquivos/artefatos exatos a distribuir.
7. Só após aprovação de publicação, criar etiqueta anotada, conferir
   seu alvo e publicar os artefatos e as notas aprovadas no GitHub.
   Não recriar ou mover etiquetas históricas. Etiquetas antigas
   exigem conferência individual de seus commits e aprovação separada.
