#!/usr/bin/env bash
# Stage 60 (every edition): a whole-disk image of this version, laid out as the installer lays out a
# real disk. A test artifact (the test passphrase and root password of asimaos.conf), never published:
#   p1 ESP: systemd-boot (behind the edition's shim when it has one), the boot image in EFI/Asima, the
#      start menu entry "(current)" with boot counting (+5-0, D58), and Rescue when it was built
#   p2 crypt_pool: LUKS2 -> Btrfs with the pool's subvolumes (repart.d), the /usr image in @slots
source /shared/builder/common.sh

DISK="${OUT}/${ASIMAOS_ID}-disk.raw"
KEYFILE="${BUILD}/test-luks.key"
: "${ASIMAOS_DISK_SIZE:?asimaos.conf sets no ASIMAOS_DISK_SIZE}"
: "${ASIMAOS_TEST_LUKS_PASSPHRASE:?asimaos.conf sets no ASIMAOS_TEST_LUKS_PASSPHRASE}"
: "${ASIMAOS_TEST_ROOT_PASSWORD:?asimaos.conf sets no ASIMAOS_TEST_ROOT_PASSWORD}"

step "Staging ESP and pool contents"
rm -rf "${STAGE}"
mkdir -p "${STAGE}/esp/EFI/BOOT" "${STAGE}/esp/EFI/systemd" "${STAGE}/esp/EFI/Asima" "${STAGE}/esp/loader" \
         "${STAGE}/pool/@slots" "${STAGE}/pool/@data/overlay/etc/upper" "${STAGE}/pool/@data/overlay/etc/work" \
         "${STAGE}/pool/@data/flags"

# Secure Boot (stage 50): with shim, shim is BOOTX64.EFI and starts grubx64.efi (systemd-boot,
# signed with this build's key); the key's certificate stays on the ESP for MokManager.
SDBOOT="${OUT}/systemd-bootx64.efi"
if [[ -f ${OUT}/shim/shimx64.efi ]]; then
    cp "${OUT}/shim/shimx64.efi" "${STAGE}/esp/EFI/BOOT/BOOTX64.EFI"
    cp "${OUT}/shim/mmx64.efi" "${STAGE}/esp/EFI/BOOT/mmx64.efi"
    cp "${SDBOOT}" "${STAGE}/esp/EFI/BOOT/grubx64.efi"
else
    cp "${SDBOOT}" "${STAGE}/esp/EFI/BOOT/BOOTX64.EFI"
fi
cp "${OUT}/shim/asimaos.der" "${STAGE}/esp/EFI/BOOT/asimaos.der"
cp "${SDBOOT}" "${STAGE}/esp/EFI/systemd/systemd-bootx64.efi"
# The start menu (aosupd boot): the version starts with 5 tries (D58) as "(current)";
# systemd-bless-boot removes the counter after a good start. Rescue's entry only when it was built.
cp "${OUT}/asimaos_${V}.efi" "${STAGE}/esp/EFI/Asima/asimaos_${V}.efi"
if [[ -f ${OUT}/asimaos-rescue_${V}.efi ]]; then
    cp "${OUT}/asimaos-rescue_${V}.efi" "${STAGE}/esp/EFI/Asima/asimaos-rescue.efi"
fi
"${AOSUPD}" boot promote --esp "${STAGE}/esp" --version "${V}" >/dev/null
"${AOSUPD}" boot rescue --esp "${STAGE}/esp"
"${AOSUPD}" boot loader-conf --esp "${STAGE}/esp" > "${STAGE}/esp/loader/loader.conf"
ls "${STAGE}/esp/loader/entries"

cp --reflink=auto "${OUT}/usr_${V}.erofs" "${OUT}/verity_${V}.img" "${STAGE}/pool/@slots/"
# A copy of the boot image next to the system image, for "Repair this computer".
mkdir -p "${STAGE}/pool/@slots/boot"
cp --reflink=auto "${OUT}/asimaos_${V}.efi" "${STAGE}/pool/@slots/boot/"

step "TEST-ONLY: root's console password on this test disk image"
# The VM tests sign in as root on its serial console. The image's own /etc keeps root locked
# (stage 30); only this disk's settings layer (@data) gets the test password, so nothing that is
# published carries it.
hash=$(printf '%s\n' "${ASIMAOS_TEST_ROOT_PASSWORD}" | openssl passwd -6 -stdin)
awk -F: -v OFS=: -v h="${hash}" '$1 == "root" { $2 = h } { print }' "${ROOT}/usr/share/factory/etc/shadow" \
    > "${STAGE}/pool/@data/overlay/etc/upper/shadow"
chmod 0600 "${STAGE}/pool/@data/overlay/etc/upper/shadow"
grep -q '^root:\$6\$' "${STAGE}/pool/@data/overlay/etc/upper/shadow" || die "the test disk image's root password was not set"

step "Creating the ${ASIMAOS_DISK_SIZE} disk image with systemd-repart (offline, LUKS2 encrypted pool)"
(umask 077 && printf '%s' "${ASIMAOS_TEST_LUKS_PASSPHRASE}" > "${KEYFILE}")
rm -f "${DISK}"
systemd-repart \
    --offline=yes \
    --empty=create \
    --size="${ASIMAOS_DISK_SIZE}" \
    --dry-run=no \
    --definitions="${SHARED}/builder/repart.d" \
    --copy-source="${STAGE}" \
    --key-file="${KEYFILE}" \
    "${DISK}"

ls -lhs "${DISK}"
