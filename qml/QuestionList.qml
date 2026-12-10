import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import InterviewCopilot

ColumnLayout {
    id: root
    Layout.fillWidth: true
    Layout.fillHeight: true
    property string tier: "talk_track"
    property string heading: "Questions"
    spacing: Theme.sectionGap

    Label {
        text: root.heading
        color: Theme.text
        font.pixelSize: Theme.fontTitle
        font.bold: true
        Layout.fillWidth: true
        Layout.leftMargin: Theme.pagePad
        Layout.rightMargin: Theme.pagePad
        Layout.topMargin: Theme.pagePad
    }
    Label {
        text: root.tier === "library"
              ? "Background questions that sit outside the main talk track."
              : "Approved answers stay bright. Unapproved answers are grey. Edit the spoken answer, then save it."
        color: Theme.muted
        font.pixelSize: Theme.fontBody
        wrapMode: Text.WordWrap
        Layout.fillWidth: true
        Layout.leftMargin: Theme.pagePad
        Layout.rightMargin: Theme.pagePad
    }
    ListView {
        id: questionList
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.preferredHeight: Math.max(240, (root.parent ? root.parent.height : 640) - 120)
        Layout.maximumHeight: questionList.Layout.preferredHeight
        Layout.leftMargin: Theme.pagePad
        Layout.rightMargin: Theme.pagePad
        Layout.bottomMargin: Theme.pagePad
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        spacing: Theme.sectionGap
        model: backend.questions.filter(question => question.tier === root.tier)
        ScrollBar.vertical: ScrollBar {
            id: listBar
            policy: questionList.contentHeight > questionList.height + 2 ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
            interactive: true
            width: 12
            contentItem: Rectangle {
                implicitWidth: 8
                radius: 4
                color: listBar.pressed ? Theme.accent : Theme.muted
                opacity: 0.9
            }
            background: Rectangle {
                color: Qt.rgba(1, 1, 1, 0.06)
                radius: 4
            }
        }
        delegate: Rectangle {
            required property var modelData
            readonly property bool approved: modelData.approved === true
            width: questionList.width - listBar.implicitWidth - 4
            height: card.implicitHeight + 28
            color: approved ? Qt.rgba(0.12, 0.22, 0.16, 0.72) : Qt.rgba(0.16, 0.17, 0.19, 0.4)
            radius: Theme.radius
            border.width: 1
            border.color: approved ? Theme.good : "#6a7280"
            ColumnLayout {
                id: card
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: Theme.cardPad
                spacing: 8
                Label {
                    text: approved ? "Approved" : "Not approved"
                    color: approved ? Theme.good : Theme.muted
                    font.pixelSize: Theme.fontSmall
                    font.bold: true
                }
                Label {
                    text: modelData.canonical
                    color: approved ? Theme.text : Theme.muted
                    font.pixelSize: Theme.fontSection
                    font.bold: true
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }
                TextArea {
                    id: spokenEdit
                    property string loaded: modelData.spoken
                    text: loaded
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.max(88, implicitHeight)
                    wrapMode: TextArea.Wrap
                    color: approved ? Theme.text : Theme.muted
                    font.pixelSize: Theme.fontBody
                    selectByMouse: true
                    onLoadedChanged: if (!activeFocus)
                        text = loaded
                    background: Rectangle {
                        color: approved ? Qt.rgba(1, 1, 1, 0.05) : Qt.rgba(1, 1, 1, 0.03)
                        border.width: 1
                        border.color: approved ? Theme.good : "#5c6573"
                        radius: Theme.buttonRadius
                    }
                }
                Flow {
                    Layout.fillWidth: true
                    width: parent.width
                    spacing: 8
                    AppButton {
                        text: approved ? "Approved" : "Approve"
                        textColor: approved ? Theme.good : Theme.muted
                        onClicked: backend.approveAnswer(modelData.answerId, !approved)
                    }
                    AppButton {
                        text: "Save"
                        onClicked: backend.saveAnswer(modelData.answerId, spokenEdit.text, modelData.detailed)
                    }
                    AppButton {
                        text: "Wordsmith"
                    }
                }
            }
        }
    }
}
