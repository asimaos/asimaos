#!/usr/bin/env bash
# Runs on the build host (not in the builder): Fedora's shim, signed by Microsoft (D24), so Asima OS
# starts with Secure Boot on any PC that trusts Microsoft's UEFI CA. Pinned in shared.conf
# (ASIMAOS_SHIM): one Fedora build, and the SHA-256 of the two files that ship, so every build has
# the same shim until a newer one is chosen. The RPM comes from Fedora's build system (Koji), which
# keeps every build; dnf, when the host has it, is the second way. Needs curl, and rpm2cpio with
# cpio or bsdtar, on any Linux host.
# Result: build/shim/shimx64.efi and build/shim/mmx64.efi (MokManager), and build/shim/VERSION.
# Without them the build still works: systemd-boot then starts directly (signed with this build's
# key only).
# Run from the edition's folder (asimaos-main or asimaos-lts: build-edition.sh does): its build/shim.
set -euo pipefail
[[ -f builder/asimaos.conf ]] || { echo "fetch-shim.sh: run it from an edition's folder" >&2; exit 1; }
source "$(dirname "$(readlink -f "$0")")/shared.conf"
read -r SHIM_VR SHIM_SHA MM_SHA <<<"${ASIMAOS_SHIM}"
NVR="shim-x64-${SHIM_VR}"

pinned() {  # DIR: holds the pinned shimx64.efi and mmx64.efi
    [[ -f $1/shimx64.efi && -f $1/mmx64.efi ]] \
        && [[ $(sha256sum < "$1/shimx64.efi") == "${SHIM_SHA}  -" && $(sha256sum < "$1/mmx64.efi") == "${MM_SHA}  -" ]]
}
# Fetched before: nothing to do. Another shim (an older pin's) is replaced.
pinned build/shim && exit 0

if ! command -v curl >/dev/null || { ! command -v bsdtar >/dev/null && ! command -v rpm2cpio >/dev/null; }; then
    echo "note: no curl, or neither bsdtar nor rpm2cpio, on this host: building without shim" \
        "(Secure Boot needs this build's key in the firmware)"
    exit 0
fi
mkdir -p build
dl=$(mktemp -d "${PWD}/build/shim-download.XXXXXX")
trap 'rm -rf "${dl}"' EXIT
rpm="${dl}/${NVR}.x86_64.rpm"
url="https://kojipkgs.fedoraproject.org/packages/shim/${SHIM_VR%-*}/${SHIM_VR##*-}/x86_64/${NVR}.x86_64.rpm"
if ! curl -sfL --retry 3 --connect-timeout 20 -o "${rpm}" "${url}"; then
    command -v dnf >/dev/null || { echo "shim: ${NVR} could not be downloaded (${url})" >&2; exit 1; }
    dnf download -q --destdir "${dl}" "${NVR}" || { echo "shim: ${NVR} could not be downloaded" >&2; exit 1; }
fi

mkdir -p "${dl}/x"
dir="./usr/lib/efi/shim/${SHIM_VR}/EFI/fedora"
if command -v bsdtar >/dev/null; then
    # The version's whole folder: in the RPM, shimx64.efi is a hard link to its EFI/BOOT/BOOTX64.EFI.
    bsdtar -xf "${rpm}" -C "${dl}/x" "./usr/lib/efi/shim/${SHIM_VR}"
else
    (cd "${dl}/x" && rpm2cpio "${rpm}" | cpio -idm --quiet "${dir}/shimx64.efi" "${dir}/mmx64.efi")
fi
src="${dl}/x/${dir#./}"
pinned "${src}" || { echo "shim: ${NVR}'s files don't match the pinned SHA-256 (shared.conf)" >&2; exit 1; }
rm -rf build/shim && mkdir -p build/shim
cp "${src}/shimx64.efi" "${src}/mmx64.efi" build/shim/
echo "${NVR}" > build/shim/VERSION
echo "shim: ${NVR} (Microsoft-signed, from Fedora; the pinned files)"
