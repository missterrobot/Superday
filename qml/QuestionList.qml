import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import InterviewCopilot

ColumnLayout {
    id: root
    property string tier: "talk_track"
    property string heading: "Questions"

    Label { text: root.heading; color: Theme.text; font.pixelSize: 28; font.bold: true }
    ListView {
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        spacing: 8
        model: backend.questions
        delegate: Rectangle {
            required property var modelData
            width: ListView.view.width
            height: modelData.tier === root.tier || root.tier === "library" ? 96 : 0
            visible: height > 0
            color: Theme.panel
            radius: Theme.radius
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 10
                Label { text: modelData.canonical; color: Theme.text; font.bold: true; Layout.fillWidth: true; elide: Text.ElideRight }
                Label { text: modelData.spoken; color: Theme.muted; Layout.fillWidth: true; elide: Text.ElideRight }
                Button {
                    text: modelData.approved ? "Approved" : "Approve"
                    onClicked: backend.approveAnswer(modelData.answerId, !modelData.approved)
                }
            }
        }
    }
}
