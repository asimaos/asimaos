# shellcheck shell=bash
# Asima OS builder (host side): the stage runner every edition's build.sh sources. The stages are the
# edition's own (its builder/stages/NN-name.sh) and the shared ones (asimaos-shared/builder/stages),
# all of them in the order of their numbers; an edition's own stage replaces a shared one with the
# same number. Each stage runs in its own container of the edition's builder image, with the
# edition's folder at /work and asimaos-shared read-only at /shared.
#   run_stages              every stage
#   run_stages 40 50 60     only these, in this order
#   run_stages --list       the stages and where each comes from; runs nothing
# build-edition.sh sets, before calling it (in the edition's folder):
#   IMAGE          the builder image
#   SHARED_DIR     asimaos-shared on the host
#   EDITION_ARGS   more podman arguments of this edition (its package cache, for example)

# PLAN[NN] = "edition:NN-name.sh" or "shared:NN-name.sh"
stage_plan() {
    declare -gA PLAN=()
    local f n
    for f in "${SHARED_DIR}"/builder/stages/[0-9][0-9]-*.sh; do
        [[ -f ${f} ]] || continue
        n=${f##*/}
        PLAN[${n:0:2}]="shared:${n}"
    done
    for f in builder/stages/[0-9][0-9]-*.sh; do
        [[ -f ${f} ]] || continue
        n=${f##*/}
        PLAN[${n:0:2}]="edition:${n}"
    done
}

run_stages() {
    local list=0 n where name path started
    local -a nums=() times=()
    if [[ ${1:-} == --list ]]; then list=1; shift; fi
    stage_plan
    if (($#)); then
        nums=("$@")
    else
        mapfile -t nums < <(printf '%s\n' "${!PLAN[@]}" | sort)
    fi
    for n in "${nums[@]}"; do
        [[ -n ${PLAN[${n}]:-} ]] || { echo "unknown stage: ${n} (the stages: $(printf '%s\n' "${!PLAN[@]}" | sort | tr '\n' ' '))" >&2; exit 1; }
    done
    if ((list)); then
        for n in "${nums[@]}"; do
            printf '  %-24s %s\n' "${PLAN[${n}]#*:}" "$([[ ${PLAN[${n}]%%:*} == shared ]] && echo "shared (asimaos-shared/builder/stages)" || echo "this edition (builder/stages)")"
        done
        return 0
    fi
    for n in "${nums[@]}"; do
        where=${PLAN[${n}]%%:*} name=${PLAN[${n}]#*:}
        if [[ ${where} == shared ]]; then path="/shared/builder/stages/${name}"; else path="/work/builder/stages/${name}"; fi
        started=${SECONDS}
        # The update tests' later versions pass these through; unset, they stay unset.
        podman run --rm --privileged \
            -e ASIMAOS_VERSION_OVERRIDE -e ASIMAOS_NOTES_EXTRA -e ASIMAOS_TEST_BREAK \
            -v "${PWD}:/work:Z" \
            -v "${SHARED_DIR}:/shared:ro,z" \
            "${EDITION_ARGS[@]}" \
            "${IMAGE}" bash "${path}"
        times+=("$(printf '%-18s %3d min %02d s%s' "${name%.sh}" $(( (SECONDS - started) / 60 )) $(( (SECONDS - started) % 60 )) "$([[ ${where} == shared ]] && echo '  (shared)')")")
    done
    echo
    echo "==> Time per stage:"
    printf '    %s\n' "${times[@]}"
    echo
    echo "==> Done. Artifacts in build/out/:"
    ls -lh build/out/
}
