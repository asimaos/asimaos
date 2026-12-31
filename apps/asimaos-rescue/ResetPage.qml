import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as B
import Asima.Ui

// Factory reset from Rescue (D7, D12): same result as in Asima OS Manager. The fresh system starts
// with the set-up, which asks for the account, language and the rest (D59); an encrypted disk gets
// its new passphrase here.
DPage {
    id: page
    title: qsTr("Factory reset")
    subtitle: qsTr("Asima OS %1 starts fresh. Every file, app, setting and snapshot on this computer is deleted.").arg(Backend.status.version || "")

    readonly property var win: B.ApplicationWindow.window
    readonly property bool encrypted: !!Backend.status.encrypted
    readonly property bool ready: page.encrypted ? (pass.text.length >= 8 && pass.text === repeat.text) : proof.ready

    Card {
        Layout.fillWidth: true
        title: page.encrypted ? qsTr("The fresh system's disk passphrase") : qsTr("After the reset")
        subtitle: page.encrypted
                  ? qsTr("It unlocks the disk at every start, typed with the keyboard layout this computer starts with (%1); the reset keeps it. A new recovery key is shown at the end. Then Asima OS's set-up asks for your language, keyboard, time zone and account.").arg(Backend.keyboard)
                  : qsTr("Asima OS starts with its set-up, which asks for your language, keyboard, time zone and account.")
        icon: page.encrypted ? "object-locked" : "edit-reset"
        tone: "accent"
        spacing: 12

        ColumnLayout {
            visible: page.encrypted
            Layout.fillWidth: true
            spacing: 10
            GridLayout {
                Layout.fillWidth: true
                columns: page.contentWidth > 640 ? 2 : 1
                columnSpacing: 16
                rowSpacing: 10
                PasswordField {
                    id: pass
                    Layout.fillWidth: true
                    placeholderText: qsTr("New disk passphrase (at least 8 characters)")
                    focus: true
                    Component.onCompleted: if (page.encrypted) forceActiveFocus()
                }
                PasswordField {
                    id: repeat
                    Layout.fillWidth: true
                    placeholderText: qsTr("Repeat the passphrase")
                    tone: repeat.text.length > 0 && repeat.text !== pass.text ? "error" : ""
                }
            }
            UiText {
                text: qsTr("Type the new passphrase with the keyboard layout %1, the one Rescue uses and the computer starts with.").arg(Backend.keyboard)
                variant: "small"
                tone: "muted"
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
            }
        }
    }

    AdminProof { id: proof; visible: !page.encrypted }

    InfoBanner {
        Layout.fillWidth: true
        tone: "error"
        title: qsTr("This can't be undone")
        text: qsTr("Backups on other drives are not touched. Everything on this disk except Asima OS %1 is deleted.").arg(Backend.status.version || "")
    }

    DButton {
        text: qsTr("Reset this computer")
        variant: "danger"
        iconName: "edit-reset"
        enabled: page.ready
        onClicked: page.win.confirm({
            title: qsTr("Reset this computer?"),
            text: qsTr("Everything on this computer is deleted, except a fresh Asima OS, which starts with its set-up."),
            tone: "error", icon: "edit-reset", confirmText: qsTr("Reset"), requiredWord: "RESET"
        }, () => {
            page.win.run("factory-reset", { passphrase: page.encrypted ? pass.text : "",
                                            admin: page.encrypted ? "" : proof.name, adminPassword: page.encrypted ? "" : proof.password })
            pass.text = repeat.text = ""
            proof.clear()
        })
    }
}
