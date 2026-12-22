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
    readonly property color ink: downloading ? Theme.text : prominent ? Theme.ink : selected ? Theme.accent : textColor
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
        color: control.ink
        font: control.font
        horizontalAlignment: control.alignLeft ? Text.AlignLeft : Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
    }

    background: ButtonSurface {
        hovered: control.enabled && control.hovered
        color: control.downloading ? Theme.panel
             : control.prominent ? (control.down ? "#d4a16c" : control.hovered ? "#f7cc9b" : Theme.accent)
             : control.selected ? (hovered ? Qt.lighter(Theme.accentSurface, 1.22) : Theme.accentSurface)
             : control.down || control.hovered ? Theme.panelAlt
             : control.quiet ? "transparent" : Theme.panel
        border.width: control.visualFocus || hovered || (!control.quiet && !control.prominent) ? 1 : 0
        border.color: control.visualFocus ? Theme.accent
                    : control.quiet || control.prominent ? "#3cfff3e1"
                    : control.selected ? Theme.accent : Theme.line
        Behavior on color { enabled: !control.downloading; ColorAnimation { duration: 100 } }
        Loader {
            anchors.fill: parent
            active: control.downloading && control.visible
            sourceComponent: Item {
                Gradient {
                    id: spectrum
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0; color: "#ff868f" }
                    GradientStop { position: 0.24; color: "#ffcc78" }
                    GradientStop { position: 0.48; color: "#7de2b4" }
                    GradientStop { position: 0.72; color: "#76caff" }
                    GradientStop { position: 1; color: "#da9bff" }
                }
                Rectangle {
                    anchors.fill: parent
                    anchors.margins: -3
                    radius: Theme.buttonRadius + 3
                    gradient: spectrum
                    opacity: 0.18
                }
                Rectangle {
                    anchors.fill: parent
                    radius: Theme.buttonRadius
                    gradient: spectrum
                    Rectangle {
                        anchors.fill: parent
                        anchors.margins: 2
                        radius: Theme.buttonRadius - 2
                        color: Theme.panel
                    }
                }
                SequentialAnimation on opacity {
                    loops: Animation.Infinite
                    NumberAnimation { from: 0.55; to: 1; duration: 1000; easing.type: Easing.InOutSine }
                    NumberAnimation { from: 1; to: 0.55; duration: 1000; easing.type: Easing.InOutSine }
                }
            }
        }
    }
}
