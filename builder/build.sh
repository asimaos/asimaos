#!/usr/bin/env bash
# Asima OS (KDE) builder (host side): run from the repository root through ./build.sh, or directly. Every
# build stage runs inside a rootless Arch container pinned to the product's archive snapshot: the
# stages in builder/stages/, in the order of their numbers.
#   ./build.sh                     run all stages
#   ./build.sh 40 50 60            run only the given stages
#   ./build.sh --list              the stages
set -euo pipefail
ROOT="$(cd "$(dirname "$(readlink -f "$0")")/.." && pwd)"
cd "${ROOT}"
[[ -f builder/asimaos.conf && -f builder/desktop.sh ]] || { echo "build.sh: run it from the repository root" >&2; exit 1; }
source ./builder/asimaos.conf
# The repository (apps, services, engines, system, builder, build/) is /work in the stages container;
# the stages and helpers are builder/ there.
BUILDER_DIR="${ROOT}/builder"
source "${BUILDER_DIR}/run-stages.sh"
if [[ ${1:-} == --list ]]; then run_stages "$@"; exit 0; fi

# The builder image, pinned by the Containerfile and the snapshot's pacman configuration.
BUILDER_HASH="$(cat "${BUILDER_DIR}/Containerfile" "${BUILDER_DIR}/pacman.conf.in" | sha256sum | cut -c1-8)"
IMAGE="localhost/asimaos-builder:${ASIMAOS_ARCHIVE_DATE//\//-}-${BUILDER_HASH}"

mkdir -p build/pkgcache build/builder-context
# A local builder/local.conf (not in git) may name faster mirrors, pacman options and this PC's
# key-store paths: pacman fetches package files from ASIMAOS_CACHE_SERVERS first (CacheServer),
# while the package lists stay the snapshot's and every file is still checked against the
# snapshot's checksums and signatures; what a mirror no longer has comes from the archive.
[[ -f builder/local.conf ]] && source builder/local.conf
# The signing keys normally live in ignored local stores set by that config or the environment:
#   ASIMAOS_KEYS_COMMON_DIR  common store: Secure Boot, TPM, feed (shared by the two OS products)
#   ASIMAOS_KEYS_DIR         this product's release key store (release.key/.pub, optional key chain)
# Common keys are merged with the release keys and copied into build/keys before the stages run,
# so a build cannot silently make a new release identity. If no store is set, the build uses/builds
# build/keys directly. A different key already in build/keys stops the build.
COMMON_KEY_STORE=${ASIMAOS_KEYS_COMMON_DIR:-${ASIMAOS_KEYS_DIR:-}}
RELEASE_KEY_STORE=${ASIMAOS_KEYS_DIR:-}
if [[ -n ${COMMON_KEY_STORE} || -n ${RELEASE_KEY_STORE} ]]; then
    for key_store in "${COMMON_KEY_STORE}" "${RELEASE_KEY_STORE}"; do
        [[ ${key_store} == /* ]] || { echo "build.sh: the key store path must be absolute" >&2; exit 1; }
        [[ -d ${key_store} ]] || { echo "build.sh: the key store is not a directory: ${key_store}" >&2; exit 1; }
    done
    [[ -n ${COMMON_KEY_STORE} ]] || { echo "build.sh: ASIMAOS_KEYS_COMMON_DIR must name the common key store" >&2; exit 1; }
    [[ -n ${RELEASE_KEY_STORE} ]] || { echo "build.sh: the KDE product needs its release key store (ASIMAOS_KEYS_DIR)" >&2; exit 1; }
    [[ -f ${COMMON_KEY_STORE}/secureboot.key ]] || { echo "build.sh: no Secure Boot key in ${COMMON_KEY_STORE}" >&2; exit 1; }
    [[ -f ${RELEASE_KEY_STORE}/release.key ]] || { echo "build.sh: no release key in ${RELEASE_KEY_STORE}" >&2; exit 1; }

    declare -A WANT=()
    while IFS= read -r key_name; do
        [[ -n ${key_name} ]] || continue
        WANT["${key_name}"]="${COMMON_KEY_STORE}/${key_name}"
    done < <(find "${COMMON_KEY_STORE}" -maxdepth 1 -type f -printf '%f\n' | LC_ALL=C sort)
    for key_name in release.key release.pub release-next.pub chain.list; do
        unset "WANT[${key_name}]" 2>/dev/null || true
        [[ -f ${RELEASE_KEY_STORE}/${key_name} ]] && WANT["${key_name}"]="${RELEASE_KEY_STORE}/${key_name}"
    done
    while IFS= read -r key_name; do
        [[ -n ${key_name} ]] || continue
        case ${key_name} in
            release.key|release.pub|release-next.pub|chain.list) ;;
            *) WANT["${key_name}"]="${RELEASE_KEY_STORE}/${key_name}" ;;
        esac
    done < <(find "${RELEASE_KEY_STORE}" -maxdepth 1 -type f -printf '%f\n' | LC_ALL=C sort)
    mapfile -t wanted_names < <(printf '%s\n' "${!WANT[@]}" | LC_ALL=C sort)
    if [[ -d build/keys ]]; then
        mapfile -t build_key_names < <(find build/keys -maxdepth 1 -type f -printf '%f\n' | LC_ALL=C sort)
        [[ "${wanted_names[*]}" == "${build_key_names[*]}" ]] \
            || { echo "build.sh: build/keys and the selected key stores have different files" >&2; exit 1; }
        for key_name in "${wanted_names[@]}"; do
            cmp -s "${WANT[${key_name}]}" "build/keys/${key_name}" \
                || { echo "build.sh: build/keys/${key_name} differs from the selected key store" >&2; exit 1; }
        done
    else
        rm -rf build/keys
        mkdir -m 700 build/keys
        for key_name in "${wanted_names[@]}"; do
            cp -p "${WANT[${key_name}]}" "build/keys/${key_name}"
        done
    fi
    chmod 700 build/keys
    find build/keys -maxdepth 1 -type f -name '*.key' -exec chmod 600 {} +
fi
sed "s|@ARCHIVE_DATE@|${ASIMAOS_ARCHIVE_DATE}|g" "${BUILDER_DIR}/pacman.conf.in" > build/pacman.conf
# A local builder/local.conf is sourced above (not in git): it names faster mirrors, pacman options
# and this PC's key-store paths.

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
        -f "${BUILDER_DIR}/Containerfile" build/builder-context/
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
"${BUILDER_DIR}/fetch-shim.sh"

BUILD_ARGS=(-v "${PWD}/build/pkgcache:/var/cache/pacman/pkg:Z")
run_stages "$@"
