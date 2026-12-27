# Revisão de requisitos críticos para Studium 1.0.0

Base de revisão: main `961374c42cc1dbf1143f3b04401a4798a7f27c8e`,
com conteúdo dos arquivos conferido contra o GitHub. Data: 25/12/2026.
Referências: especificação técnica de consolidação 0.14–1.0 e
[matriz de interface R4](../requisitos/INTERFACE_CONFORMIDADE_R4.md).

O mantenedor autorizou preparar a versão estável com escopo explicitamente
delimitado, revisar P0 e corrigir bloqueadores antes de publicar. Esta revisão
é dirigida por risco, código e testes; não transforma teste geral ou evidência
histórica em verificação integral de um requisito. Não modifica os estados
históricos de R3/R4. A identificação 1.0.0 no código não representa publicação.

## 1. Achados reproduzidos e corrigidos

| Risco | Ajuste | Teste de regressão |
|---|---|---|
| Operação destrutiva da Lixeira podia atingir outro projeto após mudança da ordenação da lista | Identidade pelo nome da entrada; resolver todo o lote confirmado antes da primeira mutação que refresca o catálogo | `lixeira_operacoes_preservam_alvos` |
| Remoção pendente em pacote de Praesentatio podia atingir outro material depois de edição externa | Identidade pelo alvo; cancelar operações se o pacote desaparecer | `pacote_operacao_pendente_nao_muda_de_alvo` |
| Alteração externa da Agenda podia deslocar uma operação pendente para outro compromisso | Identidade pelo ID persistente da entrada | `agenda_operacao_pendente_preserva_identidade` |
| Identificador repetido numa tabela podia resolver silenciosamente a primeira ocorrência | Resolver somente chave única, recusar seleção ambígua e cancelar operações pendentes | `ux_004_selecao_pela_chave` (ampliado) |

Os quatro cenários falharam antes da correção e passaram após ela. Também
foram acrescentadas chaves em listas de documentos, histórico de arquivos
e agenda pessoal. Mantém-se a confirmação existente; nenhuma operação
destrutiva recebeu execução automática por tempo. A alteração não migra nem
reescreve os dados dos projetos.

## 2. Interface — 24 critérios P0 da R4

A coluna de evidência aponta o recorte de revisão; a última coluna delimita
o que ainda não foi demonstrado. Os nomes de testes pertencem à suíte atual.
O rótulo **parcial** significa que a cobertura não é integral, não que o
cenário testado falhou. As restrições de exportação e anonimização continuam
explícitas, sem prometer equivalência automática de formatos.

| Requisito | Evidência atual examinada | Restrição ou aceitação ainda aberta |
|---|---|---|
| UI-ORG-001 | `cada_fato_uma_vez`, `inicio_e_novo_projeto`; STU000/STU100 | Recorte de separação verificado; inventário integral de telas derivadas não concluído. |
| UI-ORG-007 | `importacao_bibliotecas_pendentes_e_filtros`, `catalogo_tipos_etiquetas_e_recuperacao` | Parcial: revisar estados e filtros de todos os catálogos. |
| UI-CMD-003 | `ux_001_teclas_proprias`, `teclas_de_funcao`; teclado em campo RC.1 | Parcial: todas as teclas alternativas em todos os contextos. |
| UI-CMD-008 | Quatro regressões da seção 1; `ux_010_operacao_oculta_nao_executa` | Recortes corrigidos; não se afirma cobertura de todos os lotes e catálogos. |
| UI-CMD-010 | `ux_007_navegacao_entre_materiais`, `ord_007_sessao_retomada` | Parcial: retorno de todos os links, filtros e editores. |
| UI-CMD-011 | `ux_010_ciclo_de_vida_do_terminal`, `auditoria_com_achados_abre_relatorio_sem_erro_de_execucao` | Parcial: simultaneidade de tarefas em todos os módulos. |
| UI-TXT-006 | `texto_da_interface`, `autoria_editorial_por_obra`, `criacao_registra_a_origem` | Parcial: glossário semântico global e redação de cada mensagem. |
| UI-FRM-002 | `primeira_configuracao`, `ficha_com_departamento_e_curso` | Parcial: todas as validações e retenção/autopreenchimento; não inferir suporte atual de ORCID a partir da R3. |
| UI-MOD-008 | `pre_004_previa_aprovada_e_publicacao_identica`, `reg_pre_004_nota_privada_transcluida` e regressão de alvo | Parcial: composição com todos os objetos editoriais por perfil. |
| UI-MOD-009 | `lixeira_operacoes_preservam_alvos`, `restaurar_nao_perde_nada`, testes campo de recuperação | Parcial: todos os fluxos, desfazer e estados de histórico. |
| UI-AUT-001 | `autoria_editorial_por_obra`, `papeis_credit_nas_telas` | Parcial: autoria por nome e papéis locais não constituem cadastro completo, com identidade permanente de pessoas, ORCID, afiliações estruturadas e resolução de homônimos. |
| UI-AUT-002 | `criacao_registra_a_origem`, `origem_chave_repetida_compara_cada_ocorrencia`, `papeis_credit_a_tabela` | Parcial: distinguir origem histórica e autoria; identidade de homônimos e inativação completos não demonstrados. |
| UI-AUT-005 | `autoria_editorial_por_obra`, `scr_009_011_perfis_e_pre_verificacao` | Parcial: metadados estruturados completos por norma e periódico, afiliações, ORCID e contato. |
| UI-AUT-006 | `pre_002_edicao_anonima`, `pre_003_ativos_limpos_e_decisao`, `reg_pre_004_nota_privada_transcluida` | Parcial: recorte de Praesentatio; não declarar anonimização universal de identidades indiretas ou de todos os formatos. Conferência humana obrigatória. |
| UI-ROD-001 | `rodape_inserido_sem_alterar_origem`, `rodapes_nativos_ordem_e_validacao` | Parcial: inserção e sintaxe Org suportadas; interoperabilidade e vínculo vivo completo não demonstrados. |
| UI-ROD-002 | `rodape_inserido_sem_alterar_origem`, `scr_005_transclusoes_vivas_e_fixadas` | Parcial: comparação seletiva, atualização e privacidade em todos os estados da fonte. |
| UI-ROD-004 | `rodapes_nativos_ordem_e_validacao` | Parcial: numeração e definições no recorte; séries por capítulo e chamadas entre arquivos. |
| UI-ROD-006 | `rodapes_nativos_ordem_e_validacao`, `formatos_de_texto` | Parcial: notas reutilizadas em formatos não Org são recusadas quando não podem ser representadas fielmente; não prometer conversão sem perdas nem PDF universal. |
| UI-ROD-007 | `rodape_inserido_sem_alterar_origem`, `rodapes_nativos_ordem_e_validacao` | Parcial: auditoria integrada em toda a TUI e interoperabilidade. |
| UI-EDI-008 | `elementos_editoriais_e_ordenacao`, `scr_001_objetos_e_numeracao` | Parcial: numeração hierárquica, paginação e links nativos em todos os formatos. |
| UI-EDI-016 | `scr_002_glossario_siglas_e_indice`, `scr_003_estrutura_academica`, `scr_010_exportacao_robusta`, `scr_009_011_perfis_e_pre_verificacao` | Parcial: fixture integrada de todos os elementos e matriz completa de perdas por perfil/formato. |
| UI-ACS-001 | `ux_008_terminal_e_contraste`, `simbolos_com_substituto`, teste sem cor e inspeção RC.1 | Parcial: tecnologias assistivas sem versões registradas; não constitui certificação. |
| UI-ACS-002 | `ux_001_teclas_proprias`, `teclas_de_funcao`, navegação RC.1 | Parcial: todas as operações e estados por teclado alternativo. |
| UI-VER-005 | Testes editoriais, quatro regressões novas, `acervo_100_1000_10000_registros`, recortes RC.1 | Parcial: casos integrados de todos os estados, extremos e formatos. |

## 3. Núcleo — 34 critérios técnicos de prioridade P0

Revisão dirigida dos testes, contratos e evidências anteriores. Os requisitos
que exigem inventário exaustivo, testes diferenciais, todas as injeções,
todos os ambientes ou todas as versões anteriores continuam parciais.
Os ensaios FAT/exFAT reais, ENOSPC real, editores e leitor de tela foram
realizados na RC.1; não são apresentados como novos testes manuais de 1.0.0.

| Requisito | Recorte examinável | Limite |
|---|---|---|
| ARQ-001 | CMake C++20, análise de arquitetura em design, CI GCC/Clang da base | Repetir CI da versão estável; dependências opcionais não exercitadas em todas as combinações. |
| ARQ-002 | `ord_005_indice_descartavel`, arquivos Org/BibTeX, `versoes_no_git_local` | Não foi feita captura de tráfego de todos os comandos; consultas/captura são explícitas. |
| ARQ-003 | `epistemico_integridade_e_politica`, `doi_extracao_proveniencia_e_falha` | Autonomia como política de produto; não inferir validação científica das fontes. |
| ARQ-008 | `espaco_privado`, `sem_imagem_de_memoria_e_mascara_077`, `tut_014_registro_sem_conteudo`, testes de caminhos | Não protege contra processo malicioso do mesmo usuário/admin. |
| ARQ-009 | `int_013_campos_desconhecidos_preservados`, `int_013_esquema_mais_novo_nao_e_sobrescrito`, migração de campo | Recorte 0.19→RC.1; downgrade e todas as versões não certificados. |
| INT-001 | `leitura_tipada_distingue_os_estados`, `reg_int_001_agenda_acima_do_limite` | Recorte do defeito histórico; não prova todos os leitores. |
| INT-002 | `gravacao_recusa_o_que_nao_foi_lido`, `reg_int_012_registro_ilegivel_isolado`, `reg_int_016_configuracao_invalida_falha_fechada` | Inventário exaustivo de cada leitura/gravação ainda aberto. |
| INT-003 | `falhas_de_gravacao_preservam_o_anterior`, `arquivo_novo_inteiro_ou_nada`, `conflito_sem_rename_noreplace`; campo ENOSPC | Não promete durabilidade em qualquer mídia ou corte de energia. |
| INT-004 | `reg_int_004_restauracao_sobre_arquivo_grande`, `restauracao_de_fonte_fora_do_historico` | Recorte do defeito de arquivo >20 MiB, demais conflitos de Git possíveis. |
| INT-005 | `reg_int_005_registro_seletivo_isolado`, `registro_seletivo_com_nomes_especiais` | Recorte de staging; não prova todas as condições concorrentes de HEAD. |
| INT-007 | `transacao_inteira`, `transacao_para_antes_de_mexer`, `reg_int_007_interrupcao_em_cada_fase` | Consistência recuperável, não atomicidade global. |
| INT-008 | `int_008_projeto_inteiro_ou_nada`, `int_008_publicacao_inteira_ou_nenhuma`, `int_008_resultados_com_o_protocolo`, `int_008_restauracao_de_nota_inteira` | Matriz de todas as gravações em cada domínio ainda parcial. |
| INT-009 | `reg_int_009_dois_processos_no_mesmo_arquivo`, `bloqueio_de_escrita_entre_processos`, `substituicao_com_conflito_guarda_as_duas_versoes` | Editores externos não seguem locks da aplicação; conflitos preservados no recorte. |
| INT-010 | `recuperacao_respeita_o_que_mudou_depois`, `recuperacao_de_diario_preparando_ativo_e_ilegivel`, campo SIGKILL | Não simula todos os pontos de interrupção nem queda física. |
| INT-011 | `reg_int_011_origem_trocada_durante_a_importacao`, `fonte_movida_para_o_projeto_e_fora_do_historico` | Todos os tipos de volume e falhas combinadas não ensaiados. |
| INT-014 | `exclusao_que_falha_nao_deixa_rastro`, `projeto_excluido_vai_para_a_lixeira`, `lixeira_operacoes_preservam_alvos` | Não equiparar remoção definitiva a operação reversível. |
| INT-015 | `test_integridade`, docs/requisitos/INTEGRIDADE.md, campo e contratos | Cobertura de todas as combinações de falhas permanece parcial. |
| INT-016 | `reg_int_016_configuracao_invalida_falha_fechada`, `configuracao_reparada_com_previa` | Não substitui auditoria exaustiva de configurações de todos os módulos. |
| TUT-001 | `comandos_externos_sem_shell`, `argumentos_chegam_literais`, `reg_tut_001_sessao_propria_encerrada` | Não demonstra isolamento do editor/visualizador externo. |
| TUT-002 | `tut_002_execucao_isolada`, `tut_002_notae_no_mesmo_executor` | Recurso depende de sandbox disponível; repetir CI com dependências. |
| TUT-003 | `tut_003_004_limites_e_execucoes_orfas`, `ux_009_execucao_real_cancelada` | Não representa qualquer workload ou árvore de subprocessos. |
| TUT-005 | `caminhos_nao_escapam`, `links_e_caminhos_recusados`, `fifo_e_arquivo_grande_nao_sao_lidos` | Não garante segurança contra qualquer corrida de processo hostil do mesmo uid. |
| TUT-006 | `tut_006_chave_nao_conferida_nunca_fica_conhecida`, `copia_assinada_alterada_e_recusada` | Identidade confiável exige conferência independente; assinatura não é cifra. |
| TUT-007 | `copia_alterada_e_recusada`, `tut_020_publicacao_nao_executa_conteudo`, `pre_003_svg_metadados_e_conteudo_ativo` | Não garantir segurança de visualizador externo escolhido pelo usuário. |
| TUT-008 | `tut_008_backup_completo_e_restaurado`, `tut_010_backup_recusado_sem_rastro`, campo de migração | Não é substituto de política externa de backup e teste de recuperação periódico. |
| TUT-016 | `sha256_por_partes`, `sha256_vetores_conhecidos`, `sha256_conhecido` | Sem certificação criptográfica nem auditoria externa de todas as entradas. |
| TUT-017 | `json_estrito_para_o_que_se_confere`, `copia_assinada_vai_e_volta`, `origem_chave_repetida_compara_cada_ocorrencia`; fuzz manifesto na CI da base | Não alegar cobertura de todos os formatos/legados ou canonicalização RFC 8785. |
| TUT-018 | `tar_ida_e_volta`, `tar_recusa_o_que_nao_e_arquivo_nem_pasta`, fuzz tar da base | Corpus finito, sem prova sobre toda entrada malformada. |
| TUT-020 | `tut_020_publicacao_nao_executa_conteudo`, `pre_003_svg_metadados_e_conteudo_ativo`, `scr_010_exportacao_robusta` | Não certificar todos os conversores, templates ou conteúdo ativo. |
| TUT-021 | `tut_021_inspecao_de_segredos`, `tools/segredos.sh`, docs/SEGURANCA.md | Inspeção heurística; repetir sobre os artefatos finais, sem publicar possíveis segredos. |
| ORD-004 | `fixtures_das_versoes_anteriores`, `legado_sem_perda_e_diario`, `ord_003_compromisso_com_identificador` | Mapeamento de todos os IDs legados e ambiguidades em todos os módulos não fechado. |
| QUA-001 | Base remota e CI identificadas, regressões reproduzidas antes do ajuste | Baseline remota não equivale a nova compilação exata na máquina alvo. |
| QUA-007 | `test_integridade`, `studium_campo recuperacao`, registro RC.1 FAT/exFAT/ENOSPC | Matriz exaustiva de injeção/concorrência não fechada. |
| QUA-008 | `fixtures_das_versoes_anteriores`, migração 0.19→RC.1 e preservação de ~/Studium na remoção | Upgrade APT da 0.19 não ensaiado; repetir para a versão estável. |

## 4. Decisão de escopo e condições restantes

A preparação da 1.0.0 não inclui novos subsistemas, telemetria, nuvem
ou IA científica. Mantêm-se a arquitetura local, a identidade da TUI,
a GPL-3.0-or-later e o nome Probatio. Não é apropriado implementar
rapidamente funcionalidades de autoria/anonimização incompletas sem os
respectivos testes de privacidade. As lacunas remanescentes ficam no
inventário acima, não são aprovadas por omissão. Não usar o software como
garantia de anonimização ou certificação normativa de um manuscrito.

O ensaio local obrigatório de PDF acusou toolchain LaTeX incompleta;
a suíte geral passou com esse caminho opcional não validado. A CI final
deve confirmar PDF e integração obrigatória dos editores.

Antes de publicar: revisão do código de conduta pelo mantenedor, CI completa
no commit definitivo, homologação do pacote definitivo no Mint, validação
das URLs das capturas quando disponíveis, geração e conferência dos
artefatos SHA-256 e aprovação explícita da tag e publicação. Qualquer nova
falha de integridade, privacidade, operação destrutiva ou perda documental
impede a release até correção ou desativação segura do fluxo identificado.
