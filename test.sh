#!/usr/bin/env bash
# Asima OS (KDE) tester: the test suites.
#   ./test.sh [SUITE [ARGS...]]   run a suite
#   ./test.sh --list              the suites
# Each suite builds what it needs (builder/apps-build.sh); the VM suites boot the finished OS image
# or ISO (testbed/boot-test.py) and need a build first (./build.sh). Only one Podman container or
# virtual machine at a time; run long tests as a user unit:
#   systemd-run --user --unit=asimaos-test --collect --working-directory="$PWD" ./test.sh vm
set -euo pipefail
SELF="$(readlink -f "$0")"
cd "$(dirname "${SELF}")"

describe() {
    case $1 in
        services)      echo "each system service end to end, and each app against its service" ;;
        lint)          echo "the services' formatting and Clippy" ;;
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
suites=(services lint qmllint screenshots e2e vm vm-secureboot vm-trust vm-reset vm-own-keys vm-rescue vm-repair vm-iso vm-iso-plain vm-updates vm-menu-shot vm-flathub)
suite=${1:-}
if [[ ${suite} == -h || ${suite} == --help || ${suite} == --list || -z ${suite} ]]; then
    echo "Asima OS (KDE): the test suites"
    for s in "${suites[@]}"; do printf '  %-14s %s\n' "${s}" "$(describe "${s}")"; done
    exit 0
fi
if [[ " ${suites[*]} " != *" ${suite} "* ]]; then
    echo "Asima OS (KDE) has no suite \"${suite}\" (it has: ${suites[*]})" >&2
    exit 2
fi
shift
echo "==> Asima OS (KDE): ${suite} $*"
case ${suite} in
    services)      ./builder/apps-build.sh services-test ;;
    lint|qmllint|screenshots|e2e)  ./builder/apps-build.sh "${suite}" "$@" ;;
    vm)            (cd testbed && python3 boot-test.py "$@") ;;
    vm-iso-plain)  (cd testbed && python3 boot-test.py --iso --plain "$@") ;;
    vm-updates)    (cd testbed && python3 boot-test.py --iso --update "$@") ;;
    vm-*)          (cd testbed && python3 boot-test.py "--${suite#vm-}" "$@") ;;
esac
