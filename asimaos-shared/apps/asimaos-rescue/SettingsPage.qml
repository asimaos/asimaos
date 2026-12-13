pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as B
import Asima.Ui

// The settings and accounts (/etc's changes) as a snapshot kept them (the disk guard's fifth layer,
// D73): a broken /etc, a deleted /etc/pam.d or a damaged account file is mended here, without the USB
// stick. Today's files and settings are kept as a snapshot first; your files themselves don't change.
DPage {
    id: page
    title: qsTr("Bring back the settings and accounts")
    subtitle: qsTr("The system's settings and the accounts go back to how they were at the snapshot: for when signing in or starting stopped working after a change. Your files stay as they are; today's settings are kept as a snapshot first.")

    readonly property var win: B.ApplicationWindow.window
    property string chosen: Backend.settingsSnapshots.length > 0 ? Backend.settingsSnapshots[0].id : ""
    readonly property var current: Backend.settingsSnapshots.find(s => s.id === page.chosen) || null

    ColumnLayout {
        Layout.fillWidth: true
        spacing: 10
        Repeater {
            model: Backend.settingsSnapshots
            delegate: SelectCard {
                required property var modelData
                required property int index
                Layout.fillWidth: true
                iconName: modelData.kind === "update" ? "download" : "configure"
                title: modelData.title
                subtitle: modelData.kind === "update" ? qsTr("Taken before an update") : qsTr("Taken with the snapshot of your files")
                selected: page.chosen === modelData.id
                focus: index === 0
                activeFocusOnTab: true
                onToggled: page.chosen = modelData.id
            }
        }
        UiText {
            visible: Backend.settingsSnapshots.length === 0
            text: qsTr("There are no snapshots of the settings on this disk.")
            tone: "muted"
        }
    }

    RowLayout {
        spacing: 12
        DButton {
            text: qsTr("Bring them back")
            variant: "primary"
            iconName: "configure"
            enabled: page.current !== null
            onClicked: page.win.confirm({
                title: qsTr("Bring back the settings and accounts from %1?").arg(page.current.title),
                text: qsTr("Every setting and account goes back to that moment, so a password changed since then is the old one again. Your files don't change. Today's settings are saved as a snapshot first."),
                icon: "configure", confirmText: qsTr("Bring them back")
            }, () => page.win.run("restore-settings", { snapshot: page.chosen }))
        }
    }
}
