pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as B
import Asima.Ui

// Developer tools in your home folder (Stable 1.12: set up here). Asima App Center does the work
// in its queue, with its progress in the notification area, and lists the tools' programs.
DPage {
    id: page
    title: qsTr("Developer tools")
    subtitle: qsTr("Languages and their package tools, set up in your home folder without changing the system. Their programs are found in Asima App Center.")

    Card {
        Layout.fillWidth: true
        title: qsTr("Languages")
        icon: "applications-development-symbolic"
        spacing: 0
        Repeater {
            model: Backend.tools
            delegate: ListRow {
                id: toolRow
                required property var modelData
                required property int index
                Layout.fillWidth: true
                iconName: modelData.icon
                title: modelData.title
                subtitle: modelData.detail
                value: modelData.ready ? qsTr("Set up") : modelData.settingUp ? qsTr("Setting up…") : ""
                tone: modelData.ready ? "ok" : "neutral"
                separator: index < Backend.tools.length - 1
                DButton {
                    visible: !toolRow.modelData.ready && !toolRow.modelData.settingUp
                    text: qsTr("Set up")
                    variant: "secondary"
                    onClicked: Backend.setUpTool(toolRow.modelData.id)
                }
            }
        }
    }

    InfoBanner {
        Layout.fillWidth: true
        tone: "info"
        title: qsTr("Programs for these languages")
        text: qsTr("Asima App Center finds and installs them: Python tools, npm packages, crates, Go programs and Conda environments, next to every other kind of app.")
        DButton { text: qsTr("Asima App Center"); variant: "secondary"; iconName: "applications-all-symbolic"; onClicked: Backend.openAppCenter() }
    }

    InfoBanner {
        Layout.fillWidth: true
        tone: "info"
        title: qsTr("Compilers and whole development systems")
        text: qsTr("For a full toolchain of another Linux system, make a container on the Containers page; Nix and Homebrew are in Asima App Center.")
    }
}
