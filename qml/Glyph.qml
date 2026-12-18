import QtQuick
import QtQuick.Shapes

Item {
    id: root
    required property string name
    property color ink: Theme.muted
    readonly property bool branded: name === "chatgpt" || name === "ollama" || name === "google"
                                    || name === "chatgpt-connected" || name === "ollama-installed" || name === "google-white"
    implicitWidth: 18
    implicitHeight: implicitWidth
    // Keep the software renderer's shape inside its item when a page scrolls.
    layer.enabled: !branded && GraphicsInfo.api === GraphicsInfo.Software
    Image {
        anchors.fill: parent
        visible: root.branded
        source: root.branded ? "qrc:/brands/" + root.name + ".svg" : ""
        sourceSize: Qt.size(72, 72)
        mipmap: true
        fillMode: Image.PreserveAspectFit
    }
    Shape {
        visible: !root.branded
        width: 24
        height: 24
        anchors.centerIn: parent
        scale: Math.min(root.width, root.height) / 24
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            fillColor: "transparent"
            strokeColor: root.ink
            strokeWidth: 1.85
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin
            PathSvg { path: Theme.symbols[root.name] || "" }
        }
    }
}
