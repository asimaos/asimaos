pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Asima.Ui

DPage {
    id: page
    title: qsTr("Power & Battery")
    subtitle: qsTr("Battery health and how your device saves power.")

    readonly property var b: Backend.battery
    readonly property var history: Backend.batteryHistory
    readonly property var health: history.health || []


    Component.onCompleted: Backend.readBatteryHistory()

    InfoBanner {
        visible: !page.b.present
        Layout.fillWidth: true
        tone: "info"
        title: qsTr("No battery")
        text: qsTr("This computer runs from the wall. Power modes are below.")
    }

    // ── Battery ──────────────────────────────────────────────────────────────
    Card {
        visible: !!page.b.present
        Layout.fillWidth: true
        padding: 24

        RowLayout {
            Layout.fillWidth: true
            spacing: 28
            StatusRing {
                size: 132
                thickness: 11
                value: (page.b.percent || 0) / 100
                color: page.b.percent < 15 ? Theme.error : page.b.percent < 30 ? Theme.warn : Theme.ok
                ColumnLayout {
                    anchors.centerIn: parent
                    spacing: 0
                    UiText { text: (page.b.percent || 0) + "%"; font.pixelSize: Theme.text2xl; font.weight: Font.Bold; Layout.alignment: Qt.AlignHCenter }
                    UiText {
                        text: page.b.status === "Charging" ? qsTr("Charging") : page.b.status === "Full" ? qsTr("Full") : qsTr("On battery")
                        variant: "caption"
                        tone: "muted"
                        Layout.alignment: Qt.AlignHCenter
                    }
                }
            }
            GridLayout {
                Layout.fillWidth: true
                columns: page.contentWidth > 760 ? 4 : 2
                columnSpacing: 24
                rowSpacing: 16
                Repeater {
                    model: [
                        { label: qsTr("Time"), value: page.b.timeText || "–" },
                        { label: qsTr("Power draw"), value: page.b.powerW > 0 ? page.b.powerW.toFixed(1) + " W" : "–" },
                        { label: qsTr("Health"), value: page.b.health > 0 ? page.b.health + " %" : "–" },
                        { label: qsTr("Charge cycles"), value: page.b.cycles > 0 ? String(page.b.cycles) : "–" }
                    ]
                    delegate: ColumnLayout {
                        id: entry
                        required property var modelData
                        spacing: 2
                        UiText { text: entry.modelData.label; variant: "small"; tone: "muted" }
                        UiText { text: entry.modelData.value; variant: "subtitle" }
                    }
                }
                UiText {
                    Layout.columnSpan: page.contentWidth > 760 ? 4 : 2
                    Layout.fillWidth: true
                    visible: page.b.designWh > 0
                    text: qsTr("Holds %1 Wh of its original %2 Wh.").arg(Number(page.b.fullWh).toFixed(1)).arg(Number(page.b.designWh).toFixed(0))
                    variant: "small"
                    tone: "muted"
                }
            }
        }
    }

    // ── Battery care: the desktop's own setting (one owner per setting) ──────
    Card {
        visible: !!page.b.present
        Layout.fillWidth: true
        title: qsTr("Battery care")
        subtitle: OsInfo.desktop === "kde" ? qsTr("Batteries last longer when they don't sit at 100 %. Where this laptop can stop charging early, System Settings sets it, under Power Management.")
                                         : qsTr("Batteries last longer when they don't sit at 100 %. Where this laptop can stop charging early, %1 sets it, with the power settings.").arg(OsInfo.settingsName)
        icon: "battery-080"
        tone: "info"
        actions: [ DButton {
            text: qsTr("Open")
            variant: "secondary"
            onClicked: Backend.openSettings("kcm_powerdevilprofilesconfig")
            Accessible.name: qsTr("Open battery care in %1").arg(OsInfo.settingsName)
        } ]
    }

    // ── The battery's health over time (Stable 1.12): the charge over the day is KDE's (Info Center) ──
    Card {
        visible: !!page.b.present
        Layout.fillWidth: true
        title: qsTr("Health over the months")
        icon: "office-chart-line"
        tone: "info"
        actions: [ DButton { text: qsTr("Charge history"); variant: "ghost"; iconName: "go-next"; onClicked: Backend.openApp("kinfocenter kcm_energyinfo") } ]
        LineChart {
            visible: page.health.length > 1
            Layout.fillWidth: true
            points: page.health
            color: Theme.ok
            from: Math.min(80, Math.floor(Math.min(...page.health.map(p => p.v)) / 10) * 10)
            to: Math.max(100, Math.ceil(Math.max(...page.health.map(p => p.v)) / 10) * 10)
        }
        UiText {
            Layout.fillWidth: true
            text: page.health.length > 1
                  ? qsTr("It holds %1 % of what it held new, %2 points less than on %3.")
                        .arg(page.health[page.health.length - 1].v.toFixed(1))
                        .arg(Math.max(0, page.health[0].v - page.health[page.health.length - 1].v).toFixed(1))
                        .arg(new Date(page.health[0].t * 1000).toLocaleDateString(Qt.locale(), Locale.ShortFormat))
                  : qsTr("Asima OS notes the battery's health once a day; the line starts after a few days.")
            variant: "small"
            tone: "muted"
            wrapMode: Text.WordWrap
        }
    }

    // ── Power mode ───────────────────────────────────────────────────────────
    Card {
        Layout.fillWidth: true
        title: qsTr("Power mode")
        icon: "speedometer"
        actions: [ StatusPill { visible: !Backend.power.available; text: qsTr("Not available"); tone: "neutral" } ]
        SegmentedTabs {
            Layout.fillWidth: true
            segmentWidth: Math.max(120, (page.contentWidth - 48) / 3)
            options: [qsTr("Power saver"), qsTr("Balanced"), qsTr("Performance")]
            currentIndex: ["power-saver", "balanced", "performance"].indexOf(Backend.power.profile)
            onActivated: index => Backend.setPowerProfile(["power-saver", "balanced", "performance"][index])
        }
    }

    GridLayout {
        Layout.fillWidth: true
        columns: page.contentWidth > 860 ? 2 : 1
        columnSpacing: 20
        rowSpacing: 20

        Card {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredWidth: 1
            title: qsTr("Sleep, lid and power button")
            subtitle: OsInfo.desktop === "kde" ? qsTr("When to dim, turn off the screen and sleep, and what the lid and the power button do: Plasma keeps these, in System Settings.")
                                             : qsTr("When to turn off the screen and sleep: %1 keeps these, in %2.").arg(OsInfo.desktopName).arg(OsInfo.settingsName)
            icon: "system-shutdown"
            tone: "info"
            actions: [ DButton { text: qsTr("Open"); variant: "ghost"; iconName: "go-next"; onClicked: Backend.openSettings("kcm_powerdevilprofilesconfig") } ]
        }

        Card {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredWidth: 1
            title: qsTr("What woke your device")
            subtitle: qsTr("Helps find why the battery drains while asleep")
            icon: "chronometer"
            tone: "info"
            spacing: 0
            Repeater {
                model: Backend.power.wake || []
                delegate: ListRow {
                    required property var modelData
                    required property int index
                    Layout.fillWidth: true
                    title: modelData.title
                    value: modelData.detail
                    separator: index < (Backend.power.wake || []).length - 1
                }
            }
            UiText {
                visible: (Backend.power.wake || []).length === 0
                text: qsTr("Nothing recorded yet.")
                tone: "muted"
            }
        }
    }
}
