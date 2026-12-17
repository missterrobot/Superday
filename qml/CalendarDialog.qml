import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Superday

Dialog {
    id: panel
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(740, parent.width - 48)
    height: Math.min(685, parent.height - 48)
    padding: 24
    modal: true
    closePolicy: Popup.CloseOnEscape
    background: Rectangle { color: Theme.panel; radius: Theme.radius; border.color: Theme.line }
    readonly property var service: backend.calendar
    readonly property var current: backend.tracker.view.current || ({})
    readonly property var choice: service.selection
    readonly property bool linked: !!service.email
    readonly property bool needsSelection: !linked && service.accounts.length > 0
    readonly property bool unlocked: !!backend.tracker.view.unlocked
    readonly property bool canBrowse: linked && unlocked && !service.busy && !service.reconnect
    readonly property bool isPast: !!choice.end && choice.end <= Date.now()/1000
    property double context: 0
    property double candidate: 0
    property var target: ({})
    property bool manage: false
    property bool confirming: false
    signal privacyRequested()
    signal googleSettingsRequested()
    signal scheduled(double at)
    function stamp(seconds) {
        return seconds ? Qt.formatDateTime(new Date(seconds * 1000),"ddd, MMM d, yyyy   h:mm ap t") : ""
    }
    function show(m, settings) {
        target = m || ({})
        manage = !!settings || !canBrowse
        confirming = false
        context = current.id || 0
        candidate = backend.profileId
        search.text = ""
        roles.reset()
        round.text = target.round || roles.selected.round || "Round 1"
        open()
        if (canBrowse && !manage) service.browse()
    }
    function save() {
        let selected = []
        for (let i=0; i<contacts.count; ++i)
            if (contacts.itemAt(i).checked) selected.push(i)
        const at = choice.start
        const existing = !!target.id
        if (service.link(target.id || 0, round.text, selected, roles.selectedId, existing ? {} : roles.newFirm)) {
            close()
            if (!existing) scheduled(at)
        }
    }
    onClosed: {
        service.cancel()
        target = ({})
        search.text = ""
        round.text = ""
    }
    Connections {
        target: backend.tracker
        function onChanged() {
            if (panel.visible && (panel.context !== (panel.current.id || 0) || panel.candidate !== backend.profileId))
                panel.close()
        }
    }
    Connections {
        target: backend
        function onSessionChanged() { if (panel.visible && backend.sessionOpen) panel.close() }
    }
    component Copy: Label {
        Layout.fillWidth: true
        Layout.minimumWidth: 0
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
        color: Theme.muted
        font.pixelSize: 13
    }
    component Heading: Copy { color: Theme.text; font.weight: Font.DemiBold; font.pixelSize: 15 }
    component Action: AppButton { implicitHeight: 33; font.pixelSize: 12 }
    component Rule: Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.line }
    component Field: TextField {
        Layout.fillWidth: true
        implicitHeight: 36
        font.pixelSize: 14
        selectByMouse: true
    }
    contentItem: ColumnLayout {
        spacing: 15
        RowLayout {
            Layout.fillWidth: true
            ColumnLayout {
                spacing: 6
                Heading { font.pixelSize: 21; text: panel.choice.id ? "Confirm interview" : "Google Calendar" }
                Copy {
                    text: [backend.profileName, panel.service.email, !panel.linked ? "" : panel.service.canCreate ? "Calendar read + create" : "Calendar read-only", panel.service.canSend ? "Gmail send" : ""].filter(Boolean).join("    ·    ")
                    color: panel.linked ? Theme.good : Theme.muted
                }
            }
            Action {
                text: "Google settings"
                enabled: !panel.service.busy
                onClicked: { panel.close(); panel.googleSettingsRequested() }
            }
            Action { text: "Close"; onClicked: panel.close() }
        }
        Rule {}
        Flickable {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: !panel.linked || panel.manage || !panel.unlocked || panel.service.reconnect
            boundsBehavior: Flickable.StopAtBounds
            contentWidth: width
            contentHeight: setup.implicitHeight
            clip: true
            ScrollBar.vertical: ScrollBar {}
            ColumnLayout {
                id: setup
                width: parent.width - 16
                spacing: 16
                Heading { text: panel.linked ? "Connection settings" : panel.needsSelection ? "Choose an account in Google settings" : "Connect your Google account" }
                Copy { text: panel.service.canCreate ? "Event creation enabled. Superday adds only events you choose to your primary calendar. Local edits and deletions stay local."
                    : "The standard connection reads your primary calendar. To add events, enable creation below." }
                Copy { text: "Google’s creation permission allows reading, creating, changing and deleting events on calendars you own. Superday only reads and creates events. It never invites guests or reads Gmail." }
                Copy { text: "Choose which interviews and contacts to save. Other events stay in memory while you browse. Calendar data is excluded from AI prompts." }
                ColumnLayout {
                    visible: !panel.linked && !panel.needsSelection
                    Layout.fillWidth: true
                    spacing: 10
                    Heading { text: "One-time setup" }
                    Copy { text: "1. Create a Google Cloud project named Superday and enable the Google Calendar API." }
                    Flow {
                        Layout.fillWidth: true
                        spacing: 8
                        Action { text: "Create project  ↗"; onClicked: Qt.openUrlExternally("https://console.cloud.google.com/projectcreate") }
                        Action { text: "Calendar API  ↗"; onClicked: Qt.openUrlExternally("https://console.cloud.google.com/apis/library/calendar-json.googleapis.com") }
                    }
                    Copy { text: "2. In Google Auth Platform, name the app Superday. Choose External, leave it in Testing and add your Gmail address under Audience → Test users." }
                    Copy { text: "3. In Clients, create a Desktop app and download its JSON file. Keep it outside the project folder. Choose it below to sign in." }
                    Flow {
                        Layout.fillWidth: true
                        spacing: 8
                        Action { text: "Google Auth Platform  ↗"; onClicked: Qt.openUrlExternally("https://console.cloud.google.com/auth/overview") }
                        Action { text: "Select JSON and sign in"; prominent: true; enabled: !panel.service.busy; onClicked: panel.service.signIn() }
                    }
                }
                Copy { text: "Superday tries to save your connection in the system keyring. While the Google project is in Testing, expect to reconnect after seven days." }
                Rule {}
                Heading { text:"Thank-you emails" }
                Copy { text:panel.service.canSend ? "Sending is enabled. Superday only sends after you review the email and click Send via Gmail."
                    : "Optional Gmail send-only access lets you send a reviewed thank-you without giving Superday inbox access. Drafts stay local. Enable the Gmail API in your existing Google project first." }
                Flow {
                    visible: !panel.needsSelection && !panel.service.canSend && !panel.confirming
                    Layout.fillWidth:true; spacing:8; enabled:!panel.service.busy
                    Action { text:"Gmail API  ↗"; onClicked:Qt.openUrlExternally("https://console.cloud.google.com/apis/library/gmail.googleapis.com") }
                    Action { text:"Enable Gmail"; onClicked:panel.service.signIn(panel.service.canCreate,true) }
                }
                Rule {}
                Action {
                    visible: panel.linked && !panel.service.canCreate && !panel.confirming
                    enabled: !panel.service.busy
                    text: "Enable Google event creation"
                    onClicked: panel.service.signIn(true)
                }
                Flow {
                    Layout.fillWidth: true
                    visible: panel.linked && !panel.confirming
                    enabled: !panel.service.busy
                    spacing: 8
                    Action {
                        text: "Browse events"
                        prominent: true
                        enabled: panel.canBrowse
                        onClicked: { panel.manage = false; panel.service.browse() }
                    }
                    Action { text: "Check linked interviews"; enabled: panel.canBrowse; onClicked: panel.service.refresh() }
                    Action { text: "Reconnect"; onClicked: panel.service.signIn(panel.service.canCreate) }
                }
                Copy { visible: !panel.unlocked; text: "Unlock interview storage before browsing or linking events."; color: Theme.warn }
                Action { visible: !panel.unlocked; text: "Open Privacy"; onClicked: { panel.close(); panel.privacyRequested() } }
                Action {
                    text: "Disconnect account"
                    visible: (panel.linked || panel.service.saved) && !panel.confirming
                    enabled: !panel.service.busy
                    onClicked: panel.confirming = true
                }
                Copy {
                    visible: panel.confirming
                    text: "Disconnecting removes only the active Google account from this profile. Linked interviews stay on this device. Revoking also removes this app’s Google access for that account on other devices."
                }
                Flow {
                    visible: panel.confirming
                    Layout.fillWidth: true
                    spacing: 8
                    enabled: !panel.service.busy
                    Action { text: "Keep connected"; onClicked: panel.confirming = false }
                    Action { text: "Disconnect locally"; onClicked: { panel.confirming = false; panel.service.disconnectCalendar(false) } }
                    Action { text: "Revoke and disconnect"; textColor: Theme.danger; visible: panel.linked; onClicked: {panel.confirming = false; panel.service.disconnectCalendar(true)} }
                }
            }
        }
        ColumnLayout {
            visible: panel.linked && !panel.manage && panel.unlocked && !panel.service.reconnect && !panel.choice.id
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 12
            Heading { text: panel.target.id ? [panel.current.company, panel.current.title, panel.target.round].filter(Boolean).join("  ·  ") : "Choose an event to link" }
            Copy { text: "Primary calendar    ·    Past 7 days and next 30 days    ·    Local time    ·    Timed events only" }
            RowLayout {
                Layout.fillWidth: true
                Field { id: search; placeholderText: "Search event titles" }
                Action { text: "Refresh"; enabled: panel.canBrowse; onClicked: panel.service.browse() }
            }
            ListView {
                id: listing
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 8
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {}
                model: panel.service.events.map((e,i)=>({entry:e,number:i})).filter(v=>v.entry.title.toLowerCase().includes(search.text.toLowerCase().trim()))
                delegate: Rectangle {
                    id: eventRow
                    required property var modelData
                    readonly property var entry: modelData.entry
                    width: listing.width-16
                    implicitHeight: row.implicitHeight+26
                    color: Theme.surface
                    radius: 9
                    RowLayout {
                        id: row
                        x: 14; y: 13; width: parent.width-28
                        ColumnLayout {
                            spacing: 6
                            Heading { text: eventRow.entry.title || "Untitled event"; font.pixelSize: 14 }
                            Copy { text: panel.stamp(eventRow.entry.start) + (eventRow.entry.series ? "   ·   Recurring" : "") + (eventRow.entry.tentative ? "   ·   Tentative" : "") }
                        }
                        Action {
                            visible: !!String(eventRow.entry.calendar || "")
                            text: "Calendar ↗"
                            quiet: true
                            onClicked: panel.service.openCalendar(String(eventRow.entry.calendar))
                        }
                        Action { text: "Review"; enabled: panel.canBrowse; onClicked: panel.service.select(eventRow.modelData.number) }
                    }
                }
                Copy { anchors.centerIn: parent; visible: !listing.count && !!search.text && !panel.service.busy; text: "No matching events" }
            }
        }
        Flickable {
            visible: !!panel.choice.id
            Layout.fillHeight: true
            Layout.fillWidth: true
            contentWidth: width
            contentHeight: details.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}
            ColumnLayout {
                id: details
                width: parent.width - 16
                spacing: 14
                Heading { text: panel.choice.title || "Untitled event" }
                Copy { text: panel.stamp(panel.choice.start)+"   –   "+panel.stamp(panel.choice.end); color: Theme.accent }
                EventLinks { entry: panel.choice; showing: panel.visible; preview: true }
                Copy { visible: !!panel.target.id; text: [panel.current.company,panel.current.title].filter(Boolean).join("   ·   ") }
                InterviewRoles {
                    id: roles
                    visible: !panel.target.id
                    onPicked: application => round.text = application.round || "Round 1"
                }
                Field { id: round; placeholderText: "Interview round"; readOnly: !!panel.target.id }
                Copy {
                    text: panel.target.status==="Completed" ? "Link only. Past times, contacts and notes will stay as recorded."
                        : panel.target.id ? "Link this event and replace the local schedule with the selected time. Existing contacts and notes stay."
                        : panel.isPast ? "Confirm this interview took place. The event end time will be recorded as the actual end. No reminders will be added."
                        : "This will create a scheduled interview in Superday."
                }
                Heading { visible: panel.target.status!=="Completed"; text: "Add interviewers" }
                Copy { visible: panel.target.status!=="Completed"; text: (panel.choice.people||[]).length ? "Select only the people to save for follow-up. No messages will be sent." : "No other attendees available. You can add contacts later in Edit details." }
                Repeater {
                    id: contacts
                    model: panel.target.status==="Completed" ? [] : panel.choice.people || []
                    CheckBox {
                        required property var modelData
                        Layout.fillWidth: true
                        text: [modelData.name,modelData.email].filter(Boolean).join("    ·    ")
                        contentItem: Text {
                            text: parent.text; textFormat: Text.PlainText; wrapMode: Text.Wrap
                            leftPadding: parent.indicator.width + 12; verticalAlignment: Text.AlignVCenter
                            color: Theme.text; font.pixelSize: 13
                        }
                    }
                }
            }
        }
        RowLayout {
            visible: !!panel.choice.id
            Action { text: "Back to events"; onClicked: panel.service.browse() }
            Action {
                text: panel.target.id ? "Link event" : panel.isPast ? "Confirm past interview" : "Schedule locally"
                prominent: true
                enabled: panel.canBrowse && !!round.text.trim() && (!!panel.target.id || roles.valid)
                onClicked: panel.save()
            }
        }
        Copy { visible: !!text; text: panel.service.warning; color: Theme.warn }
        RowLayout {
            visible: !!panel.service.status || panel.service.busy
            Layout.fillWidth: true
            Copy { text: panel.service.status; color: Theme.accent }
            Action { visible: panel.service.busy; text: "Cancel"; onClicked: { panel.manage = true; panel.service.cancel() } }
        }
    }
}
