import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: card
    default property alias body: inner.data
    property color tint: Theme.panel
    property color accent: Theme.accent
    property string title: ""
    implicitHeight: inner.implicitHeight + 28

    Rectangle {
        anchors.fill: parent
        radius: Theme.radius
        color: Qt.rgba(tint.r, tint.g, tint.b, 0.62)
        border.width: 1
        border.color: Qt.rgba(accent.r, accent.g, accent.b, 0.55)
        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 14
            height: 1
            color: Qt.rgba(1, 1, 1, 0.16)
        }
    }

    ColumnLayout {
        id: inner
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 16
        spacing: 8
        Label {
            visible: card.title.length > 0
            text: card.title
            color: card.accent
            font.pixelSize: 12
            font.bold: true
            font.letterSpacing: 0.8
        }
    }
}
