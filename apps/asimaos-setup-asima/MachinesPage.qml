pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Asima.Ui

// Virtual machines (D69): virt-manager from Flathub, on the system's own QEMU and libvirt (D53:
// their settings and disks in @vm). A graphics card for virtual machines is kept in Asima OS
// Manager (Hardware), since that changes the system.
DPage {
    id: page
    title: qsTr("Virtual machines")
    subtitle: qsTr("Windows, another Linux or any system in a window, on this computer's own virtualisation (QEMU and KVM), with UEFI, a TPM and Secure Boot when the system needs them.")

    readonly property var virtManager: (Setup.apps || []).find(a => a.id === "org.virt_manager.virt-manager") || ({})

    Card {
        Layout.fillWidth: true
        title: qsTr("Virtual Machine Manager")
        subtitle: qsTr("Makes, starts and changes virtual machines; a new one is made from an ISO in a few steps.")
        icon: "computer"
        spacing: 0
        AppRow { Layout.fillWidth: true; app: page.virtManager; last: true }
    }
    InfoBanner {
        Layout.fillWidth: true
        tone: "info"
        iconName: "video-display"
        title: qsTr("A graphics card for virtual machines")
        text: qsTr("A computer with two graphics cards can keep one for virtual machines, for games and 3D inside them. That's in Asima OS Manager, under Hardware.")
        actions: [ DButton { text: qsTr("Open Asima OS Manager"); variant: "secondary"; onClicked: Setup.openManager("hardware") } ]
    }
}
