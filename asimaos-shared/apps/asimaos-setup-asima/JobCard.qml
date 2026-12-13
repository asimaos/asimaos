import QtQuick
import QtQuick.Layouts
import Asima.Ui

// The set-up or install running now, how far it is, how many wait after it, and Cancel.
Rectangle {
    id: card
    visible: !!Backend.job.busy
    implicitHeight: jobRow.implicitHeight + 24
    radius: Theme.radiusL - 2
    color: Theme.surface
    border.width: 1
    border.color: Theme.border

    ColumnLayout {
        id: jobRow
        anchors.fill: parent
        anchors.margins: 12
        spacing: 6
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Spinner { size: 18 }
            UiText {
                text: Backend.job.title || ""
                variant: "small"
                font.weight: Font.DemiBold
                Layout.fillWidth: true
                elide: Text.ElideRight
            }
            UiText {
                visible: (Backend.job.percent ?? -1) >= 0
                text: qsTr("%1 %").arg(Backend.job.percent ?? 0)
                variant: "caption"
                tone: "muted"
            }
        }
        UiText {
            text: (Backend.job.detail || "") + ((Backend.job.waiting || 0) > 0 ? " · " + qsTr("%n more waiting", "", Backend.job.waiting) : "")
            variant: "caption"
            tone: "muted"
            Layout.fillWidth: true
            elide: Text.ElideRight
        }
        DProgressBar {
            Layout.fillWidth: true
            implicitHeight: 4
            value: Math.max(0, Backend.job.percent ?? 0) / 100
            indeterminate: (Backend.job.percent ?? -1) < 0
        }
        DButton {
            Layout.alignment: Qt.AlignRight
            text: Backend.job.cancelling ? qsTr("Cancelling…") : qsTr("Cancel")
            variant: "ghost"
            iconName: "process-stop"
            enabled: !Backend.job.cancelling
            onClicked: Backend.cancel(0)
        }
    }
}
