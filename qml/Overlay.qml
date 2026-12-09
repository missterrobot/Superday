import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Qt5Compat.GraphicalEffects

Window {
    id: overlay
    width: 480
    height: 680
    visible: true
    color: "transparent"
    flags: Qt.Tool | Qt.WindowStaysOnTopHint | Qt.FramelessWindowHint
    title: "Interview Copilot companion"

    RectangularGlow {
        anchors.fill: glass
        glowRadius: 18
        spread: 0.15
        color: Qt.rgba(Theme.live.r, Theme.live.g, Theme.live.b, 0.28)
        cornerRadius: glass.radius + 8
    }

    Rectangle {
        id: glass
        anchors.fill: parent
        anchors.margins: 10
        radius: 22
        color: Qt.rgba(0.07, 0.08, 0.12, 0.78)
        border.color: Qt.rgba(Theme.live.r, Theme.live.g, Theme.live.b, 0.45)
        border.width: 1

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 16
            spacing: 10

            RowLayout {
                Label { text: backend.sessionState; color: Theme.live; font.bold: true }
                Item { Layout.fillWidth: true }
                Label { text: Math.round(backend.matchConfidence * 100) + "%"; color: Theme.muted }
                Button { text: "Pause"; onClicked: backend.togglePause() }
                Button { text: "Stop"; onClicked: backend.stopSession() }
            }

            Label { text: "HEARD"; color: Theme.live; font.pixelSize: 11; font.bold: true; font.letterSpacing: 1.1 }
            KaraokeLine { Layout.fillWidth: true }

            Label { text: "MATCHED QUESTION"; color: Theme.accent; font.pixelSize: 11; font.bold: true; font.letterSpacing: 1.1 }
            Label {
                text: backend.liveQuestion.length ? backend.liveQuestion : "No question yet"
                color: Theme.text
                font.pixelSize: 16
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }

            Label { text: "PREPARED ANSWER"; color: Theme.good; font.pixelSize: 11; font.bold: true; font.letterSpacing: 1.1 }
            Label {
                text: backend.preparedAnswer.length ? backend.preparedAnswer : "Waiting for a confident local match"
                color: Theme.good
                font.pixelSize: 18
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }

            Label {
                text: {
                    if (backend.refining)
                        return "REFINED · WORKING"
                    if (backend.refinedAnswer.indexOf("Prepared answers still work") >= 0 || backend.refinedAnswer === "Refinement is disabled.")
                        return "REFINED · OFF"
                    if (backend.refinedAnswer.length === 0)
                        return "REFINED"
                    if (backend.sessionState === "unmatched")
                        return "REFINED · UNAVAILABLE"
                    return "REFINED · READY"
                }
                color: Theme.refine
                font.pixelSize: 11
                font.bold: true
                font.letterSpacing: 1.1
            }
            Label {
                text: backend.refinedAnswer.length ? backend.refinedAnswer : "No refined answer yet"
                color: Theme.refine
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
                Layout.fillHeight: true
            }

            Label { text: "KEY POINTS"; color: Theme.warn; font.pixelSize: 11; font.bold: true; font.letterSpacing: 1.1 }
            Repeater {
                model: backend.talkingPoints
                Label {
                    required property string modelData
                    text: "• " + modelData
                    color: Theme.text
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                }
            }
        }
    }
}
