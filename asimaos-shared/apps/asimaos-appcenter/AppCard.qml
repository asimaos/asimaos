pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as B
import Asima.Ui

// One app, as a wide card: its icon (from its catalogue, or the icon theme), name, the kind of
// software it is, summary, and what can be done. A developer tool's app whose tool isn't set up
// yet sends the person to Setup Asima (Stable 1.12).
Rectangle {
    id: card
    property var app: ({})
    readonly property bool remoteIcon: /^(https?|file):/.test(app.icon || "")
    readonly property var win: B.ApplicationWindow.window
    // "install" or "remove" while that waits in the queue or runs: one tap is enough.
    readonly property string pendingAction: Backend.pending[(app.kind || "") + ":" + (app.id || "")] || ""
    implicitHeight: Math.max(96, body.implicitHeight + 28)
    radius: Theme.radiusL
    color: Theme.surface
    border.width: 1
    border.color: Theme.border

    RowLayout {
        id: body
        anchors.fill: parent
        anchors.margins: 14
        spacing: 14
        Item {
            Layout.alignment: Qt.AlignTop
            implicitWidth: 52
            implicitHeight: 52
            Image {
                id: remote
                visible: card.remoteIcon && status !== Image.Error
                anchors.fill: parent
                source: card.remoteIcon ? card.app.icon : ""
                sourceSize.width: 104
                sourceSize.height: 104
                fillMode: Image.PreserveAspectFit
                asynchronous: true
            }
            // The app's own icon in its colours (a generic one when the theme hasn't got it, or the
            // catalogue's picture can't be fetched).
            Image {
                visible: !remote.visible
                anchors.centerIn: parent
                width: 48
                height: 48
                sourceSize: Qt.size(96, 96)
                source: "image://dicon/" + (card.remoteIcon || !card.app.icon ? "application-x-executable" : card.app.icon)
                fillMode: Image.PreserveAspectFit
            }
        }
        ColumnLayout {
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignTop
            spacing: 4
            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                UiText { text: card.app.name || card.app.id || ""; font.weight: Font.DemiBold; Layout.fillWidth: true; elide: Text.ElideRight }
                StatusPill { visible: !!card.app.kindTitle; text: card.app.kindTitle || ""; tone: "neutral" }
            }
            UiText {
                text: card.app.summary || (card.app.version ? qsTr("Version %1").arg(card.app.version) : "")
                variant: "small"
                tone: "muted"
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                maximumLineCount: 2
                elide: Text.ElideRight
            }
            RowLayout {
                Layout.topMargin: 4
                spacing: 6
                DButton {
                    visible: !card.app.installed && !card.app.needsSetup
                    text: card.pendingAction === "install" ? qsTr("Installing…") : qsTr("Install")
                    variant: "primary"
                    enabled: !card.app.missing && card.pendingAction === ""
                    onClicked: Backend.install(card.app)
                }
                DButton {
                    visible: card.pendingAction !== ""
                    text: qsTr("Cancel")
                    variant: "ghost"
                    onClicked: Backend.cancelPending((card.app.kind || "") + ":" + (card.app.id || ""))
                }
                DButton {
                    visible: !card.app.installed && !!card.app.needsSetup
                    text: qsTr("Set up in Setup Asima")
                    variant: "secondary"
                    iconName: "applications-development-symbolic"
                    onClicked: Backend.openSetup(card.app.kind)
                }
                DButton {
                    text: qsTr("Details")
                    variant: "ghost"
                    onClicked: Backend.showDetails(card.app)
                }
                DButton {
                    visible: !!card.app.installed
                    text: qsTr("Open")
                    variant: "secondary"
                    onClicked: Backend.open(card.app)
                }
                DButton {
                    visible: !!card.app.installed
                    text: card.pendingAction === "remove" ? qsTr("Removing…") : qsTr("Remove")
                    variant: "ghost"
                    enabled: card.pendingAction === ""
                    onClicked: card.win.confirm({
                        title: qsTr("Remove %1?").arg(card.app.name),
                        text: card.app.container ? qsTr("The container and everything installed in it are deleted.")
                                                 : qsTr("It is uninstalled; your own files stay."),
                        icon: "edit-delete", tone: "warn", confirmText: qsTr("Remove")
                    }, () => Backend.remove(card.app))
                }
            }
        }
    }
}
