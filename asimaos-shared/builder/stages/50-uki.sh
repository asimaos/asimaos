#!/usr/bin/env bash
# Stage 50 (every edition): assemble the Unified Kernel Image (kernel + initramfs + cmdline pinned
# to this /usr), signed for Secure Boot with this build's key, and the signed boot loader. With a
# Microsoft-signed shim in front (each edition brings its own: product_shim), any PC with
# Microsoft's keys starts it once this build's key is approved on the blue MokManager screen (or
# ahead of time in Asima OS Manager → Security).
source /shared/builder/common.sh

KVER="$(kver)"
KERNEL="$(kernel_image "${KVER}")"
USRHASH="$(cat "${OUT}/usrhash_${V}.txt")"
# lsm=: the kernel's default security modules plus AppArmor (docs/architecture.md §11).
# efi_pstore: a kernel crash leaves its last messages in an EFI variable; systemd-pstore keeps
# them in /var/lib/systemd/pstore at the next start, for Asima OS Manager → Health.
# systemd.gpt_auto=0: nothing mounts the ESP by itself (/etc/fstab).
# bdev_allow_write_mounted=0 (the disk guard's first layer, Linux 6.8 and later): no program, root
# included, may write to a disk or partition while a file system on it is mounted (the pool, the
# ESP while a service has it open); Asima OS's own services change files through the file system,
# never the device (see the architecture's "disk guard" section).
# ASIMAOS_CMDLINE_EXTRA (the edition's asimaos.conf): options only that edition needs.
CMDLINE="root=tmpfs rootflags=mode=0755 asimaos.version=${V} asimaos.usrhash=${USRHASH} rw panic=10 efi_pstore.pstore_disable=0 systemd.gpt_auto=0 bdev_allow_write_mounted=0 lsm=landlock,lockdown,yama,integrity,apparmor,bpf${ASIMAOS_CMDLINE_EXTRA:+ ${ASIMAOS_CMDLINE_EXTRA}} quiet splash plymouth.ignore-serial-consoles console=ttyS0 console=tty0"

step "Building UKI asimaos_${V}.efi"
ukify build \
    --linux="${KERNEL}" \
    --initrd="${BUILD}/initrd.img" \
    --stub="${ROOT}/usr/lib/systemd/boot/efi/linuxx64.efi.stub" \
    --uname="${KVER}" \
    --os-release="@${ROOT}/usr/lib/os-release" \
    --cmdline="${CMDLINE}" \
    --signtool=systemd-sbsign --sign-kernel --secureboot-private-key="${SB_KEY}" --secureboot-certificate="${SB_CERT}" \
    --pcr-private-key="${KEYS}/tpm2-pcr.key" --pcr-public-key="${KEYS}/tpm2-pcr.pub" --phases=enter-initrd \
    --output="${OUT}/asimaos_${V}.efi"

step "Signed boot loader and Secure Boot files for the disk image, the ISO and updates"
sign_efi "${ROOT}/usr/lib/systemd/boot/efi/systemd-bootx64.efi" "${OUT}/systemd-bootx64.efi"
rm -rf "${OUT}/shim"
mkdir -p "${OUT}/shim"
openssl x509 -in "${SB_CERT}" -outform DER -out "${OUT}/shim/asimaos.der"
if product_shim "${OUT}/shim"; then
    # Shim starts only programs with SBAT data newer than its revocations.
    python3 "${SHARED}/builder/check-sbat" "${OUT}/shim/shimx64.efi" "${OUT}/systemd-bootx64.efi" "${OUT}/asimaos_${V}.efi" \
        || die "the shim would refuse this build's boot loader or boot image (SBAT)"
else
    echo "  no shim: the boot loader starts directly (this build's key must be in the firmware)"
fi

ukify inspect "${OUT}/asimaos_${V}.efi" | grep -E '^\.(osrel|cmdline|uname|linux|initrd|pcrsig|pcrpkey)|size' | head -28 || true
# The signed start-up measurements (D60): only for the start-up phase, before the system takes over.
ukify inspect "${OUT}/asimaos_${V}.efi" | grep -q '^\.pcrsig' || die "the boot image has no signed PCR 11 values (.pcrsig)"
