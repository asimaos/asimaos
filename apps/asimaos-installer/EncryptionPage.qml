import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as B
import Asima.Ui

// Encryption is on by default and never mandatory (decision D9).
WizardPage {
    id: page
    readonly property var win: B.ApplicationWindow.window
    readonly property int minLength: 8

    // 0–4: length plus variety. Long passphrases of plain words score well, as they should.
    function strength(p) {
        if (p.length < page.minLength) return 0
        let s = 1
        if (p.length >= 12) s++
        if (p.length >= 16) s++
        let classes = 0
        if (/[a-z]/.test(p)) classes++
        if (/[A-Z]/.test(p)) classes++
        if (/[0-9]/.test(p)) classes++
        if (/[^A-Za-z0-9]/.test(p)) classes++
        if (classes >= 3) s++
        return Math.min(4, s)
    }
    property bool encrypt: page.win.encrypt
    readonly property int score: strength(pass.text)
    readonly property bool matches: pass.text === repeat.text

    title: qsTr("Protect your data")
    subtitle: qsTr("Encryption keeps your files private if this computer is lost or stolen. It is on unless you switch it off.")
    canContinue: !page.encrypt || (pass.text.length >= page.minLength && page.matches)
    onNext: {
        page.win.encrypt = page.encrypt
        page.win.passphrase = page.encrypt ? pass.text : ""
        page.win.next()
    }
    onBack: page.win.back()

    Card {
        Layout.fillWidth: true
        title: qsTr("Encrypt this disk")
        subtitle: page.encrypt ? qsTr("Recommended. Without the passphrase, nobody can read anything on this disk.")
                               : qsTr("Off: anyone who has this disk can read your files.")
        icon: "object-locked"
        tone: page.encrypt ? "accent" : "warn"
        actions: [
            DSwitch {
                checked: page.encrypt
                onToggled: page.encrypt = checked
                Accessible.name: qsTr("Encrypt this disk")
            }
        ]

        // Shown instead of the passphrase choices, so the card never ends up with nothing visible
        // inside (a layout whose children are all hidden keeps its old height).
        InfoBanner {
            visible: !page.encrypt
            Layout.fillWidth: true
            tone: "warn"
            title: qsTr("Encryption can't be added later")
            text: qsTr("Turning it on afterwards means installing Asima OS again. Everything else works the same without it.")
        }

        ColumnLayout {
            visible: page.encrypt
            Layout.fillWidth: true
            spacing: 12

            // The keyboard the passphrase is typed with now and at every start (D59): the layouts
            // printed on real keyboards. Choosing one switches this session's keyboard to it.
            RowLayout {
                Layout.fillWidth: true
                spacing: 10
                UiText { text: qsTr("Your keyboard"); font.weight: Font.Medium }
                DComboBox {
                    id: keyboardBox
                    Layout.fillWidth: true
                    model: Backend.passphraseKeyboards
                    Component.onCompleted: currentIndex = Math.max(0, indexOfValue(page.win.keyboard))
                    onActivated: {
                        page.win.keyboard = currentValue
                        Backend.setTypingLayout(currentValue)
                    }
                    Accessible.name: qsTr("Your keyboard")
                }
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 10
                PasswordField {
                    id: pass
                    Layout.fillWidth: true
                    placeholderText: qsTr("Disk passphrase (at least %1 characters)").arg(page.minLength)
                    text: page.win.passphrase
                }
                RowLayout {
                    visible: pass.text.length > 0
                    Layout.fillWidth: true
                    spacing: 12
                    DProgressBar {
                        Layout.fillWidth: true
                        value: Math.max(0.08, page.score / 4)
                        tone: page.score <= 1 ? "error" : page.score === 2 ? "warn" : "ok"
                    }
                    UiText {
                        text: [qsTr("Too short"), qsTr("Weak"), qsTr("Okay"), qsTr("Strong"), qsTr("Very strong")][page.score]
                        variant: "small"
                        font.weight: Font.DemiBold
                        tone: page.score <= 1 ? "error" : page.score === 2 ? "warn" : "ok"
                    }
                }
                PasswordField {
                    id: repeat
                    Layout.fillWidth: true
                    placeholderText: qsTr("Repeat the passphrase")
                    text: page.win.passphrase
                    tone: repeat.text.length > 0 && !page.matches ? "error" : ""
                }
                UiText {
                    text: repeat.text.length > 0 && !page.matches ? qsTr("The passphrases don't match yet.")
                        : qsTr("Tip: a few unrelated words make a passphrase that is long and easy to remember.")
                    variant: "small"
                    tone: repeat.text.length > 0 && !page.matches ? "error" : "muted"
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                }
            }
        }
    }

    // The passphrase is typed at every start with the keyboard chosen above (D59), the same here;
    // the desktop's own keyboard is chosen at the first start and doesn't change it.
    InfoBanner {
        visible: page.encrypt
        Layout.fillWidth: true
        tone: "info"
        title: qsTr("Typed with this keyboard at every start")
        text: qsTr("Choose the layout printed on your keyboard. The passphrase is typed with it here and every time the computer starts, whatever keyboard you choose for the desktop later.")
    }

    InfoBanner {
        visible: page.encrypt
        Layout.fillWidth: true
        tone: "accent"
        title: qsTr("A recovery key is created too")
        text: qsTr("If you ever forget the passphrase, the recovery key unlocks the disk. You'll write it down at the end.")
    }

    InfoBanner {
        visible: page.encrypt && !!Backend.system.tpm
        Layout.fillWidth: true
        tone: "info"
        title: qsTr("No typing at every start, if you like")
        text: qsTr("After installing, Asima Maintenance → Security can let this computer's security chip (TPM 2.0) unlock the disk by itself.")
    }
}
