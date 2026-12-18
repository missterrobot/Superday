import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: badge
    required property string text
    property color tone: Theme.muted
    property string symbol: ""
    visible: text.length > 0
    implicitWidth: contents.implicitWidth + 18
    implicitHeight: 24
    color: Qt.alpha(tone, 0.12)
    radius: 7
    RowLayout {
        id: contents
        anchors.centerIn: parent
        spacing: 5
        Glyph { name: badge.symbol; visible: !!name; ink: badge.tone; implicitWidth: 14 }
        Rectangle { visible: !badge.symbol; implicitWidth: 6; implicitHeight: 6; radius: 3; color: badge.tone }
        Label {
            text: badge.text
            textFormat: Text.PlainText
            color: badge.tone
            font.pixelSize: 12
            font.weight: Font.DemiBold
        }
    }
}
