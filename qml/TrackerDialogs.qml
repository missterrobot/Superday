import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Superday

Dialog {
    id: pop
    required property var dashboard
    readonly property var tracker: backend.tracker
    readonly property var dataView: tracker.view
    readonly property var current: dataView.current || ({})
    property string mode: ""
    property var selected: ({})
    property bool past: false
    property var attendees: []
    property string problem: ""
    property double context: 0
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(550,parent.width-54)
    height: Math.min(implicitHeight,parent.height-54)
    modal: true
    padding: 24
    closePolicy: Popup.CloseOnEscape
    background: Rectangle { color: Theme.panel; radius: 14; border.color: Theme.line }
    function begin(kind,heading,item) {
        context=current.id || 0
        mode=kind
        title=heading
        selected=item||{}
        problem=""
        open()
    }
    function privacy() {
        phrase.text=""
        repeatPhrase.text=""
        begin("privacy","Interview privacy")
    }
    function newCycle() {begin("cycle","Start a new application?")}
    function editStage() {
        stage.currentIndex=Math.max(0,stage.model.indexOf(current.stage))
        roundField.text=current.round || ""
        archive.checked=!!current.archived
        begin("stage","Application progress")
    }
    function suggest() {
        useResume.checked=false
        topic.text=""
        begin("suggest","Questions for "+current.round)
    }
    function meeting(m,wasPast) {
        past=wasPast
        roles.reset()
        meetingRound.text=m.round || roles.selected.round || "Round 1"
        time.text=Qt.formatDateTime(new Date((m.ended||m.scheduled||Date.now()/1000+(past?-3600:86400))*1000),"yyyy-MM-dd HH:mm")
        notes.text=m.notes||""
        attendees=(m.people || []).map(p=>({name:p.name,email:p.email,role:p.role}))
        if(!attendees.length)attendees=[{}]
        begin("meeting",m.id?"Interview details":past?"Log a past call":"Schedule an interview",m)
    }
    function draft(t) {
        subject.text=t.subject
        message.text=t.body
        begin("draft","Thank "+(t.name || "your interviewer"),t)
    }
    function link(m) {
        earlier.currentIndex=0
        begin("link","Link earlier call notes",m)
    }
    function complete(m) {
        endTime.text=Qt.formatDateTime(m.ended?new Date(m.ended*1000):new Date(),"yyyy-MM-dd HH:mm")
        begin("end","Confirm actual end time",m)
    }
    function seconds(text) {
        const d=Date.fromLocaleString(Qt.locale("en_US"),text.trim(),"yyyy-MM-dd HH:mm")
        return isNaN(d.getTime()) ? 0 : Math.floor(d.getTime()/1000)
    }
    function submit(copy) {
        if(context!==(current.id||0)){ problem="Reopen this form for the selected application."; return }
        let ok=false
        if(mode==="stage") ok=tracker.editApplication(stage.currentText,roundField.text,archive.checked)
        if(mode==="cycle")ok=tracker.track()
        if(mode==="privacy") {
            if (!phrase.text || (!dataView.initialized || dataView.unlocked) && phrase.text!==repeatPhrase.text) {
                problem="Enter the same passphrase twice."; return
            }
            ok=tracker.unlock(phrase.text)
        }
        if(mode==="meeting") {
            if (!selected.id && !roles.selected.id) { problem="Choose an active application."; return }
            let people=[]
            for(let i=0;i<panel.count;++i)people.push(panel.itemAt(i).value())
            const when = seconds(time.text)
            ok=tracker.saveMeeting({id:selected.id||0,applicationId:selected.id ? context : roles.selectedId,round:meetingRound.text,when:when,status:past?"Completed":"Scheduled",notes:notes.text,people:people})
            if (ok && !selected.id) dashboard.revealSaved(when)
        }
        if(mode==="draft")ok=tracker.saveDraft(selected.id,subject.text,message.text,copy)
        if(mode==="end") {
            let end=seconds(endTime.text)
            if (end && selected.ended && end===Math.floor(selected.ended/60)*60) end=selected.ended
            else if (end && end===Math.floor(Date.now()/60000)*60) end=Math.floor(Date.now()/1000)
            ok=tracker.meetingState(selected.id,"Completed",end)
        }
        if(mode==="link" && earlier.currentIndex>=0)ok=tracker.linkExisting(selected.id,dataView.unassigned[earlier.currentIndex].id)
        if(mode==="suggest"){ tracker.suggest(useResume.checked,topic.text);ok=true }
        if(ok)close()
        else problem=backend.status
    }
    onClosed: { phrase.text="";repeatPhrase.text="";message.text="";subject.text="";notes.text="";attendees=[];selected={} }
    component Note: Label {
        Layout.fillWidth: true
        font.pixelSize: 13
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
        color: Theme.muted
    }
    component Field: TextField {
        Layout.minimumWidth: 0
        Layout.fillWidth: true
        implicitHeight: 34
        selectByMouse: true
        font.pixelSize: 13
    }
    component Editor: TextArea {
        Layout.fillWidth: true
        Layout.minimumWidth: 0
        Layout.minimumHeight: 78
        textFormat: TextEdit.PlainText
        wrapMode: TextEdit.Wrap
        font.pixelSize: 13
        selectByMouse: true
        background: Rectangle { color: Theme.surface; border.color: Theme.line; radius: 6 }
    }
    contentItem: ColumnLayout {
        spacing: 16
        Flickable {
            id: scroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            implicitHeight: fields.implicitHeight+4
            contentHeight: fields.implicitHeight+4
            contentWidth: width
            clip: true
            ScrollBar.vertical: ScrollBar {}
            ColumnLayout {
                id: fields
                spacing: 13
                width: scroll.width-10
                ColumnLayout {
                    visible: pop.mode==="cycle"
                    Layout.fillWidth: true
                    Note { text: "The current interview history and Talk Track stay with the earlier application. This cycle starts with a fresh Talk Track." }
                }
                ColumnLayout {
                    visible: pop.mode==="privacy"
                    Layout.fillWidth: true
                    spacing: 14
                    Note { text: "AES-256-GCM protects new contacts, linked notes, transcript text, debriefs, tasks and drafts. Profiles, jobs, preparation, older notes, meeting times and text exports remain outside this protection." }
                    Note { text: pop.dataView.unlocked ? (pop.dataView.recoverable?"Storage unlocked. You can replace the recovery passphrase.":"Storage unlocked. Set a recovery passphrase to use a database backup on another computer.") : pop.dataView.initialized ? "Storage locked. Unlock with the system keyring or your recovery passphrase." : "Use the system keyring, or create a passphrase to unlock manually on each launch." }
                    AppButton { visible: !pop.dataView.unlocked; text:"Use system keyring"; onClicked: {if(pop.tracker.unlock(""))pop.close();else pop.problem=backend.status} }
                    Field { id: phrase; placeholderText: "Passphrase · at least 12 characters"; echoMode: TextInput.Password }
                    Field { id: repeatPhrase; visible: !pop.dataView.initialized || pop.dataView.unlocked; placeholderText: "Confirm passphrase"; echoMode: TextInput.Password }
                    Note { text: "A recovery passphrase protects a copy of your key in the database. Keep it separately from backups. Losing access to both the key and the passphrase makes the encrypted fields unreadable." }
                }
                ColumnLayout {
                    visible: pop.mode==="stage"
                    Layout.fillWidth: true
                    spacing: 14
                    Note { text: "Application stage" }
                    ComboBox { id: stage; Layout.fillWidth: true; model:["Applied","Interviewing","Offer","Accepted","Rejected","Withdrawn"] }
                    Note { text: "Current round" }
                    Field { id: roundField; placeholderText: "Round 2 · Technical"; maximumLength: 70 }
                    CheckBox { id: archive; text: "Archive this application" }
                    Note { text: "Previous calls keep their round names. Archiving hides the application from the active list and keeps pending commitments." }
                }
                ColumnLayout {
                    visible: pop.mode==="suggest"
                    Layout.fillWidth: true
                    spacing: 14
                    Note { text: "Ask "+backend.preparationProvider+" for up to eight questions an interviewer might ask. Includes the role, description, job notes, round and existing question titles." }
                    CheckBox { id: useResume; text:"Include my active resume"; enabled: !!backend.resumeId }
                    Editor { id: topic; placeholderText:"Optional topic from an earlier call, such as a fee assumption to revisit" }
                    Note { text: "No interview transcripts, contact lists or email drafts are included. Suggestions stay out of live matching until you approve an answer." }
                }
                ColumnLayout {
                    visible: pop.mode==="meeting"
                    Layout.fillWidth: true
                    spacing: 12
                    InterviewRoles {
                        id: roles
                        visible: !pop.selected.id
                        onPicked: application => meetingRound.text=application.round || "Round 1"
                    }
                    Note { text: "Round" }
                    Field { id: meetingRound; maximumLength:80 }
                    Note { text: (pop.past?"Actual end":"Scheduled start")+"  ·  Local time YYYY-MM-DD HH:MM" }
                    Field { id: time; readOnly: pop.past && !!pop.selected.id; placeholderText: "2026-12-15 14:30" }
                    Note { text: "Interviewers  ·  optional" }
                    Repeater {
                        id: panel
                        model: pop.attendees
                        RowLayout {
                            required property var modelData
                            required property int index
                            readonly property bool fixed: pop.past && !!pop.selected.id && index < (pop.selected.people||[]).length
                            function value() {return {name:person.text,email:email.text,role:role.text}}
                            Layout.fillWidth: true
                            Field { id: person; placeholderText:"Name"; text: parent.modelData.name||""; readOnly: parent.fixed && !!parent.modelData.name }
                            Field { id: email; placeholderText:"Email"; text:parent.modelData.email||""; readOnly:parent.fixed && !!parent.modelData.email; Layout.preferredWidth: 176 }
                            Field { id: role; placeholderText:"Title"; text:parent.modelData.role||"" }
                        }
                    }
                    AppButton {
                        text:"+ Add interviewer"
                        onClicked: {
                            let rows=[]
                            for(let i=0;i<panel.count;++i)rows.push(panel.itemAt(i).value())
                            pop.attendees=rows.concat([{}])
                        }
                    }
                    Editor { id: notes; placeholderText:"Private notes, takeaways and commitments" }
                    Note { visible: pop.past; text: "Logging a past meeting creates no reminders. To schedule one, confirm the actual end in Interviews." }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: pop.mode==="end"
                    Note { text:"Local time YYYY-MM-DD HH:MM. Each pending thank-you will be due three hours later." }
                    Field { id: endTime }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: pop.mode==="link"
                    Note { text:"Choose an unlinked call from this candidate and role. Its notes will appear in this interview." }
                    ComboBox {
                        id: earlier
                        Layout.fillWidth: true
                        model: (pop.dataView.unassigned||[]).map(s=>Qt.formatDateTime(new Date(s.started_at),"MMM d yyyy, h:mm ap")+"  ·  Session "+s.id)
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: pop.mode==="draft"
                    spacing: 15
                    Note { text: pop.selected.email || "Confirm the address in your email app before sending." }
                    Field { id: subject; placeholderText: "Subject" }
                    Editor { id: message; Layout.minimumHeight: 210 }
                    Note { text: "Copy the message body into your email app. Mark it sent after sending. Nothing is sent automatically." }
                }
            }
        }
        Note { text: pop.problem; color: Theme.danger; visible: !!text }
        RowLayout {
            Layout.fillWidth: true
            AppButton { text:"Cancel"; quiet:true; onClicked:pop.close() }
            Item { Layout.fillWidth:true }
            AppButton { text:"Save draft"; visible:pop.mode==="draft"; onClicked:pop.submit(false) }
            AppButton {
                text: pop.mode==="suggest"?"Suggest questions":pop.mode==="cycle"?"Start new cycle":pop.mode==="draft"?"Save and copy body":pop.mode==="link"?"Link notes":pop.mode==="privacy"?"Continue":"Save"
                prominent:true
                onClicked:pop.submit(true)
            }
        }
    }
    onOpened: scroll.contentY=0
}
