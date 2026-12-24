# Migração para a candidata 1.0

A candidata 1.0.0-rc.1 não introduz um novo esquema de projeto. Antes de atualizar,
encerre as sessões, registre as versões e faça uma cópia de segurança verificada.
Use `studium backup cria` conforme `studium ajuda` e docs/COPIA.md; conserve a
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
