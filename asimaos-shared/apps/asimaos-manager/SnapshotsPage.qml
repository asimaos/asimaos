pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as B
import QtQuick.Dialogs
import Asima.Ui

DPage {
    id: page
    title: qsTr("Snapshots")
    subtitle: qsTr("Snapshots undo mistakes on this disk: your files, and the computer's settings and accounts, as they were.")

    readonly property var b: Maintenance.snapshotInfo
    readonly property var win: B.ApplicationWindow.window
    readonly property string scheduleText: ({
        "daily": qsTr("Your files and settings, every night"),
        "weekly": qsTr("Your files and settings, every week"),
        "monthly": qsTr("Your files and settings, every month"),
        "off": qsTr("Only when you take one")
    })[page.b.snapshotSchedule || "daily"]

    // ── Snapshots ────────────────────────────────────────────────────────────
    GridLayout {
        Layout.fillWidth: true
        columns: page.contentWidth > 820 ? 3 : 1
        columnSpacing: 20
        rowSpacing: 20

        StatTile {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            iconName: "view-calendar"
            iconTone: "info"
            label: qsTr("Snapshots")
            value: qsTr("%1 kept").arg(page.b.snapshotsDaily || 0)
            caption: page.scheduleText
        }
        StatTile {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            iconName: "download"
            label: qsTr("Before updates")
            value: qsTr("%1 kept").arg(page.b.snapshotsUpdate || 0)
            caption: qsTr("Taken right before each update")
        }
        StatTile {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            iconName: "drive-harddisk-symbolic"
            iconTone: "ok"
            label: qsTr("Space used")
            value: (page.b.snapshotsSize || 0) >= 0 ? Theme.bytes(page.b.snapshotsSize || 0) : qsTr("Shared")
            caption: qsTr("Fewer are kept when space runs low")
        }
    }

    Card {
        Layout.fillWidth: true
        title: qsTr("Snapshots of your files")
        subtitle: qsTr("Copy files or a folder back from a snapshot, exactly as they were. What is there now stays: the copy's name says the snapshot's date.")
        icon: "view-history"
        spacing: 0
        actions: [
            DButton {
                text: qsTr("Snapshot now")
                variant: "ghost"
                iconName: "camera-photo"
                onClicked: Maintenance.snapshotNow()
            },
            // Frees the space old snapshots hold: the newest of your files and the set from
            // before the newest update stay.
            DButton {
                visible: Maintenance.snapshots.length > 1
                text: qsTr("Clean up…")
                variant: "ghost"
                iconName: "edit-clear-history"
                onClicked: page.win.confirm({
                    title: qsTr("Delete the old snapshots?"),
                    text: qsTr("Only the newest snapshot of your files and the one from before the newest update stay. The others are deleted for good, and the space they hold is free again."),
                    icon: "edit-clear-history", tone: "warn", confirmText: qsTr("Clean up")
                }, () => Maintenance.cleanUpSnapshots())
            },
            DButton {
                text: qsTr("Open in %1").arg(OsInfo.fileManagerName)
                iconName: "folder-open"
                onClicked: Maintenance.openSnapshots()
            }
        ]

        Repeater {
            model: Maintenance.snapshots
            delegate: ListRow {
                id: snapshotRow
                required property var modelData
                required property int index
                Layout.fillWidth: true
                iconName: modelData.kind === "update" ? "download" : "view-calendar"
                iconTone: modelData.kind === "update" ? "accent" : "info"
                title: modelData.label
                subtitle: (modelData.size >= 0 ? modelData.when + " · " + Theme.bytes(modelData.size) : modelData.when)
                          + (modelData.keep ? " · " + qsTr("kept until the next update") : "")
                value: modelData.kind === "update" ? qsTr("Before update") : qsTr("Daily")
                tone: modelData.kind === "update" ? "accent" : "neutral"
                separator: index < Maintenance.snapshots.length - 1
                // Single files or a folder back (Stable 1.12): picked in the snapshot, copied to
                // their place; what is there now stays.
                DButton {
                    visible: !!snapshotRow.modelData.folder
                    text: qsTr("Files…")
                    variant: "ghost"
                    iconName: "document-revert"
                    onClicked: {
                        restoreFiles.currentFolder = "file://" + snapshotRow.modelData.folder
                        restoreFiles.open()
                    }
                }
                DButton {
                    visible: !!snapshotRow.modelData.folder
                    text: qsTr("Folder…")
                    variant: "ghost"
                    onClicked: {
                        restoreFolder.currentFolder = "file://" + snapshotRow.modelData.folder
                        restoreFolder.open()
                    }
                }
                // The set from before the newest update stays: going back after a failed start
                // needs it.
                DButton {
                    visible: !!snapshotRow.modelData.id && !snapshotRow.modelData.keep
                    text: qsTr("Delete")
                    variant: "ghost"
                    iconName: "edit-delete"
                    onClicked: page.win.confirm({
                        title: qsTr("Delete this snapshot?"),
                        text: snapshotRow.modelData.kind === "update"
                              ? qsTr("The snapshot from before the update to %1 is deleted for good. Your files and the system stay as they are now.").arg(snapshotRow.modelData.id.split("/")[1])
                              : qsTr("The snapshot of %1 is deleted for good, with the settings kept with it. Your files stay as they are now.").arg(snapshotRow.modelData.when),
                        icon: "edit-delete", tone: "warn", confirmText: qsTr("Delete")
                    }, () => Maintenance.deleteSnapshot(snapshotRow.modelData.id))
                }
            }
        }
        FileDialog {
            id: restoreFiles
            title: qsTr("Files to copy back from the snapshot")
            fileMode: FileDialog.OpenFiles
            acceptLabel: qsTr("Copy back")
            onAccepted: Maintenance.restoreFromSnapshot(selectedFiles)
        }
        FolderDialog {
            id: restoreFolder
            title: qsTr("A folder to copy back from the snapshot")
            acceptLabel: qsTr("Copy back")
            onAccepted: Maintenance.restoreFromSnapshot([selectedFolder])
        }
        UiText {
            visible: Maintenance.snapshots.length === 0
            text: qsTr("No snapshots yet. The first one is taken tonight.")
            tone: "muted"
        }
    }

    // How often snapshots are taken by themselves (the newest 14 are kept).
    Card {
        Layout.fillWidth: true
        title: qsTr("Automatic snapshots")
        subtitle: qsTr("A snapshot keeps your files and the computer's settings and accounts as they were. The newest 14 are kept.")
        icon: "clock"
        ChoiceChips {
            options: [{ id: "daily", title: qsTr("Every day") }, { id: "weekly", title: qsTr("Every week") },
                      { id: "monthly", title: qsTr("Every month") }, { id: "off", title: qsTr("Off") }]
            current: page.b.snapshotSchedule || "daily"
            onPicked: id => Maintenance.setSnapshotSchedule(id)
        }
    }

    InfoBanner {
        Layout.fillWidth: true
        tone: "warn"
        title: qsTr("Snapshots are not a backup")
        text: qsTr("They live on the same disk, and a factory reset deletes them. Pika Backup keeps copies of your files on another drive or a server: get it in Setup Asima.")
        DButton { text: qsTr("Open Setup Asima"); variant: "secondary"; onClicked: Maintenance.openApp("asimaos-setup-asima --page maintenance") }
    }
}
