import QtQuick
import Promout.Backend 1.0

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

    readonly property bool dark: {
        if (AppCore.themeMode === 1) {
            return false
        }
        if (AppCore.themeMode === 2) {
            return true
        }
        return luminance(systemPalette.window) < 0.48
    }

    // Electric nightlife baseline:
    // #060607 #1b1c22 #2d2f3a #ff2e88 #2ef2ff
    // Keep stronger surface separation so windows/panels are clearly distinct.
    readonly property color windowColor: dark ? "#060607" : "#f2f4f8"
    readonly property color pane: dark ? "#1b1c22" : "#e8ebf2"
    readonly property color card: dark ? "#2d2f3a" : "#ffffff"
    readonly property color cardAlt: dark ? "#1b1c22" : "#dde3ef"
    readonly property color field: dark ? "#14151a" : "#ffffff"

    readonly property color text: dark ? "#f3f6ff" : "#10111a"
    readonly property color mutedText: dark ? "#a6adbf" : "#555f78"
    readonly property color subtleText: dark ? "#7e879d" : "#6b7692"

    readonly property color border: dark ? "#3a3e4d" : "#b8c3d8"
    readonly property color borderSubtle: dark ? "#2d2f3a" : "#d3dbeb"

    readonly property color accent: dark ? "#2ef2ff" : "#0aa2c2"
    readonly property color accentHover: dark ? "#ff2e88" : "#d81b73"
    readonly property color accentText: dark ? "#060607" : "#ffffff"

    readonly property color selection: dark ? "#ff2e88" : "#d81b73"
    readonly property color selectionText: "#ffffff"
    readonly property color hover: dark ? "#2d2f3a" : "#e3e9f5"
    readonly property color searchMatch: dark ? "#3a2b3a" : "#f3d9e8"
    readonly property color edge: dark ? "#2ef2ff" : "#0aa2c2"

    readonly property color success: dark ? "#2ef2ff" : "#0a9fb7"
    readonly property color warning: dark ? "#ff2e88" : "#cf276f"

    readonly property color icon: dark ? "#f3f6ff" : "#1b1c22"
    readonly property color iconMuted: dark ? "#a6adbf" : "#5b6680"
}
