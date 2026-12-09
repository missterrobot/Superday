import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: card
    default property alias body: inner.data
    property string title: ""
    property bool fill: false
    implicitHeight: fill ? 220 : inner.implicitHeight + Theme.cardPad * 2

    Rectangle {
        anchors.fill: parent
        radius: Theme.radius
        color: Qt.rgba(0.14, 0.16, 0.22, 0.46)
        border.width: 1
        border.color: Qt.rgba(1, 1, 1, 0.22)
        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: 1
            height: 1
            color: "#66000000"
        }
    }

    ColumnLayout {
        id: inner
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: card.fill ? parent.bottom : undefined
        anchors.margins: Theme.cardPad
        spacing: 10
        Label {
            visible: card.title.length > 0
            text: card.title
            color: Theme.text
            font.pixelSize: Theme.fontSection
            font.bold: true
            Layout.fillWidth: true
        }
    }
}
