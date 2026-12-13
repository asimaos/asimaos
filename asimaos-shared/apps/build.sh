#!/usr/bin/env bash
# Build the Asima OS apps and services (asimaos/asimaos-shared) for one edition, inside a rootless
# container pinned to that edition's Arch snapshot (no sudo needed); everything made goes into the
# edition's build/ folder. ASIMAOS_EDITION=main (Asima OS, the default) or lts (Asima OS Cosmic
# LTS, D71: the services then carry its identity, ASIMAOS_PRODUCT=lts). The OS build's stage 15
# copies build/asimaos-dist into the image.
#   asimaos-shared/apps/build.sh               configure + build all apps into build/apps/
#   asimaos-shared/apps/build.sh screenshots   build, then render every app screen (light + dark) into apps/screenshots/
#   asimaos-shared/apps/build.sh e2e           build, then run the installer end to end in dry-run mode (needs an OS build)
#   asimaos-shared/apps/build.sh services-test build, then test the system services (unit + end-to-end on a private bus)
#   asimaos-shared/apps/build.sh qmllint       build, then check every QML file (warnings fail)
#   asimaos-shared/apps/build.sh lint          build, then the services' formatting and Clippy, for both editions
#   asimaos-shared/apps/build.sh dist          build, then stage the apps and services for the OS image (build/asimaos-dist)
set -euo pipefail
SHARED="$(dirname "$(dirname "$(readlink -f "$0")")")"     # asimaos/asimaos-shared
ASIMAOS="$(dirname "${SHARED}")"                            # asimaos/
EDITION="${ASIMAOS_EDITION:-main}"
[[ ${EDITION} == main || ${EDITION} == lts ]] || { echo "ASIMAOS_EDITION must be main or lts" >&2; exit 2; }
ROOT="${ASIMAOS}/asimaos-${EDITION}"                        # the edition built for: its snapshot and build/
cd "${ROOT}"
source ./builder/asimaos.conf
# The services' identity (asimaos-update: the product's name and id in update files), and the apps'
# version: the release name's number ("Stable 1.12", "Beta 1.12").
PRODUCT=""
[[ ${EDITION} == lts ]] && PRODUCT=lts
APPS_VERSION=$(grep -oE '[0-9]+(\.[0-9]+)*' <<<"${ASIMAOS_RELEASE}" | head -n1)
mkdir -p build      # a fresh checkout has none yet; the container writes its logs and objects there

mkdir -p build/apps-context
sed "s|@ARCHIVE_DATE@|${ASIMAOS_ARCHIVE_DATE}|g" "${SHARED}/builder/pacman.conf.in" > build/apps-context/pacman.conf
# A local builder/local.conf (not in git) may name faster mirrors in ASIMAOS_CACHE_SERVERS: pacman
# fetches package files there first (CacheServer), while the package lists stay the snapshot's and
# every file is still checked against the snapshot's checksums and signatures; what a mirror no
# longer has comes from the archive.
[[ -f builder/local.conf ]] && source builder/local.conf
# Each goes in right after the repository's heading, so the list is walked from its end: the
# first mirror named ends up first.
for m in $(printf '%s\n' ${ASIMAOS_CACHE_SERVERS:-} | tac); do
    sed -i "/^\[\(core\|extra\)\]\$/a CacheServer = ${m}/\$repo/os/\$arch" build/apps-context/pacman.conf
done
# ASIMAOS_SLOW_NETWORK=1 (local.conf): pacman waits out a download that stalls, instead of giving up
# after 10 seconds without data.
[[ ${ASIMAOS_SLOW_NETWORK:-} == 1 ]] && sed -i '/^\[options\]$/a DisableDownloadTimeout' build/apps-context/pacman.conf
HASH="$(cat "${SHARED}/apps/Containerfile" "${SHARED}/builder/pacman.conf.in" | sha256sum | cut -c1-8)"
IMAGE="localhost/asimaos-apps-builder:${ASIMAOS_ARCHIVE_DATE//\//-}-${HASH}"

if ! podman image exists "${IMAGE}"; then
    echo "==> Building apps builder image ${IMAGE}"
    cache=()
    [[ -d build/pkgcache ]] && cache=(-v "${PWD}/build/pkgcache:/hostcache:ro,z")
    podman build "${cache[@]}" -t "${IMAGE}" -f "${SHARED}/apps/Containerfile" build/apps-context/
fi

# Compile jobs: one per 1.5 GB of free memory, at most one per core, so a build never runs the
# machine out of memory (C++ with Qt and Rust take about 1 GB a job). ASIMAOS_JOBS=N overrides it.
free_kb=$(awk '/^MemAvailable:/ {print $2}' /proc/meminfo)
jobs=$(( free_kb / 1572864 )); (( jobs < 1 )) && jobs=1; (( jobs > $(nproc) )) && jobs=$(nproc)
jobs=${ASIMAOS_JOBS:-${jobs}}
podman run --rm -e CMAKE_BUILD_PARALLEL_LEVEL="${jobs}" -e CARGO_BUILD_JOBS="${jobs}" \
    -e ASIMAOS_EDITION="${EDITION}" -e ASIMAOS_PRODUCT="${PRODUCT}" -e ASIMAOS_APPS_VERSION="${APPS_VERSION}" \
    -v "${SHARED}:/asimaos/asimaos-shared:Z" -v "${ROOT}:/asimaos/edition:Z" \
    -v "${ASIMAOS}/asimaos-testbed:/asimaos/asimaos-testbed:Z" -w /asimaos/edition \
    "${IMAGE}" bash /asimaos/asimaos-shared/apps/scripts/in-container.sh "$@"
