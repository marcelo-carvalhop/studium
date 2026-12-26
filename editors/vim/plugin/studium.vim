" Studium: integração com Vim 8.2+ e Neovim 0.8+.
" Instalação: studium editor instala vim (ou nvim). Nenhum arquivo seu é alterado.
" Ajuda: :help studium
if exists('g:loaded_studium') || &compatible || !exists('*json_decode')
  finish
endif
let g:loaded_studium = 1

command! -nargs=* -complete=customlist,studium#completa_ir StudiumIr call studium#ir(<q-args>)
command! -nargs=* -complete=customlist,studium#completa_nota StudiumNota call studium#nota(<q-args>)
command! -nargs=* StudiumCaptura call studium#captura(<q-args>)
command! -nargs=* StudiumCartao call studium#cartao(<q-args>)
command! -nargs=* StudiumAgenda call studium#agenda(<q-args>)
command! -nargs=+ StudiumBusca call studium#busca(<q-args>)
command! -nargs=* StudiumVersao call studium#versao(<q-args>)
command! -nargs=0 StudiumConclui call studium#conclui()
command! -nargs=* StudiumDicionario call studium#dicionario(<q-args>, 0)
command! -nargs=* StudiumCita call studium#dicionario(<q-args>, 1)
command! -nargs=* StudiumUsos call studium#usos(<q-args>)
command! -nargs=0 StudiumValida call studium#valida()
command! -nargs=0 StudiumBiblioteca call studium#biblioteca()
command! -nargs=* StudiumDiario call studium#diario(<q-args>)
command! -range StudiumLevar call studium#levar(<line1>, <line2>, <range> > 0)
command! -nargs=? StudiumData call studium#data(<q-args>)
command! -nargs=0 Studium call studium#painel()

augroup studium
  autocmd!
  autocmd BufRead,BufNewFile *.org setfiletype org
  autocmd BufRead,BufNewFile,BufFilePost *.org,*.md,*.bib,*.txt call studium#ativar()
  autocmd BufWritePost *.org,*.bib call studium#gravado()
  autocmd TextChanged,InsertLeave *.org call studium#prazos()
  autocmd VimEnter * nested call studium#inicio()
augroup END
