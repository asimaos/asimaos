pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as B
import Asima.Ui

DPage {
    id: page
    title: qsTr("Install or reinstall Asima OS")
    subtitle: qsTr("Writes a fresh copy of Asima OS from an update file. Your files stay; a flavour switch resets the settings and removes the old version.")

    readonly property var win: B.ApplicationWindow.window
    readonly property bool encrypted: !!Backend.status.encrypted
    property string chosen: Backend.updateFiles.length > 0 ? Backend.updateFiles[0].path : ""
    readonly property var current: Backend.updateFiles.find(f => f.path === page.chosen) || null
    readonly property bool untrusted: !!page.current && (!!page.current.foreign || !!page.current.unsigned)
    onChosenChanged: trustBox.checked = false

    ColumnLayout {
        Layout.fillWidth: true
        spacing: 10
        Repeater {
            model: Backend.updateFiles
            delegate: SelectCard {
                required property var modelData
                required property int index
                Layout.fillWidth: true
                iconName: "drive-removable-media"
                title: modelData.flavourChange ? qsTr("Asima OS %1 (%2)").arg(modelData.version).arg(modelData.product || qsTr("other flavour"))
                       : modelData.unsigned ? qsTr("Asima OS %1 (no signature)").arg(modelData.version)
                       : modelData.foreign ? qsTr("%1 (built by someone else)").arg(modelData.version)
                       : qsTr("Asima OS %1").arg(modelData.version)
                subtitle: (modelData.older ? qsTr("Older than the installed version  ·  ") : "")
                          + (modelData.flavourChange ? qsTr("Switches flavour  ·  ") : "")
                          + qsTr("On %1  ·  %2").arg(modelData.device).arg(Theme.bytes(modelData.size))
                selected: page.chosen === modelData.path
                focus: index === 0
                activeFocusOnTab: true
                onToggled: page.chosen = modelData.path
            }
        }
    }

    Card {
        visible: Backend.updateFiles.length === 0
        Layout.fillWidth: true
        title: qsTr("No update file found")
        subtitle: qsTr("Copy a .aosupd update file onto a USB stick on another computer (from the Asima OS website), plug it in here, then look again.")
        icon: "drive-removable-media"
        tone: "info"
        DButton { text: qsTr("Look again"); iconName: "view-refresh"; onClicked: Backend.refresh() }
    }

    // Older versions are allowed (D35): Rescue is for getting the computer working again.
    InfoBanner {
        visible: !!page.current && !!page.current.older
        Layout.fillWidth: true
        tone: "warn"
        title: qsTr("This is an older version than the one installed (%1)").arg(Backend.status.version || "")
        text: qsTr("Your files stay. Settings that a newer version changed may not all work in the older one. Pick the newest file you have if you can.")
    }

    InfoBanner {
        visible: !!page.current && !!page.current.flavourChange
        Layout.fillWidth: true
        tone: "warn"
        title: qsTr("This changes the flavour")
        text: qsTr("Installs %1 over %2. Your settings are reset on the first start and the old version is removed after it starts well; your files stay.")
              .arg(page.current ? (page.current.product || page.current.version) : "").arg(Backend.status.product || qsTr("the installed flavour"))
    }

    InfoBanner {
        visible: !!page.current && !!page.current.unsigned
        Layout.fillWidth: true
        tone: "warn"
        title: qsTr("This file has no signature or key")
        text: qsTr("Asima OS can't tell who made it. Every part's checksum and the file's structure are still checked. Install it only if you trust where it came from.")
    }

    // Another builder's version (Stable 1.12): Asima OS is open, so Rescue can install it once the
    // person confirms that they trust the file. Only broken files and broken keys are refused.
    InfoBanner {
        visible: !!page.current && !!page.current.foreign
        Layout.fillWidth: true
        tone: "warn"
        title: qsTr("This version wasn't made by Asima OS")
        text: qsTr("Someone else built and signed it with their own key:\n%1\nInstall it only if you know and trust who made it.").arg(page.current ? page.current.signer : "")
    }

    DCheckBox {
        id: trustBox
        visible: page.untrusted
        text: page.current && page.current.unsigned ? qsTr("I understand this file is unsigned and trust where it came from")
                                                     : qsTr("I know who made it and trust this key")
    }

    InfoBanner {
        visible: !page.current || (!page.current.foreign && !page.current.unsigned)
        Layout.fillWidth: true
        tone: "info"
        title: qsTr("Damaged files and broken keys are refused")
        text: qsTr("Before anything is written, the file's structure and every part's checksum are checked. A key known to be broken is refused.")
    }

    AdminProof { id: proof; visible: !page.encrypted }

    DButton {
        visible: Backend.updateFiles.length > 0
        text: page.current && page.current.flavourChange ? qsTr("Switch to %1").arg(page.current.version)
              : page.current && page.current.older ? qsTr("Install Asima OS %1").arg(page.current.version)
              : page.current && page.current.unsigned ? qsTr("Install unsigned Asima OS %1").arg(page.current.version)
              : page.current ? qsTr("Install Asima OS %1").arg(page.current.version) : qsTr("Install")
        variant: "primary"
        iconName: "download"
        enabled: page.current !== null && (!page.untrusted || trustBox.checked) && (page.encrypted || proof.ready)
        onClicked: page.win.confirm({
            title: page.current.flavourChange ? qsTr("Switch to %1?").arg(page.current.version)
                   : page.current.older ? qsTr("Go back to Asima OS %1?").arg(page.current.version)
                   : page.current.unsigned ? qsTr("Install an unsigned update for Asima OS %1?").arg(page.current.version)
                   : qsTr("Install Asima OS %1?").arg(page.current.version),
            text: page.current.flavourChange
                  ? qsTr("The system files are replaced with Asima OS %1 from the other flavour. Your settings are reset on the first start and the old version is removed; your files, apps and accounts stay.").arg(page.current.version)
                  : page.current.older
                  ? qsTr("The system files are replaced with this older copy. Your files and apps are not touched; settings made by the newer version may not all work.")
                  : page.current.unsigned
                  ? qsTr("This file has no signature or key. The system files are replaced with this copy. Your files, apps and settings stay.")
                  : qsTr("The system files are replaced with this copy. Your files, apps and settings stay."),
            icon: "download",
            tone: (page.current.flavourChange || page.current.older || page.untrusted) ? "warn" : "accent",
            confirmText: page.current.flavourChange ? qsTr("Switch flavour")
                       : page.current.older ? qsTr("Install older version") : qsTr("Install")
        }, () => {
            page.win.run("reinstall", {
                file: page.chosen,
                foreign: page.current.foreign ? page.current.signer : "",
                admin: page.encrypted ? "" : proof.name,
                adminPassword: page.encrypted ? "" : proof.password
            })
            proof.clear()
        })
    }
}
