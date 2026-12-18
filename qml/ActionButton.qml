import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

AppButton {
    id: action
    property string symbol: ""
    property string hint: ""
    readonly property color ink: downloading ? Theme.good : prominent ? Theme.ink : selected ? Theme.accent : textColor
    leftPadding: text ? 12 : 9
    rightPadding: leftPadding
    Accessible.name: text || hint
    ToolTip.text: hint
    ToolTip.visible: !!hint && (hovered || visualFocus)
    ToolTip.delay: 400
    contentItem: Item {
        implicitWidth: caption.implicitWidth
        implicitHeight: caption.implicitHeight
        RowLayout {
            id: caption
            anchors.verticalCenter: parent.verticalCenter
            x: action.alignLeft ? 0 : (parent.width - width) / 2
            spacing: 7
            Glyph { name: action.symbol; visible: !!name; ink: action.ink; implicitWidth: 17 }
            Text {
                visible: !!text
                text: action.text
                textFormat: Text.PlainText
                color: action.ink
                font: action.font
            }
        }
    }
}
