#!/usr/bin/env bash
# Asima OS Manager's system pages (the real GUI, system mode; Asima Maintenance's before D69) against
# asimaos-maintenanced on a private bus: the GUI shows the service's status (the versions in the start menu too), takes a snapshot through
# it, and the pages render.
set -uo pipefail
APP=${1:-build/apps/asimaos-manager/asimaos-manager}
SVC_BIN=${2:-build/services/release/asimaos-maintenanced}
OUT=${3:-build/gui-e2e}
T=$(mktemp -d); ROOT=$T/root
mkdir -p "$OUT" "$ROOT/usr/lib" "$ROOT/etc/asimaos" "$ROOT/run/initramfs/data/flags" "$ROOT/pool/@home/asha" "$ROOT/home"
echo 'IMAGE_VERSION=2026.11.15.1' > "$ROOT/usr/lib/os-release"
echo "notes of asha" > "$ROOT/pool/@home/asha/notes.txt"
# The start menu (Versions page): 2026.11.15.1 current, 2026.11.01.2 its backup.
AOSUPD=$(dirname "$SVC_BIN")/aosupd ESP=$ROOT/boot SLOTS=$ROOT/run/initramfs/slots
mkdir -p "$SLOTS" "$ESP/EFI/Asima"
for v in 2026.11.01.2 2026.11.15.1; do
    echo "usr $v" > "$SLOTS/usr_$v.erofs"; echo "v $v" > "$SLOTS/verity_$v.img"; echo "uki $v" > "$ESP/EFI/Asima/asimaos_$v.efi"
    "$AOSUPD" boot promote --esp "$ESP" --version "$v" >/dev/null
    f=$(ls "$ESP/loader/entries" | grep '^asimaos-current'); [[ $f == asimaos-current.conf ]] || mv "$ESP/loader/entries/$f" "$ESP/loader/entries/asimaos-current.conf"
done
fails=0
check() { if eval "$2"; then echo "  ok    $1"; else echo "  FAIL  $1"; fails=$((fails + 1)); fi; }

export DBUS_SESSION_BUS_ADDRESS=$(dbus-daemon --session --fork --print-address) ASIMAOS_SERVICES_BUS=session
"$SVC_BIN" --session --root "$ROOT" & SVC=$!
sleep 0.5
busctl --user call io.github.asimaos.Maintenance1 /io/github/asimaos/Maintenance1 io.github.asimaos.Maintenance1 SnapshotNow >/dev/null
export XDG_RUNTIME_DIR=/tmp/xdg-mt && mkdir -p -m 0700 "$XDG_RUNTIME_DIR"
export LIBGL_ALWAYS_SOFTWARE=1 QT_QPA_PLATFORM=xcb DISPLAY=:94
Xvfb :94 -screen 0 1920x1200x24 -nolisten tcp >/dev/null 2>&1 & X=$!
sleep 1
run() { "$APP" --theme light --size 1320x860 "$@" 2>&1 | grep -vE 'propagateSizeHints|XDG_RUNTIME' || true; }
run --page overview --screenshot "$OUT/maintenance-overview.png"
check "screenshot of the overview with the service's status" '[[ -s $OUT/maintenance-overview.png ]]'
run --page snapshots --screenshot "$OUT/maintenance-snapshots.png"
check "screenshot of the snapshot the service took"           '[[ -s $OUT/maintenance-snapshots.png && -d $(ls -d $ROOT/pool/@snapshots/home/* | head -n1) ]]'
run --page versions --screenshot "$OUT/maintenance-versions.png"
check "screenshot of the versions in the start menu"            '[[ -s $OUT/maintenance-versions.png ]]'
run --page security --screenshot "$OUT/maintenance-security.png"
check "screenshot of the security page"                       '[[ -s $OUT/maintenance-security.png ]]'
kill $X $SVC 2>/dev/null
rm -rf "$T"
echo "Asima OS Manager (system pages) + service: $([[ $fails -eq 0 ]] && echo 'all checks passed' || echo "$fails check(s) failed")"
exit $(( fails > 0 ))
