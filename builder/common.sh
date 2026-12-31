# shellcheck shell=bash
# Asima OS build settings inside the builder container (Arch): the repository is /work and the
# builder files are /work/builder. Every stage starts by reading this: the product's settings
# (builder/asimaos.conf), the shared package list and pinned sources (builder/shared.conf), the
# helpers (builder/lib.sh) and the desktop part (builder/desktop.sh).
set -euo pipefail

WORK=/work
BUILDER="${WORK}/builder"
source "${WORK}/builder/asimaos.conf"
source "${BUILDER}/shared.conf"
# The image's packages: the base set, this product's kernel and its desktop.
ASIMAOS_PACKAGES=("${ASIMAOS_BASE_PACKAGES[@]}" "${ASIMAOS_KERNEL_PACKAGES[@]}" "${ASIMAOS_DESKTOP_PACKAGES[@]}")

BUILD="${WORK}/build"
ROOT="${BUILD}/rootfs"        # assembled OS tree
STAGE="${BUILD}/staging"      # partition contents (esp/, pool/)
ENGINE="${BUILD}/services/release/asimaos-engine"   # asimaos-install, asimaos-repair and Rescue's engine
AOSUPD="${BUILD}/asimaos-dist/usr/bin/aosupd"      # the update tool (builder/apps-build.sh dist)
OUT="${BUILD}/out"            # release artifacts
PACMAN_CONF="${BUILD}/pacman.conf"
KEYS="${BUILD}/keys"          # this product's keys (D25), never in the repository
SB_KEY="${KEYS}/secureboot.key"
SB_CERT="${KEYS}/secureboot.crt"
SHIM="${BUILD}/shim"          # Fedora's Microsoft-signed shim (builder/fetch-shim.sh), if present
# V is the version used for boot entries, slots, update manifest and output files; DV is the
# public version (the same three-part YYYY.MM.N from 2027.01.03 on).
DV="${ASIMAOS_VERSION}"
V="${DV}"
STEP_COLOUR="${ASIMAOS_STEP_COLOUR:-1;31}"

# The shim (stage 50): Fedora's Microsoft-signed one (D24), when fetch-shim.sh got it.
product_shim() {
    [[ -f ${SHIM}/shimx64.efi && -f ${SHIM}/mmx64.efi ]] || return 1
    cp "${SHIM}/shimx64.efi" "${SHIM}/mmx64.efi" "$1/" || die "the shim could not be copied"
    echo "  with shim: $(cat "${SHIM}/VERSION" 2>/dev/null || echo unknown version)"
}

source "${BUILDER}/lib.sh"
source "${WORK}/builder/desktop.sh"
