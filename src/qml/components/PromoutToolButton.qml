import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ToolButton {
    id: root

    property string iconName: "prompt"
    property color iconColor: theme.text
    property int iconSize: 15
    property int radius: 8

    PromoutTheme {
        id: theme
    }

    hoverEnabled: true
    font.pixelSize: 13
    leftPadding: 9
    rightPadding: 10
    topPadding: 6
    bottomPadding: 6

    contentItem: RowLayout {
        spacing: 5
        PromoutIcon {
            Layout.preferredWidth: root.iconSize
            Layout.preferredHeight: root.iconSize
            name: root.iconName
            color: root.enabled ? root.iconColor : theme.subtleText
            strokeWidth: 1.7
        }
        Label {
            text: root.text
            color: root.enabled ? theme.text : theme.subtleText
            font: root.font
            elide: Text.ElideRight
        }
    }

    background: Rectangle {
        radius: root.radius
        color: root.enabled && (root.down || root.hovered) ? theme.hover : "transparent"
        border.width: root.enabled && (root.down || root.hovered) ? 1 : 0
        border.color: theme.border
    }
}
