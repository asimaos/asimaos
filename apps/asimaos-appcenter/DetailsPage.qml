pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as B
import Asima.Ui

// One app in detail (Stable 1.12): Flathub's description, screenshots, licence and sizes, the
// ratings KDE Discover shows (ODRS), and what the app may reach (its Flatpak permissions). The
// permissions are changed in KDE's Flatpak settings (plain KDE).
DPage {
    id: page
    readonly property var d: Backend.details
    readonly property var app: d.item || ({})
    readonly property var win: B.ApplicationWindow.window
    // "install" or "remove" while that waits in the queue or runs.
    readonly property string pendingAction: Backend.pending[(app.kind || "") + ":" + (app.id || "")] || ""
    readonly property bool remoteIcon: /^(https?|file):/.test(d.icon || "")
    title: d.name || ""
    subtitle: d.summary || ""

    headerActions: [
        DButton { text: qsTr("Back"); variant: "ghost"; iconName: "go-previous"; onClicked: Backend.closeDetails() },
        DButton {
            visible: !page.app.installed && !page.app.needsSetup
            text: page.pendingAction === "install" ? qsTr("Installing…") : qsTr("Install")
            variant: "primary"
            enabled: !page.app.missing && page.pendingAction === ""
            onClicked: Backend.install(page.app)
        },
        DButton {
            visible: page.pendingAction !== ""
            text: qsTr("Cancel")
            variant: "ghost"
            iconName: "process-stop"
            onClicked: Backend.cancelPending((page.app.kind || "") + ":" + (page.app.id || ""))
        },
        DButton {
            visible: !!page.app.installed
            text: qsTr("Open")
            variant: "secondary"
            onClicked: Backend.open(page.app)
        },
        DButton {
            visible: !!page.app.installed
            text: page.pendingAction === "remove" ? qsTr("Removing…") : qsTr("Remove")
            variant: "ghost"
            enabled: page.pendingAction === ""
            onClicked: page.win.confirm({
                title: qsTr("Remove %1?").arg(page.d.name),
                text: qsTr("It is uninstalled; your own files stay."),
                icon: "edit-delete", tone: "warn", confirmText: qsTr("Remove")
            }, () => Backend.remove(page.app))
        }
    ]

    Card {
        Layout.fillWidth: true
        RowLayout {
            Layout.fillWidth: true
            spacing: 20
            Item {
                implicitWidth: 72
                implicitHeight: 72
                Image {
                    id: remote
                    visible: page.remoteIcon && status !== Image.Error
                    anchors.fill: parent
                    source: page.remoteIcon ? page.d.icon : ""
                    sourceSize: Qt.size(144, 144)
                    fillMode: Image.PreserveAspectFit
                    asynchronous: true
                }
                Image {
                    visible: !remote.visible
                    anchors.fill: parent
                    sourceSize: Qt.size(144, 144)
                    source: "image://dicon/" + (page.remoteIcon || !page.d.icon ? "application-x-executable" : page.d.icon)
                    fillMode: Image.PreserveAspectFit
                }
            }
            GridLayout {
                Layout.fillWidth: true
                columns: page.contentWidth > 820 ? 4 : 2
                columnSpacing: 24
                rowSpacing: 12
                Repeater {
                    model: [
                        { label: qsTr("Made by"), value: page.d.developer || "" },
                        { label: qsTr("Ratings"), value: page.d.rating && page.d.rating.total > 0
                              ? qsTr("★ %1 · %n rating(s)", "", page.d.rating.total).arg(page.d.rating.average.toFixed(1)) : "" },
                        { label: qsTr("Version"), value: page.d.version || "" },
                        { label: qsTr("Licence"), value: page.d.license || "" },
                        { label: qsTr("Download"), value: page.d.downloadSize > 0 ? Theme.bytes(page.d.downloadSize) : "" },
                        { label: qsTr("On disk"), value: page.d.installedSize > 0 ? Theme.bytes(page.d.installedSize) : "" },
                        { label: qsTr("Kind"), value: page.app.kindTitle || "" }
                    ].filter(f => !!f.value)
                    delegate: ColumnLayout {
                        id: fact
                        required property var modelData
                        spacing: 2
                        UiText { text: fact.modelData.label; variant: "small"; tone: "muted" }
                        UiText { text: fact.modelData.value; font.weight: Font.Medium; Layout.maximumWidth: 260; elide: Text.ElideRight }
                    }
                }
            }
        }
        RowLayout {
            visible: !!page.d.homepage
            DButton { text: qsTr("Website"); variant: "ghost"; iconName: "internet-web-browser"; onClicked: Backend.openUrl(page.d.homepage) }
        }
    }

    Spinner { visible: !!page.d.loading; Layout.alignment: Qt.AlignHCenter }

    // Screenshots, side by side.
    ListView {
        visible: (page.d.screenshots || []).length > 0
        Layout.fillWidth: true
        Layout.preferredHeight: 320
        orientation: ListView.Horizontal
        spacing: 16
        clip: true
        model: page.d.screenshots || []
        delegate: Rectangle {
            id: shot
            required property string modelData
            height: 320
            width: Math.max(200, img.paintedWidth)
            radius: Theme.radiusL
            color: Theme.surfaceAlt
            border.width: 1
            border.color: Theme.border
            clip: true
            Image {
                id: img
                anchors.fill: parent
                anchors.margins: 1
                source: shot.modelData
                fillMode: Image.PreserveAspectFit
                asynchronous: true
                sourceSize.height: 640
            }
        }
        B.ScrollBar.horizontal: DScrollBar {}
    }

    Card {
        visible: (page.d.description || []).length > 0
        Layout.fillWidth: true
        title: qsTr("About")
        icon: "help-about"
        tone: "info"
        Repeater {
            model: page.d.description || []
            delegate: UiText {
                required property string modelData
                Layout.fillWidth: true
                text: modelData
                wrapMode: Text.WordWrap
            }
        }
    }

    // What the app may reach (Flatpak): risky ones first, marked.
    Card {
        visible: page.d.kind === "flatpak" && (page.d.permissions || []).length > 0
        Layout.fillWidth: true
        title: qsTr("What it may use")
        subtitle: qsTr("Flatpak apps run in a sandbox and reach only what is listed here. You can take permissions away in %1.")
                  .arg(OsInfo.desktop === "cosmic" ? "Flatseal" : OsInfo.settingsName)
        icon: "security-medium"
        tone: (page.d.permissions || []).some(p => p.risky) ? "warn" : "ok"
        spacing: 0
        actions: [ DButton { visible: !!page.app.installed; text: qsTr("Change"); variant: "ghost"; onClicked: Backend.openFlatpakSettings() } ]
        Repeater {
            model: page.d.permissions || []
            delegate: ListRow {
                required property var modelData
                required property int index
                Layout.fillWidth: true
                iconName: modelData.icon
                title: modelData.title
                value: modelData.risky ? qsTr("Worth knowing") : ""
                tone: modelData.risky ? "warn" : ""
                separator: index < page.d.permissions.length - 1
            }
        }
    }
}
