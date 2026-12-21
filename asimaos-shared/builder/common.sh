# shellcheck shell=bash
# Asima OS build settings, inside the Asima Builder container (Arch), for the edition being built:
# its folder is /work (asimaos-main or asimaos-lts), asimaos-shared is /shared (read-only). Every
# stage starts by reading this: the edition's settings (builder/asimaos.conf), what both editions
# share (shared.conf: the packages, the pinned sources), the helpers (lib.sh, which says what each
# edition sets), and the edition's desktop part (builder/desktop.sh: KDE Plasma or COSMIC, D71).
set -euo pipefail

WORK=/work
SHARED=/shared
source "${WORK}/builder/asimaos.conf"
source "${SHARED}/builder/shared.conf"
# The image's packages: what both editions have, this edition's kernel and its desktop.
ASIMAOS_PACKAGES=("${ASIMAOS_BASE_PACKAGES[@]}" "${ASIMAOS_KERNEL_PACKAGES[@]}" "${ASIMAOS_DESKTOP_PACKAGES[@]}")

BUILD="${WORK}/build"
ROOT="${BUILD}/rootfs"        # assembled OS tree
STAGE="${BUILD}/staging"      # partition contents (esp/, pool/)
ENGINE="${BUILD}/services/release/asimaos-engine"   # asimaos-install, asimaos-repair and Rescue's engine
AOSUPD="${BUILD}/asimaos-dist/usr/bin/aosupd"      # the update tool (asimaos-shared/apps/build.sh dist)
OUT="${BUILD}/out"            # release artifacts
PACMAN_CONF="${BUILD}/pacman.conf"
KEYS="${BUILD}/keys"          # this edition's own keys (D25), never in the repository
SB_KEY="${KEYS}/secureboot.key"
SB_CERT="${KEYS}/secureboot.crt"
SHIM="${BUILD}/shim"          # Fedora's Microsoft-signed shim (asimaos-shared/builder/fetch-shim.sh), if present
V="${ASIMAOS_VERSION}"
STEP_COLOUR="${ASIMAOS_STEP_COLOUR:-1;31}"

# The shim (stage 50): Fedora's Microsoft-signed one (D24), when fetch-shim.sh got it.
product_shim() {
    [[ -f ${SHIM}/shimx64.efi && -f ${SHIM}/mmx64.efi ]] || return 1
    cp "${SHIM}/shimx64.efi" "${SHIM}/mmx64.efi" "$1/" || die "the shim could not be copied"
    echo "  with shim: $(cat "${SHIM}/VERSION" 2>/dev/null || echo unknown version)"
}

source "${SHARED}/builder/lib.sh"
source "${WORK}/builder/desktop.sh"
