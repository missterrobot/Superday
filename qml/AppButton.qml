import QtQuick
import QtQuick.Controls

Button {
    id: control
    property bool selected: false
    property bool alignLeft: false
    property color textColor: Theme.text
    property bool prominent: false
    property string mark: ""

    implicitHeight: Theme.controlHeight
    leftPadding: 14
    rightPadding: 14
    font.pixelSize: Theme.fontBody
    opacity: enabled || prominent ? 1 : 0.4
    scale: pressed ? 0.97 : 1
    Behavior on scale {
        NumberAnimation { duration: 90; easing.type: Easing.OutQuad }
    }

    contentItem: Item {
        implicitWidth: labelRow.implicitWidth
        implicitHeight: labelRow.implicitHeight
        Row {
            id: labelRow
            anchors.verticalCenter: parent.verticalCenter
            anchors.left: control.alignLeft ? parent.left : undefined
            anchors.horizontalCenter: control.alignLeft ? undefined : parent.horizontalCenter
            spacing: control.mark === "play" || control.mark === "pause" ? 8 : 0
            Item {
                width: control.mark === "play" || control.mark === "pause" ? 12 : 0
                height: 12
                visible: width > 0
                anchors.verticalCenter: parent.verticalCenter
                Canvas {
                    id: markIcon
                    anchors.fill: parent
                    onPaint: {
                        const ctx = getContext("2d")
                        ctx.clearRect(0, 0, width, height)
                        ctx.fillStyle = control.enabled ? control.textColor : Theme.muted
                        if (control.mark === "play") {
                            ctx.beginPath()
                            ctx.moveTo(1, 0)
                            ctx.lineTo(11, 6)
                            ctx.lineTo(1, 12)
                            ctx.closePath()
                            ctx.fill()
                        } else {
                            ctx.fillRect(1, 0, 3, 12)
                            ctx.fillRect(7, 0, 3, 12)
                        }
                    }
                    onWidthChanged: requestPaint()
                    onHeightChanged: requestPaint()
                    Connections {
                        target: control
                        function onMarkChanged() { markIcon.requestPaint() }
                        function onEnabledChanged() { markIcon.requestPaint() }
                    }
                }
            }
            Text {
                text: control.text
                color: control.prominent ? "#f4fff8" : (control.enabled ? control.textColor : Theme.muted)
                font.pixelSize: Theme.fontBody
                font.bold: control.selected || control.prominent
                verticalAlignment: Text.AlignVCenter
            }
        }
    }

    background: Item {
        Rectangle {
            anchors.fill: face
            anchors.topMargin: 3
            radius: Theme.buttonRadius
            color: "#000000"
            opacity: control.pressed ? 0.18 : 0.42
            Behavior on opacity { NumberAnimation { duration: 90 } }
        }
        Rectangle {
            id: face
            anchors.fill: parent
            anchors.topMargin: control.pressed ? 2 : 0
            anchors.bottomMargin: control.pressed ? 0 : 3
            radius: Theme.buttonRadius
            border.width: 1
            border.color: control.prominent ? Theme.good : (control.hovered || control.selected ? "#8b95a6" : "#667184")
            color: control.prominent ? "#2f6b4a" : (control.selected ? "#4c5668" : (control.hovered ? "#414b5e" : "#343d4e"))
            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.leftMargin: 2
                anchors.rightMargin: 2
                height: 1
                color: "#99000000"
            }
            Behavior on anchors.topMargin { NumberAnimation { duration: 90; easing.type: Easing.OutQuad } }
        }
    }
}
