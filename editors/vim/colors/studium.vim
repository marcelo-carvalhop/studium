" Tema Studium: as mesmas cores e os mesmos significados do painel (docs/DESIGN.md, seção 3).
" Os valores vêm de src/ui/theme.cpp; o teste "tokens" acusa qualquer diferença.
highlight clear
if exists('syntax_on') | syntax reset | endif
set background=dark
let g:colors_name = 'studium'

let s:tinta = {
      \ 'tela':      ['#1d2021', 234], 'faixa':     ['#282828', 235], 'campo':     ['#32302f', 236],
      \ 'selecao':   ['#3c3836', 237], 'fio':       ['#504945', 239], 'tenue':     ['#665c54', 241],
      \ 'discreto':  ['#928374', 245], 'rotulo':    ['#a89984', 246], 'texto':     ['#ebdbb2', 223],
      \ 'forte':     ['#fbf1c7', 229], 'foco':      ['#fabd2f', 214], 'vinculo':   ['#83a598', 109],
      \ 'registro':  ['#8ec07c', 108], 'concluido': ['#b8bb26', 142], 'atencao':   ['#fe8019', 208],
      \ 'prazo':     ['#fb4934', 167], 'citacao':   ['#d3869b', 175] }

function! s:h(grupo, frente, ...) abort
  let l:fundo = get(a:, 1, '')
  let l:estilo = get(a:, 2, 'NONE')
  let l:f = empty(a:frente) ? ['NONE', 'NONE'] : s:tinta[a:frente]
  let l:b = empty(l:fundo) ? ['NONE', 'NONE'] : s:tinta[l:fundo]
  execute 'highlight' a:grupo 'guifg=' . l:f[0] 'ctermfg=' . l:f[1] 'guibg=' . l:b[0] 'ctermbg=' . l:b[1] 'gui=' . l:estilo 'cterm=' . l:estilo
endfunction

call s:h('Normal', 'texto', 'tela')
call s:h('Cursor', 'tela', 'foco')
call s:h('CursorLine', '', 'faixa')
call s:h('CursorColumn', '', 'faixa')
call s:h('ColorColumn', '', 'faixa')
call s:h('CursorLineNr', 'foco', 'faixa')
call s:h('LineNr', 'tenue')
call s:h('SignColumn', 'discreto', 'tela')
call s:h('Folded', 'discreto', 'faixa')
call s:h('FoldColumn', 'tenue', 'tela')
call s:h('VertSplit', 'fio', 'tela')
call s:h('WinSeparator', 'fio', 'tela')
call s:h('StatusLine', 'texto', 'faixa')
call s:h('StatusLineNC', 'discreto', 'faixa')
call s:h('TabLine', 'discreto', 'faixa')
call s:h('TabLineFill', 'discreto', 'faixa')
call s:h('TabLineSel', 'forte', 'tela', 'bold')
call s:h('Visual', '', 'selecao')
call s:h('Search', 'foco', 'selecao')
call s:h('IncSearch', 'tela', 'foco')
call s:h('CurSearch', 'tela', 'foco')
call s:h('MatchParen', 'foco', '', 'bold')
call s:h('Pmenu', 'texto', 'faixa')
call s:h('PmenuSel', 'forte', 'selecao')
call s:h('PmenuSbar', '', 'faixa')
call s:h('PmenuThumb', '', 'fio')
call s:h('NormalFloat', 'texto', 'faixa')
call s:h('FloatBorder', 'fio', 'faixa')
call s:h('WildMenu', 'forte', 'selecao')
call s:h('QuickFixLine', '', 'selecao')
call s:h('NonText', 'fio')
call s:h('SpecialKey', 'fio')
call s:h('EndOfBuffer', 'tela')
call s:h('Conceal', 'discreto')
call s:h('Directory', 'vinculo')
call s:h('Title', 'forte', '', 'bold')
call s:h('ErrorMsg', 'prazo')
call s:h('WarningMsg', 'atencao')
call s:h('MoreMsg', 'rotulo')
call s:h('ModeMsg', 'rotulo')
call s:h('Question', 'foco')
call s:h('SpellBad', '', '', 'underline')
call s:h('SpellCap', '', '', 'NONE')
call s:h('SpellLocal', '', '', 'NONE')
call s:h('SpellRare', '', '', 'NONE')
call s:h('DiffAdd', 'concluido', 'faixa')
call s:h('DiffChange', 'texto', 'faixa')
call s:h('DiffDelete', 'prazo', 'faixa')
call s:h('DiffText', 'foco', 'selecao')

call s:h('Comment', 'discreto')
call s:h('Constant', 'atencao')
call s:h('String', 'concluido')
call s:h('Identifier', 'citacao')
call s:h('Function', 'texto', '', 'bold')
call s:h('Statement', 'rotulo')
call s:h('PreProc', 'registro')
call s:h('Type', 'vinculo')
call s:h('Special', 'registro')
call s:h('Delimiter', 'discreto')
call s:h('Underlined', 'vinculo', '', 'underline')
call s:h('Error', 'prazo')
call s:h('Todo', 'atencao')
call s:h('Ignore', 'tenue')

call s:h('orgTitulo', 'forte', '', 'bold')
call s:h('orgNivel1', 'forte', '', 'bold')
call s:h('orgNivel2', 'texto', '', 'bold')
call s:h('orgNivel3', 'texto', '', 'bold')
call s:h('orgData', 'atencao')
call s:h('orgCitacao', 'citacao')
call s:h('orgBloco', 'rotulo')
call s:h('orgNegrito', 'forte', '', 'bold')
call s:h('orgItalico', 'texto', '', 'italic')
call s:h('orgCodigo', 'registro')
call s:h('StudiumPrazo', 'discreto', '', 'italic')
call s:h('StudiumAtraso', 'prazo', '', 'italic')

delfunction s:h
unlet s:tinta
