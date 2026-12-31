# shellcheck shell=bash
# Asima OS builder: what the build stages share (inside the builder container). common.sh (this folder) reads the product's
# settings and then this file, and sets:
#
#   WORK BUILD ROOT STAGE OUT KEYS SB_KEY SB_CERT V DV   the usual folders; V the boot/update
#                       identity, DV the public version
#   BUILDER             builder/ in the repository (/work/builder)
#   AOSUPD ENGINE       the update tool and the installer engine this build made
#   STEP_COLOUR         the colour of the stages' headings (ASIMAOS_STEP_COLOUR)
#   ASIMAOS_PACKAGES    the image's packages: shared.conf's, then this product's kernel and desktop
#   product_shim DIR    copies the Microsoft-signed shim (shimx64.efi, mmx64.efi) into DIR, or
#                       returns 1 when this build has none
# builder/asimaos.conf sets the ASIMAOS_* settings the stages read:
#   ASIMAOS_ARCHIVE_DATE the Arch archive snapshot it is built from
#   ASIMAOS_ID          its file names and os-release ID (asimaos, or asimaos-cosmic)
#   ASIMAOS_NAME        its name as people see it
#   ASIMAOS_STEP_COLOUR its stages' heading colour (an ANSI code: 1;31 red, 1;36 cyan)
#   ASIMAOS_VERSION ASIMAOS_RELEASE ASIMAOS_FIRST_VERSION
#                       the version (three-part YYYY.MM.N), its release name, the oldest version its
#                       updates install on (D52)
#   ASIMAOS_UPDATE_PRODUCT_ID  the signed manifest's product id when it differs from ASIMAOS_ID (the
#                       2027.01.03 Cosmic rename transition; unset otherwise)
#   ASIMAOS_CHANNEL     the update channel (optional: the release name's first word, lowercased)
#   ASIMAOS_NOTES       the release notes' lines (an array)
#   ASIMAOS_UPDATE_PARTS the parts every update must carry: rescue, shim
#   ASIMAOS_CMDLINE_EXTRA kernel options this product needs (optional)
#   ASIMAOS_LIMIT_USR_MB ASIMAOS_LIMIT_ISO_MB ASIMAOS_LIMIT_UPDATE_MB   size limits
#   ASIMAOS_KERNEL      its kernel package (linux); stage 16 builds against its headers
#   ASIMAOS_KERNEL_PACKAGES ASIMAOS_DESKTOP_PACKAGES   its kernel (with NVIDIA's modules) and desktop
#   ASIMAOS_DISK_SIZE ASIMAOS_TEST_LUKS_PASSPHRASE ASIMAOS_TEST_ROOT_PASSWORD   the test disk image
# and its builder/desktop.sh, the desktop's part:
#   ASIMAOS_LOGIN_UNIT  the login screen's unit (stage 30's test build breaks it on purpose)
#   desktop_system      its defaults and its login screen started with the system (stage 15)
# The stages are in stages/; a product's own stage (its builder/stages) replaces a shared one with
# the same number (run-stages.sh).
set -euo pipefail

kver() { ls "${ROOT}/usr/lib/modules" | sort -V | tail -n 1; }
# The kernel of KVER as the image ships it (Arch's modules folder).
kernel_image() {
    local k="${ROOT}/usr/lib/modules/$1/vmlinuz"
    [[ -f ${k} ]] || die "the kernel image of $1 was not found"
    echo "${k}"
}
step() { printf '\n\033[%sm==> %s\033[0m\n' "${STEP_COLOUR:-1;31}" "$*"; }
die()  { printf '\033[1;31mFATAL: %s\033[0m\n' "$*" >&2; exit 1; }

# sign_efi IN OUT: an EFI program signed with this build's Secure Boot key.
sign_efi() {
    /usr/lib/systemd/systemd-sbsign sign --private-key="${SB_KEY}" --certificate="${SB_CERT}" --output="$2" "$1" >/dev/null
}

# Run a command with /proc, /sys, /dev, /run, /tmp available inside ${ROOT}, in a private
# mount namespace (cleaned up automatically). Replaces pacstrap/arch-chroot, which need
# devtmpfs or subuid maps that a rootless container cannot provide.
#   with_root_mounts pacman --root "${ROOT}" ...     (runs in the builder, sees prepared tree)
#   with_root_mounts chroot "${ROOT}" mkinitcpio ... (runs inside the image tree)
with_root_mounts() {
    unshare --mount --fork bash -euo pipefail -c '
        r="$1"; shift
        mount --make-rprivate /
        mount --bind "$r" "$r"
        mkdir -p "$r/proc" "$r/sys" "$r/dev" "$r/run" "$r/tmp"
        mount -t proc proc "$r/proc"
        mount --rbind /sys "$r/sys"
        mount --rbind /dev "$r/dev"
        mount -t tmpfs tmpfs "$r/run"
        mount -t tmpfs tmpfs "$r/tmp"
        exec "$@"
    ' _ "${ROOT}" "$@"
}

# Size limits (asimaos.conf): fails the build when FILE outgrew LIMIT MiB.
check_size() {  # FILE LIMIT_MB WHAT
    local mb=$(( $(stat -c %s "$1") / 1048576 ))
    [[ ${mb} -le $2 ]] || die "$3 is ${mb} MiB, over the ${2} MiB limit in asimaos.conf (raise it on purpose, or slim the image)"
    echo "$3: ${mb} MiB (limit $2 MiB)"
}

# Signed checksums of what is published: SHA256SUMS of the ISO and the update files, its
# Ed25519 signature (SHA256SUMS.sig, the release key) and the key as PEM with its fingerprint, so
# anyone can check a download, with aosupd or with OpenSSL (docs/guides/check-a-download.md).
sign_outputs() {
    # Whatever of this version exists yet (the ISO stage runs before the update file is made);
    # never an older build's files that are still lying in build/out.
    (cd "${OUT}" && shopt -s nullglob && files=("${ASIMAOS_ID}-${DV}"-*.iso "${ASIMAOS_ID}-${DV}"-*.aosupd) \
        && if ((${#files[@]})); then sha256sum "${files[@]}" > SHA256SUMS; fi)
    [[ -s ${OUT}/SHA256SUMS ]] || return 0
    "${AOSUPD}" sign --key "${KEYS}/release.key" "${OUT}/SHA256SUMS" >/dev/null
    "${AOSUPD}" verify-file --key "${KEYS}/release.pub" "${OUT}/SHA256SUMS"
    "${AOSUPD}" key-info --key "${KEYS}/release.pub" > "${OUT}/${ASIMAOS_ID}-release-key.txt"
    sed -n '/BEGIN/,/END/p' "${OUT}/${ASIMAOS_ID}-release-key.txt" > "${OUT}/${ASIMAOS_ID}-release-key.pem"
    # The release facts belong to the build, not to the builder's configuration after it. The
    # release tools read this file, so choosing an older build cannot give it today's release name
    # or Arch snapshot.
    local channel="${ASIMAOS_CHANNEL:-$(tr '[:upper:]' '[:lower:]' <<<"${ASIMAOS_RELEASE%% *}")}"
    cat > "${OUT}/${ASIMAOS_ID}-${DV}-release.info" <<EOF
version=${DV}
product_id=${ASIMAOS_ID}
channel=${channel}
name=${ASIMAOS_RELEASE}
archive_date=${ASIMAOS_ARCHIVE_DATE//\//-}
EOF
    grep Fingerprint "${OUT}/${ASIMAOS_ID}-release-key.txt"
}

# A kernel module (.ko.zst) signed with this build's Secure Boot key, in sign-file's format: the
# module, a detached PKCS#7 signature, struct module_signature, the magic. Modules signed so load
# wherever the kernel trusts this key, under lockdown too.
sign_module() {
    local ko=$1 tmp len
    tmp=$(mktemp -d)
    zstd -dq "${ko}" -o "${tmp}/m.ko"
    if tail -c 28 "${tmp}/m.ko" | grep -q 'Module signature appended'; then
        rm -rf "${tmp}"; return 0                  # already signed (stage run again)
    fi
    openssl cms -sign -in "${tmp}/m.ko" -signer "${SB_CERT}" -inkey "${SB_KEY}" -binary -noattr -nocerts \
        -nosmimecap -md sha256 -outform DER -out "${tmp}/sig"
    len=$(stat -c %s "${tmp}/sig")
    {
        cat "${tmp}/m.ko" "${tmp}/sig"
        printf '\0\0\2\0\0\0\0\0'                 # algo, hash, id_type = PKEY_ID_PKCS7, lengths, pad
        printf "\\x$(printf %02x $((len >> 24 & 255)))\\x$(printf %02x $((len >> 16 & 255)))"
        printf "\\x$(printf %02x $((len >> 8 & 255)))\\x$(printf %02x $((len & 255)))"
        printf '~Module signature appended~\n'
    } > "${tmp}/signed.ko"
    zstd -q -19 -f "${tmp}/signed.ko" -o "${ko}"
    rm -rf "${tmp}"
}

# Updates have no age limit (D52): an update file and the USB stick's repair install on every
# version since the first public release (MIN_FROM, ASIMAOS_FIRST_VERSION) and carry every
# migration step newer than that, up to this version (builder/migrations/<version>-<name>.sh).
# Sets MIN_FROM and STEPS (the files, in no particular order: the system sorts them).
# Order: plain numeric tuples. Earlier YYYY.MM.DD.N builds sort before YYYY.MM.N (from 2027).
version_newer() {
    [[ $1 != "$2" ]] || return 1
    python3 - "$1" "$2" <<'PY'
import sys
def key(v):
    try:
        return tuple(int(x) for x in v.split('.'))
    except ValueError:
        sys.exit(2)
sys.exit(0 if key(sys.argv[1]) > key(sys.argv[2]) else 1)
PY
}
migration_steps() {
    local f n sv
    MIN_FROM="${ASIMAOS_FIRST_VERSION}"
    STEPS=()
    for f in "${WORK}"/builder/migrations/*.sh; do
        [[ -e ${f} ]] || continue
        n=${f##*/}
        [[ ${n} =~ ^([0-9]+(\.[0-9]+){1,5})-[A-Za-z0-9._+-]+\.sh$ ]] \
            || die "a migration step's name must be <version>-<name>.sh: ${n}"
        sv=${BASH_REMATCH[1]}
        if version_newer "${sv}" "${MIN_FROM}" && ! version_newer "${sv}" "${V}"; then
            STEPS+=("${f}")
        fi
    done
}

mkdir -p "${BUILD}" "${OUT}"
