import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import Promout.Backend 1.0
import "components"

ApplicationWindow {
    id: root

    width: 1360
    height: 820
    minimumWidth: 920
    minimumHeight: 640
    visible: true
    title: AppCore.appName

    PromoutTheme {
        id: theme
    }

    color: theme.windowColor

    palette.window: theme.windowColor
    palette.windowText: theme.text
    palette.base: theme.field
    palette.alternateBase: theme.card
    palette.text: theme.text
    palette.button: theme.card
    palette.buttonText: theme.text
    palette.highlight: theme.accent
    palette.highlightedText: theme.accentText
    palette.mid: theme.border
    palette.midlight: theme.borderSubtle

    property bool promptDirty: false
    property string pendingExportFormat: "text"
    property url pendingImportDatabaseUrl
    readonly property int cornerRadius: 12
    readonly property int compactRadius: 8
    readonly property int paneTitleFontSize: 17
    readonly property int toolbarMenuFontSize: 13
    readonly property int outerMargin: 8
    readonly property int fixedNavigatorWidth: 300
    readonly property int fixedInspectorWidth: 340

    function openEditorForCurrentPrompt() {
        editPromptPopup.openForCurrentPrompt()
    }

    function createRootAndEdit() {
        PromptController.createRootPrompt()
        Qt.callLater(function() { editPromptPopup.openForCurrentPrompt() })
    }

    function createBranchAndEdit() {
        PromptController.createBranchFromSelected()
        Qt.callLater(function() { editPromptPopup.openForCurrentPrompt() })
    }

    function openExportDialog(format) {
        pendingExportFormat = format
        exportFileDialog.title = format === "markdown" ? qsTr("Export Prompt as Markdown") : qsTr("Export Prompt as Text")
        exportFileDialog.nameFilters = format === "markdown"
                ? [qsTr("Markdown files (*.md)"), qsTr("All files (*)")]
                : [qsTr("Text files (*.txt)"), qsTr("All files (*)")]
        exportFileDialog.open()
    }

    function openDatabaseExportDialog() {
        exportDatabaseDialog.open()
    }

    function openDatabaseImportDialog() {
        importDatabaseDialog.open()
    }

    Action {
        id: newRootPromptAction
        text: qsTr("New Root Prompt")
        shortcut: StandardKey.New
        onTriggered: root.createRootAndEdit()
    }

    Action {
        id: newBranchPromptAction
        text: qsTr("New Branch from Current")
        enabled: PromptController.hasSelection
        onTriggered: root.createBranchAndEdit()
    }

    Action {
        id: editSelectedPromptAction
        text: qsTr("Edit Selected Prompt…")
        enabled: PromptController.hasSelection
        onTriggered: root.openEditorForCurrentPrompt()
    }

    Action {
        id: duplicatePromptAction
        text: qsTr("Duplicate as Sibling")
        enabled: PromptController.hasSelection
        onTriggered: PromptController.duplicateSelectedPromptAsSibling()
    }

    Action {
        id: savePromptAction
        text: qsTr("Save Prompt")
        shortcut: StandardKey.Save
        enabled: editPromptPopup.visible && editPromptPopup.dirty
        onTriggered: editPromptPopup.saveIfDirty()
    }

    Action {
        id: discardPromptChangesAction
        text: qsTr("Discard Popup Edits")
        enabled: editPromptPopup.visible && editPromptPopup.dirty
        onTriggered: editPromptPopup.discardLocalChanges()
    }

    Action {
        id: deletePromptAction
        text: qsTr("Delete Selected Prompt")
        shortcut: "Ctrl+Shift+Backspace"
        enabled: PromptController.hasSelection && !editPromptPopup.visible
        onTriggered: PromptController.deleteSelectedPrompt()
    }

    Action {
        id: exportTextAction
        text: qsTr("Export as .txt…")
        enabled: PromptController.hasSelection
        onTriggered: root.openExportDialog("text")
    }

    Action {
        id: exportMarkdownAction
        text: qsTr("Export as .md…")
        enabled: PromptController.hasSelection
        onTriggered: root.openExportDialog("markdown")
    }

    Action {
        id: exportDatabaseAction
        text: qsTr("Export Database…")
        onTriggered: root.openDatabaseExportDialog()
    }

    Action {
        id: importDatabaseAction
        text: qsTr("Import Database…")
        onTriggered: root.openDatabaseImportDialog()
    }

    Action {
        id: copyCurrentPromptAction
        text: qsTr("Copy Current Prompt")
        enabled: PromptController.hasSelection
        onTriggered: PromptController.copySelectedPromptToClipboard()
    }

    Action {
        id: copyPromptWithParentsAction
        text: qsTr("Copy Root-to-Current Chain")
        enabled: PromptController.hasSelection
        onTriggered: PromptController.copySelectedPromptWithAncestorsToClipboard()
    }

    Action {
        id: copyPromptCustomAction
        text: qsTr("Choose Prompt Parts to Copy…")
        enabled: PromptController.hasSelection
        onTriggered: customCopyDialog.openForCurrentPrompt()
    }

    Action {
        id: copyPromptMarkdownAction
        text: qsTr("Copy Current as Markdown")
        enabled: PromptController.hasSelection
        onTriggered: PromptController.copySelectedPromptAsMarkdownToClipboard()
    }

    Action {
        id: copyPromptPathAction
        text: qsTr("Copy Prompt Path")
        enabled: PromptController.hasSelection
        onTriggered: PromptController.copySelectedPromptPathToClipboard()
    }

    Action {
        id: quitAction
        text: qsTr("Quit")
        shortcut: StandardKey.Quit
        onTriggered: Qt.quit()
    }

    menuBar: MenuBar {
        Menu {
            title: qsTr("File")
            MenuItem { action: newRootPromptAction }
            MenuSeparator {}
            MenuItem { action: savePromptAction }
            MenuItem { action: discardPromptChangesAction }
            MenuSeparator {}
            MenuItem { action: exportTextAction }
            MenuItem { action: exportMarkdownAction }
            MenuItem { action: exportDatabaseAction }
            MenuSeparator {}
            MenuItem { action: importDatabaseAction }
            MenuSeparator {}
            MenuItem { action: quitAction }
        }

        Menu {
            title: qsTr("Edit")
            MenuItem { action: editSelectedPromptAction }
            MenuSeparator {}
            MenuItem { action: copyCurrentPromptAction }
            MenuItem { action: copyPromptWithParentsAction }
            MenuItem { action: copyPromptCustomAction }
            MenuSeparator {}
            MenuItem { action: copyPromptMarkdownAction }
            MenuItem { action: copyPromptPathAction }
        }

        Menu {
            title: qsTr("Prompt")
            MenuItem { action: newBranchPromptAction }
            MenuItem { action: duplicatePromptAction }
            MenuSeparator {}
            MenuItem { action: deletePromptAction }
        }

        Menu {
            title: qsTr("Help")
            MenuItem {
                text: qsTr("About Promout")
                onTriggered: aboutDialog.open()
            }
        }
    }

    RowLayout {
        anchors.fill: parent
        anchors.margins: root.outerMargin
        spacing: root.outerMargin

        PromptNavigator {
            id: promptNavigator
            Layout.fillHeight: true
            Layout.preferredWidth: root.fixedNavigatorWidth
            Layout.minimumWidth: root.fixedNavigatorWidth
            Layout.maximumWidth: root.fixedNavigatorWidth
            onPromptSelected: {}
            onPromptEditRequested: root.openEditorForCurrentPrompt()
        }

        Pane {
            id: mainPane
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumWidth: 360
            padding: 0
            clip: true

            background: Rectangle {
                radius: root.cornerRadius
                color: theme.pane
                border.width: 1
                border.color: theme.borderSubtle
            }

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 8
                spacing: 8

                ToolBar {
                    id: documentToolBar
                    Layout.fillWidth: true
                    implicitHeight: 58

                    background: Rectangle {
                        radius: root.cornerRadius
                        color: theme.card
                        border.width: 1
                        border.color: theme.borderSubtle

                        Rectangle {
                            anchors.left: parent.left
                            anchors.top: parent.top
                            anchors.bottom: parent.bottom
                            width: 4
                            radius: 2
                            color: theme.accent
                        }
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 14
                        anchors.rightMargin: 12
                        spacing: 10

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 1

                            Label {
                                text: PromptController.hasSelection
                                      ? PromptController.selectedTitle
                                      : qsTr("No prompt selected")
                                font.pixelSize: root.paneTitleFontSize
                                font.bold: true
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 10

                                Label {
                                    text: editPromptPopup.visible && editPromptPopup.dirty ? qsTr("Unsaved popup edits") : qsTr("Ready")
                                    color: editPromptPopup.visible && editPromptPopup.dirty ? theme.accent : theme.mutedText
                                    font.pixelSize: 11
                                    font.bold: editPromptPopup.visible && editPromptPopup.dirty
                                    visible: PromptController.hasSelection
                                }

                                Label {
                                    text: PromptController.hasSelection
                                          ? PromptController.selectedPromptPath
                                          : qsTr("Select or create a prompt")
                                    color: theme.mutedText
                                    font.pixelSize: 11
                                    elide: Text.ElideMiddle
                                    Layout.fillWidth: true
                                }
                            }
                        }

                        ToolSeparator {}

                        PromoutToolButton {
                            id: promptMenuButton
                            text: qsTr("Prompt")
                            iconName: "prompt"
                            iconColor: theme.icon
                            font.pixelSize: root.toolbarMenuFontSize
                            radius: root.compactRadius
                            onClicked: promptToolbarMenu.open()

                            Menu {
                                id: promptToolbarMenu
                                y: promptMenuButton.height
                                MenuItem { action: newRootPromptAction }
                                MenuItem { action: newBranchPromptAction }
                                MenuSeparator {}
                                MenuItem { action: editSelectedPromptAction }
                                MenuItem { action: duplicatePromptAction }
                                MenuSeparator {}
                                MenuItem { action: savePromptAction }
                                MenuItem { action: discardPromptChangesAction }
                                MenuSeparator {}
                                MenuItem { action: deletePromptAction }
                            }
                        
                        }

                        PromoutToolButton {
                            id: importMenuButton
                            text: qsTr("Import")
                            iconName: "import"
                            iconColor: theme.icon
                            font.pixelSize: root.toolbarMenuFontSize
                            radius: root.compactRadius
                            onClicked: importToolbarMenu.open()

                            Menu {
                                id: importToolbarMenu
                                y: importMenuButton.height
                                MenuItem { action: importDatabaseAction }
                            }
                        
                        }

                        PromoutToolButton {
                            id: exportMenuButton
                            text: qsTr("Export")
                            iconName: "export"
                            iconColor: theme.icon
                            font.pixelSize: root.toolbarMenuFontSize
                            radius: root.compactRadius
                            onClicked: exportToolbarMenu.open()

                            Menu {
                                id: exportToolbarMenu
                                y: exportMenuButton.height
                                MenuItem { action: exportTextAction }
                                MenuItem { action: exportMarkdownAction }
                                MenuSeparator {}
                                MenuItem { action: exportDatabaseAction }
                            }
                        
                        }

                        PromoutToolButton {
                            id: copyMenuButton
                            text: qsTr("Copy")
                            iconName: "copy"
                            iconColor: theme.icon
                            font.pixelSize: root.toolbarMenuFontSize
                            radius: root.compactRadius
                            enabled: PromptController.hasSelection
                            onClicked: copyToolbarMenu.open()

                            Menu {
                                id: copyToolbarMenu
                                y: copyMenuButton.height
                                MenuItem { action: copyCurrentPromptAction }
                                MenuItem { action: copyPromptWithParentsAction }
                                MenuItem { action: copyPromptCustomAction }
                                MenuSeparator {}
                                MenuItem { action: copyPromptMarkdownAction }
                                MenuItem { action: copyPromptPathAction }
                            }
                        
                        }
                    }
                }

                PromptMapView {
                    id: overviewView
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    onPromptOpened: root.openEditorForCurrentPrompt()
                    onEditCurrentRequested: root.openEditorForCurrentPrompt()
                }

                ToolBar {
                    Layout.fillWidth: true
                    implicitHeight: 32

                    background: Rectangle {
                        radius: root.compactRadius
                        color: theme.card
                        border.width: 1
                        border.color: theme.borderSubtle
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 12
                        spacing: 12

                        Label {
                            text: AppCore.statusMessage
                            color: theme.mutedText
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                            font.pixelSize: 11
                        }

                        Label {
                            visible: PromptController.hasSelection
                            text: qsTr("Chars %1 · Words %2 · Est. tokens %3")
                                  .arg(PromptController.compactCount(PromptController.selectedCharacterCount))
                                  .arg(PromptController.compactCount(PromptController.selectedWordCount))
                                  .arg(PromptController.compactCount(PromptController.selectedEstimatedTokenCount))
                            color: theme.mutedText
                            font.pixelSize: 11
                        }
                    }
                }
            }
        }

        PromptInspector {
            Layout.fillHeight: true
            Layout.preferredWidth: root.fixedInspectorWidth
            Layout.minimumWidth: root.fixedInspectorWidth
            Layout.maximumWidth: root.fixedInspectorWidth
        }
    }

    Shortcut {
        sequence: "Meta+Shift+Backspace"
        enabled: PromptController.hasSelection && !editPromptPopup.visible
        onActivated: PromptController.deleteSelectedPrompt()
    }

    CustomCopyDialog {
        id: customCopyDialog
    }

    PromptEditPopup {
        id: editPromptPopup
        parent: Overlay.overlay
        onDirtyChanged: root.promptDirty = dirty
        onVisibleChanged: if (!visible) root.promptDirty = false
        onSaved: root.promptDirty = false
    }

    FileDialog {
        id: exportFileDialog
        fileMode: FileDialog.SaveFile
        onAccepted: PromptController.exportSelectedPromptToFile(selectedFile, root.pendingExportFormat)
    }

    FileDialog {
        id: exportDatabaseDialog
        title: qsTr("Export Promout Database")
        fileMode: FileDialog.SaveFile
        nameFilters: [qsTr("SQLite database (*.sqlite3 *.sqlite *.db)"), qsTr("All files (*)")]
        onAccepted: PromptController.exportDatabaseToFile(selectedFile)
    }

    FileDialog {
        id: importDatabaseDialog
        title: qsTr("Import Promout Database")
        fileMode: FileDialog.OpenFile
        nameFilters: [qsTr("SQLite database (*.sqlite3 *.sqlite *.db)"), qsTr("All files (*)")]
        onAccepted: {
            root.pendingImportDatabaseUrl = selectedFile
            confirmImportDatabaseDialog.open()
        }
    }

    Dialog {
        id: confirmImportDatabaseDialog
        modal: true
        title: qsTr("Replace Current Database?")
        standardButtons: Dialog.Ok | Dialog.Cancel
        width: Math.min(520, root.width - 80)
        anchors.centerIn: parent
        onAccepted: PromptController.importDatabaseFromFile(root.pendingImportDatabaseUrl)

        Label {
            width: parent.width
            wrapMode: Text.WordWrap
            text: qsTr("Importing a Promout database replaces the current local database file. Export a backup first if needed.")
        }
    }

    Dialog {
        id: aboutDialog
        modal: true
        title: qsTr("About Promout")
        standardButtons: Dialog.Ok
        width: Math.min(520, root.width - 80)
        anchors.centerIn: parent

        Label {
            width: parent.width
            wrapMode: Text.WordWrap
            text: qsTr("Promout is a local-first prompt management application for reusable, branching prompt assets.")
        }
    }
}
