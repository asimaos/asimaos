pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Asima.Ui

// Asima UI's looks, Plasma only (asimaos-official, 11 December 2026; COSMIC's own look is designed
// already): General, Pro and Gamer. One button installs and applies the UI for each (look.cpp): a
// global theme from the KDE Store with the parts it names, then Asima UI's own panels and window
// settings. Undo puts back the look from before the first one.
DPage {
    id: page
    title: qsTr("Design")
    subtitle: qsTr("Asima UI in three ways. One button installs and applies everything for the look: a global theme from the KDE Store with its colours, icons, window borders and wallpaper, then Asima UI's own panels and window settings for it. Undo puts your look back. Your files and apps stay as they are.")
    Component.onCompleted: Backend.loadAsimaLookPreviews()

    readonly property var looks: Backend.asimaLooks || []
    readonly property bool busy: (Backend.job.queue || []).some(e => e.kind === "look")

    // The wallpaper's colours in the preview (the real ones are in /usr/share/asimaos/looks).
    function sky(id) {
        return id === "pro" ? ["#0F172A", "#1E293B"] : id === "gamer" ? ["#0B0F1A", "#2A0B3D"] : ["#EAF3FF", "#C7DCF7"]
    }

    GridLayout {
        Layout.fillWidth: true
        columns: page.contentWidth > 1100 ? 3 : page.contentWidth > 720 ? 2 : 1
        columnSpacing: 16
        rowSpacing: 16
        Repeater {
            model: page.looks
            delegate: Card {
                id: lookCard
                required property var modelData
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: 1
                title: lookCard.modelData.title
                subtitle: lookCard.modelData.summary
                icon: "draw-brush"
                tone: lookCard.modelData.applied ? "ok" : "accent"
                actions: [
                    StatusPill { visible: !!lookCard.modelData.applied; text: qsTr("In use"); tone: "ok" }
                ]

                // The store's picture of the theme; until it comes (or offline), a small drawing of
                // the desktop in this look: its colours and its panel.
                Image {
                    visible: status === Image.Ready
                    Layout.fillWidth: true
                    Layout.preferredHeight: width * 0.56
                    source: lookCard.modelData.preview || ""
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                    Accessible.role: Accessible.Graphic
                    Accessible.name: qsTr("The KDE Store's picture of %1").arg(lookCard.modelData.credit)
                }
                Rectangle {
                    id: shot
                    visible: !lookCard.modelData.preview
                    Layout.fillWidth: true
                    Layout.preferredHeight: width * 0.56
                    radius: Theme.radiusS
                    clip: true
                    gradient: Gradient {
                        GradientStop { position: 0.0; color: page.sky(lookCard.modelData.id)[0] }
                        GradientStop { position: 1.0; color: page.sky(lookCard.modelData.id)[1] }
                    }
                    readonly property color panelColor: lookCard.modelData.dark ? "#E61A1F29" : "#E6FFFFFF"
                    // A window, with the accent in it.
                    Rectangle {
                        x: parent.width * 0.18; y: parent.height * 0.16
                        width: parent.width * 0.5; height: parent.height * 0.5
                        radius: 4
                        color: lookCard.modelData.dark ? "#202633" : "#FFFFFF"
                        border.color: lookCard.modelData.dark ? "#2E3645" : "#D7DEE8"
                        Rectangle { x: 8; y: 8; width: parent.width * 0.4; height: 6; radius: 3; color: lookCard.modelData.accent }
                        Rectangle { x: 8; y: 20; width: parent.width * 0.7; height: 4; radius: 2; color: lookCard.modelData.dark ? "#3B4456" : "#E3E8EF" }
                        Rectangle { x: 8; y: 30; width: parent.width * 0.55; height: 4; radius: 2; color: lookCard.modelData.dark ? "#3B4456" : "#E3E8EF" }
                    }
                    // The panel: floating at the bottom, a slim full-width bar, or a dock in the middle.
                    Rectangle {
                        readonly property string kind: lookCard.modelData.panel
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: kind === "bar" ? 0 : parent.height * 0.04
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: kind === "bar" ? parent.width : kind === "dock" ? parent.width * 0.42 : parent.width * 0.92
                        height: kind === "bar" ? parent.height * 0.07 : parent.height * 0.1
                        radius: kind === "bar" ? 0 : height / (kind === "dock" ? 2 : 3)
                        color: shot.panelColor
                        Row {
                            anchors.centerIn: parent
                            spacing: parent.height * 0.35
                            Repeater {
                                model: 5
                                delegate: Rectangle {
                                    required property int index
                                    width: shot.height * 0.05
                                    height: width
                                    radius: width / 4
                                    color: index === 0 ? lookCard.modelData.accent : (lookCard.modelData.dark ? "#55607A" : "#AAB6C8")
                                }
                            }
                        }
                    }
                    Accessible.role: Accessible.Graphic
                    Accessible.name: qsTr("A picture of the desktop in %1").arg(lookCard.modelData.title)
                }

                UiText {
                    text: qsTr("%1, from the KDE Store").arg(lookCard.modelData.credit)
                    variant: "small"
                    tone: "muted"
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                }
                DButton {
                    text: lookCard.modelData.applied ? qsTr("Apply again") : qsTr("Install and apply")
                    variant: lookCard.modelData.applied ? "secondary" : "primary"
                    iconName: "dialog-ok-apply"
                    enabled: !page.busy
                    onClicked: Backend.applyAsimaLook(lookCard.modelData.id)
                }
            }
        }
    }

    Card {
        visible: !!(Backend.look && Backend.look.id)
        Layout.fillWidth: true
        title: qsTr("Your look from before")
        subtitle: qsTr("\"%1\" is applied. Undo puts back the look, the panels and the settings you had before it.").arg(Backend.look ? (Backend.look.title || "") : "")
        icon: "edit-undo"
        actions: [ DButton { text: qsTr("Undo"); variant: "secondary"; enabled: !page.busy; onClicked: Backend.undoLook() } ]
    }

    Card {
        Layout.fillWidth: true
        title: qsTr("Your own look")
        subtitle: qsTr("Global themes, colours, icons, cursors and the wallpaper are in KDE's own settings, with more to download there.")
        icon: "preferences-desktop-theme"
        actions: [ DButton { text: qsTr("Open the appearance settings"); variant: "ghost"; onClicked: Setup.openSettings("appearance") } ]
    }
}
