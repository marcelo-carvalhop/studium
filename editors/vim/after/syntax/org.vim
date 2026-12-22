" Sintaxe do Org para quem não tem outra. Se um plugin de Org já coloriu o arquivo, este não faz nada.
if exists('b:current_syntax') | finish | endif
syntax spell toplevel

syntax match orgPalavraChave /^\s*#+\S\+:\?.*$/ contains=orgTitulo
syntax match orgTitulo /\c^#+TITLE:\s*\zs.*$/ contained
syntax match orgComentario /^\s*#\%( .*\)\?$/
syntax match orgNivel1 /^\* .*$/ contains=orgAberta,orgConcluida,orgEtiqueta,orgData,orgCitacao,orgLink,@Spell
syntax match orgNivel2 /^\*\* .*$/ contains=orgAberta,orgConcluida,orgEtiqueta,orgData,orgCitacao,orgLink,@Spell
syntax match orgNivel3 /^\*\{3,} .*$/ contains=orgAberta,orgConcluida,orgEtiqueta,orgData,orgCitacao,orgLink,@Spell
syntax match orgAberta /\%(^\*\+ \)\@<=TODO\>/ contained
syntax match orgConcluida /\%(^\*\+ \)\@<=DONE\>/ contained
syntax match orgEtiqueta /\s\zs:[[:alnum:]_@:]\+:\s*$/ contained
syntax match orgPrazo /\<\%(DEADLINE\|SCHEDULED\|CLOSED\):/
syntax match orgData /<\d\{4}-\d\d-\d\d[^>]*>/
syntax match orgDataInativa /\[\d\{4}-\d\d-\d\d[^\]]*\]/
syntax region orgGaveta start=/^\s*:[A-Z][[:alnum:]_-]*:\s*$/ end=/^\s*:END:\s*$/ keepend
syntax region orgBloco start=/\c^\s*#+begin_\z(\S\+\).*$/ end=/\c^\s*#+end_\z1\s*$/ keepend
syntax match orgMarcador /^\s*\zs\%([-+]\|\d\+[.)]\)\ze /
syntax match orgCaixa /\%(^\s*\%([-+]\|\d\+[.)]\) \)\@<=\[[ xX-]\]/
syntax match orgTabela /^\s*|.*$/ contains=orgCitacao,orgLink
syntax match orgCitacao /\[cite\%(\/[^:\]]*\)\?:[^\]]*\]/
syntax match orgLink /\[\[[^\]]*\]\%(\[[^\]]*\]\)\?\]/
syntax match orgNegrito /\%(^\|[[:space:]('"{]\)\@<=\*[^ *]\%([^*]*[^ *]\)\?\*\%($\|[[:space:])'"}.,;:!?-]\)\@=/ contains=@Spell
syntax match orgItalico /\%(^\|[[:space:]('"{]\)\@<=\/[^ \/]\%([^\/]*[^ \/]\)\?\/\%($\|[[:space:])'"}.,;:!?-]\)\@=/ contains=@Spell
syntax match orgCodigo /\%(^\|[[:space:]('"{]\)\@<=\([=~]\)[^ =~]\%([^=~]*[^ =~]\)\?\1\%($\|[[:space:])'"}.,;:!?-]\)\@=/

highlight default link orgPalavraChave Comment
highlight default link orgTitulo Title
highlight default link orgComentario Comment
highlight default link orgNivel1 Title
highlight default link orgNivel2 Title
highlight default link orgNivel3 Title
highlight default link orgAberta Todo
highlight default link orgConcluida String
highlight default link orgEtiqueta Comment
highlight default link orgPrazo Comment
highlight default link orgData Constant
highlight default link orgDataInativa Comment
highlight default link orgGaveta Comment
highlight default link orgBloco Special
highlight default link orgMarcador Delimiter
highlight default link orgCaixa Delimiter
highlight default link orgTabela Normal
highlight default link orgCitacao Identifier
highlight default link orgLink Underlined
highlight default link orgCodigo Special
highlight default orgNegrito term=bold cterm=bold gui=bold
highlight default orgItalico term=italic cterm=italic gui=italic

let b:current_syntax = 'org'
