# Studium: completa comandos no bash.
# Instalado em ~/.local/share/bash-completion/completions/studium, ou: eval "$(studium completar bash)"
_studium() {
    local value rest quoted
    COMPREPLY=()
    while IFS=$'\t' read -r value rest; do
        printf -v quoted '%q' "$value"
        COMPREPLY+=("$quoted")
    done < <(studium __completar "${COMP_WORDS[@]:1:COMP_CWORD}" 2>/dev/null)
}
complete -o default -F _studium studium
