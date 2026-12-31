#!/usr/bin/bash
# Root is locked on Asima OS (D24): the administrator is the account made at the first start.
# Versions up to 2026.12.02.1 (Stable 1.12) shipped root with the build's test password in the
# /etc every installation and factory reset starts from, so computers set up with them still have
# it. This step locks root on them again. A root password someone set on purpose is left alone:
# root is locked only while its password is still that test password, or empty.
set -uo pipefail
log() { echo "lock-root: $*"; }

SHADOW=/etc/shadow
TEST_PASSWORD=asimaos
[[ -f ${SHADOW} ]] || { log "no ${SHADOW}: nothing to do"; exit 0; }
hash=$(awk -F: '$1 == "root" { print $2; exit }' "${SHADOW}")

case ${hash} in
    '!'* | '*') log "root is already locked"; exit 0 ;;
    '') matches=yes ;;
    *)
        # The password is compared with the system's own crypt() (libxcrypt), whatever method made
        # the hash; python3 is in every version since the first public release.
        matches=$(python3 - "${hash}" "${TEST_PASSWORD}" <<'PY' 2>/dev/null || echo unknown
import ctypes, ctypes.util, sys
lib = ctypes.CDLL(ctypes.util.find_library("crypt") or "libcrypt.so.2")
lib.crypt.restype = ctypes.c_char_p
lib.crypt.argtypes = [ctypes.c_char_p, ctypes.c_char_p]
stored = sys.argv[1].encode()
print("yes" if lib.crypt(sys.argv[2].encode(), stored) == stored else "no")
PY
        ) ;;
esac

case ${matches} in
    yes)
        if usermod -p '!*' root && grep -q '^root:!' "${SHADOW}"; then
            log "root had the build's test password (or none): it is locked now"
        else
            # Never stop the start over it: the update stays, and Asima OS Manager can still be used.
            log "root could not be locked; lock it by hand: sudo usermod -p '!*' root"
        fi ;;
    no) log "root has a password someone set on purpose: left as it is" ;;
    *) log "root's password could not be checked: left as it is" ;;
esac
exit 0
