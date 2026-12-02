pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as B
import Asima.Ui

// What is installed, one row per kind, with each kind's tools (Flatpak clean-up and repair,
// AppImage menu clean-up, Nix space, Android); then the kinds still to set up.
DPage {
    id: page
    title: qsTr("Installed")
    subtitle: qsTr("Everything installed on this computer, of every kind, and the tools to keep it tidy.")
    readonly property var win: B.ApplicationWindow.window
    readonly property var notReady: Backend.kinds.filter(k => !k.ready)

    headerActions: [ DButton { text: qsTr("Look again"); variant: "ghost"; iconName: "view-refresh"; onClicked: Backend.refreshInstalled() } ]

    // What is being installed or removed now, and what waits after it.
    QueueCard { jobActions: ["install", "remove"] }

    // Every kind's leftovers at once (Asima Maintenance's storage card links here).
    Card {
        Layout.fillWidth: true
        title: qsTr("Free up space")
        subtitle: qsTr("Removes what no app needs any more: unused Flatpak runtimes, Nix program versions older than 30 days, AppImage leftovers and App Center's own downloads. Your apps and files stay.")
        icon: "edit-clear-all"
        tone: "accent"
        actions: [ DButton { text: qsTr("Free up space"); variant: "secondary"; iconName: "edit-clear-all"; onClicked: Backend.freeUpSpace() } ]
    }

    Repeater {
        model: Backend.installed.filter(r => (r.items || []).length > 0 || (r.tools || []).length > 0)
        delegate: Card {
            id: kindCard
            required property var modelData
            Layout.fillWidth: true
            title: modelData.title
            subtitle: qsTr("%n installed", "", (modelData.items || []).length)
            icon: modelData.icon || "package"
            tone: "info"
            spacing: 0
            actions: [
                Repeater {
                    model: kindCard.modelData.tools || []
                    delegate: DButton {
                        required property var modelData
                        text: modelData.title
                        variant: "ghost"
                        onClicked: modelData.id === "removeandroid"
                                   ? page.win.confirm({ title: qsTr("Remove Android?"), text: qsTr("Android and every Android app with its data are deleted."),
                                                        icon: "edit-delete", tone: "error", confirmText: qsTr("Remove Android") },
                                                      () => Backend.tool(kindCard.modelData.kind, "removeandroid"))
                                   : Backend.tool(kindCard.modelData.kind, modelData.id)
                    }
                }
            ]
            Repeater {
                model: kindCard.modelData.items || []
                delegate: ListRow {
                    id: appRow
                    required property var modelData
                    required property int index
                    Layout.fillWidth: true
                    title: modelData.name || modelData.id
                    subtitle: modelData.missing ? qsTr("Its file is gone: “Clean up the menu” removes the entry")
                              : [modelData.version ? qsTr("Version %1").arg(modelData.version) : "", modelData.summary || ""].filter(x => !!x).join(" · ")
                    separator: index < (kindCard.modelData.items || []).length - 1
                    RowLayout {
                        spacing: 6
                        DButton { visible: !appRow.modelData.missing; text: qsTr("Open"); variant: "ghost"; onClicked: Backend.open(appRow.modelData) }
                        DButton {
                            text: qsTr("Remove")
                            variant: "ghost"
                            onClicked: page.win.confirm({
                                title: qsTr("Remove %1?").arg(appRow.modelData.name),
                                text: appRow.modelData.container ? qsTr("The container and everything installed in it are deleted.")
                                                                 : qsTr("It is uninstalled; your own files stay."),
                                icon: "edit-delete", tone: "warn", confirmText: qsTr("Remove")
                            }, () => Backend.remove(appRow.modelData))
                        }
                    }
                }
            }
        }
    }

    Card {
        visible: page.notReady.length > 0
        Layout.fillWidth: true
        title: qsTr("More kinds of software")
        subtitle: qsTr("Each is set up once, in your home folder or as an app, without changing the system itself.")
        icon: "list-add"
        spacing: 0
        Repeater {
            model: page.notReady
            delegate: ListRow {
                id: kindRow
                required property var modelData
                required property int index
                Layout.fillWidth: true
                iconName: modelData.icon
                title: modelData.title
                separator: index < page.notReady.length - 1
                // Developer tools are set up in Asima Dev (Stable 1.12).
                DButton {
                    visible: kindRow.modelData.id !== "snap"
                    text: kindRow.modelData.dev ? qsTr("Set up in Asima Dev") : qsTr("Set up")
                    variant: "secondary"
                    onClicked: kindRow.modelData.dev ? Backend.openDev("tools") : Backend.setUp(kindRow.modelData.id)
                }
            }
        }
    }

    // The look Asima Hub applied ("Reinvent Asima OS UI"): undone here too.
    Card {
        visible: !!Backend.look.id
        Layout.fillWidth: true
        title: qsTr("Look from Asima Hub: %1").arg(Backend.look.title || "")
        subtitle: qsTr("In your home folder only. Undo takes it out and puts your earlier look back.")
        icon: "preferences-desktop-theme-global"
        tone: "info"
        actions: [ DButton { text: qsTr("Undo"); variant: "ghost"; iconName: "edit-undo"; onClicked: Backend.requestUndoLook() } ]
    }

    // AppImages updated from their own update information (GearLever's way): keep the one before.
    Card {
        Layout.fillWidth: true
        title: qsTr("Keep the previous AppImage when one is updated")
        subtitle: qsTr("The file before the update stays in Applications/.previous, to go back to by hand. “Free up space” removes them.")
        icon: "application-x-iso9660-appimage"
        tone: "info"
        actions: [ DSwitch { checked: Backend.keepPreviousAppImages; onToggled: Backend.keepPreviousAppImages = checked } ]
    }

    // Flatpak apps' caches in memory (D55): faster, and less writing to the disk.
    Card {
        Layout.fillWidth: true
        title: qsTr("Keep Flatpak apps' caches in memory")
        subtitle: qsTr("Apps start and browse faster and the disk is written to less; their caches are empty after each restart. Game launchers and Bottles keep theirs on the disk.")
        icon: "media-flash"
        tone: "info"
        actions: [ DSwitch { checked: Backend.cachesInMemory; onToggled: Backend.setCachesInMemory(checked) } ]
    }

    Card {
        Layout.fillWidth: true
        title: qsTr("Containers next to Distrobox")
        subtitle: qsTr("JuNest: Arch Linux in your home folder, without root and without Podman.")
        icon: "virtual-desktops"
        actions: [ DButton { text: qsTr("Set up JuNest"); variant: "ghost"; onClicked: Backend.setUp("containers") } ]
    }

    // What App Center installed, updated and removed (Stable 1.12).
    Card {
        Layout.fillWidth: true
        title: qsTr("History")
        subtitle: qsTr("What App Center installed, updated and removed, newest first.")
        icon: "view-history"
        tone: "info"
        spacing: 0
        actions: [ DButton { visible: Backend.history.length > 0; text: qsTr("Clear"); variant: "ghost"; onClicked: Backend.clearHistory() } ]
        Repeater {
            model: Backend.history.slice(0, 30)
            delegate: ListRow {
                required property var modelData
                required property int index
                Layout.fillWidth: true
                iconName: modelData.ok ? "dialog-ok" : "dialog-error"
                iconTone: modelData.ok ? "ok" : "error"
                title: modelData.title
                subtitle: modelData.when + " · " + modelData.message
                separator: index < Math.min(30, Backend.history.length) - 1
            }
        }
        UiText {
            visible: Backend.history.length === 0
            text: qsTr("Nothing yet.")
            tone: "muted"
        }
    }
}
