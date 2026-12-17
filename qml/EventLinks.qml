import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Superday

ColumnLayout {
    id: links
    required property var entry
    required property bool showing
    property bool preview: false
    property bool allowLink: false
    signal linkRequested()
    readonly property var service: backend.calendar
    readonly property bool linked: preview || !!entry.linked || !!entry.hasCalendar
    readonly property bool unlocked: !!backend.tracker.view.unlocked
    readonly property bool connected: !!service.email && !service.reconnect
    readonly property var web: preview ? (entry.web || ({}))
        : service.eventSource.key === entry.id ? service.eventSource : ({})
    readonly property string calendar: String(web.calendar || "")
    readonly property string email: entry.emailLink || String(web.message || "")
    readonly property double target: showing && linked && !preview && unlocked && connected && !backend.sessionOpen
                                     ? (entry.id || 0) : 0
    property double requested: 0
    visible: (linked || !!email || (allowLink && unlocked)) && !backend.sessionOpen
    Layout.fillWidth: true
    spacing: 5

    function check() {
        if (requested && requested !== target) {
            const previous = requested
            requested = 0
            service.closeSource(previous)
        }
        if (target && !service.busy && (requested !== target || service.eventSource.key !== target)) {
            requested = target
            service.inspectEvent(target)
        }
    }
    onTargetChanged: Qt.callLater(check)
    Connections {
        target: links.service
        function onChanged() { if (links.target && !links.service.busy) Qt.callLater(links.check) }
    }
    component LinkButton: AppButton {
        font.pixelSize: 12
        implicitHeight: 30
        leftPadding: 10
        rightPadding: 10
    }
    Label {
        visible: !!text
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        font.pixelSize: 12
        color: links.web.error ? Theme.warn : Theme.muted
        textFormat: Text.PlainText
        text: !links.unlocked ? "Unlock interview storage to see event links."
            : !links.linked ? "" : !links.connected ? "Reconnect Google Calendar to open this event."
            : links.web.error || links.web.origin || (links.service.busy && !links.calendar ? "Checking Google Calendar…" : "")
    }
    Flow {
        Layout.fillWidth: true
        spacing: 6
        visible: links.unlocked
        LinkButton {
            visible: !!links.calendar
            text: "Open in Google Calendar ↗"
            onClicked: links.service.openCalendar(links.calendar)
        }
        LinkButton {
            visible: !!links.email
            text: "Open original email ↗"
            onClicked: links.service.openEmail(links.email)
        }
        LinkButton {
            visible: !links.email && !!links.web.title && links.connected
            text: "Search Gmail ↗"
            onClicked: links.service.searchGmail(links.web.title)
            ToolTip.visible: hovered
            ToolTip.text: "Look for the event title in Gmail subjects. Superday cannot read your inbox."
        }
        LinkButton {
            visible: links.allowLink && !links.email
            text: "+  Link email"
            quiet: true
            textColor: Theme.accent
            onClicked: links.linkRequested()
        }
        LinkButton {
            visible: !!links.target && !links.calendar && !links.service.busy
            text: "Retry Google Calendar"
            onClicked: links.service.inspectEvent(links.target)
        }
    }
}
