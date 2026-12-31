pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Asima.Ui

// Windows programs and games: Faugus Launcher from Flathub, which runs them with Proton (D69,
// instead of Bottles). Asima App Center runs a program file in it.
DPage {
    id: page
    title: qsTr("Windows programs and games")
    subtitle: qsTr("Many Windows programs and games run on Asima OS with Proton, the compatibility layer Steam uses. Faugus Launcher keeps each one with its own settings.")

    readonly property var windows: (Backend.kinds || []).find(k => k.id === "windows") || ({})
    readonly property bool busy: (Backend.job.queue || []).some(e => e.setUp && e.kind === "windows")

    Card {
        Layout.fillWidth: true
        title: qsTr("Faugus Launcher")
        subtitle: page.windows.ready ? qsTr("Set up. Proton is downloaded the first time a program starts.")
                                     : qsTr("From Flathub, for everyone on this computer.")
        icon: "applications-games"
        tone: page.windows.ready ? "ok" : "accent"
        actions: [
            DButton {
                visible: !page.windows.ready && !page.busy
                text: qsTr("Set up")
                variant: "primary"
                onClicked: Backend.setUp("windows")
            },
            DButton {
                visible: page.busy
                text: qsTr("Setting up…")
                variant: "secondary"
                enabled: false
            },
            DButton {
                visible: !!page.windows.ready
                text: qsTr("Open Faugus Launcher")
                variant: "secondary"
                onClicked: Setup.openApp("io.github.Faugus.faugus-launcher")
            }
        ]
        UiText {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            tone: "muted"
            text: qsTr("To run a program, open its file (.exe or .msi) with Asima App Center, or add it in Faugus Launcher, where it gets a shortcut in your app menu. Game stores like Battle.net or the EA app install the same way. Not every Windows program works: anti-cheat systems in particular often don't.")
        }
    }
}
