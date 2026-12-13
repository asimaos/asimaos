pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as B
import Asima.Ui

// A graphics card kept for virtual machines (GPU passthrough; from Setup Asima, D69): the card that
// shows the screen always stays with Asima OS; a second one can be kept, from the next start, for
// virtual machines made in Virtual Machine Manager.
Card {
    id: card
    readonly property var win: B.ApplicationWindow.window
    readonly property var pt: Host.passthrough
    readonly property var gpus: card.pt.gpus || []
    readonly property var spareGpus: card.gpus.filter(g => !g.screen)
    Layout.fillWidth: true
    title: qsTr("A graphics card for virtual machines")
    subtitle: card.spareGpus.length > 0
              ? qsTr("Games and 3D programs in a virtual machine need a real graphics card. The card that shows your screen always stays with Asima OS.")
              : qsTr("This needs a second graphics card: the one that shows your screen always stays with Asima OS.")
    icon: "video-display"
    tone: "info"
    spacing: 0
    Repeater {
        model: card.gpus
        delegate: ListRow {
            id: gpu
            required property var modelData
            required property int index
            Layout.fillWidth: true
            iconName: "video-display"
            title: modelData.name
            subtitle: modelData.screen ? qsTr("Shows your screen: stays with Asima OS")
                      : modelData.ready ? qsTr("Ready for virtual machines")
                      : modelData.kept ? (card.pt.iommu ? qsTr("Kept for virtual machines from the next start") : qsTr("Restart to switch the IOMMU on and keep it"))
                      : modelData.shared.length > 0 ? qsTr("Shares its IOMMU group with %1: passthrough may not work").arg(modelData.shared.join(", "))
                      : qsTr("Used by Asima OS (%1)").arg(modelData.driver || qsTr("no driver"))
            separator: index < card.gpus.length - 1
            RowLayout {
                spacing: 6
                StatusPill {
                    visible: gpu.modelData.ready || gpu.modelData.kept
                    text: gpu.modelData.ready ? qsTr("Ready") : qsTr("After a restart")
                    tone: gpu.modelData.ready ? "ok" : "info"
                }
                DButton {
                    visible: !gpu.modelData.screen && !gpu.modelData.kept
                    enabled: card.pt.kept === ""
                    text: qsTr("Keep for virtual machines")
                    variant: "ghost"
                    onClicked: card.win.confirm({
                        title: qsTr("Keep %1 for virtual machines?").arg(gpu.modelData.name),
                        text: qsTr("From the next start Asima OS leaves this card alone, and virtual machines can have it (in Virtual Machine Manager: Add Hardware, PCI Host Device). Monitors connected to it go dark until a virtual machine uses it. The IOMMU is switched on with a signed boot add-on."),
                        confirmText: qsTr("Keep it"), icon: "video-display"
                    }, () => Host.keepGpu(gpu.modelData.address))
                }
                DButton {
                    visible: !!gpu.modelData.kept
                    text: qsTr("Give back")
                    variant: "ghost"
                    onClicked: Host.releaseGpu()
                }
            }
        }
    }
}
