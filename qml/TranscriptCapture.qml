import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Superday

GlassCard {
    id: root
    required property bool saving
    signal restoreDefault()
    readonly property var history: backend.history
    readonly property var result: history.lastResult
    readonly property string source: backend.audioDevice
    readonly property string provider: backend.transcriptionProvider
    readonly property var tracker: backend.tracker
    readonly property bool open: backend.sessionOpen
    readonly property bool hasRole: !!backend.jobId && !tracker.view.current?.archived
                                    && (saving || !!tracker.view.current?.id)
    readonly property bool linked: hasRole && tracker.linkSession
    readonly property bool narrow: width < 680
    readonly property int mode: !saving ? 0 : includeMic.checked ? 2 : 1
    readonly property var durations: [90, 30, 7, 1, 0]
    readonly property string problem: !saving ? ""
        : !backend.transcriptionConfigured ? "Set up transcription under Audio source or turn off Save transcript."
        : !backend.audioDevices.includes(backend.audioDevice) ? "Choose an available audio source."
        : backend.examplePlayback !== "stopped" ? "Finish example playback before saving an interview."
        : mode === 2 && !backend.whisperModel ? "Choose a local Whisper model to include your microphone."
        : mode === 2 && mic.currentIndex < 0 ? "Choose a microphone or turn off Include my mic."
        : ""
    readonly property bool ready: !saving || (!problem && (!history.requiresConfirmation || permission.checked))
    readonly property var destinations: {
        const items = []
        if (hasRole) {
            items.push({ id: 0, label: "New interview · " + backend.jobTitle })
            for (const m of tracker.view.meetings || []) {
                if (m.status !== "Scheduled" && m.id !== tracker.nextMeeting) continue
                const stamp = new Date((m.scheduled || m.started || m.ended) * 1000)
                items.push({ id: m.id, label: m.round + " · " + Qt.formatDateTime(stamp, "MMM d, h:mm AP") + " · " + backend.jobTitle })
            }
        }
        if (!saving || !hasRole || backend.jobTitle !== "Unassigned calls")
            items.push({ id: -1, label: saving ? "New interview · Unassigned calls" : "Unlinked notes" })
        return items
    }
    property string startError: ""
    Layout.fillWidth: true

    function start() {
        if (!ready || open) return
        startError = ""
        if (saving)
            backend.startWithTranscript(mode, mic.currentText, durations[duration.currentIndex], permission.checked)
        else
            backend.startSession(true)
        if (!backend.sessionOpen) startError = backend.status
    }
    function resetPermission() {
        permission.checked = false
        startError = ""
    }
    onSavingChanged: {
        if (!saving) includeMic.checked = false
        resetPermission()
    }
    onSourceChanged: if (!open) resetPermission()
    onProviderChanged: if (!open) resetPermission()
    onOpenChanged: {
        if (!open) {
            includeMic.checked = false
            resetPermission()
            restoreDefault()
        }
    }
    Connections {
        target: backend
        function onDataChanged() { if (!root.open) root.resetPermission() }
    }

    component Note: Label {
        Layout.fillWidth: true
        textFormat: Text.PlainText
        font.pixelSize: 13
        wrapMode: Text.Wrap
        color: Theme.muted
    }
    component Choice: CheckBox {
        font.pixelSize: 13
        contentItem: Text {
            text: parent.text
            leftPadding: parent.indicator.width + parent.spacing
            verticalAlignment: Text.AlignVCenter
            wrapMode: Text.Wrap
            font: parent.font
            color: Theme.text
        }
    }
    TranscriptDialog { id: transcript }
    RowLayout {
        visible: !root.open && !!root.result.session
        Layout.fillWidth: true
        Note {
            readonly property bool complete: !!root.result.speech && root.result.state === "Saved"
            text: !root.result.speech ? "No speech was saved for the last call. Check the audio source."
                : (complete ? "Transcript saved" : "Partial transcript saved") + " · Interview #" + root.result.meeting
            color: complete ? Theme.good : Theme.warn
            font.weight: Font.DemiBold
        }
        ActionButton {
            objectName: "openLastTranscript"
            symbol: "notes"
            text: root.result.speech ? "Open transcript" : "Review gaps"
            onClicked: transcript.show(root.result.session)
        }
    }
    ColumnLayout {
        visible: !root.open
        Layout.fillWidth: true
        spacing: 8
        GridLayout {
            Layout.fillWidth: true
            columns: root.narrow ? 1 : 2
            columnSpacing: 16
            rowSpacing: 6
            RowLayout {
                Layout.fillWidth: true
                Glyph { name: "folder"; ink: Theme.accent }
                SettingsPicker {
                    id: destination
                    objectName: "interviewDestination"
                    Accessible.name: "Interview destination"
                    model: root.destinations.map(d => d.label)
                    currentIndex: Math.max(0, root.destinations.findIndex(d => d.id === (root.linked ? root.tracker.nextMeeting : -1)))
                    onActivated: index => {
                        const id = root.destinations[index].id
                        if (id < 0) root.tracker.linkSession = false
                        else root.tracker.prepareSession(id)
                        root.resetPermission()
                    }
                }
            }
            RowLayout {
                visible: root.saving
                Layout.fillWidth: root.narrow
                Choice {
                    id: includeMic
                    objectName: "includeInterviewMic"
                    text: "Include my mic"
                    onCheckedChanged: {
                        root.resetPermission()
                        if (checked) root.history.refreshDevices()
                    }
                }
                Glyph {
                    objectName: "transcriptSaveIcon"
                    name: "save"
                    ink: root.problem ? Theme.warn : Theme.good
                    Accessible.role: Accessible.Graphic
                    Accessible.name: root.problem || "Will save transcript on this device"
                    HoverHandler { id: saveHover }
                    ToolTip.visible: saveHover.hovered
                    ToolTip.text: Accessible.name
                }
                SettingsPicker {
                    id: duration
                    objectName: "transcriptRetention"
                    Accessible.name: "Transcript retention"
                    Layout.preferredWidth: 148
                    Layout.fillWidth: root.narrow
                    model: ["Keep 90 days", "Keep 30 days", "Keep 7 days", "Keep 1 day", "Until deleted"]
                    onActivated: root.resetPermission()
                }
            }
        }
        RowLayout {
            visible: root.mode === 2
            Layout.fillWidth: true
            SettingsPicker {
                id: mic
                objectName: "interviewMic"
                Accessible.name: "Transcript microphone"
                model: root.history.microphones
                displayText: currentIndex < 0 ? "No microphone detected" : currentText
                onCurrentTextChanged: root.resetPermission()
            }
            ActionButton { symbol: "refresh"; hint: "Refresh inputs"; onClicked: root.history.refreshDevices() }
        }
        Note {
            visible: root.mode === 2
            text: "Mute your microphone in Superday separately from Zoom. Keep Superday open after Stop while it transcribes your side locally."
            color: Theme.warn
        }
        Note {
            visible: !!text
            text: !root.saving ? "Transcript off for this session. " + (root.linked && root.tracker.view.current?.id
                        ? "Only your written notes will be saved." : "Unlinked notes are stored without encryption.")
                : root.problem || (root.provider === "openai" ? "Call audio goes to the OpenAI API." : "")
            color: Theme.warn
        }
        Choice {
            id: permission
            objectName: "savePermission"
            visible: root.saving && root.history.requiresConfirmation && !root.problem
            Layout.fillWidth: true
            text: "I have permission to save " + (root.source === "Zoom only" ? "the Zoom transcript" : "a transcript of this audio output")
                  + (root.mode === 2 ? " and my microphone" : "") + " for this call."
        }
        Note { visible: !!text; text: root.startError; color: Theme.danger }
    }
    RowLayout {
        visible: root.open
        Layout.fillWidth: true
        StateBadge {
            text: root.history.active ? root.history.status : "Transcript off"
            symbol: root.history.active && !root.history.paused ? "save" : ""
            tone: root.history.active && !root.history.paused && !root.history.warning
                  && !text.startsWith("Waiting") && backend.sessionState !== "error" ? Theme.good : Theme.warn
        }
        Item { Layout.fillWidth: true }
        AppButton {
            visible: root.history.both
            enabled: !root.history.paused
            text: root.history.muted ? "Unmute mic" : "Mute mic"
            onClicked: root.history.toggleMute()
        }
        AppButton {
            visible: root.history.active
            enabled: !backend.paused
            text: root.history.paused ? "Resume saving" : "Pause saving"
            onClicked: root.history.toggleSaving()
        }
    }
    Note { visible: !root.history.active && root.history.finishing; text: root.history.status; color: Theme.accent }
    Note { visible: !!text; text: root.history.warning; color: Theme.warn }
}
