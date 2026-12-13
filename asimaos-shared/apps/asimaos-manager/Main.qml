import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as B
import Asima.Ui

// Asima OS Manager (D69): this computer and its system in one app. Its pages talk to three
// engines: Backend (the device: power, display, sign-in, hardware, Shield; asimaos-managerd),
// Maintenance (health, versions, security, snapshots, changes, resets; asimaos-maintenanced) and
// Host (containers' and virtual machines' disk use, a graphics card for them, the ports).
B.ApplicationWindow {
    id: win
    width: 1320
    height: 860
    minimumWidth: 1024
    minimumHeight: 680
    visible: true
    title: qsTr("Asima OS Manager")
    color: Theme.window
    font.family: Theme.fontFamily

    property string startPage: "home"
    // Started by the sign-in safety net: the version whose desktop kept failing (Versions page).
    property string trouble: ""
    property string themeMode: "system"
    property string page: startPage

    readonly property bool handheld: Backend.device.type === "handheld"
    readonly property var pages: [
        { key: "home", label: qsTr("Home"), icon: "go-home" },
        { key: "overview", label: qsTr("Status"), icon: "speedometer", section: qsTr("System") },
        { key: "health", label: qsTr("Health"), icon: "office-chart-line", section: qsTr("System") },
        { key: "versions", label: qsTr("Versions"), icon: "edit-undo-history", section: qsTr("System"),
          badge: Maintenance.startMenu.unfinished ? "!" : "", badgeTone: "warn" },
        { key: "snapshots", label: qsTr("Snapshots"), icon: "view-history", section: qsTr("System") },
        { key: "changes", label: qsTr("System changes"), icon: "document-edit", section: qsTr("System"),
          badge: Maintenance.changes.length > 0 ? String(Maintenance.changes.length) : "", badgeTone: "neutral" },
        { key: "power", label: qsTr("Power & Battery"), icon: "battery-080", section: qsTr("This computer") },
        { key: "display", label: qsTr("Display"), icon: "monitor", section: qsTr("This computer") },
        { key: "hardware", label: qsTr("Hardware"), icon: "view-process-system", section: qsTr("This computer") },
        { key: "storage", label: qsTr("Disk use"), icon: "drive-harddisk-symbolic", section: qsTr("This computer") },
        { key: "security", label: qsTr("Security"), icon: "object-locked", section: qsTr("Protection") },
        { key: "biometrics", label: qsTr("Sign-in & Biometrics"), icon: "fingerprint", section: qsTr("Protection") },
        { key: "shield", label: qsTr("Shield"), icon: "security-high", section: qsTr("Protection") },
        { key: "ports", label: qsTr("Ports"), icon: "network-server", section: qsTr("Protection") },
        { key: "reset", label: qsTr("Reset"), icon: "edit-reset", section: qsTr("Danger zone") }
    ]

    function navigate(key) { page = key }
    function notify(message, tone) { toast.show(message, tone) }
    function confirm(options, callback) { confirmDialog.ask(options, callback) }
    function deviceIcon() {
        switch (Backend.device.type) {
        case "handheld": return "smartphone"
        case "laptop": return "computer-laptop"
        case "tablet": return "tablet"
        default: return "computer"
        }
    }

    Component.onCompleted: Theme.mode = themeMode
    // Another app may have changed something meanwhile (an update installed, a version chosen).
    onActiveChanged: if (active) Maintenance.refresh()

    RowLayout {
        anchors.fill: parent
        spacing: 0

        Sidebar {
            Layout.fillHeight: true
            appName: qsTr("Asima OS Manager")
            appSubtitle: Backend.device.model || ("Asima OS " + (Maintenance.system.version || ""))
            appIcon: "manager"
            pages: win.pages
            current: win.page
            onNavigate: key => win.page = key

            // This computer and how the system is: always in view.
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: footer.implicitHeight + 24
                radius: Theme.radiusL - 2
                color: Theme.surface
                border.width: 1
                border.color: Theme.border
                ColumnLayout {
                    id: footer
                    anchors.fill: parent
                    anchors.margins: 12
                    spacing: 10
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10
                        IconTile { name: win.deviceIcon(); tone: "accent"; size: 32 }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            UiText {
                                text: Backend.device.typeLabel || ""
                                variant: "small"
                                font.weight: Font.DemiBold
                                Layout.fillWidth: true
                                elide: Text.ElideRight
                            }
                            UiText {
                                text: Backend.battery.present ? qsTr("Battery %1 %").arg(Backend.battery.percent)
                                                              : (Backend.demo ? qsTr("Demo device") : qsTr("Plugged in"))
                                variant: "caption"
                                tone: "muted"
                                Layout.fillWidth: true
                                elide: Text.ElideRight
                            }
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10
                        StatusGlyph { tone: Maintenance.system.health || "info"; size: 20 }
                        UiText {
                            text: Maintenance.system.healthShort || (Maintenance.system.health === "ok" ? qsTr("System healthy") : qsTr("Limited view"))
                            variant: "caption"
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                        }
                    }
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
                    case "about": return aboutPage
                    case "overview": return overviewPage
                    case "health": return healthPage
                    case "versions": return versionsPage
                    case "snapshots": return snapshotsPage
                    case "backups": return snapshotsPage
                    case "changes": return changesPage
                    case "power": return powerPage
                    case "display": return displayPage
                    case "hardware": return hardwarePage
                    case "storage": return storagePage
                    case "security": return securityPage
                    case "biometrics": return biometricsPage
                    case "shield": return shieldPage
                    case "ports": return portsPage
                    case "reset": return resetPage
                    default: return homePage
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

    Component { id: homePage; HomePage {} }
    Component { id: overviewPage; OverviewPage {} }
    Component { id: healthPage; HealthPage {} }
    Component { id: versionsPage; VersionsPage {} }
    Component { id: snapshotsPage; SnapshotsPage {} }
    Component { id: changesPage; ChangesPage {} }
    Component { id: powerPage; PowerPage {} }
    Component { id: displayPage; DisplayPage {} }
    Component { id: hardwarePage; HardwarePage {} }
    Component { id: storagePage; StoragePage {} }
    Component { id: securityPage; SecurityPage {} }
    Component { id: biometricsPage; BiometricsPage {} }
    Component { id: shieldPage; ShieldPage {} }
    Component { id: portsPage; PortsPage {} }
    Component { id: resetPage; ResetPage {} }
    Component {
        id: aboutPage
        AboutPage {
            appName: qsTr("Asima OS Manager")
            appIcon: "manager"
            summary: qsTr("This computer and its system in one place: health, versions, security, snapshots and resets; power and battery, display, sign-in, hardware, disk use, Shield and the ports.")
        }
    }

    ConfirmDialog { id: confirmDialog }
    Toast { id: toast }

    Connections {
        target: Backend
        function onToast(message, tone) { toast.show(message, tone) }
    }
    Connections {
        target: Maintenance
        function onToast(message, tone) { toast.show(message, tone) }
    }
    Connections {
        target: Host
        function onToast(message, tone) { toast.show(message, tone) }
    }
    Connections {
        target: Fingerprint
        function onFinished(ok, message) { toast.show(message, ok ? "ok" : "warn") }
    }
    Connections {
        target: Face
        function onFinished(ok, message) { toast.show(message, ok ? "ok" : "warn") }
    }
}
