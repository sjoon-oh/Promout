import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Promout.Backend 1.0

ListView {
    id: root

    PromoutTheme {
        id: theme
    }

    signal promptSelected()
    signal promptEditRequested()
    signal promptDeleteRequested(string promptId, string promptTitle)
    signal promptRestoreRequested(string promptId)
    signal promptPermanentDeleteRequested(string promptId, string promptTitle)

    clip: true
    model: PromptGraphModel
    boundsBehavior: Flickable.StopAtBounds
    spacing: 0

    TapHandler {
        acceptedButtons: Qt.LeftButton
        gesturePolicy: TapHandler.ReleaseWithinBounds
        onTapped: function(eventPoint, button) {
            const row = root.indexAt(eventPoint.position.x, eventPoint.position.y + root.contentY)
            if (row < 0) {
                PromptController.clearSelection()
            }
        }
    }

    delegate: ItemDelegate {
        id: rowDelegate

        required property string nodeId
        required property string title
        required property string tagsDisplay
        required property int depth
        required property bool isSelected
        required property bool matchesSearch
        required property int childCount
        required property bool isCollapsed
        required property bool outlineVisible
        required property bool isLinked
        required property string linkTargetTitle
        required property bool linkBroken
        required property bool isLocked

        width: ListView.view.width
        height: outlineVisible ? 37 : 0
        visible: outlineVisible
        highlighted: isSelected
        hoverEnabled: true
        leftPadding: 6
        rightPadding: 6
        topPadding: 0
        bottomPadding: 3
        text: title

        background: Rectangle {
            radius: 9
            color: rowDelegate.isSelected
                   ? theme.selection
                   : rowDelegate.matchesSearch
                     ? theme.searchMatch
                     : rowDelegate.hovered
                       ? theme.hover
                       : "transparent"
            border.width: rowDelegate.isSelected || rowDelegate.matchesSearch || rowDelegate.hovered ? 1 : 0
            border.color: rowDelegate.isSelected ? theme.selection : theme.borderSubtle
        }

        contentItem: RowLayout {
            spacing: 4

            Item {
                Layout.preferredWidth: Math.max(0, rowDelegate.depth * 16)
                Layout.fillHeight: true
            }

            ToolButton {
                id: collapseButton
                visible: rowDelegate.childCount > 0
                text: rowDelegate.isCollapsed ? qsTr("›") : qsTr("⌄")
                flat: true
                hoverEnabled: true
                focusPolicy: Qt.NoFocus
                implicitWidth: 22
                implicitHeight: 24
                onClicked: PromptGraphModel.toggleCollapsed(rowDelegate.nodeId)

                background: Rectangle {
                    radius: 7
                    color: collapseButton.hovered ? theme.hover : "transparent"
                }
            }

            Item {
                visible: rowDelegate.childCount === 0
                Layout.preferredWidth: 22
                Layout.fillHeight: true
            }

            Rectangle {
                Layout.preferredWidth: 3
                Layout.fillHeight: true
                Layout.topMargin: 7
                Layout.bottomMargin: 7
                radius: 2
                visible: rowDelegate.isSelected || rowDelegate.matchesSearch
                color: rowDelegate.isSelected ? theme.selectionText : theme.selection
                opacity: rowDelegate.isSelected ? 0.85 : 0.65
            }

            PromoutIcon {
                Layout.preferredWidth: 14
                Layout.preferredHeight: 14
                name: rowDelegate.isLinked ? "link" : rowDelegate.childCount > 0 ? "branch" : "prompt"
                color: rowDelegate.isSelected ? theme.selectionText : theme.icon
                strokeWidth: 1.6
            }

            Label {
                text: rowDelegate.title
                Layout.fillWidth: true
                elide: Text.ElideRight
                verticalAlignment: Text.AlignVCenter
                font.bold: rowDelegate.isSelected || rowDelegate.matchesSearch
                color: rowDelegate.isSelected ? theme.selectionText : theme.text
            }

            Label {
                visible: rowDelegate.tagsDisplay.length > 0 && root.width > 250
                text: rowDelegate.tagsDisplay
                elide: Text.ElideRight
                Layout.maximumWidth: 88
                color: rowDelegate.isSelected ? theme.selectionText : theme.mutedText
                font.pixelSize: 11
            }

            Rectangle {
                visible: rowDelegate.isLocked
                Layout.preferredWidth: 14
                Layout.preferredHeight: 14
                radius: 7
                color: theme.selection

                Label {
                    anchors.centerIn: parent
                    text: "L"
                    color: "#ffffff"
                    font.pixelSize: 9
                    font.bold: true
                }
            }
        }

        TapHandler {
            acceptedButtons: Qt.RightButton
            onTapped: function(eventPoint, button) {
                contextMenu.x = eventPoint.position.x
                contextMenu.y = eventPoint.position.y
                contextMenu.open()
            }
        }

        Menu {
            id: contextMenu

            MenuItem {
                text: qsTr("Open")
                onTriggered: {
                    PromptController.selectPrompt(rowDelegate.nodeId)
                    root.promptSelected()
                }
            }
            MenuItem {
                text: qsTr("Edit…")
                visible: !PromptController.trashMode
                onTriggered: {
                    PromptController.selectPrompt(rowDelegate.nodeId)
                    root.promptEditRequested()
                }
            }
            MenuItem {
                text: qsTr("Open Original")
                visible: rowDelegate.isLinked && !PromptController.trashMode
                enabled: !rowDelegate.linkBroken
                onTriggered: {
                    PromptController.selectPrompt(rowDelegate.nodeId)
                    PromptController.openOriginalOfSelectedLink()
                }
            }
            MenuItem {
                text: qsTr("Unlink Reference")
                visible: rowDelegate.isLinked && !PromptController.trashMode
                enabled: !rowDelegate.linkBroken
                onTriggered: {
                    PromptController.selectPrompt(rowDelegate.nodeId)
                    PromptController.unlinkSelectedPrompt()
                }
            }
            MenuSeparator {}
            MenuItem {
                text: qsTr("New Branch Here")
                visible: !PromptController.trashMode
                onTriggered: {
                    const promptId = PromptController.createBranchFromPrompt(rowDelegate.nodeId)
                    if (promptId.length > 0) {
                        root.promptEditRequested()
                    }
                }
            }
            MenuItem {
                text: qsTr("Duplicate as Sibling")
                visible: !PromptController.trashMode
                onTriggered: {
                    PromptController.duplicatePromptAsSibling(rowDelegate.nodeId)
                    root.promptSelected()
                }
            }
            MenuItem {
                text: qsTr("Move to Trash")
                visible: !PromptController.trashMode
                onTriggered: root.promptDeleteRequested(rowDelegate.nodeId, rowDelegate.title)
            }
            MenuItem {
                text: qsTr("Restore from Trash")
                visible: PromptController.trashMode
                onTriggered: root.promptRestoreRequested(rowDelegate.nodeId)
            }
            MenuItem {
                text: qsTr("Permanently Delete")
                visible: PromptController.trashMode
                onTriggered: root.promptPermanentDeleteRequested(rowDelegate.nodeId, rowDelegate.title)
            }
            MenuSeparator {}
            MenuItem {
                text: qsTr("Copy Prompt")
                onTriggered: PromptController.copyPromptToClipboard(rowDelegate.nodeId)
            }
            MenuItem {
                text: qsTr("Copy with Parents")
                onTriggered: PromptController.copyPromptWithAncestorsToClipboard(rowDelegate.nodeId)
            }
            MenuItem {
                text: qsTr("Copy as Markdown")
                onTriggered: PromptController.copyPromptAsMarkdownToClipboard(rowDelegate.nodeId)
            }
            MenuItem {
                text: qsTr("Copy Path")
                onTriggered: PromptController.copyPromptPathToClipboard(rowDelegate.nodeId)
            }
            MenuSeparator {}
            MenuItem {
                text: qsTr("Move Selected Prompt Here")
                visible: !PromptController.trashMode
                enabled: PromptController.hasSelection && PromptController.selectedPromptId !== rowDelegate.nodeId
                onTriggered: PromptController.moveSelectedPromptUnder(rowDelegate.nodeId)
            }
            MenuItem {
                text: qsTr("Link Selected Prompt Here")
                visible: !PromptController.trashMode
                enabled: PromptController.hasSelection && PromptController.selectedPromptId !== rowDelegate.nodeId
                onTriggered: PromptController.linkSelectedPromptBranchUnder(rowDelegate.nodeId)
            }
            MenuItem {
                text: qsTr("Copy Branch Here")
                visible: !PromptController.trashMode
                enabled: PromptController.hasSelection && PromptController.selectedPromptId !== rowDelegate.nodeId
                onTriggered: PromptController.copySelectedPromptBranchUnder(rowDelegate.nodeId)
            }
        }

        onClicked: {
            PromptController.selectPrompt(rowDelegate.nodeId)
            root.promptSelected()
        }

        onDoubleClicked: {
            if (PromptController.trashMode) {
                return
            }
            if (rowDelegate.isLocked) {
                return
            }
            PromptController.selectPrompt(rowDelegate.nodeId)
            root.promptEditRequested()
        }
    }

    Label {
        anchors.centerIn: parent
        visible: PromptGraphModel.hasActiveFilter && PromptGraphModel.visiblePromptCount === 0
        text: PromptGraphModel.hasActiveTagFilter && !PromptGraphModel.hasActiveSearch
                              ? qsTr("No prompts with this tag")
                              : qsTr("No matching prompts")
        color: theme.mutedText
        font.pixelSize: 12
    }
}
