pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as B
import QtQuick.Dialogs
import Asima.Ui

DPage {
    id: page
    title: qsTr("Health")
    subtitle: qsTr("The checks that keep Asima OS reliable, and when they last ran.")

    startAt: Backend.uiHint === "health-report" ? crashCard : null
    readonly property var win: B.ApplicationWindow.window
    readonly property int total: Backend.health.length
    readonly property int passed: Backend.health.filter(h => h.tone === "ok").length
    readonly property var load: Backend.load
    readonly property var start: Backend.startTime
    function secs(v) { return v >= 60 ? qsTr("%1 min %2 s").arg(Math.floor(v / 60)).arg(Math.round(v % 60)) : qsTr("%1 s").arg(v.toFixed(1)) }
    function phaseName(id) {
        switch (id) {
        case "firmware": return qsTr("The computer's firmware")
        case "loader": return qsTr("The start menu")
        case "kernel": return qsTr("The Linux kernel")
        case "initrd": return qsTr("Start-up image (includes typing the disk passphrase)")
        case "userspace": return qsTr("The system and the desktop's services")
        default: return id
        }
    }

    Component.onCompleted: Backend.readHealthExtras()

    headerActions: [
        DButton {
            text: Backend.checking ? qsTr("Checking…") : qsTr("Run full check")
            variant: "primary"
            iconName: "kt-check-data"
            busy: Backend.checking
            enabled: !Backend.checking
            onClicked: Backend.runHealthCheck()
        }
    ]

    Card {
        Layout.fillWidth: true
        padding: 24

        RowLayout {
            Layout.fillWidth: true
            spacing: 24
            StatusRing {
                size: 96
                thickness: 9
                value: page.total > 0 ? page.passed / page.total : 0
                color: page.passed === page.total ? Theme.ok : Theme.warn
                UiText {
                    anchors.centerIn: parent
                    text: page.passed + "/" + page.total
                    variant: "subtitle"
                    font.weight: Font.Bold
                }
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4
                UiText {
                    text: page.passed === page.total ? qsTr("All checks passed")
                                                     : qsTr("%1 checks need attention").arg(page.total - page.passed)
                    variant: "subtitle"
                }
                UiText {
                    text: Backend.checking ? qsTr("Checking system files, boot, disk and security…")
                                           : qsTr("Last full check: %1").arg(Backend.system.lastCheck || qsTr("never"))
                    tone: "muted"
                }
                DProgressBar {
                    visible: Backend.checking
                    indeterminate: true
                    Layout.fillWidth: true
                    Layout.topMargin: 8
                }
            }
        }
    }

    Card {
        Layout.fillWidth: true
        title: qsTr("Checks")
        icon: "kt-check-data"
        tone: "ok"
        spacing: 0

        Repeater {
            model: Backend.health
            delegate: ListRow {
                required property var modelData
                required property int index
                Layout.fillWidth: true
                iconName: modelData.icon
                title: modelData.title
                subtitle: modelData.detail
                value: modelData.value
                tone: modelData.tone
                separator: index < page.total - 1
            }
        }
    }

    // A version that failed to start (and was left by itself), and kernel crashes.
    Card {
        id: crashCard
        Layout.fillWidth: true
        // Failures a later start got past are history (Stable 1.12): they no longer make the card a warning.
        readonly property int open: Backend.crashes.filter(c => !c.resolved).length
        title: qsTr("Failed starts and crashes")
        subtitle: Backend.crashes.length === 0 ? qsTr("None. Asima OS started properly every time.")
                : crashCard.open === 0 ? qsTr("All fixed: Asima OS has started properly since. Kept here as history until you clear it.")
                : qsTr("Asima OS went back to a working version by itself. This is what happened.")
        icon: "dialog-warning"
        tone: crashCard.open === 0 ? "ok" : "warn"
        spacing: 0
        actions: [
            DButton {
                visible: Backend.crashes.length > 0
                text: qsTr("Clear old results")
                iconName: "edit-clear-history"
                onClicked: page.win.confirm({
                    title: qsTr("Clear the record of failed starts and crashes?"),
                    text: qsTr("They are forgotten here and in the problem report. Nothing else changes; a new failure is recorded again."),
                    icon: "edit-clear-history", tone: "warn", confirmText: qsTr("Clear")
                }, () => Backend.clearHealthHistory())
            }
        ]

        Repeater {
            model: Backend.crashes
            delegate: ColumnLayout {
                id: crash
                required property var modelData
                required property int index
                Layout.fillWidth: true
                spacing: 8
                ListRow {
                    Layout.fillWidth: true
                    iconName: crash.modelData.kind === "crash" ? "dialog-error" : "system-reboot"
                    iconTone: crash.modelData.resolved ? "muted" : crash.modelData.kind === "crash" ? "error" : "warn"
                    title: crash.modelData.title
                    subtitle: crash.modelData.when + " · " + crash.modelData.detail
                              + (crash.modelData.resolved ? " · " + qsTr("fixed since") : "")
                    separator: crash.index < Backend.crashes.length - 1 && !crash.modelData.log
                }
                Rectangle {
                    visible: !!crash.modelData.log
                    Layout.fillWidth: true
                    Layout.bottomMargin: 8
                    implicitHeight: logText.implicitHeight + 20
                    radius: Theme.radiusS
                    color: Theme.surfaceAlt
                    border.color: Theme.border
                    UiText {
                        id: logText
                        anchors.fill: parent
                        anchors.margins: 10
                        text: crash.modelData.log || ""
                        font.family: "Noto Sans Mono"
                        font.pixelSize: Theme.textXs
                        wrapMode: Text.WrapAnywhere
                    }
                }
            }
        }
    }

    // Made on this computer, read and edited by the person, saved or copied by them.
    Card {
        Layout.fillWidth: true
        title: qsTr("Problem report")
        subtitle: qsTr("Collects the versions, the health check, failed starts and recent errors. You read and edit it before saving it; nothing is sent.")
        icon: "document-edit"
        tone: "info"
        actions: [
            DButton {
                text: Backend.reporting ? qsTr("Collecting…") : Backend.report.length > 0 ? qsTr("Make it again") : qsTr("Make a report")
                variant: Backend.report.length > 0 ? "ghost" : "primary"
                iconName: "document-new"
                busy: Backend.reporting
                enabled: !Backend.reporting
                onClicked: Backend.makeReport()
            }
        ]

        Connections {
            target: Backend
            function onReportChanged() { reportText.text = Backend.report }
        }
        B.ScrollView {
            visible: Backend.report.length > 0
            Layout.fillWidth: true
            Layout.preferredHeight: 320
            B.TextArea {
                id: reportText
                text: Backend.report
                font.family: "Noto Sans Mono"
                font.pixelSize: Theme.textXs
                wrapMode: TextEdit.Wrap
                color: Theme.text
                selectByMouse: true
                background: Rectangle { color: Theme.surfaceAlt; radius: Theme.radiusS; border.color: Theme.border }
            }
        }
        RowLayout {
            visible: Backend.report.length > 0
            spacing: 10
            DButton { text: qsTr("Save…"); variant: "primary"; iconName: "document-save"; onClicked: saveDialog.open() }
            DButton { text: qsTr("Copy"); variant: "secondary"; iconName: "edit-copy"; onClicked: Backend.copyText(reportText.text) }
            UiText { text: qsTr("Asima Hub can send it for you."); tone: "muted" }
        }
        FileDialog {
            id: saveDialog
            title: qsTr("Save the problem report")
            fileMode: FileDialog.SaveFile
            defaultSuffix: "txt"
            nameFilters: [qsTr("Text files (*.txt)")]
            currentFile: "asimaos-problem-report.txt"
            onAccepted: Backend.saveReport(reportText.text, selectedFile)
        }
    }

    // ── The disks over time (Stable 1.12) ─────────────────────────────────────
    Repeater {
        model: Backend.disks
        delegate: Card {
            id: disk
            required property var modelData
            readonly property bool failing: modelData.passed === false || modelData.newErrors > 0
            Layout.fillWidth: true
            title: modelData.model
            subtitle: (modelData.kind === "ssd" ? qsTr("SSD") : qsTr("Hard disk")) + " · " + modelData.device
                      + (modelData.written > 0 ? " · " + qsTr("%1 written").arg(Theme.bytes(modelData.written)) : "")
            icon: "drive-harddisk-symbolic"
            tone: failing ? "error" : modelData.used >= 80 ? "warn" : "ok"
            actions: [ StatusPill { text: disk.failing ? qsTr("Back up now") : qsTr("Healthy"); tone: disk.failing ? "error" : "ok" } ]
            InfoBanner {
                visible: disk.failing
                Layout.fillWidth: true
                tone: "error"
                title: disk.modelData.passed === false ? qsTr("The disk says it is failing") : qsTr("The disk reports new errors")
                text: disk.modelData.passed === false
                      ? qsTr("Copy your files to another disk now and replace this one. Asima Maintenance's backup does it for you.")
                      : qsTr("%n new error(s) since %1. A disk whose errors keep growing often fails soon: keep a backup and plan to replace it.", "", disk.modelData.newErrors)
                            .arg(disk.modelData.since)
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 28
                ColumnLayout {
                    visible: disk.modelData.kind === "ssd"
                    spacing: 2
                    UiText { text: qsTr("Wear"); variant: "small"; tone: "muted" }
                    UiText { text: qsTr("%1 % of its rated life").arg(disk.modelData.used); variant: "subtitle" }
                }
                ColumnLayout {
                    spacing: 2
                    UiText { text: qsTr("Errors"); variant: "small"; tone: "muted" }
                    UiText { text: String(disk.modelData.errors); variant: "subtitle" }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    UiText { text: qsTr("At this pace"); variant: "small"; tone: "muted"; visible: disk.modelData.kind === "ssd" }
                    UiText {
                        visible: disk.modelData.kind === "ssd"
                        Layout.fillWidth: true
                        text: disk.modelData.yearsLeft < 0 ? qsTr("Known after a few months of use")
                              : disk.modelData.yearsLeft > 10 ? qsTr("More than 10 years of use left")
                              : qsTr("About %n year(s) of use left", "", Math.max(1, Math.round(disk.modelData.yearsLeft)))
                        variant: "subtitle"
                        wrapMode: Text.WordWrap
                    }
                }
            }
            LineChart {
                visible: disk.modelData.kind === "ssd" && (disk.modelData.wear || []).length > 1
                Layout.fillWidth: true
                implicitHeight: 130
                points: disk.modelData.wear || []
                from: 0
                to: Math.max(10, Math.ceil((disk.modelData.used + 5) / 10) * 10)
                color: disk.failing ? Theme.error : Theme.ok
            }
            UiText {
                Layout.fillWidth: true
                text: qsTr("Watched since %1. Asima OS reads the disk's own health report every week.").arg(disk.modelData.since)
                variant: "small"
                tone: "subtle"
                wrapMode: Text.WordWrap
            }
        }
    }

    // ── Why is the fan loud? (Stable 1.12) ────────────────────────────────────
    Card {
        Layout.fillWidth: true
        title: qsTr("Why is the fan loud?")
        subtitle: qsTr("What keeps the processor busy right now: apps, the system's services and the kernel.")
        icon: "speedometer"
        tone: (page.load.busy || 0) > 0.6 ? "warn" : "info"
        spacing: 0
        actions: [
            DButton {
                text: page.load.measuring ? qsTr("Measuring…") : page.load.users ? qsTr("Measure again") : qsTr("Measure")
                variant: "ghost"
                iconName: "view-refresh"
                enabled: !page.load.measuring
                onClicked: Backend.measureLoad()
            },
            DButton {
                text: qsTr("System Monitor")
                variant: "ghost"
                iconName: "utilities-system-monitor"
                onClicked: Backend.openApp("plasma-systemmonitor")
            }
        ]
        RowLayout {
            visible: !!page.load.users
            Layout.fillWidth: true
            Layout.bottomMargin: 8
            spacing: 28
            ColumnLayout {
                spacing: 2
                UiText { text: qsTr("Processor busy"); variant: "small"; tone: "muted" }
                UiText { text: Math.round((page.load.busy || 0) * 100) + " %"; variant: "subtitle" }
            }
            Repeater {
                model: Object.keys(page.load.temps || {}).filter(k => ["cpu", "gpu"].includes(k))
                delegate: ColumnLayout {
                    id: temp
                    required property var modelData
                    spacing: 2
                    UiText { text: temp.modelData === "cpu" ? qsTr("Processor") : qsTr("Graphics"); variant: "small"; tone: "muted" }
                    UiText { text: page.load.temps[temp.modelData] + " °C"; variant: "subtitle" }
                }
            }
            Repeater {
                model: page.load.fans || []
                delegate: ColumnLayout {
                    id: fan
                    required property var modelData
                    spacing: 2
                    UiText { text: fan.modelData.label; variant: "small"; tone: "muted" }
                    UiText { text: fan.modelData.rpm + " rpm"; variant: "subtitle" }
                }
            }
            Item { Layout.fillWidth: true }
        }
        Repeater {
            model: page.load.users || []
            delegate: ListRow {
                required property var modelData
                required property int index
                Layout.fillWidth: true
                iconName: modelData.icon
                title: modelData.name
                subtitle: modelData.kind === "service" ? qsTr("A system service") : modelData.kind === "kernel" ? qsTr("Drivers and the kernel's own work")
                          : modelData.kind === "program" ? qsTr("A program") : qsTr("An app")
                value: qsTr("%1 % of one core").arg(modelData.core)
                separator: index < page.load.users.length - 1
            }
        }
        UiText {
            visible: !page.load.users && !page.load.measuring
            text: qsTr("Measure for a few seconds while the fan is loud.")
            tone: "muted"
        }
        UiText {
            visible: !!page.load.users && page.load.users.length === 0
            text: qsTr("Nothing used the processor noticeably just now. A loud fan with an idle processor often means dust in the air vents.")
            tone: "muted"
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
        }
    }

    // ── The last start (Stable 1.12) ─────────────────────────────────────────
    Card {
        visible: (page.start.phases || []).length > 0
        Layout.fillWidth: true
        title: qsTr("The last start took %1").arg(page.secs(page.start.total || 0))
        subtitle: qsTr("From switching on to the sign-in screen. Services start side by side, so the slowest ones show where to look.")
        icon: "chronometer"
        tone: "info"
        spacing: 0
        GridLayout {
            Layout.fillWidth: true
            columns: page.contentWidth > 860 ? 2 : 1
            columnSpacing: 28
            ColumnLayout {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                Layout.alignment: Qt.AlignTop
                spacing: 0
                UiText { text: qsTr("Step by step"); font.weight: Font.Medium; Layout.bottomMargin: 4 }
                Repeater {
                    model: page.start.phases || []
                    delegate: ListRow {
                        required property var modelData
                        required property int index
                        Layout.fillWidth: true
                        title: page.phaseName(modelData.id)
                        value: page.secs(modelData.seconds)
                        separator: index < page.start.phases.length - 1
                    }
                }
            }
            ColumnLayout {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                Layout.alignment: Qt.AlignTop
                spacing: 0
                UiText { text: qsTr("Slowest services"); font.weight: Font.Medium; Layout.bottomMargin: 4 }
                Repeater {
                    model: page.start.slowest || []
                    delegate: ListRow {
                        required property var modelData
                        required property int index
                        Layout.fillWidth: true
                        title: modelData.name
                        value: page.secs(modelData.seconds)
                        separator: index < page.start.slowest.length - 1
                    }
                }
            }
        }
    }

    // ── The self-maintenance, and when it runs (Stable 1.12) ─────────────────
    Card {
        visible: Backend.timers.length > 0
        Layout.fillWidth: true
        title: qsTr("Automatic maintenance")
        subtitle: qsTr("Runs quietly in the background. A computer that is off at the time catches up soon after it starts.")
        icon: "clock"
        tone: "info"
        spacing: 0
        RowLayout {
            Layout.fillWidth: true
            Layout.bottomMargin: 10
            spacing: 12
            UiText { text: qsTr("When"); font.weight: Font.Medium }
            ChoiceChips {
                Layout.fillWidth: true
                options: [{ id: "any", title: qsTr("Any time") }, { id: "night", title: qsTr("At night (01:00–04:00)") },
                          { id: "evening", title: qsTr("In the evening (19:00–22:00)") }]
                current: Backend.maintenanceWindow.window || "any"
                onPicked: id => Backend.setMaintenanceWindow(id, !!Backend.maintenanceWindow.pluggedIn)
            }
        }
        ListRow {
            Layout.fillWidth: true
            iconName: "battery-ac-adapter"
            title: qsTr("Back up only on the charger")
            subtitle: qsTr("On battery, the automatic backup waits for the next day. “Back up now” always runs.")
            DSwitch {
                checked: !!Backend.maintenanceWindow.pluggedIn
                onToggled: Backend.setMaintenanceWindow(Backend.maintenanceWindow.window || "any", checked)
                Accessible.name: qsTr("Back up only on the charger")
            }
        }
        Repeater {
            model: Backend.timers
            delegate: ListRow {
                required property var modelData
                required property int index
                Layout.fillWidth: true
                title: modelData.title
                subtitle: modelData.last ? qsTr("%1 · last: %2").arg(modelData.every).arg(modelData.last) : modelData.every
                value: modelData.next ? qsTr("Next: %1").arg(modelData.next) : ""
                separator: index < Backend.timers.length - 1
            }
        }
    }

    // Freeing space is done where the software is (D56, D57): apps in Asima App Center,
    // containers and virtual machines in Asima Dev.
    Card {
        Layout.fillWidth: true
        title: qsTr("Free up space")
        subtitle: qsTr("Unused app runtimes, old program versions and leftovers are removed in Asima App Center; unused container images in Asima Dev. Your files stay.")
        icon: "edit-clear-all"
        tone: "info"
        RowLayout {
            spacing: 8
            DButton { text: qsTr("Apps: Asima App Center"); variant: "secondary"; iconName: "applications-all-symbolic"; onClicked: Backend.openApp("asimaos-appcenter --page installed") }
            DButton { text: qsTr("Containers and VMs: Asima Dev"); variant: "ghost"; iconName: "virtual-desktops"; onClicked: Backend.openApp("asimaos-dev --page storage") }
        }
    }
}
