import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Shapes
import Superday

ApplicationWindow {
    id: window
    width: 1180
    height: 760
    minimumWidth: 760
    minimumHeight: 540
    visible: true
    onClosing: function(event) {
        if (backend.history.active || backend.history.finishing) {
            event.accepted=false
            window.ask("Quit before the transcript is finished?",
                       "Already saved text will stay on this device. Any unprocessed speech will be lost. To finish, stop the session and keep Superday open.",
                       "Quit and discard unsaved speech", function() {
                           if (backend.sessionOpen) backend.stopSession()
                           Qt.quit()
                       })
            return
        }
        if (backend.sessionOpen) backend.stopSession()
        Qt.quit()
    }
    Connections {
        target: backend.tracker
        function onReminder() { followUpReminder.open() }
    }
    Popup {
        id: followUpReminder
        parent: Overlay.overlay
        x: parent.width - width - 20
        y: 66
        padding: 15
        background: Rectangle { color: Theme.panel; radius: 10; border.color: Theme.accent }
        RowLayout {
            Label { text: "Reminder due"; color: Theme.text }
            AppButton {
                text: "Review"
                prominent: true
                onClicked: {
                    followUpReminder.close()
                    backend.page="dashboard"
                    Qt.callLater(function(){ if (dashboardHost.item) dashboardHost.item.reviewDue() })
                }
            }
            AppButton { text: "Later"; onClicked: followUpReminder.close() }
        }
    }
    title: "Superday"
    color: Theme.bg

    palette.button: Theme.panelAlt
    palette.buttonText: Theme.text
    palette.highlightedText: Theme.ink
    palette.text: Theme.text
    palette.window: Theme.bg
    palette.windowText: Theme.text
    palette.base: Theme.panel
    palette.highlight: Theme.accent
    palette.mid: Theme.line
    palette.dark: Theme.line
    palette.light: Theme.line
    palette.placeholderText: Theme.muted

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
        if (s.includes("not loaded yet") || s.includes("opening the selected audio source") || s.includes("can take a moment"))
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

    readonly property var sections: [
        { label: "Workspace", page: "dashboard", glyph: "M2 2 H6 V6 H2 Z M10 2 H14 V6 H10 Z M2 10 H6 V14 H2 Z M10 10 H14 V14 H10 Z" },
        { label: "Talk Track", page: "talk", glyph: "M3 2 H13 Q14 2 14 3 V10 Q14 11 13 11 H7 L3 14 V11 H2 V3 Q2 2 3 2 Z M5 5 H11 M5 8 H9" },
        { label: "Live session", page: "live", glyph: "M6 4 A2 2 0 0 1 10 4 V8 A2 2 0 0 1 6 8 Z M3.5 7.5 V8 A4.5 4.5 0 0 0 12.5 8 V7.5 M8 12.5 V15" },
        { label: "Settings", page: "settings", glyph: "M2 4 H5 M8 4 H14 M2 8 H9 M12 8 H14 M2 12 H3 M6 12 H14 M5 2 V6 M11 6 V10 M5 10 V14" }
    ]
    readonly property var workspaceTabs: [
        { label: "Overview", page: "dashboard" },
        { label: "Candidate & resume", page: "profile" },
        { label: "Opportunities", page: "jobs" },
        { label: "Notes & setup", page: "preparation" }
    ]
    readonly property var answerTabs: [
        { label: "Talk Track", page: "talk" },
        { label: "Question Bank", page: "library" }
    ]
    readonly property var settingsTabs: ["Routing", "ChatGPT", "Ollama", "Transcription", "Question bank", "API & privacy", "Google", "Diagnostics", "Development"]
    readonly property var pages: ["dashboard", "profile", "jobs", "preparation", "talk", "library", "live",
                                  "routing", "chatgpt", "ollama", "transcription", "matching", "privacy", "google", "diagnostics", "development"]
    readonly property int diagnosticsIndex: settingsTabs.indexOf("Diagnostics")
    readonly property string section: backend.page === "live" ? "live"
        : backend.page === "settings" || backend.page === "diagnostics" ? "settings"
        : backend.page === "talk" || backend.page === "library" ? "talk" : "dashboard"
    property int settingsIndex: 0
    readonly property string visiblePage: section === "settings" ? pages[7 + settingsIndex] : backend.page
    readonly property var downloadStatus: backend.modelDownload

    function switchSection(page) {
        if (page === "dashboard" && dashboardHost.item && dashboardHost.item.toCalendar)
            dashboardHost.item.toCalendar()
        if (page === "settings" && settingsIndex === diagnosticsIndex)
            backend.page = "diagnostics"
        else
            backend.page = page
    }

    function switchSetting(index) {
        settingsIndex = index
        backend.page = index === diagnosticsIndex ? "diagnostics" : "settings"
    }

    onVisiblePageChanged: {
        if (visiblePage === "ollama")
            backend.detectOllama()
        else if (visiblePage === "live")
            backend.refreshAudioDevices()
    }

    Connections {
        target: backend
        function onPageChanged() {
            if (backend.page === "diagnostics")
                window.settingsIndex = window.diagnosticsIndex
        }
    }

    component OverviewCard: GlassCard {
        id: tile
        property string detail
        property string action
        signal activated
        Layout.fillWidth: true
        Layout.fillHeight: true
        Label {
            text: tile.detail
            textFormat: Text.PlainText
            font.pixelSize: Theme.fontSection
            font.weight: Font.DemiBold
            color: Theme.text
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }
        AppButton { text: tile.action; onClicked: tile.activated() }
    }

    component PageHost: Loader {
        property bool visited: false
        StackLayout.onIsCurrentItemChanged: if (StackLayout.isCurrentItem) visited = true
        active: visited || StackLayout.isCurrentItem
        Layout.fillWidth: true
        Layout.fillHeight: true
    }

    component SectionTab: AppButton {
        id: sectionTab
        required property string glyph
        readonly property color ink: selected ? Theme.accent : Theme.text
        contentItem: Item {
            implicitWidth: iconLabel.implicitWidth
            implicitHeight: iconLabel.implicitHeight
            Row {
                id: iconLabel
                anchors.centerIn: parent
                spacing: 6
                Shape {
                    width: 16
                    height: 16
                    anchors.verticalCenter: parent.verticalCenter
                    ShapePath {
                        fillColor: "transparent"
                        strokeColor: sectionTab.ink
                        strokeWidth: 1.35
                        capStyle: ShapePath.RoundCap
                        joinStyle: ShapePath.RoundJoin
                        PathSvg { path: sectionTab.glyph }
                    }
                }
                Text {
                    text: sectionTab.text
                    textFormat: Text.PlainText
                    color: sectionTab.ink
                    font: sectionTab.font
                    anchors.verticalCenter: parent.verticalCenter
                }
            }
        }
    }

    component ModelDownloadButton: AppButton {
        required property string downloadKey
        required property bool installed
        downloading: backend.activeModelDownloads.includes(downloadKey)
        text: downloading ? "Downloading" : installed ? "Downloaded" : "Download"
        enabled: !installed && !downloading
        implicitWidth: Math.max(112, contentItem.implicitWidth + leftPadding + rightPadding)
    }

    header: Rectangle {
        implicitHeight: 62
        color: Theme.surface
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.line }
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: Theme.pagePad
            anchors.rightMargin: Theme.pagePad
            spacing: 14
            Rectangle {
                implicitWidth: 28
                implicitHeight: 28
                radius: 8
                color: Theme.accent
                Rectangle {
                    anchors.centerIn: parent
                    width: 12
                    height: 12
                    radius: 3
                    rotation: 45
                    color: Theme.ink
                }
            }
            Label {
                text: "Superday"
                color: Theme.text
                font.pixelSize: 16
                font.weight: Font.DemiBold
            }
            Item { Layout.fillWidth: true }
            Repeater {
                model: window.sections
                SectionTab {
                    required property var modelData
                    objectName: "sectionTab-" + modelData.page
                    glyph: modelData.glyph
                    text: modelData.label
                    selected: window.section === modelData.page
                    quiet: true
                    onClicked: window.switchSection(modelData.page)
                }
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: visible ? navItems.implicitHeight + 18 : 0
            visible: window.section !== "live"
            color: Theme.surface
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.line }
            Flow {
                id: navItems
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.topMargin: 8
                anchors.leftMargin: Theme.pagePad
                anchors.rightMargin: Theme.pagePad
                spacing: 6
                Repeater {
                    model: window.section === "settings" ? window.settingsTabs
                         : window.section === "talk" ? window.answerTabs : window.workspaceTabs
                    AppButton {
                        required property var modelData
                        required property int index
                        text: window.section === "settings" ? modelData : modelData.label
                        selected: window.section === "settings" ? window.settingsIndex === index : backend.page === modelData.page
                        quiet: true
                        font.pixelSize: Theme.fontSmall
                        onClicked: {
                            if (window.section === "settings")
                                window.switchSetting(index)
                            else
                                window.switchSection(modelData.page)
                        }
                    }
                }
            }
        }

        StackLayout {
            objectName: "mainPages"
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: Math.max(0, window.pages.indexOf(window.visiblePage))

            PageHost {
                id: dashboardHost
                sourceComponent: backend.profileId ? trackedDashboard : setupDashboard
                Component {
                    id: trackedDashboard
                    OpportunityDashboard {
                        onGoogleSettingsRequested: window.switchSetting(window.settingsTabs.indexOf("Google"))
                        onAddRole: jobDialog.open()
                        onEditRole: jobDialog.editSelected()
                        onDeleteRequested: function(id, roundName, sessionCount) {
                            window.ask("Delete interview", "Delete " + roundName + " and its " + sessionCount
                                       + " linked session(s), including transcripts, corrections, debriefs, saved takeaways, tasks, notes, contacts, drafts and reminders? Backups and exported files will remain.",
                                       "Delete interview", function() { backend.tracker.deleteMeeting(id) })
                        }
                    }
                }
                Component {
                    id: setupDashboard
                    PageFrame {
                        title: "Workspace overview"

                        GlassCard {
                            Layout.fillWidth: true
                            highlighted: true
                            Label {
                                text: backend.sessionOpen ? "Session in progress" : "Start a live session"
                                textFormat: Text.PlainText
                                font.pixelSize: Theme.fontTitle
                                font.weight: Font.DemiBold
                                Layout.fillWidth: true
                                wrapMode: Text.Wrap
                            }
                            Label {
                                text: "You can start without a profile or resume. Add them later for personalized answers and interview tracking."
                                color: Theme.muted
                                font.pixelSize: Theme.fontBody
                                Layout.fillWidth: true
                                wrapMode: Text.WordWrap
                            }
                            Flow {
                                Layout.fillWidth: true
                                spacing: 10
                                AppButton {
                                    text: backend.sessionOpen ? "Return to session" : "Open live session"
                                    prominent: true
                                    onClicked: backend.page = "live"
                                }
                                AppButton { text: "Create profile"; onClicked: createDialog.open() }
                                AppButton { text: "Get question banks"; onClicked: window.switchSetting(4) }
                                AppButton {
                                    text: "Load example interview"
                                    visible: !backend.sessionOpen
                                    onClicked: backend.loadExampleInterview()
                                }
                            }
                        }

                        GridLayout {
                            columns: width < 690 ? 1 : 3
                            uniformCellWidths: true
                            columnSpacing: Theme.sectionGap
                            rowSpacing: Theme.sectionGap
                            Layout.fillWidth: true
                            OverviewCard {
                                title: "Candidate"
                                detail: backend.profileName || "No profile selected"
                                action: "Manage profiles"
                                onActivated: backend.page = "profile"
                            }
                            OverviewCard {
                                title: "Resume"
                                detail: backend.resumeName || "No active resume"
                                action: "Manage resumes"
                                onActivated: backend.page = "profile"
                            }
                            OverviewCard {
                                title: "Opportunity"
                                detail: backend.jobTitle || "No opportunity selected"
                                action: "Manage opportunities"
                                onActivated: backend.page = "jobs"
                            }
                        }
                        GridLayout {
                            columns: width < 550 ? 1 : 2
                            uniformCellWidths: true
                            columnSpacing: Theme.sectionGap
                            rowSpacing: Theme.sectionGap
                            Layout.fillWidth: true
                            OverviewCard {
                                title: "Talk Track"
                                detail: backend.preparationId ? "Answers for this candidate and role" : "Build and practice your own answers"
                                action: "Open Talk Track"
                                onActivated: backend.page = "talk"
                            }
                            OverviewCard {
                                title: "Question Bank"
                                detail: backend.questionBankCount + " imported questions"
                                action: "Browse Question Bank"
                                onActivated: backend.page = "library"
                            }
                        }
                    }
                }
            }

            PageHost {
                enabled: !backend.sessionOpen
                sourceComponent: Component {
                    PageFrame {
                        title: "Candidate profile"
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
                                    onClicked: window.ask("Delete profile", "Delete " + (backend.profileName || "this profile") + " and all associated resumes, applications, interviews, transcripts, notes, calendar entries, reminders and drafts? Job opportunities and Google events stay in place.", "Delete", function() { backend.deleteProfile() })
                                }
                            }
                        }
                        GridLayout {
                            Layout.fillWidth: true
                            columns: width >= 780 ? 2 : 1
                            columnSpacing: Theme.sectionGap
                            rowSpacing: Theme.sectionGap
                            GlassCard {
                                title: "Resume versions"
                                fill: true
                                Layout.fillWidth: true
                                Layout.preferredWidth: 300
                                Layout.minimumWidth: 0
                                Layout.preferredHeight: 350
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
                                                Layout.fillWidth: true
                                                contentItem: Text {
                                                    text: parent.text
                                                    leftPadding: parent.indicator.width + parent.spacing
                                                    elide: Text.ElideRight
                                                    color: Theme.text
                                                    verticalAlignment: Text.AlignVCenter
                                                    font: parent.font
                                                }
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
                                id: resumePreview
                                objectName: "resumePreview"
                                title: "Resume preview"
                                fill: true
                                clip: true
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                Layout.preferredWidth: 600
                                Layout.preferredHeight: 350
                                property bool showText: false
                                readonly property double selectedResume: backend.resumeId
                                readonly property bool pdfVisible: backend.previewKind === "pdf" && !showText
                                readonly property bool textVisible: backend.extractedText.length > 0
                                    && (showText || backend.previewKind === "text" || backend.previewKind === "missing")
                                onSelectedResumeChanged: {
                                    showText = false
                                    if (previewView)
                                        previewView.resetView()
                                }

                                Flow {
                                    Layout.fillWidth: true
                                    spacing: 6
                                    AppButton {
                                        text: "Pages"
                                        visible: backend.previewKind === "pdf"
                                        selected: !resumePreview.showText
                                        quiet: true
                                        onClicked: {
                                            resumePreview.showText = false
                                            previewView.resetView()
                                        }
                                    }
                                    AppButton {
                                        text: "Extracted text"
                                        visible: backend.previewKind !== "text"
                                        enabled: backend.extractedText.length > 0
                                        selected: resumePreview.textVisible
                                        quiet: true
                                        onClicked: {
                                            resumePreview.showText = true
                                            previewView.resetView()
                                        }
                                    }
                                    AppButton {
                                        text: "Fit width"
                                        visible: resumePreview.pdfVisible
                                        onClicked: previewView.resetView()
                                    }
                                    AppButton {
                                        text: "−"
                                        visible: resumePreview.pdfVisible
                                        Accessible.name: "Zoom out"
                                        onClicked: previewView.zoomBy(1 / 1.2)
                                    }
                                    AppButton {
                                        text: "+"
                                        visible: resumePreview.pdfVisible
                                        Accessible.name: "Zoom in"
                                        onClicked: previewView.zoomBy(1.2)
                                    }
                                }

                                Label {
                                    visible: !resumePreview.pdfVisible && !resumePreview.textVisible
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                    wrapMode: Text.Wrap
                                    color: Theme.muted
                                    text: backend.resumeId === 0 ? "Select a resume to preview it."
                                        : backend.previewKind === "rendering" ? "Rendering pages…"
                                        : "This resume has no preview available."
                                }

                                Flickable {
                                    id: previewView
                                    objectName: "resumeViewport"
                                    property real zoom: 1
                                    function resetView() {
                                        zoom = 1
                                        contentX = 0
                                        contentY = 0
                                    }
                                    function zoomBy(factor) {
                                        zoom = Math.max(0.4, Math.min(3, zoom * factor))
                                        returnToBounds()
                                    }

                                    visible: resumePreview.pdfVisible || resumePreview.textVisible
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                    clip: true
                                    boundsBehavior: Flickable.StopAtBounds
                                    contentWidth: resumePreview.pdfVisible ? Math.max(width, pageColumn.width) : width
                                    contentHeight: resumePreview.pdfVisible ? pageColumn.implicitHeight : textPreview.implicitHeight
                                    ScrollBar.vertical: ScrollBar {}
                                    ScrollBar.horizontal: ScrollBar {
                                        policy: resumePreview.pdfVisible ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff
                                    }

                                    TextEdit {
                                        id: textPreview
                                        visible: resumePreview.textVisible
                                        width: Math.max(0, previewView.width - 12)
                                        text: backend.extractedText
                                        color: Theme.text
                                        font.pixelSize: Theme.fontBody
                                        readOnly: true
                                        selectByMouse: true
                                        wrapMode: TextEdit.Wrap
                                        textFormat: TextEdit.PlainText
                                    }
                                    Column {
                                        id: pageColumn
                                        visible: resumePreview.pdfVisible
                                        width: Math.max(0, previewView.width - 12) * previewView.zoom
                                        spacing: 12
                                        Repeater {
                                            model: resumePreview.pdfVisible ? backend.previewPages : []
                                            Image {
                                                required property string modelData
                                                source: modelData
                                                asynchronous: true
                                                width: pageColumn.width
                                                height: sourceSize.width > 0 ? width * sourceSize.height / sourceSize.width : 0
                                                fillMode: Image.PreserveAspectFit
                                            }
                                        }
                                    }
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
                }
            }

            PageHost {
                enabled: !backend.sessionOpen
                sourceComponent: Component {
                    PageFrame {
                        title: "Job opportunities"
                        blurb: "Jobs are a shared library. Saving one does not require an AI provider."
                        GlassCard {
                            title: "Library"
                            Layout.fillWidth: true
                            Flow {
                                Layout.fillWidth: true
                                width: parent.width
                                spacing: 8
                                AppButton { text: "Add job opportunity"; onClicked: jobDialog.open() }
                                AppButton { text: "Edit role"; enabled: !!backend.jobId; onClicked: jobDialog.editSelected() }
                                AppButton {
                                    text: backend.tracker.view.current?.id ? "View application" : "Track application"
                                    enabled: backend.jobId > 0 && backend.profileId > 0 && !backend.sessionOpen
                                    onClicked: backend.tracker.view.current?.id ? backend.page="dashboard" : backend.tracker.track()
                                }
                                AppButton { text: "Open posting"; enabled: backend.jobId > 0; onClicked: backend.openJobUrl() }
                                AppButton {
                                    text: "Delete"
                                    enabled: backend.jobId > 0
                                    onClicked: window.ask("Delete job", "Delete the selected role, all application cycles, interviews, transcripts, notes, reminders and drafts for all candidates?", "Delete", function() { backend.deleteJob(backend.jobId) })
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
                }
            }

            PageHost {
                sourceComponent: Component {
                    PageFrame {
                        id: prepPage
                        title: "Interview preparation"
                        PreparationNotes {
                            id: prepNotes
                            Layout.fillWidth: true
                            onSectionChanged: prepPage.contentY = 0
                            onRequestDelete: function(id) {
                                window.ask("Delete notes", "Permanently delete this call’s notes?", "Delete",
                                           function() { backend.deleteCallNotes(id) })
                            }
                        }
                        GlassCard {
                            visible: prepNotes.section === "workspace"
                            enabled: !backend.sessionOpen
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
                            visible: prepNotes.section === "workspace"
                            enabled: !backend.sessionOpen
                            title: "Questions"
                            Layout.fillWidth: true
                            Label {
                                text: backend.searchableQuestionCount + " searchable questions"
                                color: Theme.text
                                font.pixelSize: Theme.fontBody
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }
                            Label {
                                text: backend.workspaceQuestionCount + " in this workspace · "
                                    + backend.questionBankCount + " in the shared bank"
                                color: Theme.muted
                                font.pixelSize: Theme.fontSmall
                                wrapMode: Text.Wrap
                                Layout.fillWidth: true
                            }
                            Label {
                                text: backend.retrievalMode
                                color: Theme.muted
                                font.pixelSize: Theme.fontBody
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }
                            Flow {
                                Layout.fillWidth: true
                                spacing: 8
                                AppButton { text: "Open Talk Track"; prominent: true; onClicked: backend.page = "talk" }
                                AppButton { text: "Open Question Bank"; onClicked: backend.page = "library" }
                            }
                        }
                    }
                }
            }

            PageHost {
                sourceComponent: Component {
                    QuestionList {
                        tier: "talk_track"
                        heading: "Talk Track"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                    }
                }
            }

            PageHost {
                sourceComponent: Component {
                    QuestionList {
                        tier: "library"
                        heading: "Question Bank"
                        onManageSourcesRequested: window.switchSetting(4)
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                    }
                }
            }

            PageHost {
                sourceComponent: Component {
                    PageFrame {
                        title: "Live session"
                        blurb: "Select the audio output where your interview is playing."
                        GlassCard {
                            title: "Capture"
                            Layout.fillWidth: true
                            Label {
                                text: !backend.canStartSession ? "Local session database unavailable."
                                      : (backend.profileName || "Guest") + " · "
                                        + (backend.searchableQuestionCount > 0
                                           ? backend.searchableQuestionCount + " saved questions available"
                                           : "No saved questions. A connected AI provider can answer live.")
                                color: backend.canStartSession ? Theme.text : Theme.danger
                                font.pixelSize: Theme.fontBody
                                font.bold: true
                                textFormat: Text.PlainText
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }
                            RowLayout {
                                visible: !backend.transcriptionConfigured
                                Layout.fillWidth: true
                                Label {
                                    Layout.fillWidth: true
                                    text: "You can open a session and take notes. Set up transcription to hear questions."
                                    color: Theme.warn
                                    wrapMode: Text.WordWrap
                                    font.pixelSize: Theme.fontBody
                                }
                                AppButton { text: "Set up transcription"; onClicked: window.switchSetting(3) }
                            }
                            Label {
                                text: "Audio output"
                                color: Theme.muted
                                font.pixelSize: Theme.fontBody
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }
                            ComboBox {
                                id: outputPick
                                enabled: !backend.sessionOpen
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
                                text: backend.sessionOpen && backend.sessionState === "error" ? "Check audio or transcription settings"
                                    : backend.waitingForZoom ? "Waiting for Zoom audio"
                                    : backend.speechDetected ? "Speech detected"
                                    : !backend.sessionOpen ? "Ready to test audio"
                                    : backend.paused ? "Paused"
                                    : !backend.transcriptionConfigured ? "Session open · Transcription unavailable"
                                    : backend.sessionState === "connecting" ? "Connecting…" : "Listening"
                                color: backend.speechDetected ? Theme.good : Theme.muted
                                font.pixelSize: Theme.fontBody
                            }
                            CheckBox {
                                visible: !!backend.tracker.view.current?.id && !backend.tracker.view.current?.archived && !backend.sessionOpen
                                checked: backend.tracker.linkSession
                                text: "Link to "+backend.jobTitle+" · "+(backend.tracker.nextMeeting ? "Selected interview #"+backend.tracker.nextMeeting : "New interview")
                                onToggled: backend.tracker.linkSession=checked
                            }
                            AppButton {
                                visible: !!backend.tracker.nextMeeting && !backend.sessionOpen
                                text: "Use a new interview instead"
                                onClicked: backend.tracker.prepareSession(0)
                            }
                            TranscriptCapture { id: recording }
                            Flow {
                                Layout.fillWidth: true
                                width: parent.width
                                spacing: 8
                                AppButton {
                                    visible: !backend.history.active
                                    mark: !backend.exampleRecording ? "" : backend.examplePlayback === "playing" ? "pause" : "play"
                                    text: !backend.exampleRecording ? "Get example WAV"
                                        : backend.examplePlayback === "playing" ? "Pause example WAV" : "Play example WAV"
                                    onClicked: backend.exampleRecording ? backend.toggleExampleWav() : window.switchSetting(4)
                                }
                                AppButton {
                                    text: backend.sessionOpen ? "Stop session" : "Start session"
                                    prominent: !backend.sessionOpen
                                    enabled: backend.sessionOpen || (backend.canStartSession && recording.ready)
                                    onClicked: backend.sessionOpen ? backend.stopSession() : recording.start()
                                }
                                AppButton { visible: backend.sessionOpen; text: "Show notes"; onClicked: backend.showNotes() }
                            }
                            AppButton { text: "Refresh devices"; onClicked: backend.refreshAudioDevices() }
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
                            title: "Current answer"
                            Layout.fillWidth: true
                            Label {
                                Layout.fillWidth: true
                                visible: text.length > 0
                                text: backend.verificationWarning
                                color: Theme.warn
                                textFormat: Text.PlainText
                                wrapMode: Text.WordWrap
                                font.pixelSize: Theme.fontSmall
                            }
                            Label {
                                text: backend.liveAnswer || backend.refinedAnswer || backend.preparedAnswer || "Waiting for a question…"
                                color: Theme.text
                                font.pixelSize: Theme.fontBody
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }
                        }
                    }
                }
            }

            PageHost {
                sourceComponent: Component {
                    PageFrame {
                        title: "Model routing"
                        GlassCard {
                            title: "Presets"
                            Layout.fillWidth: true
                            Label {
                                id: routingPreset
                                text: "Last applied preset · " + backend.preference("ai.preset", "custom")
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
                            Label { text: "Live answer provider"; color: Theme.muted; font.pixelSize: Theme.fontSmall }
                            ComboBox {
                                id: refineProvider
                                Layout.fillWidth: true
                                implicitHeight: Theme.controlHeight
                                font.pixelSize: Theme.fontBody
                                model: ["off", "chatgpt", "ollama", "openai"]
                                Component.onCompleted: currentIndex = Math.max(0, model.indexOf(backend.preference("ai.refinement", "off")))
                                onActivated: function(index) { backend.setPreference("ai.refinement", model[index]) }
                            }
                            Label {
                                text: refineProvider.currentText === "chatgpt"
                                      ? "ChatGPT uses speech after each pause and recent conversation to decide when to answer."
                                      : "Writes answers for questions outside the bank and can refine saved answers."
                                color: Theme.muted
                                font.pixelSize: Theme.fontSmall
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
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
                            Connections {
                                target: backend
                                function onSettingsChanged() {
                                    routingPreset.text = "Last applied preset · " + backend.preference("ai.preset", "custom")
                                    prepProvider.currentIndex = prepProvider.find(backend.preference("ai.preparation", "openai"))
                                    refineProvider.currentIndex = refineProvider.find(backend.preference("ai.refinement", "off"))
                                    transcriptionProvider.currentIndex = transcriptionProvider.find(backend.preference("ai.transcription", "whisper"))
                                    embeddingProvider.currentIndex = embeddingProvider.find(backend.preference("ai.embeddings", "lexical"))
                                }
                            }
                        }
                    }
                }
            }

            PageHost {
                sourceComponent: Component {
                    PageFrame {
                        title: "ChatGPT"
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
                    }
                }
            }

            PageHost {
                sourceComponent: Component {
                    PageFrame {
                        title: "Ollama"
                        GlassCard {
                            title: "Local models"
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
                                ModelDownloadButton {
                                    objectName: "ollamaDownload-" + modelData.name
                                    downloadKey: "ollama:" + modelData.name
                                    installed: modelData.installed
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
                    }
                }
            }

            PageHost {
                sourceComponent: Component {
                    PageFrame {
                        title: "Transcription"
                        GlassCard {
                            title: "Whisper"
                            Layout.fillWidth: true
                            Label {
                                text: backend.whisperCudaBuilt
                                      ? "The compute setting applies the next time Whisper loads a model."
                                      : "This build runs Whisper on the CPU."
                                color: Theme.muted
                                font.pixelSize: Theme.fontBody
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }
                            RowLayout {
                                visible: backend.whisperCudaBuilt
                                Layout.fillWidth: true
                                Label { text: "Compute"; color: Theme.muted; font.pixelSize: Theme.fontBody }
                                ComboBox {
                                    Accessible.name: "Whisper compute"
                                    model: ["Automatic (CUDA when available)", "CPU"]
                                    currentIndex: backend.preference("whisper.compute", "auto") === "cpu" ? 1 : 0
                                    onActivated: function(index) { backend.setPreference("whisper.compute", index === 1 ? "cpu" : "auto") }
                                }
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
                                        ModelDownloadButton {
                                            objectName: "whisperDownload-" + modelData.name
                                            downloadKey: "whisper:" + modelData.name
                                            installed: modelData.installed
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
                    }
                }
            }

            PageHost {
                sourceComponent: Component {
                    PageFrame {
                        title: "Question bank"
                        GlassCard {
                            title: "Downloads"
                            Layout.fillWidth: true
                            Label {
                                text: "Download from Superday on GitHub. Banks are added automatically and stay available offline."
                                color: Theme.muted
                                font.pixelSize: Theme.fontBody
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }
                            Repeater {
                                model: backend.resourceOffers
                                delegate: RowLayout {
                                    id: offer
                                    required property var modelData
                                    readonly property bool busy: backend.downloads.active === modelData.file
                                    Layout.fillWidth: true
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 2
                                        Label {
                                            text: offer.modelData.title
                                            color: Theme.text
                                            font.pixelSize: Theme.fontBody
                                            font.weight: Font.DemiBold
                                            Layout.fillWidth: true
                                            wrapMode: Text.WordWrap
                                        }
                                        Label {
                                            text: offer.modelData.questions
                                                ? offer.modelData.questions + " questions · " + Math.round(offer.modelData.bytes / 1000) + " KB"
                                                : "WAV · " + (offer.modelData.bytes / 1000000).toFixed(1) + " MB · Play in Live session"
                                            color: Theme.muted
                                            font.pixelSize: Theme.fontSmall
                                            Layout.fillWidth: true
                                            wrapMode: Text.WordWrap
                                        }
                                    }
                                    Label {
                                        visible: offer.modelData.installed
                                        text: offer.modelData.questions ? "Added" : "Ready"
                                        color: Theme.good
                                        font.pixelSize: Theme.fontBody
                                    }
                                    AppButton {
                                        visible: !offer.modelData.installed
                                        text: offer.busy ? "Cancel · " + Math.floor(100 * backend.downloads.progress) + "%"
                                            : offer.modelData.cached ? "Add bank" : "Download"
                                        enabled: offer.busy || (!backend.downloads.active && (!offer.modelData.questions
                                            || (!backend.sessionOpen && !backend.development.playing && backend.examplePlayback === "stopped")))
                                        onClicked: offer.busy ? backend.downloads.cancel() : backend.installResource(offer.modelData.file)
                                    }
                                }
                            }
                            Label {
                                Layout.fillWidth: true
                                visible: text.length > 0
                                text: backend.resourceMessage || (backend.sessionOpen || backend.development.playing || backend.examplePlayback !== "stopped"
                                    ? "Finish your session or playback to add a bank." : "")
                                textFormat: Text.PlainText
                                wrapMode: Text.WordWrap
                                font.pixelSize: Theme.fontSmall
                                color: window.problemColor(text)
                            }
                        }
                        GlassCard {
                            title: "Question bank sources"
                            Layout.fillWidth: true
                            Label {
                                text: "Add one or more JSON files. The bank searches their combined questions. For duplicate questions, the first file supplies the answer."
                                color: Theme.muted
                                font.pixelSize: Theme.fontBody
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }
                            Repeater {
                                model: backend.questionBankPaths
                                delegate: RowLayout {
                                    required property string modelData
                                    Layout.fillWidth: true
                                    Label {
                                        text: parent.modelData
                                        textFormat: Text.PlainText
                                        Layout.fillWidth: true
                                        elide: Text.ElideMiddle
                                        color: Theme.text
                                        font.pixelSize: Theme.fontBody
                                        ToolTip.visible: sourceHover.hovered && truncated
                                        ToolTip.text: text
                                        HoverHandler { id: sourceHover }
                                    }
                                    AppButton {
                                        text: "Remove"
                                        quiet: true
                                        onClicked: {
                                            const path = parent.modelData
                                            window.ask("Remove bank source",
                                                       "Remove the questions supplied only by this file?\n\n" + path,
                                                       "Remove", function() { backend.removeQuestionBankFile(path) })
                                        }
                                    }
                                }
                            }
                            Flow {
                                Layout.fillWidth: true
                                width: parent.width
                                spacing: 8
                                AppButton { text: "Add JSON files"; prominent: true; onClicked: backend.chooseQuestionBankFiles() }
                                AppButton {
                                    text: "Refresh all"
                                    enabled: backend.questionBankPaths.length > 0
                                    onClicked: backend.refreshQuestionBank()
                                }
                            }
                            Label {
                                text: backend.questionBankCount + " questions across " + backend.questionBankPaths.length + " sources"
                                color: backend.questionBankCount > 0 ? Theme.good : Theme.warn
                                font.pixelSize: Theme.fontBody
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
                    }
                }
            }

            PageHost {
                sourceComponent: Component {
                    PageFrame {
                        title: "API & privacy"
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
                        }
                        GlassCard {
                            title: "Privacy and speaking style"
                            Layout.fillWidth: true
                            TextField {
                                Layout.fillWidth: true
                                implicitHeight: Theme.controlHeight
                                font.pixelSize: Theme.fontBody
                                placeholderText: "Speaking style"
                                text: backend.preference("style", "Concise, specific, and spoken naturally.")
                                onEditingFinished: backend.setPreference("style", text)
                            }
                            Label {
                                Layout.fillWidth: true
                                wrapMode: Text.Wrap
                                color: Theme.muted
                                font.pixelSize: Theme.fontBody
                                text: "Each session starts with Notes only. Choose transcript retention and confirm permission in Live session. Manage saved text in Workspace → Overview → Interviews."
                            }
                        }
                    }
                }
            }

            PageHost {
                sourceComponent: Component { GoogleSettings { onCreateProfile: createDialog.open() } }
            }

            PageHost {
                sourceComponent: Component {
                    PageFrame {
                        title: "Diagnostics"
                        GlassCard {
                            title: "Session"
                            Layout.fillWidth: true
                            DiagRow { label: "Platform"; value: backend.platform }
                            DiagRow { label: "Layer shell"; value: backend.layerShellAvailable ? "Likely available" : "Not attached" }
                            DiagRow { label: "Session"; value: backend.sessionState; valueColor: window.stateColor(backend.sessionState) }
                            DiagRow { label: "Workspace"; value: "Profile " + backend.profileId + " · Resume " + backend.resumeId + " · Job " + backend.jobId + " · Preparation " + backend.preparationId }
                            DiagRow { label: "Example recording"; value: backend.exampleRecording || "Available in Settings → Question bank" }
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
                            DiagRow { label: "Windows"; value: "Windows builds use WASAPI, Credential Manager, and the system file dialog. Those paths have not been executed on Windows." }
                            DiagRow { label: "PDF preview"; value: "Page preview uses pdftocairo when it is installed. Qt PDF is not linked." }
                            DiagRow { label: "Transcripts"; value: "Transcripts are not stored unless retention is turned on." }
                        }
                    }
                }
            }
            PageHost {
                sourceComponent: Component { DevelopmentPage {} }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 38
            color: Theme.surface
            Rectangle { anchors.top: parent.top; width: parent.width; height: 1; color: Theme.line }
            ProgressBar {
                id: downloadProgress
                objectName: "modelDownloadProgress"
                visible: Boolean(window.downloadStatus.name)
                Accessible.name: "Model download progress"
                Accessible.description: downloadLabel.text
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                height: 3
                padding: 0
                indeterminate: visible && window.downloadStatus.progress < 0
                value: visible ? Math.max(0, window.downloadStatus.progress) : 0
                Behavior on value { NumberAnimation { duration: 150 } }
                background: Rectangle { color: Theme.panelAlt }
                contentItem: Item {
                    clip: true
                    Rectangle {
                        id: downloadFill
                        height: parent.height
                        width: downloadProgress.indeterminate ? parent.width * 0.24
                               : parent.width * downloadProgress.visualPosition
                        color: Theme.good
                        NumberAnimation on x {
                            running: downloadProgress.visible && downloadProgress.indeterminate
                            from: -downloadFill.width
                            to: downloadProgress.width
                            duration: 1550
                            loops: Animation.Infinite
                            onStopped: downloadFill.x = 0
                        }
                    }
                }
            }
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: Theme.pagePad
                anchors.rightMargin: Theme.pagePad
                spacing: 8
                Rectangle {
                    implicitWidth: 6
                    implicitHeight: 6
                    radius: 3
                    color: backend.status.length ? window.levelColor(backend.statusLevel) : Theme.good
                }
                Label {
                    id: downloadLabel
                    objectName: "modelDownloadLabel"
                    visible: downloadProgress.visible
                    text: {
                        const download = window.downloadStatus
                        if (!download.name)
                            return ""
                        if (download.progress === 1)
                            return download.name + " · 100%"
                        if (download.progress < 0)
                            return download.name + (download.stage ? " · " + download.stage : " · Downloading…")
                        return download.name + " · " + Math.floor(download.progress * 100) + "%" + (download.perLayer ? " of layer" : "")
                    }
                    textFormat: Text.PlainText
                    color: Theme.good
                    font.pixelSize: Theme.fontSmall
                    elide: Text.ElideRight
                    Layout.maximumWidth: parent.width * 0.55
                    ToolTip.visible: downloadHover.hovered && truncated
                    ToolTip.text: text
                    HoverHandler { id: downloadHover }
                }
                Label {
                    text: backend.status || "Ready"
                    textFormat: Text.PlainText
                    color: Theme.muted
                    font.pixelSize: Theme.fontSmall
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                    ToolTip.visible: statusHover.hovered && truncated
                    ToolTip.text: text
                    HoverHandler { id: statusHover }
                }
                AppButton {
                    visible: backend.canUndoDelete
                    text: "Undo"
                    quiet: true
                    onClicked: backend.undoDeleteTalkTrack()
                }
                Label {
                    visible: backend.sessionOpen
                    text: "Live session active"
                    color: Theme.accent
                    font.pixelSize: Theme.fontSmall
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
                    const returnToGoogle = window.visiblePage === "google"
                    if (backend.createProfile(newProfileName.text)) {
                        newProfileName.text = ""
                        createDialog.close()
                        if (returnToGoogle)
                            window.switchSetting(window.settingsTabs.indexOf("Google"))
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
        property var editing: ({})
        title: editing.id ? "Edit shared opportunity" : "Add job opportunity"
        function editSelected() {
            editing=backend.jobs.find(j => j.id===backend.jobId) || ({})
            if (editing.id) open()
        }
        onClosed: editing=({})
        modal: true
        anchors.centerIn: parent
        standardButtons: Dialog.NoButton
        width: 520
        onOpened: {
            jobUrlField.text = editing.url || ""
            jobCompanyField.text = editing.company || ""
            jobTitleField.text = editing.title || ""
            jobLocationField.text = editing.location || ""
            jobBodyField.text = editing.id ? backend.jobDescription : ""
        }
        ColumnLayout {
            width: parent.width
            spacing: 8
            TextField { id: jobUrlField; placeholderText: "Public job URL (optional)"; Layout.fillWidth: true; implicitHeight: Theme.controlHeight; font.pixelSize: Theme.fontBody }
            TextField { id: jobCompanyField; placeholderText: "Company"; Layout.fillWidth: true; implicitHeight: Theme.controlHeight; font.pixelSize: Theme.fontBody }
            TextField { id: jobTitleField; placeholderText: "Position"; Layout.fillWidth: true; implicitHeight: Theme.controlHeight; font.pixelSize: Theme.fontBody }
            TextField { id: jobLocationField; placeholderText: "Location"; Layout.fillWidth: true; implicitHeight: Theme.controlHeight; font.pixelSize: Theme.fontBody }
            ScrollView {
                Layout.fillWidth: true; Layout.preferredHeight: 140; clip: true
                TextArea { id: jobBodyField; objectName:"jobDescriptionField"; placeholderText: "Paste the job description"; wrapMode: TextArea.Wrap; textFormat: TextEdit.PlainText; font.pixelSize: Theme.fontBody }
            }
        }
        footer: DialogButtonBox {
            AppButton { text: "Cancel"; DialogButtonBox.buttonRole: DialogButtonBox.RejectRole; onClicked: jobDialog.close() }
            AppButton { text: "Fetch URL"; visible: !jobDialog.editing.id; onClicked: backend.fetchJob(jobUrlField.text) }
            AppButton {
                text: jobDialog.editing.id ? "Save changes" : "Save"
                onClicked: {
                    if (backend.saveJob(jobUrlField.text, jobCompanyField.text, jobTitleField.text, jobLocationField.text, jobDialog.editing.notes || "", jobBodyField.text, jobDialog.editing.id || 0))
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

    function snapOverlays() {
        const question = questionLoader.item
        const notes = notesLoader.item
        if (!question || !notes) return
        question.opacity = 1
        notes.opacity = 1
        question.visible = true
        notes.visible = true
        if (question.placing) {
            question.show()
            notes.show()
            return
        }
        if (question.barOnly) question.setBarOnly(false)
        if (notes.barOnly) notes.toggleBar()
        const screens = backend.displayScreens()
        const preferred = backend.preference("overlay.display", "")
        let screen = null
        for (let i = 0; i < screens.length; ++i) {
            if (screens[i].name === preferred)
                screen = screens[i]
        }
        if (!screen) {
            const localName = window.screen ? window.screen.name : ""
            for (let i = 0; i < screens.length; ++i) {
                if (screens[i].name === localName)
                    screen = screens[i]
            }
        }
        if (!screen && screens.length)
            screen = screens[0]
        question.placementError = ""
        question.visible = true
        notes.visible = true
        question.show()
        notes.show()
        question.raise()
        notes.raise()
        if (screen) {
            question.targetScreen = screen.name
            const width = Math.min(Math.max(question.width, question.minimumWidth), screen.availableWidth)
            const top = Math.floor(screen.availableHeight / 2)
            if (!backend.overlayUsesWayland) {
                question.x = screen.availableX
                question.y = screen.availableY
                notes.x = screen.availableX
                notes.y = screen.availableY + top
            }
            question.width = width
            question.height = Math.max(question.minimumHeight, top)
            notes.width = width
            notes.height = Math.max(notes.minimumHeight, screen.availableHeight - top)
        }
        if (!screen)
            return
        question.placing = true
        backend.snapOverlays(question, notes, question.targetScreen)
    }

    Loader {
        id: questionLoader
        active: backend.overlayOpen
        source: "Overlay.qml"
        onLoaded: {
            item.opacity = 1
            item.visible = true
            item.show()
        }
    }

    Loader {
        id: notesLoader
        active: backend.sessionOpen && !!questionLoader.item
        source: "NotesOverlay.qml"
        onLoaded: {
            item.questionOverlay = questionLoader.item
            item.transientParent = null
            item.opacity = 1
            // Show on the next turn, after the frame color is committed. A fully
            // transparent first frame never maps on this Wayland desktop.
            Qt.callLater(function() {
                const notes = notesLoader.item
                if (!notes)
                    return
                notes.showBottomLeft()
                window.snapOverlays()
            })
        }
    }

    Connections {
        target: questionLoader.item
        function onSnapRequested() { window.snapOverlays() }
    }
    Connections {
        target: backend
        function onOverlayPlacementFinished(notes, error) {
            const question = questionLoader.item
            const notesItem = notesLoader.item
            if (!question || !notesItem)
                return
            question.placing = false
            question.placementError = error
            question.opacity = 1
            notesItem.opacity = 1
            question.visible = true
            notesItem.visible = true
            question.show()
            notesItem.show()
        }
    }
}
