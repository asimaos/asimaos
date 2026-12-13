pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as B
import Asima.Ui

// Where software comes from (Stable 1.12): each kind's catalogue on or off, and Flatpak's own
// sources (remotes) added, removed, switched off and on.
DPage {
    id: page
    title: qsTr("Sources")
    subtitle: qsTr("Where your apps come from. A source switched off leaves Explore, the categories and the search; apps you have from it stay installed.")
    readonly property var win: B.ApplicationWindow.window

    Component.onCompleted: Backend.refreshSources()

    Card {
        Layout.fillWidth: true
        title: qsTr("Kinds of software")
        icon: "applications-all-symbolic"
        spacing: 0
        Repeater {
            model: Backend.sources
            delegate: ListRow {
                id: sourceRow
                required property var modelData
                required property int index
                Layout.fillWidth: true
                iconName: modelData.icon || "package"
                title: modelData.title + " · " + modelData.source
                subtitle: !modelData.ready && modelData.needsSetup ? qsTr("%1. Set up in Setup Asima.").arg(modelData.detail)
                        : !modelData.ready ? qsTr("%1. Not set up yet.").arg(modelData.detail)
                        : modelData.detail
                separator: index < Backend.sources.length - 1
                DButton {
                    visible: !sourceRow.modelData.ready && sourceRow.modelData.needsSetup
                    text: qsTr("Setup Asima")
                    variant: "ghost"
                    onClicked: Backend.openSetup(sourceRow.modelData.kind)
                }
                DSwitch {
                    checked: !!sourceRow.modelData.enabled
                    onToggled: Backend.setSourceEnabled(sourceRow.modelData.kind, checked)
                    Accessible.name: sourceRow.modelData.title
                }
            }
        }
    }

    Card {
        Layout.fillWidth: true
        title: qsTr("Flatpak sources")
        subtitle: qsTr("Flathub comes with Asima OS. Sources you add bring their own apps to Flatpak's results; add only sources you trust, and remove them when you like.")
        icon: "network-server"
        spacing: 0
        Repeater {
            model: Backend.remotes
            delegate: ListRow {
                id: remoteRow
                required property var modelData
                required property int index
                // Flathub comes with Asima OS: only an update changes it (Stable 1.12).
                readonly property bool shipped: modelData.name === "flathub" && modelData.installation === "system"
                Layout.fillWidth: true
                iconName: "application-vnd.flatpak.ref"
                title: modelData.title
                subtitle: modelData.url + " · " + (modelData.installation === "user" ? qsTr("only for you") : qsTr("for everyone"))
                separator: true
                StatusPill { visible: remoteRow.shipped; text: qsTr("Comes with Asima OS"); tone: "neutral" }
                DButton {
                    visible: !remoteRow.shipped
                    text: qsTr("Remove")
                    variant: "ghost"
                    onClicked: page.win.confirm({
                        title: qsTr("Remove %1?").arg(remoteRow.modelData.title),
                        text: qsTr("Its apps and updates no longer come to this computer. Apps installed from it must be removed first."),
                        icon: "edit-delete", tone: "warn", confirmText: qsTr("Remove")
                    }, () => Backend.removeRemote(remoteRow.modelData.name, remoteRow.modelData.installation))
                }
                DSwitch {
                    visible: !remoteRow.shipped
                    checked: !!remoteRow.modelData.enabled
                    onToggled: Backend.setRemoteEnabled(remoteRow.modelData.name, remoteRow.modelData.installation, checked)
                    Accessible.name: remoteRow.modelData.title
                }
            }
        }
        // A new source: its name and its address (a .flatpakrepo file, or the repository).
        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 12
            spacing: 10
            DTextField {
                id: remoteName
                Layout.preferredWidth: 180
                placeholderText: qsTr("Name, e.g. kde-nightly")
            }
            DTextField {
                id: remoteUrl
                Layout.fillWidth: true
                placeholderText: qsTr("https://… (.flatpakrepo or the repository)")
                inputMethodHints: Qt.ImhUrlCharactersOnly
            }
            DButton {
                text: qsTr("Add")
                variant: "secondary"
                enabled: remoteName.text.length > 0 && remoteUrl.text.startsWith("https://")
                onClicked: {
                    Backend.addRemote(remoteName.text.trim(), remoteUrl.text.trim())
                    remoteName.text = ""
                    remoteUrl.text = ""
                }
            }
        }
    }

    // Every online address App Center uses (Stable 1.12). This version's addresses stay (an update
    // changes them); the person may add another one for each, tried when this version's doesn't answer.
    Card {
        Layout.fillWidth: true
        title: qsTr("Where App Center looks things up")
        subtitle: qsTr("This version's addresses stay as they are. You can add another one for each (a mirror, or a service's new home): it is tried when this version's address doesn't answer, or first when you choose.")
        icon: "network-server"
        spacing: 0
        Repeater {
            model: Backend.catalogues
            delegate: ColumnLayout {
                id: cat
                required property var modelData
                required property int index
                Layout.fillWidth: true
                Layout.bottomMargin: 10
                spacing: 4
                RowLayout {
                    Layout.fillWidth: true
                    UiText { text: cat.modelData.title; font.weight: Font.Medium }
                    UiText { text: cat.modelData.url; variant: "small"; tone: "muted"; Layout.fillWidth: true; elide: Text.ElideRight }
                    StatusPill { visible: !!cat.modelData.added; text: cat.modelData.first ? qsTr("Yours first") : qsTr("Also yours"); tone: "accent" }
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    DTextField {
                        id: address
                        Layout.fillWidth: true
                        text: cat.modelData.added || ""
                        placeholderText: qsTr("Also try: https://…")
                        inputMethodHints: Qt.ImhUrlCharactersOnly
                        onAccepted: Backend.setCatalogue(cat.modelData.id, text)
                        Accessible.name: qsTr("Another address for %1").arg(cat.modelData.title)
                    }
                    DButton {
                        text: qsTr("Save")
                        variant: "secondary"
                        enabled: address.text.trim().startsWith("https://") && address.text.trim() !== (cat.modelData.added || "")
                        onClicked: Backend.setCatalogue(cat.modelData.id, address.text)
                    }
                    DButton {
                        visible: !!cat.modelData.added
                        text: qsTr("Remove")
                        variant: "ghost"
                        onClicked: Backend.setCatalogue(cat.modelData.id, "")
                    }
                }
                // The person's address as the default: tried before this version's.
                RowLayout {
                    visible: !!cat.modelData.added
                    Layout.fillWidth: true
                    spacing: 8
                    UiText { text: qsTr("Use mine first"); variant: "small"; Layout.fillWidth: true }
                    DSwitch {
                        checked: !!cat.modelData.first
                        onToggled: Backend.setCatalogueFirst(cat.modelData.id, checked)
                        Accessible.name: qsTr("Use my address first for %1").arg(cat.modelData.title)
                    }
                }
            }
        }
    }
}
