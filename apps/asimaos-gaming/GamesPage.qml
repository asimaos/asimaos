pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Asima.Ui

// The games on this computer (Stable 1.12): how much each takes and on which disk, and each Steam
// game's own profile (power mode and scheduler while it runs).
DPage {
    id: page
    title: qsTr("Games")
    subtitle: qsTr("Your Steam and Heroic games, what they take on each disk, and a profile for each Steam game.")

    readonly property var games: (Backend.library.games || []).filter(g => g.kind === "game")
    readonly property var tools: (Backend.library.games || []).filter(g => g.kind === "tool")
    readonly property var libraries: Backend.library.libraries || []
    property string editing: ""
    property string power: ""
    property string scheduler: ""

    function storeName(store) { return store === "epic" ? qsTr("Epic") : store === "gog" ? qsTr("GOG") : qsTr("Steam") }
    function powerName(p) { return p === "performance" ? qsTr("Performance") : p === "power-saver" ? qsTr("Power saver") : p === "balanced" ? qsTr("Balanced") : "" }
    function schedulerName(s) { return s === "lavd" ? qsTr("Gaming scheduler") : s === "bpfland" ? qsTr("Desktop scheduler") : s === "default" ? qsTr("Standard scheduler") : "" }
    function summary(p) {
        if (!p || (!p.power && !p.scheduler))
            return ""
        return [powerName(p.power), schedulerName(p.scheduler)].filter(s => !!s).join(" · ")
    }
    function edit(game) {
        const p = game.profile || {}
        power = p.power || ""
        scheduler = p.scheduler || ""
        editing = editing === game.id ? "" : game.id
    }

    Component.onCompleted: Backend.readLibrary()

    InfoBanner {
        Layout.fillWidth: true
        tone: "info"
        title: qsTr("Profiles follow the game")
        text: qsTr("While a game with a profile runs, its power mode and scheduler are on; when it ends, yours come back. In game mode, Steam's own per-game settings (the quick-access menu → Performance) also limit the frame rate.")
    }

    // ── Where the games are ─────────────────────────────────────────────────
    Card {
        visible: page.libraries.length > 0
        Layout.fillWidth: true
        title: qsTr("Where your games are")
        subtitle: qsTr("Steam moves games between disks itself: Steam → Settings → Storage. Heroic: the game's settings → Move.")
        icon: "drive-harddisk-symbolic"
        tone: "info"
        spacing: 0
        actions: [ DButton { text: qsTr("Open Steam"); variant: "ghost"; onClicked: Backend.openSteam("steam://open/games") } ]
        Repeater {
            model: page.libraries
            delegate: ColumnLayout {
                id: lib
                required property var modelData
                required property int index
                Layout.fillWidth: true
                spacing: 6
                ListRow {
                    Layout.fillWidth: true
                    iconName: "folder-games"
                    title: lib.modelData.path
                    subtitle: qsTr("%1 · %n game(s)", "", lib.modelData.games).arg(page.storeName(lib.modelData.store))
                    value: Theme.bytes(lib.modelData.size)
                    separator: false
                }
                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 52
                    Layout.bottomMargin: 10
                    spacing: 12
                    DProgressBar {
                        Layout.fillWidth: true
                        value: lib.modelData.total > 0 ? 1 - lib.modelData.free / lib.modelData.total : 0
                        tone: lib.modelData.total > 0 && lib.modelData.free / lib.modelData.total < 0.1 ? "warn" : "accent"
                    }
                    UiText { text: qsTr("%1 free of %2").arg(Theme.bytes(lib.modelData.free)).arg(Theme.bytes(lib.modelData.total)); variant: "small"; tone: "muted" }
                }
            }
        }
    }

    // ── The games, biggest first ────────────────────────────────────────────
    Card {
        Layout.fillWidth: true
        title: qsTr("Games")
        icon: "games-achievements"
        tone: "accent"
        spacing: 0
        Repeater {
            model: page.games
            delegate: ColumnLayout {
                id: game
                required property var modelData
                required property int index
                readonly property bool open: page.editing === modelData.id
                Layout.fillWidth: true
                spacing: 0
                ListRow {
                    Layout.fillWidth: true
                    iconName: "applications-games"
                    title: game.modelData.name
                    subtitle: page.summary(game.modelData.profile) || page.storeName(game.modelData.store)
                    value: game.modelData.size > 0 ? Theme.bytes(game.modelData.size) : ""
                    separator: !game.open && game.index < page.games.length - 1
                    StatusPill { visible: !!page.summary(game.modelData.profile); text: qsTr("Profile"); tone: "accent" }
                    DButton {
                        visible: game.modelData.store === "steam"
                        text: game.open ? qsTr("Close") : qsTr("Profile")
                        variant: "ghost"
                        onClicked: page.edit(game.modelData)
                    }
                }
                // The profile, inline.
                ColumnLayout {
                    visible: game.open
                    Layout.fillWidth: true
                    Layout.leftMargin: 52
                    Layout.bottomMargin: 14
                    spacing: 10
                    UiText { text: qsTr("Power mode while it runs"); variant: "small"; tone: "muted" }
                    ChoiceChips {
                        Layout.fillWidth: true
                        options: [{ id: "", title: qsTr("Keep mine") }, { id: "power-saver", title: qsTr("Power saver") },
                                  { id: "balanced", title: qsTr("Balanced") }, { id: "performance", title: qsTr("Performance") }]
                        current: page.power
                        onPicked: id => page.power = id
                    }
                    UiText { text: qsTr("Scheduler while it runs"); variant: "small"; tone: "muted" }
                    ChoiceChips {
                        Layout.fillWidth: true
                        options: [{ id: "", title: qsTr("Keep mine") }, { id: "lavd", title: qsTr("Gaming") },
                                  { id: "bpfland", title: qsTr("Desktop") }, { id: "default", title: qsTr("Standard") }]
                        current: page.scheduler
                        onPicked: id => page.scheduler = id
                    }
                    RowLayout {
                        spacing: 10
                        DButton {
                            text: qsTr("Save profile")
                            variant: "primary"
                            onClicked: {
                                Backend.setGameProfile(game.modelData.id, game.modelData.name, page.power, page.scheduler)
                                page.editing = ""
                            }
                        }
                        DButton {
                            visible: !!page.summary(game.modelData.profile)
                            text: qsTr("Remove profile")
                            variant: "ghost"
                            onClicked: {
                                Backend.setGameProfile(game.modelData.id, game.modelData.name, "", "", 0)
                                page.editing = ""
                            }
                        }
                    }
                }
            }
        }
        UiText {
            visible: page.games.length === 0
            Layout.fillWidth: true
            text: qsTr("No games installed yet. Steam and Heroic come from Asima App Center.")
            tone: "muted"
            wrapMode: Text.WordWrap
        }
        UiText {
            visible: page.tools.length > 0
            Layout.fillWidth: true
            Layout.topMargin: 8
            text: qsTr("Steam's tools (Proton and runtimes) take another %1.").arg(Theme.bytes(page.tools.reduce((sum, t) => sum + Math.max(0, t.size), 0)))
            variant: "small"
            tone: "subtle"
            wrapMode: Text.WordWrap
        }
    }
}
