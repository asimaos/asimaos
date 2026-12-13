# Asima OS's desktop: KDE Plasma (D4). The shared build stages call this edition's part here
# (asimaos-shared/builder/common.sh reads it): the login screen's unit (stage 30's test build breaks
# it on purpose) and desktop_system (stage 15), the desktop's own defaults. The function's body is
# not indented: its here-documents must start at the line's beginning.
ASIMAOS_LOGIN_UNIT="plasmalogin.service"

desktop_system() {
step "The desktop: KDE Plasma's login screen, lock screen and file indexing"
# Plasma's login manager (D11) starts with the system.
with_root_mounts chroot "${ROOT}" systemctl enable plasmalogin.service
# Plasma's lock screen offers Face and Fingerprint next to the password (a button each, which
# starts the camera or the reader only when tapped) when these keys say so. Off for everyone here:
# each person's own kscreenlockerrc turns on what they set up, while Asima OS Manager's "Unlocking
# the screen" is on (asimaos-lock-screen-buttons, at every sign-in and after each change; asimaos-official,
# 10 December 2026: never shown when not set up).
install -Dm0644 /dev/stdin "${ROOT}/etc/xdg/kscreenlockerrc" <<'EOF'
[Authenticators]
Face=false
Fingerprint=false
EOF
with_root_mounts chroot "${ROOT}" systemctl --global enable asimaos-lock-screen-buttons.service
# The lock screen in the Asima OS design where it's possible with little upkeep (D4, Stable 1.12):
# KDE's own lock screen, with the Asima OS mark and name at the top. Put in at a fixed place of
# KDE's file; when a Plasma update moved it, the build goes on with KDE's lock screen unchanged and
# says so (the clock, the password field, the Face and Fingerprint buttons are always KDE's).
LOCKUI="${ROOT}/usr/share/plasma/shells/org.kde.plasma.desktop/contents/lockscreen/LockScreenUi.qml"
if grep -q 'id: asimaosMark' "${LOCKUI}" 2>/dev/null; then
    echo "  the lock screen shows the Asima OS mark (already put in: stage run again)"
elif [[ -f ${LOCKUI} ]] && [[ $(grep -c '^        ListModel {$' "${LOCKUI}") == 1 ]] && grep -q '^            id: users$' "${LOCKUI}"; then
    python3 - "${LOCKUI}" <<'PY'
import re, sys
path = sys.argv[1]
mark = """        // Asima OS (D4): its mark and name at the top; everything else is KDE's lock screen.
        Row {
            id: asimaosMark
            anchors.top: parent.top
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.topMargin: Kirigami.Units.gridUnit * 2
            spacing: Kirigami.Units.smallSpacing
            Image {
                anchors.verticalCenter: parent.verticalCenter
                source: "file:///usr/share/icons/hicolor/scalable/apps/asimaos.svg"
                sourceSize.width: Kirigami.Units.iconSizes.medium
                sourceSize.height: Kirigami.Units.iconSizes.medium
            }
            PlasmaComponents3.Label {
                anchors.verticalCenter: parent.verticalCenter
                text: "Asima OS"
                font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.4
                font.weight: Font.DemiBold
            }
        }

"""
text = open(path).read()
text, n = re.subn(r"^(        ListModel \{\n            id: users\n)", lambda m: mark + m.group(1), text, count=1, flags=re.M)
if n:
    open(path, "w").write(text)
PY
    grep -q 'id: asimaosMark' "${LOCKUI}" && echo "  the lock screen shows the Asima OS mark" \
        || echo "  WARNING: the Asima OS mark could not be put on the lock screen (KDE's file changed)" >&2
else
    echo "  WARNING: KDE's lock screen changed: it stays as KDE ships it, without the Asima OS mark" >&2
fi
# Baloo indexes file names only, never contents (docs/architecture.md §10).
install -Dm0644 /dev/stdin "${ROOT}/etc/xdg/baloofilerc" <<'EOF'
[Basic Settings]
Indexing-Enabled=false
EOF
}
