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
    Component.onCompleted: Backend.readExtras(["fanControl"])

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

    // Live temperatures, fans and use: Mission Center (Setup Asima, D69) or the desktop's own monitor.
    InfoBanner {
        Layout.fillWidth: true
        tone: "info"
        iconName: "speedometer"
        title: qsTr("Live temperatures and use")
        text: qsTr("Mission Center shows the processor, memory, disks, network and graphics live, with their temperatures: get it in Setup Asima.")
        actions: [ DButton { text: qsTr("Open Setup Asima"); variant: "secondary"; onClicked: Backend.openApp("asimaos-setup-asima --page maintenance") } ]
    }

    // Fan curves and water coolers (Stable 1.12): CoolerControl's service, its page in the browser.
    // Fan curves need the system: CoolerControl's service.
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

    // A second graphics card kept for virtual machines (from Setup Asima, D69).
    GpuCard { Layout.fillWidth: true }
}
