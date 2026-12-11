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
            questionList.contentY = y
            questionList.returnToBounds()
            questionList.hold = false
        })
    }

    property double draftTarget: -1
    property string requestedQuestion: ""
    property string generatedText: ""
    property string draftError: ""
    property bool draftFinished: false
    property double draftProfile: 0
    property double draftResume: 0
    property double draftJob: 0

    function draftWithChatGpt(questionId, question) {
        draftTarget = questionId
        requestedQuestion = question
        draftProfile = backend.profileId
        draftResume = backend.resumeId
        draftJob = backend.jobId
        generatedText = ""
        draftError = ""
        draftFinished = false
        backend.draftTalkTrackAnswer(question)
    }

    function revealDraft(panel) {
        Qt.callLater(function() {
            if (!panel || !panel.visible)
                return
            const y = panel.mapToItem(questionList.contentItem, 0, 0).y
            const previewHeight = Math.min(panel.height, questionList.height * 0.65)
            if (y + previewHeight > questionList.contentY + questionList.height) {
                questionList.contentY = y + previewHeight - questionList.height
                questionList.returnToBounds()
            }
        })
    }

    component AnswerEditor: ScrollView {
        id: pane
        property alias text: editor.text
        property alias placeholderText: editor.placeholderText
        property alias readOnly: editor.readOnly
        property color textColor: Theme.text
        property color borderColor: "#5c6573"
        property bool followStream: false
        Layout.fillWidth: true
        Layout.preferredHeight: Math.max(88, Math.min(editor.implicitHeight, Math.max(110, Math.min(260, root.height * 0.36))))
        clip: true
        contentWidth: availableWidth
        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
        ScrollBar.vertical: ScrollBar {
            id: answerBar
            policy: ScrollBar.AsNeeded
            interactive: true
        }
        background: Rectangle {
            color: Qt.rgba(1, 1, 1, 0.04)
            border.width: 1
            border.color: pane.borderColor
            radius: Theme.buttonRadius
        }
        TextArea {
            id: editor
            textFormat: TextEdit.PlainText
            wrapMode: TextArea.Wrap
            color: pane.textColor
            font.pixelSize: Theme.fontBody
            rightPadding: 18
            selectByMouse: true
            background: null
        }
        onContentHeightChanged: {
            if (followStream && !answerBar.pressed && answerBar.position + answerBar.size >= 0.97) {
                Qt.callLater(function() {
                    if (followStream && !answerBar.pressed)
                        answerBar.position = Math.max(0, 1 - answerBar.size)
                })
            }
        }
    }

    component InlineDraft: ColumnLayout {
        id: preview
        property alias text: output.text
        property string acceptLabel: "Use draft"
        signal accepted
        Layout.fillWidth: true
        spacing: 6

        Label {
            text: backend.talkTrackDraftBusy ? "Drafting with ChatGPT…" : "ChatGPT draft"
            textFormat: Text.PlainText
            color: Theme.muted
            font.pixelSize: Theme.fontSmall
        }
        ColumnLayout {
            visible: backend.talkTrackDraftBusy && !root.generatedText.trim().length
            Layout.fillWidth: true
            Layout.preferredHeight: 88
            spacing: 8
            Repeater {
                model: [0.94, 0.78, 0.56]
                delegate: Rectangle {
                    required property real modelData
                    Layout.preferredWidth: Math.round(preview.width * modelData)
                    Layout.preferredHeight: 8
                    radius: 4
                    color: Theme.muted
                    opacity: 0.25
                    SequentialAnimation on opacity {
                        running: preview.visible && backend.talkTrackDraftBusy && !root.generatedText.trim().length
                        loops: Animation.Infinite
                        NumberAnimation { to: 0.55; duration: 650; easing.type: Easing.InOutSine }
                        NumberAnimation { to: 0.25; duration: 650; easing.type: Easing.InOutSine }
                    }
                }
            }
        }
        AnswerEditor {
            id: output
            visible: root.generatedText.trim().length > 0
            text: root.generatedText
            readOnly: backend.talkTrackDraftBusy
            followStream: backend.talkTrackDraftBusy
            onTextChanged: if (visible && root.draftFinished && !backend.talkTrackDraftBusy && text !== root.generatedText)
                root.generatedText = text
        }
        Label {
            visible: root.draftError.length > 0
            text: root.draftError
            textFormat: Text.PlainText
            color: Theme.warn
            font.pixelSize: Theme.fontSmall
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }
        Flow {
            Layout.fillWidth: true
            spacing: 8
            AppButton {
                text: preview.acceptLabel
                visible: root.draftFinished
                enabled: preview.text.trim().length > 0
                onClicked: preview.accepted()
            }
            AppButton {
                text: "Dismiss"
                enabled: !backend.talkTrackDraftBusy
                onClicked: root.draftTarget = -1
            }
        }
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
        enabled: root.tier === "talk_track"
        function onDataChanged() {
            if (root.draftProfile !== backend.profileId || root.draftResume !== backend.resumeId || root.draftJob !== backend.jobId)
                root.draftTarget = -1
        }
        function onTalkTrackDraftChunk(chunk) {
            if (root.draftTarget >= 0)
                root.generatedText += chunk
        }
        function onTalkTrackDraftFinished(answer, error) {
            if (root.draftTarget < 0)
                return
            if (answer.length)
                root.generatedText = answer
            root.draftError = error
            root.draftFinished = answer.length > 0
        }
    }
    AppButton {
        visible: root.tier === "talk_track"
        text: drafting ? "Cancel new question" : "Add question"
        Layout.leftMargin: Theme.pagePad
        onClicked: {
            drafting = !drafting
            if (drafting)
                questionList.positionViewAtBeginning()
            else if (root.draftTarget === 0)
                root.draftTarget = -1
        }
    }
    ListView {
        id: questionList
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.minimumHeight: 0
        Layout.preferredHeight: 400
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
        header: Item {
            width: questionList.width - listBar.width - 4
            height: root.tier === "talk_track" && root.drafting ? form.implicitHeight + 28 + questionList.spacing : 0
            Rectangle {
                visible: root.tier === "talk_track" && root.drafting
                width: parent.width
                height: form.implicitHeight + 28
                color: Qt.rgba(0.16, 0.17, 0.19, 0.4)
                radius: Theme.radius
                border.width: 1
                border.color: "#6a7280"
                ColumnLayout {
                    id: form
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: Theme.cardPad
                    spacing: 8
                    Label { text: "New question"; color: Theme.text; font.pixelSize: Theme.fontSmall; font.bold: true }
                    AnswerEditor {
                        id: draftQuestion
                        Layout.preferredHeight: 64
                        placeholderText: "Enter an interview question"
                    }
                    AnswerEditor {
                        id: draftAnswer
                        placeholderText: "The answer you want to say"
                    }
                    Connections {
                        target: backend
                        function onWordsmithFinished(target, answer) {
                            if (root.tier === "talk_track" && target === "draft")
                                draftAnswer.text = answer
                        }
                    }
                    Flow {
                        Layout.fillWidth: true
                        spacing: 8
                        AppButton {
                            text: "Save"
                            onClicked: root.keepPlace(function() {
                                if (backend.addTalkTrackQuestion(draftQuestion.text, draftAnswer.text)) {
                                    draftQuestion.text = ""
                                    draftAnswer.text = ""
                                    root.drafting = false
                                    if (root.draftTarget === 0)
                                        root.draftTarget = -1
                                }
                            })
                        }
                        AppButton {
                            text: backend.wordsmithBusy && backend.wordsmithTarget === "draft" ? "Rewriting…" : "Wordsmith"
                            enabled: !backend.wordsmithBusy
                            onClicked: backend.wordsmithAnswer("draft", 0, 0, "talk_track", draftQuestion.text, draftAnswer.text, "")
                        }
                        AppButton {
                            text: "Draft with ChatGPT"
                            enabled: !backend.talkTrackDraftBusy && !backend.wordsmithBusy && draftQuestion.text.trim().length > 0
                            onClicked: {
                                root.draftWithChatGpt(0, draftQuestion.text)
                                root.revealDraft(newQuestionPreview)
                            }
                        }
                    }
                    InlineDraft {
                        id: newQuestionPreview
                        visible: root.draftTarget === 0 && root.requestedQuestion === draftQuestion.text
                        acceptLabel: "Use in editor"
                        onAccepted: {
                            draftAnswer.text = text
                            root.draftTarget = -1
                        }
                    }
                }
            }
        }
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
                AnswerEditor {
                    id: spokenEdit
                    property string loaded: modelData.spoken
                    text: loaded
                    textColor: approved ? Theme.text : Theme.muted
                    borderColor: approved ? Theme.good : "#5c6573"
                    onLoadedChanged: if (!activeFocus)
                        text = loaded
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
                        text: "Draft with ChatGPT"
                        enabled: !backend.talkTrackDraftBusy && !backend.wordsmithBusy && questionEdit.text.trim().length > 0
                        onClicked: {
                            root.draftWithChatGpt(modelData.id, questionEdit.text)
                            root.revealDraft(savedQuestionPreview)
                        }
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
                InlineDraft {
                    id: savedQuestionPreview
                    visible: root.tier === "talk_track" && root.draftTarget === modelData.id
                             && root.requestedQuestion === questionEdit.text
                    acceptLabel: "Save as answer"
                    onAccepted: {
                        const page = root
                        const id = modelData.id
                        const question = page.requestedQuestion
                        const draft = text
                        page.keepPlace(function() {
                            if (backend.saveTalkTrack(id, question, draft))
                                page.draftTarget = -1
                            else
                                page.draftError = backend.status
                        })
                    }
                }
            }
        }
    }
}
