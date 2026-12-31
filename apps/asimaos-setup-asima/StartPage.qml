pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as B
import Asima.Ui

// What can be set up, and what already is. Opens after sign-in until "Don't show this again".
DPage {
    id: page
    readonly property var win: B.ApplicationWindow.window
    title: qsTr("Welcome to Asima OS")
    subtitle: qsTr("Apps for what you do, other systems' apps, the look and the care of this computer: each card says what it is, and what's set up already. Everything here can wait: it stays in the app menu.")

    readonly property var apps: Setup.apps || []
    readonly property var devicePacks: (Setup.devicePacks || []).filter(p => p.available || p.installed)
    function app(id) { return page.apps.find(a => a.id === id) || ({}) }
    function kind(id) { return (Backend.kinds || []).find(k => k.id === id) || ({}) }

    // How many of an area's apps are installed, of how many.
    function installedOf(key) {
        const all = page.apps.filter(a => a.page === key)
        return [all.filter(a => !!a.installed).length, all.length]
    }
    // The areas (asimaos-official, 11 December 2026): the five kinds of apps, other systems' apps, Design
    // (Plasma only) and Maintenance.
    readonly property var areas: [
        { key: "gaming", icon: "applications-games", title: qsTr("Gaming"),
          text: qsTr("Launchers for other stores, Minecraft, classic consoles, chat and streaming."), apps: true },
        { key: "development", icon: "applications-development-symbolic", title: qsTr("Development"),
          text: qsTr("Editors and tools, the languages, containers and virtual machines."), apps: true },
        { key: "ai", icon: "dialog-messages", title: qsTr("AI"),
          text: qsTr("AI that runs on this computer: chat, speech and pictures."), apps: true },
        { key: "office", icon: "applications-office-symbolic", title: qsTr("Office"),
          text: qsTr("Documents, email, notes and e-books."), apps: true },
        { key: "kids", icon: "applications-education-symbolic", title: qsTr("Kids"),
          text: qsTr("Learning games, drawing and play for children."), apps: true },
        { key: "windows", icon: "wine-symbolic", title: qsTr("Windows programs and games"),
          text: qsTr("Faugus Launcher runs them with Proton."), ready: !!page.kind("windows").ready },
        { key: "android", icon: "smartphone", title: qsTr("Android apps"),
          text: qsTr("Android in a window of its own (Waydroid), with F-Droid's apps."), ready: !!page.kind("android").ready }
    ].concat(Setup.desktop === "cosmic" ? [] : [
        { key: "design", icon: "draw-brush", title: qsTr("Design"),
          text: qsTr("Asima UI General, Pro or Gamer, in one click; undone just as quickly."), design: true }
    ]).concat([
        { key: "maintenance", icon: "preferences-system", title: qsTr("Maintenance"),
          text: qsTr("Backups, live readings and tidy apps, and what this computer's hardware asks for."), apps: true }
    ])

    function status(area) {
        if (area.design)
            return Backend.look && Backend.look.title ? [Backend.look.title, "ok"] : [qsTr("Your choice"), "info"]
        if (area.apps) {
            const n = page.installedOf(area.key)
            return n[0] > 0 ? [qsTr("%1 of %2 installed").arg(n[0]).arg(n[1]), "ok"] : [qsTr("Not yet"), "neutral"]
        }
        return area.ready ? [qsTr("Set up"), "ok"] : [qsTr("Not yet"), "neutral"]
    }

    GridLayout {
        Layout.fillWidth: true
        columns: page.contentWidth > 900 ? 2 : 1
        columnSpacing: 16
        rowSpacing: 16
        Repeater {
            model: page.areas
            delegate: Card {
                id: area
                required property var modelData
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: 1
                clickable: true
                icon: area.modelData.icon
                readonly property var pill: page.status(area.modelData)
                tone: area.pill[1] === "ok" ? "ok" : "accent"
                title: area.modelData.title
                subtitle: area.modelData.text
                onClicked: if (page.win) page.win.navigate(area.modelData.key)
                actions: [
                    StatusPill { text: area.pill[0]; tone: area.pill[1] }
                ]
            }
        }
    }

    // Device-support packs (D87): signed drivers and tools kept out of the base image, offered
    // when a matching device is connected; added only when the person asks.
    Card {
        visible: page.devicePacks.length > 0
        Layout.fillWidth: true
        title: qsTr("Devices on this computer")
        subtitle: qsTr("Optional signed driver packs for devices that are connected; add only the ones you need.")
        icon: "computer"
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 0
            Repeater {
                model: page.devicePacks
                delegate: RowLayout {
                    id: packRow
                    required property var modelData
                    Layout.fillWidth: true
                    Layout.topMargin: 4
                    Layout.bottomMargin: 4
                    spacing: 12
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        UiText { text: packRow.modelData.title; font.weight: Font.Medium; Layout.fillWidth: true }
                        UiText { text: packRow.modelData.summary; variant: "small"; tone: "muted"; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                        UiText {
                            visible: !packRow.modelData.detected && !packRow.modelData.installed
                            text: qsTr("Not needed now — offered when this device is connected")
                            variant: "caption"
                            tone: "subtle"
                            Layout.fillWidth: true
                        }
                    }
                    StatusPill { visible: packRow.modelData.installed; text: qsTr("Added"); tone: "ok" }
                    DButton {
                        visible: !packRow.modelData.installed && packRow.modelData.detected
                        text: qsTr("Add")
                        variant: "primary"
                        onClicked: Setup.installDevicePack(packRow.modelData.id)
                    }
                    DButton {
                        visible: packRow.modelData.installed
                        text: qsTr("Remove")
                        variant: "ghost"
                        onClicked: Setup.removeDevicePack(packRow.modelData.id)
                    }
                }
            }
        }
    }

    // Asima Hub, the optional online companion: never part of the system (D3); get it here, in
    // Asima Setup, rather than from Asima OS Manager.
    Card {
        Layout.fillWidth: true
        title: qsTr("Asima Hub")
        subtitle: Setup.hubInstalled
                  ? qsTr("The online companion: download Asima OS, write a USB stick, read the news and updates.")
                  : qsTr("The online companion, never part of the system: download Asima OS, write a USB stick, read the news and updates.")
        icon: "applications-internet"
        tone: "info"
        actions: [ DButton {
            text: Setup.hubInstalled ? qsTr("Open Asima Hub") : qsTr("Get Asima Hub")
            variant: Setup.hubInstalled ? "secondary" : "primary"
            iconName: Setup.hubInstalled ? "applications-internet" : "download"
            onClicked: Setup.hubInstalled ? Setup.openHub() : Setup.getHub()
        } ]
    }

    Card {
        Layout.fillWidth: true
        title: qsTr("At sign-in")
        subtitle: Setup.showAtSignIn ? qsTr("Asima Setup opens by itself each time you sign in, until you say it shouldn't.")
                                     : qsTr("Asima Setup doesn't open by itself. It's in the app menu.")
        icon: "system-run"
        RowLayout {
            Layout.fillWidth: true
            spacing: 12
            UiText { text: qsTr("Open Asima Setup when I sign in"); Layout.fillWidth: true }
            DSwitch {
                checked: Setup.showAtSignIn
                Accessible.name: qsTr("Open Asima Setup when I sign in")
                onToggled: Setup.showAtSignIn = checked
            }
        }
        DButton {
            visible: Setup.showAtSignIn
            text: qsTr("Don't show this again")
            variant: "secondary"
            iconName: "dialog-close"
            onClicked: {
                Setup.showAtSignIn = false
                if (page.win)
                    page.win.close()
            }
        }
    }
}
