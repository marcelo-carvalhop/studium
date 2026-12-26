"""Exercise the native Vim/Neovim entry points on an isolated real workspace."""
import os
import pathlib
import subprocess
import sys
import tempfile

editor, binary, source = map(pathlib.Path, sys.argv[1:])
with tempfile.TemporaryDirectory(prefix="studium-dicionario-") as directory:
    tmp = pathlib.Path(directory)
    root = tmp / "Pesquisa com espaços"
    home = tmp / "home"
    home.mkdir()
    env = os.environ.copy()
    env.update(HOME=str(home), STUDIUM_HOME=str(root), STUDIUM_BIN=str(binary),
               GIT_CONFIG_GLOBAL="/dev/null", GIT_CONFIG_SYSTEM="/dev/null",
               STUDIUM_AGORA="2027-03-22T13:42",
               STUDIUM_TEST_RUNTIME=str(source / "editors/vim"),
               STUDIUM_TEST_ERRORS=str(tmp / "erros.txt"))
    for name in ("XDG_CONFIG_HOME", "XDG_DATA_HOME", "XDG_CACHE_HOME",
                 "XDG_STATE_HOME", "STUDIUM_PROJETO"):
        env.pop(name, None)
    def run(*args):
        subprocess.run(args, env=env, check=True, timeout=20,
                       stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    run(binary, "iniciar", "--autor", "Pesquisador")
    run(binary, "projeto", "novo", "Pesquisa", "--id", "teste")
    project = root / "Proiecta/teste"
    (project / "Bibliotheca/referencias.bib").write_text(
        "@article{silva2024,title={Rede lógica},author={Silva},year={2024}}\n",
        encoding="utf-8")
    manuscript = project / "Scriptorium/texto.org"
    saved = "#+TITLE: Teste\n\nTexto\n"
    manuscript.write_text(saved, encoding="utf-8")
    env["STUDIUM_TEST_MANUSCRIPT"] = str(manuscript)
    script = tmp / "teste.vim"
    script.write_text(r'''
set nocompatible
execute 'set runtimepath^=' . fnameescape($STUDIUM_TEST_RUNTIME)
let g:studium_sem_avisos = 1
let g:studium_sem_tema = 1
let g:studium_sem_ortografia = 1
runtime plugin/studium.vim
execute 'edit ' . fnameescape($STUDIUM_TEST_MANUSCRIPT)
call assert_equal('teste', b:studium_projeto)
for nome in ['gravado', 'ficha', 'estado', 'ir', 'painel', 'nota', 'busca', 'agenda', 'versao', 'data', 'prazos', 'dobra']
  call assert_true(exists('*studium#' . nome), 'Função legada ausente: ' . nome)
endfor
let itens = studium#dicionario_itens('silva', '--tipo', 'chaves')
call assert_equal(1, len(itens))
if len(itens) == 1
  call cursor(3, 1)
  call studium#insere_material(itens[0], 'p. 42')
  call assert_equal('[cite:@silva2024, p. 42]Texto', getline(3))
  call assert_true(&modified)
endif
call setline(3, '[cite:@ausente]')
let origem = win_getid()
call studium#valida()
let lista = getloclist(win_id2win(origem))
call assert_equal(1, len(lista))
if len(lista) == 1
  call assert_equal(3, lista[0].lnum)
  call assert_match('cite:ausente', lista[0].text)
endif
if !empty(v:errors)
  call writefile(v:errors, $STUDIUM_TEST_ERRORS)
  cquit
endif
qa!
''', encoding="utf-8")
    options = ["--headless", "-u", "NONE", "-n"] if editor.name == "nvim" else ["-Nu", "NONE", "-n", "-es"]
    result = subprocess.run([str(editor), *options, "-S", str(script)], env=env,
                            capture_output=True, timeout=30)
    if result.returncode:
        print(result.stdout.decode(errors="replace"), result.stderr.decode(errors="replace"))
        if (tmp / "erros.txt").exists():
            print((tmp / "erros.txt").read_text())
        sys.exit(result.returncode)
    assert manuscript.read_text(encoding="utf-8") == saved, "Editor wrote on disk"
