import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Superday

Window {
    id: overlay
    signal snapRequested()
    property bool placing: false
    property string placementError: ""
    property string targetScreen: ""
    title: "Superday Question Overlay"
    color: "transparent"
    visible: false
    flags: Qt.Window | Qt.FramelessWindowHint | (backend.overlayUsesWayland ? 0 : Qt.WindowStaysOnTopHint)
    transientParent: null
    minimumWidth: 340
    minimumHeight: barOnly ? 44 : 260
    palette.windowText: Theme.text
    palette.text: Theme.text
    palette.buttonText: Theme.text
    palette.window: Theme.panel
    palette.highlight: Theme.accent

    property bool ready: false
    property bool barOnly: false
    property bool keepAbove: !backend.overlayUsesWayland
    property bool keepAbovePending: false
    property string keepAboveError: ""
    property bool settingsOpen: false
    property string expanded: ""
    property bool compact: false
    property bool animations: true
    property bool blurRequested: true
    property bool blurActive: false
    property int answerFont: Theme.fontBody
    property real panelOpacity: defaultOpacity
    property real fullHeight: 390
    property point dragAnchor
    property bool manualDrag: false
    property var screens: []
    property int revealedCharacters: 0
    property string lastStreamText: ""

    readonly property bool tight: compact || height < 330
    readonly property int frameRadius: backend.overlayFrameRadius
    readonly property real defaultOpacity: 0.65
    readonly property real unblurredMinimumOpacity: 0.74
    readonly property string currentAnswer: backend.decisionPreview || backend.liveAnswer || backend.refinedAnswer || backend.preparedAnswer
    readonly property bool showingPreviousDuringRecovery: backend.recoveredQuestionIndex >= 0
        && !currentAnswer.length && backend.previousDisplayed.length > 0
    readonly property string answer: currentAnswer || (showingPreviousDuringRecovery ? backend.previousDisplayed : "")
    readonly property string answerKey: backend.displayAnswerKey
    readonly property string question: backend.decisionPreview ? backend.transcript : backend.liveQuestion || backend.predictedQuestion
    readonly property string captureStatus: backend.paused ? "Paused"
        : backend.waitingForZoom ? "Waiting for Zoom"
        : backend.sessionState === "error" ? "Audio error"
        : backend.transcribing ? "Transcribing"
        : backend.sessionState === "connecting" || backend.sessionState === "reconnecting" ? "Connecting audio"
        : backend.sessionOpen || backend.examplePlayback === "playing" || backend.sessionState === "listening" || backend.sessionState === "speech"
            ? (backend.audioDevice === "Zoom only" ? "Zoom only" : "Listening") : "Practice"
    readonly property bool captureActive: captureStatus === "Listening" || captureStatus === "Zoom only" || captureStatus === "Transcribing"
    // ChatGPT can decide and answer in one call. Other providers may stream a reply.
    readonly property bool waitingForAnswer: (backend.checkingQuestion && !backend.decisionPreview)
        || (backend.refining && !currentAnswer.length)
    readonly property string shownAnswer: {
        if (!reveal.running)
            return answer
        let end = revealedCharacters
        const last = answer.charCodeAt(end - 1)
        if (last >= 0xd800 && last <= 0xdbff)
            ++end
        return answer.slice(0, end)
    }
    readonly property string answerStatus: backend.recoveryStatus
        || (showingPreviousDuringRecovery && backend.liveAnswerError ? backend.liveAnswerError : "")
        || (backend.decisionPreview ? "Writing answer" : backend.checkingQuestion ? "Checking question" : "")
        || (backend.refining
        ? (backend.preparedAnswer.length ? "Refining answer" : answer.length ? "Writing answer" : "Thinking")
        : answer.length ? (backend.collecting ? "Last answer" : "Answer ready")
        : backend.liveQuestion.length ? "Answer unavailable" : "Waiting for a question")
    readonly property string answerSourceLabel: !answer.length ? ""
        : backend.decisionPreview ? "AI"
        : showingPreviousDuringRecovery || backend.checkingQuestion ? "Previous answer"
        : backend.answerSource === "generated" ? "AI"
        : backend.answerSource === "edited" ? "Adapted"
        : backend.answerSource === "talk_track" ? "Talk Track" : "Question Bank"
    readonly property color statusColor: backend.refining || backend.checkingQuestion ? Theme.accent
        : backend.verificationWarning ? Theme.warn : answer.length ? Theme.good : backend.liveAnswerError.length ? Theme.danger : Theme.muted
    readonly property string transcriptLine: backend.transcript.replace(/\s+/g, " ").trim()
    readonly property color frameColor: Qt.rgba(0.105, 0.098, 0.092, frameAlpha)
    readonly property color ringColor: Qt.rgba(0.92, 0.74, 0.56, 0.46)
    readonly property real frameAlpha: blurRequested && !blurActive
        ? Math.max(panelOpacity, unblurredMinimumOpacity) : panelOpacity

    function numericPreference(key, fallback, low, high) {
        const value = Number(backend.preference(key, String(fallback)))
        return Number.isFinite(value) ? Math.min(high, Math.max(low, value)) : fallback
    }

    function restore() {
        x = numericPreference("overlay.x", 16, -32768, 32767)
        y = numericPreference("overlay.y", 16, -32768, 32767)
        width = numericPreference("overlay.width", 490, minimumWidth, 3600)
        fullHeight = numericPreference("overlay.height", 390, 260, 2160)
        height = fullHeight
        answerFont = numericPreference("overlay.font", Theme.fontBody, 13, 25)
        panelOpacity = numericPreference("overlay.opacity", defaultOpacity, 0.52, 0.96)
        compact = backend.preference("overlay.compact", "0") === "1"
        animations = backend.preference("overlay.animations", "1") !== "0"
        blurRequested = backend.preference("overlay.blur", "1") !== "0"
        ready = true
        blurUpdate.restart()
    }

    function remember() {
        if (!ready || barOnly)
            return
        backend.setPreference("overlay.width", String(Math.round(width)))
        if (!backend.sessionOpen) {
            backend.setPreference("overlay.x", String(Math.round(x)))
            backend.setPreference("overlay.y", String(Math.round(y)))
            backend.setPreference("overlay.height", String(Math.round(height)))
        }
    }

    function updateText() {
        if (!ready)
            return
        reveal.stop()
        const finishingStream = lastStreamText.length && answer.startsWith(lastStreamText)
        if (backend.decisionPreview && !lastStreamText.length)
            answerPane.contentY = 0
        lastStreamText = backend.decisionPreview
        // Already-streaming text and previous answers should never queue behind a reveal.
        if (finishingStream || !animations || !visible || barOnly || settingsOpen || answer.length <= 10
                || showingPreviousDuringRecovery || backend.checkingQuestion
                || (backend.refining && backend.liveAnswer.length))
            return
        revealedCharacters = Math.min(36, Math.max(8, Math.ceil(answer.length / 4)))
        reveal.from = revealedCharacters
        reveal.to = answer.length
        reveal.duration = Math.min(120, 2 * answer.length)
        reveal.start()
    }

    function preferredArea() {
        const screens = backend.displayScreens()
        const preferred = backend.preference("overlay.display", "")
        const localName = screen ? screen.name : ""
        let fallback = null
        for (let i = 0; i < screens.length; ++i) {
            const candidate = screens[i]
            if (!candidate || candidate.availableWidth <= 0 || candidate.availableHeight <= 0)
                continue
            if (candidate.name === preferred)
                return candidate
            if (!fallback && candidate.name === localName)
                fallback = candidate
            if (!fallback)
                fallback = candidate
        }
        return fallback
    }

    function showTopLeft() {
        const area = preferredArea()
        opacity = 1
        // Wayland ignores a client position and can fail to map a toplevel whose
        // position was set before the first show. Map first, then place.
        visible = true
        show()
        raise()
        if (!area)
            return
        const nextWidth = Math.min(Math.max(width, minimumWidth), area.availableWidth)
        const top = Math.max(minimumHeight, Math.floor(area.availableHeight / 2))
        if (!backend.overlayUsesWayland) {
            x = area.availableX
            y = area.availableY
        }
        width = nextWidth
        height = top
    }

    function setBarOnly(value) {
        if (value) {
            fullHeight = height
            barOnly = true
            height = 44
        } else {
            barOnly = false
            height = Math.max(260, fullHeight)
        }
    }

    Component.onCompleted: {
        restore()
        if (backend.sessionOpen)
            showTopLeft()
        else {
            opacity = 1
            visible = true
        }
    }
    onAnswerChanged: updateText()
    onAnimationsChanged: if (ready && !animations) reveal.stop()
    onAnswerKeyChanged: {
        if (ready) {
            expanded = ""
            answerPane.contentY = 0
            detailPane.contentY = 0
        }
    }
    onVisibleChanged: if (visible && ready) blurUpdate.restart()
    onClosing: Qt.callLater(backend.stopSession)
    onBlurRequestedChanged: if (ready) blurUpdate.restart()
    onSettingsOpenChanged: if (ready) blurUpdate.restart()
    onXChanged: if (ready) memory.restart()
    onYChanged: if (ready) memory.restart()
    onWidthChanged: if (ready) { memory.restart(); blurUpdate.restart() }
    onHeightChanged: if (ready) {
        if (!barOnly && height >= 260)
            fullHeight = height
        memory.restart()
        blurUpdate.restart()
    }

    Connections {
        target: backend
        function onOverlayKeepAboveFinished(window, known, enabled, error) {
            if (window !== overlay)
                return
            if (known)
                overlay.keepAbove = enabled
            overlay.keepAbovePending = false
            overlay.keepAboveError = error
        }
    }

    Timer { id: memory; interval: 420; onTriggered: overlay.remember() }
    Timer {
        id: blurUpdate
        interval: 100
        onTriggered: {
            if (answerCard.visible) {
                const topLeft = answerCard.mapToItem(overlay.contentItem, 0, 0)
                const area = Qt.rect(topLeft.x, topLeft.y, answerCard.width, answerCard.height)
                overlay.blurActive = backend.setOverlayBlur(overlay, overlay.blurRequested, area, answerCard.radius)
            } else {
                const area = Qt.rect(0, 0, overlay.width, overlay.height)
                overlay.blurActive = backend.setOverlayBlur(overlay, overlay.blurRequested, area, overlay.frameRadius)
            }
        }
    }
    NumberAnimation {
        id: reveal
        target: overlay
        property: "revealedCharacters"
        easing.type: Easing.OutQuad
    }

    component CopyableText: TextEdit {
        id: field
        readOnly: true
        selectByMouse: true
        selectByKeyboard: true
        persistentSelection: true
        wrapMode: TextEdit.Wrap
        textFormat: TextEdit.PlainText
        selectionColor: Theme.accentSurface
        selectedTextColor: Theme.text
        TapHandler {
            acceptedButtons: Qt.RightButton
            onTapped: copyMenu.popup()
        }
        Menu {
            id: copyMenu
            MenuItem {
                text: "Copy selection"
                enabled: field.selectionEnd > field.selectionStart
                onTriggered: field.copy()
            }
            MenuItem {
                text: "Copy all"
                onTriggered: {
                    field.selectAll()
                    field.copy()
                    field.deselect()
                }
            }
        }
    }

    component HeaderAction: AppButton {
        required property string hint
        Accessible.name: hint
        implicitWidth: 29
        implicitHeight: 29
        leftPadding: 5
        rightPadding: 5
        topPadding: 1
        bottomPadding: 1
        font.pixelSize: 15
        quiet: true
        // In the 44 px bar Qt places the tooltip over the button and it eats clicks.
        ToolTip.visible: !overlay.barOnly && visible && hovered
        ToolTip.text: hint
        ToolTip.delay: 350
    }

    component ReadingPane: Flickable {
        id: pane
        clip: true
        interactive: false
        boundsBehavior: Flickable.StopAtBounds
        contentWidth: width
        ScrollBar.vertical: ScrollBar {
            id: paneBar
            interactive: true
            policy: pane.contentHeight > pane.height + 1 ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
            width: 10
            padding: 2
            contentItem: Rectangle {
                implicitWidth: 4
                radius: 2
                color: paneBar.pressed ? Theme.accent : "#937b65"
            }
        }
        WheelHandler {
            acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
            onWheel: function(event) {
                const bottom = Math.max(0, pane.contentHeight - pane.height)
                const delta = event.pixelDelta.y || event.angleDelta.y * 0.38
                const position = Math.max(0, Math.min(bottom, pane.contentY - delta))
                if (position !== pane.contentY) {
                    pane.contentY = position
                    event.accepted = true
                }
            }
        }
    }

    GlassEdge {
        id: questionFrame
        anchors.fill: parent
        radius: overlay.frameRadius
        objectName: "questionFrame"
        color: overlay.frameColor
        border.width: 1
        border.color: overlay.ringColor

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: overlay.tight || overlay.barOnly ? 8 : 12
            spacing: overlay.tight ? 4 : 7

            RowLayout {
                objectName: "overlayTopBar"
                Layout.fillWidth: true
                Layout.preferredHeight: 28
                Layout.maximumHeight: 28
                spacing: 3

                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 4
                        spacing: 7
                        Rectangle {
                            implicitWidth: 6
                            implicitHeight: 6
                            radius: 3
                            color: overlay.captureStatus === "Audio error" ? Theme.danger
                                   : overlay.captureActive ? Theme.accent : Theme.muted
                        }
                        Label {
                            text: overlay.barOnly && backend.history.active ? backend.history.status : overlay.captureStatus
                            color: Theme.text
                            font.pixelSize: Theme.fontSmall
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                        ProgressBar {
                            id: audioMeter
                            Accessible.name: "Audio level"
                            visible: overlay.captureActive && parent.width >= 145
                            Layout.preferredWidth: overlay.tight ? 32 : 48
                            value: Math.max(0, Math.min(1, backend.audioLevel * 8))
                            background: Rectangle {
                                implicitHeight: 3
                                radius: 2
                                color: Qt.rgba(1, 1, 1, 0.15)
                            }
                            contentItem: Item {
                                implicitHeight: 3
                                Rectangle {
                                    width: parent.width * audioMeter.visualPosition
                                    height: parent.height
                                    radius: 2
                                    color: Theme.accent
                                }
                            }
                        }
                    }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.SizeAllCursor
                        onPressed: function(mouse) {
                            overlay.manualDrag = !overlay.startSystemMove()
                            overlay.dragAnchor = Qt.point(mouse.x, mouse.y)
                        }
                        onPositionChanged: function(mouse) {
                            if (overlay.manualDrag) {
                                overlay.x += mouse.x - overlay.dragAnchor.x
                                overlay.y += mouse.y - overlay.dragAnchor.y
                            }
                        }
                        onReleased: overlay.manualDrag = false
                        onCanceled: overlay.manualDrag = false
                    }
                }

                HeaderAction {
                    objectName: "recoverQuestion"
                    text: "Recover"
                    hint: "Recover a question from the last 15 seconds"
                    implicitWidth: 64
                    font.pixelSize: Theme.fontSmall
                    visible: backend.sessionOpen || backend.canRecoverQuestion || backend.recoveringQuestion
                    enabled: backend.canRecoverQuestion
                    onClicked: {
                        overlay.settingsOpen = false
                        if (overlay.barOnly)
                            overlay.setBarOnly(false)
                        backend.recoverRecentQuestion()
                    }
                }
                HeaderAction {
                    visible: backend.sessionOpen
                    objectName: "showNotes"
                    text: "Notes"; hint: "Show notes overlay"
                    implicitWidth: 45
                    font.pixelSize: Theme.fontSmall
                    onClicked: backend.showNotes()
                }
                HeaderAction { text: backend.paused ? "▸" : "Ⅱ"; hint: backend.paused ? "Resume" : "Pause"; onClicked: backend.togglePause() }
                HeaderAction {
                    text: "Aa"; hint: "Overlay settings"; selected: overlay.settingsOpen
                    onClicked: {
                        if (overlay.barOnly)
                            overlay.setBarOnly(false)
                        overlay.settingsOpen = !overlay.settingsOpen
                        if (overlay.settingsOpen)
                            overlay.screens = backend.displayScreens()
                    }
                }
                HeaderAction { text: overlay.barOnly ? "+" : "−"; hint: overlay.barOnly ? "Expand" : "Minimize"; onClicked: overlay.setBarOnly(!overlay.barOnly) }
                HeaderAction { text: "×"; hint: "Close session"; onClicked: backend.stopSession() }
            }

            RowLayout {
                visible: backend.history.active && !overlay.barOnly
                Layout.fillWidth: true
                spacing: 4
                Label {
                    Layout.fillWidth: true
                    text: backend.history.warning || backend.history.status
                    color: backend.history.warning ? Theme.warn : Theme.accent
                    elide: Text.ElideRight
                    font.pixelSize: 11
                }
                HeaderAction {
                    visible: backend.history.both
                    enabled: !backend.history.paused
                    implicitWidth: 72
                    text: backend.history.muted ? "Unmute mic" : "Mute mic"
                    hint: "Control your transcript microphone independently of Zoom"
                    font.pixelSize: 11
                    onClicked: backend.history.toggleMute()
                }
                HeaderAction {
                    enabled: !backend.paused
                    implicitWidth: 92
                    text: backend.history.paused ? "Resume saving" : "Pause saving"
                    hint: "Keep live answers running while saving is paused"
                    font.pixelSize: 11
                    onClicked: backend.history.toggleSaving()
                }
            }

            Loader {
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: overlay.settingsOpen && !overlay.barOnly
                active: visible
                sourceComponent: Component {
                    ScrollView {
                        clip: true
                        contentWidth: availableWidth
                        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                        ColumnLayout {
                            width: parent.width
                            spacing: 5
                            Label { text: "Overlay settings"; color: Theme.text; font.weight: Font.DemiBold }
                            Switch {
                                objectName: "overlayKeepAboveSwitch"
                                text: "Keep above other windows"
                                checked: overlay.keepAbove
                                enabled: !overlay.keepAbovePending
                                onToggled: {
                                    const requested = checked
                                    checked = Qt.binding(function() { return overlay.keepAbove })
                                    overlay.keepAboveError = ""
                                    overlay.keepAbovePending = true
                                    backend.setOverlayKeepAbove(overlay, requested)
                                }
                            }
                            Label {
                                visible: overlay.keepAbovePending || overlay.keepAboveError.length > 0
                                text: overlay.keepAbovePending ? "Applying window stacking…" : overlay.keepAboveError
                                color: Theme.muted
                                textFormat: Text.PlainText
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }
                            Label { text: "Text size · " + overlay.answerFont; color: Theme.muted }
                            Slider {
                                Layout.fillWidth: true
                                from: 13; to: 25; stepSize: 1
                                value: overlay.answerFont
                                onMoved: overlay.answerFont = Math.round(value)
                                onPressedChanged: if (!pressed) backend.setPreference("overlay.font", String(overlay.answerFont))
                            }
                            Label { text: "Background opacity"; color: Theme.muted }
                            Slider {
                                Layout.fillWidth: true
                                from: overlay.blurRequested && !overlay.blurActive ? overlay.unblurredMinimumOpacity : 0.52
                                to: 0.96
                                value: overlay.panelOpacity
                                onMoved: overlay.panelOpacity = value
                                onPressedChanged: if (!pressed) backend.setPreference("overlay.opacity", overlay.panelOpacity.toFixed(2))
                            }
                            CheckBox {
                                text: overlay.blurRequested && !overlay.blurActive ? "Background blur unavailable on this desktop" : "Frosted background"
                                checked: overlay.blurRequested
                                onToggled: {
                                    overlay.blurRequested = checked
                                    backend.setPreference("overlay.blur", checked ? "1" : "0")
                                }
                            }
                            Flow {
                                Layout.fillWidth: true
                                CheckBox {
                                    text: "Compact"
                                    checked: overlay.compact
                                    onToggled: {
                                        overlay.compact = checked
                                        backend.setPreference("overlay.compact", checked ? "1" : "0")
                                    }
                                }
                                CheckBox {
                                    text: "Motion"
                                    checked: overlay.animations
                                    onToggled: {
                                        overlay.animations = checked
                                        backend.setPreference("overlay.animations", checked ? "1" : "0")
                                    }
                                }
                                CheckBox {
                                    text: "Refine saved answers"
                                    checked: backend.refinementEnabled
                                    onToggled: backend.setRefinementEnabled(checked)
                                }
                            }
                            Label { text: backend.sessionOpen ? "Overlay display" : "Display"; color: Theme.muted }
                            ComboBox {
                                Layout.fillWidth: true
                                model: overlay.screens
                                currentIndex: Math.max(0, overlay.screens.findIndex(s => s.name === (overlay.targetScreen || overlay.screen.name)))
                                textRole: "name"
                                onActivated: function(index) {
                                    const screen = overlay.screens[index]
                                    if (screen) {
                                        backend.setPreference("overlay.display", screen.name)
                                        if (backend.sessionOpen) overlay.snapRequested()
                                        else {
                                            overlay.x = screen.x + 16
                                            overlay.y = screen.y + 16
                                        }
                                    }
                                }
                            }
                            AppButton {
                                objectName: "snapOverlays"
                                visible: backend.sessionOpen
                                enabled: !overlay.placing
                                text: overlay.placing ? "Arranging…" : "Snap overlays to left edge"
                                onClicked: overlay.snapRequested()
                            }
                            Label {
                                visible: !!overlay.placementError
                                text: overlay.placementError
                                Layout.fillWidth: true
                                wrapMode: Text.Wrap
                                color: Theme.warn
                            }
                            AppButton {
                                text: backend.examplePlayback === "playing" ? "Pause example recording" : "Play example recording"
                                onClicked: backend.toggleExampleWav()
                            }
                        }
                    }
                }
            }

            ColumnLayout {
                visible: !overlay.settingsOpen && !overlay.barOnly
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: overlay.tight ? 4 : 7

                Label {
                    objectName: "transcriptLine"
                    text: overlay.transcriptLine || "Waiting for speech…"
                    textFormat: Text.PlainText
                    color: Theme.muted
                    font.pixelSize: Theme.fontSmall
                    elide: Text.ElideLeft
                    Layout.leftMargin: 4
                    Layout.rightMargin: 4
                    Layout.fillWidth: true
                }

                RowLayout {
                    visible: backend.recoveredQuestionIndex >= 0 || backend.recoveredQuestions.length > 0
                    Layout.fillWidth: true
                    spacing: 5
                    Label {
                        text: backend.recoveredQuestionIndex >= 0 ? backend.recoveredQuestions[backend.recoveredQuestionIndex] || "" : "Recovered questions"
                        textFormat: Text.PlainText
                        color: Theme.text
                        font.pixelSize: Theme.fontSmall
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                        ToolTip.text: text
                        ToolTip.visible: hovered.hovered && truncated
                        HoverHandler { id: hovered }
                    }
                    ComboBox {
                        objectName: "recoveredQuestionPicker"
                        Accessible.name: "Recovered questions"
                        visible: count > 1 || (count > 0 && backend.recoveredQuestionIndex < 0)
                        model: backend.recoveredQuestions
                        currentIndex: backend.recoveredQuestionIndex
                        displayText: currentIndex < 0 ? "Choose" : (currentIndex + 1) + " / " + count
                        popup.width: Math.max(width, overlay.width - 35)
                        popup.x: width - popup.width
                        ToolTip.text: "Switch recovered question"
                        ToolTip.visible: visible && hovered
                        Layout.preferredWidth: 74
                        implicitHeight: 25
                        font.pixelSize: Theme.fontSmall
                        onActivated: function(index) { backend.chooseRecoveredQuestion(index) }
                    }
                }

                GlassEdge {
                    id: answerCard
                    glowSource: questionFrame.glowSource
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    radius: 9
                    color: Qt.rgba(0.04, 0.035, 0.03, 0.23)
                    border.color: Qt.rgba(1, 0.90, 0.80, 0.16)
                    onYChanged: if (overlay.ready) blurUpdate.restart()
                    onHeightChanged: if (overlay.ready) blurUpdate.restart()

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: overlay.tight ? 8 : 12
                        spacing: 5

                        RowLayout {
                            Layout.fillWidth: true
                            Label {
                                objectName: "answerStatus"
                                text: overlay.answerStatus
                                color: overlay.statusColor
                                font.pixelSize: Theme.fontSmall
                                font.weight: Font.DemiBold
                                Layout.fillWidth: true
                                elide: Text.ElideRight
                                ToolTip.text: text
                                ToolTip.visible: answerStatusHover.hovered && truncated
                                HoverHandler { id: answerStatusHover }
                            }
                            Label {
                                text: overlay.answerSourceLabel
                                visible: text.length > 0
                                color: Theme.muted
                                font.pixelSize: Theme.fontSmall
                            }
                            AppButton {
                                text: "Retry"
                                visible: backend.liveAnswerError.length > 0 && backend.liveGenerationEnabled && !backend.refining
                                enabled: !backend.collecting && !backend.paused
                                quiet: true
                                implicitHeight: 23
                                font.pixelSize: Theme.fontSmall
                                onClicked: backend.retryLiveAnswer()
                            }
                        }

                        Label {
                            Layout.fillWidth: true
                            visible: text.length > 0
                            text: overlay.showingPreviousDuringRecovery || backend.decisionPreview ? "" : backend.verificationWarning
                            textFormat: Text.PlainText
                            wrapMode: Text.WordWrap
                            color: Theme.warn
                            font.pixelSize: Theme.fontSmall
                            font.weight: Font.DemiBold
                        }

                        ProgressBar {
                            id: processing
                            Accessible.name: overlay.answerStatus
                            opacity: backend.recoveringQuestion || (backend.refining && !overlay.waitingForAnswer) ? 1 : 0
                            indeterminate: true
                            Layout.fillWidth: true
                            Layout.preferredHeight: 2
                            padding: 0
                            background: Rectangle { radius: 1; color: Qt.rgba(0.94, 0.72, 0.49, 0.20) }
                            contentItem: Item {
                                clip: true
                                Rectangle {
                                    id: progressSegment
                                    width: parent.width / 3
                                    height: parent.height
                                    radius: 1
                                    color: Theme.accent
                                    x: 0
                                    NumberAnimation on x {
                                        running: processing.visible && processing.opacity > 0 && overlay.animations
                                        from: -progressSegment.width
                                        to: processing.availableWidth
                                        duration: 1050
                                        loops: Animation.Infinite
                                        onStopped: progressSegment.x = 0
                                    }
                                }
                            }
                        }

                        Item {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            clip: true
                            ReadingPane {
                                id: answerPane
                                objectName: "answerPane"
                                anchors.fill: parent
                                visible: !skeleton.visible || skeleton.withPrevious
                                anchors.bottomMargin: skeleton.visible && skeleton.withPrevious ? skeleton.height + 4 : 0
                                contentHeight: answerText.implicitHeight
                                CopyableText {
                                    id: answerText
                                    width: Math.max(0, answerPane.width - 12)
                                    font.pixelSize: overlay.answerFont
                                    color: overlay.shownAnswer.length ? Theme.text : Theme.muted
                                    text: overlay.shownAnswer || (backend.refining ? "" : backend.liveAnswerError ||
                                          (backend.liveQuestion.length ? (backend.liveGenerationEnabled ? "No answer returned." : "Choose a live answer provider in Settings.") : ""))
                                }
                            }

                            Column {
                                id: skeleton
                                objectName: "answerSkeleton"
                                readonly property bool withPrevious: overlay.shownAnswer.length > 0
                                visible: overlay.waitingForAnswer
                                y: withPrevious ? Math.min(answerPane.contentHeight + 12,
                                                           Math.max(0, parent.height - height)) : 0
                                width: parent.width
                                spacing: withPrevious ? 4 : 9
                                topPadding: withPrevious ? 0 : 6
                                Repeater {
                                    model: skeleton.withPrevious ? [0.55, 0.38] : [0.92, 0.79, 0.55]
                                    Rectangle {
                                        required property real modelData
                                        width: skeleton.width * modelData
                                        height: skeleton.withPrevious ? 5 : 7
                                        radius: 4
                                        color: Theme.accent
                                        opacity: 0.23
                                        SequentialAnimation on opacity {
                                            running: skeleton.visible && overlay.animations
                                            loops: Animation.Infinite
                                            NumberAnimation { to: 0.46; duration: 570; easing.type: Easing.InOutSine }
                                            NumberAnimation { to: 0.23; duration: 570; easing.type: Easing.InOutSine }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 4
                    AppButton {
                        text: overlay.expanded === "details" ? "Hide details" : "Details"
                        selected: overlay.expanded === "details"
                        quiet: true
                        implicitHeight: 24
                        font.pixelSize: Theme.fontSmall
                        onClicked: {
                            overlay.expanded = overlay.expanded === "details" ? "" : "details"
                            detailPane.contentY = 0
                        }
                    }
                    AppButton {
                        objectName: "historyToggle"
                        text: overlay.expanded === "previous" ? "Hide previous" : "Previous answer"
                        selected: overlay.expanded === "previous"
                        visible: backend.previousDisplayed.length > 0 || backend.previousQuestion.length > 0
                        quiet: true
                        implicitHeight: 24
                        font.pixelSize: Theme.fontSmall
                        onClicked: {
                            overlay.expanded = overlay.expanded === "previous" ? "" : "previous"
                            detailPane.contentY = 0
                        }
                    }
                    Item { Layout.fillWidth: true; Layout.minimumWidth: 18 }
                }

                ReadingPane {
                    id: detailPane
                    objectName: "detailPane"
                    visible: overlay.expanded.length > 0
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.min(Math.max(detailText.implicitHeight, 30), overlay.height * (overlay.tight ? 0.17 : 0.26))
                    contentHeight: detailText.implicitHeight
                    CopyableText {
                        id: detailText
                        width: Math.max(0, detailPane.width - 14)
                        font.pixelSize: Theme.fontSmall + 1
                        color: Theme.muted
                        text: overlay.expanded === "previous"
                            ? [backend.previousQuestion, backend.previousDisplayed].filter(Boolean).join("\n\n")
                            : [overlay.question ? "Question: " + overlay.question : "Waiting for the full question…",
                               backend.confirmedQuestion && backend.confirmedQuestion !== overlay.question
                                   ? "Bank match: " + backend.confirmedQuestion : "",
                               backend.matchConfidence > 0 ? "Match score " + Math.round(backend.matchConfidence * 100) + "/100" : "",
                               backend.transcript || ""].filter(Boolean).join("\n\n")
                    }
                }
            }
        }
    }

    OverlayResize { targetWindow: overlay }
}
