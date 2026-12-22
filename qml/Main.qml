import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Shapes
import Superday

ApplicationWindow {
    id: window
    readonly property bool workspaceDialogOpen: !!Overlay.overlay &&
        Array.from(Overlay.overlay.children).some(item => item.visible && item.enabled && item.width > 0)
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
        function onReminder() {
            followUpReminder.cutoff = Math.floor(Date.now() / 1000)
            if (followUpReminder.task) followUpReminder.open()
        }
    }
    Popup {
        id: followUpReminder
        property double cutoff: 0
        readonly property var task: !cutoff || backend.sessionOpen ? null :
            (backend.tracker.view.tasks || []).find(t => t.state === "Pending" && t.due && t.due <= cutoff)
        onTaskChanged: if (!task && visible) close()
        parent: Overlay.overlay
        x: parent.width - width - 20
        y: 66
        padding: 15
        background: GlassEdge { color: Theme.panel; radius: 10; border.color: Theme.accent }
        RowLayout {
            Label {
                readonly property var t: followUpReminder.task || ({})
                text: t.kind ? t.title || "Reminder due" : t.key ? t.text :
                      "Thank " + (t.name || "your interviewer") + (t.company ? " · " + t.company : "")
                textFormat: Text.PlainText
                Layout.maximumWidth: 280
                elide: Text.ElideRight
                color: Theme.text
            }
            AppButton {
                text: "Review"
                prominent: true
                onClicked: {
                    followUpReminder.close()
                    backend.page="dashboard"
                    if (dashboardHost.item?.reviewDue) dashboardHost.item.reviewDue()
                    else dashboardHost.pendingReview = true
                }
            }
            AppButton { text: "Later"; onClicked: followUpReminder.close() }
            AppButton {
                objectName: "dismissDueReminder"
                text: followUpReminder.task?.kind ? "Mark done" : "Dismiss"
                onClicked: if (followUpReminder.task) backend.tracker.dismissReminder(followUpReminder.task)
            }
        }
    }
    title: "Superday"
    font.family: Qt.platform.os === "windows" ? "Segoe UI" : Qt.application.font.family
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
    readonly property var settingsTabs: ["Model selection", "ChatGPT", "Ollama", "Transcription", "Question bank", "API & privacy", "Account", "Diagnostics", "Development"]
    readonly property var pages: ["dashboard", "profile", "jobs", "preparation", "talk", "library", "live",
                                  "routing", "chatgpt", "ollama", "transcription", "matching", "privacy", "google", "diagnostics", "development"]
    readonly property int diagnosticsIndex: settingsTabs.indexOf("Diagnostics")
    readonly property string section: backend.page === "live" ? "live"
        : backend.page === "settings" || backend.page === "diagnostics" ? "settings"
        : backend.page === "talk" || backend.page === "library" ? "talk" : "dashboard"
    property int settingsIndex: 0
    readonly property string visiblePage: section === "settings" ? pages[7 + settingsIndex] : backend.page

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
        asynchronous: true
        StackLayout.onIsCurrentItemChanged: if (StackLayout.isCurrentItem) visited = true
        active: visited || StackLayout.isCurrentItem
        Layout.fillWidth: true
        Layout.fillHeight: true
    }

    component MatchSlider: Slider {
        id: slider
        Layout.fillWidth: true
        stepSize: 0.01
        implicitHeight: 28
        leftPadding: 9
        rightPadding: 9
        background: Rectangle {
            x: slider.leftPadding
            y: (slider.height - height) / 2
            width: slider.availableWidth
            height: 5
            radius: 3
            color: Theme.line
            Rectangle {
                width: parent.width * slider.visualPosition
                height: parent.height
                radius: 3
                color: Theme.accent
            }
        }
        handle: GlassEdge {
            implicitHeight: 16
            implicitWidth: 16
            radius: 8
            x: slider.leftPadding + slider.visualPosition * slider.availableWidth - width / 2
            y: (slider.height - height) / 2
            color: slider.pressed ? Theme.text : Theme.accent
            border.color: slider.visualFocus ? Theme.text : Theme.ink
        }
    }

    component SectionTab: AppButton {
        id: sectionTab
        required property string glyph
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

    header: Rectangle {
        implicitHeight: 62
        color: Theme.surface
        GlassEdge { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.line; hoverArea: window.contentItem }
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: Theme.pagePad
            anchors.rightMargin: Theme.pagePad
            spacing: 14
            Image {
                source: "qrc:/superday.png"
                Layout.preferredWidth: 34
                Layout.preferredHeight: 34
                mipmap: true
                smooth: true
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
            visible: window.section !== "live" && window.section !== "settings"
            color: Theme.surface
            GlassEdge { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.line; hoverArea: window.contentItem }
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
                    model: window.section === "talk" ? window.answerTabs : window.workspaceTabs
                    AppButton {
                        required property var modelData
                        text: modelData.label
                        selected: backend.page === modelData.page
                        quiet: true
                        font.pixelSize: 13
                        onClicked: window.switchSection(modelData.page)
                    }
                }
            }
        }

        GridLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            columns: window.width < 950 ? 1 : 2
            columnSpacing: 0
            rowSpacing: 0
            SettingsNav {
                visible: window.section === "settings"
                Layout.fillWidth: compact
                Layout.fillHeight: !compact
                compact: window.width < 950
                tabs: window.settingsTabs
                current: window.settingsIndex
                onSelected: index => window.switchSetting(index)
            }
        StackLayout {
            objectName: "mainPages"
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: Math.max(0, window.pages.indexOf(window.visiblePage))

            PageHost {
                id: dashboardHost
                property bool pendingReview: false
                onLoaded: {
                    if (pendingReview && item.reviewDue) item.reviewDue()
                    pendingReview = false
                }
                sourceComponent: backend.profileId ? trackedDashboard : setupDashboard
                Component {
                    id: trackedDashboard
                    OpportunityDashboard {
                        onGoogleSettingsRequested: window.switchSetting(window.settingsTabs.indexOf("Account"))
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
                            Flow {
                                Layout.fillWidth: true
                                spacing: 10
                                ActionButton {
                                    symbol: "play"
                                    text: backend.sessionOpen ? "Return to session" : "Open live session"
                                    prominent: true
                                    onClicked: backend.page = "live"
                                }
                                ActionButton { symbol: "person"; text: "Create profile"; onClicked: createDialog.open() }
                                ActionButton { symbol: "books"; text: "Get question banks"; onClicked: window.switchSetting(4) }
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
                                Layout.alignment: Qt.AlignTop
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
                                    delegate: GlassEdge {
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
                                Layout.preferredHeight: backend.previewKind === "pdf" || backend.previewKind === "rendering"
                                    ? Math.max(390, Math.min(690, window.height - 380)) : 350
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
                                        text: "Fit page"
                                        visible: resumePreview.pdfVisible
                                        onClicked: previewView.resetView(true)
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

                                Label {
                                    visible: backend.previewKind === "missing" && resumePreview.textVisible
                                    Layout.fillWidth: true
                                    wrapMode: Text.Wrap
                                    color: Theme.warn
                                    text: "PDF preview unavailable. Showing extracted text."
                                }
                                Flickable {
                                    id: previewView
                                    objectName: "resumeViewport"
                                    property real zoom: 1
                                    property bool fitPage: false
                                    readonly property real fitWidth: Math.max(0, width - 12)
                                    readonly property real pageWidth: {
                                        const size = pageImages.itemAt(0)?.sourceSize
                                        if (fitPage && size && size.height > 0)
                                            return Math.min(fitWidth, height * size.width / size.height)
                                        return fitWidth * zoom
                                    }
                                    function resetView(wholePage = false) {
                                        fitPage = wholePage
                                        zoom = 1
                                        contentX = 0
                                        contentY = 0
                                    }
                                    function zoomBy(factor) {
                                        zoom = Math.max(0.15, Math.min(3, pageWidth / Math.max(1, fitWidth) * factor))
                                        fitPage = false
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
                                        width: previewView.pageWidth
                                        x: Math.max(0, (previewView.fitWidth - width) / 2)
                                        spacing: 12
                                        Repeater {
                                            id: pageImages
                                            model: resumePreview.pdfVisible ? backend.previewPages : []
                                            Image {
                                                required property string modelData
                                                source: modelData
                                                asynchronous: true
                                                cache: false
                                                mipmap: true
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
                                    delegate: GlassEdge {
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
                        HoverHandler {
                            id: prepPointer
                            parent: prepPage
                            blocking: false
                            acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                        }
                        PreparationNotes {
                            id: prepNotes
                            glowSource: prepPointer
                            Layout.fillWidth: true
                            onSectionChanged: prepPage.contentY = 0
                            onRequestDelete: function(id) {
                                window.ask("Delete notes", "Permanently delete this call’s notes?", "Delete",
                                           function() { backend.deleteCallNotes(id) })
                            }
                        }
                        GlassCard {
                            visible: prepNotes.section === "workspace"
                            glowSource: prepPointer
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
                    }
                }
            }

            PageHost {
                sourceComponent: Component {
                    QuestionList {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                    }
                }
            }

            PageHost {
                sourceComponent: Component {
                    QuestionBank {
                        onManageSourcesRequested: window.switchSetting(4)
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                    }
                }
            }

            PageHost {
                id: liveHost
                sourceComponent: Component { LiveSession { onOpenSettings: index => window.switchSetting(index) } }
                Loader {
                    anchors.fill: parent
                    active: liveHost.visible && liveHost.status === Loader.Loading
                    sourceComponent: Component { LiveSessionSkeleton {} }
                }
            }
            PageHost {
                sourceComponent: Component { RoutingSettings { onOpenSettings: index => window.switchSetting(index) } }
            }
            PageHost {
                sourceComponent: Component {
                    PageFrame {
                        title: "ChatGPT"
                        GlassCard {
                            Layout.fillWidth: true
                            RowLayout {
                                Layout.fillWidth: true
                                PanelTitle { text: "Subscription"; symbol: "chatgpt" }
                                StateBadge {
                                    text: backend.chatgptSessionOnly ? "Session only" : backend.chatgptReady ? "Connected" : backend.chatgptSignedIn ? "Access needed" : "Signed out"
                                    tone: backend.chatgptSessionOnly ? Theme.warn : backend.chatgptReady ? Theme.good : backend.chatgptSignedIn ? Theme.warn : Theme.muted
                                }
                            }
                            Label {
                                visible: backend.chatgptSessionOnly
                                text: "Sign-in could not be saved. You may need to reconnect after restarting."
                                color: Theme.warn
                                Layout.fillWidth: true
                                wrapMode: Text.Wrap
                                font.pixelSize: 13
                            }
                            Label {
                                Layout.fillWidth: true
                                textFormat: Text.PlainText
                                wrapMode: Text.Wrap
                                visible: !!text
                                text: backend.chatgptStatus === "Not signed in"
                                    ? (backend.account.email ? "Connect ChatGPT for this Superday account on this device."
                                                             : "Connect ChatGPT for this local workspace.")
                                    : backend.chatgptStatus === "Signed in. Plan inference is granted." ? "" : backend.chatgptStatus
                                color: backend.chatgptStatus === "Not signed in" ? Theme.muted : window.problemColor(text)
                                font.pixelSize: 13
                            }
                            RowLayout {
                                ActionButton {
                                    text: backend.chatgptSignedIn ? "Reconnect" : "Sign in with ChatGPT"
                                    symbol: "external"
                                    prominent: !backend.chatgptReady
                                    onClicked: backend.signInWithChatGpt()
                                }
                                AppButton {
                                    visible: backend.chatgptSignedIn
                                    text: "Disconnect"
                                    textColor: Theme.danger
                                    quiet: true
                                    onClicked: backend.disconnectChatGpt()
                                }
                            }
                        }
                        GlassCard {
                            visible: backend.chatgptReady
                            Layout.fillWidth: true
                            PanelTitle { text: "Model"; symbol: "spark" }
                            RowLayout {
                                Layout.fillWidth: true
                                SettingsPicker {
                                    objectName: "chatgptModel"
                                    Accessible.name: "ChatGPT model"
                                    model: backend.chatgptModels
                                    textRole: "name"
                                    valueRole: "slug"
                                    currentIndex: model.findIndex(m => m.slug === backend.chatgptManualModel)
                                    enabled: !backend.chatgptRefreshing && model.length > 1
                                    displayText: backend.chatgptRefreshing ? "Checking available models…" : currentText
                                    onActivated: index => backend.selectChatGptModel(model[index].slug)
                                }
                                ActionButton { symbol: "refresh"; hint: "Refresh models"; enabled: !backend.chatgptRefreshing; onClicked: backend.refreshChatGptModels() }
                                ActionButton { text: "Test model"; symbol: "play"; enabled: !backend.chatgptRefreshing; onClicked: backend.testChatGptInference() }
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
                            Layout.fillWidth: true
                            RowLayout {
                                Layout.fillWidth: true
                                PanelTitle { text: "Model server"; symbol: "ollama" }
                                StateBadge {
                                    text: backend.ollamaReachable ? "Online" : backend.ollamaStatus === "Not checked" ? "Checking" : "Offline"
                                    tone: backend.ollamaReachable ? Theme.good : backend.ollamaStatus === "Not checked" ? Theme.muted : Theme.danger
                                }
                                ActionButton { symbol: "refresh"; hint: "Check server"; onClicked: backend.detectOllama() }
                                ActionButton {
                                    id: serverOptions
                                    symbol: checked ? "up" : "sliders"
                                    hint: "Server address and tests"
                                    checkable: true
                                    selected: checked
                                }
                            }
                            Label {
                                Layout.fillWidth: true
                                visible: !backend.ollamaReachable || serverOptions.checked
                                    || !backend.ollamaModels.some(m => !m.embeddingOnly)
                                text: backend.ollamaReachable && !backend.ollamaModels.some(m => !m.embeddingOnly)
                                    ? "Install an answer model to use Ollama for replies." : backend.ollamaStatus
                                textFormat: Text.PlainText
                                wrapMode: Text.Wrap
                                font.pixelSize: 13
                                color: !backend.ollamaReachable && backend.ollamaStatus !== "Not checked" ? Theme.danger
                                    : backend.ollamaReachable && !backend.ollamaModels.some(m => !m.embeddingOnly) ? Theme.warn : Theme.muted
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                visible: !backend.ollamaReachable || serverOptions.checked
                                TextField {
                                    id: ollamaUrlField
                                    Layout.fillWidth: true
                                    implicitHeight: Theme.controlHeight
                                    font.pixelSize: Theme.fontBody
                                    Accessible.name: "Server address"
                                    placeholderText: "http://127.0.0.1:11434"
                                    Component.onCompleted: text = backend.preference("ollama.baseUrl", "http://127.0.0.1:11434")
                                    onEditingFinished: if (text !== backend.preference("ollama.baseUrl", "http://127.0.0.1:11434")) {
                                        backend.setPreference("ollama.baseUrl", text)
                                        backend.detectOllama()
                                    }
                                }
                                ActionButton { symbol: "external"; text: "Get Ollama"; onClicked: Qt.openUrlExternally("https://ollama.com/download") }
                            }
                            RowLayout {
                                visible: serverOptions.checked
                                ActionButton { text: "Test generation"; symbol: "play"; onClicked: backend.testOllamaGeneration() }
                                ActionButton { text: "Test embedding"; symbol: "play"; onClicked: backend.testOllamaEmbedding() }
                            }
                        }
                        Repeater {
                            model: ["chat", "embed"]
                            GlassCard {
                                id: group
                                required property string modelData
                                readonly property bool matching: modelData === "embed"
                                Layout.fillWidth: true
                                RowLayout {
                                    Layout.fillWidth: true
                                    PanelTitle {
                                        text: group.matching ? "Question matching" : "Answer models"
                                        symbol: group.matching ? "books" : "chat"
                                    }
                                    StateBadge {
                                        visible: group.matching
                                        text: backend.ollamaMatching ? "Ollama selected" : "Built-in"
                                        tone: backend.ollamaMatching ? Theme.live : Theme.muted
                                    }
                                    ActionButton {
                                        visible: group.matching
                                        symbol: "sliders"
                                        hint: "Choose how questions are matched"
                                        quiet: true
                                        onClicked: window.switchSetting(0)
                                    }
                                }
                                SettingsPicker {
                                    visible: backend.ollamaReachable && model.length > 0
                                    Accessible.name: group.matching ? "Installed embedding models" : "Installed answer models"
                                    currentIndex: -1
                                    displayText: currentIndex < 0 ? "Choose another installed model" : currentText
                                    model: backend.ollamaModels.filter(m => (group.matching
                                        ? m.embeddingOnly || m.capabilities.includes("embedding") : !m.embeddingOnly)
                                        && !backend.ollamaOffers.some(o => o.role === group.modelData
                                            && (m.name === o.name || m.name.startsWith(o.name + ":"))))
                                    textRole: "label"
                                    onActivated: index => backend.useOllamaOffer(model[index].name, group.modelData)
                                }
                                ModelList {
                                    whisper: false
                                    embeddings: group.matching
                                    onRequestDownload: offer => window.ask("Download Ollama model",
                                        "Download " + offer.name + " (" + offer.size + ") through the configured Ollama server?",
                                        "Download", function() { backend.pullOllamaModel(offer.name) })
                                }
                            }
                        }
                    }
                }
            }
            PageHost {
                sourceComponent: Component {
                    PageFrame {
                        id: transcriptionPage
                        title: "Transcription"
                        HoverHandler {
                            id: transcriptionPointer
                            parent: transcriptionPage
                            blocking: false
                            acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                        }
                        component TranscriptionSwitch: Switch {
                            id: transcriptionToggle
                            indicator: GlassEdge {
                                trackInsideOnly: true
                                x: transcriptionToggle.leftPadding
                                y: (transcriptionToggle.height - height) / 2
                                implicitWidth: 43
                                implicitHeight: 24
                                radius: 12
                                color: transcriptionToggle.checked ? Theme.accent : Theme.line
                                border.color: transcriptionToggle.visualFocus ? Theme.text : color
                                Rectangle {
                                    width: 18; height: 18; radius: 9
                                    x: 3 + 19 * transcriptionToggle.visualPosition
                                    y: 3
                                    color: transcriptionToggle.checked ? Theme.ink : Theme.text
                                }
                            }
                        }
                        GlassCard {
                            glowSource: transcriptionPointer
                            Layout.fillWidth: true
                            RowLayout {
                                Layout.fillWidth: true
                                PanelTitle { text: "Save transcripts"; symbol: "save" }
                                TranscriptionSwitch {
                                    objectName: "saveInterviewSpeech"
                                    Accessible.name: "Save transcripts"
                                    enabled: !backend.sessionOpen
                                    checked: backend.saveTranscripts
                                    onToggled: backend.setPreference("transcript.save", checked ? "1" : "0")
                                }
                            }
                            Label {
                                Layout.fillWidth: true
                                color: Theme.muted
                                wrapMode: Text.Wrap
                                font.pixelSize: 13
                                text: backend.saveTranscripts
                                    ? "Saves encrypted text. Your microphone is transcribed locally after the call. No audio file is kept."
                                    : "Live answers still work. No transcript is saved and your microphone stays off."
                            }
                        }
                        GlassCard {
                            glowSource: transcriptionPointer
                            Layout.fillWidth: true
                            RowLayout {
                                Layout.fillWidth: true
                                PanelTitle { text: "Local Whisper"; symbol: "wave" }
                                StateBadge {
                                    text: backend.transcriptionProvider !== "whisper" ? "OpenAI API selected"
                                        : backend.whisperLoaded ? "Loaded" : backend.whisperModel ? "Model selected" : "Choose a model"
                                    tone: backend.transcriptionProvider !== "whisper" ? Theme.live : backend.whisperModel ? Theme.good : Theme.warn
                                }
                                ActionButton {
                                    visible: backend.transcriptionProvider !== "whisper"
                                    text: "Model selection"
                                    symbol: "route"
                                    onClicked: window.switchSetting(0)
                                }
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                visible: !!backend.whisperModel || backend.whisperStatus !== "No model loaded"
                                Label {
                                    Layout.fillWidth: true
                                    text: backend.whisperStatus.includes("is not loaded yet") ? backend.whisperModel : backend.whisperStatus
                                    visible: !!text
                                    font.pixelSize: 13
                                    textFormat: Text.PlainText
                                    wrapMode: Text.Wrap
                                    color: backend.whisperLoaded || backend.whisperStatus.includes("is not loaded yet") ? Theme.muted : window.problemColor(text)
                                }
                                ActionButton {
                                    visible: !!backend.whisperModel && (!backend.whisperLoaded || backend.accelerationStatus.includes("next model load"))
                                    enabled: !backend.sessionOpen
                                    text: backend.whisperLoaded ? "Reload model" : "Load model"
                                    symbol: "refresh"
                                    onClicked: backend.loadWhisperModel()
                                }
                            }
                            GlassEdge { glowSource: transcriptionPointer; Layout.fillWidth: true; implicitHeight: 1; color: Theme.line }
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 10
                                Glyph { name: "chip"; ink: Theme.live; implicitWidth: 21 }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 3
                                    Label { text: "Hardware acceleration"; font.pixelSize: 14; font.weight: Font.DemiBold; color: Theme.text }
                                    Label {
                                        objectName: "accelerationStatus"
                                        Layout.fillWidth: true
                                        text: backend.accelerationStatus
                                        color: text.includes("failed") || text.includes("stopped") || text.includes("next model load") ? Theme.warn
                                             : text.includes("Vulkan") || text.includes("CUDA (") ? Theme.good : Theme.muted
                                        font.pixelSize: 13
                                        wrapMode: Text.Wrap
                                    }
                                }
                                TranscriptionSwitch {
                                    objectName: "whisperAcceleration"
                                    Accessible.name: "Hardware acceleration for transcription"
                                    enabled: backend.accelerationAvailable
                                    checked: enabled && backend.accelerationEnabled
                                    onToggled: backend.accelerationEnabled = checked
                                }
                            }
                        }
                        GlassCard {
                            glowSource: transcriptionPointer
                            Layout.fillWidth: true
                            RowLayout {
                                Layout.fillWidth: true
                                PanelTitle { text: "Speech models"; symbol: "download" }
                                ActionButton { symbol: "folder"; text: "Open file"; onClicked: backend.chooseWhisperFile() }
                            }
                            ModelList {
                                whisper: true
                                onRequestDownload: offer => window.ask("Download Whisper model",
                                    "Download ggml-" + offer.name + ".bin (" + offer.size + ")?",
                                    "Download", function() { backend.downloadWhisperModel(offer.name) })
                            }
                        }
                    }
                }
            }
            PageHost {
                sourceComponent: Component {
                    PageFrame {
                        title: "Question bank"
                        property int bankSection: 0
                        id: bankSettings
                        onVisibleChanged: if (!visible) bankSection = 0
                        RowLayout {
                            Layout.fillWidth: true
                            Repeater {
                                model: [["download", "Downloads"], ["folder", "Sources"], ["sliders", "Matching"]]
                                ActionButton {
                                    required property int index
                                    required property var modelData
                                    symbol: modelData[0]
                                    objectName: "bankSection-" + index
                                    text: modelData[1]
                                    selected: bankSettings.bankSection === index
                                    onClicked: bankSettings.bankSection = index
                                }
                            }
                            Item { Layout.fillWidth: true }
                            StateBadge {
                                text: backend.questionBankCount + " questions"
                                tone: backend.questionBankCount ? Theme.good : Theme.muted
                            }
                        }
                        GlassCard {
                            Layout.fillWidth: true
                            visible: bankSettings.bankSection === 0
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
                                                : "WAV · " + (offer.modelData.bytes / 1000000).toFixed(1) + " MB"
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
                                    ActionButton {
                                        symbol: offer.busy ? "close" : "download"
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
                            visible: bankSettings.bankSection === 1
                            Layout.fillWidth: true
                            PanelTitle { text: "Source files"; symbol: "folder" }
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
                                ActionButton { symbol: "plus"; text: "Add JSON files"; prominent: true; onClicked: backend.chooseQuestionBankFiles() }
                                AppButton {
                                    text: "Refresh all"
                                    enabled: backend.questionBankPaths.length > 0
                                    onClicked: backend.refreshQuestionBank()
                                }
                            }
                            Label {
                                visible: backend.questionBankPaths.length > 1
                                text: "For duplicates, the first file supplies the answer."
                                color: Theme.muted
                                font.pixelSize: 12
                            }
                        }
                        GlassCard {
                            visible: bankSettings.bankSection === 2
                            Layout.fillWidth: true
                            RowLayout {
                                Layout.fillWidth: true
                                PanelTitle { text: "Question matching"; symbol: "sliders" }
                                ActionButton {
                                    symbol: "refresh"
                                    text: "Reset defaults"
                                    onClicked: backend.setMatchTuning(0.25, 0.75, 0.80, 0.05)
                                }
                            }
                            Label {
                                text: backend.meaningStatus
                                color: window.problemColor(text)
                                font.pixelSize: Theme.fontBody
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }
                            GridLayout {
                                Layout.fillWidth: true
                                columns: 2
                                uniformCellWidths: true
                                columnSpacing: 24
                                rowSpacing: 10
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2
                                    Label { text: "Shared wording   " + wordSlider.value.toFixed(2); color: Theme.text; font.pixelSize: 13 }
                                    MatchSlider {
                                        id: wordSlider
                                        Layout.fillWidth: true
                                        Accessible.name: "Shared wording"
                                        from: 0
                                        to: 1
                                        stepSize: 0.01
                                        Component.onCompleted: value = backend.matchLexical
                                        onMoved: backend.setMatchTuning(value, meaningSlider.value, confirmSlider.value, gapSlider.value)
                                    }
                                }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2
                                    Label { text: "Similar meaning   " + meaningSlider.value.toFixed(2); color: Theme.text; font.pixelSize: 13 }
                                    MatchSlider {
                                        id: meaningSlider
                                        Layout.fillWidth: true
                                        Accessible.name: "Similar meaning"
                                        from: 0
                                        to: 1
                                        stepSize: 0.01
                                        Component.onCompleted: value = backend.matchSemantic
                                        onMoved: backend.setMatchTuning(wordSlider.value, value, confirmSlider.value, gapSlider.value)
                                    }
                                }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2
                                    Label { text: "Minimum match score   " + confirmSlider.value.toFixed(2); color: Theme.text; font.pixelSize: 13 }
                                    MatchSlider {
                                        id: confirmSlider
                                        Layout.fillWidth: true
                                        Accessible.name: "Minimum match score"
                                        from: 0
                                        to: 1
                                        stepSize: 0.01
                                        Component.onCompleted: value = backend.matchConfirm
                                        onMoved: backend.setMatchTuning(wordSlider.value, meaningSlider.value, value, gapSlider.value)
                                    }
                                }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2
                                    Label { text: "Lead over next match   " + gapSlider.value.toFixed(2); color: Theme.text; font.pixelSize: 13 }
                                    MatchSlider {
                                        id: gapSlider
                                        Layout.fillWidth: true
                                        Accessible.name: "Lead over next match"
                                        from: 0
                                        to: 0.4
                                        stepSize: 0.01
                                        Component.onCompleted: value = backend.matchGap
                                        onMoved: backend.setMatchTuning(wordSlider.value, meaningSlider.value, confirmSlider.value, value)
                                    }
                                }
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
                        }
                    }
                }
            }

            PageHost {
                sourceComponent: Component {
                    PageFrame {
                        title: "API & privacy"
                        GlassCard {
                            Layout.fillWidth: true
                            RowLayout {
                                Layout.fillWidth: true
                                PanelTitle { text: "OpenAI API key"; symbol: "key" }
                                StateBadge { text: backend.apiKeyState; tone: backend.apiKeyState === "Not set" ? Theme.muted : Theme.good }
                            }
                            Label {
                                text: "API use is billed separately from ChatGPT."
                                color: Theme.muted
                                font.pixelSize: 13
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
                                ActionButton { symbol: "shield"; text: "Save securely"; enabled: !!apiKey.text; prominent: true; onClicked: backend.saveApiKey(apiKey.text, false) }
                                AppButton { text: "Session only"; enabled: !!apiKey.text; onClicked: backend.saveApiKey(apiKey.text, true) }
                                AppButton { text: "Test connection"; onClicked: backend.testApiConnection() }
                            }
                        }
                        GlassCard {
                            PanelTitle { text: "Speaking style"; symbol: "chat" }
                            Layout.fillWidth: true
                            TextField {
                                Layout.fillWidth: true
                                implicitHeight: Theme.controlHeight
                                font.pixelSize: Theme.fontBody
                                placeholderText: "Speaking style"
                                text: backend.preference("style", "Concise, specific, and spoken naturally.")
                                onEditingFinished: backend.setPreference("style", text)
                            }
                        }
                        GlassCard {
                            Layout.fillWidth: true
                            RowLayout {
                                Layout.fillWidth: true
                                PanelTitle { text: "Transcript retention"; symbol: "shield" }
                                StateBadge { text: "Off by default"; tone: Theme.good }
                                ActionButton { text: "Live session"; symbol: "right"; onClicked: window.switchSection("live") }
                            }
                            Label {
                                text: "Saving a transcript requires permission for each session."
                                color: Theme.muted
                                font.pixelSize: 13
                            }
                        }
                    }
                }
            }

            PageHost {
                sourceComponent: Component { GoogleSettings { onCreateProfile: createDialog.open() } }
            }

            PageHost {
                sourceComponent: Component { DiagnosticsPage {} }
            }
            PageHost {
                sourceComponent: Component { DevelopmentPage {} }
            }
        }
        }
        StatusStrip {
            onDiagnostics: window.switchSetting(window.diagnosticsIndex)
            onAccountRequested: window.switchSetting(window.settingsTabs.indexOf("Account"))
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
                            window.switchSetting(window.settingsTabs.indexOf("Account"))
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
        asynchronous: true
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
        asynchronous: true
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
