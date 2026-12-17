import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

RowLayout {
    id: heading
    property string title: ""
    property string description: ""
    spacing: 12

    Label {
        text: heading.title
        textFormat: Text.PlainText
        color: Theme.text
        font.pixelSize: 19
        font.weight: Font.DemiBold
    }
    Label {
        text: heading.description
        textFormat: Text.PlainText
        color: Theme.muted
        font.pixelSize: Theme.fontSmall
        elide: Text.ElideRight
        Layout.fillWidth: true
        ToolTip.text: text
        ToolTip.visible: descriptionHover.hovered && truncated
        HoverHandler { id: descriptionHover }
    }
}
