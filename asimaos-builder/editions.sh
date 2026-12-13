# The Asima OS editions, as asimaos/build.sh and asimaos/test.sh offer them: one profile each in
# asimaos-builder/profiles/<short name>.profile.toml (flat keys only). Sourced by bash.
#   editions                  the short names, in the menu's order (lts main)
#   edition_get NAME KEY      one value of a profile
#   choose_edition [ANSWER]   the short name for ANSWER (1, lts, asimaos-lts, "Cosmic LTS"; 2, main, …),
#                             or, without one on a terminal, the menu's choice; prints it
EDITIONS_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/profiles"

edition_get() {   # NAME KEY
    [[ -f ${EDITIONS_DIR}/$1.profile.toml ]] || return 1
    sed -n "s/^$2 = \"\{0,1\}\([^\"]*\)\"\{0,1\}[[:space:]]*\$/\1/p" "${EDITIONS_DIR}/$1.profile.toml" | head -n 1
}

editions() {
    local f n
    for f in "${EDITIONS_DIR}"/*.profile.toml; do
        n=${f##*/}
        n=${n%.profile.toml}
        printf '%s %s\n' "$(edition_get "${n}" number)" "${n}"
    done | sort -n | cut -d' ' -f2
}

choose_edition() {
    local answer=${1:-} e
    if [[ -z ${answer} ]]; then
        if [[ ! -t 0 ]]; then
            echo "Which edition? Name one: $(editions | tr '\n' ' ')" >&2
            return 2
        fi
        echo "Which edition?" >&2
        for e in $(editions); do
            printf '  %s. %-11s %s: %s\n' "$(edition_get "${e}" number)" "$(edition_get "${e}" menu_name)" \
                "$(edition_get "${e}" display_name)" "$(edition_get "${e}" audience)" >&2
        done
        echo "  0. Exit" >&2
        read -r -p "Choice: " answer
    fi
    answer=${answer,,}
    if [[ ${answer} == 0 || -z ${answer} ]]; then
        echo "Nothing was chosen." >&2
        return 1
    fi
    for e in $(editions); do
        if [[ ${answer} == "$(edition_get "${e}" number)" || ${answer} == "${e}" \
              || ${answer} == "$(edition_get "${e}" product_id)" || ${answer} == "$(edition_get "${e}" menu_name | tr '[:upper:]' '[:lower:]')" ]]; then
            echo "${e}"
            return 0
        fi
    done
    echo "Unknown edition: ${answer} (the editions: $(for e in $(editions); do printf '%s or %s, ' "$(edition_get "${e}" number)" "${e}"; done | sed 's/, $//'))" >&2
    return 2
}
