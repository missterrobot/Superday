import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

PageFrame {
    id: page
    title: "Diagnostics"
    property bool expanded: false
    GridLayout {
        columns: page.width > 820 ? 2 : 1
        uniformCellWidths: true
        Layout.fillWidth: true
        rowSpacing: 12
        columnSpacing: 12
        GlassCard {
            Layout.fillWidth: true
            Layout.fillHeight: true
            PanelTitle { text: "Session"; symbol: "pulse" }
            DiagRow { label: "State"; value: backend.sessionState; valueColor: backend.sessionState === "error" ? Theme.danger : backend.sessionOpen ? Theme.good : Theme.muted }
            DiagRow { label: "Platform"; value: backend.platform }
            DiagRow { label: "Estimated spend"; value: "$" + backend.estimatedSpend.toFixed(4) }
        }
        GlassCard {
            Layout.fillWidth: true
            Layout.fillHeight: true
            PanelTitle { text: "Audio"; symbol: "wave" }
            DiagRow { label: "Devices"; value: String(backend.audioDevices.length) }
            DiagRow { label: "Frames"; value: String(backend.audioFrameCount) }
            DiagRow { label: "Input"; value: backend.speechDetected ? "Speech" : "Quiet"; valueColor: backend.speechDetected ? Theme.good : Theme.muted }
        }
    }
    GlassCard {
        Layout.fillWidth: true
        PanelTitle { text: "Providers"; symbol: "server" }
        DiagRow { label: "ChatGPT"; value: backend.chatgptStatus; valueColor: backend.chatgptReady ? Theme.good : Theme.muted }
        DiagRow {
            label: "Ollama"
            value: backend.ollamaStatus
            valueColor: !backend.ollamaReachable ? Theme.muted : backend.ollamaModels.some(m => !m.embeddingOnly) ? Theme.good : Theme.warn
        }
        DiagRow { label: "Whisper"; value: backend.whisperStatus; valueColor: backend.whisperLoaded ? Theme.good : Theme.muted }
        DiagRow { label: "Acceleration"; value: backend.accelerationStatus; valueColor: Theme.live }
    }
    ActionButton {
        symbol: page.expanded ? "up" : "down"
        text: "Session & match details"
        onClicked: page.expanded = !page.expanded
    }
    GlassCard {
        Layout.fillWidth: true
        visible: page.expanded
        DiagRow { label: "Transcript"; value: backend.transcript }
        DiagRow { label: "Reason"; value: backend.matchReason }
        DiagRow { label: "Score"; value: backend.matchConfidence.toFixed(2) }
        DiagRow { label: "Trace"; value: backend.retrievalTrace }
        DiagRow { label: "Retrieval"; value: backend.retrievalMode }
        DiagRow { label: "Layer shell"; visible: Qt.platform.os === "linux"; value: backend.layerShellAvailable ? "Likely available" : "Not attached" }
        DiagRow { label: "Workspace"; value: "Profile " + backend.profileId + " · Resume " + backend.resumeId + " · Job " + backend.jobId + " · Preparation " + backend.preparationId }
        DiagRow { label: "Example recording"; value: backend.exampleRecording || "No recording" }
    }
}
