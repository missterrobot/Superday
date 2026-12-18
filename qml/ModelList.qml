import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: list
    required property bool whisper
    property bool embeddings: false
    readonly property string role: embeddings ? "embed" : "chat"
    signal requestDownload(var offer)
    Layout.fillWidth: true
    spacing: 0
    Repeater {
        model: list.whisper ? backend.whisperOffers : backend.ollamaOffers.filter(o => o.role === list.role)
        delegate: ColumnLayout {
            id: row
            required property var modelData
            required property int index
            readonly property var offer: modelData
            readonly property bool gpu: offer.guide === "gpu"
            readonly property bool busy: backend.activeModelDownloads.includes((list.whisper ? "whisper:" : "ollama:") + offer.name)
            Layout.fillWidth: true
            spacing: 0
            GlassEdge { visible: row.index > 0; Layout.fillWidth: true; implicitHeight: 1; color: Theme.line }
            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 10
                Layout.bottomMargin: 10
                spacing: 10
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 110
                    spacing: 3
                    Label {
                        text: row.offer.name
                        color: Theme.text
                        font.pixelSize: 14
                        font.weight: Font.DemiBold
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                    }
                    Label {
                        text: row.offer.parameters + "  ·  " + row.offer.size
                        color: Theme.muted
                        font.pixelSize: 12
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                    }
                }
                StateBadge {
                    text: !row.offer.guide ? "" : row.gpu ? "Discrete GPU" : "Recommended"
                    tone: row.gpu ? Theme.live : Theme.accent
                    symbol: row.gpu ? "chip" : "spark"
                }
                ActionButton {
                    symbol: "external"
                    hint: "Open " + row.offer.name + " model page"
                    quiet: true
                    textColor: Theme.muted
                    onClicked: Qt.openUrlExternally(row.offer.url)
                }
                Item {
                    implicitWidth: 145
                    implicitHeight: 36
                    StateBadge {
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        visible: !!row.offer.active
                        tone: Theme.good
                        symbol: "check"
                        text: list.embeddings && !backend.ollamaMatching ? "Installed" : "Selected"
                    }
                    ActionButton {
                        anchors.right: parent.right
                        visible: !row.offer.active
                        objectName: (list.whisper ? "whisperDownload-" : "ollamaDownload-") + row.offer.name
                        text: row.busy ? "Downloading" : row.offer.installed ? "Use model" : "Download"
                        symbol: row.offer.installed ? "check" : "download"
                        downloading: row.busy
                        enabled: !row.busy && (list.whisper || backend.ollamaReachable)
                        prominent: !row.offer.installed && row.offer.guide === "recommended" && !list.whisperSelected
                        onClicked: {
                            if (!row.offer.installed) list.requestDownload(row.offer)
                            else if (list.whisper) backend.useWhisperOffer(row.offer.name)
                            else backend.useOllamaOffer(row.offer.name, row.offer.role)
                        }
                    }
                }
            }
        }
    }
    readonly property bool whisperSelected: whisper ? !!backend.whisperModel : backend.ollamaOffers.some(o => o.active && o.role === "chat")
}
