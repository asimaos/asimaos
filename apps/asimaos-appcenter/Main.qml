import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as B
import Asima.Ui

// Asima App Center (D56): a search that stays at the top, the categories in the side panel, and
// the apps of every kind in two columns (Stable 1.12, after Ubuntu's App Center).
B.ApplicationWindow {
    id: win
    width: 1320
    height: 860
    minimumWidth: 1000
    minimumHeight: 660
    visible: true
    title: qsTr("Asima App Center")
    color: Theme.window
    font.family: Theme.fontFamily

    property string startPage: "store"
    property string themeMode: "system"
    property string page: startPage
    property string category: "all"

    readonly property var pages: [
        { key: "store", label: qsTr("Explore"), icon: "starred" }
    ].concat(Backend.purposes.filter(p => p.id !== "all").map(p => ({ key: "cat:" + p.id, label: p.title, icon: p.icon, section: qsTr("Categories") })))
     .concat([
        { key: "installed", label: qsTr("Installed"), icon: "view-list-details", section: qsTr("Your apps") },
        { key: "updates", label: qsTr("Updates"), icon: "update-none", section: qsTr("Your apps"),
          badge: (Backend.updates.total || 0) > 0 ? String(Backend.updates.total) : "", badgeTone: "accent" },
        { key: "sources", label: qsTr("Sources"), icon: "network-server", section: qsTr("Your apps") }
    ]).concat(Backend.file.path ? [{ key: "file", label: qsTr("App file"), icon: "document-open", section: qsTr("Your apps") }] : [])

    // A category is the Apps page showing it; a search shows every kind's results there too.
    function showCategory(id) {
        category = id
        search.text = ""
        Backend.setPurpose(id)
        navigate("store")
    }
    function navigate(key) {
        Backend.closeDetails()
        page = key
    }
    function confirm(options, callback) { confirmDialog.ask(options, callback) }

    Component.onCompleted: Theme.mode = themeMode

    RowLayout {
        anchors.fill: parent
        spacing: 0

        Sidebar {
            Layout.fillHeight: true
            appName: qsTr("Asima App Center")
            appSubtitle: qsTr("Every kind of app")
            appIcon: "appcenter"
            pages: win.pages
            current: win.page === "store" && !Backend.query ? (win.category === "all" ? "store" : "cat:" + win.category) : win.page
            onNavigate: key => key === "store" ? win.showCategory("all")
                             : key.startsWith("cat:") ? win.showCategory(key.slice(4))
                             : win.navigate(key)

            // The change running now, and how many wait after it.
            Rectangle {
                visible: !!Backend.job.busy
                Layout.fillWidth: true
                implicitHeight: jobRow.implicitHeight + 24
                radius: Theme.radiusL - 2
                color: Theme.surface
                border.width: 1
                border.color: Theme.border
                RowLayout {
                    id: jobRow
                    anchors.fill: parent
                    anchors.margins: 12
                    spacing: 10
                    Spinner { size: 20; Layout.alignment: Qt.AlignTop }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6
                            UiText { text: Backend.job.title || ""; variant: "small"; font.weight: Font.DemiBold; Layout.fillWidth: true; elide: Text.ElideRight }
                            UiText {
                                visible: (Backend.job.percent ?? -1) >= 0
                                text: qsTr("%1 %").arg(Backend.job.percent ?? 0)
                                variant: "caption"
                                tone: "muted"
                            }
                        }
                        UiText {
                            text: (Backend.job.detail || "") + ((Backend.job.waiting || 0) > 0 ? " · " + qsTr("%n more waiting", "", Backend.job.waiting) : "")
                            variant: "caption"
                            tone: "muted"
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                        }
                        // How far it is, from the tool itself (Flatpak, Snap, downloads); moving
                        // while a tool doesn't say. Closing the window doesn't stop it.
                        DProgressBar {
                            Layout.fillWidth: true
                            Layout.topMargin: 6
                            implicitHeight: 4
                            value: Math.max(0, Backend.job.percent ?? 0) / 100
                            indeterminate: (Backend.job.percent ?? -1) < 0
                        }
                    }
                }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            // The search, in the middle of a bar that never scrolls away.
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 68
                color: Theme.window
                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }
                DTextField {
                    id: search
                    anchors.centerIn: parent
                    width: Math.min(560, parent.width - 48)
                    placeholderText: qsTr("Search every kind of app")
                    inputMethodHints: Qt.ImhNoPredictiveText
                    onAccepted: {
                        if (text.trim().length === 0)
                            return win.showCategory(win.category)
                        Backend.search(text)
                        win.navigate("store")
                    }
                    Accessible.name: qsTr("Search every kind of app")
                }
            }

            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Loader {
                    id: pageLoader
                    anchors.fill: parent
                    sourceComponent: {
                        if (Backend.details.id)
                            return detailsPage
                        switch (win.page) {
                        case "about": return aboutPage
                        case "installed": return installedPage
                        case "updates": return updatesPage
                        case "file": return filePage
                        case "sources": return sourcesPage
                        default: return storePage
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
    }

    Component { id: storePage; StorePage {} }
    Component { id: installedPage; InstalledPage {} }
    Component { id: updatesPage; UpdatesPage {} }
    Component { id: filePage; FilePage {} }
    Component { id: sourcesPage; SourcesPage {} }
    Component { id: detailsPage; DetailsPage {} }
    Component { id: aboutPage; AboutPage { appName: qsTr("Asima App Center"); appIcon: "appcenter"; summary: qsTr("Every kind of software for Linux in one place.") } }

    // An app file dropped anywhere on the window: what it is, then installing it.
    DropArea {
        anchors.fill: parent
        keys: ["text/uri-list"]
        onDropped: drop => {
            if (!drop.hasUrls)
                return
            Backend.openDropped(drop.urls[0])
            win.page = "file"
            drop.acceptProposedAction()
        }
    }

    ConfirmDialog { id: confirmDialog }
    Toast { id: toast }

    Connections {
        target: Backend
        function onToast(message, tone) { toast.show(message, tone) }
        // Asima Hub's requests: nothing changes before the person says so.
        function onInstallRequested(items) {
            win.confirm({
                title: qsTr("Install these apps?"),
                text: qsTr("Asima Hub asks to install:") + "\n" + items.map(i => "•  " + i.name).join("\n"),
                icon: "download",
                confirmText: qsTr("Install")
            }, () => Backend.installAll(items))
        }
        function onLookRequested(look) {
            win.confirm({
                title: qsTr("Change your desktop's look?"),
                text: qsTr("Asima Hub asks to apply %1: %2. It goes into your home folder only, and Undo puts your earlier look back.")
                      .arg(look.title).arg(look.parts.map(p => p.name).join(", ")),
                icon: "preferences-desktop-theme-global",
                confirmText: qsTr("Apply")
            }, () => Backend.applyLook(look))
        }
        function onUndoLookRequested() {
            win.confirm({
                title: qsTr("Put your earlier look back?"),
                text: qsTr("%1 is taken out of your home folder, and your look is as it was before.").arg(Backend.look.title),
                icon: "edit-undo",
                confirmText: qsTr("Undo")
            }, () => Backend.undoLook())
        }
    }
}
