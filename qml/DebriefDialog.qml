import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Superday

Dialog {
    id: panel
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(820, parent.width - 48)
    height: Math.min(generated || previewing ? 790 : 600, parent.height - 48)
    modal: true
    padding: 24
    closePolicy: dirty || service.busy ? Popup.NoAutoClose : Popup.CloseOnEscape
    background: Rectangle { color: Theme.panel; radius: Theme.radius; border.color: Theme.line }

    readonly property var service: backend.debrief
    readonly property var record: service.view
    readonly property bool previewing: !!service.preview
    property var edits: ({})
    readonly property bool dirty: takeaway.text.trim() !== (record.takeaway || "") || Object.keys(edits).length > 0
    readonly property bool generated: !!record.revision
    property string heading: ""
    property bool confirmClose: false
    property var note: ({})
    signal showSource(double session, double segment)
    function show(m) {
        if (!service.open(m.id)) return
        heading = m.round
        takeaway.text = record.takeaway || ""
        confirmClose = false
        open()
        scroll.contentY = 0
    }
    function line(id) { return (record.sources || [])[id-1] || ({}) }
    function items(kind) { return (record.items || []).filter(row => row.kind === kind) }
    function decide(decision, key, owner, text, when) {
        const changes = Object.assign({}, edits)
        if (service.review(decision, { key: key, revision: record.revision, owner: owner, text: text, when: when })) {
            delete changes[key]
            edits = changes
        }
    }
    function cite(id) {
        let source = line(id)
        if (source.segment) showSource(source.session, source.segment)
        else { note = source; noteDialog.open() }
    }
    onClosed: {
        service.close()
        takeaway.text = ""
        edits = ({})
        note = ({})
        noteDialog.close()
    }
    Connections {
        target: panel.service
        function onChanged() {
            if (panel.visible && !panel.service.meeting) panel.close()
            if (panel.record.stale || !panel.record.revision) panel.edits = ({})
        }
    }
    component Copy: Label {
        Layout.fillWidth: true
        Layout.minimumWidth: 0
        font.pixelSize: 13
        color: Theme.muted
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
    }
    component Heading: Copy {
        font.pixelSize: 15
        font.weight: Font.DemiBold
        color: Theme.text
    }
    component Action: AppButton { font.pixelSize: 12; implicitHeight: 32 }
    component Link: Action {
        required property int sourceId
        property var source: panel.line(sourceId)
        text: (source.label || "") + "   ›"
        quiet: true
        leftPadding: 0
        textColor: source.source === "You" ? Theme.live : Theme.accent
        implicitHeight: 24
        onClicked: panel.cite(sourceId)
    }
    component Rule: Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.line }
    component Field: TextArea {
        Layout.fillWidth: true
        Layout.minimumWidth: 0
        wrapMode: TextEdit.Wrap
        textFormat: TextEdit.PlainText
        selectByMouse: true
        font.pixelSize: 14
        color: Theme.text
        placeholderTextColor: Theme.muted
        padding: 12
        background: Rectangle { color: Theme.surface; radius: 8; border.color: parent.activeFocus ? Theme.accent : Theme.line }
    }
    contentItem: ColumnLayout {
        spacing: 14
        RowLayout {
            Layout.fillWidth: true
            ColumnLayout {
                spacing: 5
                Heading { text: panel.previewing ? "Review before sharing" : "Interview debrief"; font.pixelSize: 21 }
                Copy { text: [panel.heading, panel.record.model].filter(Boolean).join("    ·    ") }
            }
            Action {
                text: panel.confirmClose ? "Discard changes" : "Close debrief"
                textColor: panel.confirmClose ? Theme.danger : Theme.text
                onClicked: {
                    if (!panel.confirmClose && (panel.dirty || panel.service.busy)) panel.confirmClose = true
                    else panel.close()
                }
            }
            Action { visible: panel.confirmClose; text: "Stay"; onClicked: panel.confirmClose = false }
        }
        Copy {
            visible: panel.confirmClose
            text: "Closing cancels a running review and discards unsaved edits."
            color: Theme.warn
        }
        Rule {}
        ColumnLayout {
            visible: panel.previewing
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 12
            Copy {
                text: "Only this call’s text below will be shared with ChatGPT, in sections, along with review instructions. It can include your microphone transcript, notes and personal information. Approval applies once. Canceling cannot recall text already sent."
                color: Theme.warn
            }
            ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                Field { text: panel.service.preview; readOnly: true }
            }
            RowLayout {
                Action { text: "Back"; onClicked: panel.service.cancel() }
                Action { text: "Send this call to ChatGPT"; prominent: true; onClicked: panel.service.approveCloud() }
            }
        }
        Flickable {
            id: scroll
            visible: !panel.previewing
            Layout.fillHeight: true
            Layout.fillWidth: true
            contentWidth: width
            contentHeight: body.implicitHeight + 8
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}
            ColumnLayout {
                id: body
                width: scroll.width - 18
                spacing: 17
                Copy {
                    text: !panel.record.count ? "No saved speech or notes. Add notes in Edit details or write a takeaway below."
                        : panel.record.stale ? "The sources changed. Recreate this debrief to see current evidence."
                        : panel.record.complete ? "Both sides saved. Check each highlight against the original words."
                        : "Insufficient coverage for answer feedback. This review uses only the available speech and notes."
                    color: panel.record.stale || !panel.record.complete ? Theme.warn : Theme.good
                }
                Flow {
                    visible: !!panel.record.count && !panel.service.busy
                    Layout.fillWidth: true
                    spacing: 10
                    Action {
                        text: panel.generated ? "Regenerate locally" : "Create local debrief"
                        prominent: true
                        onClicked: panel.service.local()
                    }
                    Action { text: "Preview for ChatGPT"; onClicked: panel.service.previewCloud() }
                }
                Copy {
                    visible: !panel.generated && !!panel.record.count
                    text: "Local review uses Ollama on this computer. ChatGPT needs separate approval each time."
                }
                ColumnLayout {
                    visible: !!panel.record.unclear
                    Layout.fillWidth: true
                    spacing: 5
                    Copy { color: Theme.warn; text: "Unclear or revised details. Check the later wording before relying on earlier figures or promises." }
                    Link { sourceId: panel.record.unclear || 0 }
                }
                ColumnLayout {
                    visible: panel.generated
                    Layout.fillWidth: true
                    spacing: 13
                    Heading { text: "In brief   ·   Selected excerpts" }
                    Copy { visible: !panel.items("brief").length; text: "No reliable highlights selected." }
                    Repeater {
                        model: panel.items("brief")
                        ColumnLayout {
                            required property var modelData
                            Layout.fillWidth: true
                            spacing: 4
                            Copy { visible: !!text; text: parent.modelData.text || ""; color: Theme.text; font.weight: Font.DemiBold; font.pixelSize: 14 }
                            Copy { text: panel.line(parent.modelData.id).text || ""; color: parent.modelData.text ? Theme.muted : Theme.text; font.pixelSize: 14 }
                            Link { sourceId: parent.modelData.id }
                        }
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 10
                    visible: panel.generated && (panel.record.items || []).some(row => row.kind !== "brief")
                    Rule {}
                    Copy { text: "COACHING   ·   SUGGESTIONS FOR PRACTICE"; font.pixelSize: 11; color: Theme.live }
                    Repeater {
                        model: ["strength", "improve", "practice"]
                        ColumnLayout {
                            required property string modelData
                            readonly property var entry: panel.items(modelData)[0] || ({})
                            visible: !!entry.text
                            Layout.fillWidth: true
                            spacing: 5
                            Heading { text: ({"strength":"What went well","improve":"What to tighten","practice":"Before the next round"})[parent.modelData] }
                            Copy { text: parent.entry.text || ""; font.pixelSize: 14; color: Theme.text }
                            Link { sourceId: parent.entry.id || 0 }
                        }
                    }
                }
                ColumnLayout {
                    visible: panel.generated
                    Layout.fillWidth: true
                    spacing: 12
                    Rule {}
                    Heading { text: "Suggested next steps" }
                    Copy {
                        text: (panel.record.tasks || []).length ? "Check the request and owner. Reminders are optional and use local time. Accepting saves a task in Follow-ups."
                            : "No pending suggestions. Accepted tasks stay in Follow-ups."
                    }
                    Repeater {
                        model: panel.record.tasks || []
                        ColumnLayout {
                            id: suggestion
                            required property var modelData
                            Layout.fillWidth: true
                            spacing: 9
                            enabled: !panel.service.busy
                            function remember() {
                                const next = Object.assign({}, panel.edits)
                                next[modelData.key] = { text: action.text, index: owner.currentIndex, when: reminder.text }
                                panel.edits = next
                            }
                            Component.onCompleted: {
                                const saved = panel.edits[modelData.key]
                                if (saved) { action.text = saved.text; owner.currentIndex = saved.index; reminder.text = saved.when }
                            }
                            Field {
                                id: action
                                text: suggestion.modelData.text
                                onTextChanged: if (activeFocus) suggestion.remember()
                            }
                            Link { sourceId: suggestion.modelData.id }
                            Flow {
                                Layout.fillWidth: true
                                spacing: 9
                                ComboBox { id: owner; onActivated: suggestion.remember(); model: ["You","Firm"]; currentIndex: suggestion.modelData.owner === "Firm" ? 1 : 0; implicitHeight: 32; width: 96 }
                                TextField { id: reminder; onTextEdited: suggestion.remember(); width: 246; implicitHeight: 32; placeholderText: "Reminder · YYYY-MM-DD HH:mm"; font.pixelSize: 13 }
                                Action {
                                    text: "Accept task"
                                    prominent: true
                                    enabled: !!action.text.trim()
                                    onClicked: panel.decide("accept", suggestion.modelData.key, owner.currentText, action.text, reminder.text)
                                }
                                Action {
                                    text: "Dismiss"
                                    onClicked: panel.decide("dismiss", suggestion.modelData.key, owner.currentText, action.text, reminder.text)
                                }
                            }
                        }
                    }
                }
                Rule {}
                Heading { text: "Your takeaway" }
                Field {
                    id: takeaway
                    Layout.minimumHeight: 86
                    placeholderText: "Write what you want to remember for the next round."
                }
                RowLayout {
                    Layout.fillWidth: true
                    Action {
                        text: "Save takeaway"
                        enabled: panel.dirty && !panel.service.busy
                        onClicked: { if (panel.service.review("takeaway",{text:takeaway.text})) panel.confirmClose = false }
                    }
                    Action {
                        text: "Use highlights"
                        visible: panel.items("brief").length > 0 && !takeaway.text.trim()
                        onClicked: takeaway.text = panel.items("brief").map(x => panel.line(x.id).text).join("\n")
                    }
                }
                Copy { text: "Saved takeaways and accepted tasks survive regeneration and transcript deletion. Generated highlights and coaching expire with the transcript." }
            }
        }
        RowLayout {
            visible: !!panel.service.status
            Layout.fillWidth: true
            Copy { text: panel.service.status; color: Theme.accent }
            Action { visible: panel.service.busy; text: "Cancel review"; onClicked: panel.service.cancel() }
        }
    }
    Dialog {
        id: noteDialog
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(520,parent.width-70)
        modal: true
        title: panel.note.label || "Source"
        standardButtons: Dialog.Close
        contentItem: Copy { text: panel.note.text || ""; color: Theme.text; font.pixelSize: 14 }
        background: Rectangle { color: Theme.panelAlt; radius: 10; border.color: Theme.line }
    }
}
