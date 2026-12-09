import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: row
    property string label: ""
    property string value: ""
    property color valueColor: Theme.text
    Layout.fillWidth: true
    implicitHeight: Math.max(40, valueText.implicitHeight + 16)
    radius: Theme.buttonRadius
    color: Qt.rgba(1, 1, 1, 0.04)
    border.width: 1
    border.color: Theme.line

    RowLayout {
        anchors.fill: parent
        anchors.margins: 10
        spacing: 12
        Label {
            text: row.label
            color: Theme.muted
            font.pixelSize: Theme.fontSmall
            Layout.preferredWidth: 148
            Layout.alignment: Qt.AlignTop
        }
        Label {
            id: valueText
            text: row.value.length ? row.value : "—"
            color: row.valueColor
            font.pixelSize: Theme.fontBody
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }
    }
}
