pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as B
import Asima.Ui

DPage {
    id: page
    title: qsTr("Hardware")
    subtitle: qsTr("What's inside, and how warm it is right now.")

    readonly property var win: B.ApplicationWindow.window
    readonly property var d: Backend.device
    readonly property var t: Backend.thermals
    function tone(c) { return c >= 90 ? "error" : c >= 80 ? "warn" : "ok" }
    readonly property var radios: Backend.extras.radios || {}
    readonly property var printers: Backend.extras.printers || []
    readonly property var scanners: Backend.extras.scanners
    readonly property var mice: Backend.extras.mice || []
    readonly property var wired: Backend.extras.wired || []

    function blockText(state) {
        return state === "hard" ? qsTr("Off with the computer's own switch or key") : state === "soft" ? qsTr("Off") : ""
    }

    Component.onCompleted: Backend.readExtras(["radios", "wired", "printers", "mice"])

    headerActions: [
        DButton { text: qsTr("Copy system report"); iconName: "edit-copy"; onClicked: Backend.copyReport() }
    ]

    // ── Specs ────────────────────────────────────────────────────────────────
    GridLayout {
        Layout.fillWidth: true
        columns: page.contentWidth > 900 ? 3 : 2
        columnSpacing: 16
        rowSpacing: 16

        Repeater {
            model: [
                { icon: "view-process-system", label: qsTr("Processor"), value: page.d.cpu || "–",
                  detail: page.d.cores ? qsTr("%1 cores · %2 threads").arg(page.d.cores).arg(page.d.threads) : "" },
                { icon: "monitor", label: qsTr("Graphics"), value: (page.d.gpus || []).map(g => g.name).join(" + ") || "–",
                  detail: (page.d.gpus || []).map(g => g.driver).filter(s => !!s).join(" · ") },
                { icon: "speedometer", label: qsTr("Memory"), value: page.d.memory > 0 ? Math.round(page.d.memory / 1073741824) + " GB" : "–", detail: "" },
                { icon: "drive-harddisk-symbolic", label: qsTr("Storage"), value: page.d.storage || "–", detail: "" },
                { icon: "view-fullscreen", label: qsTr("Screen"), value: page.d.screen || "–", detail: "" },
                { icon: "network-wireless", label: qsTr("Wireless"), value: page.d.wireless || "–", detail: "" },
                { icon: page.win ? page.win.deviceIcon() : "computer", label: qsTr("Model"), value: page.d.model || "–", detail: page.d.typeLabel || "" },
                { icon: "view-certificate", label: qsTr("Firmware"), value: page.d.bios || "–", detail: "" },
                { icon: "dialog-ok-apply", label: qsTr("System"), value: page.d.os || "–", detail: page.d.kernel || "" }
            ].filter(s => s.value !== "–")
            delegate: StatTile {
                required property var modelData
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: 1
                iconName: modelData.icon
                label: modelData.label
                value: modelData.value
                caption: modelData.detail
            }
        }
    }

    // ── Sensors ──────────────────────────────────────────────────────────────
    Card {
        Layout.fillWidth: true
        title: qsTr("Temperatures")
        subtitle: Backend.demo ? qsTr("Sample values") : qsTr("Updated every few seconds")
        icon: "temperature-normal"
        tone: "info"
        actions: [ DButton { text: qsTr("All sensors"); variant: "ghost"; iconName: "go-next"; onClicked: page.win.navigate("sensors") } ]

        GridLayout {
            Layout.fillWidth: true
            columns: page.contentWidth > 760 ? 4 : 2
            columnSpacing: 16
            rowSpacing: 16
            Repeater {
                model: [
                    { key: "cpu", label: qsTr("Processor") }, { key: "gpu", label: qsTr("Graphics") },
                    { key: "ssd", label: qsTr("SSD") }, { key: "battery", label: qsTr("Battery") }
                ].filter(s => page.t[s.key] !== undefined)
                delegate: ColumnLayout {
                    id: sensor
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: 8
                    StatusRing {
                        Layout.alignment: Qt.AlignHCenter
                        size: 104
                        thickness: 9
                        value: Math.min(1, (page.t[sensor.modelData.key] || 0) / 100)
                        color: Theme.statusColor(page.tone(page.t[sensor.modelData.key]))
                        UiText {
                            anchors.centerIn: parent
                            text: (page.t[sensor.modelData.key] || 0) + "°"
                            variant: "subtitle"
                            font.weight: Font.Bold
                        }
                    }
                    // Filling the cell lets the grid spread the rings across the card.
                    UiText {
                        text: sensor.modelData.label
                        font.weight: Font.Medium
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                    }
                }
            }
        }
        Repeater {
            model: page.t.fans || []
            delegate: ListRow {
                required property var modelData
                required property int index
                Layout.fillWidth: true
                iconName: "speedometer"
                title: modelData.label
                value: modelData.rpm + " rpm"
                separator: index < (page.t.fans || []).length - 1
            }
        }
    }

    // ── Wi-Fi and Bluetooth (Stable 1.12): a summary; Plasma switches them ──
    Card {
        Layout.fillWidth: true
        visible: !!page.radios.wifi || !!page.radios.bluetooth
        title: qsTr("Wireless")
        subtitle: page.radios.airplane ? qsTr("Airplane mode: every radio is off.") : qsTr("Plasma switches these in the panel and System Settings.")
        icon: page.radios.airplane ? "network-flightmode-on" : "network-wireless"
        tone: page.radios.airplane ? "warn" : "info"
        spacing: 0
        ListRow {
            visible: !!page.radios.wifi
            Layout.fillWidth: true
            iconName: page.radios.wifiBlocked ? "network-wireless-disconnected" : "network-wireless"
            title: qsTr("Wi-Fi")
            subtitle: page.radios.wifiBlocked ? page.blockText(page.radios.wifiBlocked)
                      : page.radios.network ? qsTr("Connected to %1").arg(page.radios.network) : qsTr("On, not connected")
            DButton { text: qsTr("Open"); variant: "ghost"; onClicked: Backend.openSettings("kcm_networkmanagement") }
        }
        ListRow {
            visible: !!page.radios.bluetooth
            Layout.fillWidth: true
            iconName: "preferences-system-bluetooth"
            title: qsTr("Bluetooth")
            subtitle: page.radios.bluetoothBlocked ? page.blockText(page.radios.bluetoothBlocked)
                      : (page.radios.devices || []).length > 0 ? qsTr("%n device(s) connected", "", page.radios.devices.length) : qsTr("On, nothing connected")
            separator: (page.radios.devices || []).length > 0
            DButton { text: qsTr("Open"); variant: "ghost"; onClicked: Backend.openSettings("kcm_bluetooth") }
        }
        Repeater {
            model: page.radios.devices || []
            delegate: ListRow {
                required property var modelData
                required property int index
                Layout.fillWidth: true
                Layout.leftMargin: 24
                iconName: modelData.icon
                title: modelData.name
                value: modelData.battery >= 0 ? qsTr("Battery %1 %").arg(modelData.battery) : ""
                separator: index < page.radios.devices.length - 1
            }
        }
    }

    // ── Wake-on-LAN (Stable 1.12): start this computer from another device ───
    Card {
        visible: page.wired.length > 0
        Layout.fillWidth: true
        title: qsTr("Wake-on-LAN")
        subtitle: qsTr("Another device on the network can switch this computer on through its network cable (a phone app, or another computer). Some computers also need it on in their firmware settings.")
        icon: "network-wired"
        tone: "info"
        spacing: 0
        Repeater {
            model: page.wired
            delegate: ListRow {
                id: wiredRow
                required property var modelData
                required property int index
                Layout.fillWidth: true
                iconName: "network-wired"
                title: modelData.name
                subtitle: modelData.mac ? qsTr("Its address for waking: %1").arg(modelData.mac) : (modelData.device || "")
                separator: index < page.wired.length - 1
                DSwitch {
                    checked: !!wiredRow.modelData.wake
                    onToggled: Backend.setWakeOnLan(wiredRow.modelData.uuid, checked)
                    Accessible.name: qsTr("Wake-on-LAN for %1").arg(wiredRow.modelData.name)
                }
            }
        }
    }

    // ── Gaming mice (libratbag, Stable 1.12) ─────────────────────────────────
    Repeater {
        model: page.mice
        delegate: Card {
            id: mouseCard
            required property var modelData
            Layout.fillWidth: true
            title: modelData.name
            subtitle: qsTr("Saved on the mouse itself, so it keeps them on other computers too.")
            icon: "input-mouse"
            tone: "info"
            readonly property var activeLevel: (modelData.levels || []).find(l => l.active) || null
            UiText { text: qsTr("Sensitivity levels (the mouse's DPI button steps through them)"); variant: "small"; tone: "muted" }
            ChoiceChips {
                Layout.fillWidth: true
                options: (mouseCard.modelData.levels || []).map(l => ({ id: l.path, title: l.dpi + " DPI" }))
                current: mouseCard.activeLevel ? mouseCard.activeLevel.path : ""
                onPicked: id => Backend.setMouseLevel(mouseCard.modelData.path, id)
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 12
                UiText { text: qsTr("This level"); Layout.fillWidth: true }
                DComboBox {
                    Layout.preferredWidth: 180
                    enabled: !!mouseCard.activeLevel && (mouseCard.modelData.dpis || []).length > 0
                    model: (mouseCard.modelData.dpis || []).map(d => ({ id: d, title: d + " DPI" }))
                    currentIndex: mouseCard.activeLevel ? (mouseCard.modelData.dpis || []).indexOf(mouseCard.activeLevel.dpi) : -1
                    onActivated: Backend.setMouseDpi(mouseCard.modelData.path, mouseCard.activeLevel.path, currentValue)
                    Accessible.name: qsTr("Sensitivity of this level")
                }
            }
            RowLayout {
                visible: (mouseCard.modelData.rates || []).length > 1
                Layout.fillWidth: true
                spacing: 12
                UiText { text: qsTr("Reports per second"); Layout.fillWidth: true }
                DComboBox {
                    Layout.preferredWidth: 180
                    model: (mouseCard.modelData.rates || []).map(r => ({ id: r, title: r + " Hz" }))
                    currentIndex: (mouseCard.modelData.rates || []).indexOf(mouseCard.modelData.rate)
                    onActivated: Backend.setMouseRate(mouseCard.modelData.path, mouseCard.modelData.profile, currentValue)
                    Accessible.name: qsTr("Reports per second")
                }
            }
            UiText {
                Layout.fillWidth: true
                text: qsTr("Buttons and lights: Piper, from Asima App Center, sets everything the mouse can do.")
                variant: "small"
                tone: "muted"
                wrapMode: Text.WordWrap
            }
        }
    }

    // ── Printers and scanners (CUPS and SANE, Stable 1.12) ──────────────────
    Card {
        Layout.fillWidth: true
        title: qsTr("Printers and scanners")
        subtitle: qsTr("Plasma's printer settings add and set them up; their ink and queue are here.")
        icon: "printer"
        tone: "info"
        spacing: 0
        actions: [ DButton { text: qsTr("Printer settings"); variant: "ghost"; onClicked: Backend.openSettings("kcm_printer_manager") } ]
        Repeater {
            model: page.printers
            delegate: ColumnLayout {
                id: printer
                required property var modelData
                Layout.fillWidth: true
                spacing: 6
                ListRow {
                    Layout.fillWidth: true
                    iconName: "printer"
                    title: printer.modelData.title + (printer.modelData.isDefault ? " · " + qsTr("default") : "")
                    subtitle: printer.modelData.reason ? printer.modelData.model + " · " + printer.modelData.reason : printer.modelData.model
                    value: printer.modelData.jobs > 0 ? qsTr("%n waiting", "", printer.modelData.jobs) : ""
                    separator: false
                    StatusPill {
                        text: printer.modelData.state === "printing" ? qsTr("Printing") : printer.modelData.state === "stopped" ? qsTr("Stopped") : qsTr("Ready")
                        tone: printer.modelData.state === "stopped" ? "warn" : printer.modelData.state === "printing" ? "accent" : "ok"
                    }
                }
                Repeater {
                    model: (printer.modelData.ink || []).filter(i => i.level >= 0)
                    delegate: RowLayout {
                        id: ink
                        required property var modelData
                        Layout.fillWidth: true
                        Layout.leftMargin: 52
                        spacing: 12
                        Rectangle {
                            implicitWidth: 12
                            implicitHeight: 12
                            radius: 6
                            color: ink.modelData.color || Theme.textMuted
                            border.width: 1
                            border.color: Theme.borderStrong
                        }
                        UiText { text: ink.modelData.name; variant: "small"; Layout.preferredWidth: 160; elide: Text.ElideRight }
                        DProgressBar { Layout.fillWidth: true; value: ink.modelData.level / 100; tone: ink.modelData.level < 15 ? "warn" : "accent" }
                        UiText { text: ink.modelData.level + " %"; variant: "small"; tone: ink.modelData.level < 15 ? "warn" : "muted"; Layout.preferredWidth: 44 }
                    }
                }
                Item { implicitHeight: 6 }
            }
        }
        UiText {
            visible: page.printers.length === 0
            text: qsTr("No printer is set up. Most printers on the same network print without setting up.")
            tone: "muted"
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            Layout.bottomMargin: 8
        }
        ListRow {
            Layout.fillWidth: true
            iconName: "scanner"
            title: qsTr("Scanners")
            subtitle: Backend.extras.scanning ? qsTr("Looking on USB and the network…")
                      : page.scanners === undefined ? qsTr("Scanners on USB and the network")
                      : page.scanners.length === 0 ? qsTr("None found. Check that the scanner is on.")
                      : page.scanners.map(s => s.name).join(" · ")
            separator: false
            DButton {
                text: qsTr("Look for scanners")
                variant: "ghost"
                enabled: !Backend.extras.scanning
                onClicked: Backend.findScanners()
            }
            DButton {
                visible: (page.scanners || []).length > 0
                text: Backend.extras.scanApp ? qsTr("Scan") : qsTr("Get Skanpage")
                variant: "secondary"
                onClicked: Backend.openApp(Backend.extras.scanApp || "asimaos-appcenter --search Skanpage")
            }
        }
    }
}
