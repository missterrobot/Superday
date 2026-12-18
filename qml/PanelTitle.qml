import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

RowLayout {
    id: header
    required property string text
    required property string symbol
    property color tone: Theme.accent
    Layout.fillWidth: true
    spacing: 9
    Glyph { name: header.symbol; ink: header.tone; implicitWidth: 19 }
    Label {
        Layout.fillWidth: true
        text: header.text
        textFormat: Text.PlainText
        font.pixelSize: Theme.fontSection
        font.weight: Font.DemiBold
        color: Theme.text
        elide: Text.ElideRight
    }
}
