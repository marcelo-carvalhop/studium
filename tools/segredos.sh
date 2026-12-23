#!/usr/bin/env bash
# Procura, nos arquivos rastreados por um repositório Git (ou em todos os arquivos de uma pasta sem Git), o que não
# deve ser distribuído: chaves privadas, tokens conhecidos, senhas escritas em configuração e caminhos pessoais.
# Nada é alterado. O que é encontrado sai mascarado: o arquivo, a linha e o tipo, nunca o valor.
#
#   bash tools/segredos.sh [pasta]        (a pasta do repositório; o padrão é a deste script)
#
# Sai com 1 quando encontra algo. Um achado não prova um segredo real: confira cada um. Se for real, não o publique,
# revogue-o ou troque-o onde ele vale, e só então limpe o histórico, se for o caso.
set -u
root=$(cd -- "${1:-$(dirname -- "${BASH_SOURCE[0]}")/..}" && pwd)
cd "$root" || exit 2
if git rev-parse --is-inside-work-tree > /dev/null 2>&1; then
    mapfile -d "" list < <(git ls-files -z --cached --others --exclude-standard)
else
    mapfile -d '' list < <(find . -type f -not -path './.git/*' -print0)
fi
patterns=(
    'chave privada|-----BEGIN [A-Z ]*PRIVATE KEY-----'
    'chave privada do age|AGE-SECRET-KEY-1[0-9A-Z]{20,}'
    'token do GitHub|gh[pousr]_[A-Za-z0-9]{30,}|github_pat_[A-Za-z0-9_]{20,}'
    'chave da AWS|AKIA[0-9A-Z]{16}'
    'token do Slack|xox[abposr]-[A-Za-z0-9-]{10,}'
    'chave de API do Google|AIza[0-9A-Za-z_-]{35}'
    'senha em configuração|(password|passwd|senha)[[:space:]]*[:=][[:space:]]*[^[:space:]<>{}$]{6,}'
    'caminho pessoal|/home/[a-z][a-z0-9_-]*/|/Users/[A-Za-z][A-Za-z0-9_-]*/'
)
# Known examples that are not secrets (fictitious paths that the audit of the Praesentatio must catch, in its code
# and its tests): one "tipo|arquivo" per line in tools/segredos.permitidos.
declare -A allowed=()
if [[ -f "$root/tools/segredos.permitidos" ]]; then
    while IFS= read -r rule; do
        [[ -z "$rule" || "$rule" == \#* ]] || allowed["$rule"]=1
    done < "$root/tools/segredos.permitidos"
fi
found=0
skipped=0
for file in "${list[@]}"; do
    file=${file#./}
    [[ -f "$file" && ! -L "$file" ]] || continue
    # Binary files are read too: a key inside an archive of fixtures counts.
    for entry in "${patterns[@]}"; do
        kind=${entry%%|*}
        regex=${entry#*|}
        while IFS=: read -r line _; do
            [[ -n "$line" ]] || continue
            if [[ -n "${allowed["$kind|$file"]:-}" ]]; then
                skipped=$((skipped + 1))
                continue
            fi
            printf '%s:%s: %s (valor omitido)\n' "$file" "$line" "$kind"
            found=1
        done < <(grep -a -n -E -o -e "$regex" -- "$file" 2>/dev/null | cut -d: -f1 | sort -un | sed 's/$/:/')
    done
    # Compressed fixtures: what is inside them, without extracting anything to disk.
    case "$file" in
        *.tar.gz | *.tgz)
            for entry in "${patterns[@]:0:2}"; do
                kind=${entry%%|*}
                regex=${entry#*|}
                if gzip -dc -- "$file" 2>/dev/null | grep -a -q -E -e "$regex"; then
                    printf '%s: %s, dentro do arquivo compactado (valor omitido)\n' "$file" "$kind"
                    found=1
                fi
            done
            ;;
    esac
done
if [[ $found -eq 0 ]]; then
    echo "Nada encontrado em ${#list[@]} arquivos."
fi
if [[ $skipped -gt 0 ]]; then
    echo "$skipped ocorrência(s) de exemplos fictícios conhecidos, listados em tools/segredos.permitidos."
fi
exit $found
