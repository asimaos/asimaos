#!/usr/bin/env bash
# Asima OS (KDE) builder: every stage, or only the ones named.
#   ./build.sh              every stage
#   ./build.sh 40 50 60     only these stages, in order
#   ./build.sh --list       the stages
# Each build's log is kept in build/logs/ (not in git). A long build should outlive the terminal: run
# it as a user unit, and only one Podman container at a time:
#   systemd-run --user --unit=asimaos-build --collect --working-directory="$PWD" ./build.sh
set -euo pipefail
SELF="$(readlink -f "$0")"
cd "$(dirname "${SELF}")"
if [[ ${1:-} == -h || ${1:-} == --help ]]; then
    sed -n '2,8p' "${SELF}" | sed 's/^# \{0,1\}//'
    exit 0
fi
if [[ ${1:-} == --list ]]; then
    exec ./builder/build.sh --list
fi
name=$(sed -n 's/^ASIMAOS_NAME="\([^"]*\)".*/\1/p' builder/asimaos.conf | head -n 1)
id=$(sed -n 's/^ASIMAOS_ID="\([^"]*\)".*/\1/p' builder/asimaos.conf | head -n 1)
mkdir -p build/logs
log="build/logs/${id}-$(date +%Y%m%d-%H%M%S).log"
echo "==> ${name}: ${*:-(every stage)}; the output is kept in ${log}"
set +e
./builder/build.sh "$@" 2>&1 | tee -a "${log}"
rc=${PIPESTATUS[0]}
echo "==> ${name}: $( ((rc == 0)) && echo "built" || echo "FAILED (exit ${rc})" ); log: ${log}"
exit "${rc}"
