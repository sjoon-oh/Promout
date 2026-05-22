import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window
import Promout.Backend 1.0

Pane {
    id: root

    PromoutTheme {
        id: theme
    }

    signal promptSelected()
    signal promptEditRequested()
    signal promptDeleteRequested(string promptId, string promptTitle)
    signal promptRestoreRequested(string promptId)
    signal promptPermanentDeleteRequested(string promptId, string promptTitle)

    property bool syncingSearchText: false
    property bool syncingTagFilter: false
    property Window ownerWindow: null

    function syncTagFilterBox() {
        if (!tagFilterBox) {
            return
        }
        root.syncingTagFilter = true
        const activeTag = PromptController.tagFilter
        tagFilterBox.currentIndex = activeTag.length === 0 ? 0 : Math.max(0, PromptController.allTags.indexOf(activeTag) + 1)
        root.syncingTagFilter = false
    }

    padding: 12
    clip: true

    background: Rectangle {
        radius: 12
        color: theme.pane
        border.width: 1
        border.color: theme.border
    }

    Timer {
        id: searchDebounceTimer
        interval: 220
        repeat: false
        onTriggered: PromptController.setSearchText(searchField.text)
    }

    Connections {
        target: PromptGraphModel

        function onSearchTextChanged() {
            if (searchField.text === PromptGraphModel.searchText) {
                return
            }
            root.syncingSearchText = true
            searchField.text = PromptGraphModel.searchText
            root.syncingSearchText = false
        }
    }


    Connections {
        target: PromptController

        function onTagsChanged() {
            root.syncTagFilterBox()
        }

        function onTagFilterChanged() {
            root.syncTagFilterBox()
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 10

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                PromoutIcon {
                    Layout.preferredWidth: 19
                    Layout.preferredHeight: 19
                    name: "navigator"
                    color: theme.icon
                    strokeWidth: 1.8
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 1

                    Label {
                        text: PromptController.trashMode ? qsTr("Trash") : qsTr("Prompt Navigator")
                        font.pixelSize: 17
                        font.bold: true
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                    }

                    Label {
                        text: PromptController.trashMode ? qsTr("Soft-deleted prompts") : qsTr("Outline")
                        color: theme.mutedText
                        font.pixelSize: 11
                    }
                }
            }

            Rectangle {
                Layout.preferredWidth: Math.max(28, countLabel.implicitWidth + 16)
                Layout.preferredHeight: 24
                radius: 12
                color: theme.accent

                Label {
                    id: countLabel
                    anchors.centerIn: parent
                    text: qsTr("%1").arg(PromptController.trashMode ? PromptController.trashCount : PromptController.promptCount)
                    color: theme.accentText
                    font.pixelSize: 11
                    font.bold: true
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true

            TextField {
                id: searchField
                Layout.fillWidth: true
                placeholderText: PromptController.trashMode ? qsTr("Search Trash") : qsTr("Search prompts")
                text: ""
                selectByMouse: true
                onTextChanged: {
                    if (!root.syncingSearchText) {
                        searchDebounceTimer.restart()
                    }
                }
                Keys.onEscapePressed: {
                    if (PromptGraphModel.hasActiveSearch || searchField.text.length > 0) {
                        PromptController.clearSearch()
                    } else {
                        PromptController.clearSelection()
                    }
                }
                Component.onCompleted: {
                    root.syncingSearchText = true
                    text = PromptGraphModel.searchText
                    root.syncingSearchText = false
                }

                background: Rectangle {
                    radius: 10
                    color: theme.field
                    border.width: searchField.activeFocus ? 2 : 1
                    border.color: searchField.activeFocus ? theme.accent : theme.borderSubtle
                }
            }

            Button {
                text: qsTr("Clear")
                enabled: PromptGraphModel.hasActiveSearch || searchField.text.length > 0
                onClicked: PromptController.clearSearch()
                background: Rectangle {
                    radius: 8
                    color: parent.enabled ? (parent.down ? theme.selection : (parent.hovered ? theme.hover : theme.cardAlt)) : theme.field
                    border.width: 1
                    border.color: parent.enabled ? theme.border : theme.borderSubtle
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 6
            visible: PromptGraphModel.hasActiveSearch

            ComboBox {
                id: searchModeBox
                Layout.fillWidth: true
                model: [qsTr("Only matches"), qsTr("With ancestors"), qsTr("Matching subtrees")]
                currentIndex: PromptGraphModel.searchMode
                onActivated: index => PromptController.setSearchMode(index)
            }

            Label {
                Layout.minimumWidth: 74
                horizontalAlignment: Text.AlignRight
                text: PromptGraphModel.searchResultCount === 0
                      ? qsTr("0 results")
                      : qsTr("%1 / %2")
                            .arg(PromptGraphModel.currentSearchResultIndex + 1)
                            .arg(PromptGraphModel.searchResultCount)
                color: PromptGraphModel.searchResultCount === 0 ? theme.subtleText : theme.mutedText
                font.pixelSize: 11
            }

            Button {
                text: qsTr("Prev")
                enabled: PromptGraphModel.searchResultCount > 0
                onClicked: PromptController.selectPreviousSearchResult()
                background: Rectangle {
                    radius: 8
                    color: parent.enabled ? (parent.down ? theme.selection : (parent.hovered ? theme.hover : theme.cardAlt)) : theme.field
                    border.width: 1
                    border.color: parent.enabled ? theme.border : theme.borderSubtle
                }
            }

            Button {
                text: qsTr("Next")
                enabled: PromptGraphModel.searchResultCount > 0
                onClicked: PromptController.selectNextSearchResult()
                background: Rectangle {
                    radius: 8
                    color: parent.enabled ? (parent.down ? theme.selection : (parent.hovered ? theme.hover : theme.cardAlt)) : theme.field
                    border.width: 1
                    border.color: parent.enabled ? theme.border : theme.borderSubtle
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 6
            visible: !PromptController.trashMode

            Label {
                text: qsTr("Tag")
                color: theme.mutedText
                font.pixelSize: 11
            }

            ComboBox {
                id: tagFilterBox
                Layout.fillWidth: true
                model: [qsTr("All tags")].concat(PromptController.allTags)
                onActivated: function(index) {
                    if (root.syncingTagFilter) {
                        return
                    }
                    PromptController.setTagFilter(index <= 0 ? "" : PromptController.allTags[index - 1])
                }
                Component.onCompleted: root.syncTagFilterBox()
            }

            Button {
                text: qsTr("Manage")
                enabled: PromptController.allTags.length > 0
                onClicked: tagManagerWindow.open()
                background: Rectangle {
                    radius: 8
                    color: parent.enabled ? (parent.down ? theme.accentHover : (parent.hovered ? theme.selection : theme.cardAlt)) : theme.field
                    border.width: 1
                    border.color: parent.enabled ? theme.border : theme.borderSubtle
                }
                contentItem: Label {
                    text: parent.text
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    color: theme.text
                    font.bold: true
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 6

            Button {
                id: libraryButton
                text: qsTr("Library")
                Layout.preferredWidth: 0
                Layout.fillWidth: true
                enabled: PromptController.trashMode
                onClicked: PromptController.showLibrary()
                background: Rectangle {
                    radius: 9
                    color: !PromptController.trashMode
                           ? theme.selection
                           : (libraryButton.down ? theme.selection : (libraryButton.hovered ? theme.hover : theme.cardAlt))
                    border.width: 1
                    border.color: !PromptController.trashMode ? theme.selection : theme.border
                }
                contentItem: Label {
                    text: libraryButton.text
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    color: !PromptController.trashMode ? theme.selectionText : theme.text
                    font.bold: true
                }
            }

            Button {
                id: trashButton
                text: qsTr("Trash")
                Layout.preferredWidth: 0
                Layout.fillWidth: true
                enabled: !PromptController.trashMode
                onClicked: PromptController.showTrash()
                background: Rectangle {
                    radius: 9
                    color: PromptController.trashMode
                           ? theme.selection
                           : (trashButton.down ? theme.selection : (trashButton.hovered ? theme.hover : theme.cardAlt))
                    border.width: 1
                    border.color: PromptController.trashMode ? theme.selection : theme.border
                }
                contentItem: Label {
                    text: trashButton.text
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    color: PromptController.trashMode ? theme.selectionText : theme.text
                    font.bold: true
                }
            }
        }

        Frame {
            Layout.fillWidth: true
            Layout.fillHeight: true
            padding: 6
            clip: true

            background: Rectangle {
                radius: 12
                color: theme.card
                border.width: 1
                border.color: theme.border
            }

            PromptOutlineView {
                anchors.fill: parent
                onPromptSelected: root.promptSelected()
                onPromptEditRequested: root.promptEditRequested()
                onPromptDeleteRequested: (promptId, promptTitle) => root.promptDeleteRequested(promptId, promptTitle)
                onPromptRestoreRequested: (promptId) => root.promptRestoreRequested(promptId)
                onPromptPermanentDeleteRequested: (promptId, promptTitle) => root.promptPermanentDeleteRequested(promptId, promptTitle)
            }
        }

        Label {
            visible: false
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            PromoutToolButton {
                Layout.alignment: Qt.AlignLeft
                text: ""
                iconName: AppCore.themeMode === 1
                          ? "theme-light"
                          : AppCore.themeMode === 2
                            ? "theme-dark"
                            : "theme-system"
                iconColor: theme.icon
                iconSize: 14
                implicitWidth: 28
                implicitHeight: 24
                ToolTip.visible: hovered
                ToolTip.text: AppCore.themeMode === 1
                              ? qsTr("Light Mode")
                              : AppCore.themeMode === 2
                                ? qsTr("Dark Mode")
                                : qsTr("System Mode")
                onClicked: AppCore.cycleThemeMode()
            }

            Label {
                Layout.fillWidth: true
                text: PromptController.approximateMemoryUsage
                color: theme.subtleText
                horizontalAlignment: Text.AlignRight
                elide: Text.ElideRight
                font.pixelSize: 10
            }
        }
    }

    Window {
        id: tagManagerWindow

        title: qsTr("Manage Tags")
        width: 440
        height: 320
        minimumWidth: 380
        minimumHeight: 280
        visible: false
        modality: Qt.ApplicationModal
        flags: Qt.Dialog
        transientParent: root.ownerWindow
        color: theme.pane

        function open() {
            selectedTagBox.currentIndex = PromptController.allTags.length > 0 ? 0 : -1
            targetTagBox.currentIndex = PromptController.allTags.length > 1 ? 1 : 0
            newTagNameField.text = ""
            visible = true
            raise()
            requestActivate()
        }

        Rectangle {
            anchors.fill: parent
            color: theme.pane
            border.width: 1
            border.color: theme.border
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 16
            spacing: 10

            Label {
                text: qsTr("Rename, merge, or delete normalized tags. Prompt tag text is updated automatically.")
                color: theme.mutedText
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }

            ComboBox {
                id: selectedTagBox
                Layout.fillWidth: true
                model: PromptController.allTags
            }

            TextField {
                id: newTagNameField
                Layout.fillWidth: true
                placeholderText: qsTr("New tag name")
                selectByMouse: true
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Button {
                    text: qsTr("Rename")
                    enabled: selectedTagBox.currentIndex >= 0 && newTagNameField.text.trim().length > 0
                    onClicked: PromptController.renameTag(selectedTagBox.currentText, newTagNameField.text)
                }

                Button {
                    text: qsTr("Delete")
                    enabled: selectedTagBox.currentIndex >= 0
                    onClicked: {
                        deleteTagDialog.tagName = selectedTagBox.currentText
                        deleteTagDialog.open()
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: theme.border
            }

            Label {
                text: qsTr("Merge selected tag into")
                color: theme.mutedText
                font.pixelSize: 11
            }

            ComboBox {
                id: targetTagBox
                Layout.fillWidth: true
                model: PromptController.allTags
            }

            Button {
                text: qsTr("Merge")
                enabled: selectedTagBox.currentIndex >= 0
                         && targetTagBox.currentIndex >= 0
                         && selectedTagBox.currentText !== targetTagBox.currentText
                onClicked: {
                    mergeTagDialog.sourceTag = selectedTagBox.currentText
                    mergeTagDialog.targetTag = targetTagBox.currentText
                    mergeTagDialog.open()
                }
            }

            Item { Layout.fillHeight: true }

            Button {
                Layout.alignment: Qt.AlignRight
                text: qsTr("Close")
                onClicked: tagManagerWindow.close()
            }
        }
    }

    PromoutMessageWindow {
        id: mergeTagDialog
        property string sourceTag: ""
        property string targetTag: ""
        ownerWindow: tagManagerWindow
        title: qsTr("Merge Tag")
        messageText: qsTr("Merge #%1 into #%2? This updates every affected prompt.").arg(sourceTag).arg(targetTag)
        acceptText: qsTr("Merge")
        rejectText: qsTr("Cancel")
        onAccepted: PromptController.mergeTags(sourceTag, targetTag)
    }

    PromoutMessageWindow {
        id: deleteTagDialog
        property string tagName: ""
        ownerWindow: tagManagerWindow
        title: qsTr("Delete Tag")
        messageText: qsTr("Delete #%1 from every prompt? Prompt content is not deleted.").arg(tagName)
        acceptText: qsTr("Delete Tag")
        rejectText: qsTr("Cancel")
        danger: true
        onAccepted: PromptController.deleteTag(tagName)
    }

}
