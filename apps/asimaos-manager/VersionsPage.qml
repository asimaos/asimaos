pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Dialogs
import QtQuick.Controls.Basic as B
import Asima.Ui

// The versions in the start menu (moved from Asima Updater in Stable 1.12): the current one and a
// backup to go back to, with Asima Rescue in the person's order. A version that didn't finish
// starting keeps its place and the next entry starts until the person chooses (D58).
DPage {
    id: page
    title: qsTr("Versions")
    subtitle: qsTr("The start menu keeps two versions, the current one and a backup, so you can always go back.")

    readonly property var win: B.ApplicationWindow.window
    readonly property var menu: Maintenance.startMenu
    readonly property var unfinished: menu.unfinished || null
    readonly property var backupVersion: (Maintenance.versions || []).find(v => v.role === "backup") || null
    function shown(v) { return OsInfo.displayVersion(v || "") }

    // D58: the new version used up its tries; nothing moved, the person chooses.
    InfoBanner {
        visible: !!page.unfinished
        Layout.fillWidth: true
        tone: "warn"
        title: qsTr("Asima OS %1 didn't finish starting").arg(page.shown(page.unfinished ? page.unfinished.version : ""))
        text: qsTr("It didn't finish starting %n time(s), so your computer started the version before it, %1, and keeps starting it. Nothing in the start menu moved. Try the new version again, or keep the one you are using: the other one is then removed with the next update.", "",
                   page.unfinished ? page.unfinished.tries : 0).arg(page.shown(page.menu.running || ""))
        DButton {
            text: qsTr("Keep this one")
            variant: "primary"
            iconName: "dialog-ok"
            onClicked: page.win.confirm({
                title: qsTr("Keep %1?").arg(page.shown(page.menu.running)),
                text: qsTr("%1 becomes the current version again; %2 stays in the start menu as a failed update until the next update. Your files, apps and settings are not touched.")
                      .arg(page.shown(page.menu.running)).arg(page.shown(page.unfinished.version)),
                confirmText: qsTr("Keep this one"),
                icon: "dialog-ok"
            }, () => Maintenance.makeVersionCurrent(page.menu.running))
        }
        DButton {
            text: qsTr("Try it again")
            variant: "secondary"
            iconName: "view-refresh"
            onClicked: page.win.confirm({
                title: qsTr("Try %1 again?").arg(page.shown(page.unfinished.version)),
                text: qsTr("It gets five new tries from the next start. If it doesn't finish starting again, your computer starts %1 by itself.")
                      .arg(page.shown(page.menu.running)),
                confirmText: qsTr("Try again"),
                icon: "view-refresh"
            }, () => Maintenance.makeVersionCurrent(page.unfinished.version))
        }
    }

    // The update that didn't start had changed the system; it goes back at the next start.
    InfoBanner {
        visible: !!page.menu.settingsRollback
        Layout.fillWidth: true
        tone: "info"
        title: qsTr("Settings go back at the next start")
        text: qsTr("The update to %1 didn't finish starting and had changed system settings. At the next start they go back to how they were before it, unless you try it again first. Your files are not touched.").arg(page.shown(page.menu.settingsRollback || ""))
    }

    // The sign-in safety net: the desktop kept failing since an update.
    InfoBanner {
        visible: !!page.win.trouble
        Layout.fillWidth: true
        tone: "warn"
        title: qsTr("The desktop kept failing since the update to %1").arg(page.shown(page.win.trouble))
        text: page.backupVersion
              ? qsTr("Go back to %1 to keep working. Your files, apps and settings are not touched, and the update can be tried again later.").arg(page.shown(page.backupVersion.version))
              : qsTr("There is no other version to go back to. Asima Rescue (in the start menu) can reinstall Asima OS from a USB stick.")
        DButton {
            visible: !!page.backupVersion
            text: qsTr("Go back to %1").arg(page.backupVersion ? page.shown(page.backupVersion.version) : "")
            variant: "primary"
            iconName: "edit-undo"
            onClicked: page.win.confirm({
                title: qsTr("Go back to %1?").arg(page.shown(page.backupVersion.version)),
                text: qsTr("%1 becomes the current version and starts from the next start. Restart afterwards.").arg(page.shown(page.backupVersion.version)),
                confirmText: qsTr("Go back"),
                icon: "edit-undo"
            }, () => Maintenance.makeVersionCurrent(page.backupVersion.version))
        }
    }

    InfoBanner {
        Layout.fillWidth: true
        tone: "info"
        title: qsTr("Automatic safety net")
        text: qsTr("If a new version doesn't finish starting five times in a row, your computer starts the backup by itself; turning it off while the passphrase is asked doesn't count. Nothing in the start menu moves: you choose here whether to try the new version again or keep the backup. Going back never touches your files.")
    }

    UiText {
        visible: (Maintenance.versions || []).length === 0
        text: qsTr("The versions are shown by Asima OS Manager's service, which isn't available on this computer.")
        tone: "muted"
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
    }

    GridLayout {
        Layout.fillWidth: true
        columns: page.contentWidth > 800 ? 2 : 1
        columnSpacing: 20
        rowSpacing: 20

        Repeater {
            model: Maintenance.versions
            delegate: Card {
                id: versionCard
                required property var modelData
                readonly property bool running: modelData.role === "running"
                readonly property bool next: modelData.role === "next"     // installed, starts after a restart
                readonly property bool backup: modelData.role === "backup"
                readonly property bool unfinished: modelData.role === "unfinished"
                readonly property bool failed: modelData.role === "failed"
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: 1
                title: running ? qsTr("Running now")
                       : next ? (modelData.fresh ? qsTr("New version") : modelData.menuRole === "current" ? qsTr("Current version") : qsTr("Backup version"))
                       : backup ? qsTr("Backup version") : unfinished ? qsTr("New version")
                       : failed ? qsTr("Didn't start") : qsTr("Older version")
                icon: running ? "system-run" : next ? "download" : (failed || unfinished) ? "dialog-error" : "edit-undo"
                tone: running ? "ok" : next ? "accent" : (failed || unfinished) ? "error" : "info"
                actions: [
                    StatusPill {
                        visible: !!versionCard.modelData.menuTitle
                        text: qsTr("Start menu: %1").arg(versionCard.modelData.menuTitle || "")
                        tone: "neutral"
                    },
                    StatusPill { text: versionCard.modelData.statusText; tone: versionCard.modelData.tone }
                ]

                UiText {
                    text: page.shown(versionCard.modelData.version)
                    variant: "display"
                    Layout.topMargin: 2
                }
                UiText {
                    text: versionCard.modelData.detail
                    tone: "muted"
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0
                    ListRow { Layout.fillWidth: true; title: qsTr("Installed"); value: versionCard.modelData.installed || "–" }
                    ListRow { Layout.fillWidth: true; title: qsTr("Size on disk"); value: Theme.bytes(versionCard.modelData.size) }
                    ListRow { Layout.fillWidth: true; title: qsTr("Last start"); value: versionCard.modelData.boot || "–"; separator: false }
                }
                Item { Layout.fillHeight: true }
                DButton {
                    visible: versionCard.next && !!versionCard.modelData.fresh
                    text: qsTr("Restart now")
                    variant: "primary"
                    iconName: "system-reboot"
                    onClicked: Maintenance.restartNow()
                }
                RowLayout {
                    visible: versionCard.backup
                    spacing: 10
                    DButton {
                        text: qsTr("Make it the current version")
                        variant: "primary"
                        iconName: "edit-undo"
                        onClicked: page.win.confirm({
                            title: qsTr("Go back to %1?").arg(page.shown(versionCard.modelData.version)),
                            text: qsTr("%1 becomes the current version and starts from the next start; %2 becomes the backup. Your files, apps and settings are not touched.")
                                  .arg(page.shown(versionCard.modelData.version)).arg(page.shown(page.menu.running)),
                            confirmText: qsTr("Go back"),
                            icon: "edit-undo"
                        }, () => Maintenance.makeVersionCurrent(versionCard.modelData.version))
                    }
                    DButton {
                        text: qsTr("Start it once")
                        variant: "secondary"
                        iconName: "system-reboot"
                        onClicked: Maintenance.startVersionOnce(versionCard.modelData.version)
                    }
                }
                DButton {
                    // Started once from the backup: keep it.
                    visible: !!versionCard.modelData.startedOnce
                    text: qsTr("Keep using this version")
                    variant: "primary"
                    iconName: "dialog-ok"
                    onClicked: Maintenance.makeVersionCurrent(versionCard.modelData.version)
                }
                DButton {
                    visible: versionCard.failed || versionCard.unfinished
                    text: qsTr("Try it again")
                    variant: "secondary"
                    iconName: "view-refresh"
                    onClicked: page.win.confirm({
                        title: qsTr("Try %1 again?").arg(page.shown(versionCard.modelData.version)),
                        text: qsTr("It gets five new tries from the next start. If it doesn't finish starting again, your computer starts %1 by itself.")
                              .arg(page.shown(page.menu.running)),
                        confirmText: qsTr("Try again"),
                        icon: "view-refresh"
                    }, () => Maintenance.makeVersionCurrent(versionCard.modelData.version))
                }
                UiText {
                    visible: versionCard.running
                    text: qsTr("This is the version you are using now.")
                    variant: "small"
                    tone: "subtle"
                }
            }
        }
    }

    // The start menu: hidden unless a key is held at start (Stable 1.12) or shown, as chosen here;
    // Asima OS's own entries in the person's order (2026-12-02), the one on top starting by itself.
    // An update's new version goes first until it has started once (boot.rs).
    Card {
        id: menuCard
        readonly property var order: page.menu.order || ["current", "backup", "rescue"]
        readonly property var rows: order.filter(p => menuCard.present(p))
        // What starts by itself: a current version on trial first; one without tries left is passed
        // over (D58); otherwise the first in the order.
        readonly property string startsFirst: page.menu.currentOnTrial ? "current"
                                      : rows.find(p => !(p === "current" && page.menu.currentSkipped)) || ""
        function versionOf(place) {
            const v = (Maintenance.versions || []).find(x => x.menuRole === place)
            return v ? v.version : ""
        }
        function present(place) { return place === "rescue" ? !!Maintenance.rescueStick.available : versionOf(place) !== "" }
        // Swaps an entry with its neighbour among those shown; one not there (no backup yet) keeps
        // its place in the order.
        function move(place, step) {
            const i = rows.indexOf(place), j = i + step
            if (i < 0 || j < 0 || j >= rows.length)
                return
            const o = order.slice()
            o[o.indexOf(rows[i])] = rows[j]
            o[o.indexOf(rows[j])] = rows[i]
            Maintenance.setStartOrder(o)
        }
        Layout.fillWidth: true
        title: qsTr("The start menu")
        subtitle: (page.menu.shown ? qsTr("Shows for three seconds at every start.")
                                   : qsTr("Hidden: the computer starts straight away. Hold Space while it starts to choose."))
                  + " " + qsTr("The entry on top starts by itself. After an update, the new version goes first until it has started once.")
        icon: "view-list-text"
        tone: "info"
        spacing: 0
        actions: [
            DSwitch {
                checked: !!page.menu.shown
                onToggled: Maintenance.setStartMenuShown(checked)
                Accessible.name: qsTr("Show the start menu at every start")
            }
        ]
        Repeater {
            model: menuCard.rows
            delegate: ListRow {
                id: placeRow
                required property var modelData
                required property int index
                Layout.fillWidth: true
                iconName: modelData === "rescue" ? "tools-wizard" : modelData === "backup" ? "edit-undo" : "system-run"
                title: modelData === "current" ? qsTr("Asima OS %1 (current)").arg(page.shown(menuCard.versionOf("current")))
                       : modelData === "backup" ? qsTr("Asima OS %1 (backup)").arg(page.shown(menuCard.versionOf("backup")))
                       : qsTr("Asima Rescue")
                subtitle: modelData === menuCard.startsFirst ? qsTr("Starts by itself")
                          : modelData === "current" && page.menu.currentSkipped ? qsTr("Didn't finish starting: passed over until you choose above")
                          : ""
                separator: index < menuCard.rows.length - 1
                DButton {
                    text: qsTr("Up")
                    iconName: "go-up"
                    variant: "ghost"
                    enabled: placeRow.index > 0
                    onClicked: menuCard.move(placeRow.modelData, -1)
                }
                DButton {
                    text: qsTr("Down")
                    iconName: "go-down"
                    variant: "ghost"
                    enabled: placeRow.index < menuCard.rows.length - 1
                    onClicked: menuCard.move(placeRow.modelData, 1)
                }
            }
        }
    }

    // An update from or for another Asima OS PC on this network (Stable 1.12, D62).
    Card {
        id: netCard
        readonly property var n: Maintenance.network
        Layout.fillWidth: true
        title: qsTr("Updates on this network")
        subtitle: qsTr("Share an update file with other Asima OS computers here, or get one from them: no internet needed. Asima Updater checks and installs it like any other file.")
        icon: "network-workgroup"
        tone: "info"
        spacing: 0
        actions: [
            DButton {
                text: netCard.n.looking ? qsTr("Looking…") : qsTr("Look on this network")
                variant: "ghost"
                iconName: "view-refresh"
                enabled: !netCard.n.looking && !((netCard.n.downloading ?? -1) >= 0)
                onClicked: Maintenance.findOnNetwork()
            }
        ]
        ListRow {
            Layout.fillWidth: true
            iconName: "document-share"
            title: netCard.n.sharing ? qsTr("Sharing %1 for an hour").arg(netCard.n.sharing) : qsTr("Share an update file")
            subtitle: netCard.n.sharing ? qsTr("Other computers find it under Asima OS Manager → Versions → Updates on this network.")
                                        : qsTr("A file you have (from Asima Hub or a USB stick), for the next hour.")
            separator: (netCard.n.found || []).length > 0
            DButton {
                text: netCard.n.sharing ? qsTr("Stop sharing") : qsTr("Choose file…")
                variant: "ghost"
                onClicked: netCard.n.sharing ? Maintenance.stopSharing() : shareDialog.open()
            }
        }
        Repeater {
            model: netCard.n.found || []
            delegate: ListRow {
                id: shared
                required property var modelData
                required property int index
                Layout.fillWidth: true
                iconName: "computer"
                title: modelData.name
                subtitle: modelData.file
                separator: index < (netCard.n.found || []).length - 1
                DButton {
                    text: qsTr("Get it")
                    variant: "secondary"
                    enabled: !((netCard.n.downloading ?? -1) >= 0)
                    onClicked: Maintenance.getFromNetwork(shared.modelData.url, shared.modelData.file)
                }
            }
        }
        DProgressBar {
            visible: (netCard.n.downloading ?? -1) >= 0
            Layout.fillWidth: true
            Layout.topMargin: 8
            value: Math.max(0, netCard.n.downloading ?? 0)
        }
        UiText {
            visible: Array.isArray(netCard.n.found) && netCard.n.found.length === 0 && !netCard.n.looking
            Layout.fillWidth: true
            Layout.topMargin: 8
            text: qsTr("No computer shares an update right now.")
            tone: "muted"
        }
        FileDialog {
            id: shareDialog
            title: qsTr("An Asima OS update file to share")
            nameFilters: [qsTr("Asima OS updates (*.aosupd)")]
            onAccepted: Maintenance.shareUpdate(selectedFile)
        }
    }

    // Asima Rescue on a USB stick (Stable 1.12): for a computer whose own disk won't start.
    Card {
        id: stickCard
        visible: !!Maintenance.rescueStick.available
        Layout.fillWidth: true
        title: qsTr("Asima Rescue on a USB stick")
        subtitle: qsTr("Asima Rescue is in the start menu. On a USB stick it also helps when this computer's own disk won't start at all. Any stick from 1 GB; everything on it is erased.")
        icon: "drive-removable-media"
        tone: "info"
        spacing: 0
        readonly property var stick: Maintenance.rescueStick
        readonly property var last: stick.last || null
        readonly property bool writing: !!last && last.state === "writing"
        actions: [
            DButton {
                text: stickCard.stick.looking ? qsTr("Looking…") : qsTr("Look for USB sticks")
                variant: "ghost"
                iconName: "view-refresh"
                enabled: !stickCard.stick.looking && !stickCard.writing
                onClicked: Maintenance.findRescueSticks()
            }
        ]
        InfoBanner {
            visible: !!stickCard.last && stickCard.last.state !== "writing"
            Layout.fillWidth: true
            Layout.bottomMargin: 8
            tone: stickCard.last && stickCard.last.state === "done" ? "ok" : "error"
            title: stickCard.last && stickCard.last.state === "done" ? qsTr("The Rescue stick is ready") : qsTr("The Rescue stick couldn't be made")
            text: stickCard.last && stickCard.last.state === "done"
                  ? qsTr("Keep it somewhere safe. To use it, start the computer from it (the firmware's boot menu, often F12, F8 or Esc). On another computer with Secure Boot, the Asima OS key is approved once, as with the installer.")
                  : (stickCard.last ? stickCard.last.error || "" : "")
        }
        Repeater {
            model: stickCard.stick.sticks || []
            delegate: ListRow {
                id: stickRow
                required property var modelData
                required property int index
                Layout.fillWidth: true
                iconName: "drive-removable-media-usb"
                title: modelData.name || modelData.path
                subtitle: modelData.mounted ? qsTr("%1 · open: unmount it in %2 first (keep it plugged in)").arg(Theme.bytes(modelData.size)).arg(OsInfo.fileManagerName)
                                            : Theme.bytes(modelData.size) + " · " + modelData.path
                separator: index < (stickCard.stick.sticks || []).length - 1
                Spinner { visible: stickCard.writing && stickCard.last.device === stickRow.modelData.path }
                DButton {
                    text: qsTr("Make Rescue stick")
                    variant: "secondary"
                    enabled: !stickRow.modelData.mounted && !stickCard.writing
                    onClicked: page.win.confirm({
                        title: qsTr("Erase %1?").arg(stickRow.modelData.name || stickRow.modelData.path),
                        text: qsTr("Everything on this USB stick is deleted, then Asima Rescue is put on it. This takes a minute or two."),
                        confirmText: qsTr("Erase and make"),
                        icon: "edit-delete",
                        tone: "warn"
                    }, () => Maintenance.makeRescueStick(stickRow.modelData.path))
                }
            }
        }
        UiText {
            visible: Array.isArray(stickCard.stick.sticks) && stickCard.stick.sticks.length === 0 && !stickCard.stick.looking
            text: qsTr("No USB stick found. Plug one in and look again.")
            tone: "muted"
        }
    }

    Card {
        Layout.fillWidth: true
        title: qsTr("What going back changes")
        icon: "help-about"
        tone: "info"
        spacing: 0

        ListRow {
            Layout.fillWidth: true
            iconName: "system-run"
            title: qsTr("The system")
            subtitle: qsTr("Programs, drivers and the desktop return to the previous version.")
            value: qsTr("Changes")
            tone: "accent"
        }
        ListRow {
            Layout.fillWidth: true
            iconName: "folder-open"
            title: qsTr("Your files, apps and settings")
            subtitle: qsTr("Documents, Flatpak apps, containers, VMs and your settings stay exactly as they are.")
            value: qsTr("Kept")
            tone: "ok"
        }
        ListRow {
            Layout.fillWidth: true
            iconName: "download"
            title: qsTr("The newer version")
            subtitle: qsTr("Stays installed. You can switch back to it at any time.")
            value: qsTr("Kept")
            tone: "ok"
            separator: false
        }
    }
}
