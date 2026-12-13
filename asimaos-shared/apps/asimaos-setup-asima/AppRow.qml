import QtQuick
import QtQuick.Layouts
import Asima.Ui

// An app from Flathub that does a job for Asima OS: Get (for everyone, in the queue), its progress
// with Cancel, or Open once it is there.
ListRow {
    id: row
    // { id, name, summary, icon, installed } from Setup.apps
    required property var app
    property bool last: false
    readonly property string key: "flatpak:" + (row.app.id || "")
    readonly property bool queued: (Backend.pending[row.key] || "") !== ""

    iconName: row.app.icon || "package"
    iconTone: row.app.installed ? "ok" : "info"
    title: row.app.name || ""
    subtitle: row.app.summary || ""
    value: row.app.installed ? qsTr("Installed") : row.queued ? qsTr("Installing…") : ""
    tone: row.app.installed ? "ok" : "neutral"
    separator: !row.last

    DButton {
        visible: !row.app.installed && !row.queued
        text: qsTr("Get")
        variant: "secondary"
        iconName: "download"
        onClicked: Setup.getApp(row.app.id)
    }
    DButton {
        visible: row.queued
        text: qsTr("Cancel")
        variant: "ghost"
        onClicked: Backend.cancelPending(row.key)
    }
    DButton {
        visible: !!row.app.installed
        text: qsTr("Open")
        variant: "ghost"
        onClicked: Setup.openApp(row.app.id)
    }
}
