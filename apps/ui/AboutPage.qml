pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

// The About page of every Asima OS app: the app and its version, the system it runs on and its
// licence. No web links: a version may be used for years and addresses change. Among the OS apps
// only Asima Setup (online set-ups) and Asima App Center (sources) have online set-ups or links;
// Asima Hub is the separate online Flatpak (the gaming service's driver fetch is not a link). Shown from the "About" entry at the bottom of the Sidebar.
DPage {
    id: about
    property string appName
    property string appIcon: ""
    property string summary

    title: qsTr("About")
    subtitle: about.summary

    Card {
        Layout.fillWidth: true

        RowLayout {
            Layout.fillWidth: true
            spacing: 18

            AsimaMark { size: 64; icon: about.appIcon }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4
                UiText { text: about.appName; variant: "title"; Layout.fillWidth: true; elide: Text.ElideRight }
                UiText { text: qsTr("Version %1").arg(Qt.application.version); tone: "muted" }
                UiText {
                    text: qsTr("Made by the Asima OS team. Free software under the GNU General Public License, version 3 or later.")
                    variant: "caption"
                    tone: "muted"
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }
            }
        }
    }

    Card {
        Layout.fillWidth: true
        title: qsTr("This computer")

        ListRow { title: qsTr("System"); value: OsInfo.name }
        ListRow { title: qsTr("Release"); value: OsInfo.release.length > 0 ? OsInfo.release : "—" }
        ListRow { title: qsTr("Version"); value: OsInfo.build.length > 0 ? OsInfo.build : "—"; separator: false }
    }
}
