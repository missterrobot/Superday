import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Superday

ColumnLayout {
    id: root
    signal manageSourcesRequested
    property var activeEditor: null
    property int editorSerial: 0
    spacing: 10

    function openEntry(questionId) {
        if (activeEditor) return
        const data = backend.questionBank.entry(questionId)
        if (!data.id) return
        activeEditor = editorComponent.createObject(root, {
            entry: data, rewriteKey: "bank/" + questionId + "/" + (++editorSerial)
        })
        if (activeEditor) activeEditor.open()
    }

    function keepPlace(action) {
        const y = list.contentY - list.originY
        action()
        list.forceLayout()
        list.contentY = list.originY + Math.max(0, Math.min(y, list.contentHeight - list.height))
    }

    onVisibleChanged: if (!visible && activeEditor) activeEditor.close()

    PageHeading {
        Layout.fillWidth: true
        Layout.leftMargin: Theme.pagePad
        Layout.rightMargin: Theme.pagePad
        Layout.topMargin: 12
        title: "Question Bank"
        description: list.count.toLocaleString(Qt.locale(), "f", 0) + (list.count === 1 ? " question" : " questions")
        ActionButton {
            symbol: "folder"
            text: "Manage sources"
            onClicked: root.manageSourcesRequested()
        }
    }

    TextField {
        id: search
        objectName: "bankSearch"
        Layout.fillWidth: true
        Layout.leftMargin: Theme.pagePad
        Layout.rightMargin: Theme.pagePad
        implicitHeight: Theme.controlHeight
        font.pixelSize: Theme.fontBody
        color: Theme.text
        selectByMouse: true
        placeholderText: "Search questions, answers, or topics"
        placeholderTextColor: Theme.muted
        leftPadding: 12
        rightPadding: 42
        background: GlassEdge {
            color: Theme.surface
            border.color: search.activeFocus ? Theme.accent : Theme.line
            radius: Theme.buttonRadius
        }
        onTextChanged: filterTimer.restart()
        onAccepted: applyFilter()
        function applyFilter() {
            filterTimer.stop()
            backend.questionBank.search(text)
            list.positionViewAtBeginning()
        }
        Timer { id: filterTimer; interval: 110; onTriggered: search.applyFilter() }
        ActionButton {
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            visible: search.text.length > 0
            symbol: "close"
            hint: "Clear search"
            quiet: true
            onClicked: { search.clear(); search.forceActiveFocus() }
        }
    }

    ListView {
        id: list
        objectName: "questionBankList"
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.leftMargin: Theme.pagePad
        Layout.rightMargin: Theme.pagePad - 12
        Layout.bottomMargin: 12
        model: backend.questionBank
        clip: true
        reuseItems: true
        cacheBuffer: 88
        currentIndex: -1
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded; width: 10 }
        Keys.onReturnPressed: if (currentItem) currentItem.click()
        delegate: ItemDelegate {
            id: row
            required property double questionId
            required property string questionText
            required property string topic
            required property bool approved
            objectName: "bankRow-" + questionId
            width: list.width - 12
            height: 44
            hoverEnabled: true
            padding: 12
            Accessible.name: questionText
            Accessible.description: approved ? "Approved" : "Not approved"
            onClicked: root.openEntry(questionId)
            background: Rectangle {
                color: row.down ? Theme.accentSurface : row.hovered || row.visualFocus ? Theme.panelAlt : "transparent"
                radius: Theme.buttonRadius
                Rectangle {
                    visible: !row.hovered && !row.visualFocus
                    anchors.bottom: parent.bottom
                    width: parent.width
                    height: 1
                    color: Theme.line
                    opacity: 0.55
                }
            }
            contentItem: RowLayout {
                spacing: 12
                Rectangle {
                    implicitWidth: 7
                    implicitHeight: 7
                    radius: 4
                    color: row.approved ? Theme.good : Theme.warn
                }
                Label {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    text: row.questionText
                    textFormat: Text.PlainText
                    color: Theme.text
                    font.pixelSize: Theme.fontBody
                    elide: Text.ElideRight
                    maximumLineCount: 1
                }
                Label {
                    visible: row.width > 620 && text.length > 0
                    Layout.maximumWidth: Math.min(200, row.width / 4)
                    text: row.topic
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    maximumLineCount: 1
                    color: Theme.muted
                    font.pixelSize: Theme.fontSmall
                }
                Glyph { name: "right"; ink: row.hovered ? Theme.accent : Theme.muted; implicitWidth: 16 }
            }
        }
        Label {
            anchors.centerIn: parent
            visible: list.count === 0
            text: search.text.trim() ? "No matching questions" : "Add a question bank in Manage sources."
            color: Theme.muted
            font.pixelSize: Theme.fontBody
        }
    }

    Component {
        id: editorComponent
        Popup {
            id: editor
            objectName: "bankEditor"
            required property var entry
            required property string rewriteKey
            property string previousAnswer: ""
            property bool canUndoRewrite: false
            readonly property bool rewriting: backend.wordsmithBusy && backend.wordsmithTarget === rewriteKey
            readonly property bool modified: answer.text !== entry.spoken
            parent: Overlay.overlay
            anchors.centerIn: parent
            width: Math.min(700, parent.width - 40)
            height: Math.min(540, parent.height - 40)
            modal: true
            focus: true
            closePolicy: Popup.CloseOnEscape
            padding: 22
            onClosed: {
                root.activeEditor = null
                destroy()
            }
            background: GlassEdge { color: Theme.panel; radius: Theme.radius; border.color: Theme.line }
            Connections {
                target: backend.questionBank
                function onModelReset() {
                    const current = backend.questionBank.entry(editor.entry.id)
                    if (!current.id || current.answerId !== editor.entry.answerId || current.canonical !== editor.entry.canonical)
                        editor.close()
                    else
                        editor.entry = current
                }
            }
            Connections {
                target: backend
                function onWordsmithFinished(target, suggestion) {
                    if (target !== editor.rewriteKey) return
                    editor.canUndoRewrite = true
                    answer.text = suggestion
                    answer.cursorPosition = 0
                }
            }
            contentItem: ColumnLayout {
                spacing: 12
                RowLayout {
                    Layout.fillWidth: true
                    Label {
                        Layout.fillWidth: true
                        text: editor.entry.category || "Question Bank"
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                        color: Theme.accent
                        font.pixelSize: Theme.fontSmall
                        font.bold: true
                    }
                    ActionButton {
                        symbol: "close"
                        hint: "Close"
                        quiet: true
                        onClicked: editor.close()
                    }
                }
                ScrollView {
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.min(prompt.implicitHeight, editor.availableHeight * 0.3)
                    contentWidth: availableWidth
                    clip: true
                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                    Label {
                        id: prompt
                        width: parent.width - 12
                        text: editor.entry.canonical
                        textFormat: Text.PlainText
                        wrapMode: Text.Wrap
                        color: Theme.text
                        font.pixelSize: 18
                        font.weight: Font.DemiBold
                    }
                }
                ScrollView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    contentWidth: availableWidth
                    clip: true
                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                    background: GlassEdge {
                        radius: Theme.buttonRadius
                        color: Theme.surface
                        border.color: answer.activeFocus ? Theme.accent : Theme.line
                    }
                    TextArea {
                        id: answer
                        objectName: "bankAnswer"
                        Accessible.name: "Spoken answer"
                        text: editor.entry.spoken
                        textFormat: TextEdit.PlainText
                        placeholderText: "Enter your answer"
                        readOnly: editor.rewriting
                        wrapMode: TextArea.Wrap
                        color: Theme.text
                        font.pixelSize: Theme.fontBody
                        padding: 14
                        selectByMouse: true
                        background: null
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    AppButton {
                        objectName: "bankApprove"
                        text: editor.entry.approved ? "Unapprove" : "Approve"
                        enabled: !editor.modified && !editor.rewriting
                        onClicked: root.keepPlace(function() {
                            backend.approveAnswer(editor.entry.answerId, !editor.entry.approved)
                        })
                    }
                    ActionButton {
                        symbol: "spark"
                        text: editor.rewriting ? "Rewriting…" : "Wordsmith"
                        enabled: !backend.wordsmithBusy && !backend.talkTrackDraftBusy && answer.text.trim().length > 0
                        onClicked: {
                            editor.previousAnswer = answer.text
                            editor.canUndoRewrite = false
                            backend.wordsmithAnswer(editor.rewriteKey, editor.entry.canonical, answer.text)
                        }
                    }
                    AppButton {
                        visible: editor.canUndoRewrite
                        text: "Undo rewrite"
                        onClicked: {
                            answer.text = editor.previousAnswer
                            editor.canUndoRewrite = false
                        }
                    }
                    Item { Layout.fillWidth: true }
                    AppButton {
                        text: "Cancel"
                        objectName: "bankCancel"
                        quiet: true
                        onClicked: editor.close()
                    }
                    AppButton {
                        objectName: "bankSave"
                        text: "Save"
                        prominent: true
                        enabled: editor.modified && !editor.rewriting && answer.text.trim().length > 0
                        onClicked: root.keepPlace(function() {
                            if (backend.saveAnswer(editor.entry.answerId, answer.text, editor.entry.detailed))
                                editor.close()
                        })
                    }
                }
            }
        }
    }
}
