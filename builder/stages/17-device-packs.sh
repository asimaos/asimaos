#!/usr/bin/env bash
# Stage 17: signed device-support system extensions (D87, D55). The packages only some hardware
# needs are packed into signed sysext images under /usr/share/asimaos/device-packs with a
# catalogue (/usr/share/asimaos/device-packs.json); Asima Setup offers a pack when its device is
# present and adds it to /var/lib/extensions, where asimaos-sysext checks its signature before
# merging it into /usr. Nothing here is merged automatically.
source /work/builder/common.sh
# shellcheck source=/dev/null
source "${BUILDER}/device-packs.conf"

step "Device packs: signed system extensions for optional hardware"
PACK_DEST="${ROOT}/usr/share/asimaos/device-packs"
PACK_WORK="${BUILD}/device-packs"
rm -rf "${PACK_WORK}" && mkdir -p "${PACK_DEST}" "${PACK_WORK}"
: > "${PACK_WORK}/catalogue.txt"

for spec in "${DEVICE_PACKS[@]}"; do
    IFS='|' read -r id title summary match packages <<< "${spec}"
    [[ ${id} =~ ^[a-z0-9][a-z0-9_-]*$ ]] || die "device pack: bad id '${id}'"
    [[ -n ${packages} ]] || die "device pack ${id}: no packages"
    P="${PACK_WORK}/${id}"
    rm -rf "${P}"
    mkdir -p "${P}/var/lib/pacman" "${P}/var/log" "${P}/etc" "${P}/usr"
    # The base's package database tells pacman what is already there: only the pack's own packages
    # (and anything they need that isn't in the base) are added. No scriptlets: a sysext is files
    # under /usr, and the image's checksum/signature is made below.
    cp -a "${ROOT}/var/lib/pacman/." "${P}/var/lib/pacman/"
    with_root_mounts pacman --root "${P}" --config "${PACMAN_CONF}" --cachedir /var/cache/pacman/pkg \
        -Sy --noconfirm --needed --noscriptlet ${packages} >/dev/null
    rm -rf "${P}/var" "${P}/etc" "${P}/boot" "${P}/tmp"
    mkdir -p "${P}/usr/lib/extension-release.d"
    printf 'ID=%s\nSYSEXT_LEVEL=1\n' "${ASIMAOS_ID}" > "${P}/usr/lib/extension-release.d/extension-release.${id}"
    image="${PACK_WORK}/${id}.raw"
    rm -f "${image}"
    systemd-repart --make-ddi=sysext --copy-source="${P}" \
        --private-key="${SB_KEY}" --certificate="${SB_CERT}" "${image}" >/dev/null
    install -Dm0644 "${image}" "${PACK_DEST}/${id}.raw"
    rm -rf "${P}"
    printf '%s|%s|%s|%s|%s|%s\n' "${id}" "${title}" "${summary}" "${match}" "${id}.raw" \
        "$(stat -c %s "${image}")" >> "${PACK_WORK}/catalogue.txt"
    echo "  ${id}.raw"
done

python3 - "${PACK_WORK}/catalogue.txt" "${ROOT}/usr/share/asimaos/device-packs.json" <<'PY'
import json
import sys

packs = []
with open(sys.argv[1], encoding="utf-8") as f:
    for line in f:
        line = line.rstrip("\n")
        if not line:
            continue
        pid, title, summary, match, file_name, size = line.split("|", 5)
        rules = {}
        for part in match.split(";"):
            if not part.strip():
                continue
            key, value = part.split("=", 1)
            rules[key.strip()] = [v.strip() for v in value.split(",") if v.strip()]
        packs.append({"id": pid, "title": title, "summary": summary, "match": rules,
                      "file": file_name, "size": int(size)})
with open(sys.argv[2], "w", encoding="utf-8") as f:
    json.dump({"packs": packs}, f, indent=2, ensure_ascii=False)
    f.write("\n")
PY
rm -rf "${PACK_WORK}"
