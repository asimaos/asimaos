pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as B
import Asima.Ui

DPage {
    id: page
    title: qsTr("Gaming")
    subtitle: qsTr("Performance, scheduling and graphics: tuned for play, without breaking anything else.")

    readonly property var g: Backend.gaming
    readonly property var gpus: Backend.device.gpus || []
    readonly property var win: B.ApplicationWindow.window

    // ── Power mode (power-profiles-daemon) ───────────────────────────────────
    UiText { text: qsTr("Power mode"); variant: "overline"; tone: "subtle" }
    GridLayout {
        Layout.fillWidth: true
        columns: page.contentWidth > 820 ? 3 : 1
        columnSpacing: 14
        rowSpacing: 14
        Repeater {
            model: [
                { id: "power-saver", icon: "battery-080", title: qsTr("Power saver"), detail: qsTr("Longest battery, cooler and quieter") },
                { id: "balanced", icon: "speedometer", title: qsTr("Balanced"), detail: qsTr("Fast when needed, efficient otherwise") },
                { id: "performance", icon: "games-achievements", title: qsTr("Performance"), detail: qsTr("Highest clocks for games and builds") }
            ]
            delegate: SelectCard {
                required property var modelData
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                iconName: modelData.icon
                title: modelData.title
                subtitle: modelData.detail
                selected: Backend.power.profile === modelData.id
                disabledLabel: Backend.power.available ? "" : qsTr("Unavailable")
                onToggled: Backend.setPowerProfile(modelData.id)
            }
        }
    }

    // ── CPU scheduler (sched-ext) ────────────────────────────────────────────
    Card {
        Layout.fillWidth: true
        title: qsTr("CPU scheduler")
        subtitle: qsTr("Decides which program runs next. The gaming scheduler is on from the start: it keeps frame times smooth even while something compiles in the background. Your choice stays after a restart.")
        icon: "view-process-system"
        actions: [ StatusPill { visible: !page.g.schedulerAvailable; text: qsTr("Not on this computer"); tone: "neutral" } ]

        GridLayout {
            Layout.fillWidth: true
            columns: page.contentWidth > 820 ? 3 : 1
            columnSpacing: 12
            rowSpacing: 12
            Repeater {
                model: [
                    { id: "default", title: qsTr("Standard"), detail: qsTr("Linux's built-in scheduler, good for everything") },
                    { id: "lavd", title: qsTr("Gaming"), detail: qsTr("scx_lavd: lowest latency for games") },
                    { id: "bpfland", title: qsTr("Desktop"), detail: qsTr("scx_bpfland: snappy apps under heavy load") }
                ]
                delegate: SelectCard {
                    required property var modelData
                    Layout.fillWidth: true
                    Layout.fillHeight: true   // the same height, however the descriptions wrap
                    Layout.preferredWidth: 1
                    padding: 14
                    title: modelData.title
                    subtitle: modelData.detail
                    selected: page.g.scheduler === modelData.id
                    disabledLabel: page.g.schedulerAvailable || modelData.id === "default" ? "" : qsTr("Later")
                    onToggled: Backend.set("gaming", "scheduler", modelData.id)
                }
            }
        }
    }

    GridLayout {
        Layout.fillWidth: true
        columns: page.contentWidth > 860 ? 2 : 1
        columnSpacing: 20
        rowSpacing: 20

        // ── In-game helpers ──────────────────────────────────────────────────
        Card {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredWidth: 1
            title: qsTr("In games")
            icon: "games-achievements"
            spacing: 0
            ListRow {
                Layout.fillWidth: true
                title: qsTr("Performance overlay")
                subtitle: qsTr("FPS, temperatures and load on top of games (MangoHud)")
                DSwitch { checked: !!page.g.overlay; onToggled: Backend.set("gaming", "overlay", checked) }
            }
            ListRow {
                Layout.fillWidth: true
                title: qsTr("GameMode")
                subtitle: page.g.gamemodeClients > 0 ? qsTr("Boosting %n game(s) right now", "", page.g.gamemodeClients)
                                                    : qsTr("Turns on automatically when a game asks for it")
                value: page.g.gamemode ? qsTr("Ready") : qsTr("Not running")
                tone: page.g.gamemode ? "ok" : "neutral"
            }
            ListRow {
                Layout.fillWidth: true
                title: qsTr("Virtual surround for headphones")
                subtitle: qsTr("A 7.1 sound output that places each sound around you; choose it in the volume menu")
                DSwitch {
                    checked: Backend.virtualSurround
                    onToggled: Backend.setVirtualSurround(checked)
                    Accessible.name: qsTr("Virtual surround for headphones")
                }
            }
            ListRow {
                Layout.fillWidth: true
                title: qsTr("Fast Windows-game sync (ntsync)")
                subtitle: qsTr("Makes games running through Proton smoother")
                value: page.g.ntsync ? qsTr("Active") : qsTr("Not available")
                tone: page.g.ntsync ? "ok" : "warn"
                separator: page.g.shaderCache > 0
            }
            ListRow {
                Layout.fillWidth: true
                visible: page.g.shaderCache > 0
                title: qsTr("Shader cache")
                subtitle: qsTr("Pre-compiled shaders make games stutter less")
                value: Theme.bytes(page.g.shaderCache)
                separator: false
            }
        }

        // ── Graphics ─────────────────────────────────────────────────────────
        Card {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredWidth: 1
            title: qsTr("Graphics")
            icon: "monitor"
            tone: "info"
            spacing: 0
            Repeater {
                model: page.gpus
                delegate: ListRow {
                    required property var modelData
                    required property int index
                    Layout.fillWidth: true
                    iconName: "monitor"
                    title: modelData.name || qsTr("Graphics")
                    subtitle: qsTr("Driver: %1").arg(modelData.driver || "–")
                    value: page.gpus.length > 1 ? (modelData.primary ? qsTr("Desktop") : qsTr("Games")) : qsTr("In use")
                    tone: "ok"
                    separator: index < page.gpus.length - 1 || page.g.hybrid
                }
            }
            ListRow {
                Layout.fillWidth: true
                visible: !!page.g.hybrid
                title: qsTr("Two GPUs")
                subtitle: qsTr("Games and Steam start on the dedicated GPU; the desktop stays on the efficient one")
                separator: false
            }
        }
    }

    // ── Game mode (D55): Steam's full-screen interface in gamescope, only with Steam ──
    Card {
        Layout.fillWidth: true
        visible: !!page.g.steam
        title: qsTr("Game mode")
        subtitle: qsTr("Steam's full-screen interface as the whole screen, like a games console, in gamescope as on SteamOS. In Steam, Power → Switch to Desktop brings you back.")
        icon: "input-gamepad"
        tone: "accent"
        spacing: 0
        actions: [
            DButton {
                text: qsTr("Switch to game mode")
                iconName: "media-playback-start"
                onClicked: page.win.confirm({
                    title: qsTr("Switch to game mode?"),
                    text: qsTr("You are signed out of the desktop, then Steam starts on the whole screen. Save your work first: open apps close."),
                    icon: "input-gamepad", confirmText: qsTr("Switch to game mode")
                }, () => Backend.switchToGameMode())
            }
        ]
        // Handhelds can start in game mode every time (D55).
        ListRow {
            Layout.fillWidth: true
            visible: !!Backend.handheld.supported
            title: qsTr("Start in game mode")
            subtitle: qsTr("Switching on goes straight into Steam, without signing in: anyone who turns this device on can play and use your Steam account. The disk's passphrase or TPM unlock still protect your files at start-up.")
            separator: false
            DSwitch {
                id: gameModeSwitch
                checked: !!Backend.handheld.gameMode
                onToggled: {
                    if (!checked)
                        return Backend.set("handheld", "gameMode", false)
                    // Stays off until confirmed (and the service has switched it on).
                    gameModeSwitch.checked = Qt.binding(() => !!Backend.handheld.gameMode)
                    page.win.confirm({
                        title: qsTr("Start in game mode?"),
                        text: qsTr("This device then signs you in by itself, straight into Steam. Anyone who turns it on can play and use your Steam account."),
                        icon: "input-gamepad", tone: "warn", confirmText: qsTr("Start in game mode")
                    }, () => Backend.set("handheld", "gameMode", true))
                }
            }
        }
    }

    InfoBanner {
        Layout.fillWidth: true
        tone: "accent"
        iconName: "input-gamepad"
        title: page.g.steam ? qsTr("Steam is installed") : qsTr("Get your games")
        text: qsTr("Steam, Heroic (Epic, GOG) and Lutris come from Flathub, in Asima App Center. Asima OS already has the drivers, GameMode and controller support they need.")
        DButton { text: qsTr("Asima App Center"); variant: "secondary"; iconName: "applications-all-symbolic"; onClicked: Backend.openApp("asimaos-appcenter --page store") }
    }

    // ── Benchmark (Stable 1.12): this computer against itself ───────────────
    Card {
        id: bench
        readonly property var b: Backend.benchmark
        readonly property var now: b.now || ({})
        readonly property var before: b.before || ({})
        Layout.fillWidth: true
        title: qsTr("Benchmark")
        subtitle: qsTr("Compare this computer with itself: after a driver, a setting or an update. Close games and big apps first.")
        icon: "speedometer"
        tone: "info"
        spacing: 0
        actions: [
            DButton {
                text: bench.b.running === "cpu" || bench.b.running === "disk" ? qsTr("Measuring…") : qsTr("Processor and disk")
                variant: "ghost"
                enabled: !bench.b.running
                onClicked: Backend.runBenchmark("quick")
            },
            DButton {
                text: bench.b.running === "gpu" ? qsTr("Measuring…") : qsTr("Graphics (2 min)")
                variant: "ghost"
                enabled: !bench.b.running
                onClicked: Backend.runBenchmark("gpu")
            }
        ]
        function compare(key, unit) {
            const n = bench.now[key], p = bench.before[key]
            if (!(n > 0))
                return ""
            const text = Math.round(n) + unit
            if (!(p > 0))
                return text
            const change = Math.round((n - p) / p * 100)
            return change === 0 ? qsTr("%1 · same as before").arg(text)
                 : change > 0 ? qsTr("%1 · %2 % faster than before").arg(text).arg(change)
                              : qsTr("%1 · %2 % slower than before").arg(text).arg(-change)
        }
        Repeater {
            model: [
                { key: "cpu", title: qsTr("Processor, every core"), unit: " MB/s", icon: "view-process-system" },
                { key: "write", title: qsTr("Disk, writing"), unit: " MB/s", icon: "drive-harddisk-symbolic" },
                { key: "read", title: qsTr("Disk, reading"), unit: " MB/s", icon: "drive-harddisk-symbolic" },
                { key: "gpu", title: qsTr("Graphics (Vulkan)"), unit: "", icon: "video-display" }
            ].filter(r => bench.now[r.key] > 0)
            delegate: ListRow {
                required property var modelData
                required property int index
                Layout.fillWidth: true
                iconName: modelData.icon
                title: modelData.title
                value: bench.compare(modelData.key, modelData.unit)
            }
        }
        UiText {
            visible: !(bench.now.cpu > 0) && !(bench.now.gpu > 0)
            text: qsTr("No results yet.")
            tone: "muted"
        }
        UiText {
            visible: !!bench.now.when
            Layout.topMargin: 6
            text: qsTr("Measured %1. Higher is faster.").arg(bench.now.when || "")
            variant: "small"
            tone: "subtle"
        }
    }
}
