pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Asima.Ui

// The changes waiting in the queue, of the job actions given (installs and removals on Installed,
// updates on Updates): the one running first, then those after it. Hidden when there are none.
Card {
    id: queueCard
    property var jobActions: []
    readonly property var entries: (Backend.job.queue || []).filter(e => queueCard.jobActions.includes(e.action))

    visible: entries.length > 0
    Layout.fillWidth: true
    title: qsTr("In the queue")
    subtitle: qsTr("%n change(s): they run one after another, also with the window closed.", "", queueCard.entries.length)
    icon: "view-list-details"
    tone: "accent"
    spacing: 0
    Repeater {
        model: queueCard.entries
        delegate: ListRow {
            id: entryRow
            required property var modelData
            required property int index
            Layout.fillWidth: true
            iconName: entryRow.modelData.running ? "media-playback-start" : "chronometer"
            title: entryRow.modelData.title
            value: entryRow.modelData.running ? ((Backend.job.percent ?? -1) >= 0 ? qsTr("%1 %").arg(Backend.job.percent) : qsTr("Now"))
                                              : qsTr("Waiting")
            separator: entryRow.index < queueCard.entries.length - 1
            DButton {
                text: entryRow.modelData.running && Backend.job.cancelling ? qsTr("Cancelling…") : qsTr("Cancel")
                variant: "ghost"
                enabled: !(entryRow.modelData.running && Backend.job.cancelling)
                onClicked: Backend.cancel(entryRow.modelData.index)
            }
        }
    }
}
