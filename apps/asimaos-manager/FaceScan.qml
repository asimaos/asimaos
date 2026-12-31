pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Effects
import Asima.Ui

// Face enrolment visual: the camera's live view (Stable 1.12, D1: small grey pictures the face
// service sends only to this app while the set-up runs) inside the circle, with the face it
// recognises drawn on it, live (its outline and five points), an arrow at the circle's edge where
// the head should move next, and ticks around it that light up as the face service reports
// progress; before the first picture, an infrared-style drawing with a sweeping scan line.
Item {
    id: scan
    property real progress: 0          // 0..1
    property bool active: false        // scanning right now
    property int frame: 0              // the live view's newest picture (Face.previewFrame), 0: none
    property var faceInfo: ({})        // the face recognised in it (Face.previewFace)
    property string hint: ""           // what the person is asked to do (Face.hint)
    property int ticks: 60
    readonly property real view: width - 44

    implicitWidth: 220
    implicitHeight: 220

    // ── Progress ring ────────────────────────────────────────────────────────
    Repeater {
        model: scan.ticks
        delegate: Item {
            id: tick
            required property int index
            anchors.fill: parent
            rotation: index * 360 / scan.ticks
            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                y: 2
                width: 3
                height: 12
                radius: 1.5
                color: tick.index < Math.round(scan.progress * scan.ticks) ? Theme.accent : Theme.track
                Behavior on color { ColorAnimation { duration: 160 } }
            }
        }
    }

    // ── Viewport (masked to a circle) ────────────────────────────────────────
    Item {
        id: viewport
        anchors.centerIn: parent
        width: scan.view
        height: scan.view
        visible: false
        layer.enabled: true

        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                GradientStop { position: 0.0; color: "#1B2029" }
                GradientStop { position: 1.0; color: "#0C0F14" }
            }
        }
        // The camera's live view, when the service sends one.
        Image {
            visible: scan.frame > 0
            anchors.fill: parent
            source: scan.frame > 0 ? "image://facepreview/" + scan.frame : ""
            cache: false
            fillMode: Image.PreserveAspectCrop
            smooth: true
        }
        // What is recognised, live: the face's outline and its five points, where the picture
        // (filling the circle, cropped) shows them.
        Item {
            id: found
            visible: scan.frame > 0 && !!scan.faceInfo.box
            anchors.fill: parent
            readonly property real pw: scan.faceInfo.width || 1
            readonly property real ph: scan.faceInfo.height || 1
            readonly property real k: Math.max(found.width / found.pw, found.height / found.ph)
            readonly property real ox: (found.width - found.pw * found.k) / 2
            readonly property real oy: (found.height - found.ph * found.k) / 2
            readonly property var box: scan.faceInfo.box || [0, 0, 0, 0]
            Rectangle {
                x: found.ox + found.box[0] * found.k
                y: found.oy + found.box[1] * found.k
                width: found.box[2] * found.k
                height: found.box[3] * found.k
                radius: width * 0.22
                color: "transparent"
                border.width: 2
                border.color: Qt.alpha(Theme.accent, 0.9)
            }
            Repeater {
                model: scan.faceInfo.points || []
                delegate: Rectangle {
                    required property var modelData
                    x: found.ox + modelData[0] * found.k - 3.5
                    y: found.oy + modelData[1] * found.k - 3.5
                    width: 7
                    height: 7
                    radius: 3.5
                    color: Theme.accent
                    border.width: 1
                    border.color: "#FFFFFF"
                }
            }
        }
        // Head and shoulders in the grey tones of an infrared picture
        Rectangle {
            id: head
            visible: scan.frame === 0
            anchors.horizontalCenter: parent.horizontalCenter
            y: parent.height * 0.2
            width: parent.width * 0.34
            height: width * 1.16
            radius: width / 2
            gradient: Gradient {
                GradientStop { position: 0.0; color: "#A9B1BE" }
                GradientStop { position: 1.0; color: "#6E7685" }
            }
        }
        Rectangle {
            visible: scan.frame === 0
            anchors.horizontalCenter: parent.horizontalCenter
            y: parent.height * 0.68
            width: parent.width * 0.76
            height: parent.height * 0.5
            radius: width * 0.38
            gradient: Gradient {
                GradientStop { position: 0.0; color: "#8D95A3" }
                GradientStop { position: 1.0; color: "#4F5664" }
            }
        }
        // Tracking points the scanner "locks on" to
        Repeater {
            model: [[0.36, 0.42], [0.64, 0.42], [0.5, 0.56], [0.38, 0.7], [0.62, 0.7]]
            delegate: Rectangle {
                required property var modelData
                x: head.x + head.width * modelData[0] - 3
                y: head.y + head.height * modelData[1] - 3
                width: 6
                height: 6
                radius: 3
                color: Theme.accent
                visible: scan.active && scan.frame === 0
                SequentialAnimation on opacity {
                    running: scan.active
                    loops: Animation.Infinite
                    NumberAnimation { to: 0.35; duration: 700; easing.type: Easing.InOutSine }
                    NumberAnimation { to: 1.0; duration: 700; easing.type: Easing.InOutSine }
                }
            }
        }
        // Scan line with a soft trail
        Item {
            id: sweep
            visible: scan.active
            width: parent.width
            height: 48
            y: parent.height * 0.5 - height
            Rectangle {
                anchors.fill: parent
                gradient: Gradient {
                    GradientStop { position: 0.0; color: "transparent" }
                    GradientStop { position: 1.0; color: Qt.alpha(Theme.accent, 0.32) }
                }
            }
            Rectangle {
                anchors.bottom: parent.bottom
                width: parent.width
                height: 3
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0.0; color: "transparent" }
                    GradientStop { position: 0.5; color: Theme.accent }
                    GradientStop { position: 1.0; color: "transparent" }
                }
            }
            SequentialAnimation on y {
                running: scan.active
                loops: Animation.Infinite
                NumberAnimation { from: -sweep.height; to: viewport.height; duration: 1800; easing.type: Easing.InOutQuad }
                PauseAnimation { duration: 200 }
            }
        }
    }
    Rectangle {
        id: circleMask
        anchors.fill: viewport
        radius: width / 2
        visible: false
        layer.enabled: true
    }
    MultiEffect {
        anchors.fill: viewport
        source: viewport
        maskEnabled: true
        maskSource: circleMask
    }
    Rectangle {
        anchors.fill: viewport
        radius: width / 2
        color: "transparent"
        border.width: 1
        border.color: Qt.rgba(1, 1, 1, 0.08)
    }

    // Where to move next: an arrow at the circle's edge (the picture is a mirror, so the person's
    // left is on the left).
    Rectangle {
        id: arrow
        readonly property string dir: scan.hint === "turn-left" ? "left" : scan.hint === "turn-right" ? "right"
                                    : scan.hint === "nod-up" ? "up" : scan.hint === "nod-down" ? "down" : ""
        visible: scan.active && arrow.dir !== ""
        width: 34
        height: 34
        radius: 17
        color: Theme.accent
        border.width: 3
        border.color: Theme.surface
        x: arrow.dir === "left" ? viewport.x - width / 2 + 4 : arrow.dir === "right" ? viewport.x + viewport.width - width / 2 - 4
                                                                                   : viewport.x + (viewport.width - width) / 2
        y: arrow.dir === "up" ? viewport.y - height / 2 + 4 : arrow.dir === "down" ? viewport.y + viewport.height - height / 2 - 4
                                                                                 : viewport.y + (viewport.height - height) / 2
        Icon {
            anchors.centerIn: parent
            name: arrow.dir === "left" ? "go-previous" : arrow.dir === "right" ? "go-next" : arrow.dir === "up" ? "go-up" : "go-down"
            size: 18
            color: "#FFFFFF"
        }
        SequentialAnimation on scale {
            running: arrow.visible
            loops: Animation.Infinite
            NumberAnimation { to: 1.15; duration: 500; easing.type: Easing.InOutSine }
            NumberAnimation { to: 1.0; duration: 500; easing.type: Easing.InOutSine }
        }
    }

    // Done: a check badge
    Rectangle {
        visible: !scan.active && scan.progress >= 1
        anchors.right: viewport.right
        anchors.bottom: viewport.bottom
        width: 38
        height: 38
        radius: 19
        color: Theme.ok
        border.width: 3
        border.color: Theme.surface
        Icon { anchors.centerIn: parent; name: "checkmark"; size: 18; color: "#FFFFFF" }
    }
}
