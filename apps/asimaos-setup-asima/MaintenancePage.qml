pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Asima.Ui

// The apps that keep this computer looked after (asimaos-official, 11 December 2026): backups (Asima OS
// keeps snapshots of your files; backups to another drive are Pika Backup's, D69), live readings,
// Flatpak apps' permissions and leftovers, the disk's use and the firmware; and what this computer's
// own hardware asks for (a camera, RGB lights), suggested first, with the reason.
DPage {
    id: page
    title: qsTr("Maintenance")
    subtitle: qsTr("Apps that keep this computer looked after. Asima OS checks and repairs itself and keeps snapshots of your files; these do what it leaves to apps.")

    readonly property var apps: (Setup.apps || []).filter(a => a.page === "maintenance")
    readonly property var suggested: page.apps.filter(a => !!a.reason)
    readonly property var everyone: page.apps.filter(a => !a.needs)
    readonly property var notHere: page.apps.filter(a => !!a.needs && !a.reason)

    Card {
        visible: page.suggested.length > 0
        Layout.fillWidth: true
        title: qsTr("Suggested for this computer")
        subtitle: qsTr("Because of what's in it or connected to it.")
        icon: "computer"
        tone: "accent"
        spacing: 0
        Repeater {
            model: page.suggested
            delegate: AppRow {
                required property var modelData
                required property int index
                Layout.fillWidth: true
                app: Object.assign({}, modelData, { summary: modelData.summary + " · " + modelData.reason })
                last: index === page.suggested.length - 1
            }
        }
    }

    Card {
        Layout.fillWidth: true
        title: qsTr("For every computer")
        subtitle: qsTr("Backups first: they keep your files when a drive fails, which snapshots can't.")
        icon: "preferences-system"
        spacing: 0
        Repeater {
            model: page.everyone
            delegate: AppRow {
                required property var modelData
                required property int index
                Layout.fillWidth: true
                app: modelData
                last: index === page.everyone.length - 1
            }
        }
    }

    Card {
        visible: page.notHere.length > 0
        Layout.fillWidth: true
        title: qsTr("For hardware this computer doesn't have now")
        subtitle: qsTr("Here for when you connect some.")
        icon: "view-more-symbolic"
        spacing: 0
        Repeater {
            model: page.notHere
            delegate: AppRow {
                required property var modelData
                required property int index
                Layout.fillWidth: true
                app: modelData
                last: index === page.notHere.length - 1
            }
        }
    }

    Card {
        Layout.fillWidth: true
        title: qsTr("Asima OS's own care")
        subtitle: qsTr("Health checks, versions, snapshots of your files, the disk and security are in Asima OS Manager.")
        icon: "preferences-system"
        actions: [ DButton { text: qsTr("Open Asima OS Manager"); variant: "secondary"; onClicked: Setup.openManager("health") } ]
    }
}
