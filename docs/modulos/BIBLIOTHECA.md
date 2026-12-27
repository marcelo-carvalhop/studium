# Bibliotheca — 0.3.2

A Bibliotheca é o catálogo de fontes de um projeto. O objetivo é manter rastreabilidade entre a fonte consultada, a descrição bibliográfica, a produção intelectual do pesquisador e a futura escrita no Scriptorium.

## Painéis

| Código | Função |
|---|---|
| STU110 | Catálogo, operações por linha, filtro e visibilidade |
| STU111 | Cadastro de referência e fonte |
| STU112 | Ficha, versões de fontes com a situação de cada uma, situação editorial, origem dos campos e textos vinculados |
| STU113 | Alteração de campos bibliográficos |
| STU114 | Histórico individual |
| STU115 | Leitura de fontes textuais pelo leitor existente |
| STU116 | Repositório de estilos CSL |
| STU117 | Auditoria bibliográfica local |

O catálogo reconhece registros legados em `Bibliotheca/referencias.bib`. Esses registros não são apagados, mas aparecem como “legada” por ainda não possuírem fonte vinculada no catálogo. Use `e` na linha para incorporá-los ou o comando `referencia adota`.

## Cadastro e classificação

```bash
studium referencia nova "Título publicado" -p tcc \
  --chave pereira2027 \
  --arquivo "$HOME/Downloads/artigo.pdf" \
  --autor "Pereira, Marcelo and Duarte, Marina" \
  --tipo article --data 2027-03-22 --publicador "Universidade" \
  --doi "10.0000/exemplo" --etiquetas "metodologia, CAN FD"

studium referencia nova "Página de documentação" -p tcc \
  --chave documentacao --tipo webpage --captura https://example.org

studium referencia adota lamport1978time -p tcc --arquivo "$HOME/Downloads/lamport.pdf"

studium referencia altera pereira2027 -p tcc --etiquetas "fundamentação, metodologia"
studium referencia lista -p tcc --etiqueta metodologia --json
studium referencia etiqueta pereira2027 "resultados" -p tcc
studium referencia etiquetas -p tcc
```

Os identificadores do exemplo acima são meramente ilustrativos. É necessário possuir o arquivo real para cadastrar a referência local. A fonte é copiada, tem limite de 64 MiB, recebe um SHA-256 e nunca é substituída por uma versão posterior. Para fontes web, curl captura a resposta do servidor (HTTP/S, com redirecionamentos HTTP/S, timeout e limite de tamanho). O identificador de citação é estável, independentemente de mudanças no título.

Campos incluem título, natureza documental, autoria, data completa ou parcial, publicador, periódico, obra coletiva, editor, tradutor, edição, volume, páginas, série, instituição, local, idioma, DOI, ISBN, ISSN, PMID, PMCID, arXiv, URL, organização, capítulo, universidade, patente, LCCN, OCLC, ISRN, evento, data/local do evento, direitos, resumo, etiquetas e observações. Consulte `studium ajuda referencia nova` para as opções. Valores de tipo: article, book, incollection, inproceedings, thesis, report, webpage, standard, patent, dataset, software, manual, misc.

Use nomes separados por ` and `, preferencialmente “Sobrenome, Nome”. Dados desconhecidos podem ficar em branco: não devem ser inventados. Etiquetas repetidas são normalizadas e listadas com suas contagens; o catálogo permite filtrar por elas. A detecção de duplicatas considera chave, DOI, ISBN, PMID, arXiv, URL, SHA-256 e combinação normalizada de título/autoria/ano. `--duplicata` permite cadastrar após inspeção; não funde entradas automaticamente. A extração e a consulta automática são descritas a seguir.

## Aquisição automática de metadados

No catálogo, `D` prepara a importação por DOI; `i` e `p` abrem a escolha de arquivo (STU118), na pasta de downloads, com o arquivo mais recente primeiro. Um PDF escolhido ali vira referência com o que o arquivo diz (sem título, vale o nome do arquivo, para conferir na ficha), e o arquivo é movido para o projeto: sai de Downloads e fica com nome curto (`Fontes/0001.pdf`), e o nome de origem fica na ficha. Na ficha, `D` complementa, `p` extrai os dados do PDF vinculado e `u` traz uma nova fonte pela mesma tela. O original só sai de Downloads depois que a referência está gravada e registrada, e só se ainda for o mesmo arquivo que foi lido (identidade, tamanho, data e bytes); se alguém o trocou durante a importação, ele fica, e a mensagem diz isso. Também é possível trabalhar diretamente no shell; `--mover` faz o que a tela faz:

```bash
studium referencia consulta-doi 10.1145/359545.359563 -p tcc
studium referencia importa-doi 10.1145/359545.359563 -p tcc --chave lamport1978
studium referencia importa-doi 10.1145/359545.359563 -p tcc --arquivo artigo.pdf
studium referencia completa lamport1978 -p tcc
studium referencia completa lamport1978 -p tcc --doi 10.1145/359545.359563
studium referencia importa-pdf artigo.pdf -p tcc --online
studium referencia importa-pdf artigo.pdf -p tcc --titulo "Título conferido"
studium referencia importa-pdf ~/Downloads/s41586-023-0664.pdf -p tcc --mover --titulo-padrao "Artigo da Nature"
studium referencia extrai lamport1978 -p tcc --online
```

A [API REST pública do Crossref](https://www.crossref.org/documentation/retrieve-metadata/rest-api/) é consultada inicialmente. Caso não devolva um registro verificável, usa-se [negociação de conteúdo DOI em CSL JSON](https://www.crossref.org/documentation/retrieve-metadata/content-negotiation/), que também atende outras agências com suporte ao formato. A consulta é explícita, sem chave, sem envio de documentos, com tempo e tamanho de resposta limitados. Apenas o DOI é enviado à API; o endereço IP é inerente à conexão. Não há download de PDF por DOI nem garantia de metadados completos ou de disponibilidade da API. O título, o DOI retornado e os campos são verificados estruturalmente; confira a correção bibliográfica na ficha.

Poppler (`pdfinfo` e `pdftotext`, pacote `poppler-utils`) usa título/autoria embutidos no PDF e procura um DOI inequívoco nas duas primeiras páginas. A data de criação do PDF não é tomada como data de publicação. Quando o PDF não tem título utilizável, informe `--titulo`; tipo desconhecido vira Outro. `--online` permite consultar o DOI encontrado; no novo cadastro, dados do serviço prevalecem sobre a extração do PDF, mantendo título/tipo expressamente informados. Nos cadastros existentes, somente campos vazios são preenchidos. Não há OCR, inferência por IA ou extração automática de campos HTML. PDFs digitalizados precisam de revisão manual. Origem, identificador consultado, valor recebido e instante ficam no JSON e na ficha; uma alteração à mão marca o campo como manual (0.17.0), e o que a consulta diz de diferente de um campo já escrito fica ao lado, para a pessoa aceitar ou recusar. O DOI recebido não é uma consulta ao texto da publicação.

## Importar biblioteca externa

Exporte a biblioteca do Zotero, Mendeley ou outro gerenciador em BibTeX, BibLaTeX, RIS ou CSL JSON. Não são aceitos seus bancos de dados internos. No catálogo, use `i` e escolha o arquivo (ele é movido para `Bibliotheca/Importacoes/`), ou no shell:

```bash
studium referencia importa ~/Downloads/biblioteca.bib -p tcc --prever
studium referencia importa ~/Downloads/biblioteca.bib -p tcc
studium referencia importa ~/Downloads/biblioteca.ris -p tcc
studium referencia importa ~/Downloads/biblioteca.json -p tcc --formato csl-json
studium referencia atualiza lamport1978 -p tcc --arquivo ~/Downloads/lamport.pdf
```

A simulação não grava dados. Na CLI, lista candidatos e motivos de rejeição; na TUI, resume os totais. Cada importação efetiva guarda o original e o relatório em `Bibliotheca/Importacoes/`, incluindo identificadores antigos e o resultado de cada entrada. O conversor usa Pandoc em modo sandbox (para BibTeX/BibLaTeX e RIS; verifique se sua versão oferece o formato), limita a operação a 8 MiB e 1000 entradas. O original conserva campos não convertidos, inclusive possíveis caminhos privados de anexos: revise antes de compartilhar esse diretório. Não abre anexos, links, caminhos ou arquivos apontados no conteúdo importado. A saída convertida fica no registro individual; nem todos os campos específicos de outros gerenciadores têm representação CSL. Chaves compatíveis são preservadas quando livres; colisões e duplicatas são ignoradas por padrão e aparecem no relatório. `--duplicata` permite novas chaves, sem mesclar ou sobrescrever. O estado sem fonte indica pendência, não retirada. A anexação posterior conserva o registro e sua chave. Somente os registros gerenciados com fonte entram automaticamente no BibTeX ativo. Exportação pode incluir pendentes deliberadamente com `--sem-fonte`.

## Filtros do acervo

Em STU110, `b` ativa o campo de filtro. Digite uma expressão, confirme com Enter, e use `b` seguido de Esc para limpar. A busca livre continua disponível. Combine condições com ponto e vírgula; valores não precisam de aspas na TUI. Exemplos:

- `autor=Lamport; periodico=ACM; tipo=article; de=1970; ate=1980`
- `etiqueta=metodologia; sem-fonte`
- `tipo=thesis; ano=2023; nao-consultadas`
- `ativas; busca=CAN FD`

Os filtros são combinados por E; o filtro de tipo aceita o código e os rótulos em português. Datas aceitam ano, ano-mês ou data completa; ausência ou precisão inferior à data solicitada pode impedir uma correspondência. CLI:

```bash
studium referencia lista -p tcc --autor Lamport --periodico ACM --tipo article --de 1970 --ate 1980
studium referencia lista -p tcc --sem-fonte
studium referencia lista -p tcc --nao-consultadas --json
```

## Leitura e atualização

```bash
studium referencia fonte pereira2027 -p tcc
studium referencia atualiza pereira2027 -p tcc --arquivo artigo-revisado.pdf
studium referencia fonte pereira2027 -p tcc --versao 0001
studium referencia atualiza documentacao -p tcc
studium referencia historico documentacao -p tcc
```

Cada versão possui caminho, SHA-256 e data de incorporação no registro. Uma leitura local ou uma edição bibliográfica **não é uma consulta à internet**. A data de acesso usada para a citação é a da captura web bem-sucedida mais recente. Ao revisitar efetivamente a página, use “atualizar” para obter nova captura. Uma falha de rede mantém a data e a versão anteriores. Não há captura de imagens, folhas CSS, recursos JavaScript externos ou páginas autenticadas; a aparência offline pode diferir da página original. HTML capturado integra a fonte original e pode referenciar recursos externos no navegador. Abra apenas fontes confiáveis.

## Consulta exata por identificadores (0.3.2)

`I` no catálogo prepara `referencia importa-id`. Não é uma busca temática: informe um identificador que já conhece. A consulta sem cadastro está disponível no shell. Os exemplos identificam registros públicos e não recomendam sua inclusão no projeto.

```bash
studium referencia consulta-id pmid 31452104 -p tcc
studium referencia consulta-id isbn 9780306406157 -p tcc
studium referencia consulta-id arxiv 1706.03762 -p tcc
studium referencia importa-id arxiv 1706.03762 -p tcc --chave preprint --arquivo "$HOME/Downloads/preprint.pdf"
studium referencia completa pereira2027 -p tcc --pmid 31452104
```

- PMID: [PubMed ESummary](https://www.ncbi.nlm.nih.gov/books/NBK25501/), título, autoria, periódico, ano e identificadores quando fornecidos.
- ISBN: [Open Library Books API](https://openlibrary.org/dev/docs/api/books), para a edição informada. Valida o dígito verificador, reconhece ISBN-10/13 equivalentes. O preenchimento depende da cobertura do catálogo.
- arXiv: utiliza o [DOI associado ao identificador arXiv](https://blog.arxiv.org/2022/02/17/new-arxiv-articles-are-now-automatically-assigned-dois/) e negociação CSL JSON. O identificador deve ser sem sufixo de versão; versões específicas exigem registro manual. O preprint permanece distinto do artigo publicado.
- A complementação por `I` na ficha recebe opcionalmente `--doi`, `--pmid`, `--isbn` ou `--arxiv`. Sem opção, usa o primeiro identificador disponível nessa ordem. Só os campos vazios são completados; o que a consulta diz de diferente dos campos escritos fica como divergência (`referencia proveniencia`), e discrepâncias de identificadores impedem a complementação. Confirme se a obra e a edição são as corretas.
- As consultas ficam guardadas (0.17.0): a mesma, dentro da validade, não vai à rede; `--atualiza` consulta de novo e `--sem-rede` usa só o cache.

Não há credencial paga. Erros, ausência de resultados e indisponibilidade não criam registros nem inventam metadados. Sem arquivo anexado, a importação fica pendente, como nas versões anteriores.

## Estado de leitura

No catálogo ou na ficha, `L` prepara a definição do estado, que é manual e independente da contagem de aberturas. Novos registros começam como não lidos; os registros anteriores permanecem não informados até o pesquisador os classificar.

| Estado | Código de comando |
|---|---|
| Não informado | nao-informado |
| Não lido | nao-lido |
| Em leitura | em-leitura |
| Lido | lido |
| Analisado | analisado |

```bash
studium referencia leitura pereira2027 em-leitura -p tcc
studium referencia leitura pereira2027 analisado -p tcc
studium referencia lista -p tcc --leitura analisado
```

Na TUI, filtre com `b` e `leitura=analisado`. Mudanças de estado são datadas e registradas no histórico. Abrir uma fonte, receber metadados ou consultar acesso aberto não muda o estado.

## Acesso aberto sob demanda

Na ficha, `O` consulta a [API Unpaywall](https://unpaywall.org/products/api) para o DOI já registrado. O serviço exige e-mail de contato. Informe-o na variável de ambiente para não incluí-lo diretamente no histórico dos comandos; ele é enviado ao serviço, mas não incorporado ao registro bibliográfico.

```bash
export STUDIUM_UNPAYWALL_EMAIL="seu-email@exemplo.org"
studium referencia acesso-aberto pereira2027 -p tcc
studium referencia abre-acesso-aberto pereira2027 -p tcc
```

Na ficha, `U` abre a localização externa registrada, quando disponível. O resultado é datado e indica situação, URL, versão e licença quando fornecidas. Se o DOI mudar, o resultado anterior perde validade na interface. A localização pode ser um preprint ou manuscrito aceito: confira se corresponde à edição necessária. A ausência de resultado não comprova que não exista uma cópia aberta. Não há download, anexo automático, contagem de leitura ou alteração da data de acesso web bibliográfica. Para incorporar o arquivo, utilize o fluxo de atualização existente.

## Auditoria (STU117)

`A` no catálogo ou `studium referencia auditoria -p tcc` verifica o projeto localmente, sem alterar o acervo; `--json` produz relatório estruturado. Com o escopo da exportação (`--chaves`, `--etiqueta`, `--citadas`, `--obra`, `--autor`, `--ano`...), só as constatações dessas referências (0.17.0). Enter abre a ficha ou o documento associado. `r` repete a verificação.

A auditoria aponta fontes ausentes, campos bibliográficos essenciais conforme o tipo, identificadores malformados, candidatos a duplicatas e chaves de citações não cadastradas, retiradas ou pendentes. Nas extensões .org, .md, .markdown e .tex do Scriptorium, reconhece citações delimitadas por colchetes, como `[@chave]` e `[cite:@chave]`, e comandos LaTeX comuns, como `\cite{chave}`. Limite de 2 MiB por documento. Não interpreta macros, referências narrativas, conteúdo científico nem confirma conformidade com normas. “Sem citação reconhecida” é apenas uma indicação de revisão; não significa que uma referência deve ser retirada. Nenhuma mesclagem ou correção é automática.

Todas as telas da Bibliotheca têm ajuda contextual em F1.

## Notae e histórico

```bash
studium referencia nota pereira2027 "Observação sobre a metodologia" -p tcc --abrir
studium referencia ensaio pereira2027 "Ensaio sobre sincronização" -p tcc --abrir
```

Notas e ensaios ficam em diretórios distintos, com modelos e metadados Org. Ensaios têm tese, argumentação, evidências/discussão e conclusão. Ambos mantêm a chave da referência. A ficha mostra os textos (ensaios antes das notas); `o` abre o diretório vinculado. O histórico registra criação, alteração bibliográfica, abertura local confirmada, captura, retirada, restauração e criação/edição de notas e ensaios pelo Studium. As aberturas bem-sucedidas pelo comando `referencia fonte` (leitor interno ou entrega aceita por xdg-open) recebem data e hora. A ficha mostra última abertura e número de consultas; o histórico exibe os eventos. Registros antigos de simples solicitação são preservados, mas não contados como aberturas confirmadas. Uma abertura não mede tempo de leitura, nem monitora visualizadores ou acessos externos. Edições externas ao programa não ganham automaticamente um evento bibliográfico; permanecem disponíveis no registro Git quando registrado.

## Retirada

```bash
studium referencia retira pereira2027 -p tcc
studium referencia lista -p tcc --ativas
studium referencia restaura pereira2027 -p tcc
```

Por padrão, referências retiradas ficam riscadas no catálogo (quando o terminal suporta o atributo) e com estado textual “retirada”. Não são apagadas. O BibTeX ativo e as exportações seguintes excluem retiradas; use `--retiradas` em exportação para incluí-las deliberadamente. Uma citação já escrita pode deixar de resolver até restaurar a referência; o Studium não remove citações nos textos por conta própria.

## Exportações e normas

```bash
studium referencia exporta bibtex -p tcc
studium referencia exporta biblatex -p tcc
studium referencia exporta ris -p tcc
studium referencia exporta csl-json -p tcc
studium referencia exporta csv -p tcc                    # valores exatos; diz quantos campos parecem fórmula
studium referencia exporta csv -p tcc --planilha --separador ";"
studium referencia estilos -p tcc
studium referencia estilo instala ABNT -p tcc
studium referencia exporta csl -p tcc --estilo ABNT \
  --saida Bibliotheca/Exportacoes/referencias-abnt.txt

# Para qualquer estilo adicional, inclusive um CSL SBC validado:
studium referencia estilo instala SBC -p tcc --arquivo "$HOME/Downloads/sbc.csl"
```

O CSV (desde a 0.16.0) tem uma linha por referência: `chave`, cada campo do registro com o nome da sua etiqueta sem acento (`titulo`, `autoria`, `publicacao`, `doi`, `etiquetas`…), `leitura`, `retirada` e `sem_fonte`. Bruto, os valores saem exatos, e a mensagem diz quantos campos uma planilha tomaria por fórmula (começam com `=`, `+`, `-` ou `@` e não são números). Com `--planilha`, esses campos recebem um `'` na frente (os números, também negativos, nunca), o arquivo leva o BOM do UTF-8, e a mensagem diz quantos mudaram. Leitura e escrita seguem a RFC 4180 ([ORDINATIO.md](../requisitos/ORDINATIO.md)).

As exportações são armazenadas em `Bibliotheca/Exportacoes/` sem sobrescrever versões anteriores. Para nova exportação no mesmo dia, indique outro nome com `--saida`. Registros gerenciados pendentes são omitidos da exportação por padrão, com contagem; inclua-os conscientemente com `--sem-fonte`. Registros legados sem fonte são mantidos no BibTeX existente, mas não entram nos arquivos de exportação gerenciada; incorpore-os previamente.

O repositório de estilos por projeto reconhece ABNT, APA, IEEE, Vancouver, Chicago (autor-data), ACM e SBC. Os arquivos são obtidos sob demanda do [repositório oficial CSL](https://github.com/citation-style-language/styles) (com exceção de SBC, que requer um arquivo local validado) ou importados da máquina. A formatação usa Pandoc com citeproc. O CSL é um projeto independente: [citationstyles.org](https://citationstyles.org/). Uma instituição ou evento pode exigir uma versão específica da norma; confirme com a publicação. As exportações não garantem por si só conformidade normativa universal. Para gerar CSL formatado e importar BibTeX/RIS, instale Pandoc; para extrair dados de PDFs, instale poppler-utils; para abrir PDFs e HTML, instale xdg-utils e um visualizador adequado.

## Conferência e cuidado do acervo (0.17.0)

| Comando | O que faz |
|---|---|
| `referencia fontes confere [chave]` | confere cada versão das fontes pelo SHA-256 registrado, e as âncoras das notas |
| `referencia recupera <chave> --copia <backup>` | traz de volta uma versão de uma cópia de segurança, conferida pelo SHA-256 |
| `referencia proveniencia <chave>` | de onde veio cada campo; `confirma`, `aceita` e `recusa` decidem |
| `referencia duplicatas`, `funde`, `separa` | duplicatas prováveis, fusão campo a campo, e a volta |
| `referencia editorial <chave> <situação>` | correção, errata, retratação, expressão de preocupação, com a fonte |
| `referencia editorial consulta <chave>` | os avisos que o Crossref lista para o DOI; registra só com `--registra` |
| `referencia curadoria` | o que precisa de conferência, por tipo |
| `referencia cache situacao`, `limpa` | as consultas guardadas |
| `referencia exporta <formato> --citadas` | também `--chaves`, `--etiqueta`, `--documento`, `--obra` e os filtros da lista |
| `matriz nova`, `inclui`, `define`, `mostra`, `exporta` | matrizes de literatura, com as colunas da pessoa |

Uma captura web guarda a página como veio e, ao lado, uma cópia com as folhas de estilo e imagens trazidas, que abre sem rede. Detalhes, formatos e limites em [SCIENTIA.md](../requisitos/SCIENTIA.md).

## Decisões e limites

- Os cadastros são locais ao projeto. Não há sincronização em nuvem, telemetria, biblioteca global compartilhada automática ou busca de PDFs em bases licenciadas.
- O JSON por chave é a fonte de verdade; não edite manualmente a região gerada do BibTeX. Os dados antigos são preservados fora da região gerenciada. A incorporação preserva a entrada legada original na íntegra; campos BibTeX complexos/macros não têm conversão semântica integral.
- O histórico do projeto não registra as fontes (desde a 0.13.0): elas ficam no diretório da referência e na cópia `.studium`, e a ficha, que está no histórico, guarda o SHA-256 de cada uma. Uma fonte apagada à mão não volta pelas versões: inclua o espaço de trabalho no backup. Outros arquivos acima de 20 MB também ficam fora do registro automático.
- Um `registro.json` que não pode ser lido aparece no catálogo como "ilegível", com o motivo; as outras referências seguem consultáveis. Enquanto ele não for corrigido (à mão, ou com `versao restaura`), a Bibliotheca não grava, para que `referencias.bib` não perca a entrada dele.
- A chave derivada de uma referência importada é sobrenome, ano e primeira palavra do título (`davis2007controller`); sem autoria, as quatro primeiras palavras do título, sem artigos nem preposições (`navet-2005-trends-automotive`). `--chave` escolhe outra.
- Execute apenas uma instância que altere a biblioteca do mesmo projeto por vez.
- A integração com o Notae e Scriptorium é estrutural: não implementa ainda revisão de notas, anotação PDF, mesclagem de duplicatas ou geração de manuscrito.

## Referências funcionais

O desenho do catálogo toma como referência funcional, não visual, a organização por etiquetas, detecção de registros repetidos e notas do [Zotero](https://www.zotero.org/support/), assim como a interoperabilidade dos formatos bibliográficos do [Mendeley](https://www.mendeley.com/guides). O desenho visual permanece o definido em DESIGN.md. O processamento CSL é delegado ao [Pandoc](https://pandoc.org/MANUAL.html#citations).
