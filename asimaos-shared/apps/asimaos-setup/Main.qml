import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as B
import Asima.Ui

// The Asima OS set-up (D59): the first start after an installation or a factory reset. The whole
// screen, no way to close it; it ends when the account is made (the login screen comes next).
B.ApplicationWindow {
    id: win
    width: 1320
    height: 860
    minimumWidth: 1024
    minimumHeight: 680
    visible: true
    visibility: wholeScreen ? B.ApplicationWindow.FullScreen : B.ApplicationWindow.Windowed
    title: qsTr("Welcome to Asima OS")
    color: Theme.window
    font.family: Theme.fontFamily

    property string startPage: "language"
    property string themeMode: "system"
    property bool wholeScreen: true
    property string page: startPage
    readonly property var stepKeys: ["language", "account", "finish"]
    readonly property var stepLabels: [qsTr("Language"), qsTr("Account"), qsTr("Finish")]
    readonly property int stepIndex: Math.max(0, stepKeys.indexOf(page))

    // ── The choices ──────────────────────────────────────────────────────────
    property string language: Backend.defaults.language || "en_US.UTF-8"
    property string keyboard: Backend.defaults.keyboard || "us"
    property string timezone: Backend.defaults.timezone || "UTC"
    property bool keyboardTouched: false
    property bool timezoneTouched: false
    property string fullName: ""
    property string username: ""
    property bool usernameTouched: false
    property string hostname: ""
    property bool hostnameTouched: false
    property string password: ""

    function next() {
        const i = stepKeys.indexOf(page)
        if (i >= 0 && i < stepKeys.length - 1)
            page = stepKeys[i + 1]
    }
    function back() {
        const i = stepKeys.indexOf(page)
        if (i > 0)
            page = stepKeys[i - 1]
    }
    function setLanguage(id) {
        language = id
        const l = Backend.languages.find(x => x.id === id)
        if (!l)
            return
        if (!keyboardTouched) keyboard = l.keyboard
        if (!timezoneTouched) timezone = l.timezone
    }
    function languageInfo() { return Backend.languages.find(x => x.id === language) || ({ title: language }) }
    function keyboardInfo() { return Backend.keyboards.find(x => x.id === keyboard) || ({ title: keyboard }) }
    function timezoneInfo() { return Backend.timezones.find(x => x.id === timezone) || ({ title: timezone, subtitle: "" }) }
    function confirm(options, callback) { confirmDialog.ask(options, callback) }
    function finish() {
        Backend.finish({ language: language, keyboard: keyboard, timezone: timezone, hostname: hostname,
                         fullName: fullName, username: username, password: password })
    }

    // It can't be closed before it is done (D59).
    onClosing: close => close.accepted = Backend.progress.state === "done"

    Component.onCompleted: {
        Theme.mode = themeMode
        if (Backend.demo && startPage !== "language") {
            fullName = "Asha Roy"
            username = "asha"
            hostname = Backend.suggestHostname(username)
            password = "Blue-Lantern-42"
        }
    }

    Connections {
        target: Backend
        function onProgressChanged() {
            if (Backend.progress.state === "done") {
                win.password = ""     // not kept in memory longer than needed
                if (!Backend.demo)
                    quitTimer.start()
            }
        }
    }
    // The login screen comes next, with the new account.
    Timer { id: quitTimer; interval: 2500; onTriggered: Qt.quit() }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        WizardRail {
            Layout.fillHeight: true
            Layout.preferredWidth: 300
            subtitle: qsTr("Welcome")
            steps: win.stepLabels
            current: win.stepIndex
            finished: Backend.progress.state === "done"
            footnote: qsTr("Everything here can be changed later in %1.").arg(OsInfo.settingsName)
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Loader {
                id: pageLoader
                anchors.fill: parent
                sourceComponent: win.page === "account" ? accountPage : win.page === "finish" ? finishPage : languagePage
                onLoaded: enter.restart()
            }
            ParallelAnimation {
                id: enter
                NumberAnimation { target: pageLoader.item; property: "opacity"; from: 0; to: 1; duration: Theme.normal; easing.type: Easing.OutCubic }
                NumberAnimation { target: pageLoader.item; property: "x"; from: 24; to: 0; duration: Theme.slow; easing.type: Easing.OutCubic }
            }
        }
    }

    Component { id: languagePage; LanguagePage {} }
    Component { id: accountPage; AccountPage {} }
    Component { id: finishPage; FinishPage {} }

    ConfirmDialog { id: confirmDialog }
    Toast { id: toast }
}
