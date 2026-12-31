pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as B
import Asima.Ui

// What listens for connections on this computer (Stable 1.12): your programs, your containers'
// published ports and the system's services. Shield decides whether other devices reach them.
DPage {
    id: page
    readonly property var win: B.ApplicationWindow.window
    title: qsTr("Ports")
    subtitle: qsTr("What listens for connections: your programs, your containers and the system's services.")

    readonly property var groups: [
        { kind: "yours", title: qsTr("Your programs"), icon: "user-identity" },
        { kind: "container", title: qsTr("Your containers"), icon: "virtual-desktops" },
        { kind: "system", title: qsTr("The system"), icon: "preferences-system-services" }
    ]

    headerActions: [ DButton { text: qsTr("Refresh"); iconName: "view-refresh"; onClicked: Host.readPorts() } ]
    Component.onCompleted: Host.readPorts()

    InfoBanner {
        Layout.fillWidth: true
        tone: "info"
        title: qsTr("Other devices reach only what Shield allows")
        text: qsTr("“This computer only” ports can't be reached from the network at all. For the others, Shield's zone for the network decides; the Developer zone opens the common development ports.")
        DButton { text: qsTr("Open Shield"); variant: "secondary"; onClicked: if (page.win) page.win.navigate("shield") }
    }

    Repeater {
        model: page.groups
        delegate: Card {
            id: group
            required property var modelData
            readonly property var ports: Host.ports.filter(p => p.kind === modelData.kind)
            visible: ports.length > 0
            Layout.fillWidth: true
            title: modelData.title
            icon: modelData.icon
            tone: "info"
            spacing: 0
            Repeater {
                model: group.ports
                delegate: ListRow {
                    id: portRow
                    required property var modelData
                    required property int index
                    Layout.fillWidth: true
                    title: modelData.program || qsTr("A system service")
                    subtitle: modelData.protocol.toUpperCase() + " " + modelData.port
                    value: modelData.local ? qsTr("This computer only") : qsTr("Network")
                    tone: modelData.local ? "neutral" : "accent"
                    separator: index < group.ports.length - 1
                    DButton {
                        visible: portRow.modelData.protocol === "tcp" && portRow.modelData.kind !== "system"
                        text: qsTr("Open")
                        variant: "ghost"
                        onClicked: Host.openUrl("http://localhost:" + portRow.modelData.port)
                    }
                }
            }
        }
    }

    UiText {
        visible: Host.ports.length === 0
        text: qsTr("Nothing listens for connections right now.")
        tone: "muted"
    }
}
