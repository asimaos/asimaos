pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Asima.Ui

// Containers (D69): DistroShelf from Flathub looks after them; the ready-made ones are made here
// with Distrobox, and say why when one can't be.
DPage {
    id: page
    title: qsTr("Containers")
    subtitle: qsTr("A whole Linux system per project, sharing your home folder: install anything inside with its own package manager, without touching the system.")

    readonly property var distroShelf: (Setup.apps || []).find(a => a.id === "com.ranfdev.DistroShelf") || ({})

    Card {
        Layout.fillWidth: true
        title: qsTr("Your containers")
        subtitle: qsTr("DistroShelf makes, opens, upgrades and removes them, and shows what each one holds.")
        icon: "virtual-desktops"
        spacing: 0
        AppRow { Layout.fillWidth: true; app: page.distroShelf; last: true }
    }

    Card {
        Layout.fillWidth: true
        title: qsTr("Ready-made containers")
        subtitle: qsTr("Arch Linux with the tools for one kind of work, installed the first time you open the container.")
        icon: "package"
        tone: "accent"
        spacing: 0
        Repeater {
            model: Setup.templates
            delegate: ListRow {
                id: tmpl
                required property var modelData
                required property int index
                readonly property var made: tmpl.modelData.containers || []
                Layout.fillWidth: true
                iconName: tmpl.modelData.icon
                iconTone: tmpl.modelData.error ? "error" : tmpl.made.length > 0 ? "ok" : "info"
                title: tmpl.modelData.title
                subtitle: tmpl.modelData.making ? qsTr("Making \"%1\"… the first one downloads Arch Linux once.").arg(tmpl.modelData.making)
                        : tmpl.modelData.error ? qsTr("Couldn't be made: %1").arg(tmpl.modelData.error)
                        : tmpl.made.length > 0 ? qsTr("Yours: %1").arg(tmpl.made.join(", "))
                        : tmpl.modelData.detail
                tone: tmpl.modelData.error ? "error" : "neutral"
                separator: tmpl.index < (Setup.templates || []).length - 1
                DButton {
                    visible: tmpl.made.length > 0 && !tmpl.modelData.making
                    text: qsTr("Open")
                    variant: "ghost"
                    iconName: "utilities-terminal-symbolic"
                    onClicked: Setup.openContainer(tmpl.made[tmpl.made.length - 1])
                }
                DButton {
                    text: tmpl.modelData.making ? qsTr("Making…") : tmpl.made.length > 0 ? qsTr("Make another") : qsTr("Make")
                    variant: "secondary"
                    enabled: Setup.containersReady && !tmpl.modelData.making
                    onClicked: Setup.createContainer(tmpl.modelData.id)
                }
            }
        }
    }

    Card {
        Layout.fillWidth: true
        title: qsTr("JuNest")
        subtitle: qsTr("Arch Linux in your home folder, without root and without a container: for programs that only need Arch's packages.")
        icon: "folder-home"
        actions: [
            DButton {
                text: qsTr("Set up JuNest")
                variant: "secondary"
                enabled: !(Backend.job.queue || []).some(e => e.setUp && e.kind === "containers")
                onClicked: Backend.setUp("containers")
            }
        ]
    }
}
