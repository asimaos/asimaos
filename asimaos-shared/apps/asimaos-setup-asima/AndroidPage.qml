pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Asima.Ui

// Android apps: Android itself (Waydroid's system image, about 1 GB, set up for everyone by a
// system unit), then F-Droid's apps from Asima App Center.
DPage {
    id: page
    title: qsTr("Android apps")
    subtitle: qsTr("Android runs in a window of its own, next to your other apps. Its apps come from F-Droid, through Asima App Center.")

    readonly property var android: (Backend.kinds || []).find(k => k.id === "android") || ({})
    readonly property bool busy: (Backend.job.queue || []).some(e => e.setUp && e.kind === "android")

    // An edition without Waydroid in its system (Asima OS Cosmic LTS, for now).
    Card {
        visible: page.android.available === false
        Layout.fillWidth: true
        title: qsTr("Not on this edition yet")
        subtitle: qsTr("Waydroid, which runs Android and its apps here, isn't part of this edition of Asima OS yet.")
        icon: "smartphone"
        tone: "info"
    }

    Card {
        visible: page.android.available !== false
        Layout.fillWidth: true
        title: qsTr("Android")
        subtitle: page.android.ready ? qsTr("Set up. Android starts when you open one of its apps.")
                                     : qsTr("Downloads Android once (about 1 GB); the administrator's password is asked.")
        icon: "smartphone"
        tone: page.android.ready ? "ok" : "accent"
        actions: [
            DButton {
                visible: !page.android.ready && !page.busy
                text: qsTr("Set up")
                variant: "primary"
                onClicked: Backend.setUp("android")
            },
            DButton {
                visible: page.busy
                text: qsTr("Setting up…")
                variant: "secondary"
                enabled: false
            }
        ]
        ListRow {
            visible: !!page.android.ready
            Layout.fillWidth: true
            iconName: "system-software-install"
            title: qsTr("Get Android apps")
            subtitle: qsTr("F-Droid's apps, in Asima App Center")
            DButton { text: qsTr("Open App Center"); variant: "secondary"; onClicked: Setup.openAppCenter("store") }
        }
        ListRow {
            visible: !!page.android.ready
            Layout.fillWidth: true
            iconName: "smartphone"
            title: qsTr("Android's own screen")
            subtitle: qsTr("Its settings and every app, in one window")
            DButton { text: qsTr("Open"); variant: "ghost"; onClicked: Backend.tool("android", "launch") }
        }
        ListRow {
            visible: !!page.android.ready
            Layout.fillWidth: true
            iconName: "edit-delete"
            title: qsTr("Remove Android")
            subtitle: qsTr("Android and every Android app go; about 1 GB is freed")
            separator: false
            DButton { text: qsTr("Remove"); variant: "ghost"; onClicked: Backend.tool("android", "removeandroid") }
        }
    }
}
