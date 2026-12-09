import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Window {
    id: overlay
    visible: true
    title: "Interview Copilot"
    color: "transparent"
    flags: Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.WindowDoesNotAcceptFocus
    minimumWidth: 340
    minimumHeight: barOnly ? 42 : 260
    palette.windowText: Theme.text
    palette.text: Theme.text
    palette.buttonText: Theme.text
    palette.window: Theme.bg

    property bool ready: false
    property bool barOnly: false
    property bool settingsOpen: false
    property bool preparedOpen: true
    property bool refinedOpen: true
    property bool compact: false
    property bool animations: true
    property int answerFont: 16
    property real panelOpacity: 0.62
    property real shownMatch: backend.matchConfidence
    property string shownAnswer: backend.preparedAnswer
    property real answerOpacity: 1
    property bool manualDrag: false
    property point dragAnchor
    property real fullHeight: 620
    property var screens: []

    readonly property string phase: {
        if (backend.paused)
            return "Paused"
        if (backend.transcribing)
            return "Transcribing"
        if (backend.audioLevel > 0.02)
            return "Hearing"
        return "Waiting"
    }
    readonly property bool showRefined: !compact && (backend.refinementEnabled || backend.answerSource === "generated" || backend.refinedAnswer.length > 0 || backend.refining)
    readonly property color matchColor: shownMatch >= 0.7 ? Theme.good : (shownMatch >= 0.42 ? Theme.warn : Theme.muted)

    Behavior on shownMatch {
        enabled: overlay.animations
        NumberAnimation { duration: 180; easing.type: Easing.OutCubic }
    }

    function pref(key, fallback) {
        const value = backend.preference(key, fallback)
        return value.length ? value : fallback
    }

    function restore() {
        x = Number(pref("overlay.x", "16"))
        y = Number(pref("overlay.y", "16"))
        width = Math.max(340, Number(pref("overlay.width", "500")))
        fullHeight = Math.max(260, Number(pref("overlay.height", "620")))
        height = fullHeight
        panelOpacity = Math.min(0.95, Math.max(0.35, Number(pref("overlay.opacity", "0.62"))))
        answerFont = Math.min(22, Math.max(13, Number(pref("overlay.font", "16"))))
        compact = pref("overlay.compact", "0") === "1"
        animations = pref("overlay.animations", "1") !== "0"
        preparedOpen = pref("overlay.preparedOpen", "1") !== "0"
        refinedOpen = pref("overlay.refinedOpen", "1") !== "0"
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

    function questionHtml() {
        if (backend.questionStatus === "identifying" || (!backend.recognizedQuestion.length && !backend.predictedQuestion.length))
            return "<span style='color:#a7b0c0'>Still identifying the question</span>"
        let body = ""
        if (backend.recognizedQuestion.length)
            body += html(backend.recognizedQuestion)
        if (backend.predictedQuestion.length) {
            if (body.length)
                body += " "
            body += "<span style='color:#a7b0c0'>" + html(backend.predictedQuestion) + "</span>"
        }
        return body
    }

    function beginDrag(mouse) {
        if (startSystemMove()) {
            manualDrag = false
            return
        }
        manualDrag = true
        dragAnchor = Qt.point(mouse.x, mouse.y)
    }

    Component.onCompleted: restore()
    onXChanged: memory.restart()
    onYChanged: memory.restart()
    onWidthChanged: memory.restart()
    onHeightChanged: {
        if (!barOnly)
            fullHeight = height
        memory.restart()
    }
    onShownAnswerChanged: {
        if (!ready || !animations)
            return
        answerOpacity = 0.55
        answerFade.start()
    }

    Timer {
        id: memory
        interval: 400
        repeat: false
        onTriggered: overlay.remember()
    }
    NumberAnimation {
        id: answerFade
        target: overlay
        property: "answerOpacity"
        to: 1
        duration: 140
    }

    Rectangle {
        anchors.fill: parent
        radius: 12
        color: Qt.rgba(0.07, 0.08, 0.1, overlay.panelOpacity)
        border.width: 1
        border.color: Qt.rgba(1, 1, 1, 0.18)

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 10
            spacing: 8

            Item {
                Layout.fillWidth: true
                implicitHeight: bar.implicitHeight
                MouseArea {
                    anchors.fill: parent
                    z: 0
                    cursorShape: Qt.SizeAllCursor
                    preventStealing: true
                    onPressed: function(mouse) { overlay.beginDrag(mouse) }
                    onPositionChanged: function(mouse) {
                        if (!overlay.manualDrag)
                            return
                        overlay.x += mouse.x - overlay.dragAnchor.x
                        overlay.y += mouse.y - overlay.dragAnchor.y
                    }
                    onReleased: overlay.manualDrag = false
                }
                RowLayout {
                    id: bar
                    z: 1
                    anchors.left: parent.left
                    anchors.right: parent.right
                    spacing: 8
                    Label {
                        text: "Interview Copilot"
                        color: Theme.text
                        font.pixelSize: Theme.fontSmall
                        font.bold: true
                    }
                    Label {
                        text: overlay.phase
                        color: overlay.phase === "Paused" ? Theme.warn : Theme.muted
                        font.pixelSize: Theme.fontSmall
                    }
                    Row {
                        spacing: 2
                        Layout.preferredHeight: 14
                        Repeater {
                            model: 4
                            Rectangle {
                                required property int index
                                width: 3
                                radius: 1
                                y: 14 - height
                                color: overlay.phase === "Waiting" || overlay.phase === "Paused" ? Theme.line : Theme.text
                                height: overlay.phase === "Waiting" || overlay.phase === "Paused"
                                        ? 3
                                        : Math.max(3, Math.min(14, 3 + backend.audioLevel * (46 + index * 18)))
                            }
                        }
                    }
                    Item { Layout.fillWidth: true }
                    Label {
                        text: backend.examplePlayback === "playing" ? "Pause example WAV" : "Play example WAV"
                        color: Theme.text
                        font.pixelSize: Theme.fontSmall
                        MouseArea {
                            anchors.fill: parent
                            anchors.margins: -4
                            onClicked: backend.toggleExampleWav()
                        }
                    }
                    Label {
                        text: backend.paused ? "Resume" : "Pause"
                        color: Theme.text
                        font.pixelSize: Theme.fontSmall
                        MouseArea {
                            anchors.fill: parent
                            anchors.margins: -4
                            onClicked: backend.togglePause()
                        }
                    }
                    Label {
                        text: "Aa"
                        color: overlay.settingsOpen ? Theme.text : Theme.muted
                        font.pixelSize: Theme.fontSmall
                        MouseArea {
                            anchors.fill: parent
                            anchors.margins: -4
                            onClicked: {
                                overlay.settingsOpen = !overlay.settingsOpen
                                if (overlay.settingsOpen)
                                    overlay.screens = backend.displayScreens()
                            }
                        }
                    }
                    Label {
                        text: overlay.barOnly ? "+" : "–"
                        color: Theme.muted
                        font.pixelSize: Theme.fontSmall
                        MouseArea {
                            anchors.fill: parent
                            anchors.margins: -4
                            onClicked: {
                                overlay.barOnly = !overlay.barOnly
                                overlay.height = overlay.barOnly ? 42 : overlay.fullHeight
                            }
                        }
                    }
                    Label {
                        text: "×"
                        color: Theme.muted
                        font.pixelSize: Theme.fontBody
                        MouseArea {
                            anchors.fill: parent
                            anchors.margins: -4
                            onClicked: backend.stopSession()
                        }
                    }
                }
            }

            ColumnLayout {
                visible: overlay.settingsOpen && !overlay.barOnly
                Layout.fillWidth: true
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

            Item {
                visible: !overlay.barOnly
                Layout.fillWidth: true
                Layout.preferredHeight: overlay.answerFont + 28
                clip: true
                Flow {
                    width: parent.width
                    spacing: 5
                    Label {
                        visible: backend.transcriptWords.length === 0
                        text: overlay.phase === "Paused" ? "Listening is paused" : (overlay.phase === "Hearing" ? "Hearing speech" : (overlay.phase === "Transcribing" ? "Transcribing" : "Waiting for speech"))
                        color: Theme.muted
                        font.pixelSize: overlay.answerFont - 2
                    }
                    Repeater {
                        model: backend.transcriptWords
                        Label {
                            required property var modelData
                            text: modelData.text
                            color: modelData.confirmed ? Theme.text : Theme.muted
                            font.pixelSize: overlay.answerFont - 2
                            font.bold: !modelData.confirmed
                        }
                    }
                }
            }

            RowLayout {
                visible: !overlay.barOnly
                Layout.fillWidth: true
                Text {
                    Layout.fillWidth: true
                    text: overlay.questionHtml()
                    textFormat: Text.RichText
                    wrapMode: Text.WordWrap
                    color: Theme.text
                    font.pixelSize: overlay.answerFont - 1
                }
                Label {
                    text: "Match " + Math.round(overlay.shownMatch * 100)
                    color: overlay.matchColor
                    font.pixelSize: Theme.fontSmall
                    font.bold: true
                }
            }

            Flickable {
                visible: !overlay.barOnly
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                contentWidth: width
                contentHeight: body.implicitHeight
                flickableDirection: Flickable.VerticalFlick
                boundsBehavior: Flickable.StopAtBounds

                ColumnLayout {
                    id: body
                    width: parent.width
                    spacing: 8

                    Label {
                        text: backend.answerFromEarlier ? "Previous answer" : "Prepared"
                        color: backend.answerFromEarlier ? Theme.warn : Theme.muted
                        font.pixelSize: Theme.fontSmall
                        MouseArea {
                            anchors.fill: parent
                            anchors.margins: -2
                            onClicked: {
                                overlay.preparedOpen = !overlay.preparedOpen
                                backend.setPreference("overlay.preparedOpen", overlay.preparedOpen ? "1" : "0")
                            }
                        }
                    }
                    Text {
                        visible: overlay.preparedOpen
                        Layout.fillWidth: true
                        text: overlay.shownAnswer.length ? overlay.shownAnswer : "Waiting for a reliable match"
                        wrapMode: Text.WordWrap
                        color: Theme.text
                        font.pixelSize: overlay.answerFont + 2
                        opacity: overlay.answerOpacity
                    }

                    Label {
                        visible: overlay.showRefined
                        text: (backend.answerSource === "generated" ? "Generated" : "Refined") + (backend.refining ? "…" : "")
                        color: Theme.muted
                        font.pixelSize: Theme.fontSmall
                        MouseArea {
                            anchors.fill: parent
                            anchors.margins: -2
                            onClicked: {
                                overlay.refinedOpen = !overlay.refinedOpen
                                backend.setPreference("overlay.refinedOpen", overlay.refinedOpen ? "1" : "0")
                            }
                        }
                    }
                    Text {
                        visible: overlay.showRefined && overlay.refinedOpen
                        Layout.fillWidth: true
                        text: backend.refinedAnswer.length ? backend.refinedAnswer : (backend.refining ? "Refining the prepared answer" : "")
                        wrapMode: Text.WordWrap
                        color: backend.answerSource === "generated" ? Theme.warn : Theme.text
                        font.pixelSize: overlay.answerFont
                    }
                }
            }
        }
    }

    MouseArea {
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        width: 16
        height: 16
        cursorShape: Qt.SizeFDiagCursor
        property point start
        property size origin
        onPressed: function(mouse) {
            start = Qt.point(mouse.x, mouse.y)
            origin = Qt.size(overlay.width, overlay.height)
        }
        onPositionChanged: function(mouse) {
            overlay.barOnly = false
            overlay.width = Math.max(overlay.minimumWidth, origin.width + mouse.x - start.x)
            overlay.height = Math.max(260, origin.height + mouse.y - start.y)
        }
    }
}
