pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Asima.Ui

// Developer tools in your home folder, without changing the system (D28): each one checked
// against its maker's checksum. Their programs are then found in Asima App Center.
DPage {
    id: page
    title: qsTr("Developer tools")
    subtitle: qsTr("Languages and their package tools, set up in your home folder without changing the system. Their programs are found in Asima App Center.")

    readonly property var tools: [
        { id: "python", title: qsTr("Python tools (pipx)"), detail: qsTr("Python programs from PyPI, each in its own environment"), icon: "text-x-python" },
        { id: "node", title: qsTr("Node.js"), detail: qsTr("The newest long-term release, with npm"), icon: "application-javascript" },
        { id: "rust", title: qsTr("Rust"), detail: qsTr("rustup and cargo; programs from crates.io"), icon: "text-x-rust" },
        { id: "go", title: qsTr("Go"), detail: qsTr("The newest Go release; programs with go install"), icon: "text-x-go" },
        { id: "conda", title: qsTr("Conda (Miniforge)"), detail: qsTr("Environments from conda-forge, for data science"), icon: "office-chart-line" },
        { id: "homebrew", title: qsTr("Homebrew"), detail: qsTr("Homebrew's formulae, in /home/linuxbrew (the administrator's password is asked once)"), icon: "package" }
    ]

    Card {
        Layout.fillWidth: true
        title: qsTr("Languages and package tools")
        icon: "applications-development-symbolic"
        spacing: 0
        Repeater {
            model: page.tools
            delegate: ListRow {
                id: toolRow
                required property var modelData
                required property int index
                readonly property bool ready: !!((Backend.kinds || []).find(k => k.id === toolRow.modelData.id) || ({})).ready
                readonly property bool busy: (Backend.job.queue || []).some(e => e.setUp && e.kind === toolRow.modelData.id)
                Layout.fillWidth: true
                iconName: toolRow.modelData.icon
                title: toolRow.modelData.title
                subtitle: toolRow.modelData.detail
                value: toolRow.ready ? qsTr("Set up") : toolRow.busy ? qsTr("Setting up…") : ""
                tone: toolRow.ready ? "ok" : "neutral"
                separator: toolRow.index < page.tools.length - 1
                DButton {
                    visible: !toolRow.ready && !toolRow.busy
                    text: qsTr("Set up")
                    variant: "secondary"
                    onClicked: Backend.setUp(toolRow.modelData.id)
                }
            }
        }
    }
    InfoBanner {
        Layout.fillWidth: true
        tone: "info"
        iconName: "dialog-information"
        title: qsTr("Compilers and IDEs")
        text: qsTr("Compilers, editors and whole development systems come from containers (the Containers page), Nix (already set up) or Flathub, so the system itself stays clean.")
    }
}
