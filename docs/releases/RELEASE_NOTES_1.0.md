# Studium 1.0.0 — Probatio

Notas da primeira versão estável, preparadas para publicação após a validação
do commit e dos artefatos definitivos. O nome Probatio é preservado.
Licença GPL-3.0-or-later.

## Escopo

Ambiente de pesquisa científica em terminal para Linux, local-first,
com arquivos em formatos abertos e integração com Emacs, Vim e Neovim.
Mantém a linguagem visual institucional IBM 3270/ISPF e a paleta Gruvbox.
Não exige nuvem, conta remota ou IA generativa; consultas bibliográficas
externas e captura de fontes ocorrem sob solicitação.

## Destaques

- Gestão integrada de projetos, referências, fichamentos, experimentos,
  manuscritos, revisão espaçada, agenda e comunicação científica, com
  histórico Git local.
- Composição com autoria múltipla, transclusões, notas de rodapé, elementos
  editoriais, referências cruzadas, perfis e exportação nos formatos
  suportados por cada ferramenta.
- Preservação de dados em operações interrompidas e conflitos de edição;
  cópias, recuperação assistida, Lixeira e auditoria de integridade.
- Operações pendentes permanecem vinculadas ao registro identificado:
  alterações na ordenação da Agenda, Lixeira e composição de Praesentatio
  não transferem a confirmação para outro item; chaves ambíguas são
  recusadas e lotes da Lixeira preservam os alvos confirmados.
- Grade adaptativa, proteção contra operações ocultas, navegação por
  teclado, modos monocromático e ASCII, tutorial em espaço privado.
- Empacotamento Debian amd64, lançador desktop, AppStream, manuais em
  português e inglês, completions e documentação dos contratos internos.

## Instalação e migração

O pacote Debian destina-se inicialmente ao Linux Mint 22.3 Cinnamon amd64,
ambiente utilizado nos ensaios de distribuição da candidata. A construção
a partir do código-fonte e as dependências estão descritas no README.
Os editores, conversores e ferramentas científicas opcionais condicionam
as respectivas funções; o núcleo permanece local.

Antes de abrir uma pesquisa de versão antiga, preparar backup verificado,
encerrar sessões do Studium e ler [MIGRACAO_1.0.md](MIGRACAO_1.0.md).
A leitura, histórico, backup e exportação de espaço sintético 0.19.0 foram
ensaiados na RC.1 com preservação dos arquivos. A remoção do pacote RC.1
via APT preservou os arquivos comparados em ~/Studium. Isso não constitui
ensaio de upgrade APT de um pacote histórico 0.19.0.

## Evidências e limitações

Os [resultados de campo](../historico/HOMOLOGACAO_RESULTADOS_1.0.md) descrevem as
verificações da candidata: 22 grupos CTest, cinco jobs de CI, escala
sintética até 10 mil registros, FAT/exFAT, disco cheio real, recuperação,
integração interativa de editores e inspeção de terminal e leitor de tela.
São evidências da RC.1, não do pacote definitivo.

A [revisão P0](../historico/REVISAO_P0_1.0.md) registra a correção das operações de
catálogo e distingue recortes testados de requisitos ainda parciais.
As lacunas editoriais de autoria estruturada, rodapés, interoperabilidade
e equivalência entre formatos permanecem documentadas. Anonimização e
normas institucionais requerem revisão humana; o software não certifica
conformidade científica, editorial ou assistiva. A busca a dez mil
registros na RC.1 excedeu um segundo no p95; o desenho da tela permaneceu
abaixo do orçamento no ensaio. Não houve homologação de outras
distribuições; não há alegação de aprovação pela loja de aplicativos.

## Distribuição verificável

Publicar somente após a CI completa do commit estável, a instalação e
remoção do pacote definitivo no ambiente alvo, a revisão das notas e a
aprovação expressa do mantenedor. Conferir as URLs AppStream quando a
revisão estiver disponível na main. Os artefatos publicados devem incluir:

- tarball de fontes do commit definitivo;
- pacote Debian amd64 desse mesmo commit;
- SHA-256 de cada artefato efetivamente publicado;
- tag anotada v1.0.0 apontando para o commit validado.

Não reutilizar hashes, pacotes nem resultados de instalação da RC.1
como se fossem da 1.0.0. As etiquetas históricas só devem ser criadas após
conferência individual dos commits, sem mover ou substituir tags existentes.
