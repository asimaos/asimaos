#!/usr/bin/env bash
# Stage 80: the same version as one signed .aosupd update file (D18), with the release key of
# this build (build/keys, D25). Proves the release path end to end; Asima Updater refuses it on
# a system that already runs this version (not newer) unless "Reinstall this version" is used,
# and Asima Rescue can reinstall from it.
source /work/builder/stages/common.sh

AOSUPD="${BUILD}/asimaos-dist/usr/bin/aosupd"
OUTFILE="${OUT}/asimaos-${V}-x86_64.aosupd"
CHANNEL=$(tr '[:upper:]' '[:lower:]' <<<"${ASIMAOS_RELEASE%% *}")     # "Beta 3" → beta

step "Release notes"
cat > "${BUILD}/NOTES" <<NOTES
# Asima OS ${V} (${ASIMAOS_RELEASE})
- KDE Plasma 6.8 with the KDE standard apps, plasma-login-manager
- The Asima OS apps (Updater, Maintenance, Manager, Gaming, Dev) and the installer
- Everything is on for everyone: gaming, development, virtual machines and containers
${ASIMAOS_NOTES_EXTRA:-}
NOTES

# Every update carries every part of Asima OS the ISO provides (Stable 1.12, C5): the system and
# boot images, the boot loader, the shim with its MokManager, Asima Rescue, the Secure Boot
# certificate next to the shim, and the migration steps. Each PC applies each one; a part whose
# bytes it already has is skipped there. Signed copies (Secure Boot, stage 50) when this build has them.
BOOTLOADER="${OUT}/systemd-bootx64.efi"
[[ -f ${BOOTLOADER} ]] || BOOTLOADER="${ROOT}/usr/lib/systemd/boot/efi/systemd-bootx64.efi"
for part in "${OUT}/asimaos-rescue_${V}.efi" "${OUT}/shim/shimx64.efi" "${OUT}/shim/mmx64.efi" "${OUT}/shim/asimaos.der"; do
    [[ -f ${part} ]] || die "every update carries every part, and ${part##*/} is missing from this build"
done
RESCUE=(--rescue "${OUT}/asimaos-rescue_${V}.efi")
# The shim travels with every update: installed PCs that start through shim get a newer one
# (for example signed with Microsoft's 2023 certificate) by an ordinary update.
SHIMPARTS=(--shim "${OUT}/shim/shimx64.efi" --shim "${OUT}/shim/mmx64.efi")
# The certificate "Set up Secure Boot" approves (EFI/BOOT/asimaos.der): a part of a kind older
# updaters only keep (staged/VERSION/parts/secureboot-cert), which this version puts in place
# after its first good start.
CERT=(--part "secureboot-cert=${OUT}/shim/asimaos.der")

# Updates that skip versions (D52): the steps since MIN_FROM, and MIN_FROM itself for the
# system (steps-from), so it can tell when its settings are older than that.
migration_steps
step "Migration steps for versions since ${MIN_FROM}: ${#STEPS[@]}"
MIGRATIONS=()
for f in "${STEPS[@]}"; do MIGRATIONS+=(--migration "${f}"); echo "  ${f##*/}"; done
echo "${MIN_FROM}" > "${BUILD}/steps-from"
MIGRATIONS+=(--migration "${BUILD}/steps-from")

step "Packing ${OUTFILE##*/} (zstd, Ed25519 key of this build)"
"${AOSUPD}" pack --key "${BUILD}/keys/release.key" --version "${V}" --channel "${CHANNEL}" \
    --min-from "${MIN_FROM}" "${MIGRATIONS[@]}" \
    --slot "${OUT}/usr_${V}.erofs" --slot "${OUT}/verity_${V}.img" --uki "${OUT}/asimaos_${V}.efi" \
    --bootloader "${BOOTLOADER}" "${SHIMPARTS[@]}" "${RESCUE[@]}" "${CERT[@]}" --notes "${BUILD}/NOTES" \
    $( [[ -f ${BUILD}/keys/chain.list ]] && printf -- '--chain %s' "${BUILD}/keys/chain.list" ) \
    -o "${OUTFILE}"
step "Checking it like Asima Updater does (signature, every part)"
"${AOSUPD}" verify --key "${BUILD}/keys/release.pub" "${OUTFILE}" > "${OUT}/asimaos-${V}-x86_64.aosupd.json"
grep -E '"(signature|partsChecked|version|channel|minFrom|unpackedSize)"' "${OUT}/asimaos-${V}-x86_64.aosupd.json"
ls -lh "${OUTFILE}"
check_size "${OUTFILE}" "${ASIMAOS_LIMIT_UPDATE_MB}" "The update file"
sign_outputs
