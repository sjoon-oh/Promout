import QtQuick

Item {
    id: root
    visible: false
    width: 0
    height: 0

    SystemPalette {
        id: systemPalette
        colorGroup: SystemPalette.Active
    }

    function luminance(c) {
        return 0.2126 * c.r + 0.7152 * c.g + 0.0722 * c.b
    }

    readonly property bool dark: luminance(systemPalette.window) < 0.48

    // Promout palette derived from the supplied neutral, blue-gray, and blue ramps.
    // Components use semantic roles instead of raw colors so light/dark and
    // high-contrast cases remain readable.
    readonly property color windowColor: dark ? "#151b20" : "#eef3f7"
    readonly property color pane: dark ? "#1c232a" : "#f7fafc"
    readonly property color card: dark ? "#222425" : "#ffffff"
    readonly property color cardAlt: dark ? "#2a3641" : "#edf3f7"
    readonly property color field: dark ? "#1c242b" : "#ffffff"

    readonly property color text: dark ? "#c2c5c6" : "#222425"
    readonly property color mutedText: dark ? "#afb3b5" : "#555a5c"
    readonly property color subtleText: dark ? "#8a9093" : "#666c6f"

    readonly property color border: dark ? "#465a6c" : "#b8c4cf"
    readonly property color borderSubtle: dark ? "#384856" : "#d3dde6"

    readonly property color accent: dark ? "#60ade0" : "#2279b3"
    readonly property color accentHover: dark ? "#7ebde6" : "#1c6595"
    readonly property color accentText: dark ? "#0b283b" : "#ffffff"

    readonly property color selection: dark ? "#165177" : "#2279b3"
    readonly property color selectionText: "#ffffff"
    readonly property color hover: dark ? "#2a3641" : "#e4eef7"
    readonly property color searchMatch: dark ? "#2b4163" : "#d7e9f6"
    readonly property color edge: dark ? "#546c82" : "#8ca1b4"

    readonly property color icon: dark ? "#c2c5c6" : "#1c6595"
    readonly property color iconMuted: dark ? "#afb3b5" : "#546c82"
}
