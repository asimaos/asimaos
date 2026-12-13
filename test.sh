#!/usr/bin/env bash
# Asima OS tester: one front door for both editions' tests.
#   ./test.sh                           asks which edition (1. Cosmic LTS, 2. Main), then which suite
#   ./test.sh lts|1 [SUITE [ARGS...]]   Asima OS Cosmic LTS
#   ./test.sh main|2 [SUITE [ARGS...]]  Asima OS
#   ./test.sh EDITION --list            that edition's suites
# Each edition has the suites its profile lists (asimaos-builder/profiles: tests); the ones Main has
# and Cosmic LTS not yet are parity work still to do. The VM suites need a finished OS build of that
# edition (./build.sh). Only one Podman container or virtual machine at a time; long runs as a user
# unit: systemd-run --user --unit=asimaos-test --collect --working-directory="$PWD" ./test.sh main vm
set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")"
source asimaos-builder/editions.sh

describe() {
    case $1 in
        services)      echo "each system service end to end, and each app against its service" ;;
        lint)          echo "the services' formatting and Clippy, both editions' identities" ;;
        qmllint)       echo "every QML file of the apps checked (warnings fail)" ;;
        screenshots)   echo "every app screen rendered, light and dark" ;;
        e2e)           echo "the installer end to end, in dry-run mode (needs an OS build)" ;;
        vm)            echo "the disk image in a VM: start, checks, restart" ;;
        vm-secureboot) echo "the disk image with Secure Boot enforced (shim, Microsoft's keys)" ;;
        vm-trust)      echo "a PC that trusts only Microsoft's 2023 certificate, with TPM unlock" ;;
        vm-reset)      echo "reset settings, then the factory reset" ;;
        vm-own-keys)   echo "the computer's own Secure Boot keys, written in Setup Mode" ;;
        vm-rescue)     echo "Asima Rescue unlocks the disk and reinstalls from an update file" ;;
        vm-repair)     echo "\"Repair this computer\" from the USB stick" ;;
        vm-iso)        echo "the ISO: live session, install (encrypted), then the installed system" ;;
        vm-iso-plain)  echo "the ISO, installed without encryption" ;;
        vm-updates)    echo "install, then update to V2 (good) and V3 (broken): ARGS V2 V3" ;;
        vm-menu-shot)  echo "a picture of the start menu" ;;
        vm-flathub)    echo "an app installs from Flathub; Distrobox makes a box (the VM needs the internet)" ;;
        *)             echo "" ;;
    esac
}

first=${1:-}
if [[ ${first} == -h || ${first} == --help ]]; then
    sed -n '2,10p' "$0" | sed 's/^# \{0,1\}//'
    exit 0
fi
edition=$(choose_edition "${first}") || exit $?
if (($#)); then shift; fi
name=$(edition_get "${edition}" display_name)
read -r -a suites <<<"$(edition_get "${edition}" tests)"

suite=${1:-}
if [[ ${suite} == --list || ( -z ${suite} && ! -t 0 ) ]]; then
    echo "${name}: the test suites"
    for s in "${suites[@]}"; do printf '  %-14s %s\n' "${s}" "$(describe "${s}")"; done
    exit 0
fi
if [[ -z ${suite} ]]; then
    echo "Which tests for ${name}?" >&2
    for i in "${!suites[@]}"; do printf '  %2d. %-14s %s\n' $((i + 1)) "${suites[i]}" "$(describe "${suites[i]}")" >&2; done
    echo "   0. Exit" >&2
    read -r -p "Choice: " pick
    [[ ${pick} =~ ^[0-9]+$ && ${pick} -ge 1 && ${pick} -le ${#suites[@]} ]] || { echo "Nothing was chosen." >&2; exit 1; }
    suite=${suites[pick - 1]}
    set -- "${suite}"
fi
if [[ " ${suites[*]} " != *" ${suite} "* ]]; then
    echo "${name} has no suite \"${suite}\" (it has: ${suites[*]})" >&2
    exit 2
fi
shift

# The apps and services are built by the apps tool for the edition's image (asimaos-shared/apps/build.sh,
# ASIMAOS_EDITION: the services carry its identity); the same suites test both editions (D71).
apps_tool() { ASIMAOS_EDITION="${edition}" asimaos-shared/apps/build.sh "$@"; }
# The VM tests: one script for both editions (ASIMAOS_EDITION picks the edition's build).
boot_test() { (cd asimaos-testbed/main && ASIMAOS_EDITION="${edition}" python3 boot-test.py "$@"); }

echo "==> ${name}: ${suite} $*"
case ${suite} in
    services)      apps_tool services-test ;;
    lint|qmllint|screenshots|e2e)
        apps_tool "${suite}" "$@" ;;
    vm)            boot_test "$@" ;;
    vm-iso-plain)  boot_test --iso --plain "$@" ;;
    vm-updates)    boot_test --iso --update "$@" ;;
    vm-*)          boot_test "--${suite#vm-}" "$@" ;;
esac
