import QtQuick
import QtQuick.Layouts

// A slim, full-width bar that heads one group of a long list (asimaos-official, 11 December 2026: App
// Center's apps divided by their kind): an accent edge, the group's icon and name, a short line
// about it and, on the right, how many it holds.
Rectangle {
    id: bar
    property string title
    property string caption: ""
    property string iconName: ""
    property int count: -1          // shown on the right when it is 0 or more

    Layout.fillWidth: true
    implicitHeight: 40
    radius: Theme.radiusS
    gradient: Gradient {
        orientation: Gradient.Horizontal
        GradientStop { position: 0.0; color: Theme.accentSoft }
        GradientStop { position: 1.0; color: Qt.alpha(Theme.accentSoft, Theme.dark ? 0.25 : 0.35) }
    }

    Rectangle {
        width: 4
        radius: 2
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.margins: 6
        color: Theme.accent
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 18
        anchors.rightMargin: 12
        spacing: 10
        Icon {
            visible: bar.iconName.length > 0
            name: bar.iconName
            size: 18
            color: Theme.accentText
        }
        UiText {
            text: bar.title
            font.weight: Font.DemiBold
            color: Theme.accentText
        }
        UiText {
            visible: bar.caption.length > 0
            text: bar.caption
            variant: "small"
            tone: "muted"
            elide: Text.ElideRight
            Layout.fillWidth: true
        }
        Item { visible: bar.caption.length === 0; Layout.fillWidth: true }
        StatusPill {
            visible: bar.count >= 0
            text: String(bar.count)
            tone: "accent"
            dot: false
        }
    }
    Accessible.role: Accessible.Heading
    Accessible.name: count >= 0 ? qsTr("%1, %n item(s)", "", count).arg(title) : title
}
