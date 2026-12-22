# Studium: completa comandos no fish.
# Instalado em ~/.config/fish/completions/studium.fish, ou: studium completar fish | source
complete -c studium -f -a '(studium __completar (commandline -opc)[2..-1] (commandline -ct))'
