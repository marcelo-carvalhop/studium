#compdef studium
# Studium: completa comandos no zsh.
# No ~/.zshrc, depois de compinit: eval "$(studium completar zsh)"
_studium() {
    local -a items
    local value description
    while IFS=$'\t' read -r value description; do
        items+=("${value//:/\\:}:${description}")
    done < <(studium __completar "${(@)words[2,CURRENT]}" 2>/dev/null)
    if (( ${#items} )); then _describe -V 'studium' items; else _files; fi
}
if [[ "${funcstack[1]}" == "_studium" ]]; then
    _studium "$@"
elif (( $+functions[compdef] )); then
    compdef _studium studium
fi
