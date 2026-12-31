#!/usr/bin/env bash
# Stage 40 (every product): seal /usr into a 4 KB EROFS image + dm-verity hash tree.
source /work/builder/common.sh

IMG="${OUT}/usr_${V}.erofs"
HASH="${OUT}/verity_${V}.img"

step "Building EROFS image of /usr (LZ4HC: about half the size, still fast to read)"
rm -f "${IMG}" "${HASH}"
# Every file carries one time: the version's own time, so the same tree gives the same image, and
# a newer version always looks newer. YYYY.MM.N (2027 onward) counts from the first day of its
# month; the earlier 2026 YYYY.MM.DD.N versions keep their day and build number.
# Programs that keep data made from /usr see the change after an update and make it again:
# systemd's steps after an update of /usr (ConditionNeedsUpdate: the system's accounts, the
# library list in /etc), the font caches and the desktop's compiled screens (Qt skips its check
# of a file whose time is 0).
if [[ ${V} =~ ^([0-9]{4})\.([0-9]{2})\.([0-9]{2})\.([0-9]+)$ ]] && (( 10#${BASH_REMATCH[1]} < 2027 )); then
    STAMP=$(( $(date -u -d "${BASH_REMATCH[1]}-${BASH_REMATCH[2]}-${BASH_REMATCH[3]}" +%s) + 10#${BASH_REMATCH[4]} ))
elif [[ ${V} =~ ^([0-9]{4})\.([0-9]{2})\.([0-9]+)$ ]]; then
    STAMP=$(( $(date -u -d "${BASH_REMATCH[1]}-${BASH_REMATCH[2]}-01" +%s) + 10#${BASH_REMATCH[3]} ))
else
    die "unrecognised version ${V}: expected YYYY.MM.N or the earlier YYYY.MM.DD.N"
fi
(( STAMP > 0 && STAMP <= 2147483647 )) || die "no time for version ${V}"

# The kernel modules must be intact before they go into the image (26 December 2026): a damaged
# .ko.zst would load as a broken driver or not at all (kvm-amd was one on 2026.12.20.1, so KVM
# had no /dev/kvm). zstd's own check catches a damaged package file before sealing.
step "Checking the kernel modules are intact"
find "${ROOT}/usr/lib/modules" -name '*.ko.zst' -print0 | xargs -0 -r -n 128 zstd -t -q \
    || die "a kernel module is damaged: refusing to seal /usr"

# No -Eztailpacking: erofs-utils 1.9.4 corrupts the last 4 KiB block of some files with it
# (erofs-utils issue #52; found on 26 December 2026 when kvm-amd.ko.zst, qmi_wwan.ko.zst and
# others read back different from the built tree). -C65536 without it is verified below.
mkfs.erofs -zlz4hc,12 -C65536 -b 4096 -T"${STAMP}" "${IMG}" "${ROOT}/usr"

# Read the whole image back and compare it with the built tree: any difference stops the build,
# so a compression or image bug can never ship a damaged system file.
step "Checking the /usr image matches the built tree"
CHECK="${BUILD}/erofs-check"
rm -rf "${CHECK}" "${BUILD}/erofs-check.diff"
mkdir -p "${CHECK}"
fsck.erofs --extract="${CHECK}" "${IMG}" >/dev/null || die "the /usr image can't be read back"
if ! python3 - "${ROOT}/usr" "${CHECK}" "${BUILD}/erofs-check.diff" <<'PY'
import hashlib, os, stat, sys
def tree(base):
    out = {}
    for root, dirs, files in os.walk(base):
        rel = os.path.relpath(root, base)
        for name in dirs + files:
            p = os.path.join(root, name)
            r = os.path.normpath(os.path.join(rel, name))
            st = os.lstat(p)
            if stat.S_ISLNK(st.st_mode):
                out[r] = ("link", os.readlink(p))
            elif stat.S_ISREG(st.st_mode):
                h = hashlib.sha256()
                with open(p, "rb") as f:
                    for chunk in iter(lambda: f.read(1 << 20), b""):
                        h.update(chunk)
                out[r] = ("file", stat.S_IMODE(st.st_mode), st.st_size, h.hexdigest())
            elif stat.S_ISDIR(st.st_mode):
                out[r] = ("dir", stat.S_IMODE(st.st_mode))
            else:
                out[r] = ("other", st.st_mode)
    return out
a, b = tree(sys.argv[1]), tree(sys.argv[2])
diff = [f"{r}: {a.get(r)} != {b.get(r)}" for r in sorted(set(a) | set(b)) if a.get(r) != b.get(r)]
if diff:
    with open(sys.argv[3], "w") as f:
        f.write("\n".join(diff) + "\n")
    sys.exit(1)
PY
then
    head -40 "${BUILD}/erofs-check.diff" >&2
    rm -rf "${CHECK}"
    die "the /usr image differs from the built tree"
fi
rm -rf "${CHECK}" "${BUILD}/erofs-check.diff"

step "Generating dm-verity hash tree"
veritysetup format --data-block-size=4096 --hash-block-size=4096 \
    --root-hash-file="${OUT}/usrhash_${V}.txt" "${IMG}" "${HASH}"
echo "usrhash: $(cat "${OUT}/usrhash_${V}.txt")"
ls -lh "${IMG}" "${HASH}"
check_size "${IMG}" "${ASIMAOS_LIMIT_USR_MB}" "The /usr image"
