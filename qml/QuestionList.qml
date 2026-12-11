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
    property bool drafting: false
    property string query: ""
    spacing: Theme.sectionGap

    function visibleQuestions() {
        const needle = query.trim().toLowerCase()
        const rows = backend.questions.filter(function(question) {
            if (question.tier !== root.tier)
                return false
            if (!needle.length)
                return true
            return (question.canonical + "\n" + question.spoken).toLowerCase().indexOf(needle) >= 0
        })
        rows.sort(function(a, b) {
            return (a.approved === true ? 0 : 1) - (b.approved === true ? 0 : 1)
        })
        return rows
    }

    function keepPlace(action) {
        questionList.hold = true
        questionList.savedY = questionList.contentY
        action()
        const y = questionList.savedY
        Qt.callLater(function() {
            const limit = Math.max(0, questionList.contentHeight - questionList.height)
            questionList.contentY = Math.min(y, limit)
            questionList.hold = false
        })
    }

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
              ? "Imported backup questions. A custom talk-track question is checked before this list."
              : "Write the questions you want ready, such as a specific deal. Type the question and the answer, then save."
        color: Theme.muted
        font.pixelSize: Theme.fontBody
        wrapMode: Text.WordWrap
        Layout.fillWidth: true
        Layout.leftMargin: Theme.pagePad
        Layout.rightMargin: Theme.pagePad
    }
    TextField {
        placeholderText: root.tier === "talk_track" ? "Search talk track" : "Search question library"
        Layout.fillWidth: true
        Layout.leftMargin: Theme.pagePad
        Layout.rightMargin: Theme.pagePad
        implicitHeight: Theme.controlHeight
        font.pixelSize: Theme.fontBody
        color: Theme.text
        selectByMouse: true
        onTextChanged: root.query = text
    }
    Connections {
        target: backend
        function onWordsmithFinished(target, answer) {
            root.keepPlace(function() {
                if (target === "draft")
                    draftAnswer.text = answer
            })
        }
    }
    AppButton {
        visible: root.tier === "talk_track"
        text: drafting ? "Cancel new question" : "Add question"
        Layout.leftMargin: Theme.pagePad
        onClicked: drafting = !drafting
    }
    Rectangle {
        visible: root.tier === "talk_track" && drafting
        Layout.fillWidth: true
        Layout.leftMargin: Theme.pagePad
        Layout.rightMargin: Theme.pagePad
        implicitHeight: draftCard.implicitHeight + 28
        color: Qt.rgba(0.16, 0.17, 0.19, 0.4)
        radius: Theme.radius
        border.width: 1
        border.color: "#6a7280"
        ColumnLayout {
            id: draftCard
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: Theme.cardPad
            spacing: 8
            Label { text: "New question"; color: Theme.text; font.pixelSize: Theme.fontSmall; font.bold: true }
            TextArea {
                id: draftQuestion
                placeholderText: "Walk me through project Koki"
                Layout.fillWidth: true
                Layout.preferredHeight: 64
                wrapMode: TextArea.Wrap
                color: Theme.text
                font.pixelSize: Theme.fontBody
                selectByMouse: true
                background: Rectangle { color: Qt.rgba(1, 1, 1, 0.05); border.width: 1; border.color: "#5c6573"; radius: Theme.buttonRadius }
            }
            TextArea {
                id: draftAnswer
                placeholderText: "The answer you want to say"
                Layout.fillWidth: true
                Layout.preferredHeight: 88
                wrapMode: TextArea.Wrap
                color: Theme.text
                font.pixelSize: Theme.fontBody
                selectByMouse: true
                background: Rectangle { color: Qt.rgba(1, 1, 1, 0.05); border.width: 1; border.color: "#5c6573"; radius: Theme.buttonRadius }
            }
            Flow {
                Layout.fillWidth: true
                spacing: 8
                AppButton {
                    text: "Save"
                    onClicked: {
                        root.keepPlace(function() {
                        if (backend.addTalkTrackQuestion(draftQuestion.text, draftAnswer.text)) {
                            draftQuestion.text = ""
                            draftAnswer.text = ""
                            drafting = false
                        }
                        })
                    }
                }
                AppButton {
                    text: backend.wordsmithBusy && backend.wordsmithTarget === "draft" ? "Rewriting…" : "Wordsmith"
                    enabled: !backend.wordsmithBusy
                    onClicked: backend.wordsmithAnswer("draft", 0, 0, "talk_track", draftQuestion.text, draftAnswer.text, "")
                }
            }
        }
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
        highlightFollowsCurrentItem: false
        currentIndex: -1
        spacing: Theme.sectionGap
        property real savedY: 0
        property bool hold: false
        onContentYChanged: if (!hold)
            savedY = contentY
        model: root.visibleQuestions()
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
                    visible: root.tier !== "talk_track"
                    text: modelData.canonical
                    color: approved ? Theme.text : Theme.muted
                    font.pixelSize: Theme.fontSection
                    font.bold: true
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }
                TextArea {
                    id: questionEdit
                    visible: root.tier === "talk_track"
                    property string loaded: modelData.canonical
                    text: loaded
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.max(56, implicitHeight)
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
                Connections {
                    target: backend
                    function onWordsmithFinished(target, answer) {
                        if (target === String(modelData.id))
                            spokenEdit.text = answer
                    }
                }
                Flow {
                    Layout.fillWidth: true
                    width: parent.width
                    spacing: 8
                    AppButton {
                        text: approved ? "Approved" : "Approve"
                        textColor: approved ? Theme.good : Theme.muted
                        onClicked: root.keepPlace(function() { backend.approveAnswer(modelData.answerId, !approved) })
                    }
                    AppButton {
                        text: "Save"
                        onClicked: root.keepPlace(function() {
                            if (root.tier === "talk_track")
                                backend.saveTalkTrack(modelData.id, questionEdit.text, spokenEdit.text)
                            else
                                backend.saveAnswer(modelData.answerId, spokenEdit.text, modelData.detailed)
                        })
                    }
                    AppButton {
                        text: backend.wordsmithBusy && backend.wordsmithTarget === String(modelData.id) ? "Rewriting…" : "Wordsmith"
                        enabled: !backend.wordsmithBusy
                        onClicked: backend.wordsmithAnswer(String(modelData.id), modelData.id, modelData.answerId, root.tier,
                                                           root.tier === "talk_track" ? questionEdit.text : modelData.canonical,
                                                           spokenEdit.text, modelData.detailed || "")
                    }
                    AppButton {
                        visible: root.tier === "talk_track"
                        text: "Delete"
                        onClicked: Window.window.ask("Delete talk-track question",
                                                     "Delete this question? Undo stays in the status bar for a few seconds.\n\n" + modelData.canonical,
                                                     "Delete",
                                                     function() { root.keepPlace(function() { backend.deleteTalkTrackQuestion(modelData.id) }) })
                    }
                }
            }
        }
    }
}
