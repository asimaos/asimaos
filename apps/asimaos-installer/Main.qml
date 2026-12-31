import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as B
import Asima.Ui

B.ApplicationWindow {
    id: win
    width: 1320
    height: 860
    minimumWidth: 1024
    minimumHeight: 680
    visible: true
    title: repairing ? qsTr("Repair this computer") : qsTr("Install Asima OS")
    color: Theme.window
    font.family: Theme.fontFamily

    property string startPage: "welcome"
    property string themeMode: "system"
    property string demoState: ""
    property string autotestTarget: ""     // developer test only (--dry-run --autotest-target)

    // Installing, or "Repair this computer" (D55) with its own steps.
    property string page: startPage
    readonly property bool repairing: page.startsWith("repair")
    readonly property var stepKeys: repairing ? ["repair-disk", "repair-choice", "repair-run"]
                                              : ["welcome", "disk", "encryption", "summary", "install"]
    readonly property var stepLabels: repairing ? [qsTr("Disk"), qsTr("What to do"), qsTr("Repair")]
                                                : [qsTr("Welcome"), qsTr("Disk"), qsTr("Encryption"), qsTr("Summary"), qsTr("Install")]
    readonly property int stepIndex: page === "done" ? stepKeys.length - 1 : Math.max(0, stepKeys.indexOf(page))

    // ── The user's choices: only what can't change later (D59); the language, keyboard, time zone,
    // computer name and account are asked by the set-up at the first start.
    property string disk: Backend.defaults.disk || ""
    property bool encrypt: true              // on by default, never mandatory (decision D9)
    property string passphrase: ""           // typed with `keyboard`, as at every start
    property string keyboard: "us"           // the keyboard the passphrase is made and typed with (D59)
    // The repair's choices.
    property string repairDisk: ""
    property string repairPassphrase: ""
    property bool repairInstallStick: false
    property bool repairRestoreAccount: false

    readonly property bool encryptionReady: !encrypt || passphrase.length >= 8

    function go(key) { page = key }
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
    function diskInfo() { return Backend.disks.find(d => d.path === disk) || ({}) }
    function confirm(options, callback) { confirmDialog.ask(options, callback) }
    function openRepair() {
        Backend.findRepairDisks()
        page = "repair-disk"
    }
    function startRepair() {
        Backend.startRepair({ disk: repairDisk, passphrase: repairPassphrase,
                              installStick: repairInstallStick, restoreAccount: repairRestoreAccount })
        repairPassphrase = ""    // not kept in memory longer than needed
        page = "repair-run"
    }
    function startInstall() {
        Backend.startInstall({ disk: disk, encrypt: encrypt, passphrase: encrypt ? passphrase : "", keyboard: keyboard })
        passphrase = ""   // secrets are not kept in memory longer than needed
        page = "install"
    }

    Component.onCompleted: {
        Theme.mode = themeMode
        if (demoState.startsWith("repair-")) {
            repairDisk = "/dev/nvme0n1"
            repairInstallStick = true
        }
        if (demoState.indexOf("filled") >= 0)
            passphrase = "Blue-Lantern-42"
        if (demoState.indexOf("plain") >= 0)
            encrypt = false
        if (autotestTarget.length > 0) {
            disk = autotestTarget
            passphrase = "integration-test-passphrase"
            startInstall()
        }
    }

    Connections {
        target: Backend
        function onInstallChanged() {
            if (Backend.install.state === "done" && win.page === "install")
                doneTimer.start()
        }
        function onToast(message, tone) { toast.show(message, tone) }
    }
    Timer { id: doneTimer; interval: 900; onTriggered: win.page = "done" }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        WizardRail {
            Layout.fillHeight: true
            Layout.preferredWidth: 300
            subtitle: win.repairing ? qsTr("Repair · %1").arg(OsInfo.displayVersion(Backend.repair.stick || Backend.system.version || ""))
                      : Backend.demo ? qsTr("Installer · demo") : qsTr("Installer · %1").arg(OsInfo.displayVersion(Backend.system.version || ""))
            steps: win.stepLabels
            current: win.stepIndex
            finished: win.page === "done" || (win.page === "repair-run" && Backend.repair.state === "ok")
            footnote: {
                if (win.repairing)
                    return win.page === "repair-run" && Backend.repair.state === "working"
                           ? qsTr("Please keep the computer switched on.") : qsTr("Nobody's files are touched.")
                if (win.stepIndex < win.stepKeys.length - 1)
                    return qsTr("Nothing on your disks changes until you press Install.")
                switch (Backend.install.state) {
                case "done": return win.encrypt ? qsTr("Your disk is encrypted with your passphrase.")
                                                : qsTr("Asima OS is on your disk.")
                case "error": return qsTr("Your other disks were not touched.")
                default: return qsTr("Please keep the computer switched on.")
                }
            }
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            Loader {
                id: pageLoader
                anchors.fill: parent
                sourceComponent: {
                    switch (win.page) {
                    case "disk": return diskPage
                    case "encryption": return encryptionPage
                    case "summary": return summaryPage
                    case "install": return installPage
                    case "done": return donePage
                    case "repair-disk": return repairDiskPage
                    case "repair-choice": return repairChoicePage
                    case "repair-run": return repairRunPage
                    default: return welcomePage
                    }
                }
                onLoaded: enter.restart()
            }
            ParallelAnimation {
                id: enter
                NumberAnimation { target: pageLoader.item; property: "opacity"; from: 0; to: 1; duration: Theme.normal; easing.type: Easing.OutCubic }
                NumberAnimation { target: pageLoader.item; property: "x"; from: 24; to: 0; duration: Theme.slow; easing.type: Easing.OutCubic }
            }
        }
    }

    Component { id: welcomePage; WelcomePage {} }
    Component { id: diskPage; DiskPage {} }
    Component { id: encryptionPage; EncryptionPage {} }
    Component { id: summaryPage; SummaryPage {} }
    Component { id: installPage; InstallPage {} }
    Component { id: donePage; DonePage {} }
    Component { id: repairDiskPage; RepairDiskPage {} }
    Component { id: repairChoicePage; RepairChoicePage {} }
    Component { id: repairRunPage; RepairRunPage {} }

    ConfirmDialog { id: confirmDialog }
    Toast { id: toast }
}
