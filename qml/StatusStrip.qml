import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: strip
    signal diagnostics()
    signal accountRequested()
    property bool dismissed: false
    readonly property var downloadStatus: backend.modelDownload
    readonly property bool urgent: backend.statusLevel === "error" || backend.statusLevel === "warn"
    readonly property bool showMessage: !dismissed && !!backend.status && (urgent || notice.running || backend.canUndoDelete)
    readonly property color tone: !showMessage ? Theme.good : backend.statusLevel === "error" ? Theme.danger
        : backend.statusLevel === "warn" ? Theme.warn : backend.statusLevel === "ok" ? Theme.good : Theme.live
    Layout.fillWidth: true
    implicitHeight: 34
    clip: true
    color: Theme.surface
    Timer { id: notice; interval: 6500; running: true }
    Connections {
        target: backend
        function onStatusChanged() {
            strip.dismissed = false
            notice.restart()
        }
    }
    GlassEdge { anchors.top: parent.top; width: parent.width; height: 1; color: Theme.line; hoverArea: strip.parent }
    ProgressBar {
        id: downloadProgress
        objectName: "modelDownloadProgress"
        visible: Boolean(strip.downloadStatus.name)
        Accessible.name: "Model download progress"
        Accessible.description: downloadLabel.text
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: 3
        padding: 0
        indeterminate: visible && strip.downloadStatus.progress < 0
        value: visible ? Math.max(0, strip.downloadStatus.progress) : 0
        Behavior on value { NumberAnimation { duration: 150 } }
        background: Rectangle { color: Theme.panelAlt }
        contentItem: Item {
            clip: true
            Rectangle {
                id: downloadFill
                height: parent.height
                width: downloadProgress.indeterminate ? parent.width * 0.24
                       : parent.width * downloadProgress.visualPosition
                color: Theme.good
                NumberAnimation on x {
                    running: downloadProgress.visible && downloadProgress.indeterminate
                    from: -downloadFill.width
                    to: downloadProgress.width
                    duration: 1550
                    loops: Animation.Infinite
                    onStopped: downloadFill.x = 0
                }
            }
        }
    }
    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: Theme.pagePad
        anchors.rightMargin: 14
        spacing: 8
        Glyph {
            name: strip.showMessage && strip.urgent ? "alert" : strip.showMessage && backend.statusLevel === "info" ? "info" : "check"
            ink: strip.tone
            implicitWidth: 15
        }
        Label {
            id: message
            objectName: "statusMessage"
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            text: strip.showMessage ? backend.status : "Ready"
            textFormat: Text.PlainText
            color: strip.showMessage && strip.urgent ? strip.tone : Theme.muted
            elide: Text.ElideRight
            maximumLineCount: 1
            font.pixelSize: 12
            ToolTip.visible: statusHover.hovered && (truncated || !strip.showMessage) && !!backend.status
            ToolTip.text: backend.status
            HoverHandler { id: statusHover }
            TapHandler { onTapped: details.open() }
        }
        ActionButton {
            visible: strip.showMessage && strip.urgent
            symbol: "close"
            hint: "Dismiss message"
            quiet: true
            implicitHeight: 28
            onClicked: strip.dismissed = true
        }
        Label {
            id: downloadLabel
            objectName: "modelDownloadLabel"
            visible: downloadProgress.visible
            text: {
                const download = strip.downloadStatus
                if (!download.name)
                    return ""
                if (download.progress === 1)
                    return download.name + " · 100%"
                if (download.progress < 0)
                    return download.name + (download.stage ? " · " + download.stage : " · Downloading…")
                return download.name + " · " + Math.floor(download.progress * 100) + "%" + (download.perLayer ? " of layer" : "")
            }
            textFormat: Text.PlainText
            color: Theme.good
            font.pixelSize: Theme.fontSmall
            elide: Text.ElideRight
            Layout.maximumWidth: parent.width * 0.33
            ToolTip.visible: downloadHover.hovered && truncated
            ToolTip.text: text
            HoverHandler { id: downloadHover }
        }
        AppButton {
            visible: backend.canUndoDelete
            text: "Undo"
            implicitHeight: 28
            quiet: true
            onClicked: backend.undoDeleteTalkTrack()
        }
        ActionButton {
            visible: backend.sessionOpen && backend.page !== "live"
            text: backend.paused ? "Paused" : "Live"
            symbol: backend.paused ? "pause" : "wave"
            textColor: backend.paused ? Theme.warn : Theme.good
            font.pixelSize: 12
            implicitHeight: 28
            quiet: true
            onClicked: backend.page = "live"
        }
        ActionButton {
            visible: (backend.account.syncEnabled || backend.account.syncProblem) && !backend.sessionOpen
            hint: backend.account.syncStatus || "Automatic sync"
            text: backend.account.syncProblem ? "Sync paused" : ""
            symbol: "cloud"
            textColor: backend.account.syncProblem ? Theme.warn : Theme.good
            quiet: true
            implicitHeight: 28
            onClicked: strip.accountRequested()
        }
        ActionButton {
            hint: "Status details"
            objectName: "statusDetails"
            symbol: "pulse"
            textColor: Theme.muted
            quiet: true
            implicitHeight: 28
            onClicked: details.open()
        }
    }
    Popup {
        id: details
        width: Math.min(435, strip.width - 32)
        x: strip.width - width - 14
        y: -height - 6
        padding: 16
        background: GlassEdge { radius: 10; color: Theme.panel; border.color: Theme.line }
        contentItem: ColumnLayout {
            spacing: 12
            RowLayout {
                PanelTitle { text: "Last update"; symbol: "pulse" }
                ActionButton { text: "Diagnostics"; symbol: "right"; onClicked: { details.close(); strip.diagnostics() } }
            }
            Label {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                text: backend.status || "Ready"
                wrapMode: Text.Wrap
                color: Theme.text
                font.pixelSize: 14
            }
        }
    }
}
