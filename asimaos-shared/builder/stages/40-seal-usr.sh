#!/usr/bin/env bash
# Stage 40 (every edition): seal /usr into a 4 KB EROFS image + dm-verity hash tree.
source /shared/builder/common.sh

IMG="${OUT}/usr_${V}.erofs"
HASH="${OUT}/verity_${V}.img"

step "Building EROFS image of /usr (LZ4HC: about half the size, still fast to read)"
rm -f "${IMG}" "${HASH}"
# Every file carries one time: the version's date (plus its build number in seconds), so the same
# tree gives the same image, and a newer version always looks newer. Programs that keep data made
# from /usr see the change after an update and make it again: systemd's steps after an update of
# /usr (ConditionNeedsUpdate: the system's accounts, the library list in /etc), the font caches
# and the desktop's compiled screens (Qt skips its check of a file whose time is 0).
DAY=${V%.*}
STAMP=$(( $(date -u -d "${DAY//./-}" +%s) + ${V##*.} ))
(( STAMP > 0 )) || die "no time for version ${V}"
mkfs.erofs -zlz4hc,12 -C65536 -Eztailpacking -b 4096 -T"${STAMP}" "${IMG}" "${ROOT}/usr"

step "Generating dm-verity hash tree"
veritysetup format --data-block-size=4096 --hash-block-size=4096 \
    --root-hash-file="${OUT}/usrhash_${V}.txt" "${IMG}" "${HASH}"
echo "usrhash: $(cat "${OUT}/usrhash_${V}.txt")"
ls -lh "${IMG}" "${HASH}"
check_size "${IMG}" "${ASIMAOS_LIMIT_USR_MB}" "The /usr image"
