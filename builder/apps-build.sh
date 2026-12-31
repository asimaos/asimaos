#!/usr/bin/env bash
# Build Asima OS (KDE)'s apps and services inside a rootless container pinned to the product's Arch
# snapshot (no sudo needed); everything made goes into build/. The OS build's stage 15 copies
# build/asimaos-dist into the image.
#   ./builder/apps-build.sh [MODE [ARG...]]
#   MODE (default: build)
#     screenshots [APP]   build, then render every screen (light + dark) into apps/screenshots/
#     e2e                 build, then run the installer end to end in dry-run mode (needs an OS build)
#     services-test       build, then test the system services (unit + end-to-end on a private bus)
#     qmllint             build, then check every QML file (warnings fail)
#     lint                build, then the services' formatting and Clippy
#     dist                build, then stage the apps and services for the OS image (build/asimaos-dist)
#     translations        collect new strings into apps/i18n/*.ts
set -euo pipefail
SELF="$(readlink -f "$0")"
BUILDER="$(dirname "${SELF}")"
ROOT="$(dirname "${BUILDER}")"
cd "${ROOT}"
case ${1:-} in
    -h|--help) sed -n '2,15p' "${SELF}" | sed 's/^# \{0,1\}//'; exit 0 ;;
esac
source ./builder/asimaos.conf
APPS_VERSION="${ASIMAOS_VERSION}"   # the public three-part version (ASIMAOS_VERSION, not the boot compat)
mkdir -p build      # a fresh checkout has none yet; the container writes its logs and objects there

mkdir -p build/apps-context
sed "s|@ARCHIVE_DATE@|${ASIMAOS_ARCHIVE_DATE}|g" "${BUILDER}/pacman.conf.in" > build/apps-context/pacman.conf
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
HASH="$(cat "${BUILDER}/Containerfile.apps" "${BUILDER}/pacman.conf.in" | sha256sum | cut -c1-8)"
IMAGE="localhost/asimaos-apps-builder:${ASIMAOS_ARCHIVE_DATE//\//-}-${HASH}"

if ! podman image exists "${IMAGE}"; then
    echo "==> Building apps builder image ${IMAGE}"
    cache=()
    [[ -d build/pkgcache ]] && cache=(-v "${PWD}/build/pkgcache:/hostcache:ro,z")
    podman build "${cache[@]}" -t "${IMAGE}" -f "${BUILDER}/Containerfile.apps" build/apps-context/
fi

# Compile jobs: one per 1.5 GB of free memory, at most one per core, so a build never runs the
# machine out of memory (C++ with Qt and Rust take about 1 GB a job). ASIMAOS_JOBS=N overrides it.
free_kb=$(awk '/^MemAvailable:/ {print $2}' /proc/meminfo)
jobs=$(( free_kb / 1572864 )); (( jobs < 1 )) && jobs=1; (( jobs > $(nproc) )) && jobs=$(nproc)
jobs=${ASIMAOS_JOBS:-${jobs}}
podman run --rm -e CMAKE_BUILD_PARALLEL_LEVEL="${jobs}" -e CARGO_BUILD_JOBS="${jobs}" \
    -e ASIMAOS_APPS_VERSION="${APPS_VERSION}" \
    -e ASIMAOS_PRODUCT_NAME="${ASIMAOS_NAME}" -e ASIMAOS_DESKTOP="${ASIMAOS_DESKTOP:-kde}" \
    -v "${ROOT}:/asimaos/edition:Z" \
    -v "${BUILDER}:/builder:ro,z" -w /asimaos/edition \
    "${IMAGE}" bash /builder/apps-in-container.sh "$@"
