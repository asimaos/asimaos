pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Asima.Ui

// An app file opened with Asima App Center: what it is, before anything is installed.
DPage {
    id: page
    readonly property var f: Backend.file
    title: page.f.title || qsTr("App file")
    subtitle: page.f.name || ""

    Card {
        Layout.fillWidth: true
        title: page.f.name || ""
        subtitle: page.f.detail || ""
        icon: (Backend.kinds.find(k => k.id === page.f.kind) || {}).icon || "package-x-generic"
        tone: page.f.ok ? "accent" : "warn"
        ListRow {
            Layout.fillWidth: true
            title: qsTr("Where it is")
            subtitle: page.f.path || ""
            value: Theme.bytes(page.f.size)
            separator: page.f.kind === "appimage"
        }
        // A command-line AppImage can be a command in the terminal too.
        ListRow {
            visible: page.f.kind === "appimage"
            Layout.fillWidth: true
            title: qsTr("Also a command in the terminal")
            subtitle: qsTr("For programs used in a terminal: typed by name, like any other command.")
            separator: false
            DSwitch { id: asCommand }
        }
        actions: [ DButton { visible: !!page.f.ok; text: qsTr("Install"); variant: "primary"; iconName: "run-install"; onClicked: Backend.installFile(asCommand.checked) } ]
    }

    InfoBanner {
        visible: !!page.f.problem
        Layout.fillWidth: true
        tone: "warn"
        title: qsTr("This file can't be installed")
        text: page.f.problem || ""
    }
}
