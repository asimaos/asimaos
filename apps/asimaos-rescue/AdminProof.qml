import QtQuick
import QtQuick.Layouts
import Asima.Ui

// D70: on a disk without encryption, a factory reset or an erase starts only after an
// administrator of the installed Asima OS signs in here (an encrypted disk is unlocked first
// instead). The engine checks the name and password against that system's own accounts.
Card {
    id: proof
    readonly property string name: nameField.text.trim()
    readonly property string password: passwordField.text
    readonly property bool ready: name.length > 0 && password.length > 0
    function clear() { passwordField.text = "" }

    Layout.fillWidth: true
    title: qsTr("Show that this computer is yours")
    subtitle: qsTr("This disk isn't encrypted, so an administrator of Asima OS on it signs in here first: the name and password used to sign in to the computer.")
    icon: "user-identity"
    tone: "warn"
    GridLayout {
        Layout.fillWidth: true
        columns: proof.width > 640 ? 2 : 1
        columnSpacing: 16
        rowSpacing: 10
        DTextField {
            id: nameField
            Layout.fillWidth: true
            placeholderText: qsTr("Administrator's username")
            inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
        }
        PasswordField {
            id: passwordField
            Layout.fillWidth: true
            placeholderText: qsTr("Password")
        }
    }
}
