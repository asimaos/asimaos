pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as B
import Asima.Ui

// One kind of apps from Flathub (asimaos-official, 11 December 2026: gaming, development, AI, office,
// kids), each with Get or Open; a page adds its own set-ups below (Gaming: Windows programs;
// Development: the developer tools, containers and virtual machines).
DPage {
    id: page
    // The window, for the set-ups a page adds below (navigate()).
    readonly property var win: B.ApplicationWindow.window
    property string pageKey
    property string listTitle: qsTr("Apps")
    property string listIcon: "view-list-icons"

    readonly property var apps: (Setup.apps || []).filter(a => a.page === page.pageKey)
    readonly property int got: page.apps.filter(a => !!a.installed).length

    Card {
        Layout.fillWidth: true
        title: page.listTitle
        subtitle: qsTr("From Flathub, for everyone on this computer: %1 of %2 installed.").arg(page.got).arg(page.apps.length)
        icon: page.listIcon
        spacing: 0
        Repeater {
            model: page.apps
            delegate: AppRow {
                required property var modelData
                required property int index
                Layout.fillWidth: true
                app: modelData
                last: index === page.apps.length - 1
            }
        }
    }
}
