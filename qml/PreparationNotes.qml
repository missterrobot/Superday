import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Superday

ColumnLayout {
    id: prep
    objectName: "preparationNotes"
    required property HoverHandler glowSource
    spacing: 12
    signal requestDelete(var id)
    property string section: "workspace"
    readonly property string workspace: backend.profileId + "/" + backend.jobId
    readonly property bool assigned: backend.profileId > 0 && backend.jobId > 0
    readonly property bool asking: section === "questions"
    readonly property var tabs: [
        ["workspace", "Workspace"], ["intro", "Intro"], ["questions", "My questions"],
        ["outro", "Outro"], ["notes", "Call notes"]
    ]
    property var saved: ({})
    property var questions: []
    property int editing: -1
    property var suggestions: []
    property var history: []
    property string notice: ""
    property bool failed: false
    property bool ready: false
    property bool awaiting: false
    property var drafts: ({})
    readonly property var scopes: {
        const options = []
        if (assigned) options.push(["workspace", "This candidate and opportunity"])
        if (backend.profileId) options.push(["profile", "This candidate without an opportunity"])
        if (backend.jobId) options.push(["job", "This opportunity without a candidate"])
        options.push(["unassigned", "Calls without a candidate or opportunity"])
        return options
    }
    function switchSection(next) {
        if (section === next) return
        drafts[section] = { text: editor.text, editing: editing }
        section = next
    }

    function load() {
        if (!ready) return
        awaiting = false
        notice = ""
        suggestions = []
        editing = -1
        saved = backend.interviewMaterials()
        questions = saved.questions || []
        const draft = drafts[section]
        if (draft) editing = draft.editing
        editor.text = draft ? draft.text : asking ? "" : saved[section] || ""
        history = section === "notes" ? backend.callHistory(scopes[Math.max(0, scope.currentIndex)]?.[0] || "workspace") : []
        previous.currentIndex = history.length ? 0 : -1
    }
    function save(list) {
        const intro = section === "intro" ? editor.text.trim() : saved.intro || ""
        const outro = section === "outro" ? editor.text.trim() : saved.outro || ""
        failed = !backend.saveInterviewMaterials(intro, list, outro)
        if (failed) {
            notice = "Could not save. Your edits are still here."
            return false
        }
        saved = backend.interviewMaterials()
        questions = saved.questions || []
        notice = "Saved locally"
        return true
    }
    function saveEditor() {
        const list = questions.slice()
        if (asking) {
            const value = editor.text.trim()
            if (!value) return
            if (list.some((q, i) => i !== editing && q.toLowerCase() === value.toLowerCase())) {
                failed = true
                notice = "This question is already on your list."
                return
            }
            if (editing < 0) list.push(value)
            else list[editing] = value
        }
        if (save(list)) {
            if (asking) editor.clear()
            notice = "Saved locally"
            editing = -1
            suggestions = []
        }
    }
    function generate(polish) {
        notice = ""
        suggestions = []
        awaiting = true
        backend.draftMaterial(section, asking && !polish ? questions.join("\n") : editor.text, polish)
    }
    Component.onCompleted: { ready = true; load() }
    onWorkspaceChanged: { drafts = ({}); scope.currentIndex = 0; load() }
    onSectionChanged: load()
    Connections {
        target: backend
        function onQuestionsToAskChanged() {
            prep.saved = backend.interviewMaterials()
            prep.questions = prep.saved.questions || []
        }
        function onMaterialReady(section, items, error) {
            if (!prep.awaiting || section !== prep.section) return
            prep.awaiting = false
            prep.suggestions = items
            prep.failed = !!error
            prep.notice = error
        }
        function onCallHistoryChanged() {
            if (prep.section === "notes") prep.load()
        }
    }
    RowLayout {
        spacing: 4
        Repeater {
            model: prep.tabs
            AppButton {
                required property var modelData
                objectName: "prep-" + modelData[0]
                text: modelData[1]
                readonly property bool current: prep.section === modelData[0]
                Accessible.selected: current
                textColor: current ? Theme.accent : Theme.text
                quiet: true
                onClicked: prep.switchSection(modelData[0])
                Rectangle {
                    visible: parent.current
                    anchors.bottom: parent.bottom
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: parent.width - 24
                    height: 2
                    radius: 1
                    color: Theme.accent
                }
            }
        }
    }
    Label {
        visible: prep.section !== "workspace"
        text: prep.assigned ? backend.profileName + "  ·  " + backend.jobTitle
                            : "Choose a candidate and opportunity in Workspace to prepare for a call."
        color: prep.assigned ? Theme.muted : Theme.warn
        font.pixelSize: Theme.fontBody
        Layout.fillWidth: true
        elide: Text.ElideRight
        textFormat: Text.PlainText
    }

    GlassCard {
        glowSource: prep.glowSource
        Layout.fillWidth: true
        visible: prep.assigned && ["intro", "questions", "outro"].includes(prep.section)
        title: prep.asking ? "Questions to ask the interviewer"
             : prep.section === "intro" ? "Opening introduction" : "Closing remarks"
        ScrollView {
            Layout.fillWidth: true
            Layout.preferredHeight: prep.asking ? 80 : 174
            clip: true
            TextArea {
                id: editor
                objectName: "materialEditor"
                selectByMouse: true
                wrapMode: TextEdit.Wrap
                textFormat: TextEdit.PlainText
                color: Theme.text
                padding: 12
                font.pixelSize: 16
                placeholderText: prep.asking ? "Write a question for the interviewer…"
                    : prep.section === "intro" ? "Introduce yourself in your own words…" : "How would you like to close the conversation?"
                background: GlassEdge { glowSource: prep.glowSource; radius: 8; color: Theme.bg; border.color: editor.activeFocus ? Theme.accent : Theme.line }
                onTextChanged: if (!prep.failed) prep.notice = ""
            }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            AppButton {
                objectName: "saveMaterial"
                prominent: true
                text: prep.asking ? (prep.editing < 0 ? "Add question" : "Save changes") : "Save"
                enabled: prep.asking ? !!editor.text.trim() : editor.text.trim() !== (prep.saved[prep.section] || "")
                onClicked: prep.saveEditor()
            }
            AppButton {
                visible: prep.asking && prep.editing >= 0
                text: "Cancel"
                onClicked: { prep.editing = -1; editor.clear(); prep.suggestions = []; prep.notice = "" }
            }
            AppButton {
                objectName: "draftMaterial"
                text: prep.asking ? "Suggest five" : backend.preparationProvider === "chatgpt" ? "Draft with ChatGPT"
                    : backend.preparationProvider === "ollama" ? "Draft with Ollama"
                    : backend.preparationProvider === "openai" ? "Draft with OpenAI" : "Draft with AI"
                enabled: !backend.materialBusy
                visible: prep.editing < 0
                onClicked: prep.generate(false)
            }
            AppButton {
                objectName: "polishMaterial"
                text: "Wordsmith"
                enabled: !!editor.text.trim() && !backend.materialBusy
                onClicked: prep.generate(true)
            }
            Label {
                Layout.fillWidth: true
                text: prep.awaiting ? "Writing…" : prep.notice
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                color: prep.awaiting ? Theme.accent : prep.failed ? Theme.danger : Theme.good
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            visible: prep.suggestions.length > 0
            Label {
                text: prep.suggestions.length > 1 ? "Choose questions to add" : "Suggested wording"
                color: Theme.accent
                font.weight: Font.DemiBold
            }
            Repeater {
                id: choices
                model: prep.suggestions
                RowLayout {
                    required property var modelData
                    required property int index
                    property alias picked: pick.checked
                    Layout.fillWidth: true
                    CheckBox {
                        id: pick
                        visible: prep.suggestions.length > 1
                        objectName: "pickSuggestion" + parent.index
                        Accessible.name: parent.modelData
                    }
                    Label {
                        Layout.fillWidth: true
                        text: parent.modelData
                        textFormat: Text.PlainText
                        color: Theme.text
                        wrapMode: Text.Wrap
                        font.pixelSize: 15
                        TapHandler { onTapped: pick.checked = !pick.checked }
                    }
                }
            }
            RowLayout {
                AppButton {
                    objectName: "acceptSuggestions"
                    text: prep.suggestions.length > 1 ? "Add selected" : "Use draft"
                    onClicked: {
                        if (prep.suggestions.length === 1) {
                            editor.text = prep.suggestions[0]
                            editor.forceActiveFocus()
                        } else {
                            const list = prep.questions.slice()
                            for (let i = 0; i < choices.count; ++i)
                                if (choices.itemAt(i).picked) list.push(prep.suggestions[i])
                            if (list.length === prep.questions.length) {
                                prep.failed = true
                                prep.notice = "Select at least one question."
                                return
                            }
                            if (!prep.save(list)) return
                        }
                        prep.suggestions = []
                    }
                }
                AppButton { text: "Dismiss"; quiet: true; onClicked: { prep.suggestions = []; prep.notice = "" } }
            }
        }
    }

    GlassCard {
        glowSource: prep.glowSource
        Layout.fillWidth: true
        visible: prep.asking && prep.assigned && prep.questions.length > 0
        title: "My list  ·  " + prep.questions.length
        Repeater {
            model: prep.questions
            RowLayout {
                id: row
                required property int index
                required property string modelData
                Layout.fillWidth: true
                enabled: prep.editing < 0 && !prep.awaiting && !prep.suggestions.length
                Label {
                    Layout.fillWidth: true
                    text: (row.index + 1) + ".  " + row.modelData
                    textFormat: Text.PlainText
                    color: Theme.text
                    wrapMode: Text.Wrap
                    font.pixelSize: 15
                }
                AppButton {
                    text: "↑"
                    Accessible.name: "Move question up"
                    enabled: row.index > 0
                    onClicked: {
                        const list = prep.questions.slice()
                        list.splice(row.index - 1, 0, list.splice(row.index, 1)[0])
                        prep.save(list)
                    }
                }
                AppButton {
                    text: "Edit"
                    objectName: "editQuestion" + row.index
                    onClicked: {
                        prep.editing = row.index
                        prep.suggestions = []
                        editor.text = row.modelData
                        editor.forceActiveFocus()
                    }
                }
                AppButton {
                    text: "Remove"
                    quiet: true
                    textColor: Theme.danger
                    onClicked: {
                        const list = prep.questions.slice()
                        list.splice(row.index, 1)
                        prep.save(list)
                    }
                }
            }
        }
    }

    GlassCard {
        glowSource: prep.glowSource
        visible: prep.section === "notes"
        Layout.fillWidth: true
        title: "Past calls"
        ComboBox {
            id: scope
            visible: prep.scopes.length > 1
            Layout.fillWidth: true
            model: prep.scopes.map(item => item[1])
            onActivated: prep.load()
        }
        Label {
            visible: !prep.history.length
            text: "No saved notes here yet. Notes appear after a call ends."
            color: Theme.muted
        }
        RowLayout {
            visible: prep.history.length > 0
            ComboBox {
                id: previous
                objectName: "callHistory"
                Layout.fillWidth: true
                model: prep.history.map(item => new Date(item.started).toLocaleString(Qt.locale(), Locale.ShortFormat))
            }
            AppButton {
                text: "Delete notes"
                textColor: Theme.danger
                onClicked: prep.requestDelete(prep.history[previous.currentIndex].id)
            }
        }
        ScrollView {
            visible: prep.history.length > 0
            Layout.fillWidth: true
            Layout.preferredHeight: 230
            clip: true
            TextArea {
                objectName: "pastCallText"
                readOnly: true
                selectByMouse: true
                color: Theme.text
                font.pixelSize: 16
                wrapMode: TextEdit.Wrap
                textFormat: TextEdit.RichText
                text: previous.currentIndex >= 0 && previous.currentIndex < prep.history.length
                    ? prep.history[previous.currentIndex].html : ""
            }
        }
    }
}
