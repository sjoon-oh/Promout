import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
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

    padding: 12
    clip: true

    background: Rectangle {
        radius: 12
        color: theme.pane
        border.width: 1
        border.color: theme.border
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

        TextField {
            id: searchField
            Layout.fillWidth: true
            placeholderText: PromptController.trashMode ? qsTr("Filter Trash") : qsTr("Filter prompts")
            text: PromptGraphModel.searchText
            selectByMouse: true
            onTextChanged: {
                PromptGraphModel.searchText = text
            }

            background: Rectangle {
                radius: 10
                color: theme.field
                border.width: searchField.activeFocus ? 2 : 1
                border.color: searchField.activeFocus ? theme.accent : theme.borderSubtle
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 6

            Button {
                text: qsTr("Library")
                Layout.fillWidth: true
                enabled: PromptController.trashMode
                onClicked: PromptController.showLibrary()
            }

            Button {
                text: qsTr("Trash")
                Layout.fillWidth: true
                enabled: !PromptController.trashMode
                onClicked: PromptController.showTrash()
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
    }
}
