import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window
import Promout.Backend 1.0

Window {
    id: root

    PromoutTheme {
        id: theme
    }

    title: qsTr("Edit Prompt")
    visible: false
    modality: Qt.ApplicationModal
    flags: Qt.Dialog
    width: 760
    height: 640
    minimumWidth: 620
    minimumHeight: 520
    transientParent: ownerWindow
    color: theme.pane

    property Window ownerWindow: null

    property bool loading: false
    property bool dirty: false
    readonly property int sectionRadius: 12
    readonly property int fieldRadius: 10
    readonly property int titleSize: 17
    readonly property int sectionTitleSize: 13
    readonly property int fieldTextSize: 14

    signal saved()
    signal cancelled()

    function markDirty() {
        if (!loading) {
            dirty = true
        }
    }

    function loadSelectedPrompt() {
        loading = true
        titleField.text = PromptController.selectedTitle
        descriptionField.text = PromptController.selectedDescription
        tagsField.text = PromptController.selectedTags
        bodyEditor.text = PromptController.selectedBody
        dirty = false
        loading = false
    }

    function openForCurrentPrompt() {
        if (!PromptController.hasSelection) {
            return
        }
        loadSelectedPrompt()
        open()
        Qt.callLater(function() {
            titleField.forceActiveFocus()
            titleField.selectAll()
        })
    }

    function saveIfDirty() {
        if (!PromptController.hasSelection) {
            return
        }
        if (dirty) {
            PromptController.saveSelectedPrompt(titleField.text,
                                                bodyEditor.text,
                                                descriptionField.text,
                                                tagsField.text)
            dirty = false
            root.saved()
        }
    }

    function saveAndClose() {
        saveIfDirty()
        close()
    }

    function discardLocalChanges() {
        loadSelectedPrompt()
        dirty = false
    }

    function open() {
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

    Shortcut {
        sequence: StandardKey.Save
        enabled: root.visible && root.dirty
        onActivated: root.saveIfDirty()
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 14
        spacing: 10

        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2

                Label {
                    text: qsTr("Edit Prompt")
                    font.pixelSize: root.titleSize
                    font.bold: true
                    color: theme.text
                    Layout.fillWidth: true
                }

                Label {
                    text: PromptController.hasSelection ? PromptController.selectedPromptPath : qsTr("No prompt selected")
                    color: theme.mutedText
                    font.pixelSize: 11
                    elide: Text.ElideMiddle
                    Layout.fillWidth: true
                }
            }

            Rectangle {
                visible: root.dirty
                Layout.preferredWidth: dirtyLabel.implicitWidth + 16
                Layout.preferredHeight: 24
                radius: 12
                color: theme.selection

                Label {
                    id: dirtyLabel
                    anchors.centerIn: parent
                    text: qsTr("Unsaved")
                    color: theme.selectionText
                    font.pixelSize: 11
                    font.bold: true
                }
            }

            ToolButton {
                id: closeButton
                text: qsTr("×")
                font.pixelSize: 20
                implicitWidth: 34
                implicitHeight: 30
                onClicked: root.close()
                background: Rectangle {
                    radius: 10
                    color: closeButton.down || closeButton.hovered ? theme.hover : "transparent"
                    border.width: closeButton.down || closeButton.hovered ? 1 : 0
                    border.color: theme.border
                }
            }
        }

        ScrollView {
            id: editorScroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: availableWidth
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
            ScrollBar.vertical.policy: ScrollBar.AsNeeded

            ColumnLayout {
                width: editorScroll.availableWidth
                spacing: 10

                Frame {
                    Layout.fillWidth: true
                    padding: 10
                    background: Rectangle {
                        radius: root.sectionRadius
                        color: theme.card
                        border.width: 1
                        border.color: theme.borderSubtle
                    }

                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 6

                        Label {
                            text: qsTr("Title")
                            font.pixelSize: root.sectionTitleSize
                            font.bold: true
                            color: theme.text
                        }

                        TextField {
                            id: titleField
                            Layout.fillWidth: true
                            selectByMouse: true
                            font.pixelSize: root.fieldTextSize
                            placeholderText: qsTr("Prompt title")
                            onTextEdited: root.markDirty()
                            onAccepted: root.saveIfDirty()
                            background: Rectangle {
                                radius: root.fieldRadius
                                color: theme.field
                                border.width: titleField.activeFocus ? 2 : 1
                                border.color: titleField.activeFocus ? theme.accent : theme.borderSubtle
                            }
                        }
                    }
                }

                Frame {
                    Layout.fillWidth: true
                    padding: 10
                    background: Rectangle {
                        radius: root.sectionRadius
                        color: theme.card
                        border.width: 1
                        border.color: theme.borderSubtle
                    }

                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 6

                        Label {
                            text: qsTr("Tags")
                            font.pixelSize: root.sectionTitleSize
                            font.bold: true
                            color: theme.text
                        }

                        TextField {
                            id: tagsField
                            Layout.fillWidth: true
                            selectByMouse: true
                            font.pixelSize: root.fieldTextSize
                            placeholderText: qsTr("coding, research, review")
                            onTextEdited: root.markDirty()
                            onAccepted: root.saveIfDirty()
                            background: Rectangle {
                                radius: root.fieldRadius
                                color: theme.field
                                border.width: tagsField.activeFocus ? 2 : 1
                                border.color: tagsField.activeFocus ? theme.accent : theme.borderSubtle
                            }
                        }
                    }
                }

                Frame {
                    Layout.fillWidth: true
                    padding: 10
                    background: Rectangle {
                        radius: root.sectionRadius
                        color: theme.card
                        border.width: 1
                        border.color: theme.borderSubtle
                    }

                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 6

                        Label {
                            text: qsTr("Description")
                            font.pixelSize: root.sectionTitleSize
                            font.bold: true
                            color: theme.text
                        }

                        TextField {
                            id: descriptionField
                            Layout.fillWidth: true
                            selectByMouse: true
                            font.pixelSize: root.fieldTextSize
                            placeholderText: qsTr("Short note about when to use this prompt")
                            onTextEdited: root.markDirty()
                            onAccepted: root.saveIfDirty()
                            background: Rectangle {
                                radius: root.fieldRadius
                                color: theme.field
                                border.width: descriptionField.activeFocus ? 2 : 1
                                border.color: descriptionField.activeFocus ? theme.accent : theme.borderSubtle
                            }
                        }
                    }
                }

                Frame {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 330
                    padding: 10
                    background: Rectangle {
                        radius: root.sectionRadius
                        color: theme.card
                        border.width: 1
                        border.color: theme.borderSubtle
                    }

                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 6

                        Label {
                            text: qsTr("Prompt Body")
                            font.pixelSize: root.sectionTitleSize
                            font.bold: true
                            color: theme.text
                        }

                        ScrollView {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            clip: true
                            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                            ScrollBar.vertical.policy: ScrollBar.AsNeeded

                            TextArea {
                                id: bodyEditor
                                width: parent.width
                                selectByMouse: true
                                wrapMode: TextEdit.WordWrap
                                font.pixelSize: root.fieldTextSize
                                color: theme.text
                                placeholderText: qsTr("Write the prompt in Markdown-style plain text.")
                                onTextChanged: root.markDirty()
                                background: Rectangle {
                                    radius: root.fieldRadius
                                    color: theme.field
                                    border.width: bodyEditor.activeFocus ? 2 : 1
                                    border.color: bodyEditor.activeFocus ? theme.accent : theme.borderSubtle
                                }
                            }
                        }
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Label {
                text: root.dirty ? qsTr("Local edits are not saved yet.") : qsTr("Changes are saved.")
                color: root.dirty ? theme.accent : theme.mutedText
                font.pixelSize: 11
                Layout.fillWidth: true
                elide: Text.ElideRight
            }

            Button {
                text: qsTr("Discard")
                enabled: root.dirty
                onClicked: root.discardLocalChanges()
            }

            Button {
                text: qsTr("Save")
                enabled: root.dirty
                highlighted: true
                onClicked: root.saveIfDirty()
            }

            Button {
                text: qsTr("Done")
                onClicked: root.saveAndClose()
            }
        }
    }
}
