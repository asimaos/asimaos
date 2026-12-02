pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Asima.Ui

// Every sensor the kernel reads (Stable 1.12): temperatures, fans, voltages and power, by chip,
// with a warning when something runs at its limit.
DPage {
    id: page
    title: qsTr("Sensors")
    subtitle: qsTr("Every temperature, fan and voltage this computer reports, updated every few seconds.")

    readonly property var chips: Backend.extras.sensors || []
    readonly property var hot: {
        const out = []
        for (const c of chips)
            for (const r of c.readings)
                if (r.tone !== "ok")
                    out.push({ chip: c.title, label: r.label, value: r.value, limit: r.limit, tone: r.tone })
        return out
    }
    function show(r) {
        switch (r.kind) {
        case "temp": return r.value.toFixed(1) + " °C"
        case "fan": return Math.round(r.value) + " rpm"
        case "volt": return r.value.toFixed(2) + " V"
        default: return r.value.toFixed(1) + " W"
        }
    }
    function icon(kind) {
        return kind === "temp" ? "temperature-normal" : kind === "fan" ? "speedometer" : kind === "volt" ? "battery-ups" : "battery-good"
    }

    Component.onCompleted: Backend.readExtras(["sensors", "fanControl"])
    Timer {
        interval: 2500
        running: !Backend.demo
        repeat: true
        onTriggered: Backend.readExtras(["sensors"])
    }

    Repeater {
        model: page.hot
        delegate: InfoBanner {
            required property var modelData
            Layout.fillWidth: true
            tone: modelData.tone === "error" ? "error" : "warn"
            title: qsTr("%1 runs hot: %2 °C").arg(modelData.chip + " · " + modelData.label).arg(modelData.value.toFixed(0))
            text: qsTr("Its limit is about %1 °C. Check that the air vents are free; Asima Maintenance's Health page shows what keeps the processor busy.")
                  .arg(Math.round(modelData.limit))
        }
    }

    GridLayout {
        Layout.fillWidth: true
        columns: page.contentWidth > 900 ? 2 : 1
        columnSpacing: 20
        rowSpacing: 20
        Repeater {
            model: page.chips
            delegate: Card {
                id: chip
                required property var modelData
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: 1
                Layout.alignment: Qt.AlignTop
                title: modelData.title
                subtitle: modelData.title !== modelData.chip ? modelData.chip : ""
                icon: page.icon(modelData.readings[0].kind)
                tone: modelData.readings.some(r => r.tone === "error") ? "error" : modelData.readings.some(r => r.tone === "warn") ? "warn" : "info"
                spacing: 0
                Repeater {
                    model: chip.modelData.readings
                    delegate: ListRow {
                        required property var modelData
                        required property int index
                        Layout.fillWidth: true
                        iconName: page.icon(modelData.kind)
                        title: modelData.label
                        value: page.show(modelData)
                        tone: modelData.tone
                        separator: index < chip.modelData.readings.length - 1
                    }
                }
                Item { Layout.fillHeight: true }
            }
        }
    }

    UiText {
        visible: page.chips.length === 0
        text: qsTr("This computer doesn't report any sensors to the system.")
        tone: "muted"
    }

    // Fan curves and water coolers (Stable 1.12): CoolerControl's service, its page in the browser.
    Card {
        id: fanCard
        readonly property var fc: Backend.extras.fanControl || {}
        visible: !!fc.installed
        Layout.fillWidth: true
        title: qsTr("Fan curves and water coolers")
        subtitle: fc.running ? qsTr("CoolerControl runs: set how fast each fan spins at each temperature, and your water cooler's pump and lights.")
                             : qsTr("CoolerControl sets how fast each fan spins at each temperature, and water coolers' pumps and lights. It runs in the background once switched on.")
        icon: "speedometer"
        tone: fc.running ? "ok" : "info"
        actions: [
            DButton {
                text: fanCard.fc.running ? qsTr("Open CoolerControl") : qsTr("Switch on")
                variant: "secondary"
                onClicked: fanCard.fc.running ? Backend.openFanControl() : Backend.startFanControl()
            }
        ]
    }
}
