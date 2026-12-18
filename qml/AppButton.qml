import QtQuick
import QtQuick.Controls

Button {
    id: control

    property bool selected: false
    property bool alignLeft: false
    property bool prominent: false
    property bool quiet: false
    property bool downloading: false
    property color textColor: Theme.text
    property string mark: ""

    implicitHeight: Theme.controlHeight
    leftPadding: 13
    rightPadding: 13
    font.pixelSize: Theme.fontBody
    font.weight: prominent || selected ? Font.DemiBold : Font.Normal
    hoverEnabled: true
    opacity: enabled || downloading ? 1 : 0.5

    contentItem: Text {
        text: control.mark === "play" ? "▸  " + control.text
              : control.mark === "pause" ? "Ⅱ  " + control.text : control.text
        textFormat: Text.PlainText
        color: control.downloading ? Theme.good
             : control.prominent ? Theme.ink : control.selected ? Theme.accent : control.textColor
        font: control.font
        horizontalAlignment: control.alignLeft ? Text.AlignLeft : Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
    }

    background: ButtonSurface {
        hovered: control.enabled && control.hovered
        color: control.prominent ? (control.down ? "#d4a16c" : control.hovered ? "#f7cc9b" : Theme.accent)
             : control.selected ? Theme.accentSurface
             : control.down || control.hovered ? Theme.panelAlt
             : control.quiet ? "transparent" : Theme.panel
        border.width: control.visualFocus || hovered || (!control.quiet && !control.prominent) ? 1 : 0
        border.color: control.visualFocus ? Theme.accent
                    : control.quiet || control.prominent ? "#18fff3e1"
                    : control.selected ? Theme.accent : Theme.line
        Behavior on color { ColorAnimation { duration: 100 } }
        Rectangle {
            anchors.fill: parent
            radius: parent.radius
            color: Theme.good
            visible: control.downloading
            opacity: 0.10
            SequentialAnimation on opacity {
                running: control.downloading && control.visible
                loops: Animation.Infinite
                NumberAnimation { from: 0.10; to: 0.26; duration: 1250; easing.type: Easing.InOutSine }
                NumberAnimation { from: 0.26; to: 0.10; duration: 1250; easing.type: Easing.InOutSine }
            }
        }
    }
}
