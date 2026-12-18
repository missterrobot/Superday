import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: row
    property string label: ""
    property string value: ""
    property color valueColor: Theme.text
    Layout.fillWidth: true
    implicitHeight: Math.max(24, valueText.implicitHeight + 4)
    color: "transparent"

    RowLayout {
        anchors.fill: parent
        spacing: 12
        Label {
            text: row.label
            color: Theme.muted
            font.pixelSize: Theme.fontSmall
            Layout.preferredWidth: Math.min(130, row.width * 0.32)
            wrapMode: Text.Wrap
            Layout.alignment: Qt.AlignTop
        }
        Label {
            id: valueText
            textFormat: Text.PlainText
            text: row.value.length ? row.value : "—"
            color: row.valueColor
            font.pixelSize: Theme.fontBody
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }
    }
}
