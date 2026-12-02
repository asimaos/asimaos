pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

// The About page of every Asima OS app (Stable 1.12): the app and its version, the system it runs on,
// its licence and where to find more. Links open in the browser: the app itself never goes online
// (D2). Shown from the "About" entry at the bottom of the Sidebar.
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

    Card {
        Layout.fillWidth: true
        title: qsTr("More")
        subtitle: qsTr("These open in your browser.")

        Repeater {
            model: [
                { title: qsTr("Website"), subtitle: "asimaos.pages.dev", url: "https://asimaos.pages.dev/" },
                { title: qsTr("Guides"), subtitle: qsTr("How to install, update and repair"), url: "https://asimaos.pages.dev/guides/" },
                { title: qsTr("Source code"), subtitle: "github.com/asimaos/asimaos", url: "https://github.com/asimaos/asimaos" },
                { title: qsTr("Credits"), subtitle: qsTr("Everyone whose work Asima OS builds on"), url: "https://asimaos.pages.dev/credits/" }
            ]
            delegate: ListRow {
                id: linkRow
                required property var modelData
                required property int index
                title: linkRow.modelData.title
                subtitle: linkRow.modelData.subtitle
                separator: linkRow.index < 3
                DButton {
                    text: qsTr("Open")
                    iconName: "external-link"
                    Accessible.name: qsTr("Open %1 in the browser").arg(linkRow.modelData.title)
                    onClicked: Qt.openUrlExternally(linkRow.modelData.url)
                }
            }
        }
    }
}
