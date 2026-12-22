import QtQuick

// A normal Rectangle with a small, pointer-local reflection on its outline.
// Limit painting to the smaller of the edge and the area around the pointer.
Rectangle {
    id: edge
    readonly property bool divider: width <= 1 || height <= 1
    // Window-wide dividers track the window so their margin doesn't mask nearby controls.
    property Item hoverArea: edge
    property bool trackInsideOnly: false
    property bool glowEnabled: divider || (border.width > 0 && border.color.a > 0)
    // Lines within one grid can follow a single pointer, including across cell boundaries.
    property HoverHandler glowSource: proximity

    HoverHandler {
        id: proximity
        parent: edge.hoverArea
        // A button needs the entry event itself. Waiting for Control.hovered
        // before enabling this handler loses that first position on Windows.
        enabled: edge.visible && edge.glowSource === proximity && (edge.trackInsideOnly || edge.glowEnabled)
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        blocking: false
        margin: edge.trackInsideOnly ? 0 : light.reach
    }
    // Create the highlight on first use. Hidden tabs and distant edges
    // should not follow the shared pointer or allocate drawing surfaces.
    Loader {
        id: light
        active: false
        visible: tracking && Math.abs(distance) < reach
        readonly property bool tracking: edge.visible && edge.glowEnabled && edge.glowSource.hovered
        // The reflection can extend farther than the area that accepts hover.
        readonly property real reach: 84
        readonly property point pointer: !tracking ? Qt.point(0, 0)
            : edge.glowSource.parent === edge ? edge.glowSource.point.position
            : edge.mapFromItem(edge.glowSource.parent, edge.glowSource.point.position)
        readonly property real distance: Math.min(pointer.x, edge.width - pointer.x,
                                                  pointer.y, edge.height - pointer.y)
        readonly property real pointerX: visible ? Math.round(pointer.x) : 0
        readonly property real pointerY: visible ? Math.round(pointer.y) : 0
        width: Math.min(edge.width, 2 * reach)
        height: Math.min(edge.height, 2 * reach)
        x: Math.min(Math.max(0, pointerX - reach), edge.width - width)
        y: Math.min(Math.max(0, pointerY - reach), edge.height - height)
        sourceComponent: edge.divider ? stripe : outline
        onVisibleChanged: if (visible) active = true
        Component.onCompleted: if (visible) active = true
    }
    Component {
        id: stripe
        // All straight lines sample the same texture. Moving the image
        // changes its transform without repainting or uploading a canvas.
        Item {
            clip: true
            Image {
                source: "qrc:/edge-glow.svg"
                width: 2 * light.reach
                height: width
                x: light.pointerX - light.x - light.reach
                y: light.pointerY - light.y - light.reach
            }
        }
    }
    Component {
        id: outline
        Canvas {
            antialiasing: edge.radius > 0
            readonly property point center: Qt.point(light.pointerX - light.x, light.pointerY - light.y)
            readonly property size bounds: Qt.size(edge.width, edge.height)
            readonly property point origin: Qt.point(light.x, light.y)
            onOriginChanged: if (visible) requestPaint()
            onCenterChanged: if (visible) requestPaint()
            onBoundsChanged: if (visible) requestPaint()
            onVisibleChanged: if (visible) requestPaint()
            onPaint: {
                const ctx = getContext("2d")
                ctx.reset()
                const gradient = ctx.createRadialGradient(center.x, center.y, 0, center.x, center.y, light.reach)
                gradient.addColorStop(0, "rgba(255,243,225,0.18)")
                gradient.addColorStop(1, "rgba(255,243,225,0)")
                const radius = Math.max(0, edge.radius - 0.5)
                ctx.strokeStyle = gradient
                ctx.lineWidth = 1
                ctx.beginPath()
                ctx.roundedRect(0.5 - light.x, 0.5 - light.y, edge.width - 1, edge.height - 1, radius, radius)
                ctx.stroke()
            }
        }
    }
}
