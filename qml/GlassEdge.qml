import QtQuick

// A normal Rectangle with a small, pointer-local reflection on its outline.
// Limit painting to the smaller of the edge and the area around the pointer.
Rectangle {
    id: edge
    readonly property bool divider: width <= 1 || height <= 1
    // Window-wide dividers track the window so their margin doesn't mask nearby controls.
    property Item hoverArea: edge
    property bool glowEnabled: divider || (border.width > 0 && border.color.a > 0)
    // Lines within one grid can follow a single pointer, including across cell boundaries.
    property HoverHandler glowSource: proximity

    HoverHandler {
        id: proximity
        parent: edge.hoverArea
        enabled: edge.visible && edge.glowEnabled && edge.glowSource === proximity
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        blocking: false
        margin: 84
    }
    Canvas {
        antialiasing: edge.radius > 0
        width: Math.min(edge.width, 2 * edge.glowSource.margin)
        height: Math.min(edge.height, 2 * edge.glowSource.margin)
        readonly property point pointer: edge.glowSource.parent === edge ? edge.glowSource.point.position
            : edge.mapFromItem(edge.glowSource.parent, edge.glowSource.point.position)
        readonly property real distance: Math.min(pointer.x, edge.width - pointer.x,
                                                  pointer.y, edge.height - pointer.y)
        visible: edge.glowEnabled && edge.glowSource.hovered && Math.abs(distance) < edge.glowSource.margin
        readonly property real pointerX: visible ? Math.round(pointer.x) : 0
        readonly property real pointerY: visible ? Math.round(pointer.y) : 0
        x: Math.min(Math.max(0, pointerX - edge.glowSource.margin), edge.width - width)
        y: Math.min(Math.max(0, pointerY - edge.glowSource.margin), edge.height - height)
        onPointerXChanged: if (visible) requestPaint()
        onPointerYChanged: if (visible) requestPaint()
        onVisibleChanged: if (visible) requestPaint()
        // A window resize can move an edge under a stationary pointer.
        readonly property size outline: visible ? Qt.size(edge.width, edge.height) : Qt.size(0, 0)
        onOutlineChanged: if (visible) requestPaint()
        onPaint: {
            const ctx = getContext("2d")
            ctx.reset()
            const r = edge.glowSource.margin
            const cx = pointerX - x
            const cy = pointerY - y
            const light = ctx.createRadialGradient(cx, cy, 0, cx, cy, r)
            light.addColorStop(0, "rgba(255,243,225,0.18)")
            light.addColorStop(1, "rgba(255,243,225,0)")
            if (edge.divider) {
                ctx.fillStyle = light
                ctx.fillRect(-x, -y, edge.width, edge.height)
            } else {
                const radius = Math.max(0, edge.radius - 0.5)
                ctx.strokeStyle = light
                ctx.lineWidth = 1
                ctx.beginPath()
                ctx.roundedRect(0.5 - x, 0.5 - y, edge.width - 1, edge.height - 1, radius, radius)
                ctx.stroke()
            }
        }
    }
}
