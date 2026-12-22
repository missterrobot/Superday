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
    readonly property var mine: tasks.filter(t => !t.kind && t.app_id === current.id)
    readonly property var schedule: dataView.schedule || []
    readonly property var available: apps.filter(a => !a.archived)
    readonly property var untracked: backend.jobs.filter(j => !apps.some(a => a.job_id===j.id && !a.archived))
    readonly property var pending: tasks.filter(t => t.state === "Pending" || t.state === "Check Gmail")
    readonly property var job: backend.jobs.find(j => j.id === backend.jobId) || ({})
    property int tab: 0
    property bool showArchive: false
    property bool showAll: false
    property bool showReview: true
    onSuggestionsChanged: if (suggestions.length) showReview=true
    property string filter: ""
    property int previousApp: -1
    property double now: Date.now()/1000
    signal addRole()
    signal editRole()
    signal googleSettingsRequested()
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
        }
    }
    function stamp(seconds) {
        return seconds ? Qt.formatDateTime(new Date(seconds*1000), "MMM d, h:mm ap") : ""
    }
    function scrollTo(item) {
        Qt.callLater(function() {
            root.contentY = Math.min(Math.max(0,root.contentHeight-root.height), Math.max(0,item.mapToItem(body,0,0).y))
        })
    }
    function toCalendar() { contentY = 0 }
    function activate(id) {
        if (backend.sessionOpen) return false
        if (current.id !== id && !tracker.selectApplication(id)) return false
        return current.id === id
    }
    function go(id, page) {
        if (!activate(id)) return
        showArchive = !!current.archived
        tab = page
        scrollTo(appHeading)
    }
    function reviewDue() {
        if (pending.length) {
            toCalendar()
            planner.showTasks()
        }
        else if (current.id || available.length) go(current.id || available[0].id,2)
        else scrollTo(appHeading)
    }
    function openTask(task) {
        if (task.kind) { openRound(task,"details"); return }
        if (!activate(task.app_id)) return
        if (!dataView.unlocked) { dialogs.privacy(); return }
        const m = meetingFor(task.interview_id)
        if (!m.id) return
        if (task.key) recap.show(m)
        else thankYou.show(task)
    }
    function prepare(target) {
        if (!dataView.unlocked || backend.history.finishing || !brief.show(target))
            go(current.id,0)
    }
    function openRound(entry, action) {
        if (entry.kind) {
            if (!dataView.unlocked) { dialogs.privacy(); return }
            if (entry.locked) return
            if (action==="done" || action==="reopen") tracker.changeItem(entry.id,action)
            else editor.show(entry,false)
            return
        }
        const id = entry.id, application = entry.app_id
        if (!activate(application)) return
        const m = meetingFor(id)
        if (!m.id) return
        showArchive = !!current.archived
        if (action === "prepare") { prepare(id); return }
        if (action === "live") { tracker.prepareSession(id); return }
        if (action === "notes") {
            if (!dataView.unlocked) { dialogs.privacy(); return }
            editor.show(m,true)
            return
        }
        detail.meetingId = id
        detail.open()
    }
    function revealSaved(at) {
        planner.reveal(at)
        toCalendar()
    }
    Connections {
        target: backend
        function onSessionChanged() { if (backend.sessionOpen) detail.close() }
        function onDataChanged() {
            if (root.lastProfile !== backend.profileId) {
                root.lastProfile = backend.profileId
                root.showArchive = false
                search.text = ""
                planner.reset()
                root.toCalendar()
            }
        }
    }
    property double lastProfile: 0
    Component.onCompleted: lastProfile = backend.profileId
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
    component Rule: GlassEdge {
        Layout.fillWidth: true
        color: Theme.line
        implicitHeight: 1
    }
    component Tile: GlassEdge {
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
        width: Math.min(1520,root.width-48)
        x: (root.width-width)/2
        y: 18
        spacing: 22
        InterviewCalendar {
            id: planner
            Layout.fillWidth: true
            viewportHeight: root.height
            now: root.now
            pending: root.pending
            entries: root.schedule
            onOpenRound: (entry, action) => root.openRound(entry, action)
            onShowFollowUps: root.reviewDue()
            onOpenTask: task => root.openTask(task)
            onGoogle: settings => calendarPanel.show({}, settings)
            onScheduleAt: (at, past) => editor.show({scheduled:at},past)
            onShowDay: Qt.callLater(function() { root.contentY = Math.min(root.contentHeight-root.height,planner.agendaY+planner.y) })
        }
        Caption {
            visible: !!text
            color: backend.history.warning ? Theme.warn : Theme.accent
            text: backend.history.warning || (backend.history.finishing ? backend.history.status : "")
        }
        Rule {}
        RowLayout {
            id: appHeading
            Layout.fillWidth: true
            spacing: 10
            Title { text: "Applications   ·   " + backend.profileName; font.pixelSize: 17; elide: Text.ElideRight; wrapMode: Text.NoWrap; Layout.minimumWidth: 0 }
            Action { text: "↑ Calendar"; quiet: true; textColor: Theme.accent; onClicked: root.toCalendar() }
            Action { text: "Privacy"; quiet: true; onClicked: dialogs.privacy() }
            Action { text: "Question Bank"; quiet: true; onClicked: backend.page = "library" }
            Action { text: "+ Add role"; enabled: !backend.sessionOpen; onClicked: root.addRole() }
        }
        GridLayout {
            columns: 2
            Layout.fillWidth: true
            columnSpacing: root.width < 900 ? 18 : 32
            rowSpacing: 26
            ColumnLayout {
                Layout.preferredWidth: Math.min(310, body.width * 0.28)
                Layout.maximumWidth: Layout.preferredWidth
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignTop
                spacing: 13
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 13
                    RowLayout {
                        Title { text: root.showArchive ? "Archive" : "Active"; Layout.minimumWidth: 0 }
                        Action { text: root.showArchive ? "Active" : "Archived"; quiet: true; onClicked: root.showArchive=!root.showArchive }
                    }
                    TextField {
                        id: search
                        visible: root.apps.length+root.untracked.length>=5 || !!text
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
                    Action {
                        visible: !!root.current.id
                        text: "New application cycle"
                        enabled: !backend.sessionOpen
                        onClicked: dialogs.newCycle()
                    }
                    Title { text: "Saved roles"; visible: !!saved.count; font.pixelSize: 13 }
                    Repeater {
                        id: saved
                        model: root.untracked.filter(j => (j.company+" "+j.title).toLowerCase().includes(root.filter))
                        Tile {
                            required property var modelData
                            enabled: !backend.sessionOpen
                            activeTile: backend.jobId===modelData.id && !root.current.id
                            onActivated: {
                                backend.jobId=modelData.id
                                root.tab=0
                                root.scrollTo(appHeading)
                            }
                            Title { text: modelData.company || "Opportunity"; font.pixelSize: 13 }
                            Caption { text: modelData.title || "Untitled role" }
                        }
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
                        model: ["Preparation","Interviews  ·  "+root.meetings.length,"Follow-ups  ·  "+root.mine.filter(t=>t.state==="Pending" || t.state==="Check Gmail").length]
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
                    RowLayout {
                        visible: !!root.current.id
                        Layout.fillWidth: true
                        ColumnLayout {
                            Title { text: "Interview brief" }
                            Caption { text: root.dataView.unlocked ? "Review previous rounds and rehearse questions for your next interview." : "Unlock interview storage to use your previous rounds." }
                        }
                        Action {
                            text: backend.history.finishing ? "Finishing transcript…" : root.dataView.unlocked ? "Open brief" : "Unlock storage"
                            selected:true
                            enabled: !backend.sessionOpen && !backend.history.finishing
                            onClicked: root.dataView.unlocked ? brief.show(0) : dialogs.privacy()
                        }
                    }
                    Panel {
                        visible: !!root.job.id
                        RowLayout {
                            Layout.fillWidth: true
                            Caption { text: "FROM THE JOB DESCRIPTION"; color: Theme.accent; font.letterSpacing: 0.8; font.pixelSize: 11 }
                            Action { text: backend.jobDescription ? "Edit role" : "Add details"; enabled: !backend.sessionOpen; implicitHeight: 29; onClicked: root.editRole() }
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
                    Action { text: "Schedule interview"; prominent: true; enabled: !backend.sessionOpen; onClicked: editor.show({},false) }
                        Action { text: "From Google Calendar"; enabled: !backend.sessionOpen && !root.current.archived; onClicked: calendarPanel.show({},false) }
                    Action { text: "Log past call"; enabled: !backend.sessionOpen; onClicked: editor.show({},true) }
                    }
                    Caption { visible: !!backend.calendar.status && !calendarPanel.visible; text: backend.calendar.status; color: Theme.accent }
                    Caption { visible: !root.meetings.length; text: "Add a meeting or start a linked session. Calls stay here even when you take no notes." }
                    Caption {
                        visible: (root.dataView.unassigned||[]).length>0
                        text: (root.dataView.unassigned||[]).length+" earlier unlinked calls for this role. Log a past call, then choose Link earlier call."
                    }
                    Repeater {
                        // Creating a first saved interview can replace the dashboard
                        // while its hidden session delegates are still loading.
                        model: root.tab === 1 ? root.meetings : []
                        MeetingPanel {
                            required property var modelData
                            m: modelData
                        }
                    }
                    Action { text: "Browse earlier call notes"; onClicked: backend.page="preparation" }
                }
                ColumnLayout {
                    visible: !!root.current.id && root.tab===2
                    Layout.fillWidth: true
                    spacing: 17
                    Caption { text: "Thank-yous are due three hours after the call ends. You approve each email. Reminders appear while Superday is open." }
                    Caption { visible: !root.mine.length; text: "No follow-ups yet. Accepted debrief tasks appear here." }
                    Repeater {
                        model: root.tab === 2 ? root.mine : []
                        TaskCard { required property var modelData; t:modelData }
                    }
                }
            }
        }
    }
    component TaskCard: Panel {
        id: taskRow
        required property var t
        Title { text: (t.key ? t.owner+"  ·  "+t.text : t.name||"Confirm interviewer")+"  ·  "+t.round }
        Caption {
            text: (t.state==="Pending" ? (t.savedDraft ? "Draft saved   ·   " : "") + (!t.due ? "No reminder" : (t.due<=root.now ? "Due now   ·   " : "Due   ·   ")+root.stamp(t.due))
                  : backend.calendar.sending===t.id ? "Sending…" : t.state + (t.sentAt ? "   ·   "+root.stamp(t.sentAt) : ""))
                  + (t.to ? "   ·   "+t.to : "")
            color: t.state==="Pending" || t.state==="Check Gmail" ? Theme.accent : Theme.good
        }
        Action {
            visible: !taskRow.t.key && ["Check Gmail","Sent via Gmail"].includes(taskRow.t.state)
            text: taskRow.t.state==="Check Gmail" ? "Check send status" : "View sent email"
            enabled: backend.calendar.sending!==taskRow.t.id && !backend.sessionOpen
            onClicked: root.openTask(taskRow.t)
        }
        Strip {
            visible: !!taskRow.t.key
            Action { text: "Open debrief"; onClicked: recap.show(root.meetingFor(taskRow.t.interview_id)) }
            Action { text: "Complete"; visible: taskRow.t.state==="Pending"; onClicked: backend.debrief.updateTask(taskRow.t.interview_id,taskRow.t.key,"complete") }
            Action { text: "Remind in 1 hour"; visible: taskRow.t.state==="Pending"; onClicked: backend.debrief.updateTask(taskRow.t.interview_id,taskRow.t.key,"snooze") }
            Action { text: "Dismiss"; visible: taskRow.t.state==="Pending"; enabled: !backend.sessionOpen; onClicked: root.tracker.dismissReminder(taskRow.t) }
        }
        Strip {
            visible: !taskRow.t.key && taskRow.t.state==="Pending"
            Action { objectName: "thankYou-"+taskRow.t.id; text: "Review thank-you"; prominent: true; enabled: !backend.sessionOpen; onClicked: root.openTask(taskRow.t) }
            Action { text: "Dismiss"; enabled: !backend.sessionOpen; onClicked: root.tracker.dismissReminder(taskRow.t) }
            Action { text: "Snooze 1 hour"; onClicked: root.tracker.updateTask(taskRow.t.id,"Pending",Math.floor(Date.now()/1000)+3600) }
            Action { text: "Sent elsewhere"; onClicked: root.tracker.updateTask(taskRow.t.id,"Sent elsewhere",0) }
        }
    }

    component MeetingPanel: Panel {
        id: meetingCard
        required property var m
        property bool inDialog: false
        readonly property bool past: m.status==="Completed"
        readonly property var linked: m.calendar || ({})
        readonly property bool changedTime: !!linked.start && m.status==="Scheduled" && !linked.cancelled && linked.start !== m.scheduled
        readonly property bool withdrawn: m.status==="Scheduled" && !!linked.cancelled
        Title { text: (m.round || "")+"   ·   "+(m.status || "") }
        Caption { text: root.stamp(m.started || m.scheduled || m.ended)+(m.ended && m.started ? "   –   "+root.stamp(m.ended):"")+(m.zone?"   ·   "+m.zone:"") }
        Caption {
            visible: !!m.hasCalendar
            color: withdrawn || changedTime || m.calendarUnavailable ? Theme.warn : Theme.live
            text: m.calendarUnavailable ? "Calendar link unavailable. Your local interview is still saved."
                : !linked.checked ? "Calendar link locked" : "Google Calendar    ·    Checked " + root.stamp(linked.checked)
                + (withdrawn ? "    ·    Canceled on Google. Review before canceling locally."
                : changedTime ? "    ·    Google time differs. " + calendarPanel.stamp(linked.start) : "")
        }
        Strip {
            visible: !!meetingCard.m.hasCalendar && !!meetingCard.linked.checked && !backend.sessionOpen
            enabled: !backend.calendar.busy
            Action { text: "Google Calendar ↗"; visible: !meetingCard.inDialog; onClicked: backend.calendar.inspectEvent(meetingCard.m.id,true) }
            Action { text: "Use Google time"; visible: meetingCard.changedTime; onClicked: backend.calendar.resolve(meetingCard.m.id,"move",meetingCard.linked.revision) }
            Action { text: "Confirm cancellation"; visible: meetingCard.withdrawn; textColor: Theme.danger; onClicked: backend.calendar.resolve(meetingCard.m.id,"cancel",meetingCard.linked.revision) }
            Action { text: "Check for changes"; visible: meetingCard.m.status==="Scheduled"; onClicked: backend.calendar.refresh() }
            Action { text: "Keep local and unlink"; quiet: true; onClicked: backend.calendar.resolve(meetingCard.m.id,"unlink",meetingCard.linked.revision) }
        }
        Caption { visible: !!text; text: m.secured && !root.dataView.unlocked ? "Private details locked" : root.people(m); color: Theme.accent }
        Strip {
            visible: !backend.sessionOpen && ["Scheduled","Interrupted","Completed"].includes(meetingCard.m.status)
            Action {
                text: backend.history.finishing ? "Finishing transcript…" : "Debrief"
                visible: meetingCard.past
                enabled: root.dataView.unlocked && !backend.history.finishing
                prominent: true
                onClicked: recap.show(meetingCard.m)
            }
            Action { text: meetingCard.m.status==="Scheduled"?"Set up live":"Resume call"; prominent: meetingCard.m.status==="Scheduled"; visible: !root.current.archived; onClicked: { const id = meetingCard.m.id; detail.close(); root.tracker.prepareSession(id) } }
            Action { text: "Link calendar event"; visible: !meetingCard.m.hasCalendar && meetingCard.m.status!=="Interrupted" && !root.current.archived; onClicked: calendarPanel.show(meetingCard.m,false) }
            Action { text: "Edit details"; visible: meetingCard.m.status!=="Interrupted"; enabled: !meetingCard.m.secured || root.dataView.unlocked; onClicked: editor.show(meetingCard.m,meetingCard.past) }
            Action { text: meetingCard.past ? "Set follow-up time" : "Mark completed"; onClicked: dialogs.complete(meetingCard.m) }
            Action { text: "No-show"; visible: !meetingCard.past; onClicked: root.tracker.meetingState(meetingCard.m.id,"No-show",0) }
            Action { text: "Cancel meeting"; visible: !meetingCard.past; onClicked: root.tracker.meetingState(meetingCard.m.id,"Canceled",0) }
            Action { text: "Link earlier call"; visible: meetingCard.past && (root.dataView.unassigned||[]).length>0; onClicked: dialogs.link(meetingCard.m) }
        }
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
        Action {
            visible: !backend.sessionOpen
            enabled: !backend.history.finishing
            text: "Delete interview"
            quiet: true
            textColor: Theme.danger
            onClicked: { root.deleteRequested(meetingCard.m.id,meetingCard.m.round,meetingCard.m.sessions.length); detail.close() }
        }
    }

    Dialog {
        id: detail
        property double meetingId: 0
        readonly property var meeting: root.meetingFor(meetingId)
        onMeetingChanged: if (visible && !meeting.id) close()
        property bool more:false
        readonly property bool finished: meeting.status==="Completed"
        readonly property var notes: (meeting.sessions || []).filter(s=>!!s.html)
        property bool showNotes: false
        readonly property var actions: root.mine.filter(t => t.interview_id===detail.meetingId)
        readonly property var upcoming: root.schedule.find(e=>!e.kind && e.app_id===root.current.id && e.status==="Scheduled" && e.at>=root.now)
        onClosed: meetingId=0
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(765,parent.width-50)
        height: Math.min(detailLayout.implicitHeight+44,parent.height-48)
        modal: true
        padding: 22
        background: GlassEdge { radius: 14; color: Theme.surface; border.color: Theme.line }
        contentItem: ColumnLayout {
            id: detailLayout
            spacing: 14
            RowLayout {
                Layout.fillWidth: true
                ColumnLayout {
                    spacing:4
                    Title { text: [root.current.company, root.current.title].filter(Boolean).join("   ·   "); font.pixelSize: 17 }
                    Caption { visible:detail.finished; text:[detail.meeting.round,root.stamp(detail.meeting.started || detail.meeting.scheduled || detail.meeting.ended)].filter(Boolean).join("   ·   ") }
                }
                Action {
                    text: "Prepare"
                    visible: detail.meeting.status==="Scheduled" && !root.current.archived
                    onClicked: { const target=detail.meetingId; detail.close(); root.prepare(target) }
                }
                Action { text: "Close"; onClicked: detail.close() }
            }
            Flickable {
                id: detailScroll
                Layout.fillWidth: true
                Layout.fillHeight: true
                implicitHeight: detailPanel.implicitHeight
                contentWidth: width
                contentHeight: detailPanel.implicitHeight
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {}
                ColumnLayout {
                    id: detailPanel
                    width: detailScroll.width - (detailScroll.height < implicitHeight ? 12 : 0)
                    spacing:13
                    EventLinks {
                        entry: detail.meeting
                        showing: detail.visible && !calendarPanel.visible
                        allowLink: ["Scheduled","Completed"].includes(detail.meeting.status)
                        onLinkRequested: {
                            editor.show(detail.meeting, detail.finished)
                            editor.editEmailLink()
                        }
                    }
                    ColumnLayout {
                        visible: detail.finished
                        Layout.fillWidth:true
                        spacing:13
                        Panel {
                            RowLayout {
                                Title { text:"Call review" }
                                Action { text:"Edit notes"; onClicked:editor.show(detail.meeting,true); enabled:root.dataView.unlocked }
                                Action {
                                    text:backend.history.finishing ? "Finishing transcript…" : "Debrief"
                                    enabled:root.dataView.unlocked && !backend.history.finishing
                                    selected:true; onClicked:recap.show(detail.meeting)
                                }
                            }
                            Caption {
                                visible:!root.dataView.unlocked
                                text:"Unlock interview storage to review this call."
                            }
                            Action { visible:!root.dataView.unlocked; text:"Unlock storage"; onClicked:dialogs.privacy() }
                            Caption { visible:!!detail.meeting.takeaway; text:detail.meeting.takeaway || ""; color:Theme.text; font.pixelSize:14 }
                            Caption { visible:!!detail.meeting.notes; text:detail.meeting.notes || ""; maximumLineCount:4; elide:Text.ElideRight }
                            Caption { visible:root.dataView.unlocked && !detail.meeting.notes && !detail.meeting.takeaway && !detail.notes.length; text:"Add notes or save a takeaway in the debrief." }
                            Action {
                                visible:root.dataView.unlocked && detail.notes.length>0
                                text:detail.showNotes ? "Hide session notes" : "Show session notes"
                                onClicked:detail.showNotes=!detail.showNotes
                            }
                            Repeater {
                                model:detail.showNotes && root.dataView.unlocked ? detail.notes : []
                                ColumnLayout {
                                    required property var modelData
                                    Layout.fillWidth:true
                                    Caption { text:Qt.formatDateTime(new Date(modelData.started_at),"MMM d, h:mm ap") }
                                    TextEdit {
                                        Layout.fillWidth:true; Layout.minimumWidth:0
                                        text:modelData.html; textFormat:TextEdit.RichText
                                        readOnly:true; selectByMouse:true; wrapMode:TextEdit.Wrap
                                        font.pixelSize:13; color:Theme.text
                                    }
                                }
                            }
                            Strip {
                                visible:(detail.meeting.sessions || []).some(s=>!!s.transcriptState)
                                Repeater {
                                    model:(detail.meeting.sessions || []).filter(s=>!!s.transcriptState)
                                    Action {
                                        required property var modelData
                                        text:"Transcript   ·   "+Qt.formatDateTime(new Date(modelData.started_at),"MMM d, h:mm ap")+"   ›"
                                        enabled:root.dataView.unlocked
                                        onClicked:transcript.show(modelData.id)
                                    }
                                }
                            }
                        }
                        RowLayout {
                            Title { text:"Thank-yous and next steps" }
                            Action { text:"Set follow-up time"; quiet:true; onClicked:dialogs.complete(detail.meeting) }
                        }
                        Caption { visible:!detail.actions.length; text:"Confirm the actual end time to start thank-you reminders. Accepted debrief tasks will also appear here." }
                        Repeater {
                            model:detail.actions
                            TaskCard { required property var modelData; t:modelData }
                        }
                        Rule {}
                        RowLayout {
                            ColumnLayout {
                                Title { text:detail.upcoming ? "Up next   ·   "+detail.upcoming.round : "Next round" }
                                Caption { text:detail.upcoming ? root.stamp(detail.upcoming.at) : "Review the Talk Track and prepare questions for this opportunity." }
                            }
                            Action { text:"Prepare"; prominent:true; onClicked:{ const target=detail.upcoming?.id || 0; detail.close(); root.prepare(target) } }
                            Action { text:"Schedule"; visible:!detail.upcoming && !root.current.archived; onClicked: editor.show({},false) }
                        }
                        Action { text: detail.more ? "Hide interview details" : "More interview details"; quiet:true; onClicked:detail.more=!detail.more }
                    }
                    MeetingPanel { visible:!detail.finished || detail.more; m: detail.meeting; inDialog:true }
                }
            }
        }
        onOpened: { more=false; showNotes=false; detailScroll.contentY=0 }
    }
    ThankYouDialog { id: thankYou }
    RoundBriefDialog {
        id: brief
        onReviewCall: id => { detail.meetingId=id; detail.open() }
        onOpenPreparation: root.go(root.current.id,0)
        onShowSource: (session,segment) => transcript.show(session,segment)
    }
    EventEditor {
        id: editor
        shareSource: detail.visible && detail.meetingId === original.id
        onSaved: at => root.revealSaved(at)
        onPrivacyRequested: dialogs.privacy()
    }
    CalendarDialog {
        id: calendarPanel
        onPrivacyRequested: dialogs.privacy()
        onScheduled: at => root.revealSaved(at)
        onGoogleSettingsRequested: {
            detail.close()
            root.googleSettingsRequested()
        }
    }
    DebriefDialog { id: recap; onShowSource: (session,segment) => transcript.show(session,segment) }
    TranscriptDialog { id: transcript }
    TrackerDialogs { id: dialogs; dashboard: root }
}
