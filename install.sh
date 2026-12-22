#!/usr/bin/env bash
# Instala o Studium no espaço do usuário. Não usa sudo, não altera o shell nem a configuração dos editores.
set -euo pipefail

usage() {
    cat <<'TXT'
uso: bash install.sh [opções]
  --sem-editores     não instala as integrações com Emacs, Vim e Neovim
  --editores LISTA   instala somente estas: emacs,vim,nvim
  --sim              não pergunta nada
  --remover          desinstala o programa e as integrações; ~/Studium não é tocado
TXT
}

here="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
bin_dir="${XDG_BIN_HOME:-$HOME/.local/bin}"
data="${XDG_DATA_HOME:-$HOME/.local/share}"
target="$bin_dir/studium"
bash_completion="$data/bash-completion/completions/studium"
fish_completion="${XDG_CONFIG_HOME:-$HOME/.config}/fish/completions/studium.fish"
editors=ask
assume_yes=0
remove=0
while (( $# )); do
    case "$1" in
        --sem-editores) editors=none ;;
        --editores) editors="${2:?informe a lista}"; shift ;;
        --sim) assume_yes=1 ;;
        --remover) remove=1 ;;
        -h|--help) usage; exit 0 ;;
        *) usage >&2; exit 2 ;;
    esac
    shift
done

say() { printf '%s\n' "$*"; }
section() { printf '\n%s\n' "$*"; }

if (( remove )); then
    if [[ -x "$target" && ! -L "$target" ]]; then "$target" editor remove todos || true; fi
    rm -f -- "$target" "$bash_completion" "$fish_completion"
    rm -rf -- "$data/studium/editors"
    say "Studium removido. Sua pesquisa em ~/Studium não foi alterada."
    exit 0
fi

# ---------------------------------------------------------------- compilação
cxx="${CXX:-$(command -v g++ || command -v clang++ || true)}"
if [[ -z "$cxx" ]]; then
    say "É necessário um compilador de C++20. No Mint, Ubuntu ou Debian: sudo apt install g++" >&2
    exit 1
fi
section "Compilando"
build="$here/build/instalacao"
mkdir -p "$build"
if ! printf '#include <compare>\nint main() { return (1 <=> 2) < 0 ? 0 : 1; }\n' | "$cxx" -std=c++20 -x c++ - -o "$build/.teste" 2>/dev/null; then
    say "O compilador $("$cxx" --version | head -1) não oferece C++20. Use o GCC 10 ou mais novo." >&2
    exit 1
fi
rm -f "$build/.teste"
CXX="$cxx" bash "$here/tools/build.sh" "$build" >/dev/null
"$build/studium" --version

# ---------------------------------------------------------------- programa
mkdir -p "$bin_dir"
old_python=""
if [[ -L "$target" ]]; then
    link="$(readlink "$target")"
    if [[ "$link" == */studium/venv/bin/studium ]]; then
        old_python="${link%/bin/studium}"  # versão 0.1.1
    else
        say "Já existe um link em $target, que aponta para $link. Nada foi substituído." >&2
        exit 1
    fi
elif [[ -e "$target" ]] && ! "$target" --version 2>/dev/null | grep -q '^Studium '; then
    say "Já existe outro programa em $target. Nada foi substituído." >&2
    exit 1
fi
temporary="$(mktemp "$bin_dir/.studium-XXXXXX")"
cp -- "$build/studium" "$temporary"
chmod 755 "$temporary"
mv -f -- "$temporary" "$target"
section "Programa instalado em ${target/#$HOME/\~}"
if [[ -n "$old_python" ]]; then
    say "A versão anterior, em Python, não é mais usada. Para liberar espaço: rm -r ${old_python/#$HOME/\~}"
    say "Seus projetos continuam em ~/Studium e abrem nesta versão sem conversão."
fi

# ---------------------------------------------------------------- shell
mkdir -p "$(dirname "$bash_completion")"
"$target" completar bash > "$bash_completion"
if command -v fish >/dev/null; then
    mkdir -p "$(dirname "$fish_completion")"
    "$target" completar fish > "$fish_completion"
fi

# ---------------------------------------------------------------- editores
found=()
for name in emacs vim nvim; do command -v "$name" >/dev/null && found+=("$name"); done
if [[ "$editors" == ask ]]; then
    editors=none
    if (( ${#found[@]} )); then
        editors="$(IFS=,; echo "${found[*]}")"
        if (( ! assume_yes )) && [[ -t 0 && -t 1 ]]; then
            section "Editores encontrados: ${found[*]}"
            say "A integração traz agenda, busca, citações e versões para dentro do editor."
            say "Ela fica no diretório de pacotes de cada um; seus arquivos de configuração não são alterados."
            read -r -p "Instalar? [S/n] " answer
            case "$answer" in [nN]*) editors=none ;; esac
        fi
    fi
fi
if [[ "$editors" != none ]]; then
    section "Integrações"
    IFS=, read -r -a chosen <<< "$editors"
    "$target" editor instala "${chosen[@]}"
fi

# ---------------------------------------------------------------- próximos passos
section "Para começar"
case ":$PATH:" in
    *":$bin_dir:"*) ;;
    *) say "  export PATH=\"$bin_dir:\$PATH\"     (acrescente a ~/.bashrc ou ~/.zshrc)" ;;
esac
if [[ "${SHELL:-}" == */zsh ]]; then say "  eval \"\$(studium completar zsh)\"     (no ~/.zshrc, depois de compinit)"; fi
say "  studium                             abre a interface"
say "  studium ajuda                       lista os comandos"
command -v git >/dev/null || say "Sem Git, o registro de versões fica desligado: sudo apt install git"
command -v ssh-keygen >/dev/null || say "Sem o ssh-keygen, as cópias saem sem assinatura: sudo apt install openssh-client"
