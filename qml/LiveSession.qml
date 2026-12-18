import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Flickable {
    id: page
    signal openSettings(int index)
    readonly property bool open: backend.sessionOpen
    readonly property bool playing: backend.examplePlayback === "playing"
    readonly property bool failed: backend.sessionState === "error" && open
    readonly property bool active: open || playing
    readonly property bool meterVisible: visible && !!Window.window && Window.window.visible
        && Window.window.visibility !== Window.Minimized
    // Give the controls a chance to paint before enumerating audio devices.
    // Leaving the tab cancels a pending preview and stops an active one immediately.
    Timer {
        interval: 32
        running: page.meterVisible
        onTriggered: if (page.meterVisible) backend.setMeterVisible(true)
    }
    onMeterVisibleChanged: if (!meterVisible) backend.setMeterVisible(false)
    Component.onDestruction: if (meterVisible) backend.setMeterVisible(false)
    readonly property bool hasJob: !!backend.tracker.view.current?.id && !backend.tracker.view.current?.archived
    readonly property bool cloud: backend.transcriptionProvider === "openai"
    readonly property bool configured: backend.transcriptionConfigured
    readonly property string answer: backend.liveAnswer || backend.refinedAnswer || backend.preparedAnswer
    readonly property string state: failed ? "Audio error" : backend.interrupted ? "Paused after sleep" : backend.paused && open ? "Paused"
        : active && !cloud && backend.whisperLoading ? "Loading Whisper"
        : playing ? "Playing example" : backend.waitingForZoom && open ? "Waiting for Zoom"
        : !open ? "" : !configured ? "Notes only" : backend.speechDetected ? "Speech detected"
        : backend.sessionState === "connecting" ? "Connecting" : backend.transcribing ? "Transcribing" : "Listening"
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    contentWidth: width
    contentHeight: body.implicitHeight + 40
    ScrollBar.vertical: ScrollBar {}
    component Copy: Label {
        textFormat: Text.PlainText
        color: Theme.muted
        font.pixelSize: 13
        wrapMode: Text.Wrap
        Layout.fillWidth: true
    }
    component Divider: GlassEdge {
        implicitHeight: 1
        Layout.fillWidth: true
        Layout.topMargin: 5
        Layout.bottomMargin: 5
        color: Theme.line
    }
    ColumnLayout {
        id: body
        width: Math.min(1120, page.width - 2 * Theme.pagePad)
        x: (page.width - width) / 2
        y: 20
        spacing: 16
        RowLayout {
            Layout.fillWidth: true
            spacing: 9
            Label { text: "Live session"; font.pixelSize: 23; font.weight: Font.DemiBold; color: Theme.text }
            StateBadge {
                text: page.state
                tone: page.failed ? Theme.danger : backend.paused || backend.waitingForZoom || (!page.configured && !page.playing) ? Theme.warn : Theme.good
            }
            Item { Layout.fillWidth: true }
            ActionButton {
                visible: page.open && !backend.interrupted
                symbol: "notes"
                text: "Notes"
                onClicked: backend.showNotes()
            }
            ActionButton {
                visible: page.open
                symbol: backend.paused ? "play" : "pause"
                text: backend.paused ? "Resume" : "Pause"
                onClicked: backend.togglePause()
            }
            ActionButton {
                objectName: "sessionAction"
                text: page.open ? "Stop session" : "Start session"
                symbol: page.open ? "stop" : "play"
                prominent: !page.open
                textColor: Theme.danger
                enabled: page.open || (backend.canStartSession && recording.ready)
                onClicked: page.open ? backend.stopSession() : recording.start()
            }
        }
        GridLayout {
            Layout.fillWidth: true
            columns: 2
            columnSpacing: 16
            rowSpacing: 14
            ColumnLayout {
                Layout.minimumWidth: 330
                Layout.preferredWidth: Math.max(330, Math.round((body.width - 16) * 0.38))
                Layout.alignment: Qt.AlignTop
                spacing: 14
                GlassCard {
                    Layout.fillWidth: true
                    RowLayout {
                        Layout.fillWidth: true
                        PanelTitle { text: "Audio source"; symbol: "audio" }
                        ActionButton {
                            objectName: "refreshAudio"
                            hint: "Refresh audio devices"
                            symbol: "refresh"
                            implicitHeight: 28
                            quiet: true
                            onClicked: backend.refreshAudioDevices()
                        }
                    }
                    SettingsPicker {
                        id: outputPick
                        objectName: "audioSource"
                        Accessible.name: "Audio output"
                        enabled: !page.open
                        model: backend.audioDevices
                        currentIndex: backend.audioDevices.indexOf(backend.audioDevice)
                        displayText: currentIndex < 0 ? "Choose audio output" : currentText
                        onActivated: backend.selectAudioDevice(currentText)
                    }
                    Copy {
                        visible: page.failed || !backend.audioDevices.length || !backend.canStartSession
                        text: !backend.canStartSession ? "Session database unavailable." : !backend.audioDevices.length
                              ? "No audio devices found. Connect a device and refresh." : "Check the audio source and transcription settings."
                        color: Theme.danger
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 3
                        Repeater {
                            model: 36
                            Rectangle {
                                required property int index
                                Layout.fillWidth: true
                                implicitHeight: 8
                                radius: 2
                                objectName: "meterBar-" + index
                                color: index < Math.round(36 * Math.min(1, backend.audioLevel * 8))
                                       ? (index > 32 ? Theme.warn : Theme.good) : Theme.line
                                Behavior on color { ColorAnimation { duration: 45 } }
                            }
                        }
                    }
                    Copy {
                        visible: !!text && !page.open && !page.playing
                        text: backend.meterStatus
                        color: text === "Waiting for Zoom" ? Theme.muted : Theme.warn
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        StateBadge {
                            text: page.failed ? "Check setup" : !page.configured ? "No transcription" : page.cloud ? "OpenAI API" : "Local Whisper"
                            tone: page.failed ? Theme.danger : !page.configured ? Theme.warn : Theme.good
                            symbol: !page.configured || page.failed ? "alert" : "check"
                        }
                        Item { Layout.fillWidth: true }
                        ActionButton {
                            text: !page.configured ? "Set up" : "Settings"
                            symbol: "sliders"
                            quiet: true
                            font.pixelSize: 13
                            implicitHeight: 30
                            onClicked: page.openSettings(page.cloud ? 5 : 3)
                        }
                    }
                    Copy {
                        visible: !page.configured || page.cloud
                        text: page.configured ? "Audio goes to the OpenAI API. Usage is billed separately." : "You can still take notes."
                    }
                    Divider { visible: !backend.history.active }
                    ActionButton {
                        objectName: "exampleAction"
                        visible: !backend.history.active
                        Layout.fillWidth: true
                        symbol: !backend.exampleRecording ? "download" : page.playing ? "pause" : "play"
                        text: !backend.exampleRecording ? "Get example audio" : page.playing ? "Pause example" : "Play example"
                        onClicked: backend.exampleRecording ? backend.toggleExampleWav() : page.openSettings(4)
                    }
                }
                GlassCard {
                    Layout.fillWidth: true
                    visible: !page.open || backend.history.active || backend.history.finishing || !!backend.history.warning
                    RowLayout {
                        Layout.fillWidth: true
                        PanelTitle { text: "Interview history"; symbol: "shield"; tone: Theme.live }
                        StateBadge { visible: !page.open && !recording.eligible; text: "Notes only" }
                        ActionButton {
                            visible: !!backend.tracker.nextMeeting && !page.open
                            symbol: "plus"
                            hint: "Use a new interview"
                            font.pixelSize: 12
                            implicitHeight: 30
                            onClicked: backend.tracker.prepareSession(0)
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        visible: page.hasJob && !page.open
                        CheckBox {
                            id: linkBox
                            Accessible.name: linkCaption.text
                            checked: backend.tracker.linkSession
                            onToggled: backend.tracker.linkSession = checked
                        }
                        Copy {
                            id: linkCaption
                            text: "Link to " + backend.jobTitle + (backend.tracker.nextMeeting ? " · Interview #" + backend.tracker.nextMeeting : " · New interview")
                            color: Theme.text
                            TapHandler { onTapped: backend.tracker.linkSession = !backend.tracker.linkSession }
                        }
                    }
                    TranscriptCapture { id: recording }
                }
            }
            ColumnLayout {
                Layout.alignment: Qt.AlignTop
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Layout.preferredWidth: 610
                spacing: 14
                GlassCard {
                    Layout.fillWidth: true
                    RowLayout {
                        Layout.fillWidth: true
                        PanelTitle { text: "Live transcript"; symbol: "wave"; tone: Theme.live }
                    }
                    KaraokeLine {
                        visible: !!backend.transcriptWords.length
                        Layout.fillWidth: true
                        Layout.topMargin: 6
                    }
                    Item {
                        visible: !backend.transcriptWords.length
                        Layout.fillWidth: true
                        implicitHeight: 98
                        Column {
                            anchors.centerIn: parent
                            spacing: 10
                            Row {
                                spacing: 4
                                anchors.horizontalCenter: parent.horizontalCenter
                                Repeater {
                                    model: [5, 10, 16, 10, 28, 40, 22, 14, 24, 12, 18, 10, 5]
                                    Rectangle {
                                        required property int modelData
                                        width: 4
                                        height: modelData
                                        anchors.verticalCenter: parent.verticalCenter
                                        radius: 2
                                        color: page.active ? Theme.live : "#625951"
                                    }
                                }
                            }
                            Label {
                                text: page.failed ? "Check audio source" : page.active ? page.configured ? "Waiting for speech" : "Transcription off"
                                    : backend.exampleRecording ? "Start a session or play an example" : "Waiting for a session"
                                font.pixelSize: 13
                                color: Theme.muted
                            }
                        }
                    }
                }
                GlassCard {
                    Layout.fillWidth: true
                    RowLayout {
                        Layout.fillWidth: true
                        PanelTitle { text: "Current answer"; symbol: "chat" }
                        StateBadge {
                            text: backend.refining ? "Writing" : !page.answer ? "" : backend.answerSource === "generated" ? "AI"
                                : backend.answerSource === "edited" ? "Adapted" : backend.answerSource === "talk_track" ? "Talk Track"
                                : backend.answerSource === "prepared" ? "Question bank" : ""
                            tone: Theme.accent
                        }
                    }
                    Copy {
                        visible: !!text
                        text: backend.liveAnswerError
                        color: Theme.danger
                    }
                    Copy {
                        visible: !!text
                        text: backend.verificationWarning
                        color: Theme.warn
                    }
                    Copy {
                        visible: !!text
                        text: backend.interpretedQuestion || backend.liveQuestion || backend.confirmedQuestion
                        color: Theme.live
                        font.weight: Font.DemiBold
                        font.pixelSize: 15
                    }
                    Copy {
                        text: page.answer || "Waiting for a question"
                        font.pixelSize: page.answer ? 16 : 14
                        lineHeight: 1.24
                        Layout.topMargin: 6
                        Layout.bottomMargin: page.answer ? 0 : 16
                        color: page.answer ? Theme.text : Theme.muted
                    }
                    Divider {}
                    RowLayout {
                        Layout.fillWidth: true
                        Glyph { name: "person"; implicitWidth: 15 }
                        Copy { text: backend.profileName || "Guest"; maximumLineCount: 1; elide: Text.ElideRight }
                        Glyph { name: "books"; implicitWidth: 15 }
                        Label {
                            text: backend.searchableQuestionCount + " saved questions"
                            color: Theme.muted
                            font.pixelSize: 12
                        }
                    }
                }
            }
        }
    }
}
