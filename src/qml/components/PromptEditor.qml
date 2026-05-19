import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Promout.Backend 1.0

Pane {
    id: root

    PromoutTheme {
        id: theme
    }

    property bool loading: false
    property bool dirty: false
    property int bodyMode: 0 // 0 = raw markdown, 1 = preview
    readonly property int sectionRadius: 12
    readonly property int fieldRadius: 10
    readonly property int sectionTitleSize: 13
    readonly property int fieldTextSize: 14

    padding: 0
    clip: true

    background: Rectangle {
        radius: 12
        color: theme.pane
        border.width: 1
        border.color: theme.borderSubtle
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

    function markDirty() {
        if (!loading) {
            dirty = true
        }
    }

    function saveIfDirty() {
        if (!PromptController.hasSelection || !dirty) {
            return
        }

        PromptController.saveSelectedPrompt(titleField.text,
                                            bodyEditor.text,
                                            descriptionField.text,
                                            tagsField.text)
        dirty = false
    }

    function discardLocalChanges() {
        loadSelectedPrompt()
    }


    function normalizeTagInput(tag) {
        let value = String(tag).trim()
        while (value.startsWith("#")) {
            value = value.substring(1).trim()
        }
        return value
    }

    function tagSuggestions() {
        const parts = tagsField.text.split(",")
        const prefix = root.normalizeTagInput(parts.length === 0 ? "" : parts[parts.length - 1]).toLowerCase()
        const existing = ({})
        for (let i = 0; i < parts.length - 1; ++i) {
            const tag = root.normalizeTagInput(parts[i]).toLowerCase()
            if (tag.length > 0) {
                existing[tag] = true
            }
        }
        const matches = []
        for (let i = 0; i < PromptController.allTags.length; ++i) {
            const tag = PromptController.allTags[i]
            const key = tag.toLowerCase()
            if (!existing[key] && (prefix.length === 0 || key.indexOf(prefix) === 0)) {
                matches.push(tag)
            }
            if (matches.length >= 8) {
                break
            }
        }
        return matches
    }

    function insertTagSuggestion(tag) {
        const parts = tagsField.text.split(",")
        if (parts.length === 0) {
            tagsField.text = tag
        } else {
            parts[parts.length - 1] = " " + tag
            tagsField.text = parts.map(function(part) { return root.normalizeTagInput(part) })
                                  .filter(function(part) { return part.length > 0 })
                                  .join(", ")
        }
        root.markDirty()
        tagsField.forceActiveFocus()
    }

    Component.onCompleted: loadSelectedPrompt()

    Connections {
        target: PromptController
        function onSelectedPromptChanged() {
            root.loadSelectedPrompt()
        }
    }

    ScrollView {
        id: editorScroll
        anchors.fill: parent
        clip: true
        ScrollBar.horizontal.policy: ScrollBar.AsNeeded
        ScrollBar.vertical.policy: ScrollBar.AsNeeded

        ColumnLayout {
            width: Math.max(editorScroll.availableWidth, 640)
            spacing: 12

            ColumnLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 28
                Layout.rightMargin: 28
                Layout.topMargin: 24
                spacing: 10

                Label {
                    visible: !PromptController.hasSelection
                    text: qsTr("No prompt selected. Use File > New Root Prompt to start, or select a prompt from the navigator.")
                    color: theme.mutedText
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }

                Frame {
                    Layout.fillWidth: true
                    padding: 12
                    clip: true

                    background: Rectangle {
                        radius: root.sectionRadius
                        color: theme.card
                        border.width: 1
                        border.color: theme.borderSubtle
                    }

                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 8

                        Label {
                            text: qsTr("Title")
                            font.pixelSize: root.sectionTitleSize
                            font.bold: true
                            Layout.fillWidth: true
                        }

                        TextField {
                            id: titleField
                            Layout.fillWidth: true
                            Layout.preferredHeight: 42
                            enabled: PromptController.hasSelection
                            placeholderText: qsTr("Prompt title")
                            selectByMouse: true
                            font.pixelSize: 18
                            font.bold: true
                            onTextChanged: root.markDirty()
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
                    padding: 12
                    clip: true

                    background: Rectangle {
                        radius: root.sectionRadius
                        color: theme.card
                        border.width: 1
                        border.color: theme.borderSubtle
                    }

                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 8

                        Label {
                            text: qsTr("Tags")
                            font.pixelSize: root.sectionTitleSize
                            font.bold: true
                            Layout.fillWidth: true
                        }

                        TextField {
                            id: tagsField
                            Layout.fillWidth: true
                            Layout.preferredHeight: 38
                            enabled: PromptController.hasSelection
                            placeholderText: qsTr("Tags, comma-separated, e.g. coding, qt, debugging")
                            selectByMouse: true
                            font.pixelSize: root.fieldTextSize
                            onTextChanged: root.markDirty()
                            onAccepted: root.saveIfDirty()

                            background: Rectangle {
                                radius: root.fieldRadius
                                color: theme.field
                                border.width: tagsField.activeFocus ? 2 : 1
                                border.color: tagsField.activeFocus ? theme.accent : theme.borderSubtle
                            }
                        }

                        Flow {
                            Layout.fillWidth: true
                            spacing: 6
                            visible: tagsField.activeFocus && root.tagSuggestions().length > 0

                            Repeater {
                                model: root.tagSuggestions()

                                Button {
                                    text: qsTr("#%1").arg(modelData)
                                    flat: true
                                    onClicked: root.insertTagSuggestion(modelData)
                                }
                            }
                        }
                    }
                }

                Frame {
                    Layout.fillWidth: true
                    padding: 12
                    clip: true

                    background: Rectangle {
                        radius: root.sectionRadius
                        color: theme.card
                        border.width: 1
                        border.color: theme.borderSubtle
                    }

                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 8

                        Label {
                            text: qsTr("Description")
                            font.pixelSize: root.sectionTitleSize
                            font.bold: true
                            Layout.fillWidth: true
                        }

                        TextField {
                            id: descriptionField
                            Layout.fillWidth: true
                            Layout.preferredHeight: 38
                            enabled: PromptController.hasSelection
                            placeholderText: qsTr("Short description or usage note")
                            selectByMouse: true
                            font.pixelSize: root.fieldTextSize
                            onTextChanged: root.markDirty()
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
            }

            Frame {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.leftMargin: 28
                Layout.rightMargin: 28
                Layout.bottomMargin: 28
                padding: 14
                clip: true

                background: Rectangle {
                    radius: 14
                    color: theme.card
                    border.width: 1
                    border.color: theme.borderSubtle
                }

                ColumnLayout {
                    anchors.fill: parent
                    spacing: 10

                    RowLayout {
                        Layout.fillWidth: true

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 1

                            Label {
                                text: qsTr("Prompt Body")
                                font.pixelSize: root.sectionTitleSize
                                font.bold: true
                                Layout.fillWidth: true
                            }

                            Label {
                                text: qsTr("Markdown-oriented prompt text")
                                color: theme.mutedText
                                font.pixelSize: 11
                                Layout.fillWidth: true
                                elide: Text.ElideRight
                            }
                        }

                        Label {
                            text: PromptController.hasSelection
                                  ? qsTr("Depth %1").arg(PromptController.selectedPromptDepth)
                                  : ""
                            color: theme.mutedText
                            font.pixelSize: 12
                        }
                    }

                    TabBar {
                        id: bodyModeTabs
                        Layout.alignment: Qt.AlignLeft
                        Layout.preferredWidth: 238
                        Layout.maximumWidth: 238
                        Layout.preferredHeight: 28
                        currentIndex: root.bodyMode
                        spacing: 2

                        background: Rectangle {
                            radius: 8
                            color: theme.field
                            border.width: 1
                            border.color: theme.borderSubtle
                        }

                        TabButton {
                            id: rawMarkdownTabButton
                            text: qsTr("Raw Markdown")
                            width: 118
                            height: 26
                            font.pixelSize: root.sectionTitleSize
                            font.bold: checked
                            onClicked: root.bodyMode = 0
                            background: Rectangle {
                                radius: 7
                                color: checked ? theme.accent : "transparent"
                                border.width: checked ? 1 : 0
                                border.color: theme.accent
                            }
                            contentItem: Label {
                                text: rawMarkdownTabButton.text
                                color: rawMarkdownTabButton.checked ? theme.accentText : theme.text
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                                elide: Text.ElideRight
                                font.pixelSize: root.sectionTitleSize
                                font.bold: rawMarkdownTabButton.checked
                            }
                        }

                        TabButton {
                            id: previewTabButton
                            text: qsTr("Preview")
                            width: 118
                            height: 26
                            font.pixelSize: root.sectionTitleSize
                            font.bold: checked
                            onClicked: root.bodyMode = 1
                            background: Rectangle {
                                radius: 7
                                color: checked ? theme.accent : "transparent"
                                border.width: checked ? 1 : 0
                                border.color: theme.accent
                            }
                            contentItem: Label {
                                text: previewTabButton.text
                                color: previewTabButton.checked ? theme.accentText : theme.text
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                                elide: Text.ElideRight
                                font.pixelSize: root.sectionTitleSize
                                font.bold: previewTabButton.checked
                            }
                        }
                    }

                    StackLayout {
                        Layout.fillWidth: true
                        Layout.minimumHeight: 400
                        Layout.preferredHeight: Math.max(440, root.height - 410)
                        currentIndex: root.bodyMode

                        TextArea {
                            id: bodyEditor
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            enabled: PromptController.hasSelection
                            placeholderText: qsTr("Write the reusable prompt text here. Markdown headings, lists, and code blocks are supported for preview/export.")
                            wrapMode: TextEdit.WordWrap
                            selectByMouse: true
                            persistentSelection: true
                            textFormat: TextEdit.PlainText
                            font.pixelSize: root.fieldTextSize
                            onTextChanged: root.markDirty()

                            background: Rectangle {
                                radius: 12
                                color: theme.field
                                border.width: bodyEditor.activeFocus ? 2 : 1
                                border.color: bodyEditor.activeFocus ? theme.accent : theme.borderSubtle
                            }
                        }

                        ScrollView {
                            id: previewScroll
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            clip: true
                            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                            ScrollBar.vertical.policy: ScrollBar.AsNeeded
                            contentWidth: availableWidth

                            Frame {
                                width: previewScroll.availableWidth
                                padding: 16

                                background: Rectangle {
                                    radius: 12
                                    color: theme.field
                                    border.width: 1
                                    border.color: theme.borderSubtle
                                }

                                Text {
                                    width: Math.max(0, parent.width - 32)
                                    text: bodyEditor.text.length > 0 ? bodyEditor.text : qsTr("Nothing to preview.")
                                    textFormat: Text.MarkdownText
                                    wrapMode: Text.WordWrap
                                    color: theme.text
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
