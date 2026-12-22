import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Superday

Dialog {
    id: panel
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(800,parent.width-64)
    height: Math.min(760,parent.height-64)
    title: "Interview transcript"
    modal: true
    closePolicy: Popup.CloseOnEscape
    padding: 22
    background: GlassEdge { radius: 12; color: Theme.panel; border.color: Theme.line }
    property double session: 0
    property var record: ({})
    property double editId: 0
    property string confirm: ""
    readonly property bool pending: record.state==="Finishing"
    readonly property bool editable: !pending && record.state!=="Locked" && !!record.state
    function stamp(ms) {
        const seconds=Math.floor(ms/1000)
        return Math.floor(seconds/60)+":"+String(seconds%60).padStart(2,"0")
    }
    property double highlight: 0
    function show(id, segment) {
        highlight=segment||0
        session=id
        refresh()
        if(record.state) {
            open()
            if(highlight) Qt.callLater(function(){
                const idx=(record.lines || []).findIndex(v=>v.id===highlight)
                if(idx>=0)list.positionViewAtIndex(idx,ListView.Center)
            })
        }
    }
    function refresh() {
        const y=list.contentY
        record=backend.history.read(session)
        confirm=""
        editId=0
        if(!record.state)close()
        else Qt.callLater(function(){list.contentY=y;list.returnToBounds()})
    }
    onClosed: { record={}; session=0; confirm=""; editId=0; list.positionViewAtBeginning() }
    Connections {
        target: backend.history
        function onChanged() { if(panel.visible && panel.pending)panel.refresh() }
        function onExpired() {
            if(panel.visible && panel.record.expires && panel.record.expires<=Date.now()/1000)panel.close()
        }
    }
    component TextLine: Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
        color: Theme.muted
        font.pixelSize: 13
    }
    component Action: AppButton { implicitHeight: 32; font.pixelSize: 12 }
    contentItem: ColumnLayout {
        spacing: 14
        RowLayout {
            Layout.fillWidth: true
            TextLine {
                text: (panel.record.audioSource || "Call audio") + (panel.record.both ? " + you" : " only")
                      + "   ·   " + (panel.record.state || "")
                color: panel.record.state==="Saved"?Theme.good:Theme.warn
                font.weight: Font.DemiBold
            }
            Action { text: "Close"; onClicked: panel.close() }
        }
        TextLine {
            visible: !!text
            text: panel.pending?"Finishing locally. Keep Superday open. A new call pauses this work."
                 : panel.record.state==="Interrupted"?"Processing was interrupted. Only previously saved text is available."
                 : panel.record.state==="Partial"?"Some speech is missing. Check the marked time ranges."
                 : panel.record.state==="Locked"?"Open Privacy on the dashboard to unlock this transcript.":""
            color: Theme.warn
        }
        TextLine {
            text: (panel.record.expires?"Deletes "+Qt.formatDateTime(new Date(panel.record.expires*1000),"MMM d, yyyy h:mm ap"):"Pinned until deleted")
                +"   ·   Machine transcript. Times are relative to this session."
        }
        ListView {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            spacing: 14
            model: panel.record.lines || []
            ScrollBar.vertical: ScrollBar {}
            delegate: Item {
                id: line
                required property var modelData
                readonly property var row: modelData
                readonly property bool editing: panel.editId === row.id
                readonly property bool mine: row.source === "You"
                width: list.width - 16
                height: bubble.height
                Rectangle {
                    id: bubble
                    objectName: "speech-" + line.row.id
                    width: line.editing ? line.width : Math.min(line.width, Math.max(310, line.width * 0.8))
                    x: line.mine ? line.width - width : 0
                    height: contents.implicitHeight + 20
                    radius: Theme.radius
                    color: line.mine ? "#25313b" : Theme.panelAlt
                    border.color: line.row.id === panel.highlight ? Theme.accent : line.row.gap ? Theme.warn : "transparent"
                    ColumnLayout {
                        id: contents
                        x: 14
                        y: 10
                        width: parent.width - 28
                        spacing: 4
                        RowLayout {
                            Layout.fillWidth: true
                            TextLine {
                                text: (line.row.id === panel.highlight ? "Debrief source · " : "")
                                    + (line.mine ? "You" : line.row.speaker || "Interviewer")
                                    + "   " + panel.stamp(line.row.start) + " – " + panel.stamp(line.row.end)
                                    + (line.row.gap ? "   ·   Gap" : line.row.revision ? "   ·   Corrected" : "")
                                color: line.row.gap?Theme.warn:line.mine ? Theme.live : Theme.accent
                            }
                            Action {
                                visible: panel.editable && !line.row.gap && !line.editing
                                text: "Correct"; quiet: true
                                onClicked: { words.text=line.row.text; name.text=line.row.speaker||""; panel.editId=line.row.id }
                            }
                        }
                        TextEdit {
                            id: words
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            textFormat: TextEdit.PlainText
                            wrapMode: TextEdit.Wrap
                            readOnly: !line.editing
                            selectByMouse: true
                            text: line.row.text
                            font.pixelSize: 14
                            color: line.row.gap?Theme.warn:Theme.text
                            selectionColor: Theme.accent
                            selectedTextColor: Theme.ink
                        }
                        RowLayout {
                            visible: line.editing
                            Layout.fillWidth: true
                            TextField { id: name; Layout.fillWidth: true; maximumLength: 80; placeholderText: "Speaker name (optional)" }
                            Action { text: "Cancel"; onClicked: {words.text=line.row.text;panel.editId=0} }
                            Action {
                                text: "Save correction"
                                enabled: !!words.text.trim()
                                onClicked: if(backend.history.correct(panel.session,line.row.id,words.text,name.text)) panel.refresh()
                            }
                        }
                    }
                }
            }
        }
        RowLayout {
            visible: !panel.confirm && !panel.pending
            Layout.fillWidth: true
            ComboBox { id: keep; model:["90 days","30 days","7 days","1 day","Until deleted"]; implicitHeight: 32; Layout.preferredWidth: 145 }
            Action { text: "Keep from today"; onClicked: if(backend.history.retain(panel.session,[90,30,7,1,0][keep.currentIndex]))panel.refresh() }
            Item { Layout.fillWidth: true }
            Action { text: "Export text"; enabled: panel.editable; onClicked: panel.confirm="export" }
            Action { text: "Delete transcript"; textColor: Theme.danger; onClicked: panel.confirm="delete" }
        }
        TextLine {
            visible: !!panel.confirm
            text: panel.confirm==="export"?"An exported text file is unencrypted and stays on disk after this transcript expires. Choose a new file name.":"Delete this session’s speech, corrections and the generated interview debrief? Saved takeaways, notes and accepted tasks stay. Existing backups and exports are unaffected."
            color: Theme.warn
        }
        RowLayout {
            visible: !!panel.confirm
            Action { text: "Cancel"; onClicked: panel.confirm="" }
            Action {
                text: panel.confirm==="export"?"Choose file":"Delete permanently"
                onClicked: {
                    if(panel.confirm==="export"){backend.history.exportText(panel.session);panel.confirm=""}
                    else if(backend.history.remove(panel.session))panel.close()
                }
            }
        }
    }
}
