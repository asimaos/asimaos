#!/usr/bin/bash
# The lock screen's Face and Fingerprint buttons show only for what a person set up (asimaos-official,
# 10 December 2026). Up to 2026.12.02.1 (Stable 1.12) they were on for everyone in
# /etc/xdg/kscreenlockerrc, and Asima OS Manager's "Unlocking the screen" rewrote that file, so a computer
# whose switch was used keeps its own copy, with the buttons on. This step turns them off there: each
# person's own kscreenlockerrc now turns on what they set up (asimaos-lock-screen-buttons, at every
# sign-in). The version before keeps working: its buttons then stay hidden, and the password unlocks.
set -uo pipefail
log() { echo "lock-screen-buttons: $*"; }

CONF=/etc/xdg/kscreenlockerrc
[[ -f ${CONF} ]] || { log "no ${CONF}: nothing to do"; exit 0; }
tmp="${CONF}.asimaos-new"
if ! gawk '/^\[/ { group = $0 } group == "[Authenticators]" && /^(Face|Fingerprint)=true$/ { sub(/=true$/, "=false") } { print }' \
        "${CONF}" > "${tmp}"; then
    rm -f "${tmp}"
    # Never stop the start over it: the buttons only show; the password unlocks either way.
    log "${CONF} could not be read: left as it is"
elif cmp -s "${tmp}" "${CONF}"; then
    rm -f "${tmp}"
    log "the buttons are already off for everyone"
elif chmod 0644 "${tmp}" && mv -f "${tmp}" "${CONF}"; then
    log "the lock screen's buttons are off for everyone; each person's own settings turn theirs on"
else
    rm -f "${tmp}"
    log "${CONF} could not be changed: left as it is"
fi
exit 0
