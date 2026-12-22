import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: card
    default property alias body: inner.data
    property alias glowSource: outline.glowSource
    property string title: ""
    property bool fill: false
    property bool highlighted: false
    implicitHeight: fill ? 220 : inner.implicitHeight + Theme.cardPad * 2

    GlassEdge {
        id: outline
        anchors.fill: parent
        radius: Theme.radius
        color: card.highlighted ? Theme.accentSurface : Theme.panel
        border.width: 1
        border.color: card.highlighted ? "#6f543d" : Theme.line
    }

    ColumnLayout {
        id: inner
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: card.fill ? parent.bottom : undefined
        anchors.margins: Theme.cardPad
        spacing: 10
        Label {
            visible: card.title.length > 0
            text: card.title
            color: Theme.muted
            font.pixelSize: Theme.fontSection
            font.weight: Font.DemiBold
            Layout.fillWidth: true
        }
    }
}
