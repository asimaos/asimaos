#!/usr/bin/env bash
# Stage 15: everything Asima OS adds on top of the packages: the Asima OS apps and services
# (build/asimaos-dist, made by "builder/apps-build.sh dist"), the release key, the NVIDIA check for
# Flatpak apps, the services that start with the system (everything is on for everyone, D26), and
# the system defaults.
source /work/builder/common.sh

DIST="${BUILD}/asimaos-dist"
[[ -x ${DIST}/usr/lib/asimaos/asimaos-updaterd ]] || die "build/asimaos-dist is missing: run builder/apps-build.sh dist first"

step "Installing the Asima OS apps and services"
cp -a "${DIST}/." "${ROOT}/"
rm -f "${ROOT}/usr/bin/asimaos-rescue"      # only in the Asima Rescue boot image (stage 55)
for unit in "${ROOT}"/usr/lib/systemd/system/asimaos-*.service; do
    grep -q '^ExecStart=/usr/lib/asimaos/' "${unit}" || die "unexpected unit ${unit##*/}"
done

step "Release key of this build (D25: made once in build/keys, never in the repository)"
if [[ ! -f ${KEYS}/release.key ]]; then
    mkdir -p "${KEYS}"
    (umask 077; "${DIST}/usr/bin/aosupd" keygen "${KEYS}/release")
fi
install -Dm0644 "${KEYS}/release.pub" "${ROOT}/usr/share/asimaos/keys/release.pub"
# The next release key, when one is prepared: systems from this build then also accept
# updates signed with it, so the key can change on a plan (aosupd keygen build/keys/release-next).
if [[ -f ${KEYS}/release-next.pub ]]; then
    install -Dm0644 "${KEYS}/release-next.pub" "${ROOT}/usr/share/asimaos/keys/release-next.pub"
fi
# Keys that must never be accepted again (a leaked or retired key), public and in the repository;
# a key change's links (build/keys/chain.list, "aosupd key-link") travel in every update file, so a
# PC of any age still accepts a later key (Stable 1.12).
install -Dm0644 /work/builder/broken-keys.list "${ROOT}/usr/share/asimaos/keys/broken.list"

step "Secure Boot key of this build (D25): signs the boot loader and every boot image"
if [[ ! -f ${SB_KEY} ]]; then
    (umask 077; openssl req -new -x509 -newkey rsa:2048 -sha256 -nodes -days 3650 -keyout "${SB_KEY}" -out "${SB_CERT}" \
        -subj "/CN=${ASIMAOS_NAME} Secure Boot $(date -u +%F) $(openssl rand -hex 4)/" 2>/dev/null)
fi
# Asima OS Manager checks with it whether the key is approved (mokutil --test-key).
openssl x509 -in "${SB_CERT}" -outform DER -out "${ROOT}/usr/share/asimaos/keys/asimaos.der"
chmod 0644 "${ROOT}/usr/share/asimaos/keys/asimaos.der"
# Signed system extensions (D55): the same certificate is the one systemd checks their signatures
# against (an administrator may add others in /etc/verity.d).
install -Dm0644 "${SB_CERT}" "${ROOT}/usr/lib/verity.d/asimaos.crt"
openssl x509 -in "${SB_CERT}" -noout -subject

step "TPM key of this build (D60): signs what each boot image measures at the start (PCR 11)"
# The disk's TPM slot can require PCR 11 as well: its values are signed with this key (stage 50),
# so every later version opens the disk without setting TPM unlock up again. Made once in the
# common key store and copied into build/keys at build time.
if [[ ! -f ${KEYS}/tpm2-pcr.key ]]; then
    (umask 077; openssl genpkey -algorithm RSA -pkeyopt rsa_keygen_bits:2048 -out "${KEYS}/tpm2-pcr.key" 2>/dev/null)
fi
openssl rsa -in "${KEYS}/tpm2-pcr.key" -pubout -out "${KEYS}/tpm2-pcr.pub" 2>/dev/null

step "The IOMMU boot add-on for GPU passthrough, signed with this build's key"
# Used only on PCs where someone gives a graphics card to virtual machines (Asima OS Manager → Hardware): copied to
# the ESP's loader/addons then, so systemd-stub adds these kernel options. It is measured into
# PCR 12, which TPM unlock doesn't use.
install -d "${ROOT}/usr/lib/asimaos/addons"
ukify build \
    --stub="${ROOT}/usr/lib/systemd/boot/efi/addonx64.efi.stub" \
    --cmdline="intel_iommu=on amd_iommu=on iommu=pt" \
    --signtool=systemd-sbsign --secureboot-private-key="${SB_KEY}" --secureboot-certificate="${SB_CERT}" \
    --output="${ROOT}/usr/lib/asimaos/addons/asimaos-iommu.addon.efi"

step "NVIDIA drivers signed with this build's key, so they also load under lockdown"
# Arch's NVIDIA modules carry no signature. Signed here (sign_module, common.sh), they load
# wherever the kernel trusts this key: on PCs where it was approved on the blue MokManager screen.
# The initramfs only locks the kernel down there (asimaos-early-mount).
n=0
for ko in "${ROOT}"/usr/lib/modules/*/extramodules/nvidia*.ko.zst; do
    sign_module "${ko}"
    n=$((n + 1))
done
(( n >= 4 )) || die "the NVIDIA modules were not found"
echo "  signed ${n} NVIDIA modules"

step "NVIDIA for Flatpak apps: Flathub must have the GL extension for this driver version"
# Flatpak apps (Steam, Heroic, Lutris…) only get the NVIDIA driver from Flathub's extension of
# the very same version. A public release waits for it; alphas and betas only warn.
# The driver version, from pacman's database, or (stage 15 run again after stage 30 removed it)
# from the name of NVIDIA's GL library.
NV=$(pacman --root "${ROOT}" -Q nvidia-utils 2>/dev/null | awk '{ print $2 }' || true)
NV=${NV%-*}
if [[ -z ${NV} ]]; then
    NV=$(ls "${ROOT}"/usr/lib/libnvidia-glcore.so.* | sed -n 's/.*libnvidia-glcore\.so\.//p' | head -n1)
fi
[[ ${NV} =~ ^[0-9]+\.[0-9]+(\.[0-9]+)?$ ]] || die "the NVIDIA driver version was not found"
NV=${NV//./-}
REF="org.freedesktop.Platform.GL.nvidia-${NV}"
code=$(curl -s -o /dev/null -w '%{http_code}' --max-time 30 \
    "https://dl.flathub.org/repo/refs/heads/runtime/${REF}/x86_64/1.4" || true)
case ${code} in
    200) echo "  Flathub has ${REF}" ;;
    404) if [[ ${ASIMAOS_CHANNEL:-stable} != stable ]]; then
             echo "  WARNING: Flathub has no ${REF} yet: Flatpak games would run without the NVIDIA driver"
         else
             die "Flathub has no ${REF} yet: wait for it before a release"
         fi ;;
    *) echo "  WARNING: Flathub could not be reached (${code:-no answer}); not checked" ;;
esac

step "Services that start with the system"
with_root_mounts chroot "${ROOT}" systemctl enable \
    NetworkManager.service NetworkManager-dispatcher.service systemd-resolved.service systemd-timesyncd.service bluetooth.service \
    cups.socket avahi-daemon.socket power-profiles-daemon.service \
    switcheroo-control.service scx_loader.service apparmor.service fstrim.timer \
    systemd-oomd.service \
    asimaos-shield.service asimaos-migrate.service asimaos-finish-update.service \
    asimaos-core-health.service asimaos-desktop-health.service asimaos-boot-timeout.timer \
    asimaos-snapshot.timer asimaos-scrub.timer asimaos-balance.timer asimaos-ssd-audit.timer \
    thermald.service var-cache.mount var-cache-apparmor.mount asimaos-keyboard-sync.path asimaos-keyboard-sync.service \
    systemd-pstore.service asimaos-passthrough-bind.service asimaos-battery-log.timer \
    asimaos-reset-settings.service asimaos-nvidia-flatpak.service asimaos-face-sync.service \
    asimaos-secureboot-db.path run-asimaos-appcache.mount \
    ModemManager.service pcscd.socket asimaos-wifi-country.path asimaos-quirks.service \
    system76-firmware-daemon.service
# Snap and Nix start when first used (D28). Waydroid's container starts once Android is set up
# in Asima App Center (it downloads the Android system then, D56).
with_root_mounts chroot "${ROOT}" systemctl enable snapd.socket snapd.apparmor.service nix-daemon.socket
# Handhelds' built-in controls (D55): InputPlumber manages only the handhelds its files name, and
# Asima Gaming chooses which controller it shows to Steam and the games.
with_root_mounts chroot "${ROOT}" systemctl enable inputplumber.service inputplumber-suspend.service
# System extensions (D55): only signed images, checked by asimaos-sysext.service; systemd's own
# units would also merge folders and configuration extensions, which can't be checked.
with_root_mounts chroot "${ROOT}" systemctl mask systemd-sysext.service systemd-confext.service
# The running system never changes its own start-up (D73): systemd's boot loader update would write
# the boot partition at every start. Asima OS's own updater installs the boot loader an update
# brings, after its first good start (asimaos-finish-update.service).
with_root_mounts chroot "${ROOT}" systemctl mask systemd-boot-update.service
with_root_mounts chroot "${ROOT}" systemctl enable asimaos-sysext.service
# Virtual machines and containers for everyone (D26): libvirt starts when first used, and
# Podman's Docker-compatible socket is there for IDEs and dev containers.
with_root_mounts chroot "${ROOT}" systemctl enable \
    virtqemud.socket virtqemud-ro.socket virtqemud-admin.socket virtnetworkd.socket virtnetworkd-ro.socket \
    virtstoraged.socket virtstoraged-ro.socket virtnodedevd.socket virtnodedevd-ro.socket \
    virtsecretd.socket virtsecretd-ro.socket virtlogd.socket virtlockd.socket
with_root_mounts chroot "${ROOT}" systemctl --global enable podman.socket asimaos-libvirt-session.service asimaos-desktop-check.service asimaos-dev-storage.service \
    asimaos-appcenter-updates.timer asimaos-game-profiles.service
# COSMIC has no polkit agent of its own: the Asima OS password dialog runs as the session's agent.
if [[ ${ASIMAOS_DESKTOP:-kde} == cosmic ]]; then
    with_root_mounts chroot "${ROOT}" systemctl --global enable asimaos-polkit-agent.service
fi
# The system's virtual machines, networks, storage pools and secrets (qemu:///system) are defined
# in @vm next to their disks (D53): libvirt's factory definitions, as the package ships them, move
# to /usr, and the early mount binds /var/lib/libvirt/definitions/<folder> over the empty folders
# left in /etc/libvirt, so Reset settings never holds them.
DEFS="${ROOT}/usr/share/asimaos/libvirt-definitions"
rm -rf "${DEFS}" && mkdir -p "${DEFS}"
for d in qemu storage secrets; do
    if [[ -d ${ROOT}/etc/libvirt/${d} ]]; then
        cp -a "${ROOT}/etc/libvirt/${d}" "${DEFS}/${d}"
        find "${ROOT}/etc/libvirt/${d}" -mindepth 1 -delete
    else
        install -d -m 0700 "${DEFS}/${d}" "${ROOT}/etc/libvirt/${d}"
    fi
done
chmod 0700 "${DEFS}/secrets" "${ROOT}/etc/libvirt/secrets"
# Guest tools (D22): each starts only inside its own kind of virtual machine. SPICE (clipboard,
# screen size, shared folders) and the QEMU guest agent start when QEMU offers their channel.
with_root_mounts chroot "${ROOT}" systemctl enable \
    vboxservice.service vmtoolsd.service vmware-vmblock-fuse.service hv_kvp_daemon.service hv_vss_daemon.service
with_root_mounts chroot "${ROOT}" systemctl set-default graphical.target

step "Asima App Center opens every app file (D56)"
# The default for these file types, where KDE keeps its defaults too (kde-mimeapps.list, when a
# package ships one, wins over mimeapps.list); a person can still choose another app for them.
python3 - "${ROOT}/usr/share/applications" <<'PY'
import pathlib, sys
apps = pathlib.Path(sys.argv[1])
types = ["application/vnd.flatpak.ref", "application/vnd.flatpak", "application/vnd.snap", "application/vnd.appimage",
         "application/x-iso9660-appimage", "application/vnd.android.package-archive", "application/x-ms-dos-executable",
         "application/x-msdownload", "application/x-msi", "application/x-ms-installer"]
for name in ["mimeapps.list", "kde-mimeapps.list"]:
    f = apps / name
    if name != "mimeapps.list" and not f.exists():
        continue
    lines = f.read_text(encoding="utf-8").splitlines() if f.exists() else []
    lines = [l for l in lines if l.split("=", 1)[0] not in types]
    if "[Default Applications]" not in lines:
        lines += ["", "[Default Applications]"] if lines else ["[Default Applications]"]
    i = lines.index("[Default Applications]") + 1
    lines[i:i] = [f"{t}=io.github.asimaos.AppCenter.desktop" for t in types]
    f.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"  {name}: {len(types)} app file types")
PY

step "Device rules for apps that stay on Flathub (OpenRGB, Solaar)"
# Their apps come from Flathub (D4), but only the system can let the person at the computer reach
# the devices: RGB controllers (OpenRGB) and Logitech receivers (Solaar). Each rule file comes from
# Arch's own package of that app, from the same snapshot; nothing else of the package is installed.
for pkg in openrgb solaar; do
    file=$(with_root_mounts pacman --root "${ROOT}" --config "${PACMAN_CONF}" --cachedir /var/cache/pacman/pkg \
        -Sdd --print-format %f "${pkg}") || die "${pkg} is not in the snapshot"
    with_root_mounts pacman --root "${ROOT}" --config "${PACMAN_CONF}" --cachedir /var/cache/pacman/pkg \
        -Swdd --noconfirm "${pkg}" >/dev/null || die "${pkg} could not be downloaded"
    tmp=$(mktemp -d)
    bsdtar -xf "/var/cache/pacman/pkg/${file}" -C "${tmp}" 'usr/lib/udev/rules.d/*' 2>/dev/null \
        || die "${pkg}'s package has no device rules"
    for r in "${tmp}"/usr/lib/udev/rules.d/*.rules; do
        install -Dm0644 "${r}" "${ROOT}/usr/lib/udev/rules.d/${r##*/}"
        echo "  ${pkg}: ${r##*/}"
    done
    rm -rf "${tmp}"
done

step "System defaults"
# The system's own accounts, those of Asima OS's files included (builder/rootfs, copied after the
# packages): the factory /etc has them all, so an installation and a factory reset start with them.
with_root_mounts chroot "${ROOT}" systemd-sysusers
grep -q '^asimaos-setup:' "${ROOT}/etc/passwd" || die "the set-up account is missing"
# Administrators (group wheel, D10) may use sudo; polkit already treats wheel as admin.
install -Dm0440 /dev/stdin "${ROOT}/etc/sudoers.d/10-asimaos-wheel" <<'EOF'
# Asima OS: the account made by the installer is an administrator (group wheel).
%wheel ALL=(ALL:ALL) ALL
EOF
# DNS through systemd-resolved: /etc/resolv.conf never changes, so it never shows up as a
# changed /etc file in Asima OS Manager.
ln -sfn ../run/systemd/resolve/stub-resolv.conf "${ROOT}/etc/resolv.conf"
# The start-up screen: Asima OS's own (D51), in the read-only image like its choice
# (/usr/share/plymouth/plymouthd.defaults, builder/rootfs); it asks for the disk passphrase, Esc
# shows the messages. The desktop keeps KDE's own look: nothing is set for it here. The plymouth
# initramfs hook (stage 20) copies the theme, with its font.
T="${ROOT}/usr/share/plymouth/themes/asimaos" S="${ROOT}/usr/share/plymouth/themes/spinner"
[[ -f ${T}/asimaos.plymouth && -f ${S}/entry.png ]] || die "the start-up theme or Plymouth's spinner images are missing"
# The spinner, the passphrase box, the lock, and the Caps Lock and keyboard-layout hints: Plymouth's own.
cp "${S}"/throbber-*.png "${S}"/animation-*.png "${S}"/{bullet,capslock,entry,keyboard,keymap-render,lock}.png "${T}/"
# The mark and the name in the middle, drawn at every build from the one mark (D20).
font=""
for f in NotoSans-SemiBold NotoSans-Medium NotoSans-Regular 'NotoSans*'; do
    font=$(find "${ROOT}/usr/share/fonts" -name "${f}.ttf" -print -quit)
    [[ -n ${font} ]] && break
done
[[ -n ${font} ]] || die "Noto Sans is not in the image (noto-fonts)"
rsvg-convert -w 128 -h 128 "${WORK}/apps/ui/assets/asimaos-mark.svg" -o "${BUILD}/start-up-mark.png"
magick -background none "${BUILD}/start-up-mark.png" -size 1x22 xc:none +size \
    -fill '#EDF0F5' -font "${font}" -pointsize 34 label:"${ASIMAOS_NAME}" \
    -gravity center -append +repage "${T}/watermark.png"
rm -f "${BUILD}/start-up-mark.png"
# Nix (D28): the "nix profile" commands Asima App Center uses, and flakes, without extra setup.
if [[ -f ${ROOT}/etc/nix/nix.conf ]] && ! grep -q '^experimental-features' "${ROOT}/etc/nix/nix.conf"; then
    printf '\n# Asima OS: the modern nix commands (nix profile, flakes), as Asima App Center uses them.\nexperimental-features = nix-command flakes\n' \
        >> "${ROOT}/etc/nix/nix.conf"
fi
# Distrobox 1.8.2.5 with Podman 6 and runc: a read-only folder of the host is mounted with the
# options ":ro:rslave", which Podman 6 refuses ("incorrect volume format"), so no container could
# be made. Options are one comma-separated field: ":ro,rslave". Once Distrobox writes it so itself,
# the line isn't found and this does nothing.
if [[ -f ${ROOT}/usr/bin/distrobox-create ]] && grep -q ':/run/host${rootdir}:ro${rslave}"' "${ROOT}/usr/bin/distrobox-create"; then
    sed -i 's|:/run/host${rootdir}:ro${rslave}"|:/run/host${rootdir}:ro${rslave:+,rslave}"|' "${ROOT}/usr/bin/distrobox-create"
    grep -q ':ro${rslave:+,rslave}"' "${ROOT}/usr/bin/distrobox-create" || die "distrobox-create: the read-only mount options weren't fixed"
fi
# "Command not found" in the terminal says where a program comes from (Stable 1.12, offline): the
# function lives in the image (/usr/lib/asimaos/command-not-found.bash); bash.bashrc only reads it.
# It must be in bash.bashrc: functions from /etc/profile.d don't reach the terminal's non-login shells.
[[ -f ${ROOT}/etc/bash.bashrc && -f ${ROOT}/usr/lib/asimaos/command-not-found.bash ]] || die "bash.bashrc or the command-not-found handler is missing"
grep -q 'asimaos/command-not-found.bash' "${ROOT}/etc/bash.bashrc" \
    || printf '\n# Asima OS: what to do when a command is not found (Asima App Center, a container).\n[[ -r /usr/lib/asimaos/command-not-found.bash ]] && . /usr/lib/asimaos/command-not-found.bash\n' \
        >> "${ROOT}/etc/bash.bashrc"
# The desktop's own defaults (the product's builder/desktop.sh: KDE Plasma's lock screen and file
# indexing on Asima OS, COSMIC's login screen on Cosmic), and its login screen started with the
# system.
desktop_system

step "Programs that no longer get root rights by themselves (at most 13 keep them)"
# Never used on Asima OS; they still work through sudo. lxc-user-nic is only for unprivileged LXC
# containers of ordinary users; Waydroid runs its container as root. Network shares open in Dolphin
# through KDE's own clients, not mount.cifs or mount.nfs.
for f in usr/bin/ksu usr/lib/dbus-daemon-launch-helper usr/lib/ssh/ssh-keysign usr/bin/mount.cifs usr/bin/mount.nfs \
         usr/bin/chfn usr/bin/chage usr/bin/gpasswd usr/bin/newgrp usr/lib/lxc/lxc-user-nic; do
    [[ -e ${ROOT}/${f} ]] && chmod u-s "${ROOT}/${f}"
done
mapfile -t SUID < <(find "${ROOT}/usr" -xdev -type f -perm -4000 -printf '/usr/%P\n' | sort)
printf '  root: %s\n' "${SUID[@]}"
find "${ROOT}/usr" -xdev -type f -perm -2000 -printf '  group only: /usr/%P\n' | sort
(( ${#SUID[@]} <= 13 )) || die "${#SUID[@]} programs get root rights by themselves (at most 13 expected)"

step "Disk guard: the commands people type never change the running system's own disk, start-up or sign-in"
# The guard's friendly front (asimaos-guard; see the architecture's "disk guard" section): /usr/local/bin comes
# first in the PATH of people's shells and of sudo. Asima OS's own programs never go through it
# (asimaos-official, 11 December 2026): system services run with PATH=/usr/bin
# (system.conf.d/20-asimaos-guard.conf), Asima OS's scripts set it, and the apps' privileged helpers
# run through pkexec, whose PATH has no /usr/local/bin.
mkdir -p "${ROOT}/usr/local/bin"
for t in rm mv chmod chown chgrp dd shred truncate cryptsetup veritysetup integritysetup systemd-cryptenroll \
         wipefs blkdiscard nvme hdparm badblocks mkswap mkfs mke2fs mkdosfs mkntfs mkexfatfs mkfs.btrfs mkfs.bcachefs \
         mkfs.ext2 mkfs.ext3 mkfs.ext4 mkfs.fat mkfs.vfat mkfs.msdos mkfs.exfat mkfs.ntfs mkfs.xfs mkfs.f2fs mkfs.erofs \
         mkfs.minix mkfs.bfs mkfs.cramfs sfdisk sgdisk gdisk cgdisk fdisk cfdisk parted systemd-repart \
         btrfs btrfstune btrfs-image ntfsclone losetup dmsetup mount umount chattr bootctl mokutil fatlabel dosfslabel \
         mformat mpartition mlabel mclasserase mdel mdeltree mcopy mmove mren mrd mmd mattrib \
         userdel usermod gpasswd groupdel groupmod passwd systemctl; do
    [[ -x ${ROOT}/usr/bin/${t} ]] && ln -sfn /usr/lib/asimaos/asimaos-guard "${ROOT}/usr/local/bin/${t}"
done
ls "${ROOT}/usr/local/bin" | tr '\n' ' '; echo
# Asima OS's own programs stay out of its way: no unit of the system may put /usr/local/bin back
# into a service's PATH, and the manager's default must be the real tools.
grep -qx 'DefaultEnvironment=PATH=/usr/bin' "${ROOT}/usr/lib/systemd/system.conf.d/20-asimaos-guard.conf" \
    || die "system services would go through the disk guard (system.conf.d/20-asimaos-guard.conf)"
if grep -rlsE '^Environment=.*PATH=[^ ]*/usr/local' "${ROOT}/usr/lib/systemd/system" "${ROOT}/etc/systemd/system"; then
    die "a unit above puts /usr/local/bin into a service's PATH: Asima OS's own programs never go through the disk guard"
fi

# The menu shows every installed app's entry, as stock KDE does (D45).

step "Caches for the added files (MIME types, icons)"
with_root_mounts chroot "${ROOT}" update-mime-database /usr/share/mime
with_root_mounts chroot "${ROOT}" gtk-update-icon-cache -q -t -f /usr/share/icons/hicolor
if [[ -x ${ROOT}/usr/bin/update-desktop-database ]]; then
    with_root_mounts chroot "${ROOT}" update-desktop-database -q /usr/share/applications
fi

echo "Asima OS files: $(find "${DIST}" -type f | wc -l)"
