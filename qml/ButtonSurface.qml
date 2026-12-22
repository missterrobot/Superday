import QtQuick

GlassEdge {
    id: surface
    required property bool hovered
    radius: Theme.buttonRadius
    glowEnabled: hovered
    trackInsideOnly: true

    // The texture only supplies grain. Keep it clear of the rounded outline.
    BorderImage {
        anchors.fill: parent
        visible: surface.hovered
        source: "qrc:/button-glass.png"
        border { left: 9; right: 9; top: 9; bottom: 9 }
        horizontalTileMode: BorderImage.Round
        verticalTileMode: BorderImage.Round
    }
}
