import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Superday

Dialog {
    id: editor
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(574, parent.width-40)
    height: Math.min(layout.implicitHeight+44, parent.height-40)
    padding: 22
    modal: true
    closePolicy: Popup.CloseOnEscape
    background: GlassEdge { color: Theme.panel; radius: 15; border.color: Theme.line }
    readonly property var service: backend.calendar
    readonly property var tracker: backend.tracker
    readonly property var current: tracker.view.current || ({})
    property var original: ({})
    property var attendees: []
    property double profile: 0
    property double context: 0
    property bool logged: false
    readonly property bool past: original.id || !at ? logged : at < Date.now()/1000
    property bool expanded: false
    property bool linkEmail: false
    property bool shareSource: false
    property bool deleting: false
    property bool google: false
    property bool signingIn: false
    property string kind: "Interview"
    property string problem: ""
    readonly property bool interview: kind==="Interview"
    readonly property bool reminder: kind==="Reminder"
    readonly property bool canPost: !original.linked && !original.hasCalendar && !(interview && past)
                                     && original.status!=="Completed" && !(original.id && interview && current.archived)
    readonly property bool wantPost: google && canPost
    readonly property string firm: original.id && interview ? current.company || current.title || "" : roles.label
    readonly property string summary: (interview ? firm+" · "+round.text : eventName.text).trim().replace(/\s+/g," ").slice(0,260)
    readonly property double at: parse(dateField.text, timeField.text)
    signal saved(double at)
    signal privacyRequested()

    function editEmailLink() {
        linkEmail = true
        Qt.callLater(function() {
            emailLink.forceActiveFocus()
            scroll.contentY = Math.max(0, Math.min(emailLink.parent.y - 8, scroll.contentHeight - scroll.height))
        })
    }
    function show(item, wasPast) {
        tracker.ensureStorage()
        original = item
        profile = backend.profileId
        context = current.id || 0
        kind = item.kind || "Interview"
        logged = wasPast
        problem = ""
        deleting = google = signingIn = false
        roles.reset(interview ? undefined : item.app_id || 0)
        eventName.text = item.title || ""
        round.text = item.round || roles.selected.round || "Round 1"
        const d = new Date((item.at || item.ended || item.scheduled || Date.now()/1000+(wasPast ? -3600 : 3600))*1000)
        if (!item.at && !item.ended && !item.scheduled) d.setMinutes(0)
        dateField.text = Qt.formatDate(d, "yyyy-MM-dd")
        timeField.text = Qt.formatTime(d, "h:mm AP")
        duration.text = String(item.minutes || 45)
        notes.text = item.notes || ""
        emailLink.text = item.emailLink || ""
        linkEmail = !!emailLink.text
        attendees = (item.people || []).map(p=>({name:p.name,email:p.email,role:p.role}))
        if (!attendees.length) attendees = [{}]
        expanded = !!item.id && (!!notes.text || interview)
        open()
    }
    function changeKind(next) {
        if (kind===next) return
        kind = next
        roles.reset(interview ? undefined : 0)
        duration.text = interview ? "45" : reminder ? "15" : "30"
        if (interview) roles.focusName()
        else eventName.forceActiveFocus()
    }
    function parse(day, clock) {
        const parts = /^(\d{1,2})(?::?(\d\d))?\s*(am|pm)?$/i.exec(clock.trim())
        if (!parts || !/^\d{4}-\d{2}-\d{2}$/.test(day.trim())) return 0
        let h = Number(parts[1]), m = Number(parts[2] || 0)
        if (m>59 || h>23 || (parts[3] && (h<1 || h>12))) return 0
        if (parts[3]) h = h%12 + (parts[3].toLowerCase()==="pm" ? 12 : 0)
        const [year,month,date] = day.trim().split("-").map(Number)
        const d = new Date(year,month-1,date,h,m)
        if (isNaN(d.getTime()) || Qt.formatDate(d,"yyyy-MM-dd")!==day.trim() || d.getHours()!==h) return 0
        return d.getTime()/1000
    }
    function endLabel() {
        if (!duration.acceptableInput) return "…"
        const end = new Date((at+60*Number(duration.text))*1000)
        return Qt.formatDateTime(end, Qt.formatDate(end,"yyyy-MM-dd")===dateField.text ? "h:mm AP" : "MMM d, h:mm AP")
    }
    function setDay(offset) {
        let d = new Date()
        d.setDate(d.getDate()+offset)
        dateField.text = Qt.formatDate(d, "yyyy-MM-dd")
    }
    function people() {
        let rows = []
        for (let i=0;i<panel.count;++i) rows.push(panel.itemAt(i).value())
        return rows
    }
    function submit() {
        if (profile!==backend.profileId || context!==(current.id || 0)) { problem="Reopen this event in the correct profile."; return }
        if (!at) { problem="Check the local date and time. Try 2:30 PM or 14:30."; return }
        if (!duration.acceptableInput) { problem="Enter a duration between 1 and 1440 minutes."; return }
        if (roles.visible && !roles.valid) { problem="Enter a firm name or choose a saved opportunity."; roles.focusName(); return }
        if (interview ? !round.text.trim() : !eventName.text.trim()) { problem=interview ? "Enter the interview round." : "Give this event a title."; return }
        if (wantPost && (!service.canCreate || service.busy)) { problem="Enable Google event creation or choose Superday only."; return }
        const send = wantPost, when = at, isNew = !original.id
        const id = tracker.saveMeeting({id:original.id || 0, kind:kind, title:eventName.text, when:when,
            applicationId:original.id && interview ? context : roles.visible ? roles.selectedId : 0,
            firm:roles.visible ? roles.newFirm : {}, minutes:Number(duration.text),
            round:round.text, status:past && interview ? "Completed" : "Scheduled",
            notes:notes.text, emailLink:emailLink.text.trim(), people:interview ? people() : []})
        if (!id) { problem=backend.status; return }
        if (send) signingIn=false
        close()
        if (isNew || !interview) saved(when)
        if (send) service.publish(id)
    }
    onOpened: {
        scroll.contentY=0
        if (!interview) eventName.forceActiveFocus()
        else if (!original.id) roles.focusName()
    }
    onClosed: {
        if (signingIn && service.busy) service.cancel()
        original={}; attendees=[]; notes.text=""; eventName.text=""; emailLink.text=""
    }
    Connections {
        target: backend
        function onSessionChanged() { if (backend.sessionOpen) editor.close() }
        function onDataChanged() { if (editor.visible && backend.profileId!==editor.profile) editor.close() }
    }
    component Copy: Label {
        Layout.fillWidth: true; Layout.minimumWidth: 0
        textFormat: Text.PlainText; font.pixelSize: 12
        color: Theme.muted; wrapMode: Text.Wrap
    }
    component Field: TextField {
        Layout.fillWidth: true; Layout.minimumWidth: 0
        selectByMouse: true; font.pixelSize: 14; implicitHeight: 36
        onActiveFocusChanged: if (activeFocus) selectAll()
        background: GlassEdge { color: Theme.surface; radius: 6; border.color: parent.activeFocus ? Theme.accent : Theme.line }
    }
    component Action: AppButton { font.pixelSize: 12; implicitHeight: 31; leftPadding: 10; rightPadding: 10 }
    component Rule: GlassEdge { Layout.fillWidth:true; implicitHeight:1; color:Theme.line }
    contentItem: ColumnLayout {
        id: layout
        spacing: 11
        RowLayout {
            Copy {
                font.pixelSize: 22; font.weight: Font.DemiBold; color: Theme.text
                text: editor.original.id ? (editor.interview ? "Interview details" : "Edit event") : "New event"
            }
            Copy {
                color: Theme.accent
                horizontalAlignment: Text.AlignRight
                text: editor.at ? Qt.formatDate(new Date(editor.at*1000),"ddd, MMM d") : ""
            }
        }
        Flickable {
            id: scroll
            Layout.fillWidth: true; Layout.fillHeight: true
            implicitHeight: form.implicitHeight+4
            contentWidth: width; contentHeight: form.implicitHeight+4
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}
            ColumnLayout {
                id: form
                width: scroll.width-(scroll.height<implicitHeight ? 14 : 0)
                spacing: 11
                EventLinks { entry: editor.original; showing: editor.visible && !editor.shareSource }
                RowLayout {
                    visible: !editor.original.id
                    Layout.fillWidth: true
                    spacing: 6
                    Repeater {
                        model: ["Interview","Networking","Reminder","Personal"]
                        Action {
                            required property string modelData
                            Layout.fillWidth: true
                            text: modelData
                            selected: editor.kind===modelData
                            onClicked: editor.changeKind(modelData)
                        }
                    }
                }
                Copy {
                    visible: !!editor.original.id
                    text: editor.interview ? editor.firm : editor.kind
                    color: Theme.accent
                }
                Field {
                    id: eventName; objectName:"eventName"
                    visible: !editor.interview; maximumLength: 160
                    placeholderText: editor.reminder ? "What do you want to remember?" : editor.kind==="Networking" ? "Coffee with Alex" : "Event title"
                }
                InterviewRoles {
                    id: roles
                    visible: editor.kind==="Networking" || (editor.interview && !editor.original.id)
                    optional: !editor.interview
                    onPicked: application => { if (editor.interview) round.text=application.round || "Round 1" }
                }
                RowLayout {
                    visible: editor.interview
                    Copy { text: "Round"; Layout.maximumWidth: 58 }
                    Field { id: round; objectName: "eventRound"; maximumLength: 80; placeholderText:"Round 1" }
                }
                Rule {}
                RowLayout {
                    spacing: 9
                    Layout.fillWidth: true
                    ColumnLayout {
                        spacing: 4; Layout.preferredWidth: 175; Layout.fillWidth: true
                        Copy { text: "Date" }
                        Field { id: dateField; objectName:"eventDate"; placeholderText:"YYYY-MM-DD"; readOnly: editor.interview && editor.past && !!editor.original.id }
                    }
                    ColumnLayout {
                        spacing: 4; Layout.preferredWidth: 154; Layout.fillWidth: true
                        Copy { text: editor.interview && editor.past ? "Actual end" : "Local time" }
                        Field { id: timeField; objectName:"eventTime"; readOnly: dateField.readOnly; placeholderText:"2:30 PM" }
                    }
                    ColumnLayout {
                        visible: !editor.reminder && !(editor.interview && editor.past)
                        spacing: 4; Layout.preferredWidth: 125; Layout.fillWidth: true
                        Copy { text: "Minutes" }
                        Field { id: duration; objectName:"eventMinutes"; validator: IntValidator { bottom:1; top:1440 } }
                    }
                }
                RowLayout {
                    visible: !dateField.readOnly
                    spacing: 6; Layout.fillWidth: true
                    Action { text: "Today"; onClicked: editor.setDay(0) }
                    Action { text: "Tomorrow"; onClicked: editor.setDay(1) }
                    Item { Layout.fillWidth:true }
                    Repeater {
                        model: duration.visible ? ["15","30","45","60"] : []
                        Action {
                            required property string modelData
                            text: modelData; selected: duration.text===text
                            onClicked: duration.text=text
                        }
                    }
                }
                Copy { visible: editor.reminder; text: "Superday alerts you while open and catches up when you return." + (editor.wantPost ? " Google adds a popup at the start and keeps those 15 minutes free." : "") }
                Copy { visible: editor.past && editor.interview; text: "A past call uses its end time. This won’t schedule thank-you reminders." }
                Action {
                    visible: !editor.linkEmail
                    text: "+  Link original email"
                    quiet: true
                    textColor: Theme.accent
                    onClicked: editor.editEmailLink()
                }
                RowLayout {
                    Layout.fillWidth: true
                    visible: editor.linkEmail
                    Field {
                        id: emailLink
                        objectName: "eventEmailLink"
                        placeholderText: "Paste the URL of an open Gmail message"
                        maximumLength: 4096
                    }
                    Action { text: "Clear link"; quiet: true; onClicked: { emailLink.text=""; editor.linkEmail=false } }
                }
                Action {
                    text: (editor.expanded ? "−  " : "+  ") + (editor.interview ? "Interviewers and private notes" : "Private notes")
                    quiet: true; textColor: Theme.accent
                    onClicked: {
                        editor.expanded=!editor.expanded
                        if (editor.expanded) Qt.callLater(function() { scroll.contentY=Math.max(0,scroll.contentHeight-scroll.height) })
                    }
                }
                ColumnLayout {
                    visible: editor.expanded && editor.interview
                    Layout.fillWidth: true
                    Repeater {
                        id: panel; model: editor.attendees
                        RowLayout {
                            required property var modelData
                            required property int index
                            readonly property bool fixed: editor.past && !!editor.original.id && index < (editor.original.people||[]).length
                            function value() {return {name:person.text,email:email.text,role:role.text}}
                            Layout.fillWidth: true
                            Field { id: person; placeholderText:"Name"; text: parent.modelData.name||""; readOnly: parent.fixed && !!parent.modelData.name }
                            Field { id: email; placeholderText:"Email"; text:parent.modelData.email||""; readOnly:parent.fixed && !!parent.modelData.email; Layout.preferredWidth: 176 }
                            Field { id: role; placeholderText:"Title"; text:parent.modelData.role||"" }
                        }
                    }
                    Action { text:"+ Add interviewer"; onClicked: editor.attendees=editor.people().concat([{}]) }
                }
                TextArea {
                    id: notes; objectName: "eventNotes"; visible: editor.expanded
                    Layout.fillWidth: true; Layout.minimumWidth: 0; Layout.minimumHeight: 80
                    placeholderText:"Private notes"; textFormat: TextEdit.PlainText; wrapMode: TextEdit.Wrap
                    font.pixelSize: 13; selectByMouse: true
                    background: GlassEdge { color: Theme.surface; border.color: Theme.line; radius: 6 }
                }
                Copy {
                    visible: editor.wantPost
                    text: "Private event  ·  "+(editor.service.email || "Primary Google Calendar")+"\n"
                        + editor.summary + (editor.at ? "  ·  "+ Qt.formatDateTime(new Date(editor.at*1000),"MMM d, yyyy  h:mm AP")+" – "+editor.endLabel() : "")
                        + "\nOnly the title, timing and reminder settings are shared. No guests or notes."
                    color: Theme.text
                }
                Copy {
                    visible: editor.wantPost && !editor.service.canCreate
                    text: "Google’s permission covers viewing, creating, editing and deleting events on calendars you own. Superday only reads and creates events on your primary calendar."
                }
                Copy { visible: editor.signingIn && !!text; text: editor.service.status; color:Theme.warn }
                Copy { visible: editor.signingIn && !!text; text: editor.service.warning; color:Theme.warn }
                Copy {
                    visible: !!editor.original.linked || !!editor.original.hasCalendar || !!editor.original.pendingPost
                    text: editor.original.pendingPost ? "Creation unconfirmed. Check Google before retrying. Retry reuses the original event ID."
                          : "Already added to Google Calendar. Edits and deletions here only change Superday."
                }
                Action { text:"Unlock storage"; visible: !editor.tracker.view.unlocked; onClicked: editor.privacyRequested() }
            }
        }
        Rule {}
        RowLayout {
            visible: editor.canPost
            spacing: 7
            Action { text:"Superday only"; selected: !editor.google; onClicked: editor.google=false }
            Action {
                text:editor.original.pendingPost ? "Retry Google Calendar" : "Also add to Google Calendar"
                selected: editor.google
                onClicked: {
                    editor.google=true
                    Qt.callLater(function() { scroll.contentY=Math.max(0,scroll.contentHeight-scroll.height) })
                }
            }
        }
        Copy { text: editor.problem; color: Theme.danger; visible: !!text }
        Copy { visible: editor.deleting; text: "Remove this event and its note from Superday? Your Google calendar will stay unchanged."; color: Theme.warn }
        RowLayout {
            Layout.fillWidth:true
            Action {
                visible: !!editor.original.kind
                text: editor.deleting ? "Confirm removal" : "Remove"; textColor: Theme.danger; quiet:true
                onClicked: {
                    if (!editor.deleting) editor.deleting=true
                    else if (editor.tracker.changeItem(editor.original.id,"delete")) editor.close()
                    else editor.problem=backend.status
                }
            }
            Action {
                visible: !!editor.original.kind && !editor.deleting
                objectName: "toggleEventDone"
                text: editor.original.status==="Completed" ? "Reopen" : "Mark done"
                onClicked: {
                    if (editor.tracker.changeItem(editor.original.id,editor.original.status==="Completed" ? "reopen" : "done")) editor.close()
                    else editor.problem=backend.status
                }
            }
            Item { Layout.fillWidth:true }
            Action { text:"Cancel"; quiet:true; onClicked: editor.deleting ? editor.deleting=false : editor.close() }
            AppButton {
                objectName: "saveEvent"
                visible: !editor.deleting
                prominent: true
                enabled: !editor.wantPost || !editor.service.busy
                text: !editor.wantPost ? "Save" : editor.service.canCreate ? "Save + add to Google" : "Enable Google creation"
                onClicked: {
                    if (editor.wantPost && !editor.service.canCreate) {
                        editor.signingIn=true
                        editor.service.signIn(true)
                    } else editor.submit()
                }
            }
        }
    }
}
