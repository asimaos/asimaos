# shellcheck shell=bash
# Asima OS builder (host side): the stage runner build.sh sources. The stages are in
# builder/stages/, run in the order of their numbers. Each stage runs in its own container of the
# builder image, with the repository at /work.
#   run_stages              every stage
#   run_stages 40 50 60     only these, in this order
#   run_stages --list       the stages; runs nothing
# build.sh sets, before calling it:
#   IMAGE          the builder image
#   BUILDER_DIR    builder/ on the host
#   BUILD_ARGS     more podman arguments (the package cache, for example)

# PLAN[NN] = the stage file name
stage_plan() {
    declare -gA PLAN=()
    local f n
    for f in "${BUILDER_DIR}"/stages/[0-9][0-9]-*.sh; do
        [[ -f ${f} ]] || continue
        n=${f##*/}
        PLAN[${n:0:2}]="${n}"
    done
}

run_stages() {
    local list=0 n name started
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
            printf '  %-24s %s\n' "${PLAN[${n}]}" "builder/stages/${PLAN[${n}]}"
        done
        return 0
    fi
    for n in "${nums[@]}"; do
        name=${PLAN[${n}]}
        started=${SECONDS}
        # The update tests' later versions pass these through; unset, they stay unset.
        podman run --rm --privileged \
            -e ASIMAOS_VERSION_OVERRIDE -e ASIMAOS_NOTES_EXTRA -e ASIMAOS_TEST_BREAK \
            -v "${PWD}:/work:Z" \
            "${BUILD_ARGS[@]}" \
            "${IMAGE}" bash "/work/builder/stages/${name}"
        times+=("$(printf '%-18s %3d min %02d s' "${name%.sh}" $(( (SECONDS - started) / 60 )) $(( (SECONDS - started) % 60 )) )")
    done
    echo
    echo "==> Time per stage:"
    printf '    %s\n' "${times[@]}"
    echo
    echo "==> Done. Artifacts in build/out/:"
    ls -lh build/out/
}
