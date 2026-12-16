import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Superday

Flickable {
    id: root
    readonly property var tracker: backend.tracker
    readonly property var dataView: tracker.view
    readonly property var current: dataView.current || ({})
    readonly property var apps: dataView.applications || []
    readonly property var meetings: dataView.meetings || []
    readonly property var tasks: dataView.tasks || []
    readonly property var questions: dataView.questions || []
    readonly property var suggestions: dataView.suggestions || []
    readonly property var mine: tasks.filter(t => t.app_id === current.id)
    readonly property var upcoming: apps.filter(a => a.upcoming && !a.archived).sort((a,b) => a.upcoming-b.upcoming)
    readonly property var pending: tasks.filter(t => t.state === "Pending")
    readonly property var job: backend.jobs.find(j => j.id === backend.jobId) || ({})
    property int tab: 0
    property bool showArchive: false
    readonly property bool narrow: width < 830
    property bool expandList: false
    property bool showAll: false
    property bool showReview: true
    onSuggestionsChanged: if (suggestions.length) showReview=true
    property string filter: ""
    property int previousApp: -1
    property double now: Date.now()/1000
    signal addRole()
    signal deleteRequested(double id, string roundName, int sessionCount)
    contentWidth: width
    contentHeight: body.implicitHeight + 60
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar {}
    Timer { interval: 15000; repeat: true; running: root.visible; onTriggered: root.now = Date.now()/1000 }
    onCurrentChanged: {
        if (previousApp !== (current.id || 0)) {
            previousApp = current.id || 0
            tab = 0
            showAll = false
            contentY = 0
        }
    }
    function stamp(seconds) {
        return seconds ? Qt.formatDateTime(new Date(seconds*1000), "MMM d, h:mm ap") : ""
    }
    function go(id, page) {
        if (tracker.selectApplication(id)) {
            expandList = false
            tab = page
            contentY = 0
        }
    }
    function reviewDue() {
        if (pending.length) go(pending[0].app_id, 2)
    }
    function meetingFor(id) { return meetings.find(m => m.id === id) || ({}) }
    function people(m) { return (m.people || []).map(p=>p.name || p.email).join(", ") }
    component Caption: Label {
        textFormat: Text.PlainText
        color: Theme.muted
        font.pixelSize: 12
        Layout.fillWidth: true
        wrapMode: Text.Wrap
    }
    component Title: Caption {
        color: Theme.text
        font.weight: Font.DemiBold
        font.pixelSize: 15
    }
    component Action: AppButton {
        font.pixelSize: 12
        implicitHeight: 32
        leftPadding: 12
        rightPadding: 12
    }
    component Strip: Flow {
        Layout.fillWidth: true
        spacing: 9
    }
    component Rule: Rectangle {
        Layout.fillWidth: true
        color: Theme.line
        implicitHeight: 1
    }
    component Tile: Rectangle {
        default property alias childrenInside: inside.data
        property bool activeTile: false
        signal activated()
        Layout.fillWidth: true
        radius: 10
        implicitHeight: inside.implicitHeight + 30
        color: activeTile ? Theme.accentSurface : mouse.containsMouse ? Theme.panelAlt : Theme.panel
        border.color: activeTile ? "#896441" : "transparent"
        activeFocusOnTab: true
        Keys.onReturnPressed: activated()
        Keys.onSpacePressed: activated()
        border.width: activeFocus ? 2 : 1
        ColumnLayout {
            id: inside
            x: 16; y: 15
            width: parent.width - 32
            spacing: 6
        }
        MouseArea {
            id: mouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: parent.activated()
        }
    }
    component Panel: Rectangle {
        default property alias childrenInside: box.data
        Layout.fillWidth: true
        implicitHeight: box.implicitHeight+36
        radius: 10
        color: Theme.panel
        ColumnLayout { id: box; x: 20; y: 18; width: parent.width-40; spacing: 13 }
    }

    ColumnLayout {
        id: body
        width: Math.min(1190,root.width-60)
        x: (root.width-width)/2
        y: 18
        spacing: 26
        RowLayout {
            Layout.fillWidth: true
            spacing: 10
            Title { text: backend.profileName + "  /  Dashboard"; font.pixelSize: 17; elide: Text.ElideRight; wrapMode: Text.NoWrap }
            Action { text: "Calendar"; quiet: true; enabled: !!backend.profileId && !backend.sessionOpen; onClicked: calendarPanel.show({}, true) }
            Action { text: "Privacy"; quiet: true; onClicked: dialogs.privacy() }
            Action { text: "Question Bank"; quiet: true; onClicked: backend.page = "library" }
            Action { text: "+ Add role"; enabled: !backend.sessionOpen; onClicked: root.addRole() }
        }
        Caption {
            visible: !!text
            color: backend.history.warning ? Theme.warn : Theme.accent
            text: backend.history.warning || (backend.history.finishing ? backend.history.status : "")
        }
        RowLayout {
            visible: root.pending.length > 0 || root.upcoming.length > 0
            Layout.fillWidth: true
            spacing: 22
            Tile {
                visible: root.pending.length>0
                readonly property var next: root.pending[0] || ({})
                onActivated: root.reviewDue()
                Caption {
                    text: (!parent.parent.next.due ? "OPEN TASK" : parent.parent.next.due <= root.now ? "DUE NOW" : "FOLLOW-UP") + "    ·    " + root.stamp(parent.parent.next.due)
                    color: Theme.accent
                }
                Title { text: (parent.parent.next.key ? (parent.parent.next.owner+"  ·  "+parent.parent.next.text+"  ·  ") : "Review thank-you  ·  ") + (parent.parent.next.company || parent.parent.next.title || "Interview") + (root.pending.length>1 ? "   +" + (root.pending.length-1) : "") }
            }
            Tile {
                visible: root.upcoming.length>0
                readonly property var next: root.upcoming[0] || ({})
                onActivated: root.go(next.id,1)
                Caption { text: "NEXT INTERVIEW    ·    " + root.stamp(parent.parent.next.upcoming); color: Theme.live }
                Title { text: [parent.parent.next.company, parent.parent.next.title].filter(Boolean).join("  ·  ") }
            }
        }
        GridLayout {
            columns: root.narrow ? 1 : 2
            Layout.fillWidth: true
            columnSpacing: 32
            rowSpacing: 26
            ColumnLayout {
                Layout.preferredWidth: root.narrow ? body.width : Math.min(288, body.width * 0.28)
                Layout.maximumWidth: Layout.preferredWidth
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignTop
                spacing: 13
                Action {
                    visible: root.narrow && !!root.current.id
                    text: root.expandList ? "Hide applications" : "Switch application   ›"
                    onClicked: root.expandList=!root.expandList
                }
                ColumnLayout {
                    visible: !root.narrow || root.expandList || !root.current.id
                    Layout.fillWidth: true
                    spacing: 13
                    RowLayout {
                        Title { text: "Applications" }
                        Action { text: root.showArchive ? "Active" : "Archived"; quiet: true; onClicked: root.showArchive=!root.showArchive }
                    }
                    TextField {
                        visible: root.apps.length>=5
                        placeholderText: "Filter by company or role"
                        font.pixelSize: 12
                        Layout.fillWidth: true
                        onTextChanged: root.filter=text.trim().toLowerCase()
                    }
                    Repeater {
                        id: appList
                        model: root.apps.filter(a => !!a.archived === root.showArchive && (a.company+" "+a.title).toLowerCase().includes(root.filter))
                        Tile {
                            required property var modelData
                            activeTile: modelData.id===root.current.id
                            enabled: !backend.sessionOpen
                            onActivated: root.go(modelData.id,0)
                            Title { text: (modelData.company || "Opportunity")+(modelData.cycle>1 ? "  ·  #"+modelData.cycle : ""); font.pixelSize: 14 }
                            Caption { text: modelData.title || "Untitled role" }
                            Caption { text: modelData.stage+"  ·  "+modelData.round; color: parent.parent.activeTile ? Theme.accent : Theme.text; Layout.topMargin: 5 }
                            Caption { text: modelData.ready+" of "+modelData.total+" ready" + (modelData.due ? "    ·    Thank-you" : "") }
                        }
                    }
                    Caption { visible: !appList.count; text: root.showArchive ? "No matching archived applications." : "Choose a saved role to start tracking." }
                    Rule { Layout.topMargin: 9 }
                    Title { text: "Saved roles"; font.pixelSize: 13 }
                    ComboBox {
                        id: roles
                        objectName: "rolePicker"
                        Layout.fillWidth: true
                        enabled: !backend.sessionOpen
                        implicitHeight: 34
                        font.pixelSize: 12
                        model: backend.jobs.map(j => [j.company,j.title].filter(Boolean).join(" · ") || "Saved role")
                        currentIndex: backend.jobs.findIndex(j=>j.id===backend.jobId)
                        displayText: currentIndex<0?"Select a role":currentText
                        onActivated: i => backend.jobId=backend.jobs[i].id
                    }
                    Action {
                        text: root.current.id ? "New application cycle" : "Track application"
                        enabled: backend.jobId>0 && !backend.sessionOpen
                        prominent: !root.current.id
                        onClicked: root.current.id ? dialogs.newCycle() : root.tracker.track()
                    }
                    Caption { visible: !!backend.resumeId; text: "Resume   ·   " + backend.resumeName; maximumLineCount: 2; elide: Text.ElideRight }
                    Action { text: "Change resume"; quiet: true; visible: !!backend.resumeId; enabled: !backend.sessionOpen; onClicked: backend.page="profile" }
                    Caption {
                        visible: !backend.resumeId
                        text: "Add a resume to prepare answers."
                    }
                    Action { visible: !backend.resumeId; text: "Add resume"; onClicked: backend.chooseResumeFile() }
                }
            }
            ColumnLayout {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Layout.alignment: Qt.AlignTop
                spacing: 19
                RowLayout {
                    Title {
                        text: root.job.company || (root.job.id ? "Opportunity" : "Track your first application")
                        font.pixelSize: 22
                    }
                    Action {
                        visible: !!root.current.id
                        text: root.current.archived ? "Archived · Edit" : (root.current.stage || "")+"  ·  "+elidedRound.elidedText+"   ›"
                        TextMetrics { id: elidedRound; text: root.current.round||""; font.pixelSize: 12; elide: Text.ElideRight; elideWidth: 170 }
                        enabled: !backend.sessionOpen
                        onClicked: dialogs.editStage()
                    }
                }
                Caption {
                    text: root.job.id ? [root.job.title,root.job.location].filter(Boolean).join("   ·   ") : "Choose a saved role or add a job description."
                    font.pixelSize: 13
                    visible: text.length>0
                    Layout.topMargin: -10
                }
                Strip {
                    visible: !!root.current.id
                    Repeater {
                        model: ["Preparation","Interviews  ·  "+root.meetings.length,"Follow-ups  ·  "+root.mine.filter(t=>t.state==="Pending").length]
                        Action {
                            required property string modelData
                            required property int index
                            text: modelData
                            selected: root.tab===index
                            quiet: !selected
                            onClicked: root.tab=index
                        }
                    }
                }
                ColumnLayout {
                    visible: !root.current.id || root.tab===0
                    Layout.fillWidth: true
                    spacing: 18
                    Panel {
                        visible: !!root.job.id
                        RowLayout {
                            Layout.fillWidth: true
                            Caption { text: "FROM THE JOB DESCRIPTION"; color: Theme.accent; font.letterSpacing: 0.8; font.pixelSize: 11 }
                            Action { text: "View role   ›"; quiet: true; implicitHeight: 23; onClicked: backend.page="jobs" }
                        }
                        Caption { text: backend.jobDescription.trim() || "Add role details for more specific suggestions."; maximumLineCount: 3; elide: Text.ElideRight; font.pixelSize: 13; color: Theme.text }
                    }
                    Caption { visible: !!root.job.id && !root.current.id; text: "Track this role to keep the interview rounds, questions and thank-yous together. Your existing Talk Track stays intact." }
                    Action { visible: !!root.job.id && !root.current.id; text: "Track this application"; enabled: !backend.sessionOpen; prominent: true; onClicked: root.tracker.track() }
                    Strip {
                        visible: !!root.current.id
                        Label {
                            text: "Questions they may ask you"
                            height: 32
                            verticalAlignment: Text.AlignVCenter
                            font.pixelSize: 15
                            font.weight: Font.DemiBold
                            rightPadding: 12
                            color: Theme.text
                        }
                        Action {
                            text: root.tracker.busy ? "Cancel suggestions" : "Suggest questions with AI"
                            prominent: true
                            enabled: !backend.sessionOpen
                            onClicked: root.tracker.busy ? root.tracker.cancelSuggestions() : dialogs.suggest()
                        }
                        Action { text: "Open Talk Track"; onClicked: root.tracker.openTalk(0) }
                        Action { text: "Set up live session"; onClicked: root.tracker.prepareSession(0); visible: !root.current.archived && !backend.sessionOpen }
                    }
                    Caption {
                        visible: !!root.current.id && !root.dataView.unlocked && !!root.dataView.initialized
                        text: "Private interview details are locked. Open Privacy to unlock them."
                        color: Theme.warn
                    }
                    Caption { visible: root.tracker.busy; text: "Preparing questions with " + backend.preparationProvider + "…" }
                    Action {
                        visible: root.suggestions.length>0
                        text: (root.showReview ? "Hide suggestions" : "Review suggestions")+"   ·   "+root.suggestions.length
                        onClicked: root.showReview=!root.showReview
                    }
                    Panel {
                        visible: root.suggestions.length>0 && root.showReview
                        Caption { text: "Edit and select what you want to rehearse. Existing answers are preserved." }
                        Repeater {
                            id: reviewRows
                            model: root.suggestions
                            ColumnLayout {
                                id: suggested
                                required property var modelData
                                property alias picked: choose.checked
                                property alias wording: suggestion.text
                                Layout.fillWidth: true
                                spacing: 5
                                RowLayout {
                                    Layout.fillWidth: true
                                    CheckBox { id: choose; Accessible.name: "Select question" }
                                    TextArea {
                                        id: suggestion
                                        text: suggested.modelData.wording
                                        wrapMode: TextEdit.Wrap
                                        selectByMouse: true
                                        font.pixelSize: 13
                                        Layout.fillWidth: true
                                        Layout.minimumWidth: 0
                                        background: Rectangle { radius: 6; color: Theme.surface }
                                    }
                                }
                                Caption {
                                    Layout.leftMargin: 45
                                    text: (modelData.stale?"Role changed · Review again. ":"")+(modelData.bank?"Question Bank match · Adapt for this role. ":"")+modelData.reason
                                }
                                Action {
                                    visible: !!suggested.modelData.existing || !!suggested.modelData.related
                                    text: suggested.modelData.existing ? "Open existing answer" : "Compare similar question"
                                    onClicked: root.tracker.openTalk(suggested.modelData.existing || suggested.modelData.related)
                                }
                            }
                        }
                        Strip {
                            function submit(dismiss) {
                                let list=[]
                                for(let i=0;i<reviewRows.count;++i) {
                                    let item=reviewRows.itemAt(i)
                                    if(item.picked) list.push({id:item.modelData.id,wording:item.wording})
                                }
                                root.tracker.review(list,dismiss)
                            }
                            Action { text: "Add selected to Talk Track"; prominent: true; enabled: !!backend.resumeId; onClicked: parent.submit(false) }
                            Action { text: "Dismiss selected"; onClicked: parent.submit(true) }
                        }
                    }
                    Caption { visible: !!root.current.id && !root.questions.length; text: "No questions yet. Ask for suggestions or write your first question in Talk Track." }
                    Repeater {
                        model: root.current.id ? root.questions.slice(0,root.showAll ? root.questions.length : 5) : []
                        Tile {
                            required property var modelData
                            onActivated: root.tracker.openTalk(modelData.id)
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 14
                                Title { text: modelData.canonical; font.pixelSize: 13; font.weight: Font.Medium }
                                Label { text: ["Needs answer","Draft","Ready"][modelData.rank]+"   ›"; font.pixelSize: 12; color: [Theme.warn,Theme.muted,Theme.good][modelData.rank] }
                            }
                            Caption { text: (modelData.stale?"Role updated · Review again. ":"") + (modelData.reason || modelData.templateTopic || "Talk Track"); visible: !!text }
                        }
                    }
                    Action { visible: root.questions.length>5; text: root.showAll ? "Show less" : "All "+root.questions.length+" questions"; onClicked: root.showAll=!root.showAll }
                }
                ColumnLayout {
                    visible: !!root.current.id && root.tab===1
                    Layout.fillWidth: true
                    spacing: 18
                    Strip {
                        Action { text: "Schedule interview"; prominent: true; enabled: !backend.sessionOpen; onClicked: dialogs.meeting({},false) }
                        Action { text: "From Google Calendar"; enabled: !backend.sessionOpen && !root.current.archived; onClicked: calendarPanel.show({},false) }
                        Action { text: "Log past call"; enabled: !backend.sessionOpen; onClicked: dialogs.meeting({},true) }
                    }
                    Caption { visible: !!backend.calendar.status && !calendarPanel.visible; text: backend.calendar.status; color: Theme.accent }
                    Caption { visible: !root.meetings.length; text: "Add a meeting or start a linked session. Calls stay here even when you take no notes." }
                    Caption {
                        visible: (root.dataView.unassigned||[]).length>0
                        text: (root.dataView.unassigned||[]).length+" earlier unlinked calls for this role. Log a past call, then choose Link earlier call."
                    }
                    Repeater {
                        model: root.meetings
                        Panel {
                            id: meetingCard
                            required property var modelData
                            readonly property var m: modelData
                            readonly property bool past: m.status==="Completed"
                            readonly property var linked: m.calendar || ({})
                            readonly property bool changedTime: !!linked.start && m.status==="Scheduled" && !linked.cancelled && linked.start !== m.scheduled
                            readonly property bool withdrawn: m.status==="Scheduled" && !!linked.cancelled
                            Title { text: m.round+"   ·   "+m.status }
                            Caption { text: root.stamp(m.started || m.scheduled || m.ended)+(m.ended && m.started ? "   –   "+root.stamp(m.ended):"")+(m.zone?"   ·   "+m.zone:"") }
                            Caption {
                                visible: m.hasCalendar
                                color: withdrawn || changedTime || m.calendarUnavailable ? Theme.warn : Theme.live
                                text: m.calendarUnavailable ? "Calendar link unavailable. Your local interview is still saved."
                                    : !linked.checked ? "Calendar link locked" : "Google Calendar    ·    Checked " + root.stamp(linked.checked)
                                    + (withdrawn ? "    ·    Canceled on Google. Review before canceling locally."
                                    : changedTime ? "    ·    Google time differs. " + calendarPanel.stamp(linked.start) : "")
                            }
                            Strip {
                                visible: meetingCard.m.hasCalendar && !!meetingCard.linked.checked && !backend.sessionOpen
                                enabled: !backend.calendar.busy
                                Action { text: "Use Google time"; visible: meetingCard.changedTime; onClicked: backend.calendar.resolve(meetingCard.m.id,"move",meetingCard.linked.revision) }
                                Action { text: "Confirm cancellation"; visible: meetingCard.withdrawn; textColor: Theme.danger; onClicked: backend.calendar.resolve(meetingCard.m.id,"cancel",meetingCard.linked.revision) }
                                Action { text: "Check for changes"; visible: meetingCard.m.status==="Scheduled"; onClicked: backend.calendar.refresh() }
                                Action { text: "Keep local and unlink"; quiet: true; onClicked: backend.calendar.resolve(meetingCard.m.id,"unlink",meetingCard.linked.revision) }
                            }
                            Caption { visible: !!text; text: m.secured && !root.dataView.unlocked ? "Private details locked" : root.people(m); color: Theme.accent }
                            Caption { visible: !!text; text: m.takeaway ? "SAVED TAKEAWAY" : ""; color: Theme.live; font.pixelSize: 11 }
                            Caption { visible: !!text; text: m.takeaway||""; color: Theme.text; font.pixelSize: 14 }
                            Caption { visible: !!text; text: m.notes||""; color: Theme.text; font.pixelSize: 13 }
                            Repeater {
                                model: meetingCard.m.sessions || []
                                ColumnLayout {
                                    required property var modelData
                                    Layout.fillWidth: true
                                    RowLayout {
                                        Layout.fillWidth: true
                                        Caption { text: "Session  ·  "+Qt.formatDateTime(new Date(modelData.started_at),"MMM d, h:mm ap") }
                                        Action {
                                            visible: !!modelData.transcriptState
                                            enabled: !backend.sessionOpen
                                            text: "Transcript   ·   "+(backend.history.finishing && modelData.transcriptState==="Interrupted"?"Finishing":modelData.transcriptState||"")+"   ›"
                                            onClicked: transcript.show(modelData.id)
                                        }
                                    }
                                    TextEdit {
                                        visible: !!text
                                        readOnly: true
                                        selectByMouse: true
                                        textFormat: TextEdit.RichText
                                        text: modelData.html || ""
                                        Layout.fillWidth: true
                                        Layout.minimumWidth: 0
                                        wrapMode: TextEdit.Wrap
                                        color: Theme.text
                                        font.pixelSize: 13
                                    }
                                }
                            }
                            Strip {
                                visible: !backend.sessionOpen && ["Scheduled","Interrupted","Completed"].includes(meetingCard.m.status)
                                Action {
                                    text: backend.history.finishing ? "Finishing transcript…" : "Debrief"
                                    visible: meetingCard.past
                                    enabled: root.dataView.unlocked && !backend.history.finishing
                                    prominent: true
                                    onClicked: recap.show(meetingCard.m)
                                }
                                Action { text: meetingCard.m.status==="Scheduled"?"Set up live":"Resume call"; visible: !root.current.archived; onClicked: root.tracker.prepareSession(meetingCard.m.id) }
                                Action { text: "Link calendar event"; visible: !meetingCard.m.hasCalendar && meetingCard.m.status!=="Interrupted" && !root.current.archived; onClicked: calendarPanel.show(meetingCard.m,false) }
                                Action { text: "Edit details"; visible: meetingCard.m.status!=="Interrupted"; enabled: !meetingCard.m.secured || root.dataView.unlocked; onClicked: dialogs.meeting(meetingCard.m,meetingCard.past) }
                                Action { text: meetingCard.past ? "Set follow-up time" : "Mark completed"; onClicked: dialogs.complete(meetingCard.m) }
                                Action { text: "No-show"; visible: !meetingCard.past; onClicked: root.tracker.meetingState(meetingCard.m.id,"No-show",0) }
                                Action { text: "Cancel meeting"; visible: !meetingCard.past; onClicked: root.tracker.meetingState(meetingCard.m.id,"Canceled",0) }
                                Action { text: "Link earlier call"; visible: meetingCard.past && (root.dataView.unassigned||[]).length>0; onClicked: dialogs.link(meetingCard.m) }
                            }
                            Action {
                                visible: !backend.sessionOpen
                                enabled: !backend.history.finishing
                                text: "Delete interview"
                                quiet: true
                                textColor: Theme.danger
                                onClicked: root.deleteRequested(meetingCard.m.id,meetingCard.m.round,meetingCard.m.sessions.length)
                            }
                        }
                    }
                    Action { text: "Browse earlier call notes"; onClicked: backend.page="preparation" }
                }
                ColumnLayout {
                    visible: !!root.current.id && root.tab===2
                    Layout.fillWidth: true
                    spacing: 17
                    Caption { text: "Thank-yous are due three hours after the call ends. Copy a draft and send it in your email app. Superday only reminds you while it is open." }
                    Caption { visible: !root.mine.length; text: "No follow-ups yet. Accepted debrief tasks appear here." }
                    Repeater {
                        model: root.mine
                        Panel {
                            id: taskRow
                            required property var modelData
                            readonly property var t: modelData
                            Title { text: (t.key ? t.owner+"  ·  "+t.text : t.name||"Confirm interviewer")+"  ·  "+t.round }
                            Caption { text: (t.state==="Pending" ? (!t.due?"No reminder":(t.due<=root.now?"Due now · ":"Due · ")+root.stamp(t.due)):t.state)+(t.email?"   ·   "+t.email:""); color: t.state==="Pending"?Theme.accent:Theme.good }
                            Strip {
                                visible: !!taskRow.t.key
                                Action { text: "Open debrief"; onClicked: recap.show(root.meetingFor(taskRow.t.interview_id)) }
                                Action { text: "Complete"; visible: taskRow.t.state==="Pending"; onClicked: backend.debrief.updateTask(taskRow.t.interview_id,taskRow.t.key,"complete") }
                                Action { text: "Remind in 1 hour"; visible: taskRow.t.state==="Pending"; onClicked: backend.debrief.updateTask(taskRow.t.interview_id,taskRow.t.key,"snooze") }
                                Action { text: "Skip"; visible: taskRow.t.state==="Pending"; onClicked: backend.debrief.updateTask(taskRow.t.interview_id,taskRow.t.key,"skip") }
                            }
                            Strip {
                                visible: !taskRow.t.key && taskRow.t.state==="Pending"
                                Action { text: "Review thank-you"; prominent: true; enabled: !taskRow.t.secured || root.dataView.unlocked; onClicked: dialogs.draft(taskRow.t) }
                                Action { text: "Snooze 1 hour"; onClicked: root.tracker.updateTask(taskRow.t.id,"Pending",Math.floor(Date.now()/1000)+3600) }
                                Action { text: "Sent elsewhere"; onClicked: root.tracker.updateTask(taskRow.t.id,"Sent elsewhere",0) }
                                Action { text: "Skip"; onClicked: root.tracker.updateTask(taskRow.t.id,"Skipped",0) }
                            }
                        }
                    }
                }
            }
        }
    }
    CalendarDialog { id: calendarPanel; onPrivacyRequested: dialogs.privacy() }
    DebriefDialog { id: recap; onShowSource: (session,segment) => transcript.show(session,segment) }
    TranscriptDialog { id: transcript }
    TrackerDialogs { id: dialogs; dashboard: root }
}
