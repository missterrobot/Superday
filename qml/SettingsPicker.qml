import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ComboBox {
    id: picker
    Layout.fillWidth: true
    Layout.minimumWidth: 80
    implicitHeight: 37
    font.pixelSize: 14
    property var optionIcons: []
    property bool showCurrentIcon: true
    leftPadding: currentIcon.visible ? 38 : 12
    rightPadding: 33
    hoverEnabled: true
    Glyph {
        id: currentIcon
        visible: picker.showCurrentIcon && !!name
        name: picker.optionIcons[picker.currentIndex] || ""
        x: 12
        anchors.verticalCenter: parent.verticalCenter
    }
    delegate: ItemDelegate {
        required property int index
        width: picker.width
        highlighted: picker.highlightedIndex === index
        contentItem: RowLayout {
            spacing: 9
            Glyph { name: picker.optionIcons[index] || ""; visible: !!name }
            Label {
                Layout.fillWidth: true
                text: picker.textAt(index)
                textFormat: Text.PlainText
                color: Theme.text
                font: picker.font
                elide: Text.ElideRight
            }
        }
        background: Rectangle { color: parent.highlighted ? Theme.accentSurface : Theme.panel }
    }
    indicator: Glyph {
        name: picker.popup.visible ? "up" : "down"
        implicitWidth: 16
        x: picker.width - width - 11
        y: (picker.height - height) / 2
        ink: picker.hovered ? Theme.accent : Theme.muted
    }
    background: ButtonSurface {
        hovered: picker.enabled && picker.hovered
        color: hovered ? Theme.panelAlt : Theme.surface
        border.color: picker.visualFocus || picker.popup.visible ? Theme.accent : picker.hovered ? Theme.muted : Theme.line
    }
    contentItem: Text {
        text: picker.displayText
        textFormat: Text.PlainText
        font: picker.font
        color: picker.enabled ? Theme.text : Theme.muted
        elide: Text.ElideRight
        verticalAlignment: Text.AlignVCenter
        ToolTip.text: text
        ToolTip.visible: truncated && picker.hovered
    }
}
