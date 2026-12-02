#!/usr/bin/env bash
# Stage 12: programs Arch doesn't ship, built from a pinned AUR revision whose PKGBUILD pins its
# source by checksum (D28), once per revision; the packages are kept in build/aur/ so later builds
# only install them:
#   snapd    Snap support; Canonical's own documentation installs it on Arch from the AUR, where a
#            snapd developer maintains it
#   brlaser  Brother laser printers that driverless printing doesn't cover (Stable 1.12)
#   splix    Samsung and Xerox laser printers (SPL), from OpenPrinting (Stable 1.12)
source /work/builder/stages/common.sh

# Build tools only live in this throw-away container, never in the image.
id builder >/dev/null 2>&1 || useradd -m builder

aur() {  # NAME "REVISION …" BUILD-DEPENDENCIES…: the package file in build/aur/
    local name=$1 rev=${2%% *} cache src
    shift 2
    cache="${BUILD}/aur/${name}-${rev}"
    # The build's output goes to the log (stderr); only the package's path is printed.
    if ! ls "${cache}/${name}"-*.pkg.tar.zst >/dev/null 2>&1; then
        {
        step "Building ${name} from AUR revision ${rev}"
        pacman -S --needed --noconfirm --cachedir /var/cache/pacman/pkg base-devel git "$@" >/dev/null
        src=/home/builder/${name}
        rm -rf "${src}"
        runuser -u builder -- git clone -q "https://aur.archlinux.org/${name}.git" "${src}"
        runuser -u builder -- git -C "${src}" checkout -q "${rev}"
        [[ $(runuser -u builder -- git -C "${src}" rev-parse HEAD) == "${rev}" ]] || die "AUR ${name} is not at revision ${rev}"
        (cd "${src}" && runuser -u builder -- env GOFLAGS=-modcacherw makepkg --noconfirm --nodeps)
        mkdir -p "${cache}"
        cp "${src}/${name}"-*.pkg.tar.zst "${cache}/"
        runuser -u builder -- git -C "${src}" log -1 --format="%H %ad %s" --date=short > "${cache}/REVISION"
        } >&2
    fi
    ls "${cache}/${name}"-*.pkg.tar.zst 2>/dev/null | head -n1
}

SNAPD=$(aur snapd "${ASIMAOS_SNAPD_AUR}" go go-tools libseccomp libcap systemd xfsprogs python-docutils apparmor \
    autoconf-archive m4 squashfs-tools)
BRLASER=$(aur brlaser "${ASIMAOS_BRLASER_AUR}" cmake cups ghostscript)
SPLIX=$(aur splix "${ASIMAOS_SPLIX_AUR}" krb5 libcups cups jbigkit ghostscript)
for p in "${SNAPD}" "${BRLASER}" "${SPLIX}"; do
    [[ -f ${p} ]] || die "a package from the AUR was not built (${p:-none})"
done

step "Installing $(basename "${SNAPD}"), $(basename "${BRLASER}"), $(basename "${SPLIX}")"
with_root_mounts pacman --root "${ROOT}" --config "${PACMAN_CONF}" \
    --cachedir /var/cache/pacman/pkg -U --noconfirm "${SNAPD}" "${BRLASER}" "${SPLIX}"
# snap-confine needs these capabilities (snapd.install); EROFS keeps them as extended attributes.
setcap -q - "${ROOT}/usr/lib/snapd/snap-confine" < "${ROOT}/usr/lib/snapd/snap-confine.v2-only.caps"
getcap "${ROOT}/usr/lib/snapd/snap-confine"
