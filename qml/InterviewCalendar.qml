import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import Superday

ColumnLayout {
    id: month
    required property real viewportHeight
    required property double now
    required property var pending
    required property var entries
    signal openRound(var entry, string action)
    signal scheduleAt(double at, bool past)
    signal showFollowUps()
    signal openTask(var task)
    signal google(bool settings)
    signal showDay()
    readonly property bool compact: width < 950
    readonly property date today: new Date(todayKey + "T12:00:00")
    readonly property string todayKey: key(new Date(now * 1000))
    property date first: startOfMonth(today)
    property string selectedDay: ""
    readonly property var anchor: new Date(first.getFullYear(), first.getMonth(), 1-first.getDay(), 12)
    readonly property int weeks: Math.max(5, Math.ceil((first.getDay() + new Date(first.getFullYear(),first.getMonth()+1,0).getDate()) / 7))
    readonly property int gridHeight: Math.max(weeks*54+33, Math.min(785,viewportHeight - 107))
    readonly property real agendaY: layout.y + agenda.y
    readonly property var days: {
        let map = {}
        for (const entry of entries) {
            const day = key(new Date(entry.at*1000))
            if (!map[day]) map[day] = []
            map[day].push(entry)
        }
        return map
    }
    readonly property bool thisMonth: todayKey.slice(0,7) === key(first).slice(0,7)
    readonly property var shown: thisMonth ? entries : activeMonth
    // Keep agenda buttons and keyboard focus stable between interviews as the clock ticks.
    readonly property var planned: shown.filter(e => !e.archived && e.status === "Scheduled")
    readonly property int elapsed: {
        const next = planned.findIndex(e => e.at >= now)
        return next < 0 ? planned.length : next
    }
    readonly property var upNext: planned.slice(elapsed)
    readonly property var recent: shown.filter(e => e.status === "Completed" || e.status === "Interrupted").reverse()
    readonly property var outstanding: planned.slice(0,elapsed).reverse()
    readonly property var chosen: days[selectedDay] || []
    readonly property bool dayMode: chosen.length > 0
    property bool tasksRequested: false
    readonly property bool tasksMode: tasksRequested && pending.length>0
    readonly property string taskLabel: pending.some(t => t.kind==="Reminder") ? "Reminders" : "Follow-ups"
    readonly property var activeMonth: entries.filter(e => inMonth(new Date(e.at*1000)))
    readonly property bool connected: !!backend.calendar.email && !backend.calendar.reconnect
    readonly property bool needsAccess: !connected && !!backend.account.email
        && (backend.calendar.usingSuperday || !backend.calendar.accounts.length)
    spacing: 14
    function key(d) { return Qt.formatDate(d, "yyyy-MM-dd") }
    function startOfMonth(d) { return new Date(d.getFullYear(),d.getMonth(),1,12) }
    function inMonth(d) { return d.getMonth() === first.getMonth() && d.getFullYear() === first.getFullYear() }
    function browse(n) {
        first = new Date(first.getFullYear(),first.getMonth()+n,1,12)
        allDates()
    }
    function reset() {
        first = Qt.binding(() => startOfMonth(today))
        allDates()
    }
    function allDates() {
        tasksRequested = false
        selectedDay = ""
        agendaScroll.contentY = 0
    }
    function showTasks() {
        allDates()
        tasksRequested = true
        if (compact) showDay()
    }
    function reveal(at) {
        allDates()
        const date = new Date(at*1000)
        if (!inMonth(date)) first = startOfMonth(date)
        selectedDay = key(date)
    }
    function add(date) {
        const past = key(date) < todayKey
        let when = new Date(date.getFullYear(), date.getMonth(), date.getDate(), 10)
        if (!past && when.getTime() < now*1000) {
            const t = new Date(now*1000)
            when.setHours(Math.min(23,t.getHours()+1),t.getHours()===23 ? 59 : 0)
        }
        scheduleAt(when.getTime()/1000,past)
    }
    function pick(date, items) {
        if (backend.sessionOpen) return
        if (items.length === 1) { openRound(items[0],"details"); return }
        if (!items.length) { add(date); return }
        tasksRequested = false
        selectedDay = key(date)
        agendaScroll.contentY = 0
        if (compact) showDay()
    }
    function company(e) { return e.kind ? e.title : e.company || e.title || "Interview" }
    function clockTime(e) { return Qt.formatTime(new Date(e.at*1000), "h:mm ap") }
    function tone(e) {
        if (e.status === "Completed") return Theme.good
        if (e.kind === "Reminder") return "#c7afff"
        if (e.kind === "Networking") return "#7dcde5"
        if (e.kind === "Personal") return "#f3a6bc"
        if (e.status === "Scheduled") return Theme.accent
        return e.status === "Interrupted" ? Theme.danger : Theme.muted
    }
    function title(e) {
        return company(e) + "  ·  " + (e.kind || e.round) + "  ·  " + clockTime(e) + "  ·  " + e.status
    }

    component Copy: Label {
        font.pixelSize: 12
        color: Theme.muted
        textFormat: Text.PlainText
        Layout.fillWidth: true
        Layout.minimumWidth: 0
        elide: Text.ElideRight
    }
    component ButtonSmall: AppButton {
        implicitHeight: 32
        leftPadding: 11
        rightPadding: 11
        font.pixelSize: 12
    }
    component Pager: ButtonSmall {
        implicitWidth: 32
        font.pixelSize: 21
        font.weight: Font.Medium
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: 7
        Label {
            text: Qt.formatDate(month.first,"MMMM yyyy")
            font.pixelSize: month.compact ? 21 : 25
            font.weight: Font.DemiBold
            color: Theme.text
            Layout.rightMargin: 9
        }
        Pager { text: "‹"; Accessible.name: "Previous month"; onClicked: month.browse(-1) }
        Pager { objectName: "nextCalendarMonth"; text: "›"; Accessible.name: "Next month"; onClicked: month.browse(1) }
        ButtonSmall { text: "Today"; onClicked: month.reset() }
        Item { Layout.fillWidth: true }
        ButtonSmall {
            objectName: "calendarImport"
            text: month.connected ? "Import from Google"
                : month.needsAccess ? backend.account.waitingForGoogle ? "Retry approval"
                    : backend.calendar.reconnect ? "Reconnect Calendar"
                    : backend.account.calendarEnabled ? "Use my calendar" : "Allow Calendar"
                : backend.account.email || backend.calendar.accounts.length ? "Calendar settings" : "Connect Google"
            enabled: !backend.sessionOpen && !backend.calendar.busy
                && (!month.needsAccess || !backend.account.busy || backend.account.waitingForGoogle)
            onClicked: {
                if (!month.needsAccess) month.google(!month.connected)
                else if (backend.account.waitingForGoogle) backend.account.retrySignIn()
                else backend.calendar.signIn()
            }
        }
        ButtonSmall {
            text: "+ Event"
            prominent: true
            enabled: !backend.sessionOpen
            onClicked: month.scheduleAt(0,false)
        }
    }
    Copy {
        visible: month.needsAccess && !!backend.account.status
        text: backend.account.status
        color: backend.account.problem ? Theme.warn : Theme.muted
    }
    GridLayout {
        id: layout
        Layout.fillWidth: true
        columns: month.compact ? 1 : 2
        columnSpacing: 24
        rowSpacing: 18
        ColumnLayout {
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            spacing: 10
            GlassEdge {
                id: grid
                hoverArea: month
                Layout.fillWidth: true
                Layout.preferredHeight: month.gridHeight
                radius: 11
                color: Theme.panel
                border.color: Theme.line
                readonly property int weekHeight: 33
                readonly property real column: (width-2)/7
                readonly property real line: (height-weekHeight-1)/month.weeks
                Repeater {
                    model: ["Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"]
                    Text {
                        required property int index
                        required property string modelData
                        x: 1+index*grid.column+11
                        height: grid.weekHeight
                        verticalAlignment: Text.AlignVCenter
                        text: modelData.toUpperCase()
                        color: Theme.muted
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                        font.letterSpacing: 0.8
                    }
                }
                Repeater {
                    id: cells
                    model: month.weeks * 7
                    Rectangle {
                        id: day
                        required property int index
                        readonly property date date: new Date(month.anchor.getFullYear(),month.anchor.getMonth(),month.anchor.getDate()+index,12)
                        readonly property string dateKey: month.key(date)
                        readonly property bool today: dateKey === month.todayKey
                        readonly property bool outside: !month.inMonth(date)
                        readonly property bool tight: height < 74
                        readonly property int inset: tight ? 23 : 29
                        readonly property var items: month.days[dateKey] || []
                        readonly property bool highlighted: month.selectedDay === dateKey && !!items.length
                        readonly property int capacity: items.length < 2 ? 1 : Math.max(1,Math.floor((height-30)/22))
                        readonly property int count: items.length > capacity ? Math.max(1,capacity-1) : items.length
                        readonly property int overflow: items.length - count
                        property int firstVisible: 0
                        readonly property string moreLabel: !firstVisible ? "+" + overflow + " more"
                            : (count === 1 ? firstVisible + 1 : (firstVisible + 1) + "–" + (firstVisible + count)) + " of " + items.length
                        onDateKeyChanged: firstVisible = 0
                        onOverflowChanged: firstVisible = Math.min(firstVisible, overflow)
                        objectName: "interviewDay-" + dateKey
                        z: activeFocus || highlighted ? 1 : 0
                        x: 1 + Math.round(index%7*grid.column)
                        y: grid.weekHeight + Math.round(Math.floor(index/7)*grid.line)
                        width: Math.round((index%7+1)*grid.column)-Math.round(index%7*grid.column)
                        height: Math.round((Math.floor(index/7)+1)*grid.line)-Math.round(Math.floor(index/7)*grid.line)
                        color: highlighted || today ? "#29231f" : hit.containsMouse || activeFocus ? Theme.panelAlt
                               : outside ? "#181719" : index%7===0 || index%7===6 ? "#1c1b1c" : "#201f20"
                        bottomLeftRadius: index === cells.count-7 ? 10 : 0
                        bottomRightRadius: index === cells.count-1 ? 10 : 0
                        Accessible.role: Accessible.Button
                        Accessible.name: Qt.formatDate(date,"dddd, MMMM d, yyyy") + (items.length ? ", "+items.map(e=>month.title(e)).join(", ") : ", Add event")
                        activeFocusOnTab: today || !!items.length || index===month.first.getDay()
                        function activate() { month.pick(date, items) }
                        Accessible.onPressAction: activate()
                        Keys.onReturnPressed: activate()
                        Keys.onSpacePressed: activate()
                        // Keep a wheel gesture inside a crowded date, even at either end.
                        WheelHandler {
                            enabled: day.overflow > 0
                            target: null
                            acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                            property real remainder: 0
                            onActiveChanged: if (!active) remainder = 0
                            onWheel: event => {
                                const step = event.pixelDelta.y ? event.pixelDelta.y / 22 : event.angleDelta.y / 120
                                if (!step) return
                                event.accepted = true
                                remainder -= step
                                const rows = Math.trunc(remainder)
                                remainder -= rows
                                day.firstVisible = Math.max(0, Math.min(day.overflow, day.firstVisible + rows))
                            }
                        }
                        Keys.onPressed: event => {
                            const delta = event.key === Qt.Key_Left ? -1 : event.key === Qt.Key_Right ? 1
                                : event.key === Qt.Key_Up ? -7 : event.key === Qt.Key_Down ? 7 : 0
                            if (!delta) return
                            const cell = cells.itemAt(index+delta)
                            if (cell) { cell.forceActiveFocus(); event.accepted=true }
                        }
                        MouseArea {
                            id: hit
                            enabled: !backend.sessionOpen
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: day.activate()
                        }
                        Rectangle {
                            anchors.fill: parent
                            color: "transparent"
                            border.width: parent.activeFocus || day.highlighted ? 1 : 0
                            border.color: Theme.accent
                            radius: 5
                        }
                        Rectangle {
                            x: 5; y: day.tight ? 2 : 4; width: day.tight ? 19 : 23; height: width; radius: 12
                            color: day.today ? Theme.accent : "transparent"
                            Text {
                                anchors.centerIn: parent
                                text: day.date.getDate()
                                font.pixelSize: 12
                                font.weight: day.today ? Font.Bold : Font.Medium
                                color: day.today ? Theme.ink : day.outside ? "#877e78" : Theme.text
                            }
                        }
                        Text {
                            anchors.right: parent.right; anchors.rightMargin: 7; y: day.tight ? 5 : 8
                            visible: !addSlot.visible && (day.items.length===1 ? day.height < day.inset+49
                                                                             : day.tight && day.overflow > 0)
                            text: day.items.length > 1 ? day.moreLabel
                                : day.items.length ? month.clockTime(day.items[0]) : ""
                            font.pixelSize: 10; color: Theme.muted
                        }
                        HoverHandler { id: dayHover }
                        ButtonSmall {
                            id: addSlot
                            anchors.right: parent.right; anchors.rightMargin: 3; y: day.tight ? 1 : 3
                            width: 24; height: day.tight ? 20 : 23; leftPadding: 0; rightPadding: 0
                            text: "+"; Accessible.name: "Add event on " + Qt.formatDate(day.date,"MMMM d")
                            visible: !backend.sessionOpen && dayHover.hovered && (!day.tight || day.items.length<2)
                            textColor: Theme.accent; font.pixelSize: 16; quiet: true
                            onClicked: month.add(day.date)
                        }
                        Column {
                            x: 5; y: day.inset; width: day.width-10
                            spacing: 2
                            Repeater {
                                model: day.items.slice(day.firstVisible, day.firstVisible + day.count)
                                Rectangle {
                                    id: chip
                                    required property var modelData
                                    readonly property var e: modelData
                                    readonly property color accent: month.tone(e)
                                    readonly property bool roomy: day.items.length === 1
                                    readonly property bool inactive: e.status==="Canceled" || e.status==="No-show"
                                    width: parent.width
                                    height: roomy ? Math.min(52,day.height-day.inset-4) : 20
                                    radius: 5
                                    color: Qt.rgba(accent.r,accent.g,accent.b,chipHit.containsMouse ? 0.24 : 0.12)
                                    objectName: "calendarInterview-" + e.id
                                    Rectangle { width: 3; height: parent.height; radius: 2; color: chip.accent }
                                    Column {
                                        x: 8; width: parent.width-12
                                        anchors.verticalCenter: parent.verticalCenter
                                        spacing: 1
                                        Text {
                                            width: parent.width; textFormat: Text.PlainText
                                            color: chip.accent; font.pixelSize: 11; font.weight: Font.DemiBold
                                            elide: Text.ElideRight; font.strikeout: chip.inactive
                                            text: chip.roomy ? (chip.e.kind || chip.e.round) : month.clockTime(chip.e).replace(" ","")+"  "+month.company(chip.e)
                                        }
                                        Text {
                                            visible: chip.roomy
                                            width: parent.width; textFormat: Text.PlainText
                                            color: Theme.text; font.pixelSize: 11
                                            elide: Text.ElideRight; font.strikeout: chip.inactive
                                            text: month.company(chip.e)
                                        }
                                        Text {
                                            visible: chip.roomy && chip.height>=45
                                            text: chip.inactive ? chip.e.status : month.clockTime(chip.e)
                                            font.pixelSize: 10; color: chip.accent
                                        }
                                    }
                                    MouseArea {
                                        id: chipHit
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        enabled: !backend.sessionOpen
                                        onClicked: month.openRound(chip.e,"details")
                                    }
                                    ToolTip.visible: chipHit.containsMouse
                                    ToolTip.delay: 400
                                    ToolTip.text: month.title(e)
                                }
                            }
                            Text {
                                visible: !day.tight && day.overflow > 0
                                x: 4; font.pixelSize: 11; color: Theme.accent
                                text: day.moreLabel
                            }
                        }
                    }
                }
                // Draw each rule once, using the same rounded boundaries as the day cells.
                Repeater {
                    model: month.weeks
                    GlassEdge {
                        required property int index
                        glowSource: grid.glowSource
                        x: 1
                        y: grid.weekHeight + Math.round(index * grid.line)
                        width: grid.width - 2
                        height: 1
                        color: "#373435"
                    }
                }
                Repeater {
                    model: 6
                    GlassEdge {
                        required property int index
                        glowSource: grid.glowSource
                        x: 1 + Math.round((index + 1) * grid.column)
                        y: grid.weekHeight
                        width: 1
                        height: grid.height - grid.weekHeight - 1
                        color: "#373435"
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Repeater {
                    model: ["Scheduled","Completed"]
                    Row {
                        required property int index
                        required property string modelData
                        spacing: 6
                        Layout.rightMargin: 8
                        Rectangle { width: 8; height: 8; radius: 4; y: 4; color: parent.index ? Theme.good : Theme.accent }
                        Text {
                            font.pixelSize: 12; color: Theme.muted
                            text: parent.modelData + "  " + month.activeMonth.filter(e=>e.status===parent.modelData).length
                        }
                    }
                }
                Copy { text: backend.profileName + "   ·   Local time"; horizontalAlignment: Text.AlignRight }
                ButtonSmall {
                    text: month.connected ? "Google Calendar  ›" : "Calendar settings  ›"
                    implicitHeight: 25; quiet: true
                    textColor: month.connected ? Theme.good : Theme.muted
                    enabled: !backend.sessionOpen
                    onClicked: month.google(true)
                }
            }
        }
        ColumnLayout {
            id: agenda
            Layout.preferredWidth: month.compact ? month.width : Math.min(330,month.width*0.275)
            Layout.maximumWidth: Layout.preferredWidth
            Layout.minimumWidth: Layout.preferredWidth
            Layout.alignment: Qt.AlignTop
            spacing: 12
            RowLayout {
                Layout.fillWidth: true
                Copy {
                    font.pixelSize: 17; font.weight: Font.DemiBold; color: Theme.text
                    text: month.tasksMode ? month.taskLabel : month.dayMode ? Qt.formatDate(new Date(month.chosen[0].at*1000),"ddd, MMM d")
                        : month.thisMonth ? "Agenda" : Qt.formatDate(month.first,"MMMM") + " agenda"
                }
                ButtonSmall {
                    visible: month.dayMode || month.tasksMode
                    text: month.tasksMode ? "Back to agenda" : "All dates"; implicitHeight: 27; quiet: true; textColor: Theme.accent
                    onClicked: month.allDates()
                }
                ButtonSmall {
                    visible: !month.dayMode && !month.tasksMode
                    text: month.taskLabel + "  " + month.pending.length
                    textColor: month.pending.length ? Theme.accent : Theme.muted
                    implicitHeight: 27; quiet: true
                    enabled: !backend.sessionOpen
                    onClicked: month.showFollowUps()
                }
            }
            GlassEdge { glowSource: grid.glowSource; color: Theme.line; Layout.fillWidth: true; implicitHeight: 1 }
            Flickable {
                id: agendaScroll
                Layout.fillWidth: true
                Layout.preferredHeight: month.compact ? Math.min(460,contentHeight) : month.gridHeight-19
                contentWidth: width
                contentHeight: list.implicitHeight + 6
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {}
                ColumnLayout {
                    id: list
                    width: parent.width - (parent.contentHeight > parent.height ? 12 : 0)
                    spacing: 15
                    ButtonSmall {
                        visible: month.dayMode
                        enabled: !backend.sessionOpen
                        text: "+ Add another event"
                        onClicked: month.add(new Date(month.chosen[0].at*1000))
                    }
                    ButtonSmall {
                        visible: !month.tasksMode && !month.dayMode && !!month.pending.length && !!month.pending[0].due && month.pending[0].due<=month.now
                        Layout.fillWidth: true
                        enabled: !backend.sessionOpen
                        selected: true
                        text: "Reminder due  ·  Review  ›"
                        onClicked: month.showFollowUps()
                    }
                    Repeater {
                        model: month.tasksMode ? month.pending : []
                        ColumnLayout {
                            id: taskCard
                            required property var modelData
                            readonly property var t: modelData
                            Layout.fillWidth: true
                            spacing: 8
                            Copy { text: [month.company(taskCard.t),taskCard.t.kind || taskCard.t.round].join("  ·  "); font.weight: Font.DemiBold; font.pixelSize: 14; color: Theme.text }
                            Copy { text: taskCard.t.kind ? "Personal reminder" : taskCard.t.key ? taskCard.t.text : "Thank " + (taskCard.t.name || "your interviewer"); wrapMode: Text.Wrap }
                            Copy {
                                text: taskCard.t.due ? Qt.formatDateTime(new Date(taskCard.t.due*1000),"ddd, MMM d  ·  h:mm ap") : "No reminder"
                                color: taskCard.t.due && taskCard.t.due <= month.now ? Theme.accent : Theme.muted
                            }
                            Flow {
                                Layout.fillWidth: true
                                spacing: 6
                                enabled: !backend.sessionOpen
                                ButtonSmall {
                                    text: taskCard.t.kind ? "Review reminder" : taskCard.t.key ? "Open debrief" : taskCard.t.state==="Check Gmail" ? "Check send status" : "Review thank-you"
                                    onClicked: month.openTask(taskCard.t)
                                }
                                ButtonSmall {
                                    objectName: "dismissAgenda-" + (taskCard.t.key || taskCard.t.id)
                                    visible: taskCard.t.state === "Pending"
                                    text: taskCard.t.kind ? "Mark done" : "Dismiss"
                                    onClicked: backend.tracker.dismissReminder(taskCard.t)
                                }
                            }
                            GlassEdge { Layout.fillWidth: true; implicitHeight: 1; color: Theme.line }
                        }
                    }
                    Repeater {
                        model: month.tasksMode ? [] : month.dayMode ? [{label:"",events:month.chosen}]
                            : [{label:"Up next",events:month.upNext.slice(0,1)},
                               {label:"Recent",events:month.recent.slice(0,1)},
                               {label:"Needs update",events:month.outstanding.slice(0,2)},
                               {label:"Later",events:month.upNext.slice(1)}]
                        ColumnLayout {
                            id: group
                            required property var modelData
                            visible: !!modelData.events.length
                            spacing: 10
                            Layout.fillWidth: true
                            Copy {
                                visible: !!text
                                text: group.modelData.label.toUpperCase()
                                font.letterSpacing: 1.1; font.pixelSize: 11; font.weight: Font.DemiBold
                            }
                            Repeater {
                                model: group.modelData.events
                                GlassEdge {
                                    id: card
                                    required property var modelData
                                    readonly property var e: modelData
                                    readonly property bool planned: e.status==="Scheduled" && !e.archived
                                    readonly property bool done: e.status==="Completed"
                                    readonly property date when: new Date(e.at*1000)
                                    readonly property bool standalone: !!e.kind
                                    objectName: "agendaInterview-" + e.id
                                    Layout.fillWidth: true
                                    implicitHeight: summary.implicitHeight+28
                                    color: openArea.containsMouse ? Theme.panelAlt : Theme.panel
                                    radius: 10
                                    enabled: !backend.sessionOpen
                                    Accessible.role: Accessible.Button
                                    Accessible.name: month.title(e)
                                    Accessible.onPressAction: month.openRound(e,"details")
                                    activeFocusOnTab: true
                                    border.color: activeFocus ? Theme.accent : "transparent"
                                    Keys.onReturnPressed: month.openRound(e,"details")
                                    Keys.onSpacePressed: month.openRound(e,"details")
                                    MouseArea {
                                        id: openArea
                                        anchors.fill: parent; hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: month.openRound(card.e,"details")
                                    }
                                    ColumnLayout {
                                        id: summary
                                        x: 14; y: 14; width: card.width-28; spacing: 6
                                        RowLayout {
                                            Layout.fillWidth: true
                                            Rectangle { width: 8; height: 8; radius: 4; color: month.tone(card.e) }
                                            Copy {
                                                color: month.tone(card.e)
                                                font.weight: Font.DemiBold
                                                text: (month.key(card.when)===month.todayKey ? "Today" :
                                                       Qt.formatDate(card.when, card.when.getFullYear()===month.today.getFullYear() ? "ddd, MMM d" : "MMM d, yyyy"))
                                                    + "  ·  " + month.clockTime(card.e)
                                            }
                                            Label { text: "›"; font.pixelSize: 18; color: Theme.muted }
                                        }
                                        Copy {
                                            text: month.company(card.e)
                                            font.pixelSize: 16; font.weight: Font.DemiBold; color: Theme.text
                                            maximumLineCount: 2; wrapMode: Text.Wrap
                                        }
                                        Copy { text: [card.e.kind || card.e.round, card.standalone ? card.e.company : card.e.company ? card.e.title : ""].filter(Boolean).join("  ·  "); color: Theme.text }
                                        RowLayout {
                                            Layout.fillWidth: true
                                            Copy { text: [card.e.status, card.e.pendingPost ? "Google unconfirmed" : "",card.e.archived ? "Archived" : ""].filter(Boolean).join("  ·  "); font.pixelSize: 11 }
                                            ButtonSmall {
                                                visible: !!card.e.linked
                                                text: "Google Calendar ↗"
                                                quiet: true
                                                textColor: Theme.accent
                                                implicitHeight: 25
                                                enabled: !backend.calendar.busy
                                                onClicked: {
                                                    if (!backend.tracker.view.unlocked || !month.connected)
                                                        month.openRound(card.e,"details")
                                                    else backend.calendar.inspectEvent(card.e.id,true)
                                                }
                                            }
                                        }
                                        Flow {
                                            Layout.fillWidth: true
                                            Layout.topMargin: 6
                                            spacing: 6
                                            ButtonSmall {
                                                text: card.standalone ? "Edit" : card.planned ? "Prepare" : card.done ? "Review call" : "Details"
                                                selected: card.planned
                                                implicitHeight: 29
                                                enabled: card.standalone || !card.done || !backend.history.finishing
                                                onClicked: month.openRound(card.e,card.standalone ? "details" : card.planned ? "prepare" : "details")
                                            }
                                            ButtonSmall {
                                                visible: card.planned || card.done
                                                text: card.standalone ? (card.done ? "Reopen" : "Mark done") : card.planned ? "Set up live" : "Edit notes"
                                                implicitHeight: 29
                                                onClicked: month.openRound(card.e,card.standalone ? (card.done ? "reopen" : "done") : card.planned ? "live" : "notes")
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                    Copy {
                        visible: !month.tasksMode && !month.dayMode && !month.upNext.length && !month.recent.length && !month.outstanding.length
                        wrapMode: Text.Wrap
                        text: month.thisMonth ? "Choose a date to add an interview, networking call, reminder or personal event."
                              : "No upcoming or completed interviews this month."
                    }
                }
            }
        }
    }
}
