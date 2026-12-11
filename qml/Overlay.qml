import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Window {
    id: overlay
    visible: true
    title: "Interview Copilot"
    color: "transparent"
    flags: Qt.Window | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint
    transientParent: null
    minimumWidth: 340
    minimumHeight: barOnly ? 42 : 260
    palette.windowText: Theme.text
    palette.text: Theme.text
    palette.buttonText: Theme.text
    palette.window: Theme.bg

    property bool ready: false
    property bool barOnly: false
    property bool settingsOpen: false
    property bool historyOpen: false
    property bool compact: false
    property bool animations: true
    property int answerFont: 16
    property real panelOpacity: 0.90
    property bool manualDrag: false
    property point dragAnchor
    property real fullHeight: 410
    property var screens: []
    readonly property bool tight: compact || height < 330
    readonly property bool listening: !backend.paused && backend.sessionState !== "stopped" && backend.sessionState !== "error"
    readonly property string answer: backend.liveAnswer || backend.refinedAnswer || backend.preparedAnswer
    readonly property string answerState: backend.refining ? "Writing" : answer.length ? "Ready"
        : backend.liveQuestion.length ? "Unavailable" : "Waiting"
    readonly property color stateColor: answerState === "Ready" ? "#88ddbb" :
        answerState === "Writing" ? "#e7bc83" : Theme.muted

    function pref(key, fallback) {
        const value = backend.preference(key, fallback)
        return value.length ? value : fallback
    }

    function restore() {
        x = Number(pref("overlay.x", "16"))
        y = Number(pref("overlay.y", "16"))
        width = Math.max(340, Number(pref("overlay.width", "500")))
        fullHeight = Math.max(260, Number(pref("overlay.height", "410")))
        height = fullHeight
        panelOpacity = Math.min(0.95, Math.max(0.35, Number(pref("overlay.opacity", "0.90"))))
        answerFont = Math.min(22, Math.max(13, Number(pref("overlay.font", "16"))))
        compact = pref("overlay.compact", "0") === "1"
        animations = pref("overlay.animations", "1") !== "0"
        ready = true
    }

    function remember() {
        if (!ready || barOnly)
            return
        backend.setPreference("overlay.x", String(Math.round(x)))
        backend.setPreference("overlay.y", String(Math.round(y)))
        backend.setPreference("overlay.width", String(Math.round(width)))
        backend.setPreference("overlay.height", String(Math.round(height)))
        backend.setPreference("overlay.screen", Screen.name)
    }

    function html(text) {
        return text.replace(/&/g, "&amp;").replace(/</g, "&lt;")
    }

    function beginDrag(mouse) {
        if (startSystemMove()) {
            manualDrag = false
            return
        }
        manualDrag = true
        dragAnchor = Qt.point(mouse.x, mouse.y)
    }

    Component.onCompleted: {
        transientParent = null
        restore()
    }
    onVisibleChanged: if (visible)
        transientParent = null
    onXChanged: memory.restart()
    onYChanged: memory.restart()
    onWidthChanged: memory.restart()
    onHeightChanged: {
        if (!barOnly)
            fullHeight = height
        memory.restart()
    }
    readonly property string answerKey: backend.displayAnswerKey
    onAnswerKeyChanged: {
        if (ready) {
            historyOpen = false
            historyPane.contentY = 0
            answerPane.contentY = 0
            questionPane.contentY = 0
        }
    }
    onAnswerStateChanged: {
        if (ready && animations && answerState === "Ready")
            settleFade.restart()
    }

    Timer { id: memory; interval: 400; onTriggered: overlay.remember() }
    NumberAnimation { id: settleFade; target: answerText; property: "opacity"; from: 0.72; to: 1; duration: 180 }

    component CopyableText: TextEdit {
        id: field
        readOnly: true
        selectByMouse: true
        selectByKeyboard: true
        activeFocusOnPress: true
        persistentSelection: true
        wrapMode: TextEdit.Wrap
        textFormat: TextEdit.PlainText
        selectionColor: "#426780"
        selectedTextColor: "white"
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

    component HeaderAction: ToolButton {
        required property string hint
        Accessible.name: hint
        implicitWidth: 32
        implicitHeight: 30
        padding: 0
        focusPolicy: Qt.NoFocus
        hoverEnabled: true
        ToolTip.visible: hovered
        ToolTip.text: hint
        contentItem: Text {
            text: parent.text
            font.pixelSize: 16
            color: Theme.text
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle { radius: 5; color: parent.hovered ? Theme.panelAlt : "transparent" }
    }

    Rectangle {
        anchors.fill: parent
        radius: 12
        color: Qt.rgba(0.052, 0.068, 0.089, overlay.panelOpacity)
        border.color: "#46505e"
        ColumnLayout {
            anchors.fill: parent
            anchors.margins: overlay.barOnly ? 5 : 10
            spacing: overlay.tight ? 4 : 7

            RowLayout {
                Layout.fillWidth: true
                Layout.preferredHeight: 30
                Layout.maximumHeight: 30
                spacing: 2
                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Row {
                        x: 6
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 8
                        Rectangle {
                            width: 8; height: 8; radius: 4
                            anchors.verticalCenter: parent.verticalCenter
                            color: overlay.listening ? "#86bed1" : Theme.muted
                            opacity: overlay.listening && backend.audioLevel > 0.02 ? 1 : 0.55
                            Behavior on opacity { enabled: overlay.animations; NumberAnimation { duration: 150 } }
                        }
                        Label {
                            text: backend.paused ? "Paused" : backend.sessionState === "error" ? "Audio error" :
                                backend.sessionState === "stopped" ? "Stopped" : backend.transcribing ? "Transcribing" : "Listening"
                            color: Theme.text; font.bold: true
                        }
                    }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.SizeAllCursor
                        onPressed: function(mouse) { overlay.beginDrag(mouse) }
                        onPositionChanged: function(mouse) {
                            if (overlay.manualDrag) {
                                overlay.x += mouse.x - overlay.dragAnchor.x
                                overlay.y += mouse.y - overlay.dragAnchor.y
                            }
                        }
                        onReleased: overlay.manualDrag = false
                    }
                }
                HeaderAction { text: backend.paused ? "▶" : "Ⅱ"; hint: backend.paused ? "Resume" : "Pause"; onClicked: backend.togglePause() }
                HeaderAction {
                    text: "Aa"; hint: "Display settings"
                    onClicked: {
                        overlay.settingsOpen = !overlay.settingsOpen
                        if (overlay.settingsOpen) overlay.screens = backend.displayScreens()
                    }
                }
                HeaderAction {
                    text: overlay.barOnly ? "+" : "−"; hint: overlay.barOnly ? "Expand" : "Minimize"
                    onClicked: {
                        overlay.barOnly = !overlay.barOnly
                        overlay.height = overlay.barOnly ? 42 : overlay.fullHeight
                    }
                }
                HeaderAction { text: "×"; hint: "Close session"; onClicked: backend.stopSession() }
            }
            Flickable {
                visible: overlay.settingsOpen && !overlay.barOnly
                Layout.fillWidth: true
                Layout.fillHeight: true
                contentWidth: width
                contentHeight: settings.implicitHeight
                clip: true
                ScrollBar.vertical: ScrollBar {}
                ColumnLayout {
                    id: settings
                    width: parent.width - 12
                    spacing: 6
                    Label { text: "Font " + overlay.answerFont; color: Theme.muted; font.pixelSize: Theme.fontSmall }
                    Slider {
                        Layout.fillWidth: true
                        from: 13
                        to: 22
                        stepSize: 1
                        value: overlay.answerFont
                        onMoved: {
                            overlay.answerFont = Math.round(value)
                            backend.setPreference("overlay.font", String(overlay.answerFont))
                        }
                    }
                    Label { text: "Opacity"; color: Theme.muted; font.pixelSize: Theme.fontSmall }
                    Slider {
                        Layout.fillWidth: true
                        from: 0.35
                        to: 0.95
                        value: overlay.panelOpacity
                        onMoved: {
                            overlay.panelOpacity = value
                            backend.setPreference("overlay.opacity", value.toFixed(2))
                        }
                    }
                    Button {
                        text: backend.examplePlayback === "playing" ? "Pause example recording" : "Play example recording"
                        onClicked: backend.toggleExampleWav()
                    }
                    ComboBox {
                        Layout.fillWidth: true
                        model: overlay.screens
                        textRole: "name"
                        onActivated: function(index) {
                            const row = overlay.screens[index]
                            if (!row)
                                return
                            overlay.x = row.x + 16
                            overlay.y = row.y + 16
                            backend.setPreference("overlay.screen", row.name)
                        }
                    }
                    RowLayout {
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
                            text: "Refine"
                            checked: backend.refinementEnabled
                            onToggled: backend.setRefinementEnabled(checked)
                        }
                    }
                }
            }

            ColumnLayout {
                visible: !overlay.settingsOpen && !overlay.barOnly
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: overlay.tight ? 4 : 7

                // Fixed viewports: decoder revisions never move the reading area.
                Rectangle {
                    Layout.fillWidth: true
                    visible: !(overlay.tight && overlay.historyOpen)
                    Layout.preferredHeight: overlay.tight ? overlay.answerFont + 16 : 64
                    radius: 6
                    color: "#1c2933"
                    RowLayout {
                        anchors.fill: parent; anchors.margins: 6
                        Label { text: "LIVE"; color: "#97c3d0"; font.pixelSize: 10; font.bold: true; font.letterSpacing: 1 }
                        Flickable {
                            id: livePane
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            clip: true
                            interactive: false
                            contentWidth: width
                            contentHeight: liveText.implicitHeight
                            function follow() { contentY = Math.max(0, contentHeight - height) }
                            onContentHeightChanged: follow()
                            onHeightChanged: follow()
                            CopyableText {
                                id: liveText
                                width: livePane.width
                                textFormat: TextEdit.RichText
                                wrapMode: TextEdit.Wrap
                                font.pixelSize: overlay.answerFont - 2
                                color: "#c9d9df"
                                text: backend.transcriptWords.length ? backend.transcriptWords.map(w =>
                                    w.confirmed ? overlay.html(w.text) : "<font color='#9ab0bc'><i>" + overlay.html(w.text) + "</i></font>").join(" ")
                                    : "Waiting for speech…"
                            }
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    Label { text: !backend.liveQuestion.length ? "Possible question" : backend.collecting ? "Last confirmed question" : "Confirmed question"; color: Theme.muted; font.pixelSize: 12 }
                    Item { Layout.fillWidth: true }
                    Label {
                        text: backend.matchConfidence > 0 ? "Live match  " + Math.round(backend.matchConfidence * 100) + "/100" : ""
                        color: Theme.muted; font.pixelSize: 11
                    }
                }
                Flickable {
                    id: questionPane
                    objectName: "questionPane"
                    Layout.fillWidth: true
                    Layout.preferredHeight: overlay.tight ? overlay.answerFont * 2.6 : Math.min(86, overlay.height * 0.16)
                    clip: true
                    interactive: false
                    contentWidth: width; contentHeight: questionText.implicitHeight
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar {}
                    CopyableText {
                        id: questionText
                        width: questionPane.width - 12
                        textFormat: TextEdit.PlainText
                        wrapMode: TextEdit.Wrap
                        text: backend.confirmedQuestion.length ? backend.confirmedQuestion
                              : backend.liveQuestion.length ? "No matching prepared question"
                              : (backend.predictedQuestion || "Waiting for the full question…")
                        color: backend.confirmedQuestion.length ? Theme.text : Theme.muted
                        font.pixelSize: overlay.answerFont
                    }
                }

                Rectangle {
                    Layout.fillWidth: true; Layout.fillHeight: true
                    radius: 8; color: "#202832"
                    ColumnLayout {
                        anchors.fill: parent; anchors.margins: overlay.tight ? 7 : 12
                        spacing: 5
                        RowLayout {
                            Layout.fillWidth: true
                            Rectangle {
                                id: stateMark
                                width: 3; height: 12; radius: 1.5; color: overlay.stateColor
                                SequentialAnimation on opacity {
                                    running: overlay.animations && overlay.answerState === "Writing"
                                    loops: Animation.Infinite
                                    NumberAnimation { to: 0.4; duration: 480 }
                                    NumberAnimation { to: 1; duration: 480 }
                                    onStopped: stateMark.opacity = 1
                                }
                            }
                            Label {
                                text: overlay.answerState === "Ready" ? (backend.collecting ? "Previous answer" : "Answer ready") : overlay.answerState === "Writing" ? "Writing answer…" :
                                    overlay.answerState === "Unavailable" ? "Answer unavailable" : "Answer"
                                color: overlay.stateColor; font.bold: true; font.pixelSize: 13
                            }
                            Item { Layout.fillWidth: true }
                            ToolButton {
                                text: "Retry"
                                visible: backend.liveAnswerError.length > 0 && backend.refinementEnabled && !backend.refining
                                enabled: !backend.collecting && !backend.paused
                                focusPolicy: Qt.NoFocus
                                onClicked: backend.retryLiveAnswer()
                            }
                            Label {
                                text: !overlay.answer.length ? "" : backend.answerSource === "generated" ? "AI" :
                                    backend.answerSource === "edited" ? "Adapted" :
                                    backend.answerSource === "talk_track" ? "Talk track" : "Answer bank"
                                color: Theme.muted; font.pixelSize: 11
                            }
                        }
                        Flickable {
                            id: answerPane
                            objectName: "answerPane"
                            Layout.fillWidth: true; Layout.fillHeight: true
                            clip: true
                            interactive: false
                            contentWidth: width; contentHeight: answerText.implicitHeight
                            boundsBehavior: Flickable.StopAtBounds
                            ScrollBar.vertical: ScrollBar {}
                            CopyableText {
                                id: answerText
                                width: answerPane.width - 10
                                textFormat: TextEdit.PlainText
                                text: overlay.answer || (overlay.answerState === "Unavailable" ?
                                    (backend.refinementEnabled ? backend.liveAnswerError || "No answer returned for this question."
                                                               : "No bank match. Live refinement is off.") : "")
                                color: overlay.answer.length ? Theme.text : Theme.muted
                                font.pixelSize: overlay.answerFont + 1
                                wrapMode: TextEdit.Wrap
                            }
                        }
                    }
                }

                ToolButton {
                    id: historyToggle
                    objectName: "historyToggle"
                    visible: backend.previousDisplayed.length > 0 || backend.previousQuestion.length > 0
                    text: (overlay.historyOpen ? "▾  " : "▸  ") + "Previous answer"
                    Accessible.name: overlay.historyOpen ? "Collapse previous answer" : "Expand previous answer"
                    focusPolicy: Qt.NoFocus
                    Layout.preferredHeight: 24
                    onClicked: {
                        overlay.historyOpen = !overlay.historyOpen
                        historyPane.contentY = 0
                    }
                }
                Flickable {
                    id: historyPane
                    objectName: "historyPane"
                    visible: historyToggle.visible && overlay.historyOpen
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.min(Math.max(historyText.implicitHeight, 48), overlay.height * 0.42)
                    clip: true
                    interactive: false
                    contentWidth: width
                    contentHeight: historyText.implicitHeight
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar {}
                    CopyableText {
                        id: historyText
                        width: historyPane.width - 16
                        text: backend.previousDisplayed.length
                              ? (backend.previousQuestion.length ? backend.previousQuestion + "\n\n" + backend.previousDisplayed : backend.previousDisplayed)
                              : backend.previousQuestion
                        color: Theme.muted
                        font.pixelSize: overlay.answerFont
                    }
                }
            }
        }
    }

    MouseArea {
        id: resizeGrip
        objectName: "resizeGrip"
        visible: !overlay.barOnly
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        z: 3
        width: 22
        height: 22
        cursorShape: Qt.SizeFDiagCursor
        preventStealing: true
        property point start
        property size origin
        Label {
            anchors.centerIn: parent
            text: "◢"
            color: Theme.muted
            font.pixelSize: 11
        }
        onPressed: function(mouse) {
            start = mapToGlobal(mouse.x, mouse.y)
            origin = Qt.size(overlay.width, overlay.height)
        }
        onPositionChanged: function(mouse) {
            if (!pressed)
                return
            const now = mapToGlobal(mouse.x, mouse.y)
            overlay.width = Math.max(overlay.minimumWidth, origin.width + now.x - start.x)
            overlay.height = Math.max(overlay.minimumHeight, origin.height + now.y - start.y)
        }
    }

    MouseArea {
        visible: !overlay.barOnly
        z: 2
        anchors.top: parent.top
        anchors.topMargin: 46
        anchors.bottom: resizeGrip.top
        anchors.right: parent.right
        width: 8
        cursorShape: Qt.SizeHorCursor
        preventStealing: true
        property point start
        property real origin
        onPressed: function(mouse) {
            start = mapToGlobal(mouse.x, mouse.y)
            origin = overlay.width
        }
        onPositionChanged: function(mouse) {
            if (!pressed)
                return
            const now = mapToGlobal(mouse.x, mouse.y)
            overlay.width = Math.max(overlay.minimumWidth, origin + now.x - start.x)
        }
    }

    MouseArea {
        visible: !overlay.barOnly
        z: 2
        anchors.left: parent.left
        anchors.right: resizeGrip.left
        anchors.bottom: parent.bottom
        height: 8
        cursorShape: Qt.SizeVerCursor
        preventStealing: true
        property point start
        property real origin
        onPressed: function(mouse) {
            start = mapToGlobal(mouse.x, mouse.y)
            origin = overlay.height
        }
        onPositionChanged: function(mouse) {
            if (!pressed)
                return
            const now = mapToGlobal(mouse.x, mouse.y)
            overlay.height = Math.max(overlay.minimumHeight, origin + now.y - start.y)
        }
    }
}
