#!/usr/bin/env bash
# Stage 80 (every product): the same version as one signed .aosupd update file (D18), with the release
# key of this build (build/keys, D25). Proves the release path end to end; Asima Updater refuses it on
# a system that already runs this version (not newer) unless "Reinstall this version" is used, and
# Asima Rescue can reinstall from it.
source /work/builder/common.sh

OUTFILE="${OUT}/${ASIMAOS_ID}-${DV}-x86_64.aosupd"
# The channel: asimaos.conf's ASIMAOS_CHANNEL, else the release name's first word (legacy names such as "Stable 1.12" → stable).
CHANNEL="${ASIMAOS_CHANNEL:-$(tr '[:upper:]' '[:lower:]' <<<"${ASIMAOS_RELEASE%% *}")}"

declare -p ASIMAOS_NOTES >/dev/null 2>&1 || die "asimaos.conf sets no ASIMAOS_NOTES (the release notes' lines)"
: "${ASIMAOS_UPDATE_PARTS?asimaos.conf sets no ASIMAOS_UPDATE_PARTS (the parts every update must carry)}"

step "Release notes"
NOTES_TITLE="${ASIMAOS_NAME} ${ASIMAOS_RELEASE}"
{
    echo "# ${NOTES_TITLE}"
    printf -- '- %s\n' "${ASIMAOS_NOTES[@]}"
    echo "${ASIMAOS_NOTES_EXTRA:-}"
} > "${BUILD}/NOTES"
cat "${BUILD}/NOTES"

# Every update carries every part of the edition that the ISO provides (Stable 1.12, C5): the
# system and boot images, the boot loader, the shim with its MokManager, Asima Rescue, the Secure
# Boot certificate next to the shim, and the migration steps. Each PC applies each one; a part
# whose bytes it already has is skipped there. Signed copies (Secure Boot, stage 50). The parts an
# edition must have are in its asimaos.conf (ASIMAOS_UPDATE_PARTS): a build without one stops here.
BOOTLOADER="${OUT}/systemd-bootx64.efi"
[[ -f ${BOOTLOADER} ]] || BOOTLOADER="${ROOT}/usr/lib/systemd/boot/efi/systemd-bootx64.efi"
RESCUE_UKI="${OUT}/asimaos-rescue_${V}.efi"
for part in ${ASIMAOS_UPDATE_PARTS}; do
    case ${part} in
        rescue) [[ -f ${RESCUE_UKI} ]] || die "every update carries every part, and Asima Rescue (${RESCUE_UKI##*/}) is missing from this build" ;;
        shim)   [[ -f ${OUT}/shim/shimx64.efi && -f ${OUT}/shim/mmx64.efi ]] \
                    || die "every update carries every part, and the shim (shimx64.efi, mmx64.efi) is missing from this build" ;;
        *)      die "asimaos.conf: ASIMAOS_UPDATE_PARTS names an unknown part: ${part}" ;;
    esac
done
[[ -f ${OUT}/shim/asimaos.der ]] || die "every update carries every part, and asimaos.der is missing from this build"
PARTS=()
# The shim travels with every update: installed PCs that start through shim get a newer one (for
# example signed with Microsoft's 2023 certificate) by an ordinary update.
if [[ -f ${OUT}/shim/shimx64.efi ]]; then
    PARTS+=(--shim "${OUT}/shim/shimx64.efi" --shim "${OUT}/shim/mmx64.efi")
fi
if [[ -f ${RESCUE_UKI} ]]; then
    PARTS+=(--rescue "${RESCUE_UKI}")
fi
# The certificate "Set up Secure Boot" approves (EFI/BOOT/asimaos.der): a part of a kind older
# updaters only keep (staged/VERSION/parts/secureboot-cert), which this version puts in place after
# its first good start.
PARTS+=(--part "secureboot-cert=${OUT}/shim/asimaos.der")
CHAIN=()
if [[ -f ${KEYS}/chain.list ]]; then
    CHAIN=(--chain "${KEYS}/chain.list")
fi

# Updates that skip versions (D52): the steps since MIN_FROM, and MIN_FROM itself for the
# system (steps-from), so it can tell when its settings are older than that.
migration_steps
step "Migration steps for versions since ${MIN_FROM}: ${#STEPS[@]}"
MIGRATIONS=()
for f in "${STEPS[@]}"; do MIGRATIONS+=(--migration "${f}"); echo "  ${f##*/}"; done
echo "${MIN_FROM}" > "${BUILD}/steps-from"
MIGRATIONS+=(--migration "${BUILD}/steps-from")

PACK_PRODUCT=()
[[ -n ${ASIMAOS_UPDATE_PRODUCT_ID:-} ]] && PACK_PRODUCT=(--product-id "${ASIMAOS_UPDATE_PRODUCT_ID}")

step "Packing ${OUTFILE##*/} (zstd, Ed25519 key of this build)"
"${AOSUPD}" pack --key "${KEYS}/release.key" --version "${V}" --channel "${CHANNEL}" \
    --min-from "${MIN_FROM}" "${PACK_PRODUCT[@]}" "${MIGRATIONS[@]}" \
    --slot "${OUT}/usr_${V}.erofs" --slot "${OUT}/verity_${V}.img" --uki "${OUT}/asimaos_${V}.efi" \
    --bootloader "${BOOTLOADER}" "${PARTS[@]}" --notes "${BUILD}/NOTES" "${CHAIN[@]}" \
    -o "${OUTFILE}"
step "Checking it like Asima Updater does (signature, every part)"
"${AOSUPD}" verify --key "${KEYS}/release.pub" "${OUTFILE}" > "${OUTFILE}.json"
grep -E '"(signature|partsChecked|product|productId|version|channel|minFrom|unpackedSize)"' "${OUTFILE}.json"
ls -lh "${OUTFILE}"
check_size "${OUTFILE}" "${ASIMAOS_LIMIT_UPDATE_MB}" "The update file"
sign_outputs
