import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: root
    objectName: "liveSessionSkeleton"
    clip: true
    Accessible.role: Accessible.ProgressBar
    Accessible.name: "Loading live session"

    property real pulse: 0.20
    SequentialAnimation on pulse {
        running: root.visible && backend.preference("overlay.animations", "1") !== "0"
        loops: Animation.Infinite
        NumberAnimation { to: 0.36; duration: 580; easing.type: Easing.InOutSine }
        NumberAnimation { to: 0.20; duration: 580; easing.type: Easing.InOutSine }
    }

    component Bar: Rectangle {
        height: 10
        radius: Math.min(Theme.buttonRadius, height / 2)
        color: Theme.muted
        opacity: root.pulse
    }
    component Panel: Rectangle {
        width: parent.width
        radius: Theme.radius
        color: Theme.panel
        border.color: Theme.line
        Bar { x: Theme.cardPad; y: 22; width: 16; height: 16; color: Theme.accent }
        Bar { x: Theme.cardPad + 26; y: 24; width: 104; height: 12 }
    }

    Item {
        id: body
        width: Math.max(0, Math.min(1120, root.width - 2 * Theme.pagePad))
        anchors.horizontalCenter: parent.horizontalCenter
        y: 20
        Label {
            height: Theme.controlHeight
            verticalAlignment: Text.AlignVCenter
            text: "Live session"
            color: Theme.text
            font.pixelSize: 23
            font.weight: Font.DemiBold
        }
        Bar {
            anchors.right: parent.right
            width: 126
            height: Theme.controlHeight
            color: Theme.accent
        }
        RowLayout {
            width: body.width
            y: Theme.controlHeight + 16
            spacing: 16
            Column {
                Layout.alignment: Qt.AlignTop
                Layout.fillWidth: true
                Layout.minimumWidth: 330
                Layout.preferredWidth: Math.max(330, Math.round((body.width - 16) * 0.38))
                spacing: 14
                Panel {
                    height: 264
                    Bar { x: Theme.cardPad; y: 56; width: parent.width - 2 * x; height: 36 }
                    Bar { x: Theme.cardPad; y: 104; width: parent.width - 2 * x; height: 8 }
                    Bar { x: Theme.cardPad; y: 132; width: 108; height: 18 }
                    Bar { anchors.right: parent.right; anchors.rightMargin: Theme.cardPad; y: 136; width: 70 }
                    Bar { x: Theme.cardPad; y: parent.height - height - Theme.cardPad; width: parent.width - 2 * x; height: 36 }
                }
                Panel {
                    height: 96
                    Bar { x: Theme.cardPad; y: 63; width: parent.width * 0.8 }
                }
            }
            Column {
                Layout.alignment: Qt.AlignTop
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Layout.preferredWidth: 610
                spacing: 14
                Panel {
                    height: 164
                    Bar { anchors.horizontalCenter: parent.horizontalCenter; y: 74; width: 106; height: 22 }
                    Bar { anchors.horizontalCenter: parent.horizontalCenter; y: 112; width: 166 }
                }
                Panel {
                    height: 160
                    Bar { x: Theme.cardPad; y: 60; width: parent.width * 0.74 }
                    Bar { x: Theme.cardPad; y: 82; width: parent.width * 0.46 }
                    Bar { x: Theme.cardPad; y: 128; width: 84 }
                    Bar { anchors.right: parent.right; anchors.rightMargin: Theme.cardPad; y: 128; width: 130 }
                }
            }
        }
    }
}
