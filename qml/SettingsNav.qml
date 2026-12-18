import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: nav
    required property var tabs
    required property int current
    required property bool compact
    signal selected(int index)
    readonly property var order: [0, 3, 1, 2, 4, 6, 5, 7, 8]
    readonly property var icons: [
        "route", backend.chatgptSignedIn ? "chatgpt-connected" : "chatgpt",
        backend.ollamaInstalled ? "ollama-installed" : "ollama", "wave", "books", "key",
        backend.account.email ? "google" : "google-white", "pulse", "code"
    ]
    color: Theme.surface
    implicitWidth: compact ? 0 : 198
    implicitHeight: compact ? 53 : 0
    GlassEdge {
        anchors.bottom: parent.bottom
        anchors.right: parent.right
        height: nav.compact ? 1 : parent.height
        width: nav.compact ? parent.width : 1
        color: Theme.line
    }
    RowLayout {
        visible: nav.compact
        anchors.fill: parent
        anchors.leftMargin: Theme.pagePad
        anchors.rightMargin: Theme.pagePad
        spacing: 10
        Glyph { name: nav.icons[nav.current]; ink: Theme.accent }
        Label { text: "Settings"; color: Theme.muted; font.pixelSize: 14 }
        SettingsPicker {
            Accessible.name: "Settings category"
            model: nav.order.map(i => nav.tabs[i])
            optionIcons: nav.order.map(i => nav.icons[i])
            showCurrentIcon: false
            currentIndex: nav.order.indexOf(nav.current)
            onActivated: index => nav.selected(nav.order[index])
        }
    }
    Flickable {
        visible: !nav.compact
        anchors.fill: parent
        contentHeight: menu.implicitHeight + 32
        contentWidth: width
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}
        ColumnLayout {
            id: menu
            y: 12
            x: 12
            width: Math.max(0, parent.width - 24)
            spacing: 3
            Repeater {
                model: nav.order
                delegate: ColumnLayout {
                    id: entry
                    required property int modelData
                    required property int index
                    Layout.fillWidth: true
                    spacing: 6
                    Label {
                        visible: !!text
                        text: entry.index === 0 ? "AI & SPEECH" : entry.index === 4 ? "WORKSPACE" : entry.index === 7 ? "TOOLS" : ""
                        color: Theme.muted
                        font.pixelSize: 10
                        font.letterSpacing: 1.25
                        font.weight: Font.DemiBold
                        Layout.leftMargin: 12
                        Layout.topMargin: entry.index ? 17 : 8
                    }
                    ActionButton {
                        objectName: "settings-" + entry.modelData
                        Layout.fillWidth: true
                        implicitHeight: 38
                        alignLeft: true
                        quiet: true
                        symbol: nav.icons[entry.modelData]
                        text: nav.tabs[entry.modelData]
                        selected: entry.modelData === nav.current
                        textColor: Theme.muted
                        onClicked: nav.selected(entry.modelData)
                    }
                }
            }
        }
    }
}
