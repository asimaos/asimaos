#!/usr/bin/env bash
# Asima OS builder: one front door for both editions.
#   ./build.sh                       asks which edition (1. Cosmic LTS, 2. Main), then runs every stage
#   ./build.sh lts|1 [STAGE...]      Asima OS Cosmic LTS: every stage, or only the ones named (40 50 60)
#   ./build.sh main|2 [STAGE...]     Asima OS
#   ./build.sh EDITION --list        the stages, and where each comes from (the edition's own or shared)
# The editions are asimaos-builder/profiles/*.profile.toml; each edition's own build.sh does the work
# (asimaos-main/build.sh, asimaos-lts/build.sh), with the stages both share in asimaos-shared/builder.
# Every build's output is also kept in asimaos-builder/logs/. A long build should outlive the
# terminal: run it as a user unit, and only one Podman container at a time:
#   systemd-run --user --unit=asimaos-build --collect --working-directory="$PWD" ./build.sh lts
set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")"
source asimaos-builder/editions.sh

first=${1:-}
if [[ ${first} == -h || ${first} == --help ]]; then
    sed -n '2,12p' "$0" | sed 's/^# \{0,1\}//'
    exit 0
fi
if [[ ${first} == --product ]]; then     # the earlier form: --product main|lts
    shift
    first=${1:-}
fi
edition=$(choose_edition "${first}") || exit $?
if (($#)); then shift; fi
dir=$(edition_get "${edition}" directory)
name=$(edition_get "${edition}" display_name)

if [[ ${1:-} == --list ]]; then
    echo "${name} (${dir}): the stages"
    exec "./${dir}/build.sh" --list "${@:2}"
fi
mkdir -p asimaos-builder/logs
log="asimaos-builder/logs/$(edition_get "${edition}" product_id)-$(date +%Y%m%d-%H%M%S).log"
echo "==> ${name}: ${dir}/build.sh ${*:-(every stage)}; the output is kept in ${log}"
set +e
"./${dir}/build.sh" "$@" 2>&1 | tee -a "${log}"
rc=${PIPESTATUS[0]}
echo "==> ${name}: $( ((rc == 0)) && echo "built" || echo "FAILED (exit ${rc})" ); log: ${log}"
exit "${rc}"
