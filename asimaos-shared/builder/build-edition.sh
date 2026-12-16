#!/usr/bin/env bash
# Asima Builder (host side), for either edition (D71: one Arch base and one builder): run from the
# edition's folder (asimaos-main or asimaos-lts), whose build.sh starts it. Every build stage runs
# inside a rootless Arch container pinned to the edition's archive snapshot: the shared stages
# (asimaos-shared/builder/stages), or an edition's own with the same number (its builder/stages).
#   ./build.sh            run all stages
#   ./build.sh 40 50 60   run only the given stages
#   ./build.sh --list     the stages, and where each comes from
# asimaos/build.sh is the front door for both editions (1. Cosmic LTS, 2. Main).
set -euo pipefail
[[ -f builder/asimaos.conf && -f builder/desktop.sh ]] || { echo "build-edition.sh: run it from an edition's folder" >&2; exit 1; }
source ./builder/asimaos.conf
# The code both editions share (services, apps, engines, system and builder files): the stages
# see it read-only at /shared.
SHARED_DIR="$(cd "$(dirname "$(readlink -f "$0")")/.." && pwd)"
source "${SHARED_DIR}/builder/run-stages.sh"
if [[ ${1:-} == --list ]]; then run_stages "$@"; exit 0; fi

# The builder image: the same for both editions on the same snapshot.
BUILDER_HASH="$(cat "${SHARED_DIR}/builder/Containerfile" "${SHARED_DIR}/builder/pacman.conf.in" | sha256sum | cut -c1-8)"
IMAGE="localhost/asimaos-builder:${ASIMAOS_ARCHIVE_DATE//\//-}-${BUILDER_HASH}"

mkdir -p build/pkgcache build/builder-context
# The signing keys normally live in this edition's ignored build/keys folder. When they are kept
# outside the workspace, ASIMAOS_KEYS_DIR names Main's folder and ASIMAOS_KEYS_LTS_DIR names Cosmic
# LTS's. The selected folder is copied into the build folder before the stages run, so a build
# cannot silently make a new release identity. A different key already in build/keys stops the
# build instead of replacing it.
case ${ASIMAOS_ID:-} in
    asimaos) KEY_STORE=${ASIMAOS_KEYS_DIR:-} ;;
    asimaos-lts) KEY_STORE=${ASIMAOS_KEYS_LTS_DIR:-} ;;
    *) echo "build-edition.sh: unknown product id: ${ASIMAOS_ID:-missing}" >&2; exit 1 ;;
esac
if [[ -n ${KEY_STORE} ]]; then
    [[ ${KEY_STORE} == /* ]] || { echo "build-edition.sh: the external key store must be absolute" >&2; exit 1; }
    [[ -d ${KEY_STORE} ]] || { echo "build-edition.sh: the external key store is not a directory: ${KEY_STORE}" >&2; exit 1; }
    [[ -f ${KEY_STORE}/release.key ]] || { echo "build-edition.sh: no release key in ${KEY_STORE}" >&2; exit 1; }
    if [[ -d build/keys ]]; then
        mapfile -t source_key_names < <(find "${KEY_STORE}" -maxdepth 1 -type f -printf '%f\n' | LC_ALL=C sort)
        mapfile -t build_key_names < <(find build/keys -maxdepth 1 -type f -printf '%f\n' | LC_ALL=C sort)
        [[ "${source_key_names[*]}" == "${build_key_names[*]}" ]] \
            || { echo "build-edition.sh: build/keys and the external key store have different files" >&2; exit 1; }
        for key_name in "${source_key_names[@]}"; do
            cmp -s "${KEY_STORE}/${key_name}" "build/keys/${key_name}" \
                || { echo "build-edition.sh: build/keys/${key_name} differs from the external key store" >&2; exit 1; }
        done
    else
        mkdir -m 700 build/keys
        cp -p "${KEY_STORE}"/* build/keys/
    fi
    chmod 700 build/keys
    find build/keys -maxdepth 1 -type f -name '*.key' -exec chmod 600 {} +
fi
sed "s|@ARCHIVE_DATE@|${ASIMAOS_ARCHIVE_DATE}|g" "${SHARED_DIR}/builder/pacman.conf.in" > build/pacman.conf
# A local builder/local.conf (not in git) may name faster mirrors in ASIMAOS_CACHE_SERVERS: pacman
# fetches package files there first (CacheServer), while the package lists stay the snapshot's and
# every file is still checked against the snapshot's checksums and signatures; what a mirror no
# longer has comes from the archive.
[[ -f builder/local.conf ]] && source builder/local.conf
# Each goes in right after the repository's heading, so the list is walked from its end: the
# first mirror named ends up first.
for m in $(printf '%s\n' ${ASIMAOS_CACHE_SERVERS:-} | tac); do
    sed -i "/^\[\(core\|extra\)\]\$/a CacheServer = ${m}/\$repo/os/\$arch" build/pacman.conf
done
# ASIMAOS_SLOW_NETWORK=1 (local.conf): pacman waits out a download that stalls, instead of giving up
# after 10 seconds without data.
[[ ${ASIMAOS_SLOW_NETWORK:-} == 1 ]] && sed -i '/^\[options\]$/a DisableDownloadTimeout' build/pacman.conf
# ASIMAOS_PARALLEL_DOWNLOADS=N (local.conf): more downloads at once. Arch's archive limits each
# connection (about 20 KB/s on 11 December 2026), not the whole line, so more of them help.
[[ ${ASIMAOS_PARALLEL_DOWNLOADS:-} =~ ^[0-9]+$ ]] \
    && sed -i "s/^ParallelDownloads = .*/ParallelDownloads = ${ASIMAOS_PARALLEL_DOWNLOADS}/" build/pacman.conf

if ! podman image exists "${IMAGE}"; then
    echo "==> Building builder image ${IMAGE}"
    # Its context holds only the pacman.conf it copies in (the build folder is far too big).
    cp build/pacman.conf build/builder-context/pacman.conf
    podman build -v "${PWD}/build/pkgcache:/var/cache/pacman/pkg:Z" -t "${IMAGE}" \
        -f "${SHARED_DIR}/builder/Containerfile" build/builder-context/
fi

# ASIMAOS_OFFLINE=1: when the Arch archive can't be reached, build from the packages an earlier
# build of the same snapshot downloaded (build/pkgcache, each with its signature): a local
# repository is made from them and used instead of the archive. pacman still checks every
# package's signature against Arch's keys; a package the cache lacks stops the build.
if [[ ${ASIMAOS_OFFLINE:-} == 1 ]]; then
    echo "==> Offline: a local repository from build/pkgcache (snapshot ${ASIMAOS_ARCHIVE_DATE})"
    rm -rf build/offline-repo && mkdir -p build/offline-repo
    podman run --rm -v "${PWD}:/work:Z" -w /work/build/offline-repo "${IMAGE}" bash -c \
        'ln -s ../pkgcache/*.pkg.tar.zst ../pkgcache/*.pkg.tar.zst.sig . && repo-add -q offline.db.tar.zst *.pkg.tar.zst'
    sed -i -e '/^\[core\]$/,$d' build/pacman.conf
    printf '[offline]\nServer = file:///work/build/offline-repo\n' >> build/pacman.conf
fi

# Fedora's Microsoft-signed shim for Secure Boot, the pinned one (host side: curl).
"${SHARED_DIR}/builder/fetch-shim.sh"

EDITION_ARGS=(-v "${PWD}/build/pkgcache:/var/cache/pacman/pkg:Z")
run_stages "$@"
