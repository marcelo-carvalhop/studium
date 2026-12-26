" Studium para Vim e Neovim. Tudo que depende de dados passa pelo programa studium:
" datas, busca, agenda e referências têm um só comportamento, no painel, no shell e no editor.

let s:nvim = has('nvim')
let s:avisos = s:nvim || has('patch-9.0.0067')

function! s:programa() abort
  if !empty($STUDIUM_BIN) && executable($STUDIUM_BIN) | return $STUDIUM_BIN | endif
  return get(g:, 'studium_programa', 'studium')
endfunction

function! s:diz(texto) abort
  redraw
  echomsg 'studium: ' . a:texto
endfunction

function! s:erro(texto) abort
  redraw
  echohl ErrorMsg
  echomsg a:texto =~# '^studium:' ? a:texto : 'studium: ' . a:texto
  echohl None
endfunction

" Executa o studium e devolve a saída. Em erro, mostra o motivo e devolve v:null.
function! studium#executa(...) abort
  if !executable(s:programa())
    call s:erro('programa não encontrado. Defina g:studium_programa ou ajuste o PATH.')
    return v:null
  endif
  let l:args = copy(a:000)
  if exists('b:studium_projeto') | call extend(l:args, ['-p', b:studium_projeto, '--root', b:studium_raiz])
  elseif exists('b:studium_diario') | call extend(l:args, ['--root', b:studium_raiz]) | endif
  let l:saida = system(join(map([s:programa()] + l:args, 'shellescape(v:val)'), ' '))
  if v:shell_error
    call s:erro(trim(l:saida))
    return v:null
  endif
  return l:saida
endfunction

function! s:json(...) abort
  let l:saida = call('studium#executa', a:000 + ['--json'])
  return l:saida is v:null ? [] : json_decode(l:saida)
endfunction

function! s:pasta() abort
  return b:studium_raiz . '/Proiecta/' . b:studium_projeto
endfunction

function! s:exige_projeto() abort
  if exists('b:studium_projeto') | return 1 | endif
  if !empty($STUDIUM_PROJETO) && !empty($STUDIUM_HOME)
    let b:studium_projeto = $STUDIUM_PROJETO
    let b:studium_raiz = $STUDIUM_HOME
    return 1
  endif
  call s:erro('este arquivo não pertence a um projeto do Studium.')
  return 0
endfunction

" ---------------------------------------------------------------- ativação

" Nem cópia ao lado do texto (arquivo~) nem desfazer persistente, que fica fora do espaço de trabalho:
" o histórico do projeto já guarda as versões, e a cópia de uma entrada do diário ficaria lá, com o texto
" inteiro, depois que a entrada saísse. g:studium_manter_copias = 1 mantém o que o Vim já faz.
function! s:sem_copias() abort
  if get(g:, 'studium_manter_copias', 0) | return | endif
  setlocal noundofile
  augroup studium_copias
    autocmd! * <buffer>
    autocmd BufWritePre <buffer> let b:studium_backup = &backup | set nobackup
    autocmd BufWritePost <buffer> if exists('b:studium_backup') | let &backup = b:studium_backup | unlet b:studium_backup | endif
  augroup END
endfunction

" Uma entrada do Diarium: fora dos projetos, sem versões, com as bibliografias do próprio cabeçalho.
function! s:ativar_diario() abort
  let l:partes = matchlist(expand('%:p'), '^\(.*\)/Diarium/\%(\d\{4}/\d\{4}-\d\d-\d\d[a-z0-9-]*\|Agenda/agenda\)\.org$')
  if empty(l:partes) || !filereadable(l:partes[1] . '/.studium/config.json') | return | endif
  let b:studium_raiz = l:partes[1]
  let b:studium_diario = 1
  call s:sem_copias()
  setlocal linebreak wrap
  if exists('+breakindent') | setlocal breakindent | endif
  setlocal foldmethod=expr foldexpr=studium#dobra(v:lnum) foldlevel=99
  setlocal comments=fb:-,fb:+,b:#\  commentstring=#\ %s
  if !get(g:, 'studium_sem_ortografia', 0) && !empty(globpath(&runtimepath, 'spell/pt.utf-8.spl'))
    setlocal spell spelllang=pt,en
  endif
  if !get(g:, 'studium_sem_mapas', 0)
    nnoremap <silent><buffer> <LocalLeader>sl :StudiumBiblioteca<CR>
    nnoremap <silent><buffer> <LocalLeader>sD :StudiumDiario<CR>
    nnoremap <silent><buffer> <LocalLeader>sd :StudiumData<CR>
    nnoremap <silent><buffer> <LocalLeader>sL :StudiumLevar<CR>
    xnoremap <silent><buffer> <LocalLeader>sL :StudiumLevar<CR>
    nnoremap <silent><buffer> <LocalLeader>ss :Studium<CR>
  endif
  if empty(&g:statusline) && !get(g:, 'studium_sem_estado', 0)
    setlocal statusline=\ Diarium\ \ \ %t%(\ %m%r%)%=%l/%L\ \ %p\ %%
    if &laststatus < 2 | set laststatus=2 | endif
  endif
endfunction

" Reconhece os arquivos de um projeto e as entradas do Diarium. Fora deles, nada muda no editor.
function! studium#ativar() abort
  let l:partes = matchlist(expand('%:p'), '^\(.*\)/Proiecta/\([a-z0-9-]\+\)/')
  if empty(l:partes) | call s:ativar_diario() | return | endif
  if !filereadable(l:partes[1] . '/Proiecta/' . l:partes[2] . '/project.json') | return | endif
  let b:studium_raiz = l:partes[1]
  let b:studium_projeto = l:partes[2]
  call s:sem_copias()

  if &filetype ==# 'org' || expand('%:e') ==# 'org'
    setlocal omnifunc=studium#completa_citacao
    setlocal linebreak wrap
    if exists('+breakindent') | setlocal breakindent | endif
    setlocal foldmethod=expr foldexpr=studium#dobra(v:lnum) foldlevel=99
    setlocal comments=fb:-,fb:+,b:#\  commentstring=#\ %s
    if !get(g:, 'studium_sem_ortografia', 0) && !empty(globpath(&runtimepath, 'spell/pt.utf-8.spl'))
      setlocal spell spelllang=pt,en
    endif
    call studium#prazos()
  endif

  if !get(g:, 'studium_sem_mapas', 0)
    nnoremap <silent><buffer> <LocalLeader>si :StudiumIr<CR>
    nnoremap <silent><buffer> <LocalLeader>sl :StudiumBiblioteca<CR>
    nnoremap <silent><buffer> <LocalLeader>su :StudiumUsos<CR>
    nnoremap <silent><buffer> <LocalLeader>sf :StudiumValida<CR>
    nnoremap <buffer> <LocalLeader>sn :StudiumNota<Space>
    nnoremap <buffer> <LocalLeader>sc :StudiumCaptura<Space>
    nnoremap <silent><buffer> <LocalLeader>sm :StudiumCartao<CR>
    nnoremap <buffer> <LocalLeader>sa :StudiumAgenda<Space>
    nnoremap <buffer> <LocalLeader>sb :StudiumBusca<Space>
    nnoremap <buffer> <LocalLeader>sv :StudiumVersao<Space>
    nnoremap <silent><buffer> <LocalLeader>st :StudiumConclui<CR>
    nnoremap <silent><buffer> <LocalLeader>sd :StudiumData<CR>
    nnoremap <silent><buffer> <LocalLeader>s+ :<C-U>call studium#desloca(v:count1)<CR>
    nnoremap <silent><buffer> <LocalLeader>s- :<C-U>call studium#desloca(-v:count1)<CR>
    nnoremap <silent><buffer> <LocalLeader>ss :Studium<CR>
  endif
  " A linha de estado do Studium só aparece para quem não escolheu outra.
  if empty(&g:statusline) && !get(g:, 'studium_sem_estado', 0)
    setlocal statusline=%!studium#estado()
    if &laststatus < 2 | set laststatus=2 | endif
  endif
endfunction

" Aberto pelo Studium e sem tema escolhido: usa as cores do Studium.
function! studium#inicio() abort
  if empty($STUDIUM_PROJETO) || get(g:, 'studium_sem_tema', 0) || exists('g:colors_name') | return | endif
  if has('termguicolors') && ($COLORTERM ==# 'truecolor' || $COLORTERM ==# '24bit') | set termguicolors | endif
  silent! syntax enable
  silent! colorscheme studium
endfunction

function! studium#gravado() abort
  if !exists('b:studium_projeto') | return | endif
  unlet! b:studium_ficha
  call studium#prazos()
endfunction

" ---------------------------------------------------------------- estado

function! studium#ficha() abort
  if !exists('b:studium_projeto') | return {} | endif
  if !exists('b:studium_ficha')
    let l:dados = s:json('projeto', 'mostra')
    let b:studium_ficha = type(l:dados) == type({}) ? l:dados : {}
  endif
  return b:studium_ficha
endfunction

" Projeto, prazo, arquivo e posição, na ordem do painel.
function! studium#estado() abort
  let l:buffer = winbufnr(get(g:, 'statusline_winid', win_getid()))
  let l:projeto = getbufvar(l:buffer, 'studium_projeto', '')
  let l:ficha = getbufvar(l:buffer, 'studium_ficha', {})
  if empty(l:ficha) && l:buffer == bufnr('%') | let l:ficha = studium#ficha() | endif
  let l:prazo = has_key(l:ficha, 'days_left') ? '   ' . l:ficha.days_left . (abs(l:ficha.days_left) == 1 ? ' dia' : ' dias') : ''
  return ' ' . l:projeto . l:prazo . '   %t%( %m%r%)%=%l/%L  %p %% '
endfunction

" ---------------------------------------------------------------- navegação

function! s:destinos() abort
  return filter(s:json('indice'), 'has_key(v:val, "file") && !empty(v:val.file)')
endfunction

function! s:abre(destino) abort
  execute 'edit' fnameescape(s:pasta() . '/' . a:destino.file)
  if get(a:destino, 'line', 0) > 0
    call cursor(a:destino.line, 1)
    normal! zv
  endif
endfunction

function! studium#ir(texto) abort
  if !s:exige_projeto() | return | endif
  let l:destinos = s:destinos()
  if empty(l:destinos) | return | endif
  if !empty(a:texto)
    let l:exatos = filter(copy(l:destinos), 'v:val.label ==? a:texto')
    if empty(l:exatos)
      let l:exatos = exists('*matchfuzzy') ? matchfuzzy(l:destinos, a:texto, {'key': 'label'}) : filter(copy(l:destinos), 'v:val.label =~? "\\V" . escape(a:texto, "\\")')
    endif
    if empty(l:exatos) | call s:erro('nada encontrado para "' . a:texto . '".') | return | endif
    call s:abre(l:exatos[0])
    return
  endif
  if s:nvim
    call luaeval('require("studium").escolher(_A)', l:destinos)
    return
  endif
  let l:linhas = map(copy(l:destinos), {i, d -> printf('%3d  %-9s %s', i + 1, d.kind, d.label)})
  let l:n = inputlist(['Abrir (número e Enter):'] + l:linhas)
  if l:n > 0 && l:n <= len(l:destinos) | call s:abre(l:destinos[l:n - 1]) | endif
endfunction

function! studium#abre(destino) abort
  call s:abre(a:destino)
endfunction

function! studium#completa_ir(inicio, linha, posicao) abort
  if !s:exige_projeto() | return [] | endif
  return filter(map(s:destinos(), 'v:val.label'), 'v:val =~? "\\V" . escape(a:inicio, "\\")')
endfunction

function! studium#painel() abort
  if !empty($STUDIUM_PROJETO)  " foi o painel que abriu este editor
    confirm wqall
    return
  endif
  let l:cmd = shellescape(s:programa()) . (exists('b:studium_projeto') ? ' -p ' . shellescape(b:studium_projeto) : '')
  if s:nvim
    tabnew
    call termopen(l:cmd, {'on_exit': {-> execute('silent! bdelete!')}})
    startinsert
  elseif has('terminal')
    execute 'tab terminal ++close' l:cmd
  else
    execute '!' . l:cmd
  endif
  checktime
endfunction

" ---------------------------------------------------------------- documentos

let s:modelos = ['nota', 'fichamento', 'hipotese', 'experimento', 'texto', 'revisao', 'reuniao', 'progresso']

function! studium#nota(texto) abort
  if !s:exige_projeto() | return | endif
  let l:palavras = split(a:texto)
  let l:modelo = !empty(l:palavras) && index(s:modelos, l:palavras[0]) >= 0 ? remove(l:palavras, 0) : 'nota'
  let l:titulo = join(l:palavras)
  if empty(l:titulo) | let l:titulo = input('Título (' . l:modelo . '): ') | endif
  if empty(l:titulo) | return | endif
  let l:saida = studium#executa('nota', 'nova', l:titulo, '--modelo', l:modelo)
  if l:saida is v:null | return | endif
  let l:arquivo = matchstr(l:saida, 'Documento criado: \zs.*\.org')
  call s:abre({'file': l:arquivo})
endfunction

function! studium#completa_nota(inicio, linha, posicao) abort
  return len(split(a:linha[:a:posicao], '\s\+', 1)) > 2 ? [] : filter(copy(s:modelos), 'v:val =~# "^" . a:inicio')
endfunction

function! studium#busca(expressao) abort
  if !s:exige_projeto() | return | endif
  let l:itens = map(s:json('busca', a:expressao), {_, m -> {'filename': s:pasta() . '/' . m.relative, 'lnum': m.line, 'text': m.excerpt}})
  if empty(l:itens) | call s:diz('nenhuma ocorrência de "' . a:expressao . '".') | return | endif
  call setqflist([], ' ', {'title': 'Studium: ' . a:expressao, 'items': l:itens})
  copen
endfunction

function! studium#versao(descricao) abort
  if !s:exige_projeto() | return | endif
  silent wall
  let l:saida = studium#executa('versao', 'registra', a:descricao)
  if l:saida isnot v:null | call s:diz(trim(l:saida)) | endif
endfunction

" ---------------------------------------------------------------- agenda

function! studium#agenda(texto) abort
  if !s:exige_projeto() | return | endif
  if empty(a:texto) | call s:abre({'file': 'Agenda/agenda.org'}) | return | endif
  let l:saida = studium#executa('agenda', 'nova', a:texto)
  if l:saida isnot v:null
    checktime
    call s:diz(trim(l:saida))
  endif
endfunction

" TODO <-> DONE, com a data de conclusão, no formato do Org.
function! studium#conclui() abort
  let l:linha = search('^\*\+ ', 'bcnW')
  if !l:linha | call s:erro('nenhum título acima do cursor.') | return | endif
  let l:texto = getline(l:linha)
  let l:abaixo = getline(l:linha + 1)
  let l:plano = l:abaixo =~# '^\s*\%(DEADLINE\|SCHEDULED\|CLOSED\):'
  if l:texto =~# '^\*\+ TODO\>'
    call setline(l:linha, substitute(l:texto, '\<TODO\>', 'DONE', ''))
    let l:carimbo = 'CLOSED: [' . s:carimbo(strftime('%Y-%m-%d')) . strftime(' %H:%M') . ']'
    if l:plano | call setline(l:linha + 1, substitute(l:abaixo, '^\s*', '&' . l:carimbo . ' ', ''))
    else | call append(l:linha, l:carimbo) | endif
  elseif l:texto =~# '^\*\+ DONE\>'
    call setline(l:linha, substitute(l:texto, '\<DONE\>', 'TODO', ''))
    if l:plano
      let l:resto = substitute(l:abaixo, 'CLOSED: \[[^]]*\]\s*', '', '')
      if l:resto =~# '^\s*$' | silent execute (l:linha + 1) . 'delete _' | else | call setline(l:linha + 1, l:resto) | endif
    endif
  else
    call setline(l:linha, substitute(l:texto, '^\*\+ ', '&TODO ', ''))
  endif
  call studium#prazos()
endfunction

function! s:carimbo(iso) abort
  return a:iso . ' ' . ['dom', 'seg', 'ter', 'qua', 'qui', 'sex', 'sáb'][strftime('%w', strptime('%Y-%m-%d', a:iso)) % 7]
endfunction

let s:data = '<\d\{4}-\d\d-\d\d[^>]*>'

" Escreve uma data, ou troca a que está na linha. Aceita 30/06, sexta, +10d.
function! studium#data(texto) abort
  let l:texto = empty(a:texto) ? input('Data (30/06, sexta, +10d): ') : a:texto
  if empty(l:texto) | return | endif
  let l:nova = studium#executa('__data', l:texto)
  if l:nova is v:null | return | endif
  let l:nova = trim(l:nova)
  let l:linha = getline('.')
  if l:linha =~# s:data
    call setline('.', substitute(l:linha, s:data, l:nova, ''))
  else
    let l:coluna = col('.')
    call setline('.', strpart(l:linha, 0, l:coluna) . (l:linha =~# '\S$' && l:coluna >= strlen(l:linha) ? ' ' : '') . l:nova . strpart(l:linha, l:coluna))
  endif
  call studium#prazos()
endfunction

" Avança ou recua, em dias, a data da linha.
function! studium#desloca(dias) abort
  let l:linha = getline('.')
  let l:atual = matchstr(l:linha, s:data)
  if empty(l:atual) | call s:erro('nenhuma data nesta linha.') | return | endif
  let l:base = matchstr(l:atual, '\d\{4}-\d\d-\d\d')
  let l:nova = studium#executa('__data', printf('%+dd', a:dias), l:base)
  if l:nova is v:null | return | endif
  let l:resto = matchstr(l:atual, '^<\S\+\%( [^0-9 +>.-]\+\)\?\zs.*\ze>$')
  call setline('.', substitute(l:linha, s:data, trim(l:nova)[:-2] . l:resto . '>', ''))
  call studium#prazos()
endfunction

" Ao lado de cada prazo em aberto, quanto falta.
function! studium#prazos() abort
  if !s:avisos || !exists('b:studium_projeto') || !exists('*strptime') || get(g:, 'studium_sem_avisos', 0) | return | endif
  if s:nvim
    if !exists('s:espaco') | let s:espaco = nvim_create_namespace('studium') | endif
    call nvim_buf_clear_namespace(0, s:espaco, 0, -1)
  else
    if empty(prop_type_get('studium_prazo')) | call prop_type_add('studium_prazo', {'highlight': 'StudiumPrazo'}) | endif
    if empty(prop_type_get('studium_atraso')) | call prop_type_add('studium_atraso', {'highlight': 'StudiumAtraso'}) | endif
    call prop_remove({'types': ['studium_prazo', 'studium_atraso'], 'all': 1})
  endif
  let l:hoje = strptime('%Y-%m-%d', empty($STUDIUM_AGORA) ? strftime('%Y-%m-%d') : $STUDIUM_AGORA[:9])
  let l:aberta = 1
  for l:n in range(1, min([line('$'), 5000]))
    let l:linha = getline(l:n)
    if l:linha =~# '^\*\+ ' | let l:aberta = l:linha !~# '^\*\+ DONE\>' | endif
    if !l:aberta || l:linha !~# '<\d\{4}-\d\d-\d\d' | continue | endif
    let l:data = strptime('%Y-%m-%d', matchstr(l:linha, '<\zs\d\{4}-\d\d-\d\d'))
    let l:dias = float2nr(round((l:data - l:hoje) / 86400.0))
    let l:texto = l:dias == 0 ? 'hoje' : l:dias == 1 ? 'amanhã' : l:dias > 0 ? 'em ' . l:dias . ' dias' : 'há ' . -l:dias . (l:dias == -1 ? ' dia' : ' dias')
    let l:grupo = l:dias < 0 ? 'atraso' : 'prazo'
    if s:nvim
      call nvim_buf_set_extmark(0, s:espaco, l:n - 1, 0, {'virt_text': [['  ' . l:texto, l:grupo ==# 'atraso' ? 'StudiumAtraso' : 'StudiumPrazo']], 'virt_text_pos': 'eol'})
    else
      call prop_add(l:n, 0, {'type': 'studium_' . l:grupo, 'text': '  ' . l:texto, 'text_align': 'after'})
    endif
  endfor
endfunction

" ---------------------------------------------------------------- texto

function! studium#dobra(linha) abort
  let l:nivel = strlen(matchstr(getline(a:linha), '^\*\+\ze '))
  return l:nivel ? '>' . l:nivel : '='
endfunction

" Dicionário científico: consultas explícitas, sem cache permanente de chaves.
function! s:dicionario_path() abort
  let l:prefixo = s:pasta() . '/'
  let l:arquivo = expand('%:p')
  let l:relativo = stridx(l:arquivo, l:prefixo) == 0 ? strpart(l:arquivo, strlen(l:prefixo)) : ''
  return l:relativo =~# '^Scriptorium/[^/]\+\.org$' ? l:relativo : ''
endfunction

function! s:dicionario_json(args, ...) abort
  let l:args = ['scriptorium', 'dicionario'] + a:args + ['--api', '1', '--json']
  if a:0
    let l:args += ['-p', b:studium_projeto, '--root', b:studium_raiz]
    let l:saida = system(join(map([s:programa()] + l:args, 'shellescape(v:val)'), ' '), a:1)
    if v:shell_error | call s:erro(trim(l:saida)) | return {} | endif
  else
    let l:saida = call('studium#executa', l:args)
  endif
  if l:saida is v:null | return {} | endif
  try
    let l:dados = json_decode(l:saida)
    if type(l:dados) != type({}) || get(l:dados, 'api', 0) != 1
      call s:erro('API do dicionário incompatível.')
      return {}
    endif
    return l:dados
  catch
    call s:erro('Resposta inválida do dicionário.')
    return {}
  endtry
endfunction

function! studium#dicionario_itens(consulta, ...) abort
  if !s:exige_projeto() | return [] | endif
  let l:args = [a:consulta, '--limite', '40000'] + a:000
  let l:path = s:dicionario_path()
  if !empty(l:path) | let l:args += ['--arquivo', l:path] | endif
  let l:dados = s:dicionario_json(l:args)
  if !empty(l:dados) && !get(l:dados, 'completo', 0) | call s:diz('Catálogo parcial; refine a consulta.') | endif
  return get(l:dados, 'itens', [])
endfunction

" Ctrl-X Ctrl-O em citações ou referências cruzadas; nenhuma consulta em redraw.
function! studium#completa_citacao(procura, base) abort
  if a:procura
    let l:antes = strpart(getline('.'), 0, col('.') - 1)
    let l:inicio = match(l:antes, '\[cite[^]]*@\zs[A-Za-z0-9_:.-]*$')
    let b:studium_completa_tipo = 'chaves'
    if l:inicio < 0
      let l:inicio = match(l:antes, '\[\[\zs\%(fig\|tab\|eq\|cod\):[A-Za-z0-9_:.-]*$')
      let b:studium_completa_tipo = 'Objetos'
    endif
    if l:inicio < 0
      let l:inicio = match(l:antes, '\[\[\zsgls:[A-Za-z0-9_:.-]*$')
      let b:studium_completa_tipo = 'Glossário'
    endif
    return l:inicio < 0 ? -3 : l:inicio
  endif
  if !exists('b:studium_projeto') | return [] | endif
  let l:tipo = get(b:, 'studium_completa_tipo', 'chaves')
  let l:itens = studium#dicionario_itens(a:base, '--tipo', l:tipo)
  return map(l:itens, {_, r -> {'word': (l:tipo ==# 'Glossário' ? 'gls:' : '') . r.chave,
        \ 'menu': r.ano . '  ' . strcharpart(r.titulo, 0, 60), 'info': r.autor . "\n" . r.estado}})
endfunction

let s:escolhas_dicionario = {}
function! studium#completa_material(lead, line, pos) abort
  return sort(filter(keys(s:escolhas_dicionario), {_, k -> stridx(tolower(k), tolower(a:lead)) >= 0}))
endfunction

function! s:rotulo(item) abort
  return a:item.id . ' | ' . a:item.titulo . ' | ' . a:item.autor . ' | ' . a:item.estado . ' | ' . a:item.arquivo . ':' . a:item.linha
endfunction

function! s:escolhe(consulta) abort
  let l:itens = studium#dicionario_itens(a:consulta, '--todos')
  if empty(l:itens) | call s:erro('Nenhum material localizado.') | return {} | endif
  let s:escolhas_dicionario = {}
  for l:i in l:itens | let s:escolhas_dicionario[s:rotulo(l:i)] = l:i | endfor
  try
    let l:escolha = input('Material (Tab para completar): ', '', 'customlist,studium#completa_material')
    if empty(l:escolha) | return {} | endif
    if !has_key(s:escolhas_dicionario, l:escolha) | call s:erro('Selecione uma entrada do catálogo.') | return {} | endif
    return s:escolhas_dicionario[l:escolha]
  finally
    let s:escolhas_dicionario = {}
  endtry
endfunction

" Uma alteração no buffer; nenhuma gravação automática.
function! studium#insere_material(item, ...) abort
  if !get(a:item, 'inserivel', 0) | call s:erro(get(a:item, 'estado', 'Material indisponível.')) | return | endif
  let l:insercao = a:item.insercao
  let l:definicao = ''
  if a:item.id =~# '^rodape-local:' && s:dicionario_path() !=# a:item.arquivo
    call s:erro('Rodapé pertence a outro texto.') | return
  endif
  if a:item.id =~# '^transclusao:' && s:dicionario_path() ==# a:item.arquivo
    call s:erro('Transclusão do próprio texto.') | return
  endif
  if a:item.id =~# '^rodape:'
    if empty(s:dicionario_path()) | call s:erro('Abra um texto Org do Scriptorium.') | return | endif
    let l:label = input('Rótulo do rodapé: ')
    if l:label !~# '^[A-Za-z0-9_-]\+$' | call s:erro('Rótulo inválido.') | return | endif
    if stridx(join(getline(1, '$'), "\n"), '[fn:' . l:label . ']') >= 0
      call s:erro('Rótulo já utilizado.') | return
    endif
    let l:trecho = input('Trecho publicável da nota: ')
    let l:dados = s:dicionario_json(['rodape', strpart(a:item.id, 7), l:label], l:trecho)
    if empty(l:dados) | return | endif
    let l:insercao = l:dados.insercao
    let l:definicao = l:dados.definicao
  elseif a:0 && a:item.id =~# '^cite:'
    if a:1 =~# '[][;@[:cntrl:]]' | call s:erro('Localizador inválido.') | return | endif
    let l:insercao = '[cite:@' . a:item.chave . (empty(a:1) ? '' : ', ' . a:1) . ']'
  endif
  if empty(l:insercao) | call s:erro('Material sem chamada inserível.') | return | endif
  let l:linha = getline('.')
  let l:pos = col('.') - 1
  let l:partes = split(strpart(l:linha, 0, l:pos) . l:insercao . strpart(l:linha, l:pos), "\n", 1)
  call setline('.', l:partes[0])
  if len(l:partes) > 1
    undojoin
    call append(line('.'), l:partes[1:])
  endif
  if !empty(l:definicao)
    undojoin
    call append(line('$'), split(l:definicao, "\n", 1))
  endif
endfunction

function! studium#dicionario(consulta, localizador) abort
  if !s:exige_projeto() | return | endif
  let l:query = empty(a:consulta) ? input('Dicionário (chave, título, autor, tipo): ') : a:consulta
  let l:item = s:escolhe(l:query)
  if empty(l:item) | return | endif
  if a:localizador && l:item.id =~# '^cite:'
    call studium#insere_material(l:item, input('Localizador (p. 42): '))
  else
    call studium#insere_material(l:item)
  endif
endfunction

function! s:relatorio(dados) abort
  if empty(a:dados) | return | endif
  let l:lista = map(copy(get(a:dados, 'itens', [])), {_, r -> {'filename': s:pasta() . '/' . r.arquivo,
        \ 'lnum': r.linha, 'col': r.coluna, 'text': r.id . ': ' . r.estado}})
  call setloclist(0, l:lista, 'r')
  if empty(l:lista) | call s:diz('Nenhuma ocorrência.') | else | lopen | endif
  if !get(a:dados, 'completo', 0) | call s:diz('Consulta parcial.') | endif
endfunction

function! studium#valida() abort
  if !s:exige_projeto() | return | endif
  let l:path = s:dicionario_path()
  if empty(l:path) | call s:erro('Abra um texto Org do Scriptorium.') | return | endif
  call s:relatorio(s:dicionario_json(['valida', l:path, '--stdin'], join(getline(1, '$'), "\n") . "\n"))
endfunction

function! studium#usos(id) abort
  if !s:exige_projeto() | return | endif
  let l:id = empty(a:id) ? get(s:escolhe(input('Procurar usos: ')), 'id', '') : a:id
  if !empty(l:id) | call s:relatorio(s:dicionario_json(['usos', l:id])) | endif
endfunction

highlight default link StudiumPrazo Comment
highlight default link StudiumAtraso WarningMsg


" Captura rápida sem mudar a janela ou o buffer de origem.
function! studium#captura(texto) abort
  if !s:exige_projeto() | return | endif
  let l:texto = empty(a:texto) ? input('Captura Notae: ') : a:texto
  if empty(trim(l:texto)) | return | endif
  let l:saida = studium#executa('notae', 'captura', l:texto, '--tipo', 'post-it')
  if l:saida isnot v:null | call s:diz(trim(l:saida)) | endif
endfunction

" Cartão da Memoria a partir do que se está lendo: o arquivo aberto vira a origem do cartão.
function! studium#cartao(pergunta) abort
  if !s:exige_projeto() | return | endif
  let l:pergunta = empty(a:pergunta) ? input('Memoria, pergunta: ') : a:pergunta
  if empty(trim(l:pergunta)) | return | endif
  let l:resposta = input('Resposta: ')
  let l:origem = substitute(expand('%:p'), '^' . escape(s:pasta(), '\.') . '/', '', '')
  let l:saida = studium#executa('memoria', 'novo', l:pergunta, '--resposta', l:resposta, '--origem', l:origem)
  if l:saida isnot v:null | call s:diz(trim(l:saida)) | endif
endfunction

" ---------------------------------------------------------------- Diarium

" A página de hoje, criada na primeira vez; com um título, outra entrada do dia.
function! studium#diario(titulo) abort
  let l:saida = empty(a:titulo) ? studium#executa('diario', 'hoje', '--json')
        \ : studium#executa('diario', 'nova', a:titulo, '--json')
  if l:saida is v:null | return | endif
  let l:dados = json_decode(l:saida)
  if type(l:dados) != type({}) || !has_key(l:dados, 'caminho') | call s:erro('o diário não devolveu o arquivo.') | return | endif
  execute 'edit' fnameescape(l:dados.caminho)
endfunction

" A linha do cabeçalho que a citação pede, se ainda não estiver nele.
function! s:cabecalho(linha) abort
  if empty(a:linha) || search('^\V' . escape(a:linha, '\') . '\$', 'nw') | return | endif
  let l:fim = 0
  while l:fim < line('$') && getline(l:fim + 1) =~# '^#+\w\+:' | let l:fim += 1 | endwhile
  undojoin
  call append(l:fim, a:linha)
endfunction

function! s:biblioteca_diario() abort
  let l:categorias = ['Referências', 'Citações', 'Notas']
  let l:n = inputlist(['Materiais dos projetos:'] + map(copy(l:categorias), {i, v -> printf('%d  %s', i + 1, v)}))
  if l:n < 1 || l:n > len(l:categorias) | return | endif
  let l:todos = s:json('diario', 'materiais')
  let l:tipo = ['referência', 'citação', ''][l:n - 1]
  let l:itens = filter(l:todos, {_, m -> empty(l:tipo) ? index(['referência', 'citação'], m.tipo) < 0 : m.tipo ==# l:tipo})
  if empty(l:itens) | call s:erro('Nenhum material deste tipo nos projetos.') | return | endif
  let l:n = inputlist(['Inserir:'] + map(copy(l:itens), {i, v -> printf('%d  %s  %s  %s', i + 1, v.projeto, v.titulo, v.detalhe)}))
  if l:n < 1 || l:n > len(l:itens) | return | endif
  let l:item = l:itens[l:n - 1]
  let l:linha = getline('.')
  let l:pos = col('.') - 1
  let l:partes = split(strpart(l:linha, 0, l:pos) . l:item.insercao . strpart(l:linha, l:pos), "\n", 1)
  call setline('.', l:partes[0])
  if len(l:partes) > 1
    undojoin
    call append(line('.'), l:partes[1:])
  endif
  call s:cabecalho(get(l:item, 'bibliografia', ''))
endfunction

" Leva a entrada, ou as linhas marcadas, a uma nota de um projeto. Antes, diz que o trecho passa a ter as
" versões do projeto e pergunta pelo vínculo: com ele, a nota guarda a entrada de onde veio e a entrada ganha no
" cabeçalho a linha #+STUDIUM_LEVADO. O buffer é gravado antes e relido depois.
function! studium#levar(inicio, fim, marcado) abort
  if !exists('b:studium_diario') | call s:erro('isto não é uma entrada do Diarium.') | return | endif
  let l:projetos = map(s:json('projeto', 'lista'), {_, p -> p.id})
  if empty(l:projetos) | call s:erro('crie um projeto primeiro.') | return | endif
  let l:n = inputlist(['Levar ao projeto:'] + map(copy(l:projetos), {i, v -> printf('%d  %s', i + 1, v)}))
  if l:n < 1 || l:n > len(l:projetos) | return | endif
  let l:vinculo = confirm('O trecho vira uma nota privada de ' . l:projetos[l:n - 1]
        \ . ' e passa a ter as versões e as cópias do projeto. Guardar o vínculo com a entrada?',
        \ "&Não\n&Sim\n&Cancelar", 1)
  if l:vinculo == 3 || l:vinculo == 0 | return | endif
  if &modified | silent write | endif
  let l:entrada = substitute(expand('%:p'), '^\V' . escape(b:studium_raiz, '\') . '/Diarium/', '', '')
  let l:args = ['diario', 'leva', l:entrada, l:projetos[l:n - 1], '--confirmar']
  if l:vinculo == 2 | call add(l:args, '--vinculo') | endif
  if a:marcado | call extend(l:args, ['--linhas', a:inicio . '-' . a:fim]) | endif
  let l:saida = call('studium#executa', l:args + ['--json'])
  if l:saida is v:null | return | endif
  let l:dados = json_decode(l:saida)
  let l:vista = winsaveview()
  silent edit
  call winrestview(l:vista)
  call s:diz('levado para ' . l:dados.projeto . ', em ' . l:dados.arquivo)
endfunction

" Insere no buffer atual, e não no arquivo em disco; permite desfazer normalmente.
function! studium#biblioteca() abort
  if exists('b:studium_diario') | call s:biblioteca_diario() | return | endif
  call studium#dicionario('', 0)
endfunction
