#!/usr/bin/env bash
# Stage 16: extra kernel modules (D55), built against this image's exact kernel and signed with
# this build's Secure Boot key, so they also load under lockdown (sign_module, common.sh):
#   v4l2loopback  virtual cameras (OBS Studio's virtual camera), from Arch's v4l2loopback-dkms
#   vhba          virtual CD/DVD drives for CDEmu (disc images, for older games), from Arch's
#                 vhba-module-dkms
#   xpadneo       Xbox controllers over Bluetooth (every button, rumble, battery), from its source
#                 at a pinned release (ASIMAOS_XPADNEO)
#   xone          Microsoft's Xbox Wireless Adapter and what pairs with it (controllers, headsets,
#                 chatpads); wired controllers stay with the kernel's own xpad. Its wired driver
#                 comes without a device list, so it never takes a pad by itself: only a wired
#                 Xbox One-type pad that xpad doesn't know is given to it, one at a time
#                 (asimaos-gip-fallback, D7). The adapter's firmware is Microsoft's: Asima Gaming
#                 fetches it when asked.
#   zenergy       AMD processors' power use (per core and package), from its source (ASIMAOS_ZENERGY)
#   ayn-platform  the AYN Loki handhelds' fan and lights, from its source (ASIMAOS_AYN)
#   OpenRazer     Razer mice, keyboards and laptops (Arch's own DKMS source, official package)
#   TUXEDO        TUXEDO/Clevo laptops: keyboard, backlight, fans, sensors and EC (D80)
#   new-lg4ff, hid-tmff2, hid-fanatecff  Logitech, Thrustmaster and Fanatec racing wheels (D80)
# The kernel headers and build tools live only in this throw-away container, from the same
# archive snapshot as the image, so they are the image kernel's own.
source /work/builder/common.sh

KVER="$(kver)"
DEST="${ROOT}/usr/lib/modules/${KVER}/updates/asimaos"
SRC="${BUILD}/modules-src"

step "Kernel headers ${KVER} and the modules' sources"
pacman --config "${PACMAN_CONF}" -S --needed --noconfirm --cachedir /var/cache/pacman/pkg \
    base-devel bc git "${ASIMAOS_KERNEL}-headers" v4l2loopback-dkms vhba-module-dkms openrazer-driver-dkms >/dev/null
KDIR="/usr/lib/modules/${KVER}/build"
[[ -f ${KDIR}/Makefile ]] || die "${ASIMAOS_KERNEL}-headers is not for the image's kernel ${KVER} ($(ls /usr/lib/modules | tr '\n' ' '))"
rm -rf "${SRC}" "${DEST}"
mkdir -p "${SRC}" "${DEST}"
cp -a /usr/src/v4l2loopback-*/. "${SRC}/v4l2loopback/"
cp -a /usr/src/vhba-module-*/. "${SRC}/vhba/"
fetch() {  # NAME "URL COMMIT TAG": the source at exactly that commit
    local url commit tag
    read -r url commit tag <<<"$2"
    git clone -q "${url}" "${SRC}/$1"
    git -C "${SRC}/$1" -c advice.detachedHead=false checkout -q "${commit}"
    [[ $(git -C "${SRC}/$1" rev-parse HEAD) == "${commit}" ]] || die "$1 is not at ${commit} (${tag})"
    git -C "${SRC}/$1" submodule update --init --recursive -q
}
fetch xpadneo "${ASIMAOS_XPADNEO}"
fetch xone "${ASIMAOS_XONE}"
fetch zenergy "${ASIMAOS_ZENERGY}"
fetch ayn "${ASIMAOS_AYN}"
fetch tuxedo "${ASIMAOS_TUXEDO_DRIVERS}"
fetch new-lg4ff "${ASIMAOS_NEW_LG4FF}"
fetch hid-tmff2 "${ASIMAOS_HID_TMFF2}"
fetch hid-fanatecff "${ASIMAOS_HID_FANATECFF}"
cp -a /usr/src/openrazer-driver-* "${SRC}/openrazer"

step "Building them for ${KVER}"
# A DKMS package's pacman hook may have built unsigned modules into updates/dkms during stage 10;
# only the signed modules this stage builds in updates/asimaos belong in the image.
rm -rf "${ROOT}/usr/lib/modules/${KVER}/updates/dkms" "${ROOT}/var/lib/dkms"
make -s -C "${KDIR}" M="${SRC}/v4l2loopback" -j"$(nproc)" modules
make -s -C "${KDIR}" M="${SRC}/vhba" -j"$(nproc)" modules
# xpadneo and xone come from outside the kernel and aren't promised to build on every new kernel:
# when one doesn't, the build goes on without it and says so (the end of this stage and
# modules-missing.txt in build/out). Only that driver's devices lose out: Xbox controllers over
# Bluetooth fall back to the kernel's own driver (fewer buttons, no rumble), and the Xbox Wireless
# Adapter isn't supported in that version (Asima Gaming says so; Bluetooth or a cable still work).
# v4l2loopback and vhba are Arch's own packages for this very kernel, so they must build.
KOS=("${SRC}/v4l2loopback/v4l2loopback.ko" "${SRC}/vhba/vhba.ko")
MISSING=()
if make -s -C "${SRC}/xpadneo/hid-xpadneo" KERNEL_SOURCE_DIR="${KDIR}" -j"$(nproc)" modules; then
    KOS+=("${SRC}/xpadneo/hid-xpadneo/src/hid-xpadneo.ko")
else
    MISSING+=("xpadneo (${ASIMAOS_XPADNEO##* }): Xbox controllers over Bluetooth use the kernel's own driver")
fi
# xone's wired driver without its device list (Stable 1.12, D7): only asimaos-gip-fallback hands
# it a pad (new_id), so it can never take one from xpad.
# Only wired.c: dongle.c has a device list too, and the adapter's driver must keep it.
wired="${SRC}/xone/transport/wired.c"
grep -q 'MODULE_DEVICE_TABLE(usb' "${wired}" 2>/dev/null || wired=""
[[ -n ${wired} ]] && perl -0pi -e 's/(static const struct usb_device_id \w+\[\] = \{).*?(\n\};)/$1\n\t{ }$2/s' "${wired}"
if make -s -C "${KDIR}" M="${SRC}/xone" -j"$(nproc)" modules; then
    if [[ -z ${wired} ]] || modinfo -F alias "${SRC}/xone/xone_wired.ko" 2>/dev/null | grep -q '^usb:'; then
        # Its list couldn't be emptied: left out, as before (wired pads xpad doesn't know get none).
        rm -f "${SRC}/xone/xone_wired.ko"
        MISSING+=("xone's wired driver (${ASIMAOS_XONE##* }): wired Xbox One-type pads that xpad doesn't know get no driver")
    fi
    # The adapter's driver finds the adapter by its device list: never shipped without it.
    modinfo -F alias "${SRC}/xone/xone_dongle.ko" 2>/dev/null | grep -q '^usb:' \
        || die "xone's adapter driver has no device list: the Xbox Wireless Adapter would get no driver"
    KOS+=("${SRC}"/xone/xone_*.ko)
else
    MISSING+=("xone (${ASIMAOS_XONE##* }): no driver for the Xbox Wireless Adapter")
fi
# zenergy and ayn-platform, like xpadneo: from outside the kernel, so a failure only costs their devices.
if make -s -C "${KDIR}" M="${SRC}/zenergy" -j"$(nproc)" modules; then
    KOS+=("${SRC}/zenergy/zenergy.ko")
else
    MISSING+=("zenergy (${ASIMAOS_ZENERGY##* }): no power readings of AMD processors")
fi
if make -s -C "${KDIR}" M="${SRC}/ayn" -j"$(nproc)" modules; then
    KOS+=("${SRC}/ayn/ayn-platform.ko")
else
    MISSING+=("ayn-platform (${ASIMAOS_AYN##* }): no fan or light control on AYN Loki handhelds")
fi

# OpenRazer: Razer mice, keyboards and laptops (official Arch DKMS source; the daemon is in the image)
if make -s -C "${KDIR}" M="${SRC}/openrazer/driver" -j"$(nproc)" modules; then
    KOS+=("${SRC}/openrazer/driver"/razer*.ko)
else
    MISSING+=("OpenRazer (3.12.4): Razer devices stay on the kernel's own hid-razer driver")
fi
# TUXEDO/Clevo laptops (optional: a driver that doesn't build on a new kernel only costs those models)
if make -s -C "${KDIR}" M="${SRC}/tuxedo" -j"$(nproc)" modules; then
    while IFS= read -r ko; do KOS+=("${ko}"); done < <(find "${SRC}/tuxedo" -name '*.ko' | sort)
    install -d "${ROOT}/usr/lib/udev/rules.d" "${ROOT}/usr/lib/udev/hwdb.d" "${ROOT}/usr/lib/modprobe.d"
    install -m0644 "${SRC}/tuxedo/files/usr/lib/udev/rules.d/"*.rules "${ROOT}/usr/lib/udev/rules.d/"
    install -m0644 "${SRC}/tuxedo/files/usr/lib/udev/hwdb.d/"*.hwdb "${ROOT}/usr/lib/udev/hwdb.d/"
    cat > "${ROOT}/usr/lib/modprobe.d/asimaos-tuxedo.conf" <<'CONF'
# TUXEDO NB02 laptops use TUXEDO's own keyboard/EC modules instead of mainline uniwill_laptop;
# every other Uniwill laptop keeps the kernel's driver (D80).
install uniwill_laptop /bin/sh -c 'grep -qi tuxedo /sys/class/dmi/id/sys_vendor || /usr/bin/modprobe --ignore-install uniwill_laptop'
CONF
else
    MISSING+=("TUXEDO drivers (v4.26.1): TUXEDO laptops keep the kernel's own drivers")
fi
# Racing-wheel drivers (D80): Logitech, Thrustmaster and Fanatec wheel bases and pedals
if make -s -C "${KDIR}" M="${SRC}/new-lg4ff" -j"$(nproc)" modules; then
    KOS+=("${SRC}/new-lg4ff/hid-logitech-new.ko")
else
    MISSING+=("new-lg4ff (0.5.0): Logitech wheels keep the kernel's hid-logitech driver")
fi
if make -s -C "${SRC}/hid-tmff2" KDIR="${KDIR}" -j"$(nproc)"; then
    KOS+=("${SRC}/hid-tmff2/hid-tmff-new.ko" \
        "${SRC}/hid-tmff2/deps/hid-tminit/hid-tminit-new.ko" \
        "${SRC}/hid-tmff2/deps/hid-tminit/usb-tminit-new.ko")
    install -d "${ROOT}/usr/lib/modprobe.d" "${ROOT}/usr/lib/udev/rules.d"
    install -Dm0644 "${SRC}/hid-tmff2/modprobe/hid-tmff2-xpad.conf" "${ROOT}/usr/lib/modprobe.d/asimaos-hid-tmff2.conf"
    printf '\n# hid-thrustmaster would claim some Thrustmaster wheels before hid-tmff-new (D80)\nblacklist hid_thrustmaster\n' >> "${ROOT}/usr/lib/modprobe.d/asimaos-hid-tmff2.conf"
    install -Dm0644 "${SRC}/hid-tmff2/udev/99-t-lcm.rules" "${ROOT}/usr/lib/udev/rules.d/99-asimaos-t-lcm.rules"
    install -Dm0644 "${SRC}/hid-tmff2/udev/71-thrustmaster-steamdeck.rules" "${ROOT}/usr/lib/udev/rules.d/71-asimaos-thrustmaster.rules"
else
    MISSING+=("hid-tmff2 (2026-12-22): Thrustmaster wheels keep the kernel's own drivers")
fi
if make -s -C "${KDIR}" M="${SRC}/hid-fanatecff" -j"$(nproc)" modules; then
    KOS+=("${SRC}/hid-fanatecff/hid-fanatec.ko")
    install -Dm0644 "${SRC}/hid-fanatecff/71-fanatec.rules" "${ROOT}/usr/lib/udev/rules.d/71-asimaos-fanatec.rules"
else
    MISSING+=("hid-fanatecff (0.3.2): Fanatec wheel bases and pedals get no driver")
fi

step "Signing and installing them (updates/asimaos)"
for ko in "${KOS[@]}"; do
    [[ -f ${ko} ]] || die "${ko##*/} was not built"
    strip --strip-debug "${ko}"
    zstd -q -19 -f "${ko}" -o "${DEST}/${ko##*/}.zst"
    sign_module "${DEST}/${ko##*/}.zst"
    echo "  ${ko##*/}"
done
# xpadneo takes Xbox controllers over Bluetooth from the generic driver (its module aliases), and
# keeps Steam from reading them a second time through hidraw (its udev rules); only when it built.
if [[ -f ${DEST}/hid-xpadneo.ko.zst ]]; then
    install -Dm0644 "${SRC}/xpadneo/hid-xpadneo/etc-modprobe.d/xpadneo.conf" "${ROOT}/usr/lib/modprobe.d/xpadneo.conf"
    for r in "${SRC}"/xpadneo/hid-xpadneo/etc-udev-rules.d/*.rules; do
        install -Dm0644 "${r}" "${ROOT}/usr/lib/udev/rules.d/${r##*/}"
    done
fi
# xone's own install blacklists xpad and the Wi-Fi driver mt76x2u. Neither is needed here: xone's
# wired driver takes only pads xpad left without a driver, and only the Xbox Wireless Adapter is taken from
# mt76x2u (which knows its chip), so USB Wi-Fi sticks with that chip keep working
# (udev/70-asimaos-controllers.rules).
with_root_mounts chroot "${ROOT}" depmod "${KVER}"
for z in "${DEST}"/*.ko.zst; do
    m=${z##*/}; m=${m%.ko.zst}
    with_root_mounts chroot "${ROOT}" modinfo -k "${KVER}" -F sig_id "${m}" | grep PKCS >/dev/null || die "${m} is not signed"
done
with_root_mounts chroot "${ROOT}" modinfo -k "${KVER}" -n xpad | grep /kernel/drivers/input/joystick/ >/dev/null \
    || die "xpad isn't the kernel's own"
[[ ! -e ${DEST}/xone_wired.ko.zst ]] || ! with_root_mounts chroot "${ROOT}" modinfo -k "${KVER}" -F alias xone_wired | grep -q '^usb:' \
    || die "xone's wired driver must not take pads by itself (it has USB aliases)"
rm -rf "${SRC}"
# What this version lacks, said plainly at the end of the stage and kept with the build's files.
rm -f "${OUT}/modules-missing.txt"
if ((${#MISSING[@]})); then
    printf '%s\n' "${MISSING[@]}" > "${OUT}/modules-missing.txt"
    printf '  WARNING: not built for %s: %s\n' "${KVER}" "${MISSING[@]}" >&2
else
    echo "  every extra module built for ${KVER}"
fi
