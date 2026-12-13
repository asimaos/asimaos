pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as B
import Asima.Ui

// Apps: a category (chosen in the side panel) or a search, as cards in two columns scrolling down,
// divided by their kind of software, each kind under a slim bar of its own (asimaos-official, 11 December
// 2026). The kinds that aren't set up, or whose catalogue can't be reached, are listed at the end.
DPage {
    id: page
    readonly property var win: B.ApplicationWindow.window
    readonly property var category: (Backend.purposes || []).find(p => p.id === Backend.purpose) || ({})
    title: Backend.query ? qsTr("Results for “%1”").arg(Backend.query)
                         : Backend.purpose === "all" ? qsTr("Explore") : (category.title || "")
    subtitle: qsTr("Every kind of software for Linux in one place: sandboxed apps, Android and Windows apps, and developer tools.")

    // The kinds with apps to show, in the rows' order; every app with its kind's name.
    readonly property var groups: (Backend.rows || []).filter(row => (row.items || []).length > 0)
    readonly property var apps: page.groups.reduce((all, row) =>
        all.concat((row.items || []).map(app => Object.assign({ kindTitle: row.title }, app))), [])
    readonly property bool loading: (Backend.rows || []).some(row => row.state === "loading")
    readonly property var notSetUp: (Backend.rows || []).filter(row => row.state === "setup")
    readonly property var notes: (Backend.rows || []).filter(row => (row.state === "error" || !!row.message) && row.state !== "setup")

    RowLayout {
        visible: page.loading
        spacing: 10
        Spinner { size: 18 }
        UiText { text: qsTr("Looking through the catalogues…"); tone: "muted" }
    }

    // ── The apps by kind: a slim bar, then the kind's apps in two columns ───
    Repeater {
        model: page.groups
        delegate: ColumnLayout {
            id: group
            required property var modelData
            required property int index
            Layout.fillWidth: true
            Layout.topMargin: index > 0 ? 10 : 0
            spacing: 12
            SectionBar {
                title: group.modelData.title || ""
                caption: group.modelData.subtitle || ""
                iconName: group.modelData.icon || "package"
                count: (group.modelData.items || []).length
            }
            GridLayout {
                Layout.fillWidth: true
                columns: page.contentWidth > 900 ? 2 : 1
                columnSpacing: 28
                rowSpacing: 12
                Repeater {
                    model: group.modelData.items || []   // the bar names their kind
                    delegate: AppCard {
                        required property var modelData
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        app: modelData
                    }
                }
            }
        }
    }

    UiText {
        visible: !page.loading && page.apps.length === 0
        text: Backend.query ? qsTr("Nothing found. Try another word, or a kind of software's own name for it.")
                            : qsTr("Nothing to show here yet.")
        tone: "muted"
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
    }

    // ── Kinds not set up yet: set up in Setup Asima (D69) ──
    Card {
        visible: page.notSetUp.length > 0
        Layout.fillWidth: true
        title: qsTr("More kinds of software")
        subtitle: qsTr("Set up once, then their apps appear here. Installing one of their apps sets them up too.")
        icon: "list-add"
        tone: "info"
        spacing: 0
        Repeater {
            model: page.notSetUp
            delegate: ListRow {
                id: setupRow
                required property var modelData
                required property int index
                Layout.fillWidth: true
                iconName: modelData.icon || "package"
                title: modelData.title || ""
                subtitle: modelData.kind === "android" ? qsTr("Downloads Android once (about 1 GB); then F-Droid's apps install here.")
                        : modelData.kind === "windows" ? qsTr("Faugus Launcher comes from Flathub and runs Windows programs and games with Proton.")
                        : modelData.kind === "snap" ? qsTr("The Snap service starts by itself when it's first used; try again in a moment.")
                        : modelData.subtitle || ""
                separator: index < page.notSetUp.length - 1
                DButton {
                    visible: setupRow.modelData.kind !== "snap"
                    text: qsTr("Set up in Setup Asima")
                    variant: "secondary"
                    onClicked: Backend.openSetup(setupRow.modelData.kind)
                }
            }
        }
    }

    // ── What a catalogue said (can't be reached, a hint for its search) ─────
    Repeater {
        model: page.notes
        delegate: UiText {
            required property var modelData
            Layout.fillWidth: true
            text: (modelData.title || "") + ": " + (modelData.message || "")
            tone: modelData.state === "error" ? "warn" : "muted"
            variant: "small"
            wrapMode: Text.WordWrap
        }
    }
}
