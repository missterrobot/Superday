import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Superday

ColumnLayout {
    id: root
    readonly property var history: backend.history
    readonly property bool linked: !!backend.tracker.view.current?.id && !backend.tracker.view.current?.archived && backend.tracker.linkSession
    readonly property bool eligible: linked && backend.audioDevice==="Zoom only"
    readonly property int mode: eligible ? choice.currentIndex : 0
    readonly property bool ready: !mode || (permission.checked && (mode!==2 || mic.currentIndex>=0))
    readonly property var durations: [90,30,7,1,0]
    property bool previousLive: false
    Layout.fillWidth: true
    spacing: 10

    function start() {
        if (!mode) backend.startSession(true)
        else backend.startWithTranscript(mode,mic.currentText,durations[duration.currentIndex],permission.checked)
    }
    function reset() {
        choice.currentIndex=0
        permission.checked=false
    }
    onEligibleChanged: if (!eligible && !backend.sessionOpen) reset()
    Connections {
        target: backend
        function onSessionChanged() {
            if (root.previousLive && !backend.sessionOpen) root.reset()
            root.previousLive=backend.sessionOpen
        }
        function onDataChanged() { permission.checked=false }
        function onSettingsChanged() { if(!backend.sessionOpen) permission.checked=false }
    }

    component Note: Label {
        textFormat: Text.PlainText
        font.pixelSize: 12
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        color: Theme.muted
    }
    ColumnLayout {
        visible: !backend.sessionOpen
        Layout.fillWidth: true
        spacing: 9
        ColumnLayout {
            Layout.fillWidth: true
            SettingsPicker {
                id: choice
                objectName: "saveInterviewSpeech"
                visible: root.eligible
                enabled: root.eligible
                model: ["Notes only","Zoom transcript","Zoom + my microphone"]
                Accessible.name: "Save for this interview"
                implicitHeight: 34
                font.pixelSize: 13
                onCurrentIndexChanged: {
                    permission.checked=false
                    if(currentIndex===2)root.history.refreshDevices()
                }
            }
            SettingsPicker {
                id: duration
                visible: !!root.mode
                model: ["90 days","30 days","7 days","1 day","Until deleted"]
                Accessible.name: "Transcript retention"
                implicitHeight: 34
                font.pixelSize: 13
            }
        }
        Note {
            visible: !root.eligible
            text: !root.linked ? "Notes stay on this device unencrypted. Link an interview to save speech."
                               : "Select Zoom only to save speech from the call."
        }
        Note {
            visible: root.linked && !backend.tracker.view.unlocked
            text: "Unlock storage or unlink the interview to start."
        }
        RowLayout {
            visible: root.mode===2
            Layout.fillWidth: true
            SettingsPicker {
                id: mic
                objectName: "interviewMic"
                Layout.fillWidth: true
                implicitHeight: 34
                font.pixelSize: 13
                model: root.history.microphones
                displayText: currentIndex<0?"No microphone detected":currentText
                onCurrentTextChanged: permission.checked=false
            }
            ActionButton { symbol: "refresh"; hint: "Refresh inputs"; onClicked: root.history.refreshDevices() }
        }
        Note {
            visible: root.mode===2
            text: "Zoom mute leaves this mic on. Use Mute mic here. Your side is transcribed locally after Stop."
            color: Theme.warn
        }
        Note {
            visible: !!root.mode
            text: "Speech · " + (backend.transcriptionProvider === "openai" ? "OpenAI API" : "Local Whisper")
                + "    Answers · " + backend.preference("ai.refinement","off")
                + "\nEncrypted text stays on this device. Audio stays in memory during processing. Sharing a debrief requires approval."
        }
        CheckBox {
            id: permission
            objectName: "savePermission"
            visible: !!root.mode
            Layout.fillWidth: true
            contentItem: Text {
                text: permission.text
                leftPadding: permission.indicator.width + permission.spacing
                verticalAlignment: Text.AlignVCenter
                wrapMode: Text.Wrap
                font: permission.font
                color: Theme.text
            }
            text: root.mode===2 ? "I have permission to save both sides of this interview." : "I have permission to save Zoom speech from this interview."
            font.pixelSize: 13
        }
    }
    ColumnLayout {
        visible: root.history.active
        Layout.fillWidth: true
        Note { text: root.history.status; color: Theme.accent; font.pixelSize: 13 }
        AppButton { visible: root.history.both; enabled: !root.history.paused; text: root.history.muted ? "Unmute mic" : "Mute mic"; onClicked: root.history.toggleMute() }
        AppButton { enabled: !backend.paused; text: root.history.paused ? "Resume saving" : "Pause saving"; onClicked: root.history.toggleSaving() }
    }
    Note { visible: !root.history.active && root.history.finishing; text: root.history.status; color: Theme.accent }
    Note { visible: !!text; text: root.history.warning; color: Theme.warn }
}
