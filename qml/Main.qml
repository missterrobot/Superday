import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Qt5Compat.GraphicalEffects
import Qt.labs.platform as Native
import InterviewCopilot

ApplicationWindow {
    id: window
    width: 1180
    height: 760
    visible: true
    title: "Interview Copilot"
    color: Theme.bg

    background: Rectangle {
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#161b26" }
            GradientStop { position: 1.0; color: "#0d1016" }
        }
    }

    HoverHandler { id: cursorGlow }

    RadialGradient {
        parent: window.contentItem
        z: 80
        width: 260
        height: 260
        x: cursorGlow.point.position.x - width / 2
        y: cursorGlow.point.position.y - height / 2
        visible: cursorGlow.hovered
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#18ffffff" }
            GradientStop { position: 1.0; color: "#00ffffff" }
        }
    }

    palette.button: Theme.panelAlt
    palette.buttonText: Theme.text
    palette.highlightedText: "#121418"
    palette.brightText: Theme.text
    palette.text: Theme.text
    palette.window: Theme.bg
    palette.windowText: Theme.text
    palette.base: Theme.panel
    palette.highlight: Theme.accent
    palette.mid: Theme.line
    palette.dark: Theme.line
    palette.light: Theme.line
    palette.placeholderText: Theme.muted

    readonly property var pages: ["dashboard","profile","jobs","preparation","talk","library","practice","live","settings","diagnostics"]

    function ask(title, message, acceptLabel, action) {
        confirmTitle.text = title
        confirmBody.text = message
        confirmAccept.text = acceptLabel
        confirmAction = action
        confirmDialog.open()
    }

    property var confirmAction: function() {}

    Connections {
        target: backend
        function onPageChanged() {
            if (backend.page === "settings")
                backend.detectOllama()
        }
        function onSettingsChanged() {
            const prep = prepProvider.find(backend.preference("ai.preparation", "openai"))
            const refine = refineProvider.find(backend.preference("ai.refinement", "off"))
            const transcription = transcriptionProvider.find(backend.preference("ai.transcription", "whisper"))
            const embeddings = embeddingProvider.find(backend.preference("ai.embeddings", "lexical"))
            if (prep >= 0)
                prepProvider.currentIndex = prep
            if (refine >= 0)
                refineProvider.currentIndex = refine
            if (transcription >= 0)
                transcriptionProvider.currentIndex = transcription
            if (embeddings >= 0)
                embeddingProvider.currentIndex = embeddings
        }
    }

    header: Rectangle {
        height: 56
        color: Theme.panel
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 18
            anchors.rightMargin: 18
            Label { text: "Interview Copilot"; color: Theme.text; font.pixelSize: 18; font.bold: true }
            Label { text: backend.platform; color: Theme.muted }
            Item { Layout.fillWidth: true }
            Label { text: backend.sessionState; color: Theme.good }
        }
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0
        Rectangle {
            Layout.fillHeight: true
            Layout.preferredWidth: 236
            color: Qt.rgba(Theme.panel.r, Theme.panel.g, Theme.panel.b, 0.92)
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 12
                spacing: 6
                Repeater {
                    model: [
                        { key: "dashboard", label: "Dashboard", tone: Theme.accent },
                        { key: "profile", label: "Candidate Profile", tone: Theme.profile },
                        { key: "jobs", label: "Job Opportunities", tone: Theme.job },
                        { key: "preparation", label: "Interview Preparation", tone: Theme.refine },
                        { key: "talk", label: "Talk Track", tone: Theme.good },
                        { key: "library", label: "Question Library", tone: Theme.library },
                        { key: "practice", label: "Practice", tone: Theme.practice },
                        { key: "live", label: "Live Session", tone: Theme.live },
                        { key: "settings", label: "Settings", tone: Theme.muted },
                        { key: "diagnostics", label: "Diagnostics", tone: Theme.diagnostic }
                    ]
                    Button {
                        id: navButton
                        required property var modelData
                        Layout.fillWidth: true
                        flat: true
                        text: modelData.label
                        leftPadding: 22
                        onClicked: backend.page = modelData.key
                        contentItem: Text {
                            text: navButton.text
                            color: Theme.text
                            font.pixelSize: 13
                            horizontalAlignment: Text.AlignLeft
                            verticalAlignment: Text.AlignVCenter
                            leftPadding: 10
                            elide: Text.ElideRight
                        }
                        background: Rectangle {
                            radius: 14
                            color: backend.page === navButton.modelData.key
                                   ? Qt.rgba(navButton.modelData.tone.r, navButton.modelData.tone.g, navButton.modelData.tone.b, 0.22)
                                   : (navButton.hovered ? Qt.rgba(1, 1, 1, 0.05) : "transparent")
                            border.width: 1
                            border.color: backend.page === navButton.modelData.key || navButton.hovered
                                          ? Qt.rgba(navButton.modelData.tone.r, navButton.modelData.tone.g, navButton.modelData.tone.b, 0.85)
                                          : "transparent"
                            Rectangle {
                                width: 4
                                height: 16
                                radius: 2
                                anchors.left: parent.left
                                anchors.leftMargin: 8
                                anchors.verticalCenter: parent.verticalCenter
                                color: navButton.modelData.tone
                            }
                        }
                    }
                }
                Item { Layout.fillHeight: true }
                Label {
                    text: backend.status
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                    color: Theme.muted
                    font.pixelSize: 12
                }
            }
        }

        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: window.pages.indexOf(backend.page)

            ColumnLayout {
                Layout.margins: 24
                spacing: 12
                Label { text: "Dashboard"; color: Theme.text; font.pixelSize: 28; font.bold: true }
                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    color: Theme.muted
                    text: "Select a person, one resume, and one job. Preparation stays tied to that pair."
                }
                GridLayout {
                    columns: 2
                    columnSpacing: 18
                    rowSpacing: 8
                    Label { text: "Candidate"; color: Theme.muted }
                    Label { text: backend.profileName || "Not selected"; color: Theme.text }
                    Label { text: "Active resume"; color: Theme.muted }
                    Label { text: backend.resumeName || "Not selected"; color: Theme.text }
                    Label { text: "Job opportunity"; color: Theme.muted }
                    Label { text: backend.jobTitle || "Not selected"; color: Theme.text }
                    Label { text: "AI provider"; color: Theme.muted }
                    Label { text: backend.apiKeyState; color: Theme.text }
                    Label { text: "Preparation"; color: Theme.muted }
                    Label { text: backend.preparationNotice; color: Theme.text; wrapMode: Text.WordWrap }
                    Label { text: "Indexed questions"; color: Theme.muted }
                    Label { text: backend.questions.length; color: Theme.text }
                }
                RowLayout {
                    Button { text: "Candidate profile"; onClicked: backend.page = "profile" }
                    Button { text: "Job opportunities"; onClicked: backend.page = "jobs" }
                    Button {
                        text: "Generate preparation"
                        enabled: backend.canGenerate
                        onClicked: backend.page = "preparation"
                    }
                    Button { text: "Practice"; enabled: backend.canPractice; onClicked: backend.page = "practice" }
                    Button { text: "Live session"; enabled: backend.canStartSession; onClicked: backend.page = "live" }
                    Button { text: "Load Example Interview"; onClicked: backend.loadExampleInterview() }
                }
            }

            ColumnLayout {
                Layout.margins: 20
                spacing: 10
                RowLayout {
                    Label { text: "Candidate"; color: Theme.text; font.pixelSize: 22; font.bold: true }
                    Item { Layout.fillWidth: true }
                    Button { text: "New profile"; onClicked: createDialog.open() }
                    Button { text: "Rename"; enabled: backend.profileId > 0; onClicked: renameDialog.open() }
                    Button {
                        text: "Delete"
                        enabled: backend.profileId > 0
                        onClicked: window.ask("Delete profile", "Delete " + (backend.profileName || "this profile") + " and its resumes? Job opportunities stay in the library.", "Delete", function() { backend.deleteProfile() })
                    }
                }
                ComboBox {
                    Layout.preferredWidth: 420
                    model: backend.profiles
                    textRole: "name"
                    currentIndex: {
                        for (let i = 0; i < backend.profiles.length; ++i)
                            if (backend.profiles[i].id === backend.profileId)
                                return i
                        return -1
                    }
                    onActivated: function(index) { backend.profileId = backend.profiles[index].id }
                }
                Label {
                    visible: backend.profiles.length === 0
                    text: "Create a profile, then upload a resume. The name comes only from what you type."
                    color: Theme.muted
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }
                RowLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: 12
                    Rectangle {
                        Layout.preferredWidth: 320
                        Layout.fillHeight: true
                        color: Theme.panel
                        radius: Theme.radius
                        ColumnLayout {
                            anchors.fill: parent
                            anchors.margins: 12
                            Label { text: "Resume versions"; color: Theme.text; font.bold: true }
                            ListView {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                clip: true
                                model: backend.resumes
                                spacing: 6
                                delegate: Rectangle {
                                    required property var modelData
                                    width: ListView.view.width
                                    height: resumeColumn.implicitHeight + 16
                                    color: modelData.active ? Theme.panelAlt : "transparent"
                                    radius: 8
                                    border.color: Theme.line
                                    ColumnLayout {
                                        id: resumeColumn
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.margins: 8
                                        RadioButton {
                                            text: (modelData.versionLabel || modelData.filename) + (modelData.active ? " — Active" : "")
                                            checked: modelData.active
                                            onClicked: backend.setActiveResume(modelData.id)
                                        }
                                        Label {
                                            text: modelData.filename + " · " + modelData.parseStatus
                                            color: Theme.muted
                                            font.pixelSize: 12
                                            wrapMode: Text.WordWrap
                                            Layout.fillWidth: true
                                        }
                                    }
                                }
                            }
                            RowLayout {
                                Button { text: "Upload"; enabled: backend.profileId > 0; onClicked: resumeDialog.open() }
                                Button { text: "Open"; enabled: backend.resumeId > 0; onClicked: backend.openResume() }
                                Button {
                                    text: "Delete"
                                    enabled: backend.resumeId > 0
                                    onClicked: window.ask("Delete resume", "Delete the active resume version?", "Delete", function() { backend.deleteResume(backend.resumeId) })
                                }
                            }
                        }
                    }
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        color: Theme.panel
                        radius: Theme.radius
                        ColumnLayout {
                            anchors.fill: parent
                            anchors.margins: 12
                            RowLayout {
                                Label { text: "Resume preview"; color: Theme.text; font.bold: true }
                                Item { Layout.fillWidth: true }
                                Button { text: "Fit width"; enabled: backend.previewKind === "pdf"; onClicked: previewView.fit() }
                                Button { text: "−"; enabled: backend.previewKind === "pdf"; onClicked: previewView.zoom = Math.max(0.4, previewView.zoom - 0.15) }
                                Button { text: "+"; enabled: backend.previewKind === "pdf"; onClicked: previewView.zoom = Math.min(3, previewView.zoom + 0.15) }
                            }
                            Label {
                                visible: backend.previewKind !== "pdf" && backend.previewKind !== "text"
                                Layout.fillWidth: true
                                wrapMode: Text.WordWrap
                                color: Theme.muted
                                text: backend.resumeId === 0 ? "Select a resume to preview it."
                                      : backend.previewKind === "rendering" ? "Rendering pages…"
                                      : "The original file is not available for page preview. Open the extracted text below, or upload the file again."
                            }
                            Flickable {
                                id: previewView
                                property real zoom: 1
                                function fit() {
                                    if (pageColumn.children.length === 0)
                                        return
                                    const image = pageColumn.children[0]
                                    if (image.implicitWidth > 0)
                                        zoom = Math.max(0.2, (width - 8) / image.implicitWidth)
                                }
                                visible: backend.previewKind === "pdf" || backend.previewKind === "text"
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                clip: true
                                contentWidth: backend.previewKind === "text" ? width : pageColumn.implicitWidth
                                contentHeight: backend.previewKind === "text" ? textPreview.implicitHeight : pageColumn.implicitHeight
                                ScrollBar.vertical: ScrollBar {}
                                Text {
                                    id: textPreview
                                    visible: backend.previewKind === "text"
                                    width: previewView.width
                                    text: backend.extractedText
                                    color: Theme.text
                                    wrapMode: Text.WordWrap
                                    textFormat: Text.PlainText
                                }
                                Column {
                                    id: pageColumn
                                    visible: backend.previewKind === "pdf"
                                    spacing: 12
                                    Repeater {
                                        model: backend.previewPages
                                        Image {
                                            required property string modelData
                                            source: modelData
                                            width: implicitWidth * previewView.zoom
                                            height: implicitHeight * previewView.zoom
                                            fillMode: Image.PreserveAspectFit
                                        }
                                    }
                                }
                            }
                            Button {
                                text: extractedBox.visible ? "Hide extracted text" : "Extracted text"
                                onClicked: extractedBox.visible = !extractedBox.visible
                            }
                            TextArea {
                                id: extractedBox
                                visible: false
                                readOnly: true
                                Layout.fillWidth: true
                                Layout.preferredHeight: 120
                                wrapMode: TextArea.Wrap
                                text: backend.extractedText
                                color: Theme.text
                            }
                        }
                    }
                }
                RowLayout {
                    TextField { id: noteField; placeholderText: "Approved note that stays with this person, not one resume"; Layout.fillWidth: true }
                    Button {
                        text: "Save note"
                        onClicked: {
                            if (backend.addSupplementaryNote(noteField.text))
                                noteField.text = ""
                        }
                    }
                }
            }

            ColumnLayout {
                Layout.margins: 20
                spacing: 10
                RowLayout {
                    Label { text: "Job opportunities"; color: Theme.text; font.pixelSize: 22; font.bold: true }
                    Item { Layout.fillWidth: true }
                    Button { text: "Add job opportunity"; onClicked: jobDialog.open() }
                    Button { text: "Open posting"; enabled: backend.jobId > 0; onClicked: backend.openJobUrl() }
                    Button {
                        text: "Delete"
                        enabled: backend.jobId > 0
                        onClicked: window.ask("Delete job", "Delete the selected job opportunity?", "Delete", function() { backend.deleteJob(backend.jobId) })
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: 12
                    ListView {
                        Layout.preferredWidth: 360
                        Layout.fillHeight: true
                        clip: true
                        spacing: 8
                        model: backend.jobs
                        delegate: Rectangle {
                            required property var modelData
                            width: ListView.view.width
                            height: jobCard.implicitHeight + 16
                            radius: 8
                            color: modelData.id === backend.jobId ? Theme.panelAlt : Theme.panel
                            border.color: Theme.line
                            ColumnLayout {
                                id: jobCard
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.margins: 8
                                RadioButton {
                                    text: (modelData.company || "Company") + " — " + (modelData.title || "Untitled")
                                    checked: modelData.id === backend.jobId
                                    onClicked: backend.jobId = modelData.id
                                }
                                Label { text: modelData.location || "Location not set"; color: Theme.muted; font.pixelSize: 12 }
                                Label { text: modelData.preview; color: Theme.text; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                            }
                            MouseArea { anchors.fill: parent; onClicked: backend.jobId = modelData.id }
                        }
                    }
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        color: Theme.panel
                        radius: Theme.radius
                        ColumnLayout {
                            anchors.fill: parent
                            anchors.margins: 14
                            Label { text: backend.jobTitle || "No job selected"; color: Theme.text; font.pixelSize: 20; font.bold: true; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                            Flickable {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                clip: true
                                contentWidth: width
                                contentHeight: jobBody.implicitHeight
                                ScrollBar.vertical: ScrollBar {}
                                Text {
                                    id: jobBody
                                    width: parent.width
                                    text: backend.jobDescription || "Add a URL or paste a description. Saving a job does not require an AI provider."
                                    color: Theme.text
                                    wrapMode: Text.WordWrap
                                }
                            }
                        }
                    }
                }
            }

            Flickable {
                Layout.fillWidth: true
                Layout.fillHeight: true
                contentWidth: width
                contentHeight: prepColumn.implicitHeight + 48
                clip: true
                ScrollBar.vertical: ScrollBar {}
                ColumnLayout {
                    id: prepColumn
                    width: parent.width - 48
                    x: 24
                    y: 24
                    spacing: 12
                    Label { text: "Interview preparation"; color: Theme.text; font.pixelSize: 28; font.bold: true }
                    Label { text: "Candidate"; color: Theme.muted }
                    ComboBox {
                        Layout.fillWidth: true
                        model: backend.profiles
                        textRole: "name"
                        currentIndex: {
                            for (let i = 0; i < backend.profiles.length; ++i)
                                if (backend.profiles[i].id === backend.profileId)
                                    return i
                            return -1
                        }
                        onActivated: function(index) { backend.profileId = backend.profiles[index].id }
                    }
                    Label { text: "Active resume"; color: Theme.muted }
                    ComboBox {
                        Layout.fillWidth: true
                        model: backend.resumes
                        textRole: "filename"
                        currentIndex: {
                            for (let i = 0; i < backend.resumes.length; ++i)
                                if (backend.resumes[i].id === backend.resumeId)
                                    return i
                            return -1
                        }
                        onActivated: function(index) { backend.setActiveResume(backend.resumes[index].id) }
                    }
                    Label { text: "Job opportunity"; color: Theme.muted }
                    ComboBox {
                        Layout.fillWidth: true
                        model: backend.jobs
                        textRole: "company"
                        currentIndex: {
                            for (let i = 0; i < backend.jobs.length; ++i)
                                if (backend.jobs[i].id === backend.jobId)
                                    return i
                            return -1
                        }
                        onActivated: function(index) { backend.jobId = backend.jobs[index].id }
                    }
                    Label { text: "Selected: " + (backend.profileName || "No candidate") + " · " + (backend.resumeName || "No resume") + " · " + (backend.jobTitle || "No job"); color: Theme.text; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                    Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: Theme.muted; text: backend.preparationNotice }
                    Label { text: "Questions indexed: " + backend.questions.length + " · " + backend.generationStatus; color: Theme.text; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                    Label { text: backend.retrievalMode; color: Theme.muted; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                    Label { text: "Primary Talk Track Questions"; color: Theme.text; font.bold: true }
                    Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: Theme.muted; text: "The questions you most want ready to say out loud. The default is 30. A smaller number is enough for a test." }
                    SpinBox { id: talkTrackSize; from: 1; to: 60; value: 30; editable: true }
                    Label { text: "Background Question Library"; color: Theme.text; font.bold: true }
                    Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: Theme.muted; text: "A wider set for questions that leave the main track. The default is 300. Use 0 while testing retrieval without a large generation." }
                    SpinBox { id: librarySize; from: 0; to: 500; value: 300; editable: true }
                    RowLayout {
                        Button {
                            text: "Generate interview preparation"
                            enabled: backend.canGenerate
                            highlighted: true
                            onClicked: backend.generatePreparation(talkTrackSize.value, librarySize.value)
                        }
                        Button { text: "Cancel"; onClicked: backend.cancelGeneration() }
                        Button { text: "Load Example Interview"; onClicked: backend.loadExampleInterview() }
                    }
                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        color: Theme.muted
                        text: "Generation uses the active resume and the selected job only. Switching either one keeps the previous package and does not reuse it. Cancelling keeps questions that already finished."
                    }
                }
            }

            QuestionList { tier: "talk_track"; heading: "Talk Track" }
            QuestionList { tier: "library"; heading: "Question Library" }

            Flickable {
                Layout.fillWidth: true
                Layout.fillHeight: true
                contentWidth: width
                contentHeight: practiceColumn.implicitHeight + 48
                clip: true
                ScrollBar.vertical: ScrollBar {}
                ColumnLayout {
                    id: practiceColumn
                    width: parent.width - 48
                    x: 24
                    y: 24
                    spacing: 12
                    Label { text: "Practice"; color: Theme.practice; font.pixelSize: 28; font.bold: true }
                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        color: Theme.muted
                        text: "Typing checks the prepared library immediately. Listening uses the microphone and Whisper. Neither one needs an Ollama model. Ollama only rewrites an answer after a match."
                    }
                    Label {
                        visible: !backend.canPractice
                        text: backend.preparationNotice
                        color: Theme.warn
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }
                    GlassCard {
                        Layout.fillWidth: true
                        title: "HEARD"
                        accent: Theme.live
                        KaraokeLine { Layout.fillWidth: true }
                        Label { text: backend.speechDetected ? "Speech" : "Quiet"; color: Theme.live }
                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: 8
                            radius: 4
                            color: Qt.rgba(Theme.live.r, Theme.live.g, Theme.live.b, 0.15)
                            Rectangle {
                                width: Math.min(parent.width, parent.width * Math.min(1, backend.audioLevel * 8))
                                height: parent.height
                                radius: 4
                                color: Theme.live
                            }
                        }
                    }
                    TextField { id: practiceQ; Layout.fillWidth: true; placeholderText: "Type a question"; onAccepted: backend.practiceAsk(text); enabled: backend.canPractice }
                    RowLayout {
                        Button { text: "Ask"; enabled: backend.canPractice; onClicked: backend.practiceAsk(practiceQ.text) }
                        Button { text: "Listen"; enabled: backend.canPractice; highlighted: true; onClicked: backend.startPracticeListening() }
                        Button { text: "Stop listening"; onClicked: backend.stopPracticeListening() }
                    }
                    GlassCard {
                        Layout.fillWidth: true
                        title: "MATCHED QUESTION"
                        accent: Theme.accent
                        Label { text: backend.liveQuestion.length ? backend.liveQuestion : "Nothing matched yet"; color: Theme.text; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                    }
                    GlassCard {
                        Layout.fillWidth: true
                        title: "PREPARED ANSWER"
                        accent: Theme.good
                        tint: "#173226"
                        Label { text: backend.preparedAnswer.length ? backend.preparedAnswer : "Waiting for a question"; color: Theme.good; wrapMode: Text.WordWrap; Layout.fillWidth: true; font.pixelSize: 16 }
                    }
                    GlassCard {
                        Layout.fillWidth: true
                        title: "REFINED"
                        accent: Theme.refine
                        Label { text: backend.refinedAnswer.length ? backend.refinedAnswer : "Refinement has not run"; color: Theme.refine; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                    }
                }
            }

            ColumnLayout {
                Layout.margins: 24
                spacing: 10
                Label { text: "Live Session"; color: Theme.text; font.pixelSize: 28; font.bold: true }
                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    color: Theme.muted
                    text: backend.canStartSession
                          ? "Start only when transcription and assistance are allowed. Listening does not begin at launch."
                          : backend.preparationNotice
                }
                ComboBox {
                    Layout.fillWidth: true
                    model: backend.audioDevices
                    onActivated: function(index) { backend.selectAudioDevice(currentText) }
                }
                Button { text: "Refresh audio sources"; onClicked: backend.refreshAudioDevices() }
                RowLayout {
                    Button { text: "Test audio"; onClicked: backend.startAudioTest() }
                    Button { text: "Stop audio test"; onClicked: backend.stopAudioTest() }
                    Button { text: "Replay example WAV"; onClicked: backend.replayWavFile("example") }
                }
                Label { text: "Frames " + backend.audioFrameCount + (backend.speechDetected ? " · speech" : " · quiet"); color: Theme.text }
                CheckBox { id: permit; text: "I confirm this conversation may be transcribed and sent to the configured AI provider." }
                RowLayout {
                    Button { text: "Start session"; highlighted: true; enabled: backend.canStartSession; onClicked: backend.startSession(permit.checked) }
                    Button { text: backend.paused ? "Resume" : "Pause"; onClicked: backend.togglePause() }
                    Button { text: "Stop"; onClicked: backend.stopSession() }
                }
                GlassCard {
                    Layout.fillWidth: true
                    title: "HEARD"
                    accent: Theme.live
                    KaraokeLine { Layout.fillWidth: true }
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: 8
                        radius: 4
                        color: Qt.rgba(Theme.live.r, Theme.live.g, Theme.live.b, 0.15)
                        Rectangle {
                            width: Math.min(parent.width, parent.width * Math.min(1, backend.audioLevel * 8))
                            height: parent.height
                            radius: 4
                            color: backend.speechDetected ? Theme.live : Theme.muted
                        }
                    }
                }
                Label { text: backend.preparedAnswer; color: Theme.good; wrapMode: Text.WordWrap; Layout.fillWidth: true }
            }

            Flickable {
                Layout.fillWidth: true
                Layout.fillHeight: true
                contentWidth: width
                contentHeight: settingsColumn.implicitHeight + 48
                clip: true
                ScrollBar.vertical: ScrollBar {}
                ColumnLayout {
                    id: settingsColumn
                    width: parent.width - 48
                    x: 24
                    y: 24
                    spacing: 10
                    Label { text: "AI providers"; color: Theme.text; font.pixelSize: 28; font.bold: true }
                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        color: Theme.muted
                        text: "Choose where each task runs. A preset does not send a request and does not turn on billed API usage by itself. Switching providers leaves resumes, jobs, and saved answers in place."
                    }
                    Label { text: "Setup"; color: Theme.text; font.bold: true }
                    Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: Theme.text; text: (backend.profileId > 0 ? "Profile selected. " : "Create a candidate profile. ") + (backend.resumeId > 0 ? "Resume selected. " : "Upload a resume. ") + (backend.jobId > 0 ? "Job selected. " : "Save a job. ") + (backend.questions.length > 0 ? "Questions are indexed. " : "Load the example interview or generate preparation. ") + backend.chatgptStatus + ". " + backend.ollamaStatus + ". " + backend.whisperStatus + "." }
                    RowLayout {
                        Button { text: "Hybrid"; onClicked: backend.applyAiPreset("hybrid") }
                        Button { text: "Local"; onClicked: backend.applyAiPreset("local") }
                        Button { text: "Prepared answers only"; onClicked: backend.applyAiPreset("prepared") }
                        Button { text: "OpenAI API"; onClicked: backend.applyAiPreset("openai") }
                        Button { text: "Custom"; onClicked: backend.applyAiPreset("custom") }
                    }
                    Label { text: "Active preset: " + backend.preference("ai.preset", "custom"); color: Theme.muted }
                    Label { text: "Preparation provider"; color: Theme.text }
                    ComboBox {
                        id: prepProvider
                        model: ["chatgpt", "ollama", "openai", "none"]
                        Component.onCompleted: currentIndex = Math.max(0, model.indexOf(backend.preference("ai.preparation", "openai")))
                        onActivated: function(index) { backend.setPreference("ai.preparation", model[index]) }
                    }
                    Label { text: "Refinement provider"; color: Theme.text }
                    ComboBox {
                        id: refineProvider
                        model: ["off", "chatgpt", "ollama", "openai"]
                        Component.onCompleted: currentIndex = Math.max(0, model.indexOf(backend.preference("ai.refinement", "off")))
                        onActivated: function(index) { backend.setPreference("ai.refinement", model[index]) }
                    }
                    Label { text: "Transcription"; color: Theme.text }
                    ComboBox {
                        id: transcriptionProvider
                        model: ["whisper", "openai"]
                        Component.onCompleted: currentIndex = Math.max(0, model.indexOf(backend.preference("ai.transcription", "whisper")))
                        onActivated: function(index) { backend.setPreference("ai.transcription", model[index]) }
                    }
                    Label { text: "Embeddings"; color: Theme.text }
                    ComboBox {
                        id: embeddingProvider
                        model: ["lexical", "ollama", "openai"]
                        Component.onCompleted: currentIndex = Math.max(0, model.indexOf(backend.preference("ai.embeddings", "lexical")))
                        onActivated: function(index) { backend.setPreference("ai.embeddings", model[index]) }
                    }
                    Label { text: backend.retrievalMode; color: Theme.muted; wrapMode: Text.WordWrap; Layout.fillWidth: true }

                    Label { text: "ChatGPT"; color: Theme.text; font.pixelSize: 18; font.bold: true }
                    Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: Theme.muted; text: "Sign in uses the public dynamic client flow in a browser. Tokens stay in the secret service. Plan inference is separate from being signed in, and a failed plan call does not fall back to a billed API key." }
                    Label { text: backend.chatgptStatus; color: Theme.text; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                    RowLayout {
                        Button { text: "Sign in with ChatGPT"; onClicked: backend.signInWithChatGpt() }
                        Button { text: "Disconnect"; onClicked: backend.disconnectChatGpt() }
                        Button { text: "Refresh models"; onClicked: backend.refreshChatGptModels() }
                        Button { text: "Test inference"; onClicked: backend.testChatGptInference() }
                    }
                    ComboBox {
                        Layout.fillWidth: true
                        model: backend.chatgptModels
                        textRole: "name"
                        onActivated: function(index) { backend.setPreference("chatgpt.model", backend.chatgptModels[index].slug) }
                    }

                    Label { text: "Ollama"; color: Theme.text; font.pixelSize: 18; font.bold: true }
                    Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: Theme.muted; text: "Install Ollama yourself. This app does not install it or download a model until you ask. A server that is not on this computer is labeled remote." }
                    Label { text: backend.ollamaStatus; color: Theme.text; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                    TextField {
                        id: ollamaUrlField
                        Layout.fillWidth: true
                        placeholderText: "http://127.0.0.1:11434"
                        Component.onCompleted: text = backend.preference("ollama.baseUrl", "http://127.0.0.1:11434")
                        onEditingFinished: backend.setPreference("ollama.baseUrl", text)
                    }
                    RowLayout {
                        Button { text: "Detect Ollama"; onClicked: backend.detectOllama() }
                        Button { text: "Install instructions"; onClicked: Qt.openUrlExternally("https://ollama.com/download") }
                        Button { text: "Test generation"; onClicked: backend.testOllamaGeneration() }
                        Button { text: "Test embedding"; onClicked: backend.testOllamaEmbedding() }
                    }
                    ComboBox {
                        id: ollamaModelPick
                        Layout.fillWidth: true
                        model: backend.ollamaModels
                        textRole: "name"
                        onActivated: function(index) {
                            const name = backend.ollamaModels[index].name
                            backend.setPreference("ollama.preparationModel", name)
                            backend.setPreference("ollama.refinementModel", name)
                        }
                    }
                    TextField {
                        id: ollamaPullField
                        Layout.fillWidth: true
                        placeholderText: "Model name to download, for example llama3.2"
                    }
                    Button {
                        text: "Download selected Ollama model"
                        onClicked: window.ask("Download Ollama model", "Ask the local Ollama server to download " + ollamaPullField.text + "? This can be a large download.", "Download", function() { backend.pullOllamaModel(ollamaPullField.text) })
                    }
                    TextField {
                        Layout.fillWidth: true
                        placeholderText: "Ollama embedding model"
                        Component.onCompleted: text = backend.preference("ollama.embeddingModel", "")
                        onEditingFinished: backend.setPreference("ollama.embeddingModel", text)
                    }

                    Label { text: "Whisper"; color: Theme.text; font.pixelSize: 18; font.bold: true }
                    Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: Theme.muted; text: "Whisper runs on the CPU in this build. The RTX 5090 is visible to the NVIDIA driver, and Ollama can use that GPU on its own, but nvcc is not installed so this app cannot compile CUDA. Pick a ggml file with the system file dialog. A download is optional." }
                    Label { text: backend.whisperStatus; color: Theme.live; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                    ComboBox {
                        id: whisperPick
                        Layout.fillWidth: true
                        Component.onCompleted: model = backend.whisperCatalog()
                    }
                    RowLayout {
                        Button { text: "Choose model file"; highlighted: true; onClicked: whisperDialog.open() }
                        Button { text: "Load model"; onClicked: backend.loadWhisperModel() }
                        Button {
                            text: "Download model"
                            onClicked: window.ask("Download Whisper model", "Download ggml-" + whisperPick.currentText + ".bin from the whisper.cpp Hugging Face repository? ggml-base.en.bin is 147964211 bytes. Nothing is downloaded until you confirm.", "Download", function() { backend.downloadWhisperModel(whisperPick.currentText) })
                        }
                    }

                    Label { text: "OpenAI API key"; color: Theme.text; font.pixelSize: 18; font.bold: true }
                    Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: Theme.muted; text: "This key is billed separately from a ChatGPT subscription. It is used only when a task is set to the OpenAI API." }
                    TextField { id: apiKey; placeholderText: "OpenAI API key"; echoMode: TextInput.Password; Layout.fillWidth: true }
                    RowLayout {
                        Button { text: "Save in secret storage"; onClicked: backend.saveApiKey(apiKey.text, false) }
                        Button { text: "Session only"; onClicked: backend.saveApiKey(apiKey.text, true) }
                        Button { text: "Test connection"; onClicked: backend.testApiConnection() }
                    }
                    Label { text: backend.apiKeyState; color: Theme.muted }
                    TextField {
                        Layout.fillWidth: true
                        placeholderText: "Speaking style"
                        text: backend.preference("style", "Concise, specific, and spoken naturally.")
                        onEditingFinished: backend.setPreference("style", text)
                    }
                    CheckBox {
                        text: "Retain transcripts after the session (off by default)"
                        checked: backend.preference("retainTranscript", "0") === "1"
                        onToggled: backend.setPreference("retainTranscript", checked ? "1" : "0")
                    }
                }
            }

            Flickable {
                Layout.fillWidth: true
                Layout.fillHeight: true
                contentWidth: width
                contentHeight: diagColumn.implicitHeight + 48
                clip: true
                ScrollBar.vertical: ScrollBar {}
                ColumnLayout {
                    id: diagColumn
                    width: parent.width - 48
                    x: 24
                    y: 24
                    spacing: 8
                    Label { text: "Diagnostics"; color: Theme.text; font.pixelSize: 28; font.bold: true }
                    Label { text: "Platform: " + backend.platform; color: Theme.text; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                    Label { text: "KDE Wayland layer shell likely: " + backend.layerShellAvailable; color: Theme.text }
                    Label { text: "Audio devices: " + backend.audioDevices.length; color: Theme.text }
                    Label { text: "Audio frames: " + backend.audioFrameCount + (backend.speechDetected ? " · speech detected" : " · quiet"); color: Theme.text }
                    Label { text: "Transcript: " + backend.transcript; color: Theme.text; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                    Label { text: "Match: " + backend.matchReason + " · " + backend.matchConfidence.toFixed(2); color: Theme.text; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                    Label { text: backend.retrievalTrace; color: Theme.text; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                    Label { text: backend.retrievalMode; color: Theme.muted; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                    Label { text: "ChatGPT: " + backend.chatgptStatus; color: Theme.text; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                    Label { text: "Ollama: " + backend.ollamaStatus; color: Theme.text; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                    Label { text: "Whisper: " + backend.whisperStatus; color: Theme.text; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                    Label { text: "Example recording: " + (backend.exampleRecordingPath() || "not found beside the application"); color: Theme.muted; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                    Label { text: "Recorded estimate: $" + backend.estimatedSpend.toFixed(4); color: Theme.text }
                    Label { text: "Profile " + backend.profileId + " · Resume " + backend.resumeId + " · Job " + backend.jobId + " · Preparation " + backend.preparationId; color: Theme.muted; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        color: Theme.muted
                        text: "Lexical scores are overlap plus a hash embedding. They are not calibrated probabilities. Windows audio, overlay, and credential behavior have not been executed on Windows. PDF page preview uses pdftocairo when it is installed. Qt PDF is not linked. Transcripts are not stored unless retention is turned on."
                    }
                }
            }
        }
    }

    Native.FileDialog {
        id: resumeDialog
        title: "Upload resume"
        fileMode: Native.FileDialog.OpenFile
        nameFilters: ["Resumes (*.pdf *.docx *.txt *.md *.markdown)", "All files (*)"]
        onAccepted: backend.importResume(resumeDialog.file)
    }

    Native.FileDialog {
        id: whisperDialog
        title: "Choose a Whisper model"
        fileMode: Native.FileDialog.OpenFile
        folder: backend.downloadsDirectory()
        nameFilters: ["Whisper models (*.bin)", "All files (*)"]
        onAccepted: backend.importWhisperModel(whisperDialog.file)
    }

    Dialog {
        id: createDialog
        title: "Create candidate profile"
        modal: true
        anchors.centerIn: parent
        standardButtons: Dialog.NoButton
        onOpened: newProfileName.text = ""
        ColumnLayout {
            anchors.fill: parent
            TextField { id: newProfileName; placeholderText: "Profile name"; Layout.preferredWidth: 320 }
        }
        footer: DialogButtonBox {
            Button { text: "Cancel"; DialogButtonBox.buttonRole: DialogButtonBox.RejectRole; onClicked: createDialog.close() }
            Button {
                text: "Create"
                DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
                onClicked: {
                    if (backend.createProfile(newProfileName.text)) {
                        newProfileName.text = ""
                        createDialog.close()
                    }
                }
            }
        }
    }

    Dialog {
        id: renameDialog
        title: "Rename profile"
        modal: true
        anchors.centerIn: parent
        standardButtons: Dialog.NoButton
        onOpened: renameField.text = backend.profileName
        ColumnLayout {
            TextField { id: renameField; Layout.preferredWidth: 320 }
        }
        footer: DialogButtonBox {
            Button { text: "Cancel"; DialogButtonBox.buttonRole: DialogButtonBox.RejectRole; onClicked: renameDialog.close() }
            Button {
                text: "Rename"
                DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
                onClicked: {
                    if (backend.renameProfile(renameField.text))
                        renameDialog.close()
                }
            }
        }
    }

    Dialog {
        id: jobDialog
        title: "Add job opportunity"
        modal: true
        anchors.centerIn: parent
        standardButtons: Dialog.NoButton
        width: 520
        onOpened: {
            jobUrlField.text = ""
            jobCompanyField.text = ""
            jobTitleField.text = ""
            jobLocationField.text = ""
            jobBodyField.text = ""
        }
        ColumnLayout {
            width: parent.width
            TextField { id: jobUrlField; placeholderText: "Public job URL (optional)"; Layout.fillWidth: true }
            TextField { id: jobCompanyField; placeholderText: "Company"; Layout.fillWidth: true }
            TextField { id: jobTitleField; placeholderText: "Position"; Layout.fillWidth: true }
            TextField { id: jobLocationField; placeholderText: "Location"; Layout.fillWidth: true }
            TextArea { id: jobBodyField; placeholderText: "Paste the job description"; Layout.fillWidth: true; Layout.preferredHeight: 140; wrapMode: TextArea.Wrap }
        }
        footer: DialogButtonBox {
            Button { text: "Cancel"; DialogButtonBox.buttonRole: DialogButtonBox.RejectRole; onClicked: jobDialog.close() }
            Button {
                text: "Fetch URL"
                onClicked: backend.fetchJob(jobUrlField.text)
            }
            Button {
                text: "Save"
                DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
                onClicked: {
                    if (backend.saveJob(jobUrlField.text, jobCompanyField.text, jobTitleField.text, jobLocationField.text, "", jobBodyField.text))
                        jobDialog.close()
                }
            }
        }
    }

    Dialog {
        id: confirmDialog
        title: confirmTitle.text
        modal: true
        anchors.centerIn: parent
        standardButtons: Dialog.NoButton
        Label { id: confirmTitle; visible: false }
        Label { id: confirmBody; wrapMode: Text.WordWrap; width: 360; color: Theme.text }
        footer: DialogButtonBox {
            Button { text: "Cancel"; DialogButtonBox.buttonRole: DialogButtonBox.RejectRole; onClicked: confirmDialog.close() }
            Button {
                id: confirmAccept
                text: "Confirm"
                DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
                onClicked: { window.confirmAction(); confirmDialog.close() }
            }
        }
    }

    Loader {
        active: backend.overlayOpen
        source: "Overlay.qml"
    }
}
