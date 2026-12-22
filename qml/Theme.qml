pragma Singleton
import QtQuick

QtObject {
    // All paths use the same 24-unit grid.
    readonly property var symbols: ({
        route: "M4 5 H12 Q16 5 16 9 V19 M12 15 L16 19 L20 15 M4 19 H7 Q10 19 10 16 V8",
        chat: "M6 4 H18 Q21 4 21 7 V15 Q21 18 18 18 H11 L6 21 V18 Q3 18 3 15 V7 Q3 4 6 4 Z M8 9 H16 M8 13 H13",
        server: "M4 4 H20 V10 H4 Z M4 14 H20 V20 H4 Z M7 7 H8 M7 17 H8",
        wave: "M2 11 V13 M6 7 V17 M10 3 V21 M14 8 V16 M18 5 V19 M22 10 V14",
        books: "M3 5 H8 V20 H3 Z M8 5 H13 V20 H8 M14 6 L18 5 L22 19 L18 20 Z M4 9 H12",
        key: "M13 10 A5.5 5.5 0 1 0 11 14 L18 21 H21 V17 L19 15 H17 V13 Z M7 8 h.3",
        calendar: "M5 5 H19 Q21 5 21 7 V19 Q21 21 19 21 H5 Q3 21 3 19 V7 Q3 5 5 5 Z M3 10 H21 M8 3 V7 M16 3 V7 M8 15 H11",
        pulse: "M2 12 H7 L10 4 L14 20 L17 12 H22",
        code: "M8 6 L2 12 L8 18 M16 6 L22 12 L16 18 M14 3 L10 21",
        play: "M6 4 Q6 3 7 3.6 L20 11.2 Q21 12 20 12.8 L7 20.4 Q6 21 6 20 Z",
        stop: "M6 5 H18 Q19 5 19 6 V18 Q19 19 18 19 H6 Q5 19 5 18 V6 Q5 5 6 5 Z",
        pause: "M7 5 V19 M17 5 V19",
        notes: "M5 3 H19 V15 L13 21 H5 Z M13 20 V15 H18 M9 8 H15 M9 12 H13",
        refresh: "M4 10 A8 8 0 0 1 18 6 L20 9 M20 4 V9 H15 M20 14 A8 8 0 0 1 6 18 L4 15 M4 20 V15 H9",
        link: "M10 14 L14 10 M8 12 L5 15 A3 3 0 0 0 9 19 L12 16 M12 8 L15 5 A3 3 0 0 1 19 9 L16 12",
        external: "M13 4 H20 V11 M20 4 L10 14 M9 5 H4 V20 H19 V15",
        download: "M12 3 V15 M7 10 L12 15 L17 10 M4 15 V20 H20 V15",
        save: "M5 3 H16 L21 8 V19 Q21 21 19 21 H5 Q3 21 3 19 V5 Q3 3 5 3 Z M8 3 V9 H15 V3 M7 21 V14 H17 V21",
        folder: "M3 7 Q3 5 5 5 H10 L12 8 H19 Q21 8 21 10 V18 Q21 20 19 20 H5 Q3 20 3 18 Z M3 11 H21",
        check: "M4 12 L10 18 L20 6",
        alert: "M12 3 L22 20 H2 Z M12 9 V13 M12 16.5 V17",
        info: "M21 12 A9 9 0 1 1 3 12 A9 9 0 1 1 21 12 M12 11 V16 M12 7.5 V8",
        close: "M6 6 L18 18 M18 6 L6 18",
        down: "M5 9 L12 16 L19 9",
        up: "M5 15 L12 8 L19 15",
        right: "M9 5 L16 12 L9 19",
        audio: "M3 9 H7 L12 5 V19 L7 15 H3 Z M16 9 Q19 12 16 15 M19 6 Q24 12 19 18",
        chip: "M5 5 H19 V19 H5 Z M9 9 H15 V15 H9 Z M9 2 V5 M15 2 V5 M9 19 V22 M15 19 V22 M2 9 H5 M2 15 H5 M19 9 H22 M19 15 H22",
        cloud: "M6 18 A4 4 0 1 1 6 10 A6 6 0 0 1 18 10 A4 4 0 1 1 18 18 Z",
        spark: "M10 4 Q10 12 2 13 Q10 14 10 22 Q11 14 18 13 Q11 12 10 4 Z M19 2 V8 M16 5 H22",
        person: "M16 7 A4 4 0 1 1 8 7 A4 4 0 1 1 16 7 M4 20 Q4 14 12 14 Q20 14 20 20",
        sliders: "M3 7 H8 M13 7 H21 M3 17 H13 M18 17 H21 M8 4 V10 H13 V4 Z M13 14 V20 H18 V14 Z",
        shield: "M12 3 L20 6 V11 Q20 18 12 22 Q4 18 4 11 V6 Z M8 12 L11 15 L16 9",
        plus: "M4 12 H20 M12 4 V20"
    })
    readonly property color bg: "#151516"
    readonly property color surface: "#1a191a"
    readonly property color panel: "#222122"
    readonly property color panelAlt: "#2c2a2a"
    readonly property color line: "#413c3a"
    readonly property color text: "#f4f0eb"
    readonly property color muted: "#b6ada6"
    readonly property color accent: "#efbb7f"
    readonly property color accentSurface: "#392d24"
    readonly property color ink: "#21180f"
    readonly property color good: "#a3d6b3"
    readonly property color warn: "#f0bd7d"
    readonly property color danger: "#f3a59d"
    readonly property color live: "#b7c8d7"
    readonly property int fontTitle: 30
    readonly property int fontSection: 15
    readonly property int fontBody: 14
    readonly property int fontSmall: 12
    readonly property int pagePad: 24
    readonly property int sectionGap: 16
    readonly property int cardPad: 18
    readonly property int radius: 12
    readonly property int buttonRadius: 8
    readonly property int controlHeight: 36
}
