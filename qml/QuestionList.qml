import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Superday

ColumnLayout {
    id: root
    Layout.fillWidth: true
    Layout.fillHeight: true
    property string tier: "talk_track"
    property string heading: "Questions"
    property bool drafting: false
    property string query: ""
    property var pendingEdits: ({})
    property string rewriteKey: ""
    property string rewriteOriginal: ""
    property string rewriteSavedAnswer: ""
    readonly property string workspaceKey: [backend.profileId, backend.resumeId, backend.jobId,backend.tracker.view.current?.id || 0].join("/")
    property string formerWorkspace: ""
    property var localEdits: ({})
    readonly property int focusQuestion: tier==="talk_track" ? backend.tracker.focusId : 0
    readonly property int columnCount: questionList.usableWidth >= 1000 ? 2 : 1
    signal manageSourcesRequested
    spacing: Theme.sectionGap

    onWorkspaceKeyChanged: {
        if (formerWorkspace) localEdits[formerWorkspace]=pendingEdits
        formerWorkspace=workspaceKey
        pendingEdits = localEdits[workspaceKey] || ({})
        rewriteKey = ""
        draftTarget = -1
        drafting = false
    }

    function storeEdit(key, edit) {
        const edits = Object.assign({}, pendingEdits)
        if (edit && Object.keys(edit).length)
            edits[key] = edit
        else
            delete edits[key]
        pendingEdits = edits
    }

    function editText(key, field, text, saved) {
        const edit = Object.assign({}, pendingEdits[key])
        if (text === saved)
            delete edit[field]
        else
            edit[field] = text
        storeEdit(key, edit)
    }

    function useSuggestion(key, answer, previous, saved) {
        if (answer === previous)
            return
        const edit = Object.assign({}, pendingEdits[key], { previousAnswer: previous })
        if (answer === saved)
            delete edit.answer
        else
            edit.answer = answer
        storeEdit(key, edit)
    }

    function cancelEdit(key, savedAnswer) {
        if (rewriteKey === key)
            rewriteKey = ""
        if (draftTarget === (key === "draft" ? 0 : Number(key)))
            draftTarget = -1
        const edit = Object.assign({}, pendingEdits[key])
        if (edit.previousAnswer === undefined) {
            storeEdit(key, null)
            return
        }
        const previous = edit.previousAnswer
        delete edit.previousAnswer
        if (previous === savedAnswer)
            delete edit.answer
        else
            edit.answer = previous
        storeEdit(key, edit)
    }

    function rewriting(key) {
        return rewriteKey === key && backend.wordsmithBusy
    }

    function wordsmith(key, question, answer, savedAnswer) {
        rewriteKey = key
        rewriteOriginal = answer
        rewriteSavedAnswer = savedAnswer
        backend.wordsmithAnswer(key, question, answer)
    }

    function visibleQuestions() {
        const needle = query.trim().toLowerCase()
        const rows = backend.questions.filter(function(question) {
            if (question.tier !== root.tier)
                return false
            if (root.focusQuestion) return question.id===root.focusQuestion
            if (!needle.length)
                return true
            return (question.canonical + "\n" + question.spoken + "\n" + question.templateTopic).toLowerCase().indexOf(needle) >= 0
        })
        rows.sort(function(a, b) {
            const approvalOrder = (a.approved === true ? 0 : 1) - (b.approved === true ? 0 : 1)
            return approvalOrder || a.id - b.id
        })
        return rows
    }

    function questionPairs() {
        const questions = visibleQuestions()
        const pairs = []
        for (let i = 0; i < questions.length; i += 2)
            pairs.push(questions.slice(i, i + 2))
        return pairs
    }

    function keepPlace(action) {
        const y = questionList.contentY
        const index = questionList.indexAt(1, y + questionList.spacing)
        const item = questionList.itemAtIndex(index)
        const offset = item ? y - item.y : 0
        action()
        Qt.callLater(function() {
            questionList.forceLayout()
            if (index >= 0 && index < questionList.count) {
                questionList.positionViewAtIndex(index, ListView.Beginning)
                const replacement = questionList.itemAtIndex(index)
                questionList.contentY = replacement ? replacement.y + offset : y
            } else {
                questionList.contentY = y
            }
            questionList.returnToBounds()
        })
    }

    function saveQuestion(id, answerId, question, answer, detailed) {
        keepPlace(function() {
            const saved = root.tier === "talk_track" ? backend.saveTalkTrack(id, question, answer)
                                                     : backend.saveAnswer(answerId, answer, detailed)
            if (saved) {
                root.storeEdit(String(id), null)
                if (root.draftTarget === id)
                    root.draftTarget = -1
            }
        })
    }

    function saveNewQuestion(question, answer) {
        keepPlace(function() {
            if (backend.addTalkTrackQuestion(question, answer)) {
                root.storeEdit("draft", null)
                root.drafting = false
                if (root.draftTarget === 0)
                    root.draftTarget = -1
            }
        })
    }

    function deleteQuestion(id, question, savedAnswer) {
        root.Window.window.ask("Delete talk-track question",
                               "Delete this question? Undo stays in the status bar for a few seconds.\n\n" + question,
                               "Delete", function() {
            root.keepPlace(function() {
                if (backend.deleteTalkTrackQuestion(id)) {
                    root.cancelEdit(String(id), savedAnswer)
                    root.storeEdit(String(id), null)
                }
            })
        })
    }

    property double draftTarget: -1
    property string requestedQuestion: ""
    property string generatedText: ""
    property string draftError: ""
    property bool draftFinished: false
    function draftWithChatGpt(questionId, question, notes) {
        draftTarget = questionId
        requestedQuestion = question
        generatedText = ""
        draftError = ""
        draftFinished = false
        backend.draftTalkTrackAnswer(question, notes)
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

    component LoadingLines: Column {
        id: lines
        spacing: 10
        Repeater {
            model: [0.94, 0.78, 0.56]
            delegate: Rectangle {
                required property real modelData
                width: lines.width * modelData
                height: 8
                radius: 4
                color: Theme.muted
                opacity: 0.25
                SequentialAnimation on opacity {
                    running: lines.visible
                    loops: Animation.Infinite
                    NumberAnimation { to: 0.55; duration: 650; easing.type: Easing.InOutSine }
                    NumberAnimation { to: 0.25; duration: 650; easing.type: Easing.InOutSine }
                }
            }
        }
    }

    component AnswerEditor: ScrollView {
        id: pane
        property alias text: editor.text
        property string placeholderText: ""
        property bool readOnly: false
        property bool rewriting: false
        property color textColor: Theme.text
        property color borderColor: Theme.line
        property bool followStream: false
        Layout.fillWidth: true
        Layout.preferredHeight: Math.max(88, hint.visible ? hint.implicitHeight + 20 : 0, Math.min(editor.implicitHeight, Math.max(110, Math.min(260, root.height * 0.36))))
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
            Label {
                id: hint
                visible: !pane.rewriting && !editor.text.length && !editor.preeditText.length && text.length > 0
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.leftMargin: editor.leftPadding
                anchors.rightMargin: editor.rightPadding
                anchors.topMargin: editor.topPadding
                text: pane.placeholderText
                color: Theme.muted
                wrapMode: Text.WordWrap
                font.pixelSize: Theme.fontBody
                textFormat: Text.PlainText
            }
            LoadingLines {
                objectName: "wordsmithSkeleton"
                visible: pane.rewriting
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 14
            }
        }
        TextArea {
            id: editor
            Accessible.description: pane.placeholderText
            textFormat: TextEdit.PlainText
            wrapMode: TextArea.Wrap
            color: pane.textColor
            readOnly: pane.readOnly || pane.rewriting
            opacity: pane.rewriting ? 0 : 1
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
        signal accepted
        Layout.fillWidth: true
        spacing: 6

        Label {
            text: backend.talkTrackDraftBusy ? backend.talkTrackDraftStage : "ChatGPT draft"
            textFormat: Text.PlainText
            color: Theme.muted
            font.pixelSize: Theme.fontSmall
        }
        LoadingLines {
            visible: backend.talkTrackDraftBusy && !root.generatedText.trim().length
            Layout.fillWidth: true
            Layout.preferredHeight: 88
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
                text: "Use draft"
                visible: root.draftFinished
                enabled: preview.text.trim().length > 0
                onClicked: preview.accepted()
            }
            AppButton {
                text: "Cancel"
                onClicked: root.draftTarget = -1
            }
        }
    }

    PageHeading {
        objectName: "questionsPageHeading"
        title: root.heading
        description: root.tier === "library" ? "Imported backup questions. Custom Talk Track answers take priority."
                     : backend.canGenerate ? "Questions and answers for " + backend.jobTitle + "."
                     : "Choose a candidate, resume, and opportunity in Workspace › Notes & setup."
        Layout.fillWidth: true
        Layout.leftMargin: Theme.pagePad
        Layout.rightMargin: Theme.pagePad
        Layout.topMargin: 12
    }
    RowLayout {
        visible: !!root.focusQuestion
        Layout.leftMargin: Theme.pagePad
        AppButton { text: "All Talk Track questions"; onClicked: backend.tracker.openTalk(0) }
        AppButton { text: "Back to dashboard"; onClicked: backend.page="dashboard" }
    }
    TextField {
        id: searchBox
        visible: !root.focusQuestion
        placeholderText: root.tier === "talk_track" ? "Search talk track" : "Search question bank"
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
        target: backend.tracker
        function onFocusChanged() {
            if (root.tier==="talk_track") {
                searchBox.clear()
                questionList.positionViewAtBeginning()
            }
        }
    }
    Connections {
        target: backend
        function onDataChanged() {
            if (importDialog.visible && (importDialog.destinationProfile !== backend.profileId
                || importDialog.destinationResume !== backend.resumeId || importDialog.destinationJob !== backend.jobId))
                importDialog.close()
        }
        function onWordsmithFinished(target, answer) {
            if (target === root.rewriteKey) {
                root.useSuggestion(target, answer, root.rewriteOriginal, root.rewriteSavedAnswer)
                root.rewriteKey = ""
            }
        }
        function onTalkTrackDraftChunk(chunk) {
            if (root.draftTarget >= 0)
                root.generatedText += chunk
        }
        function onTalkTrackDraftFinished(answer, error) {
            if (root.draftTarget < 0)
                return
            root.generatedText = answer
            root.draftError = error
            root.draftFinished = answer.length > 0
        }
    }
    Flow {
        visible: root.tier === "talk_track"
        Layout.fillWidth: true
        Layout.leftMargin: Theme.pagePad
        Layout.rightMargin: Theme.pagePad
        spacing: 8
        AppButton {
            text: drafting ? "Cancel new question" : "Add question"
            onClicked: {
                drafting = !drafting
                if (drafting)
                    questionList.positionViewAtBeginning()
                else {
                    root.cancelEdit("draft", "")
                    root.storeEdit("draft", null)
                }
            }
        }
        AppButton {
            objectName: "loadTalkTrackTemplates"
            text: "Load template questions"
            textColor: Theme.live
            enabled: backend.canGenerate && !backend.talkTrackDraftBusy && !backend.wordsmithBusy
            ToolTip.visible: hovered
            ToolTip.text: "Add first-round questions with blank answers. Existing questions and edits are kept."
            onClicked: {
                if (!backend.loadTalkTrackTemplates())
                    return
                searchBox.clear()
                Qt.callLater(function() {
                    const index = root.visibleQuestions().findIndex(q => q.templateTopic && !q.approved)
                    if (index >= 0)
                        questionList.positionViewAtIndex(Math.floor(index / 2), ListView.Beginning)
                })
            }
        }
        AppButton {
            text: "Import from opportunity"
            enabled: backend.canGenerate
            onClicked: importDialog.open()
        }
    }
    AppButton {
        visible: root.tier === "library"
        text: "Manage bank sources"
        Layout.leftMargin: Theme.pagePad
        onClicked: root.manageSourcesRequested()
    }

    Dialog {
        id: importDialog
        title: "Import talk track"
        parent: root.Window.window ? root.Window.window.contentItem : root
        anchors.centerIn: parent
        width: Math.min(480, Math.max(0, parent.width - 32))
        modal: true

        property var sources: []
        property string error: ""
        property double destinationProfile: 0
        property double destinationResume: 0
        property double destinationJob: 0

        onAboutToShow: {
            destinationProfile = backend.profileId
            destinationResume = backend.resumeId
            destinationJob = backend.jobId
            sources = backend.talkTrackImportSources()
            sourcePick.currentIndex = sources.length ? 0 : -1
            error = ""
        }

        contentItem: ColumnLayout {
            spacing: 12
            Label {
                text: "Copy questions and answers into " + backend.jobTitle + "."
                textFormat: Text.PlainText
                color: Theme.text
                wrapMode: Text.Wrap
                Layout.fillWidth: true
            }
            ComboBox {
                id: sourcePick
                visible: importDialog.sources.length > 0
                model: importDialog.sources
                textRole: "label"
                Accessible.name: "Source opportunity"
                Layout.fillWidth: true
                onActivated: importDialog.error = ""
            }
            Label {
                text: sourcePick.currentIndex < 0
                    ? "No other opportunities for this candidate have saved talk-track questions."
                    : "Questions already in this talk track will be skipped."
                color: Theme.muted
                wrapMode: Text.Wrap
                Layout.fillWidth: true
            }
            Label {
                visible: importDialog.error.length > 0
                text: importDialog.error
                textFormat: Text.PlainText
                color: Theme.danger
                wrapMode: Text.Wrap
                Layout.fillWidth: true
            }
            RowLayout {
                Layout.alignment: Qt.AlignRight
                AppButton { text: "Cancel"; onClicked: importDialog.close() }
                AppButton {
                    readonly property var source: importDialog.sources[sourcePick.currentIndex]
                    text: source ? "Import " + source.questionCount : "Import"
                    prominent: true
                    enabled: !!source
                    onClicked: {
                        if (backend.importTalkTrack(source.preparationId))
                            importDialog.close()
                        else
                            importDialog.error = backend.status
                    }
                }
            }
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
        readonly property real usableWidth: Math.max(0, width - listBar.width - 4)
        model: root.questionPairs()
        header: Item {
            width: questionList.usableWidth
            height: root.tier === "talk_track" && root.drafting ? form.implicitHeight + 28 + questionList.spacing : 0
            Rectangle {
                visible: root.tier === "talk_track" && root.drafting
                width: parent.width
                height: form.implicitHeight + 28
                color: Theme.panel
                radius: Theme.radius
                border.width: 1
                border.color: Theme.line
                ColumnLayout {
                    id: form
                    readonly property var edit: root.pendingEdits.draft || ({})
                    readonly property string question: edit.question ?? ""
                    readonly property string answer: edit.answer ?? ""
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
                        text: form.question
                        readOnly: root.rewriting("draft")
                        onTextChanged: if (text !== form.question)
                            root.editText("draft", "question", text, "")
                    }
                    AnswerEditor {
                        id: draftAnswer
                        placeholderText: "Add your answer or rough notes for ChatGPT"
                        text: form.answer
                        rewriting: root.rewriting("draft")
                        onTextChanged: if (text !== form.answer)
                            root.editText("draft", "answer", text, "")
                    }
                    Flow {
                        Layout.fillWidth: true
                        spacing: 8
                        AppButton {
                            text: "Save"
                            enabled: !root.rewriting("draft")
                            onClicked: root.saveNewQuestion(draftQuestion.text, draftAnswer.text)
                        }
                        AppButton {
                            text: root.rewriting("draft") ? "Rewriting…" : "Wordsmith"
                            enabled: !backend.wordsmithBusy && !backend.talkTrackDraftBusy && !newQuestionPreview.visible
                            onClicked: root.wordsmith("draft", draftQuestion.text, draftAnswer.text, "")
                        }
                        AppButton {
                            text: "Draft with ChatGPT"
                            ToolTip.visible: hovered
                            ToolTip.text: "ChatGPT uses your answer notes, résumé and opportunity to draft, then reviews the result in a second request."
                            enabled: !backend.talkTrackDraftBusy && !backend.wordsmithBusy && draftQuestion.text.trim().length > 0
                            onClicked: {
                                root.draftWithChatGpt(0, draftQuestion.text, draftAnswer.text)
                                root.revealDraft(newQuestionPreview)
                            }
                        }
                        AppButton {
                            text: "Cancel"
                            visible: !!root.pendingEdits.draft && !newQuestionPreview.visible
                            onClicked: root.cancelEdit("draft", "")
                        }
                    }
                    InlineDraft {
                        id: newQuestionPreview
                        visible: root.draftTarget === 0 && root.requestedQuestion === draftQuestion.text
                        onAccepted: {
                            root.useSuggestion("draft", text, draftAnswer.text, "")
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
        delegate: GridLayout {
            id: pair
            required property var modelData
            width: questionList.usableWidth
            height: implicitHeight
            columns: root.columnCount
            columnSpacing: Theme.sectionGap
            rowSpacing: Theme.sectionGap
            Repeater {
                model: pair.modelData
                QuestionCard {}
            }
        }
    }

    component QuestionCard: Rectangle {
        id: questionCard
        required property var modelData
        readonly property string editKey: String(modelData.id)
        readonly property var edit: root.pendingEdits[editKey] || ({})
        readonly property string question: edit.question ?? modelData.canonical
        readonly property string answer: edit.answer ?? modelData.spoken
        readonly property bool rewriting: root.rewriting(editKey)
        readonly property bool approved: modelData.approved === true
        readonly property bool fromTemplate: !!modelData.templateTopic
        readonly property real cardWidth: (questionList.usableWidth - (root.columnCount - 1) * Theme.sectionGap) / root.columnCount
        Layout.minimumWidth: cardWidth
        Layout.preferredWidth: cardWidth
        Layout.maximumWidth: cardWidth
        Layout.alignment: Qt.AlignTop
        implicitHeight: card.implicitHeight + 28
        color: approved ? "#222824" : fromTemplate ? "#20262d" : Theme.panel
        radius: Theme.radius
        border.width: 1
        border.color: approved ? Theme.good : fromTemplate ? "#405565" : Theme.line
        ColumnLayout {
            id: card
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: Theme.cardPad
            spacing: 8
            RowLayout {
                Layout.fillWidth: true
                Label {
                    visible: questionCard.fromTemplate
                    text: "Template · " + modelData.templateTopic
                    color: Theme.live
                    font.pixelSize: Theme.fontSmall
                    font.bold: true
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                }
                Label {
                    text: modelData.unfinished ? "Needs details" : approved ? "Approved" : "Not approved"
                    color: approved ? Theme.good : Theme.muted
                    font.pixelSize: Theme.fontSmall
                    font.bold: true
                }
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
                text: questionCard.question
                textFormat: TextEdit.PlainText
                readOnly: questionCard.rewriting
                Layout.fillWidth: true
                Layout.preferredHeight: Math.max(56, implicitHeight)
                wrapMode: TextArea.Wrap
                color: approved ? Theme.text : Theme.muted
                font.pixelSize: Theme.fontBody
                selectByMouse: true
                onTextChanged: if (text !== questionCard.question)
                    root.editText(questionCard.editKey, "question", text, modelData.canonical)
                background: Rectangle {
                    color: approved ? Qt.rgba(1, 1, 1, 0.05) : Qt.rgba(1, 1, 1, 0.03)
                    border.width: 1
                    border.color: approved ? Theme.good : Theme.line
                    radius: Theme.buttonRadius
                }
            }
            AnswerEditor {
                id: spokenEdit
                placeholderText: root.tier === "talk_track" ? (modelData.templateHint || "Add your answer or rough notes for ChatGPT") : ""
                text: questionCard.answer
                textColor: approved ? Theme.text : Theme.muted
                borderColor: approved ? Theme.good : Theme.line
                rewriting: questionCard.rewriting
                onTextChanged: if (text !== questionCard.answer)
                    root.editText(questionCard.editKey, "answer", text, modelData.spoken)
            }
            Flow {
                Layout.fillWidth: true
                width: parent.width
                spacing: 8
                AppButton {
                    text: approved ? "Approved" : "Approve"
                    enabled: !modelData.unfinished && questionCard.edit.answer===undefined && questionCard.edit.question===undefined
                    textColor: approved ? Theme.good : Theme.muted
                    onClicked: root.keepPlace(function() { backend.approveAnswer(modelData.answerId, !approved) })
                }
                AppButton {
                    text: "Save"
                    enabled: !questionCard.rewriting
                    onClicked: root.saveQuestion(modelData.id, modelData.answerId, questionEdit.text,
                                                 spokenEdit.text, modelData.detailed)
                }
                AppButton {
                    text: questionCard.rewriting ? "Rewriting…" : "Wordsmith"
                    enabled: !backend.wordsmithBusy && !backend.talkTrackDraftBusy && !savedQuestionPreview.visible
                    onClicked: root.wordsmith(questionCard.editKey, questionEdit.text, spokenEdit.text, modelData.spoken)
                }
                AppButton {
                    text: "Cancel"
                    visible: !!root.pendingEdits[questionCard.editKey] && !savedQuestionPreview.visible
                    onClicked: root.cancelEdit(questionCard.editKey, modelData.spoken)
                }
                AppButton {
                    visible: root.tier === "talk_track"
                    text: "Draft with ChatGPT"
                    ToolTip.visible: hovered
                    ToolTip.text: "ChatGPT uses your answer notes, résumé and opportunity to draft, then reviews the result in a second request."
                    enabled: !backend.talkTrackDraftBusy && !backend.wordsmithBusy && questionEdit.text.trim().length > 0
                    onClicked: {
                        root.draftWithChatGpt(modelData.id, questionEdit.text, spokenEdit.text)
                        root.revealDraft(savedQuestionPreview)
                    }
                }
                AppButton {
                    visible: root.tier === "talk_track"
                    text: "Delete"
                    onClicked: root.deleteQuestion(modelData.id, modelData.canonical, modelData.spoken)
                }
            }
            InlineDraft {
                id: savedQuestionPreview
                visible: root.tier === "talk_track" && root.draftTarget === modelData.id
                         && root.requestedQuestion === questionEdit.text
                onAccepted: {
                    root.useSuggestion(questionCard.editKey, text, spokenEdit.text, modelData.spoken)
                    root.draftTarget = -1
                }
            }
        }
    }
}
