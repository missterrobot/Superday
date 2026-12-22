import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Shapes
import Superday

Window {
    id: notes
    title: "Superday Notes Overlay"
    flags: Qt.Window | Qt.FramelessWindowHint | (backend.overlayUsesWayland ? 0 : Qt.WindowStaysOnTopHint)
    transientParent: null
    color: "transparent"
    visible: false
    width: 490
    height: 390
    minimumWidth: 340
    minimumHeight: barOnly ? 44 : 260
    palette.text: Theme.text
    palette.windowText: Theme.text
    palette.buttonText: Theme.text
    palette.window: Theme.panel
    palette.base: Theme.panel
    palette.highlight: Theme.accent
    palette.highlightedText: Theme.ink
    palette.placeholderText: Theme.muted

    property bool barOnly: false
    property int expandedHeight: 350
    property bool settings: false
    property bool keepAbove: !backend.overlayUsesWayland
    property bool pending: false
    property bool userHide: false
    property string error: ""
    property var questionOverlay: null
    readonly property int readingSize: questionOverlay ? questionOverlay.answerFont : Theme.fontBody
    property int section: 0
    property var asked: []
    readonly property var labels: ["Notes", "Questions to ask", "Intro", "Outro"]
    readonly property var questions: backend.liveMaterials.questions || []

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

    function showBottomLeft() {
        transientParent = null
        opacity = 1
        const area = preferredArea()
        if (area && !backend.overlayUsesWayland) {
            const nextWidth = Math.min(Math.max(width, minimumWidth), area.availableWidth)
            const top = Math.floor(area.availableHeight / 2)
            x = area.availableX
            y = area.availableY + top
            width = nextWidth
            height = Math.max(minimumHeight, area.availableHeight - top)
        }
        visible = true
        show()
        raise()
        if (!area || !backend.overlayUsesWayland)
            return
        const nextWidth = Math.min(Math.max(width, minimumWidth), area.availableWidth)
        const top = Math.floor(area.availableHeight / 2)
        width = nextWidth
        height = Math.max(minimumHeight, area.availableHeight - top)
    }

    function toggleBar() {
        if (barOnly) {
            barOnly = false
            height = expandedHeight
        } else {
            expandedHeight = height
            barOnly = true
            height = 44
        }
    }
    function select(index) {
        if (barOnly) toggleBar()
        settings = false
        section = section === index ? -1 : index
        if (section === 0) pad.forceActiveFocus()
        else drag.forceActiveFocus()
    }
    function hideNotes() {
        userHide = true
        hide()
    }
    onClosing: function(event) {
        event.accepted = false
        backend.flushCallNotes()
        if (userHide)
            hide()
        else
            Qt.callLater(showBottomLeft)
    }
    Connections {
        target: backend
        function onNotesRequested() {
            if (notes.barOnly) notes.toggleBar()
            if (notes.questionOverlay)
                notes.questionOverlay.snapRequested()
            else
                notes.show()
            notes.raise()
            notes.requestActivate()
        }
        function onOverlayKeepAboveFinished(window, known, enabled, problem) {
            if (window !== notes) return
            if (known) notes.keepAbove = enabled
            notes.pending = false
            notes.error = problem
        }
    }

    component Tool: AppButton {
        required property string hint
        Accessible.name: hint
        implicitWidth: 30
        implicitHeight: 28
        quiet: true
        padding: 2
        leftPadding: 2
        rightPadding: 2
        font.pixelSize: 15
        ToolTip.visible: hovered
        ToolTip.delay: 350
        ToolTip.text: hint
    }

    component SectionHeader: AbstractButton {
        id: heading
        required property int number
        readonly property bool expanded: notes.section === number
        objectName: "notesSection" + number
        text: notes.labels[number]
        Accessible.name: text
        Layout.fillWidth: true
        Layout.preferredHeight: notes.height < 330 ? 28 : 32
        hoverEnabled: true
        onClicked: notes.select(number)
        background: ButtonSurface {
            hovered: heading.enabled && heading.hovered
            color: heading.hovered || heading.visualFocus ? "#16ffffff" : "transparent"
            GlassEdge {
                glowSource: notesFrame.glowSource
                anchors.top: parent.top
                width: parent.width
                height: 1
                color: "#27ffffff"
            }
        }
        contentItem: RowLayout {
            spacing: 7
                Shape {
                Layout.leftMargin: 5
                Layout.preferredWidth: 14
                Layout.preferredHeight: 14
                ShapePath {
                    strokeWidth: 1.6
                    strokeColor: heading.expanded ? Theme.accent : Theme.muted
                    fillColor: "transparent"
                    capStyle: ShapePath.RoundCap
                    joinStyle: ShapePath.RoundJoin
                    PathSvg { path: heading.expanded ? "M3 5 L7 9 L11 5" : "M5 3 L9 7 L5 11" }
                }
            }
            Label {
                Layout.fillWidth: true
                text: heading.text
                color: heading.expanded ? Theme.accent : Theme.text
                font.weight: Font.DemiBold
                font.pixelSize: Theme.fontSmall
            }
        }
    }

    component Paragraph: ScrollView {
        id: paragraph
        required property bool intro
        clip: true
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.minimumHeight: 0
        TextArea {
            objectName: "notesParagraph"
            readOnly: true
            selectByMouse: true
            textFormat: TextEdit.PlainText
            wrapMode: TextEdit.Wrap
            text: (paragraph.intro ? backend.liveMaterials.intro : backend.liveMaterials.outro) || ""
            placeholderText: "Write your " + (paragraph.intro ? "intro" : "outro") + " in Workspace → Preparation."
            placeholderTextColor: Theme.muted
            font.pixelSize: notes.readingSize
            color: Theme.text
            background: null
            onTextChanged: cursorPosition = 0
        }
    }

    GlassEdge {
        id: notesFrame
        objectName: "notesFrame"
        anchors.fill: parent
        radius: backend.overlayFrameRadius
        color: notes.questionOverlay ? notes.questionOverlay.frameColor : Qt.rgba(0.105, 0.098, 0.092, 0.74)
        border.width: 1
        border.color: notes.questionOverlay ? notes.questionOverlay.ringColor : Qt.rgba(0.92, 0.74, 0.56, 0.46)
        ColumnLayout {
            anchors.fill: parent
            anchors.margins: notes.barOnly || notes.height < 330 ? 8 : 12
            spacing: 4
            RowLayout {
                Layout.fillWidth: true
                Layout.maximumHeight: 28
                spacing: 3
                Layout.preferredHeight: 28
                Item {
                    id: drag
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Label {
                        anchors.fill: parent
                        verticalAlignment: Text.AlignVCenter
                        text: notes.settings ? "Notes settings" : "Interview notes"
                        color: Theme.text
                        font.weight: Font.DemiBold
                        font.pixelSize: Theme.fontSmall
                        elide: Text.ElideRight
                    }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.SizeAllCursor
                        property point origin
                        property bool manual: false
                        onPressed: function(mouse) {
                            manual = !notes.startSystemMove()
                            origin = Qt.point(mouse.x, mouse.y)
                        }
                        onPositionChanged: function(mouse) {
                            if (pressed && manual) {
                                notes.x += mouse.x - origin.x
                                notes.y += mouse.y - origin.y
                            }
                        }
                    }
                }
                Label {
                    visible: notes.section === 0 && !notes.settings && !notes.barOnly
                    Layout.maximumWidth: Math.max(90, notes.width - 200)
                    elide: Text.ElideRight
                    text: backend.noteSaveStatus
                    font.pixelSize: 11
                    color: text.includes("failed") ? Theme.danger : Theme.muted
                }
                Tool {
                    text: "Aa"
                    hint: "Notes settings"
                    selected: notes.settings
                    onClicked: {
                        if (notes.barOnly) notes.toggleBar()
                        notes.settings = !notes.settings
                    }
                }
                Tool { text: notes.barOnly ? "+" : "−"; hint: notes.barOnly ? "Expand" : "Collapse"; onClicked: notes.toggleBar() }
                Tool { text: "×"; hint: "Hide notes"; onClicked: notes.hideNotes() }
            }

            ColumnLayout {
                visible: !notes.barOnly && !notes.settings
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 2
                SectionHeader { number: 2 }
                Paragraph { intro: true; visible: notes.section === 2 }
                SectionHeader { number: 0 }
                ScrollView {
                    visible: notes.section === 0
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.minimumHeight: 0
                    clip: true
                    TextArea {
                        id: pad
                        objectName: "callNotepad"
                        wrapMode: TextEdit.Wrap
                        textFormat: TextEdit.RichText
                        selectByMouse: true
                        font.pixelSize: notes.readingSize
                        font.bold: false
                        color: Theme.text
                        placeholderText: "Take notes…"
                        placeholderTextColor: Theme.muted
                        background: null
                        // With no selection, apply bold to the next insertion at this caret.
                        property int boldAt: -1
                        property int previousLength: 0
                        Keys.onPressed: function(event) {
                            if (event.modifiers === Qt.ControlModifier && event.key === Qt.Key_B) {
                                if (!event.isAutoRepeat) {
                                    if (selectionStart === selectionEnd)
                                        boldAt = boldAt === cursorPosition ? -1 : cursorPosition
                                    else
                                        backend.toggleNoteBold(textDocument, selectionStart, selectionEnd, false)
                                }
                                event.accepted = true
                            } else if (event.modifiers === Qt.ControlModifier && event.key === Qt.Key_Period) {
                                if (!event.isAutoRepeat)
                                    backend.toggleNoteBullets(textDocument, selectionStart, selectionEnd, false)
                                event.accepted = true
                            } else if (event.modifiers === Qt.NoModifier
                                       && (event.key === Qt.Key_Return || event.key === Qt.Key_Enter)) {
                                event.accepted = backend.toggleNoteBullets(textDocument, selectionStart, selectionEnd, true)
                            }
                        }
                        onCursorPositionChanged: {
                            if (length === previousLength && cursorPosition !== boldAt)
                                boldAt = -1
                        }
                        onTextChanged: {
                            const added = length - previousLength
                            previousLength = length
                            if (boldAt >= 0 && added !== 0) {
                                const start = boldAt
                                boldAt = -1
                                if (added > 0)
                                    backend.toggleNoteBold(textDocument, start, start + added, true)
                            }
                            backend.editCallDocument(textDocument)
                        }
                        onActiveFocusChanged: if (!activeFocus) backend.flushCallNotes()
                    }
                }
                SectionHeader { number: 1 }
                ScrollView {
                    visible: notes.section === 1
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.minimumHeight: 0
                    id: list
                    clip: true
                    contentWidth: availableWidth
                    ColumnLayout {
                        width: list.availableWidth
                        spacing: 2
                        Label {
                            visible: !notes.questions.length
                            text: "Add questions in Workspace → Preparation → My questions."
                            color: Theme.muted
                            wrapMode: Text.Wrap
                            Layout.fillWidth: true
                            font.pixelSize: notes.readingSize
                        }
                        Repeater {
                            model: notes.questions
                            CheckBox {
                                id: question
                                required property string modelData
                                required property int index
                                objectName: "askedQuestion" + index
                                Layout.fillWidth: true
                                font.pixelSize: notes.readingSize
                                text: modelData
                                Accessible.name: modelData
                                indicator: GlassEdge {
                                    glowSource: notesFrame.glowSource
                                    x: 3
                                    y: 8
                                    implicitWidth: 16
                                    implicitHeight: 16
                                    radius: 5
                                    color: question.checked ? Theme.accent : Theme.panel
                                    border.color: question.checked || question.visualFocus ? Theme.accent : Theme.muted
                                    Text {
                                        anchors.centerIn: parent
                                        text: question.checked ? "✓" : ""
                                        color: Theme.ink
                                        font.weight: Font.Bold
                                    }
                                }
                                checked: notes.asked.includes(modelData)
                                onToggled: {
                                    notes.asked = checked ? notes.asked.concat([modelData]) : notes.asked.filter(q => q !== modelData)
                                }
                                contentItem: Text {
                                    leftPadding: question.indicator.width + 10
                                    text: question.modelData
                                    textFormat: Text.PlainText
                                    color: question.checked ? Theme.muted : Theme.text
                                    font.strikeout: question.checked
                                    font.pixelSize: notes.readingSize
                                    wrapMode: Text.Wrap
                                }
                            }
                        }
                    }
                }
                SectionHeader { number: 3 }
                Paragraph { intro: false; visible: notes.section === 3 }
                Item { visible: notes.section < 0; Layout.fillHeight: true }
            }

            ScrollView {
                id: options
                visible: !notes.barOnly && notes.settings
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                contentWidth: availableWidth
                ColumnLayout {
                    width: options.availableWidth
                    Switch {
                        text: "Keep above other windows"
                        checked: notes.keepAbove
                        enabled: !notes.pending
                        onToggled: {
                            const desired = checked
                            checked = Qt.binding(function() { return notes.keepAbove })
                            notes.pending = true
                            backend.setOverlayKeepAbove(notes, desired)
                        }
                    }
                    Label { visible: !!notes.error; text: notes.error; color: Theme.danger; wrapMode: Text.Wrap; Layout.fillWidth: true }
                    Label { text: "Text size · " + notes.readingSize; color: Theme.muted }
                    Slider {
                        Layout.fillWidth: true
                        from: 13; to: 25; stepSize: 1
                        value: notes.readingSize
                        objectName: "notesFontSlider"
                        onMoved: notes.questionOverlay.answerFont = Math.round(value)
                        onPressedChanged: if (!pressed) backend.setPreference("overlay.font", String(notes.readingSize))
                    }
                    Label { text: "Background opacity"; color: Theme.muted }
                    Slider {
                        Layout.fillWidth: true
                        objectName: "notesOpacitySlider"
                        from: notes.questionOverlay && notes.questionOverlay.blurRequested && !notes.questionOverlay.blurActive
                            ? notes.questionOverlay.unblurredMinimumOpacity : 0.52
                        to: 0.96
                        value: notes.questionOverlay ? notes.questionOverlay.panelOpacity : 0.65
                        onMoved: notes.questionOverlay.panelOpacity = value
                        onPressedChanged: if (!pressed) backend.setPreference("overlay.opacity", notes.questionOverlay.panelOpacity.toFixed(2))
                    }
                }
            }
            ColumnLayout {
                visible: !notes.barOnly && notes.settings
                Layout.fillWidth: true
                spacing: 6
                GlassEdge { glowSource: notesFrame.glowSource; Layout.fillWidth: true; implicitHeight: 1; color: "#27ffffff" }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Label { text: "Bold"; color: Theme.text; font.bold: true }
                    Label { text: "Ctrl+B"; color: Theme.muted }
                    Item { Layout.fillWidth: true }
                    Label { text: "Bullets"; color: Theme.text }
                    Label { text: "Ctrl+."; color: Theme.muted }
                }
            }
        }
    }
    OverlayResize { targetWindow: notes }
}
