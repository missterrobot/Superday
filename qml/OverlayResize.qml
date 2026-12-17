import QtQuick
import QtQuick.Controls
import Superday

Item {
    required property var targetWindow
    anchors.fill: parent
    z: 3
    component ResizeArea: MouseArea {
        required property int edges
        property point start
        property size origin
        property bool manual: false
        visible: !targetWindow.barOnly
        preventStealing: true
        z: 3
        onPressed: function(mouse) {
            manual = !targetWindow.startSystemResize(edges)
            if (manual) {
                start = mapToGlobal(mouse.x, mouse.y)
                origin = Qt.size(targetWindow.width, targetWindow.height)
            }
        }
        onPositionChanged: function(mouse) {
            if (!pressed || !manual)
                return
            const now = mapToGlobal(mouse.x, mouse.y)
            if (edges & Qt.RightEdge)
                targetWindow.width = Math.max(targetWindow.minimumWidth, origin.width + now.x - start.x)
            if (edges & Qt.BottomEdge)
                targetWindow.height = Math.max(targetWindow.minimumHeight, origin.height + now.y - start.y)
        }
    }

    ResizeArea {
        id: grip
        objectName: "resizeGrip"
        edges: Qt.RightEdge | Qt.BottomEdge
        width: 18; height: 18
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        cursorShape: Qt.SizeFDiagCursor
        Label { anchors.centerIn: parent; text: "◢"; color: Theme.muted; font.pixelSize: 10 }
    }
    ResizeArea {
        edges: Qt.RightEdge
        width: 5
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.topMargin: 44
        anchors.bottom: grip.top
        cursorShape: Qt.SizeHorCursor
    }
    ResizeArea {
        edges: Qt.BottomEdge
        height: 5
        anchors.left: parent.left
        anchors.right: grip.left
        anchors.bottom: parent.bottom
        cursorShape: Qt.SizeVerCursor
    }
}
