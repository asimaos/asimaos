import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as B
import Asima.Ui

// Asima Setup (D69): every set-up that brings something in from outside, after sign-in.
B.ApplicationWindow {
    id: win
    width: 1240
    height: 820
    minimumWidth: 980
    minimumHeight: 640
    visible: true
    title: qsTr("Asima Setup")
    color: Theme.window
    font.family: Theme.fontFamily

    property string startPage: "start"
    property string themeMode: "system"
    property string page: startPage

    // The areas (asimaos-official, 11 December 2026): the apps, five kinds; development's set-ups; other
    // systems' apps; Design (Plasma only: COSMIC's look is designed already) and Maintenance.
    readonly property var pages: [
        { key: "start", label: qsTr("Start"), icon: "go-home" },
        { key: "gaming", label: qsTr("Gaming"), icon: "applications-games", section: qsTr("Apps") },
        { key: "development", label: qsTr("Development"), icon: "applications-development-symbolic", section: qsTr("Apps") },
        { key: "ai", label: qsTr("AI"), icon: "dialog-messages", section: qsTr("Apps") },
        { key: "office", label: qsTr("Office"), icon: "applications-office-symbolic", section: qsTr("Apps") },
        { key: "kids", label: qsTr("Kids"), icon: "applications-education-symbolic", section: qsTr("Apps") },
        { key: "tools", label: qsTr("Developer tools"), icon: "utilities-terminal-symbolic", section: qsTr("Development set-ups") },
        { key: "containers", label: qsTr("Containers"), icon: "virtual-desktops", section: qsTr("Development set-ups") },
        { key: "machines", label: qsTr("Virtual machines"), icon: "computer", section: qsTr("Development set-ups") },
        { key: "windows", label: qsTr("Windows programs"), icon: "wine-symbolic", section: qsTr("Other systems' apps") },
        { key: "android", label: qsTr("Android apps"), icon: "smartphone", section: qsTr("Other systems' apps") }
    ].concat(Setup.desktop === "cosmic" ? [] : [{ key: "design", label: qsTr("Design"), icon: "draw-brush", section: qsTr("This computer") }])
     .concat([{ key: "maintenance", label: qsTr("Maintenance"), icon: "preferences-system", section: qsTr("This computer") }])

    function navigate(key) { page = key }
    function openPage(key) { page = key || "start" }
    function notify(message, tone) { toast.show(message, tone) }
    function confirm(options, callback) { confirmDialog.ask(options, callback) }
    // A kind of software as App Center's engine sees it: { id, title, ready, needsSetup }.
    function kind(id) { return (Backend.kinds || []).find(k => k.id === id) || ({}) }
    // Its set-up waits or runs in the queue.
    function settingUp(id) { return (Backend.job.queue || []).some(e => e.setUp && e.kind === id) }

    Component.onCompleted: Theme.mode = themeMode

    // A set-up keeps going with the window closed; Asima Setup ends after it.
    onClosing: close => {
        if (Backend.job.busy) {
            close.accepted = false
            win.hide()
        } else {
            Qt.quit()
        }
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        Sidebar {
            Layout.fillHeight: true
            appName: qsTr("Asima Setup")
            appSubtitle: qsTr("Set up what you need, once")
            appIcon: "setupasima"
            pages: win.pages
            current: win.page
            onNavigate: key => win.page = key

            JobCard { Layout.fillWidth: true }
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Loader {
                id: pageLoader
                anchors.fill: parent
                sourceComponent: {
                    switch (win.page) {
                    case "about": return aboutPage
                    case "windows": return windowsPage
                    case "android": return androidPage
                    case "tools": return toolsPage
                    case "containers": return containersPage
                    case "machines": return machinesPage
                    case "gaming": return gamingPage
                    case "development": return developmentPage
                    case "ai": return aiPage
                    case "office": return officePage
                    case "kids": return kidsPage
                    case "design": return Setup.desktop === "cosmic" ? startPage_ : designPage
                    case "look": return Setup.desktop === "cosmic" ? startPage_ : designPage   // its earlier name
                    case "maintenance":
                    case "more": return maintenancePage
                    default: return startPage_
                    }
                }
                onLoaded: enter.restart()
            }
            ParallelAnimation {
                id: enter
                NumberAnimation { target: pageLoader.item; property: "opacity"; from: 0; to: 1; duration: Theme.normal; easing.type: Easing.OutCubic }
                NumberAnimation { target: pageLoader.item; property: "y"; from: 10; to: 0; duration: Theme.slow; easing.type: Easing.OutCubic }
            }
        }
    }

    Component { id: startPage_; StartPage {} }
    Component { id: windowsPage; WindowsPage {} }
    Component { id: androidPage; AndroidPage {} }
    Component { id: toolsPage; ToolsPage {} }
    Component { id: containersPage; ContainersPage {} }
    Component { id: machinesPage; MachinesPage {} }
    Component {
        id: gamingPage
        CategoryPage {
            id: gaming
            pageKey: "gaming"
            title: qsTr("Gaming")
            subtitle: qsTr("Asima OS has the drivers, controllers and game mode; Asima Gaming looks after the scheduler and performance. Steam and these add the games.")
            listTitle: qsTr("Games and the apps around them")
            listIcon: "applications-games"
            Card {
                Layout.fillWidth: true
                title: qsTr("Windows games")
                subtitle: qsTr("Faugus Launcher runs them with Proton.")
                icon: "wine-symbolic"
                actions: [ DButton { text: qsTr("Set up Windows programs"); variant: "secondary"; onClicked: gaming.win.navigate("windows") } ]
            }
        }
    }
    Component {
        id: developmentPage
        CategoryPage {
            id: development
            pageKey: "development"
            title: qsTr("Development")
            subtitle: qsTr("Editors and tools from Flathub; the languages, containers and virtual machines are set up below, each in its own place.")
            listTitle: qsTr("Editors and tools")
            listIcon: "applications-development-symbolic"
            Card {
                Layout.fillWidth: true
                title: qsTr("Set-ups")
                subtitle: qsTr("The languages in your home folder, a whole Linux system per project, and other systems in a window.")
                icon: "run-build"
                actions: [
                    DButton { text: qsTr("Developer tools"); variant: "secondary"; onClicked: development.win.navigate("tools") },
                    DButton { text: qsTr("Containers"); variant: "secondary"; onClicked: development.win.navigate("containers") },
                    DButton { text: qsTr("Virtual machines"); variant: "secondary"; onClicked: development.win.navigate("machines") }
                ]
            }
        }
    }
    Component {
        id: aiPage
        CategoryPage {
            pageKey: "ai"
            title: qsTr("AI")
            subtitle: qsTr("AI apps that run on this computer, so what you ask stays here. Some can use online services too, when you choose them.")
            listTitle: qsTr("AI apps")
            listIcon: "dialog-messages"
        }
    }
    Component {
        id: officePage
        CategoryPage {
            pageKey: "office"
            title: qsTr("Office")
            subtitle: qsTr("Documents, email, notes and reading. Microsoft Office's files open in LibreOffice and ONLYOFFICE.")
            listTitle: qsTr("Office apps")
            listIcon: "applications-office-symbolic"
        }
    }
    Component {
        id: kidsPage
        CategoryPage {
            pageKey: "kids"
            title: qsTr("Kids")
            subtitle: qsTr("Learning, drawing and games for children. Give a child an account of their own, without administrator rights, in the desktop's settings.")
            listTitle: qsTr("For children")
            listIcon: "applications-education-symbolic"
        }
    }
    Component { id: designPage; DesignPage {} }
    Component { id: maintenancePage; MaintenancePage {} }
    Component {
        id: aboutPage
        AboutPage {
            appName: qsTr("Asima Setup")
            appIcon: "setupasima"
            summary: qsTr("Sets up what comes from outside Asima OS: Asima Hub and the apps for games, development, AI, the office and children; developer tools, containers and virtual machines; Windows programs and Android apps; Asima UI's looks; and the apps that keep this computer looked after.")
        }
    }

    ConfirmDialog { id: confirmDialog }
    Toast { id: toast }

    Connections {
        target: Backend
        function onToast(message, tone) { toast.show(message, tone) }
        // With the window closed: the notification says how a set-up ended, then Asima Setup ends.
        function onJobFinished(title, message, ok) {
            if (!win.visible)
                Setup.notify(title, message, ok)
        }
        function onJobChanged() {
            if (!win.visible && !Backend.job.busy)
                Qt.quit()
        }
    }
    Connections {
        target: Setup
        function onToast(message, tone) { toast.show(message, tone) }
    }
}
