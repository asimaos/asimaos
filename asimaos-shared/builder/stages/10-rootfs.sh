#!/usr/bin/env bash
# Stage 10: install the pinned Arch package set into a fresh tree and apply Asima OS overlay files.
source /shared/builder/common.sh

step "Installing packages from Arch archive ${ASIMAOS_ARCHIVE_DATE}"
rm -rf "${ROOT}"
mkdir -p "${ROOT}/var/lib/pacman" "${ROOT}/var/log" "${ROOT}/etc"
# The builder image was made from this same snapshot, so its package lists are the snapshot's. With
# their dates kept, pacman only asks the archive whether they changed (a snapshot never does)
# instead of downloading them again: extra's is 9 MB, and the archive limits each connection.
if grep -q "/repos/${ASIMAOS_ARCHIVE_DATE}/" /etc/pacman.conf 2>/dev/null; then
    mkdir -p "${ROOT}/var/lib/pacman/sync"
    cp -p /var/lib/pacman/sync/*.db "${ROOT}/var/lib/pacman/sync/" 2>/dev/null || true
fi
# What stage 16 builds itself, signed, so no package brings it: cdemu-daemon's vhba module. Left to
# pacman, --noconfirm took the first provider, linux-zen: a second kernel in the image.
PROVIDED=(--assume-installed VHBA-MODULE)
# Download first, with retries: the archive server sometimes stalls on one file, and what was
# already downloaded stays in the shared cache (build/pkgcache), so each try only fetches the rest.
for try in 1 2 3 4 5; do
    if with_root_mounts pacman --root "${ROOT}" --config "${PACMAN_CONF}" \
        --cachedir /var/cache/pacman/pkg -Syw --noconfirm "${PROVIDED[@]}" "${ASIMAOS_PACKAGES[@]}" 2>&1 | tee "${BUILD}/download.log"; then
        break
    fi
    [[ ${try} -lt 5 ]] || die "packages could not be downloaded after 5 tries"
    # A faster mirror may still have a package of the snapshot but no longer its signature, and
    # pacman doesn't ask the archive for it then: the archive's copy goes into the cache (pacman
    # still checks it against Arch's keys).
    { grep -o "failed retrieving file '[^']*\.sig'" "${BUILD}/download.log" || true; } | cut -d"'" -f2 | sort -u | while read -r sig; do
        for repo in core extra; do
            curl -sfL --retry 3 --max-time 120 -o "/var/cache/pacman/pkg/${sig}" \
                "https://archive.archlinux.org/repos/${ASIMAOS_ARCHIVE_DATE}/${repo}/os/x86_64/${sig}" \
                && { echo "  ${sig}: from the archive"; break; }
            rm -f "/var/cache/pacman/pkg/${sig}"
        done
    done
    echo "download try ${try} failed; trying again in 20 s"
    sleep 20
done
with_root_mounts pacman --root "${ROOT}" --config "${PACMAN_CONF}" \
    --cachedir /var/cache/pacman/pkg -S --noconfirm "${PROVIDED[@]}" "${ASIMAOS_PACKAGES[@]}"
[[ $(ls "${ROOT}/usr/lib/modules" | wc -l) -eq 1 ]] || die "more than one kernel in the image: $(ls "${ROOT}/usr/lib/modules")"
[[ -n "$(kver)" ]] || die "package install failed: no kernel in ${ROOT}/usr/lib/modules"
step "Checking the kernel has what Asima OS is built on"
python3 "${SHARED}/builder/check-kernel" "${ROOT}/usr/lib/modules/$(kver)/vmlinuz" || die "the kernel lacks options Asima OS needs"

step "Applying Asima OS overlay files"
# The system files both editions share (every one of them), then this edition's own (its desktop:
# KDE Plasma or COSMIC).
cp -a "${SHARED}/system/rootfs/." "${ROOT}/"
cp -a "${WORK}/builder/rootfs/." "${ROOT}/"
# git keeps no folder modes and a checkout follows its umask (775 and 664 with 002): nothing the
# overlays bring may be writable by a group or others, whatever the checkout gave them.
for overlay in "${SHARED}/system/rootfs" "${WORK}/builder/rootfs"; do
    (cd "${overlay}" && find . -mindepth 1 ! -type l -printf '%P\0') \
        | (cd "${ROOT}" && xargs -0 -r chmod go-w --)
done

# Kernel package hooks may have generated host-specific initramfs files; we build our own.
rm -f "${ROOT}"/boot/initramfs-* "${ROOT}"/boot/vmlinuz-*
