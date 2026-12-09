import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Flow {
    id: line
    spacing: 7
    Layout.fillWidth: true

    Label {
        visible: backend.transcriptWords.length === 0
        text: "Waiting for words"
        color: Theme.muted
        font.pixelSize: Theme.fontBody
    }

    Repeater {
        model: backend.transcriptWords
        Label {
            required property var modelData
            text: modelData.text
            color: modelData.confirmed ? Theme.text : Theme.live
            opacity: modelData.confirmed ? 1 : 0.4
            font.pixelSize: Theme.fontBody
            font.bold: !modelData.confirmed
            Behavior on opacity {
                NumberAnimation { duration: 420; easing.type: Easing.OutCubic }
            }
        }
    }
}
