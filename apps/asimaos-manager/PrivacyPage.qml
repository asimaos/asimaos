pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as B
import Asima.Ui

// The camera and the microphone (Stable 1.12): what uses them now, the microphone's switch, and
// which Flatpak apps may use the camera. Plasma shows an icon in the panel while an app records.
DPage {
    id: page
    title: qsTr("Camera & Microphone")
    subtitle: qsTr("What uses them now, and which apps may.")

    readonly property var win: B.ApplicationWindow.window
    readonly property var p: Backend.extras.privacy || {}
    readonly property var recording: p.recording || []
    readonly property var cameraApps: p.cameraApps || []

    Component.onCompleted: Backend.readExtras(["privacy"])
    Timer {
        interval: 3000
        running: !Backend.demo
        repeat: true
        onTriggered: Backend.readExtras(["privacy"])
    }

    Card {
        Layout.fillWidth: true
        title: qsTr("In use now")
        icon: page.recording.length > 0 ? "media-record" : "camera-web"
        tone: page.recording.length > 0 ? "warn" : "ok"
        spacing: 0
        Repeater {
            model: page.recording
            delegate: ListRow {
                id: recRow
                required property var modelData
                required property int index
                Layout.fillWidth: true
                iconName: modelData.icon
                title: modelData.name
                separator: index < page.recording.length - 1
                StatusPill {
                    text: recRow.modelData.what === "camera" ? qsTr("Camera") : qsTr("Microphone")
                    tone: "warn"
                }
            }
        }
        UiText {
            visible: page.recording.length === 0
            text: qsTr("Nothing is using the camera or the microphone.")
            tone: "muted"
        }
    }

    Card {
        visible: !!page.p.mic
        Layout.fillWidth: true
        title: qsTr("Microphone")
        subtitle: page.p.micMuted ? qsTr("Off: apps hear silence until you switch it on again.")
                                  : qsTr("On. Switch it off and apps hear silence, whatever they are allowed.")
        icon: page.p.micMuted ? "microphone-sensitivity-muted" : "audio-input-microphone"
        tone: page.p.micMuted ? "info" : "ok"
        actions: [
            DSwitch {
                checked: !page.p.micMuted
                onToggled: Backend.setMicrophoneMuted(!checked)
                Accessible.name: qsTr("Microphone")
            }
        ]
        ListRow {
            Layout.fillWidth: true
            title: qsTr("Which microphone, and how loud")
            separator: false
            DButton { text: qsTr("Open"); variant: "ghost"; onClicked: Backend.openSettings("kcm_pulseaudio") }
        }
    }

    Card {
        Layout.fillWidth: true
        title: qsTr("Apps that asked for the camera")
        subtitle: qsTr("Flatpak apps ask before they use the camera. Asking again lets you choose anew the next time.")
        icon: "camera-web"
        tone: "info"
        spacing: 0
        Repeater {
            model: page.cameraApps
            delegate: ListRow {
                id: appRow
                required property var modelData
                required property int index
                Layout.fillWidth: true
                iconName: modelData.icon
                title: modelData.name
                subtitle: modelData.id
                value: modelData.allowed ? qsTr("Allowed") : qsTr("Not allowed")
                tone: modelData.allowed ? "accent" : "neutral"
                separator: index < page.cameraApps.length - 1
                DButton {
                    text: qsTr("Ask again")
                    variant: "ghost"
                    onClicked: Backend.forgetCameraPermission(appRow.modelData.id)
                }
            }
        }
        UiText {
            visible: page.cameraApps.length === 0
            text: qsTr("No app has asked yet.")
            tone: "muted"
        }
    }

    InfoBanner {
        Layout.fillWidth: true
        tone: "info"
        title: qsTr("Plasma shows it in the panel")
        text: qsTr("While an app records, a camera or microphone icon stays in the panel's system tray.")
    }
}
