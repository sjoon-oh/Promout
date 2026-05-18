import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Promout.Backend 1.0

Pane {
    id: root

    PromoutTheme {
        id: theme
    }

    required property string nodeId
    required property string title
    required property string tagsDisplay
    required property int nodeX
    required property int nodeY
    required property bool isSelected
    required property bool matchesSearch
    required property int childCount
    required property bool isCollapsed

    property real dragStartX: 0
    property real dragStartY: 0
    property bool dragged: false

    signal clicked(string promptId)
    signal doubleClicked(string promptId)
    signal editCurrentRequested()
    signal deleteRequested(string promptId, string promptTitle)
    signal restoreRequested(string promptId)
    signal permanentDeleteRequested(string promptId, string promptTitle)
    signal nodeMoved(string promptId, int x, int y)

    x: nodeX
    y: nodeY
    width: 178
    height: 64
    padding: 8
    hoverEnabled: true

    background: Rectangle {
        radius: 12
        color: root.isSelected
               ? theme.selection
               : root.matchesSearch
                 ? theme.searchMatch
                 : root.hovered
                   ? theme.hover
                   : theme.card
        border.width: root.isSelected ? 2 : 1
        border.color: root.isSelected
                      ? theme.selection
                      : root.matchesSearch
                        ? theme.accent
                        : theme.border
    }

    MouseArea {
        id: pointerArea
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton
        hoverEnabled: true
        preventStealing: true
        drag.target: root
        drag.axis: Drag.XAndYAxis
        drag.minimumX: 0
        drag.minimumY: 0

        onPressed: function(mouse) {
            root.dragStartX = root.x
            root.dragStartY = root.y
            root.dragged = false
        }

        onPositionChanged: function(mouse) {
            if (!pressed) {
                return
            }
            if (Math.abs(root.x - root.dragStartX) > 4 || Math.abs(root.y - root.dragStartY) > 4) {
                root.dragged = true
            }
        }

        onReleased: function(mouse) {
            if (root.dragged) {
                root.nodeMoved(root.nodeId, Math.round(root.x), Math.round(root.y))
            }
        }

        onClicked: function(mouse) {
            if (!root.dragged) {
                root.clicked(root.nodeId)
            }
        }

        onDoubleClicked: function(mouse) {
            if (!root.dragged) {
                root.doubleClicked(root.nodeId)
            }
        }
    }

    TapHandler {
        acceptedButtons: Qt.RightButton
        onTapped: function(eventPoint, button) {
            cardContextMenu.x = eventPoint.position.x
            cardContextMenu.y = eventPoint.position.y
            cardContextMenu.open()
        }
    }

    Menu {
        id: cardContextMenu

        MenuItem {
            text: qsTr("Edit…")
            visible: !PromptController.trashMode
            onTriggered: {
                PromptController.selectPrompt(root.nodeId)
                root.editCurrentRequested()
            }
        }
        MenuSeparator {}
        MenuItem {
            text: qsTr("New Branch Here")
            visible: !PromptController.trashMode
            onTriggered: {
                PromptController.createBranchFromPrompt(root.nodeId)
                root.editCurrentRequested()
            }
        }
        MenuItem {
            text: qsTr("Duplicate as Sibling")
            visible: !PromptController.trashMode
            onTriggered: PromptController.duplicatePromptAsSibling(root.nodeId)
        }
        MenuItem {
            text: qsTr("Move to Trash")
            visible: !PromptController.trashMode
            onTriggered: root.deleteRequested(root.nodeId, root.title)
        }
        MenuItem {
            text: qsTr("Restore from Trash")
            visible: PromptController.trashMode
            onTriggered: root.restoreRequested(root.nodeId)
        }
        MenuItem {
            text: qsTr("Permanently Delete")
            visible: PromptController.trashMode
            onTriggered: root.permanentDeleteRequested(root.nodeId, root.title)
        }
        MenuSeparator {}
        MenuItem {
            text: qsTr("Copy Prompt")
            onTriggered: PromptController.copyPromptToClipboard(root.nodeId)
        }
        MenuItem {
            text: qsTr("Copy with Parents")
            onTriggered: PromptController.copyPromptWithAncestorsToClipboard(root.nodeId)
        }
        MenuItem {
            text: qsTr("Copy as Markdown")
            onTriggered: PromptController.copyPromptAsMarkdownToClipboard(root.nodeId)
        }
        MenuItem {
            text: qsTr("Copy Path")
            onTriggered: PromptController.copyPromptPathToClipboard(root.nodeId)
        }
        MenuSeparator {}
        MenuItem {
            text: qsTr("Move Selected Prompt Here")
            visible: !PromptController.trashMode
            enabled: PromptController.hasSelection && PromptController.selectedPromptId !== root.nodeId
            onTriggered: PromptController.moveSelectedPromptUnder(root.nodeId)
        }
        MenuItem {
            text: qsTr("Copy Branch Here")
            visible: !PromptController.trashMode
            enabled: PromptController.hasSelection && PromptController.selectedPromptId !== root.nodeId
            onTriggered: PromptController.linkSelectedPromptBranchUnder(root.nodeId)
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 3

        RowLayout {
            Layout.fillWidth: true
            spacing: 5

            PromoutIcon {
                Layout.preferredWidth: 13
                Layout.preferredHeight: 13
                name: "prompt"
                color: root.isSelected ? theme.selectionText : theme.icon
                strokeWidth: 1.6
            }

            Label {
                text: root.title
                font.bold: true
                font.pixelSize: 13
                color: root.isSelected ? theme.selectionText : theme.text
                elide: Text.ElideRight
                maximumLineCount: 1
                Layout.fillWidth: true
            }
        }

        Label {
            text: root.tagsDisplay.length > 0 ? root.tagsDisplay : qsTr("No tags")
            color: root.isSelected ? theme.selectionText : theme.mutedText
            elide: Text.ElideRight
            maximumLineCount: 1
            Layout.fillWidth: true
            font.pixelSize: 10
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 6

            Label {
                text: root.childCount === 1 ? qsTr("1 branch") : qsTr("%1 branches").arg(root.childCount)
                color: root.isSelected ? theme.selectionText : theme.mutedText
                font.pixelSize: 10
                elide: Text.ElideRight
                Layout.fillWidth: true
            }

            Label {
                text: qsTr("drag")
                visible: pointerArea.containsMouse && !root.isSelected
                color: theme.mutedText
                font.pixelSize: 9
            }
        }
    }
}
