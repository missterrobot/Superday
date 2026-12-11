import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import InterviewCopilot

ApplicationWindow {
    id: window
    width: 1180
    height: 760
    visible: true
    title: "Interview Copilot"
    color: Theme.bg

    background: Canvas {
        id: frost
        anchors.fill: parent
        onPaint: {
            const ctx = getContext("2d")
            ctx.fillStyle = "#10141c"
            ctx.fillRect(0, 0, width, height)
            const count = Math.min(4200, Math.floor(width * height / 160))
            for (let i = 0; i < count; ++i) {
                const x = (i * 97) % width
                const y = (i * 57 + (i % 13) * 19) % height
                ctx.fillStyle = (i % 3 === 0) ? "rgba(255,255,255,0.07)" : "rgba(255,255,255,0.028)"
                ctx.fillRect(x, y, 1.5, 1.5)
            }
        }
        Component.onCompleted: requestPaint()
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
    }

    palette.button: Theme.panelAlt
    palette.buttonText: Theme.text
    palette.highlightedText: "#121418"
    palette.text: Theme.text
    palette.window: Theme.bg
    palette.windowText: Theme.text
    palette.base: Theme.panel
    palette.highlight: Theme.line
    palette.mid: Theme.line
    palette.dark: Theme.line
    palette.light: Theme.line
    palette.placeholderText: Theme.muted

    readonly property var pages: ["dashboard", "profile", "jobs", "preparation", "talk", "library", "live", "settings", "diagnostics"]

    function ask(title, message, acceptLabel, action) {
        confirmTitle.text = title
        confirmBody.text = message
        confirmAccept.text = acceptLabel
        confirmAction = action
        confirmDialog.open()
    }

    property var confirmAction: function() {}

    function levelColor(level) {
        if (level === "error")
            return Theme.danger
        if (level === "warn")
            return Theme.warn
        if (level === "ok")
            return Theme.good
        return Theme.text
    }

    function problemColor(text) {
        const s = (text || "").toLowerCase()
        if (!s.length)
            return Theme.muted
        if (s.includes("not loaded yet") || s.includes("opening the microphone") || s.includes("can take a moment"))
            return Theme.warn
        if (s.includes("fail") || s.includes("error") || s.includes("could not") || s.includes("not ") || s.includes("no ")
                || s.includes("unable") || s.includes("unavailable") || s.includes("blocked") || s.includes("required")
                || s.includes("before "))
            return Theme.danger
        if (s.includes("loaded") || s.includes("ready") || s.includes("running") || s.includes("granted")
                || s.includes("started") || s.includes("saved") || s.includes("stored") || s.includes("listening") || s.includes("matches"))
            return Theme.good
        if (s.includes("choose") || s.includes("confirm") || s.includes("waiting") || s.includes("select"))
            return Theme.warn
        return Theme.text
    }

    function stateColor(state) {
        if (state === "error" || state === "unmatched")
            return Theme.danger
        if (state === "listening" || state === "speech" || state === "prepared" || state === "refined")
            return Theme.good
        if (state === "paused" || state === "connecting" || state === "reconnecting" || state === "potential")
            return Theme.warn
        return Theme.muted
    }

    Connections {
        target: backend
        function onPageChanged() {
            if (backend.page === "settings")
                backend.detectOllama()
            if (backend.page === "live")
                backend.refreshAudioDevices()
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
        height: 52
        color: Qt.rgba(0.1, 0.12, 0.16, 0.72)
        border.width: 1
        border.color: Qt.rgba(1, 1, 1, 0.14)
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: Theme.pagePad
            anchors.rightMargin: Theme.pagePad
            Label {
                text: "Interview Copilot"
                color: Theme.text
                font.pixelSize: Theme.fontSection
                font.bold: true
            }
            Label {
                text: backend.platform
                color: Theme.muted
                font.pixelSize: Theme.fontSmall
            }
            Item { Layout.fillWidth: true }
            Label {
                text: backend.sessionState
                color: window.stateColor(backend.sessionState)
                font.pixelSize: Theme.fontBody
                font.bold: true
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            Rectangle {
                Layout.fillHeight: true
                Layout.preferredWidth: 236
                color: Qt.rgba(0.1, 0.12, 0.16, 0.55)
                border.width: 1
                border.color: Qt.rgba(1, 1, 1, 0.1)

                Flickable {
                    anchors.fill: parent
                    anchors.margins: 12
                    contentHeight: navColumn.implicitHeight
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds

                    ColumnLayout {
                        id: navColumn
                        width: parent.width
                        spacing: 8
                        Repeater {
                            model: [
                                { key: "dashboard", label: "Dashboard" },
                                { key: "profile", label: "Candidate Profile" },
                                { key: "jobs", label: "Job Opportunities" },
                                { key: "preparation", label: "Interview Preparation" },
                                { key: "talk", label: "Talk Track" },
                                { key: "library", label: "Question Library" },
                                { key: "live", label: "Live Session" },
                                { key: "settings", label: "Settings" },
                                { key: "diagnostics", label: "Diagnostics" }
                            ]
                            AppButton {
                                required property var modelData
                                Layout.fillWidth: true
                                alignLeft: true
                                text: modelData.label
                                selected: backend.page === modelData.key
                                onClicked: backend.page = modelData.key
                            }
                        }
                    }
                }
            }

            StackLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                currentIndex: window.pages.indexOf(backend.page)

                PageFrame {
                    title: "Dashboard"
                    blurb: "Select a person, one resume, and one job. Preparation stays tied to that pair."
                    GlassCard {
                        title: "Workspace"
                        Layout.fillWidth: true
                        GridLayout {
                            columns: 2
                            columnSpacing: 18
                            rowSpacing: 10
                            Layout.fillWidth: true
                            Label { text: "Candidate"; color: Theme.muted; font.pixelSize: Theme.fontBody }
                            Label { text: backend.profileName || "Not selected"; color: Theme.text; font.pixelSize: Theme.fontBody; wrapMode: Text.WordWrap }
                            Label { text: "Active resume"; color: Theme.muted; font.pixelSize: Theme.fontBody }
                            Label { text: backend.resumeName || "Not selected"; color: Theme.text; font.pixelSize: Theme.fontBody; wrapMode: Text.WordWrap }
                            Label { text: "Job opportunity"; color: Theme.muted; font.pixelSize: Theme.fontBody }
                            Label { text: backend.jobTitle || "Not selected"; color: Theme.text; font.pixelSize: Theme.fontBody; wrapMode: Text.WordWrap }
                            Label { text: "Preparation"; color: Theme.muted; font.pixelSize: Theme.fontBody }
                            Label { text: backend.preparationNotice; color: window.problemColor(backend.preparationNotice); font.pixelSize: Theme.fontBody; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                            Label { text: "Indexed questions"; color: Theme.muted; font.pixelSize: Theme.fontBody }
                            Label { text: backend.questions.length; color: Theme.text; font.pixelSize: Theme.fontBody }
                        }
                    }
                    GlassCard {
                        title: "Actions"
                        Layout.fillWidth: true
                        Flow {
                            Layout.fillWidth: true
                            width: parent.width
                            spacing: 8
                            AppButton { text: "Candidate profile"; onClicked: backend.page = "profile" }
                            AppButton { text: "Job opportunities"; onClicked: backend.page = "jobs" }
                            AppButton { text: "Talk track"; onClicked: backend.page = "talk" }
                            AppButton { text: "Interview preparation"; onClicked: backend.page = "preparation" }
                            AppButton { text: "Live session"; onClicked: backend.page = "live" }
                            AppButton { text: "Load Example Interview"; onClicked: backend.loadExampleInterview() }
                        }
                    }
                }

                PageFrame {
                    title: "Candidate Profile"
                    blurb: "The name comes only from the dialog. Uploading a resume does not create or rename a profile."
                    GlassCard {
                        title: "Identity"
                        Layout.fillWidth: true
                        ComboBox {
                            Layout.fillWidth: true
                            implicitHeight: Theme.controlHeight
                            font.pixelSize: Theme.fontBody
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
                            text: "Create a profile, then upload a resume."
                            color: Theme.muted
                            font.pixelSize: Theme.fontBody
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                        Flow {
                            Layout.fillWidth: true
                            width: parent.width
                            spacing: 8
                            AppButton { text: "New profile"; onClicked: createDialog.open() }
                            AppButton { text: "Rename"; enabled: backend.profileId > 0; onClicked: renameDialog.open() }
                            AppButton {
                                text: "Delete"
                                enabled: backend.profileId > 0
                                onClicked: window.ask("Delete profile", "Delete " + (backend.profileName || "this profile") + " and its resumes? Job opportunities stay in the library.", "Delete", function() { backend.deleteProfile() })
                            }
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.sectionGap
                        GlassCard {
                            title: "Resume versions"
                            fill: true
                            Layout.fillWidth: true
                            Layout.preferredWidth: 320
                            Layout.preferredHeight: 380
                            ListView {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                clip: true
                                model: backend.resumes
                                spacing: 8
                                delegate: Rectangle {
                                    required property var modelData
                                    width: ListView.view.width
                                    height: resumeColumn.implicitHeight + 16
                                    color: modelData.active ? Qt.rgba(1, 1, 1, 0.06) : "transparent"
                                    radius: Theme.buttonRadius
                                    border.width: 1
                                    border.color: Theme.line
                                    ColumnLayout {
                                        id: resumeColumn
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.top: parent.top
                                        anchors.margins: 8
                                        spacing: 4
                                        RadioButton {
                                            text: (modelData.versionLabel || modelData.filename) + (modelData.active ? " — Active" : "")
                                            checked: modelData.active
                                            font.pixelSize: Theme.fontBody
                                            onClicked: backend.setActiveResume(modelData.id)
                                        }
                                        Label {
                                            text: modelData.filename + " · " + modelData.parseStatus
                                            color: Theme.muted
                                            font.pixelSize: Theme.fontSmall
                                            wrapMode: Text.WordWrap
                                            Layout.fillWidth: true
                                        }
                                    }
                                }
                            }
                            Flow {
                                Layout.fillWidth: true
                                width: parent.width
                                spacing: 8
                                AppButton { text: "Upload"; enabled: backend.profileId > 0; onClicked: backend.chooseResumeFile() }
                                AppButton { text: "Re-read"; enabled: backend.resumeId > 0; onClicked: backend.reparseResume() }
                                AppButton { text: "Open"; enabled: backend.resumeId > 0; onClicked: backend.openResume() }
                                AppButton {
                                    text: "Delete"
                                    enabled: backend.resumeId > 0
                                    onClicked: window.ask("Delete resume", "Delete the active resume version?", "Delete", function() { backend.deleteResume(backend.resumeId) })
                                }
                            }
                        }
                        GlassCard {
                            title: "Resume preview"
                            fill: true
                            Layout.fillWidth: true
                            Layout.preferredHeight: 380
                            Flow {
                                Layout.fillWidth: true
                                width: parent.width
                                spacing: 8
                                AppButton { text: "Fit width"; enabled: backend.previewKind === "pdf"; onClicked: previewView.fit() }
                                AppButton { text: "−"; enabled: backend.previewKind === "pdf"; onClicked: previewView.zoom = Math.max(0.4, previewView.zoom - 0.15) }
                                AppButton { text: "+"; enabled: backend.previewKind === "pdf"; onClicked: previewView.zoom = Math.min(3, previewView.zoom + 0.15) }
                            }
                            Label {
                                visible: backend.previewKind !== "pdf" && backend.previewKind !== "text"
                                Layout.fillWidth: true
                                wrapMode: Text.WordWrap
                                color: Theme.muted
                                font.pixelSize: Theme.fontBody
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
                                    font.pixelSize: Theme.fontBody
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
                            AppButton {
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
                                font.pixelSize: Theme.fontBody
                            }
                        }
                    }
                    GlassCard {
                        title: "Approved notes"
                        Layout.fillWidth: true
                        Label {
                            text: "Notes stay with this person. They are not tied to one resume version."
                            color: Theme.muted
                            font.pixelSize: Theme.fontBody
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                        Repeater {
                            model: backend.facts
                            delegate: Label {
                                required property var modelData
                                visible: modelData.origin === "supplementary"
                                text: modelData.content
                                color: Theme.text
                                font.pixelSize: Theme.fontBody
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                                height: visible ? implicitHeight : 0
                            }
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            TextField {
                                id: noteField
                                placeholderText: "Approved note"
                                Layout.fillWidth: true
                                implicitHeight: Theme.controlHeight
                                font.pixelSize: Theme.fontBody
                            }
                            AppButton {
                                text: "Save note"
                                onClicked: {
                                    if (backend.addSupplementaryNote(noteField.text))
                                        noteField.text = ""
                                }
                            }
                        }
                    }
                }

                PageFrame {
                    title: "Job Opportunities"
                    blurb: "Jobs are a shared library. Saving one does not require an AI provider."
                    GlassCard {
                        title: "Library"
                        Layout.fillWidth: true
                        Flow {
                            Layout.fillWidth: true
                            width: parent.width
                            spacing: 8
                            AppButton { text: "Add job opportunity"; onClicked: jobDialog.open() }
                            AppButton { text: "Open posting"; enabled: backend.jobId > 0; onClicked: backend.openJobUrl() }
                            AppButton {
                                text: "Delete"
                                enabled: backend.jobId > 0
                                onClicked: window.ask("Delete job", "Delete the selected job opportunity?", "Delete", function() { backend.deleteJob(backend.jobId) })
                            }
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.sectionGap
                        GlassCard {
                            title: "Opportunities"
                            fill: true
                            Layout.preferredWidth: 380
                            Layout.preferredHeight: 420
                            ListView {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                clip: true
                                spacing: 8
                                model: backend.jobs
                                delegate: Rectangle {
                                    required property var modelData
                                    width: ListView.view.width
                                    height: jobCard.implicitHeight + 16
                                    radius: Theme.buttonRadius
                                    color: modelData.id === backend.jobId ? Qt.rgba(1, 1, 1, 0.08) : Qt.rgba(1, 1, 1, 0.03)
                                    border.width: 1
                                    border.color: Theme.line
                                    ColumnLayout {
                                        id: jobCard
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.top: parent.top
                                        anchors.margins: 8
                                        spacing: 4
                                        RadioButton {
                                            text: (modelData.company || "Company") + " — " + (modelData.title || "Untitled")
                                            checked: modelData.id === backend.jobId
                                            font.pixelSize: Theme.fontBody
                                            onClicked: backend.jobId = modelData.id
                                        }
                                        Label { text: modelData.location || "Location not set"; color: Theme.muted; font.pixelSize: Theme.fontSmall }
                                        Label { text: modelData.preview; color: Theme.text; font.pixelSize: Theme.fontBody; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                                    }
                                    MouseArea { anchors.fill: parent; onClicked: backend.jobId = modelData.id }
                                }
                            }
                        }
                        GlassCard {
                            title: "Selected job"
                            fill: true
                            Layout.fillWidth: true
                            Layout.preferredHeight: 420
                            Label {
                                text: backend.jobTitle || "No job selected"
                                color: Theme.text
                                font.pixelSize: Theme.fontSection
                                font.bold: true
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }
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
                                    text: backend.jobDescription || "Add a URL or paste a description."
                                    color: Theme.text
                                    font.pixelSize: Theme.fontBody
                                    wrapMode: Text.WordWrap
                                }
                            }
                        }
                    }
                }

                PageFrame {
                    title: "Interview Preparation"
                    blurb: "Custom questions are written on the Talk Track page. The question library is the imported backup and is searched after the talk track."
                    GlassCard {
                        title: "Workspace"
                        Layout.fillWidth: true
                        Label { text: "Candidate"; color: Theme.muted; font.pixelSize: Theme.fontSmall }
                        ComboBox {
                            Layout.fillWidth: true
                            implicitHeight: Theme.controlHeight
                            font.pixelSize: Theme.fontBody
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
                        Label { text: "Active resume"; color: Theme.muted; font.pixelSize: Theme.fontSmall }
                        ComboBox {
                            Layout.fillWidth: true
                            implicitHeight: Theme.controlHeight
                            font.pixelSize: Theme.fontBody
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
                        Label { text: "Job opportunity"; color: Theme.muted; font.pixelSize: Theme.fontSmall }
                        ComboBox {
                            Layout.fillWidth: true
                            implicitHeight: Theme.controlHeight
                            font.pixelSize: Theme.fontBody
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
                        Label {
                            text: (backend.profileName || "No candidate") + " · " + (backend.resumeName || "No resume") + " · " + (backend.jobTitle || "No job")
                            color: Theme.text
                            font.pixelSize: Theme.fontBody
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                        Label {
                            text: backend.preparationNotice
                            color: window.problemColor(backend.preparationNotice)
                            font.pixelSize: Theme.fontBody
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                    }
                    GlassCard {
                        title: "Questions"
                        Layout.fillWidth: true
                        Label {
                            text: "Indexed: " + backend.questions.length
                            color: Theme.text
                            font.pixelSize: Theme.fontBody
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                        Label {
                            text: backend.retrievalMode
                            color: Theme.muted
                            font.pixelSize: Theme.fontBody
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                        AppButton { text: "Load Example Interview"; onClicked: backend.loadExampleInterview() }
                    }
                }

                QuestionList {
                    tier: "talk_track"
                    heading: "Talk Track"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                }
                QuestionList {
                    tier: "library"
                    heading: "Question Library"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                }

                PageFrame {
                    title: "Live Session"
                    blurb: "The session listens to a PC output, such as the Zoom call playing through headphones or speakers."
                    GlassCard {
                        title: "Capture"
                        Layout.fillWidth: true
                        Label {
                            text: (backend.profileName || "No candidate") + " · "
                                  + (backend.canStartSession ? (backend.preparationId > 0 ? "Preparation is ready." : "Question bank is ready.") : backend.preparationNotice)
                            color: backend.canStartSession ? Theme.good : Theme.danger
                            font.pixelSize: Theme.fontBody
                            font.bold: true
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                        Label {
                            text: "Only PC outputs are listed. Pick the output that plays the call. Microphones are not included."
                            color: Theme.muted
                            font.pixelSize: Theme.fontBody
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                        ComboBox {
                            id: outputPick
                            Layout.fillWidth: true
                            implicitHeight: Theme.controlHeight
                            font.pixelSize: Theme.fontBody
                            model: backend.audioDevices
                            onActivated: function(index) { backend.selectAudioDevice(currentText) }
                            function showSelected() {
                                for (let i = 0; i < backend.audioDevices.length; ++i) {
                                    if (backend.audioDevices[i] === backend.audioDevice) {
                                        currentIndex = i
                                        return
                                    }
                                }
                            }
                            Component.onCompleted: showSelected()
                            Connections {
                                target: backend
                                function onAudioDevicesChanged() { outputPick.showSelected() }
                            }
                        }
                        Label {
                            text: "Frames " + backend.audioFrameCount + (backend.speechDetected ? " · speech" : " · quiet")
                            color: backend.speechDetected ? Theme.good : Theme.muted
                            font.pixelSize: Theme.fontBody
                        }
                        Flow {
                            Layout.fillWidth: true
                            width: parent.width
                            spacing: 8
                            AppButton {
                                mark: backend.examplePlayback === "playing" ? "pause" : "play"
                                text: backend.examplePlayback === "playing" ? "Pause example WAV" : "Play example WAV"
                                onClicked: backend.toggleExampleWav()
                            }
                            AppButton {
                                text: backend.sessionOpen ? "Stop session" : "Start session"
                                onClicked: backend.sessionOpen ? backend.stopSession() : backend.startSession(true)
                            }
                        }
                        Timer {
                            interval: 3000
                            repeat: true
                            running: backend.page === "live"
                            onTriggered: backend.refreshAudioDevices()
                        }
                    }
                    GlassCard {
                        title: "Heard"
                        Layout.fillWidth: true
                        KaraokeLine { Layout.fillWidth: true }
                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: 8
                            radius: 4
                            color: Qt.rgba(1, 1, 1, 0.08)
                            Rectangle {
                                width: Math.min(parent.width, parent.width * Math.min(1, backend.audioLevel * 8))
                                height: parent.height
                                radius: 4
                                color: backend.speechDetected ? Theme.text : Theme.muted
                            }
                        }
                    }
                    GlassCard {
                        title: "Prepared answer"
                        Layout.fillWidth: true
                        Label {
                            text: backend.preparedAnswer.length ? backend.preparedAnswer : "Waiting for a question"
                            color: Theme.text
                            font.pixelSize: Theme.fontBody
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                    }
                }

                PageFrame {
                    title: "Settings"
                    blurb: "Choose where each task runs. A preset does not send a request and does not turn on billed API usage by itself."
                    GlassCard {
                        title: "Setup"
                        Layout.fillWidth: true
                        Label {
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            color: Theme.text
                            font.pixelSize: Theme.fontBody
                            text: (backend.profileId > 0 ? "Profile selected. " : "Create a candidate profile. ")
                                  + (backend.resumeId > 0 ? "Resume selected. " : "Upload a resume. ")
                                  + (backend.jobId > 0 ? "Job selected. " : "Save a job. ")
                                  + (backend.questions.length > 0 ? "Questions are indexed." : "Load the example interview or generate preparation.")
                        }
                        Label {
                            text: "Active preset: " + backend.preference("ai.preset", "custom")
                            color: Theme.muted
                            font.pixelSize: Theme.fontBody
                        }
                        Flow {
                            Layout.fillWidth: true
                            width: parent.width
                            spacing: 8
                            AppButton { text: "Hybrid"; onClicked: backend.applyAiPreset("hybrid") }
                            AppButton { text: "Local"; onClicked: backend.applyAiPreset("local") }
                            AppButton { text: "Prepared answers only"; onClicked: backend.applyAiPreset("prepared") }
                            AppButton { text: "OpenAI API"; onClicked: backend.applyAiPreset("openai") }
                            AppButton { text: "Custom"; onClicked: backend.applyAiPreset("custom") }
                        }
                    }
                    GlassCard {
                        title: "Task routing"
                        Layout.fillWidth: true
                        Label { text: "Preparation provider"; color: Theme.muted; font.pixelSize: Theme.fontSmall }
                        ComboBox {
                            id: prepProvider
                            Layout.fillWidth: true
                            implicitHeight: Theme.controlHeight
                            font.pixelSize: Theme.fontBody
                            model: ["chatgpt", "ollama", "openai", "none"]
                            Component.onCompleted: currentIndex = Math.max(0, model.indexOf(backend.preference("ai.preparation", "openai")))
                            onActivated: function(index) { backend.setPreference("ai.preparation", model[index]) }
                        }
                        Label { text: "Refinement provider"; color: Theme.muted; font.pixelSize: Theme.fontSmall }
                        ComboBox {
                            id: refineProvider
                            Layout.fillWidth: true
                            implicitHeight: Theme.controlHeight
                            font.pixelSize: Theme.fontBody
                            model: ["off", "chatgpt", "ollama", "openai"]
                            Component.onCompleted: currentIndex = Math.max(0, model.indexOf(backend.preference("ai.refinement", "off")))
                            onActivated: function(index) { backend.setPreference("ai.refinement", model[index]) }
                        }
                        Label { text: "Transcription"; color: Theme.muted; font.pixelSize: Theme.fontSmall }
                        ComboBox {
                            id: transcriptionProvider
                            Layout.fillWidth: true
                            implicitHeight: Theme.controlHeight
                            font.pixelSize: Theme.fontBody
                            model: ["whisper", "openai"]
                            Component.onCompleted: currentIndex = Math.max(0, model.indexOf(backend.preference("ai.transcription", "whisper")))
                            onActivated: function(index) { backend.setPreference("ai.transcription", model[index]) }
                        }
                        Label { text: "Embeddings"; color: Theme.muted; font.pixelSize: Theme.fontSmall }
                        ComboBox {
                            id: embeddingProvider
                            Layout.fillWidth: true
                            implicitHeight: Theme.controlHeight
                            font.pixelSize: Theme.fontBody
                            model: ["lexical", "ollama", "openai"]
                            Component.onCompleted: currentIndex = Math.max(0, model.indexOf(backend.preference("ai.embeddings", "lexical")))
                            onActivated: function(index) { backend.setPreference("ai.embeddings", model[index]) }
                        }
                        Label {
                            text: backend.retrievalMode
                            color: Theme.muted
                            font.pixelSize: Theme.fontBody
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                    }
                    GlassCard {
                        title: "Question matching"
                        Layout.fillWidth: true
                        Label {
                            text: "Meaning comes from nomic-embed-text, a local model that compares questions and does not write answers. These controls apply immediately to the last heard question. Tested defaults are word overlap 0.25, meaning 0.75, confirm at 0.80, and a gap of 0.05."
                            color: Theme.muted
                            font.pixelSize: Theme.fontBody
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                        Label {
                            text: backend.meaningStatus
                            color: Theme.text
                            font.pixelSize: Theme.fontBody
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                        Label { text: "Word overlap  " + wordSlider.value.toFixed(2); color: Theme.text; font.pixelSize: Theme.fontSmall }
                        Label {
                            text: "How much shared wording raises the score. Higher means the heard question has to use more of the same words. At 0, wording is ignored."
                            color: Theme.muted
                            font.pixelSize: Theme.fontSmall
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                        Slider {
                            id: wordSlider
                            Layout.fillWidth: true
                            from: 0
                            to: 1
                            stepSize: 0.01
                            Component.onCompleted: value = backend.matchLexical
                            onMoved: backend.setMatchTuning(value, meaningSlider.value, confirmSlider.value, gapSlider.value)
                        }
                        Label { text: "Meaning  " + meaningSlider.value.toFixed(2); color: Theme.text; font.pixelSize: Theme.fontSmall }
                        Label {
                            text: "How much the embedding model’s reading counts. Higher lets a reworded question match. At 0, meaning is ignored."
                            color: Theme.muted
                            font.pixelSize: Theme.fontSmall
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                        Slider {
                            id: meaningSlider
                            Layout.fillWidth: true
                            from: 0
                            to: 1
                            stepSize: 0.01
                            Component.onCompleted: value = backend.matchSemantic
                            onMoved: backend.setMatchTuning(wordSlider.value, value, confirmSlider.value, gapSlider.value)
                        }
                        Label { text: "Confirm at  " + confirmSlider.value.toFixed(2); color: Theme.text; font.pixelSize: Theme.fontSmall }
                        Label {
                            text: "The score required before a bank question is accepted. Higher waits for a closer match."
                            color: Theme.muted
                            font.pixelSize: Theme.fontSmall
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                        Slider {
                            id: confirmSlider
                            Layout.fillWidth: true
                            from: 0
                            to: 1
                            stepSize: 0.01
                            Component.onCompleted: value = backend.matchConfirm
                            onMoved: backend.setMatchTuning(wordSlider.value, meaningSlider.value, value, gapSlider.value)
                        }
                        Label { text: "Gap to the next question  " + gapSlider.value.toFixed(2); color: Theme.text; font.pixelSize: Theme.fontSmall }
                        Label {
                            text: "How far the best question must lead the runner-up. Higher leaves a close pair unmatched."
                            color: Theme.muted
                            font.pixelSize: Theme.fontSmall
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                        Slider {
                            id: gapSlider
                            Layout.fillWidth: true
                            from: 0
                            to: 0.4
                            stepSize: 0.01
                            Component.onCompleted: value = backend.matchGap
                            onMoved: backend.setMatchTuning(wordSlider.value, meaningSlider.value, confirmSlider.value, value)
                        }
                        Connections {
                            target: backend
                            function onSettingsChanged() {
                                if (!wordSlider.pressed)
                                    wordSlider.value = backend.matchLexical
                                if (!meaningSlider.pressed)
                                    meaningSlider.value = backend.matchSemantic
                                if (!confirmSlider.pressed)
                                    confirmSlider.value = backend.matchConfirm
                                if (!gapSlider.pressed)
                                    gapSlider.value = backend.matchGap
                            }
                        }
                        AppButton {
                            text: "Tested defaults"
                            onClicked: backend.setMatchTuning(0.25, 0.75, 0.80, 0.05)
                        }
                    }
                    GlassCard {
                        title: "ChatGPT"
                        Layout.fillWidth: true
                        Label {
                            text: "Sign in uses the public dynamic client flow in a browser. Tokens stay in the secret service. A failed plan call does not fall back to a billed API key."
                            color: Theme.muted
                            font.pixelSize: Theme.fontBody
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                        Label { text: backend.chatgptStatus; color: window.problemColor(backend.chatgptStatus); font.pixelSize: Theme.fontBody; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                        Flow {
                            Layout.fillWidth: true
                            width: parent.width
                            spacing: 8
                            AppButton { text: "Sign in with ChatGPT"; onClicked: backend.signInWithChatGpt() }
                            AppButton { text: "Disconnect"; onClicked: backend.disconnectChatGpt() }
                            AppButton { text: "Refresh models"; onClicked: backend.refreshChatGptModels() }
                            AppButton { text: "Test inference"; onClicked: backend.testChatGptInference() }
                        }
                        ComboBox {
                            Layout.fillWidth: true
                            implicitHeight: Theme.controlHeight
                            font.pixelSize: Theme.fontBody
                            model: backend.chatgptModels
                            textRole: "name"
                            valueRole: "slug"
                            currentIndex: model.length ? indexOfValue(backend.preference("chatgpt.model", "")) : -1
                            displayText: currentIndex < 0 ? "Select a ChatGPT model" : currentText
                            onActivated: backend.setPreference("chatgpt.model", currentValue)
                        }
                    }
                    GlassCard {
                        title: "Ollama"
                        Layout.fillWidth: true
                        Label {
                            text: "Install Ollama yourself. This app does not install it or download a model until you ask."
                            color: Theme.muted
                            font.pixelSize: Theme.fontBody
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                        Label { text: backend.ollamaStatus; color: window.problemColor(backend.ollamaStatus); font.pixelSize: Theme.fontBody; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                        TextField {
                            id: ollamaUrlField
                            Layout.fillWidth: true
                            implicitHeight: Theme.controlHeight
                            font.pixelSize: Theme.fontBody
                            placeholderText: "http://127.0.0.1:11434"
                            Component.onCompleted: text = backend.preference("ollama.baseUrl", "http://127.0.0.1:11434")
                            onEditingFinished: backend.setPreference("ollama.baseUrl", text)
                        }
                        Flow {
                            Layout.fillWidth: true
                            width: parent.width
                            spacing: 8
                            AppButton { text: "Detect Ollama"; onClicked: backend.detectOllama() }
                            AppButton { text: "Install instructions"; onClicked: Qt.openUrlExternally("https://ollama.com/download") }
                            AppButton { text: "Test generation"; onClicked: backend.testOllamaGeneration() }
                            AppButton { text: "Test embedding"; onClicked: backend.testOllamaEmbedding() }
                        }
                        Label {
                            text: "Installed models. The label shows the parameter count and the size Ollama reports."
                            color: Theme.muted
                            font.pixelSize: Theme.fontBody
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                        ComboBox {
                            id: ollamaModelPick
                            Layout.fillWidth: true
                            implicitHeight: Theme.controlHeight
                            font.pixelSize: Theme.fontBody
                            model: backend.ollamaModels
                            textRole: "label"
                            onActivated: function(index) {
                                const row = backend.ollamaModels[index]
                                if (!row)
                                    return
                                if (String(row.name).indexOf("embed") >= 0)
                                    backend.useOllamaOffer(row.name, "embed")
                                else
                                    backend.useOllamaOffer(row.name, "chat")
                            }
                        }
                        Label {
                            text: "These are the models you can download and then switch to. Sizes are the published Ollama library sizes."
                            color: Theme.muted
                            font.pixelSize: Theme.fontBody
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                        Repeater {
                            model: backend.ollamaOffers
                            delegate: ColumnLayout {
                                required property var modelData
                                Layout.fillWidth: true
                                width: parent.width
                                spacing: 4
                                Label {
                                    text: modelData.name + "  ·  " + modelData.parameters + " (parameters)  ·  " + modelData.size + " (download)"
                                  + (modelData.role === "embed" ? "  ·  embeddings" : "  ·  answers")
                            color: modelData.active ? Theme.good : Theme.text
                            font.pixelSize: Theme.fontBody
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                        Flow {
                            Layout.fillWidth: true
                            width: parent.width
                            spacing: 8
                            AppButton { text: "Open link"; onClicked: Qt.openUrlExternally(modelData.url) }
                            AppButton {
                                text: modelData.installed ? "Downloaded" : "Download"
                                enabled: !modelData.installed
                                onClicked: window.ask("Download Ollama model", "Ask the local Ollama server to download " + modelData.name + " (" + modelData.parameters + " parameters, " + modelData.size + " download)?", "Download", function() { backend.pullOllamaModel(modelData.name) })
                            }
                            AppButton {
                                text: modelData.active ? "Active" : "Use"
                                prominent: modelData.active
                                enabled: modelData.installed
                                onClicked: if (!modelData.active) backend.useOllamaOffer(modelData.name, modelData.role)
                            }
                        }
                            }
                        }
                    }
                    GlassCard {
                        title: "Question bank"
                        Layout.fillWidth: true
                        Label {
                            text: "A JSON array of universal questions. Refresh replaces the bank with the file and leaves job-specific preparation unchanged."
                            color: Theme.muted
                            font.pixelSize: Theme.fontBody
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                        TextField {
                            Layout.fillWidth: true
                            implicitHeight: Theme.controlHeight
                            font.pixelSize: Theme.fontBody
                            text: backend.questionBankPath
                            onEditingFinished: backend.setQuestionBankPath(text)
                        }
                        Flow {
                            Layout.fillWidth: true
                            width: parent.width
                            spacing: 8
                            AppButton { text: "Choose JSON file"; onClicked: backend.chooseQuestionBankFile() }
                            AppButton { text: "Refresh"; onClicked: backend.refreshQuestionBank() }
                        }
                        Label {
                            text: backend.questionBankCount + " questions in the bank"
                            color: backend.questionBankCount > 0 ? Theme.good : Theme.warn
                            font.pixelSize: Theme.fontBody
                        }
                    }
                    GlassCard {
                        title: "Whisper"
                        Layout.fillWidth: true
                        Label {
                            text: "Whisper runs on the CPU in this build. Each row is an English model. The first size is the parameter count. The second is the download size. Open link goes to the model page."
                            color: Theme.muted
                            font.pixelSize: Theme.fontBody
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                        Label { text: backend.whisperStatus; color: window.problemColor(backend.whisperStatus); font.pixelSize: Theme.fontBody; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                        Repeater {
                            model: backend.whisperOffers
                            delegate: ColumnLayout {
                                required property var modelData
                                Layout.fillWidth: true
                                width: parent.width
                                spacing: 4
                                Label {
                                    text: modelData.name + "  ·  " + modelData.parameters + " (parameters)  ·  " + modelData.size + " (download)"
                                    color: modelData.active ? Theme.good : Theme.text
                                    font.pixelSize: Theme.fontBody
                                    wrapMode: Text.WordWrap
                                    Layout.fillWidth: true
                                }
                                Flow {
                                    Layout.fillWidth: true
                                    width: parent.width
                                    spacing: 8
                                    AppButton { text: "Open link"; onClicked: Qt.openUrlExternally(modelData.url) }
                                    AppButton {
                                        text: modelData.installed ? "Downloaded" : "Download"
                                        enabled: !modelData.installed
                                        onClicked: window.ask("Download Whisper model", "Download ggml-" + modelData.name + ".bin (" + modelData.parameters + " parameters, " + modelData.size + " download)?", "Download", function() { backend.downloadWhisperModel(modelData.name) })
                                    }
                                    AppButton {
                                        text: modelData.active ? "Active" : "Use"
                                        prominent: modelData.active
                                        enabled: modelData.installed
                                        onClicked: if (!modelData.active) backend.useWhisperOffer(modelData.name)
                                    }
                                }
                            }
                        }
                        AppButton { text: "Choose a model file"; onClicked: backend.chooseWhisperFile() }
                    }
                    GlassCard {
                        title: "OpenAI API key"
                        Layout.fillWidth: true
                        Label {
                            text: "This key is billed separately from a ChatGPT subscription. It is used only when a task is set to the OpenAI API."
                            color: Theme.muted
                            font.pixelSize: Theme.fontBody
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                        TextField {
                            id: apiKey
                            placeholderText: "OpenAI API key"
                            echoMode: TextInput.Password
                            Layout.fillWidth: true
                            implicitHeight: Theme.controlHeight
                            font.pixelSize: Theme.fontBody
                        }
                        Flow {
                            Layout.fillWidth: true
                            width: parent.width
                            spacing: 8
                            AppButton { text: "Save in secret storage"; onClicked: backend.saveApiKey(apiKey.text, false) }
                            AppButton { text: "Session only"; onClicked: backend.saveApiKey(apiKey.text, true) }
                            AppButton { text: "Test connection"; onClicked: backend.testApiConnection() }
                        }
                        Label { text: backend.apiKeyState; color: window.problemColor(backend.apiKeyState); font.pixelSize: Theme.fontBody; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                        TextField {
                            Layout.fillWidth: true
                            implicitHeight: Theme.controlHeight
                            font.pixelSize: Theme.fontBody
                            placeholderText: "Speaking style"
                            text: backend.preference("style", "Concise, specific, and spoken naturally.")
                            onEditingFinished: backend.setPreference("style", text)
                        }
                        CheckBox {
                            text: "Retain transcripts after the session (off by default)"
                            font.pixelSize: Theme.fontBody
                            checked: backend.preference("retainTranscript", "0") === "1"
                            onToggled: backend.setPreference("retainTranscript", checked ? "1" : "0")
                        }
                    }
                }

                PageFrame {
                    title: "Diagnostics"
                    blurb: "Each row is one fact. Scores are listed separately from provider status."
                    GlassCard {
                        title: "Session"
                        Layout.fillWidth: true
                        DiagRow { label: "Platform"; value: backend.platform }
                        DiagRow { label: "Layer shell"; value: backend.layerShellAvailable ? "Likely available" : "Not attached" }
                        DiagRow { label: "Session"; value: backend.sessionState; valueColor: window.stateColor(backend.sessionState) }
                        DiagRow { label: "Workspace"; value: "Profile " + backend.profileId + " · Resume " + backend.resumeId + " · Job " + backend.jobId + " · Preparation " + backend.preparationId }
                        DiagRow { label: "Example recording"; value: backend.exampleRecordingPath() || "Not found beside the application" }
                        DiagRow { label: "Recorded estimate"; value: "$" + backend.estimatedSpend.toFixed(4) }
                    }
                    GlassCard {
                        title: "Audio"
                        Layout.fillWidth: true
                        DiagRow { label: "Devices"; value: String(backend.audioDevices.length) }
                        DiagRow { label: "Frames"; value: String(backend.audioFrameCount) }
                        DiagRow { label: "Input"; value: backend.speechDetected ? "Speech" : "Quiet" }
                        DiagRow { label: "Transcript"; value: backend.transcript }
                    }
                    GlassCard {
                        title: "Match"
                        Layout.fillWidth: true
                        DiagRow { label: "Reason"; value: backend.matchReason; valueColor: window.problemColor(backend.matchReason) }
                        DiagRow { label: "Confidence"; value: backend.matchConfidence.toFixed(2) }
                        DiagRow { label: "Trace"; value: backend.retrievalTrace }
                        DiagRow { label: "Retrieval"; value: backend.retrievalMode }
                    }
                    GlassCard {
                        title: "Providers"
                        Layout.fillWidth: true
                        DiagRow { label: "ChatGPT"; value: backend.chatgptStatus; valueColor: window.problemColor(backend.chatgptStatus) }
                        DiagRow { label: "Ollama"; value: backend.ollamaStatus; valueColor: window.problemColor(backend.ollamaStatus) }
                        DiagRow { label: "Whisper"; value: backend.whisperStatus; valueColor: window.problemColor(backend.whisperStatus) }
                    }
                    GlassCard {
                        title: "Notes"
                        Layout.fillWidth: true
                        DiagRow { label: "Scores"; value: "Lexical scores are overlap plus a hash embedding. They are not calibrated probabilities." }
                        DiagRow { label: "Windows"; value: "Windows audio, overlay, and credential behavior have not been executed on Windows." }
                        DiagRow { label: "PDF preview"; value: "Page preview uses pdftocairo when it is installed. Qt PDF is not linked." }
                        DiagRow { label: "Transcripts"; value: "Transcripts are not stored unless retention is turned on." }
                    }
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 96
            color: Qt.rgba(0.12, 0.14, 0.19, 0.82)
            border.width: 1
            border.color: Qt.rgba(1, 1, 1, 0.22)
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: Theme.pagePad
                anchors.rightMargin: Theme.pagePad
                anchors.topMargin: 14
                anchors.bottomMargin: 14
                spacing: 14
                Rectangle {
                    Layout.preferredWidth: 4
                    Layout.fillHeight: true
                    radius: 2
                    color: Qt.rgba(1, 1, 1, 0.55)
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.maximumWidth: 720
                    spacing: 4
                    Label {
                        text: "Status"
                        color: Theme.text
                        font.pixelSize: Theme.fontSection
                        font.bold: true
                    }
                    Label {
                        text: backend.status.length ? backend.status : "Ready"
                        color: window.levelColor(backend.status.length ? backend.statusLevel : "info")
                        font.pixelSize: Theme.fontBody
                        wrapMode: Text.WordWrap
                        maximumLineCount: 2
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                }
                AppButton {
                    visible: backend.canUndoDelete
                    text: "Undo"
                    onClicked: backend.undoDeleteTalkTrack()
                }
            }
        }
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
            TextField {
                id: newProfileName
                placeholderText: "Profile name"
                Layout.preferredWidth: 320
                implicitHeight: Theme.controlHeight
                font.pixelSize: Theme.fontBody
            }
        }
        footer: DialogButtonBox {
            AppButton { text: "Cancel"; DialogButtonBox.buttonRole: DialogButtonBox.RejectRole; onClicked: createDialog.close() }
            AppButton {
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
            TextField {
                id: renameField
                Layout.preferredWidth: 320
                implicitHeight: Theme.controlHeight
                font.pixelSize: Theme.fontBody
            }
        }
        footer: DialogButtonBox {
            AppButton { text: "Cancel"; DialogButtonBox.buttonRole: DialogButtonBox.RejectRole; onClicked: renameDialog.close() }
            AppButton {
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
            spacing: 8
            TextField { id: jobUrlField; placeholderText: "Public job URL (optional)"; Layout.fillWidth: true; implicitHeight: Theme.controlHeight; font.pixelSize: Theme.fontBody }
            TextField { id: jobCompanyField; placeholderText: "Company"; Layout.fillWidth: true; implicitHeight: Theme.controlHeight; font.pixelSize: Theme.fontBody }
            TextField { id: jobTitleField; placeholderText: "Position"; Layout.fillWidth: true; implicitHeight: Theme.controlHeight; font.pixelSize: Theme.fontBody }
            TextField { id: jobLocationField; placeholderText: "Location"; Layout.fillWidth: true; implicitHeight: Theme.controlHeight; font.pixelSize: Theme.fontBody }
            TextArea { id: jobBodyField; placeholderText: "Paste the job description"; Layout.fillWidth: true; Layout.preferredHeight: 140; wrapMode: TextArea.Wrap; font.pixelSize: Theme.fontBody }
        }
        footer: DialogButtonBox {
            AppButton { text: "Cancel"; DialogButtonBox.buttonRole: DialogButtonBox.RejectRole; onClicked: jobDialog.close() }
            AppButton { text: "Fetch URL"; onClicked: backend.fetchJob(jobUrlField.text) }
            AppButton {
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
        width: Math.min(560, window.width - 48)
        padding: 20
        standardButtons: Dialog.NoButton
        Label { id: confirmTitle; visible: false }
        contentItem: Label {
            id: confirmBody
            wrapMode: Text.Wrap
            width: confirmDialog.availableWidth
            color: Theme.text
            font.pixelSize: Theme.fontBody
        }
        footer: DialogButtonBox {
            padding: 8
            spacing: 8
            AppButton { text: "Cancel"; DialogButtonBox.buttonRole: DialogButtonBox.RejectRole; onClicked: confirmDialog.close() }
            AppButton {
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
