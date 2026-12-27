# Migração para a versão 1.0

A versão 1.0.0 não introduz um novo esquema de projeto. Antes de atualizar,
encerre as sessões, registre as versões e faça uma cópia de segurança verificada.
Use `studium backup cria` conforme `studium ajuda` e docs/modulos/COPIA.md; conserve a
cópia fora do diretório de produção. Teste primeiro com uma cópia do espaço de
trabalho, usando `studium --root /caminho/da/copia`.

Instalação de usuário: `bash install.sh`. Para o pacote de distribuição,
`dpkg-buildpackage -b -us -uc` após instalar os Build-Depends; instale o .deb
compatível com a sua distribuição usando `sudo apt install ./arquivo.deb`.
A remoção de pacote não apaga o espaço de pesquisa. Não misture a instalação
local e a instalação do sistema sem conferir `command -v studium`.

Confira `studium --version`, `studium diagnostico` e `studium integridade verifica`.
O comando `studium integridade repara` é uma prévia; `--confirmar` autoriza
apenas reparos automáticos listados. Cópias de conflito exigem comparação manual.

Se necessário retorne ao binário anterior e à cópia de trabalho verificada.
Não sobrescreva arquivos de pesquisa por versões desconhecidas.

A migração de dados 0.19.0 para a RC.1 foi ensaiada na VM Mint 22.3
com dados sintéticos; pesquisa e backup permaneceram idênticos. Não foi
ensaiado upgrade APT de um pacote histórico 0.19, que não existia no
commit de origem. Ver [resultados da homologação](../historico/HOMOLOGACAO_RESULTADOS_1.0.md).
