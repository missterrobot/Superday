import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

PageFrame {
    id: page
    title: "Model selection"
    signal openSettings(int index)
    property string preset
    property var providers: []
    readonly property bool missingChat: (providers[0] === "ollama" || providers[1] === "ollama")
        && !backend.ollamaModels.some(m => !m.embeddingOnly)
    readonly property bool missingEmbeddings: providers[3] === "ollama"
        && !backend.ollamaModels.some(m => m.embeddingOnly || m.capabilities.includes("embedding"))
    readonly property var labels: ({
        chatgpt: "ChatGPT", openai: "OpenAI API", ollama: "Ollama", whisper: "Whisper · local",
        none: "None", off: "Off", lexical: "Word matching · local"
    })
    readonly property var tasks: [
        { name: "Preparation", icon: "notes", key: "ai.preparation", options: ["chatgpt", "ollama", "openai", "none"], fallback: "openai" },
        { name: "Live answers", icon: "chat", key: "ai.refinement", options: ["off", "chatgpt", "ollama", "openai"], fallback: "off" },
        { name: "Transcription", icon: "wave", key: "ai.transcription", options: ["whisper", "openai"], fallback: "whisper" },
        { name: "Question matching", icon: "books", key: "ai.embeddings", options: ["lexical", "ollama", "openai"], fallback: "lexical" }
    ]
    function sync() {
        preset = backend.preference("ai.preset", "custom")
        providers = tasks.map(task => backend.preference(task.key, task.fallback))
    }
    Component.onCompleted: sync()
    Connections {
        target: backend
        function onSettingsChanged() { page.sync() }
    }
    // A card's proximity margin can cover controls on the preceding row.
    // Track the page once and let each outline sample that same pointer.
    HoverHandler {
        id: cardPointer
        parent: page
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        blocking: false
    }
    GlassCard {
        glowSource: cardPointer
        Layout.fillWidth: true
        PanelTitle { text: "Preset"; symbol: "sliders" }
        Flow {
            Layout.fillWidth: true
            spacing: 6
            Repeater {
                model: [
                    ["hybrid", "Hybrid", "route"], ["local", "Local", "chip"],
                    ["prepared", "Prepared only", "books"], ["openai", "OpenAI API", "cloud"], ["custom", "Custom", "sliders"]
                ]
                ActionButton {
                    required property var modelData
                    objectName: "preset-" + modelData[0]
                    selected: page.preset === modelData[0]
                    symbol: modelData[2]
                    text: modelData[1]
                    onClicked: backend.applyAiPreset(modelData[0])
                }
            }
        }
    }
    GridLayout {
        Layout.fillWidth: true
        columns: 2
        columnSpacing: 12
        rowSpacing: 12
        uniformCellWidths: true
        Repeater {
            model: page.tasks
            delegate: GlassCard {
                id: task
                glowSource: cardPointer
                required property var modelData
                required property int index
                readonly property string provider: page.providers[index] || modelData.fallback
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                PanelTitle { text: task.modelData.name; symbol: task.modelData.icon; tone: Theme.live }
                SettingsPicker {
                    objectName: "route-" + task.index
                    Accessible.name: task.modelData.name
                    model: task.modelData.options.map(p => page.labels[p])
                    optionIcons: task.modelData.options.map(p => ({
                        chatgpt: "chatgpt", ollama: "ollama", openai: "key", lexical: "books",
                        whisper: "wave", off: "close", none: "close"
                    })[p])
                    currentIndex: task.modelData.options.indexOf(task.provider)
                    onActivated: index => {
                        backend.setPreference(task.modelData.key, task.modelData.options[index])
                        backend.applyAiPreset("custom")
                    }
                }
                Label {
                    visible: task.modelData.key === "ai.transcription" && backend.localTranscriptionFallback
                    text: backend.whisperModel ? "No API key · Using local Whisper" : "Add an API key or choose a Whisper model"
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    color: Theme.warn
                    font.pixelSize: Theme.fontSmall
                }
            }
        }
    }
    GlassCard {
        glowSource: cardPointer
        Layout.fillWidth: true
        PanelTitle { text: "Selected services"; symbol: "pulse" }
        Flow {
            Layout.fillWidth: true
            spacing: 8
            Repeater {
                model: [
                    { key: "chatgpt", index: 1, ok: backend.chatgptReady, status: backend.chatgptReady ? "Signed in" : backend.chatgptSignedIn ? "Check access" : "Sign in" },
                    { key: "ollama", index: 2, ok: backend.ollamaReachable && !page.missingChat && !page.missingEmbeddings, status: !backend.ollamaReachable ? "Check server" : page.missingChat ? "Get answer model" : page.missingEmbeddings ? "Get embeddings" : "Online" },
                    { key: "whisper", index: 3, ok: !!backend.whisperModel, status: backend.whisperModel ? "Model selected" : "Choose model" },
                    { key: "openai", index: 5, ok: backend.apiKeyState !== "Not set", status: backend.apiKeyState === "Not set" ? "Add key" : "Key set" }
                ]
                ActionButton {
                    required property var modelData
                    visible: page.providers.includes(modelData.key)
                    symbol: modelData.ok ? "check" : "alert"
                    text: (modelData.key === "whisper" ? "Whisper" : page.labels[modelData.key]) + "  ·  " + modelData.status
                    textColor: modelData.ok ? Theme.good : Theme.warn
                    onClicked: page.openSettings(modelData.index)
                }
            }
        }
        Label {
            visible: !!text
            text: page.providers[2] === "openai" ? "Audio goes to the OpenAI API. API usage is billed separately."
                : page.providers[1] === "chatgpt" ? "ChatGPT receives speech text and recent conversation after each pause."
                : page.providers[1] === "openai" ? "Live questions go to the OpenAI API. API usage is billed separately." : ""
            color: Theme.muted
            font.pixelSize: 12
            Layout.fillWidth: true
            wrapMode: Text.Wrap
        }
    }
}
