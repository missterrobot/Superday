import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

PageFrame {
    id: page
    title: "Development"
    property bool recordingsTab: false
    readonly property var tests: backend.development
    readonly property var clips: tests.recordings
    readonly property int missing: clips.filter(clip => !clip.available).length
    readonly property bool busy: tests.listening || tests.playing
    property int scriptDetail: -1
    property int clipDetail: -1

    Component.onCompleted: tests.refresh()
    onVisibleChanged: if (visible && tests && !busy) tests.refresh()
    Connections {
        target: page.tests
        function onFolderChanged() { page.clipDetail = -1 }
    }

    function score(rows) {
        return rows.filter(r => r.state === "Passed").length + " / " + rows.length + " passed"
    }

    component Hint: Label {
        Layout.fillWidth: true
        textFormat: Text.PlainText
        color: Theme.muted
        font.pixelSize: Theme.fontSmall
        wrapMode: Text.Wrap
    }

    component Selectable: TextEdit {
        Layout.fillWidth: true
        Layout.minimumWidth: 0
        textFormat: TextEdit.PlainText
        readOnly: true
        selectByMouse: true
        persistentSelection: true
        selectionColor: Theme.accent
        selectedTextColor: Theme.ink
        color: Theme.text
        font.pixelSize: Theme.fontBody
        wrapMode: TextEdit.Wrap
    }

    component ResultButton: AppButton {
        required property string stateText
        required property bool expanded
        property bool audioWarning: false
        text: (stateText === "Passed" ? (audioWarning ? "✓ Passed ⚠" : "✓ Passed") : stateText || "Ready") + (expanded ? "  ▴" : "  ▾")
        textColor: audioWarning ? Theme.warn : stateText === "Passed" ? Theme.good
                 : ["Timeout", "No answer", "Missing", "Error", "Misheard", "Wrong source"].includes(stateText) ? Theme.danger
                 : ["Review", "Recovered"].includes(stateText) ? Theme.warn : stateText ? Theme.live : Theme.muted
        font.pixelSize: Theme.fontSmall
        Layout.preferredWidth: 132
        quiet: !expanded
        Accessible.description: "Show or hide the expected answer and test result"
    }

    component Details: ColumnLayout {
        required property var result
        Layout.fillWidth: true
        Layout.leftMargin: 12
        Layout.rightMargin: 12
        spacing: 5
        Hint { text: result.reason; visible: !!text; color: result.state === "Passed" && !text.startsWith("Check audio:") ? Theme.good : Theme.warn }
        Hint { text: "Heard"; visible: !!result.heard }
        Selectable { text: result.heard; visible: !!text }
        Hint { text: "Matched question"; visible: !!result.matched }
        Selectable { text: result.matched; visible: !!text }
        Hint {
            visible: !!result.answer
            text: "Overlay answer  ·  " + ({"talk_track":"Talk Track", "prepared":"Question Bank",
                                             "generated":"Generated", "edited":"Edited"}[result.answerSource] || result.answerSource)
        }
        Selectable { text: result.answer; visible: !!text }
        Hint { text: "Expected answer" }
        Selectable { text: result.expected; color: Theme.live; Layout.bottomMargin: 8 }
    }

    component Rule: GlassEdge {
        Layout.fillWidth: true
        implicitHeight: 1
        color: Theme.line
    }

    RowLayout {
        Layout.fillWidth: true
        ActionButton { text: "Zoom script"; symbol: "notes"; selected: !page.recordingsTab; onClicked: page.recordingsTab = false }
        ActionButton {
            objectName: "followUpRecordings"
            text: "Follow-up recordings"
            symbol: "wave"
            selected: page.recordingsTab
            onClicked: page.recordingsTab = true
        }
        Item { Layout.fillWidth: true }
        AppButton {
            text: "Clear results"
            enabled: !page.busy
            onClicked: { page.scriptDetail = -1; page.clipDetail = -1; tests.resetResults() }
        }
    }

    GlassCard {
        visible: !page.recordingsTab
        Layout.fillWidth: true
        RowLayout {
            Layout.fillWidth: true
            Label { text: "Zoom script"; color: Theme.text; font.bold: true; font.pixelSize: Theme.fontSection }
            Hint { text: page.score(tests.script); color: Theme.good }
            AppButton { text: "Copy questions"; enabled: tests.script.length > 0; onClicked: tests.copyScript() }
            AppButton {
                text: tests.listening ? "Stop test" : "Start Zoom test"
                enabled: !tests.playing && tests.script.length > 0
                prominent: true
                onClicked: tests.listening ? tests.stop() : tests.startZoom()
            }
        }
        Hint {
            text: "Get permission to transcribe and use AI. Read one question at a time."
        }
        Hint {
            visible: tests.listening
            color: Theme.live
            text: backend.paused ? "Paused" : backend.waitingForZoom ? "Waiting for Zoom audio"
                : backend.sessionState === "error" ? backend.status : "Listening to Zoom only  ·  " + (backend.transcript || "Ready")
            maximumLineCount: 2
            elide: Text.ElideRight
        }
        Hint {
            visible: tests.script.length < 6
            text: "Complete Talk Track answers and load a Question Bank to include more saved questions."
            color: Theme.warn
        }
        Hint {
            visible: !!tests.unmatched
            text: "No script match  ·  " + tests.unmatched
            color: Theme.warn
        }
        Repeater {
            model: tests.script
            delegate: ColumnLayout {
                required property var modelData
                required property int index
                Layout.fillWidth: true
                spacing: 6
                Rule {}
                RowLayout {
                    Layout.fillWidth: true
                    Label {
                        text: (index + 1) + "    " + modelData.source
                        font.pixelSize: Theme.fontSmall
                        font.weight: Font.DemiBold
                        color: modelData.source.startsWith("Talk Track") ? Theme.accent
                             : modelData.source === "Question Bank" ? Theme.live : Theme.muted
                        Layout.preferredWidth: 147
                    }
                    Selectable { text: modelData.question }
                    ResultButton {
                        audioWarning: modelData.reason.startsWith("Check audio:")
                        stateText: modelData.state
                        expanded: page.scriptDetail === index
                        onClicked: page.scriptDetail = expanded ? -1 : index
                    }
                }
                Details { visible: page.scriptDetail === index; result: modelData }
            }
        }
    }

    GlassCard {
        id: playback
        visible: page.recordingsTab
        Layout.fillWidth: true
        RowLayout {
            Layout.fillWidth: true
            Label { text: "Follow-up recordings"; color: Theme.text; font.bold: true; font.pixelSize: Theme.fontSection }
            Hint {
                text: page.missing ? page.missing + " missing" : page.score(page.clips)
                color: page.missing ? Theme.warn : Theme.good
            }
            AppButton {
                text: tests.playing ? "Stop playback" : "Run all " + page.clips.length
                prominent: true
                mark: tests.playing ? "" : "play"
                enabled: tests.playing || (!tests.listening && !backend.sessionOpen && !page.missing)
                onClicked: tests.playing ? tests.stop() : tests.play(0, page.clips.length - 1)
            }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Selectable { text: page.tests.folder; color: Theme.muted; font.pixelSize: Theme.fontSmall }
            ActionButton {
                objectName: "chooseFollowUpsFolder"
                text: "Choose folder"
                symbol: "folder"
                enabled: !page.busy
                onClicked: page.tests.chooseFolder()
            }
            ActionButton {
                symbol: "refresh"
                hint: "Refresh files"
                enabled: !page.busy
                onClicked: page.tests.refresh()
            }
        }
        Hint {
            text: "Run through plays the clips in order up to the selected row. Audio goes to Whisper and your speakers."
        }
        Hint {
            visible: tests.playing || backend.sessionOpen
            text: backend.sessionOpen ? "Stop the live session before playing recordings." : tests.progress
            color: Theme.accent
        }
        Repeater {
            model: page.clips
            delegate: ColumnLayout {
                required property var modelData
                required property int index
                Layout.fillWidth: true
                spacing: 5
                Rule { visible: modelData.turn === 0 }
                Label {
                    visible: modelData.turn === 0
                    text: modelData.scenario + "    " + modelData.source
                    font.pixelSize: Theme.fontBody
                    font.weight: Font.DemiBold
                    color: Theme.accent
                }
                RowLayout {
                    Layout.fillWidth: true
                    Hint {
                        text: modelData.turn === 0 ? "Opener" : "Follow-up " + modelData.turn
                        Layout.preferredWidth: 78
                        Layout.fillWidth: false
                        color: Theme.live
                    }
                    Selectable { text: modelData.question }
                    AppButton {
                        visible: modelData.turn > 0
                        text: "Run through"
                        enabled: !page.busy && !backend.sessionOpen && modelData.available
                        font.pixelSize: Theme.fontSmall
                        onClicked: tests.play(index - modelData.turn, index)
                    }
                    AppButton {
                        readonly property bool running: modelData.state === "Playing" || modelData.state === "Waiting for answer"
                        text: running ? "Stop" : "Play clip"
                        mark: running ? "" : "play"
                        enabled: running || (!page.busy && !backend.sessionOpen && modelData.available)
                        font.pixelSize: Theme.fontSmall
                        onClicked: running ? tests.stop() : tests.play(index, index)
                    }
                    ResultButton {
                        audioWarning: modelData.reason.startsWith("Check audio:")
                        stateText: modelData.state === "Waiting for answer" ? "Waiting" : modelData.state
                        expanded: page.clipDetail === index
                        onClicked: page.clipDetail = expanded ? -1 : index
                    }
                }
                Details { visible: page.clipDetail === index; result: modelData }
            }
        }
    }
}
