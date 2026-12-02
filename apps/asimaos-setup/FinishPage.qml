import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as B
import Asima.Ui

// What will be set, then setting it: language, keyboard, time zone, computer name and the account.
WizardPage {
    id: page
    readonly property var win: B.ApplicationWindow.window
    readonly property var p: Backend.progress
    readonly property bool working: p.state === "working"

    title: p.state === "done" ? qsTr("Asima OS is ready") : qsTr("Ready to start")
    subtitle: p.state === "done" ? qsTr("Sign in with your password on the next screen.")
                                 : qsTr("Asima OS sets this up now; it takes a few seconds.")
    showBack: p.state !== "done" && !working
    showNext: p.state !== "done"
    canContinue: !working
    nextText: p.state === "error" ? qsTr("Try again") : qsTr("Start using Asima OS")
    nextIcon: "go-next"
    onBack: page.win.back()
    onNext: page.win.finish()

    Card {
        Layout.fillWidth: true
        title: qsTr("Your choices")
        icon: "checkmark"
        tone: "accent"
        spacing: 0
        ListRow { Layout.fillWidth: true; title: qsTr("Language"); value: page.win.languageInfo().title }
        ListRow { Layout.fillWidth: true; title: qsTr("Keyboard"); value: page.win.keyboardInfo().title }
        ListRow { Layout.fillWidth: true; title: qsTr("Time zone"); value: page.win.timezoneInfo().title }
        ListRow { Layout.fillWidth: true; title: qsTr("Account"); value: page.win.fullName + " (" + page.win.username + ")" }
        ListRow { Layout.fillWidth: true; title: qsTr("Computer name"); value: page.win.hostname; separator: false }
    }

    RowLayout {
        visible: page.working
        spacing: 10
        Spinner { size: 20 }
        UiText { text: page.p.step || ""; tone: "muted" }
    }
    InfoBanner {
        visible: page.p.state === "error"
        Layout.fillWidth: true
        tone: "error"
        title: qsTr("That didn't work")
        text: page.p.message || ""
    }
    InfoBanner {
        visible: page.p.state === "done"
        Layout.fillWidth: true
        tone: "ok"
        title: qsTr("All set")
        text: qsTr("The login screen comes next. Your files, apps and settings start from here.")
    }
}
