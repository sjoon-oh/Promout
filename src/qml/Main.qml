import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import QtQuick.Window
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
    property url pendingImportMarkdownFolderUrl
    property string pendingMarkdownImportMode: "merge"
    property string pendingDeletePromptId
    property string pendingDeletePromptTitle
    property string pendingPermanentDeletePromptId
    property string pendingPermanentDeletePromptTitle
    readonly property int cornerRadius: 12
    readonly property int compactRadius: 8
    readonly property int paneTitleFontSize: 17
    readonly property int toolbarMenuFontSize: 13
    readonly property int outerMargin: 8
    readonly property int fixedNavigatorWidth: 300
    readonly property int fixedInspectorWidth: 340
    readonly property bool headerSingleMenuMode: width < 1220
    readonly property bool compactHeaderMenus: width < 1280
    readonly property bool ultraCompactHeaderMenus: width < 1130

    function openEditorForCurrentPrompt() {
        if (PromptController.selectedIsLinkedPrompt) {
            PromptController.openOriginalOfSelectedLink()
            Qt.callLater(function() { editPromptPopup.openForCurrentPrompt() })
            return
        }
        editPromptPopup.openForCurrentPrompt()
    }

    function openEditorForPrompt(promptId) {
        if (promptId.length === 0) {
            return
        }
        PromptController.selectPrompt(promptId)
        root.openEditorForCurrentPrompt()
    }

    function requestDeletePrompt(promptId, promptTitle) {
        if (promptId.length === 0) {
            return
        }
        pendingDeletePromptId = promptId
        pendingDeletePromptTitle = promptTitle.length > 0 ? promptTitle : qsTr("Untitled prompt")
        confirmDeletePromptDialog.open()
    }

    function requestPermanentDeletePrompt(promptId, promptTitle) {
        if (promptId.length === 0) {
            return
        }
        pendingPermanentDeletePromptId = promptId
        pendingPermanentDeletePromptTitle = promptTitle.length > 0 ? promptTitle : qsTr("Untitled prompt")
        confirmPermanentDeletePromptDialog.open()
    }

    function createRootAndEdit() {
        const promptId = PromptController.createRootPrompt()
        Qt.callLater(function() { root.openEditorForPrompt(promptId) })
    }

    function createBranchAndEdit() {
        const promptId = PromptController.createBranchFromSelected()
        Qt.callLater(function() { root.openEditorForPrompt(promptId) })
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

    function openMarkdownLibraryExportDialog() {
        exportMarkdownLibraryDialog.open()
    }

    function openMarkdownSubtreeExportDialog() {
        exportMarkdownSubtreeDialog.open()
    }

    function openMarkdownImportDialog(mode) {
        pendingMarkdownImportMode = mode
        importMarkdownFolderDialog.title = mode === "replace"
                ? qsTr("Replace Library from Markdown Folder")
                : mode === "underSelected"
                  ? qsTr("Import Markdown Folder Under Selected Prompt")
                  : qsTr("Import Markdown Folder")
        importMarkdownFolderDialog.open()
    }

    function openCommandPalette() {
        if (editPromptPopup.visible) {
            return
        }
        commandPalette.openPalette()
    }

    function openSettingsDialog() {
        settingsDialog.open()
    }

    function openRenamePromptDialog() {
        if (!PromptController.hasSelection || PromptController.trashMode) {
            return
        }
        renameTitleField.text = PromptController.selectedTitle
        renamePromptWindow.open()
    }

    function executePaletteCommand(commandId) {
        switch (commandId) {
        case "prompt.createRoot":
            root.createRootAndEdit()
            break
        case "prompt.createChild":
            root.createBranchAndEdit()
            break
        case "prompt.rename":
            root.openRenamePromptDialog()
            break
        case "prompt.move":
            Qt.callLater(function() { commandPalette.openMovePalette() })
            break
        case "prompt.moveToRoot":
            PromptController.moveSelectedPromptToRoot()
            break
        case "prompt.link":
            Qt.callLater(function() { commandPalette.openLinkPalette() })
            break
        case "prompt.copyBranch":
            Qt.callLater(function() { commandPalette.openCopyBranchPalette() })
            break
        case "prompt.copy":
            PromptController.copySelectedPromptToClipboard()
            break
        case "prompt.copyRendered":
            PromptController.copySelectedPromptWithAncestorsToClipboard()
            break
        case "prompt.copyMarkdown":
            PromptController.copySelectedPromptAsMarkdownToClipboard()
            break
        case "prompt.copyPath":
            PromptController.copySelectedPromptPathToClipboard()
            break
        case "export.promptText":
            root.openExportDialog("text")
            break
        case "export.promptMarkdown":
            root.openExportDialog("markdown")
            break
        case "export.subtreeMarkdown":
            root.openMarkdownSubtreeExportDialog()
            break
        case "export.libraryMarkdown":
            root.openMarkdownLibraryExportDialog()
            break
        case "export.database":
            root.openDatabaseExportDialog()
            break
        case "import.markdownMerge":
            root.openMarkdownImportDialog("merge")
            break
        case "import.markdownUnderSelected":
            root.openMarkdownImportDialog("underSelected")
            break
        case "import.database":
            root.openDatabaseImportDialog()
            break
        case "view.settings":
            root.openSettingsDialog()
            break
        case "view.trash":
            PromptController.showTrash()
            break
        case "view.library":
            PromptController.showLibrary()
            break
        default:
            AppCore.statusMessage = qsTr("Unknown command: %1").arg(commandId)
            break
        }
    }

    Action {
        id: openCommandPaletteAction
        text: qsTr("Command Palette…")
        shortcut: "Ctrl+K"
        enabled: !editPromptPopup.visible
        onTriggered: root.openCommandPalette()
    }

    Action {
        id: newRootPromptAction
        text: qsTr("New Root Prompt")
        shortcut: StandardKey.New
        enabled: !PromptController.trashMode
        onTriggered: root.createRootAndEdit()
    }

    Action {
        id: newBranchPromptAction
        text: qsTr("New Branch from Current")
        enabled: PromptController.hasSelection && !PromptController.trashMode
        onTriggered: root.createBranchAndEdit()
    }

    Action {
        id: editSelectedPromptAction
        text: qsTr("Edit Selected Prompt…")
        enabled: PromptController.hasSelection && !PromptController.trashMode
        onTriggered: root.openEditorForCurrentPrompt()
    }

    Action {
        id: duplicatePromptAction
        text: qsTr("Duplicate as Sibling")
        enabled: PromptController.hasSelection && !PromptController.trashMode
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
        text: qsTr("Discard Window Edits")
        enabled: editPromptPopup.visible && editPromptPopup.dirty
        onTriggered: editPromptPopup.discardLocalChanges()
    }

    Action {
        id: undoAction
        text: PromptController.undoText.length > 0 ? qsTr("Undo %1").arg(PromptController.undoText) : qsTr("Undo")
        shortcut: StandardKey.Undo
        enabled: PromptController.canUndo && !editPromptPopup.visible
        onTriggered: PromptController.undo()
    }

    Action {
        id: redoAction
        text: PromptController.redoText.length > 0 ? qsTr("Redo %1").arg(PromptController.redoText) : qsTr("Redo")
        shortcut: StandardKey.Redo
        enabled: PromptController.canRedo && !editPromptPopup.visible
        onTriggered: PromptController.redo()
    }

    Action {
        id: showLibraryAction
        text: qsTr("Show Library")
        enabled: PromptController.trashMode
        onTriggered: PromptController.showLibrary()
    }

    Action {
        id: showTrashAction
        text: qsTr("Show Trash")
        enabled: !PromptController.trashMode
        onTriggered: PromptController.showTrash()
    }

    Action {
        id: restorePromptAction
        text: qsTr("Restore Selected Prompt")
        enabled: PromptController.trashMode && PromptController.hasSelection
        onTriggered: PromptController.restorePrompt(PromptController.selectedPromptId)
    }

    Action {
        id: permanentlyDeletePromptAction
        text: qsTr("Permanently Delete Selected Prompt")
        enabled: PromptController.trashMode && PromptController.hasSelection
        onTriggered: root.requestPermanentDeletePrompt(PromptController.selectedPromptId, PromptController.selectedTitle)
    }

    Action {
        id: deletePromptAction
        text: qsTr("Delete Selected Prompt")
        shortcut: "Ctrl+Shift+Backspace"
        enabled: PromptController.hasSelection && !PromptController.trashMode && !editPromptPopup.visible
        onTriggered: root.requestDeletePrompt(PromptController.selectedPromptId, PromptController.selectedTitle)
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
        id: exportMarkdownLibraryAction
        text: qsTr("Export Library as Markdown Folder…")
        onTriggered: root.openMarkdownLibraryExportDialog()
    }

    Action {
        id: exportMarkdownSubtreeAction
        text: qsTr("Export Selected Subtree as Markdown Folder…")
        enabled: PromptController.hasSelection
        onTriggered: root.openMarkdownSubtreeExportDialog()
    }

    Action {
        id: importDatabaseAction
        text: qsTr("Import Database…")
        onTriggered: root.openDatabaseImportDialog()
    }

    Action {
        id: importMarkdownMergeAction
        text: qsTr("Import Markdown Folder (Merge)…")
        onTriggered: root.openMarkdownImportDialog("merge")
    }

    Action {
        id: importMarkdownUnderSelectedAction
        text: qsTr("Import Markdown Folder Under Selected…")
        enabled: PromptController.hasSelection
        onTriggered: root.openMarkdownImportDialog("underSelected")
    }

    Action {
        id: replaceWithMarkdownFolderAction
        text: qsTr("Replace Library from Markdown Folder…")
        onTriggered: root.openMarkdownImportDialog("replace")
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

    Shortcut {
        sequence: "Esc"
        enabled: !editPromptPopup.visible && PromptController.hasSelection
        onActivated: PromptController.clearSelection()
    }

    Shortcut {
        sequence: "Meta+K"
        enabled: !editPromptPopup.visible
        onActivated: root.openCommandPalette()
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
            MenuItem { action: exportMarkdownSubtreeAction }
            MenuItem { action: exportMarkdownLibraryAction }
            MenuItem { action: exportDatabaseAction }
            MenuSeparator {}
            MenuItem { action: importMarkdownMergeAction }
            MenuItem { action: importMarkdownUnderSelectedAction }
            MenuItem { action: replaceWithMarkdownFolderAction }
            MenuItem { action: importDatabaseAction }
            MenuSeparator {}
            MenuItem { action: quitAction }
        }

        Menu {
            title: qsTr("Edit")
            MenuItem { action: openCommandPaletteAction }
            MenuSeparator {}
            MenuItem { action: undoAction }
            MenuItem { action: redoAction }
            MenuSeparator {}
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
            MenuItem { action: showLibraryAction }
            MenuItem { action: showTrashAction }
            MenuSeparator {}
            MenuItem { action: newBranchPromptAction }
            MenuItem { action: duplicatePromptAction }
            MenuSeparator {}
            MenuItem { action: deletePromptAction }
            MenuItem { action: restorePromptAction }
            MenuItem { action: permanentlyDeletePromptAction }
        }

        Menu {
            title: qsTr("Help")
            MenuItem {
                text: qsTr("Settings")
                onTriggered: root.openSettingsDialog()
            }
            MenuItem {
                text: qsTr("Licenses")
                onTriggered: licensesDialog.open()
            }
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
            ownerWindow: root
            Layout.fillHeight: true
            Layout.preferredWidth: root.fixedNavigatorWidth
            Layout.minimumWidth: root.fixedNavigatorWidth
            Layout.maximumWidth: root.fixedNavigatorWidth
            onPromptSelected: {}
            onPromptEditRequested: root.openEditorForCurrentPrompt()
            onPromptDeleteRequested: (promptId, promptTitle) => root.requestDeletePrompt(promptId, promptTitle)
            onPromptRestoreRequested: (promptId) => PromptController.restorePrompt(promptId)
            onPromptPermanentDeleteRequested: (promptId, promptTitle) => root.requestPermanentDeletePrompt(promptId, promptTitle)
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
                            anchors.leftMargin: 8
                            anchors.topMargin: 6
                            anchors.bottomMargin: 6
                            width: 4
                            radius: 2
                            color: theme.accent
                        }
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 28
                        anchors.rightMargin: 12
                        spacing: 10

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 1

                            Label {
                                text: PromptController.hasSelection
                                      ? PromptController.selectedTitle
                                      : PromptController.trashMode ? qsTr("Trash") : qsTr("No prompt selected")
                                font.pixelSize: root.paneTitleFontSize
                                font.bold: true
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 10

                                Label {
                                    text: editPromptPopup.visible && editPromptPopup.dirty ? qsTr("Unsaved window edits") : qsTr("Ready")
                                    color: editPromptPopup.visible && editPromptPopup.dirty ? theme.accent : theme.mutedText
                                    font.pixelSize: 11
                                    font.bold: editPromptPopup.visible && editPromptPopup.dirty
                                    visible: PromptController.hasSelection
                                }

                                Label {
                                    text: PromptController.hasSelection
                                          ? PromptController.selectedPromptPath
                                          : PromptController.trashMode ? qsTr("Trash is empty") : qsTr("Select or create a prompt")
                                    color: theme.mutedText
                                    font.pixelSize: 11
                                    elide: Text.ElideMiddle
                                    Layout.fillWidth: true
                                }
                            }
                        }

                        ToolSeparator {}

                        PromoutToolButton {
                            id: commandPaletteButton
                            text: qsTr("Command")
                            iconName: "command"
                            iconColor: theme.icon
                            font.pixelSize: root.toolbarMenuFontSize
                            radius: root.compactRadius
                            visible: !root.headerSingleMenuMode
                            enabled: !editPromptPopup.visible
                            onClicked: root.openCommandPalette()
                        }

                        PromoutToolButton {
                            id: promptMenuButton
                            text: qsTr("Prompt")
                            iconName: "prompt"
                            iconColor: theme.icon
                            font.pixelSize: root.toolbarMenuFontSize
                            radius: root.compactRadius
                            visible: !root.headerSingleMenuMode
                            onClicked: promptToolbarMenu.open()

                            Menu {
                                id: promptToolbarMenu
                                y: promptMenuButton.height
                                MenuItem { action: showLibraryAction }
                                MenuItem { action: showTrashAction }
                                MenuSeparator {}
                                MenuItem { action: newRootPromptAction }
                                MenuItem { action: newBranchPromptAction }
                                MenuSeparator {}
                                MenuItem { action: editSelectedPromptAction }
                                MenuItem { action: duplicatePromptAction }
                                MenuSeparator {}
                                MenuItem { action: undoAction }
                                MenuItem { action: redoAction }
                                MenuSeparator {}
                                MenuItem { action: savePromptAction }
                                MenuItem { action: discardPromptChangesAction }
                                MenuSeparator {}
                                MenuItem { action: deletePromptAction }
                                MenuItem { action: restorePromptAction }
                                MenuItem { action: permanentlyDeletePromptAction }
                            }
                        
                        }

                        PromoutToolButton {
                            id: importMenuButton
                            text: qsTr("Import")
                            iconName: "import"
                            iconColor: theme.icon
                            font.pixelSize: root.toolbarMenuFontSize
                            radius: root.compactRadius
                            visible: !root.headerSingleMenuMode && !root.compactHeaderMenus
                            onClicked: importToolbarMenu.open()

                            Menu {
                                id: importToolbarMenu
                                y: importMenuButton.height
                                MenuItem { action: importMarkdownMergeAction }
                                MenuItem { action: importMarkdownUnderSelectedAction }
                                MenuItem { action: replaceWithMarkdownFolderAction }
                                MenuSeparator {}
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
                            visible: !root.headerSingleMenuMode && !root.compactHeaderMenus
                            onClicked: exportToolbarMenu.open()

                            Menu {
                                id: exportToolbarMenu
                                y: exportMenuButton.height
                                MenuItem { action: exportTextAction }
                                MenuItem { action: exportMarkdownAction }
                                MenuItem { action: exportMarkdownSubtreeAction }
                                MenuItem { action: exportMarkdownLibraryAction }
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
                            visible: !root.headerSingleMenuMode && !root.ultraCompactHeaderMenus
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

                        PromoutToolButton {
                            id: overflowMenuButton
                            text: qsTr("More")
                            iconName: "navigator"
                            iconColor: theme.icon
                            font.pixelSize: root.toolbarMenuFontSize
                            radius: root.compactRadius
                            visible: !root.headerSingleMenuMode && root.compactHeaderMenus
                            onClicked: overflowToolbarMenu.open()

                            Menu {
                                id: overflowToolbarMenu
                                y: overflowMenuButton.height

                                MenuItem { action: importMarkdownMergeAction }
                                MenuItem { action: importMarkdownUnderSelectedAction }
                                MenuItem { action: replaceWithMarkdownFolderAction }
                                MenuItem { action: importDatabaseAction }
                                MenuSeparator {}
                                MenuItem { action: exportTextAction }
                                MenuItem { action: exportMarkdownAction }
                                MenuItem { action: exportMarkdownSubtreeAction }
                                MenuItem { action: exportMarkdownLibraryAction }
                                MenuItem { action: exportDatabaseAction }
                                MenuSeparator {}
                                MenuItem { action: copyCurrentPromptAction }
                                MenuItem { action: copyPromptWithParentsAction }
                                MenuItem { action: copyPromptCustomAction }
                                MenuItem { action: copyPromptMarkdownAction }
                                MenuItem { action: copyPromptPathAction }
                            }
                        }

                        PromoutToolButton {
                            id: headerHamburgerButton
                            visible: root.headerSingleMenuMode
                            text: qsTr("Menu")
                            iconName: "navigator"
                            iconColor: theme.icon
                            font.pixelSize: root.toolbarMenuFontSize
                            radius: root.compactRadius
                            onClicked: headerHamburgerMenu.open()

                            Menu {
                                id: headerHamburgerMenu
                                y: headerHamburgerButton.height

                                MenuItem { action: openCommandPaletteAction }
                                MenuSeparator {}
                                MenuItem { action: showLibraryAction }
                                MenuItem { action: showTrashAction }
                                MenuItem { action: newRootPromptAction }
                                MenuItem { action: newBranchPromptAction }
                                MenuItem { action: editSelectedPromptAction }
                                MenuItem { action: duplicatePromptAction }
                                MenuItem { action: deletePromptAction }
                                MenuItem { action: restorePromptAction }
                                MenuItem { action: permanentlyDeletePromptAction }
                                MenuSeparator {}
                                MenuItem { action: importMarkdownMergeAction }
                                MenuItem { action: importMarkdownUnderSelectedAction }
                                MenuItem { action: replaceWithMarkdownFolderAction }
                                MenuItem { action: importDatabaseAction }
                                MenuSeparator {}
                                MenuItem { action: exportTextAction }
                                MenuItem { action: exportMarkdownAction }
                                MenuItem { action: exportMarkdownSubtreeAction }
                                MenuItem { action: exportMarkdownLibraryAction }
                                MenuItem { action: exportDatabaseAction }
                                MenuSeparator {}
                                MenuItem { action: copyCurrentPromptAction }
                                MenuItem { action: copyPromptWithParentsAction }
                                MenuItem { action: copyPromptCustomAction }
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
                    onPromptDeleteRequested: (promptId, promptTitle) => root.requestDeletePrompt(promptId, promptTitle)
                    onPromptRestoreRequested: (promptId) => PromptController.restorePrompt(promptId)
                    onPromptPermanentDeleteRequested: (promptId, promptTitle) => root.requestPermanentDeletePrompt(promptId, promptTitle)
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
                            text: qsTr("v%1 · DB schema v%2 · Trash %3")
                                  .arg(AppCore.appVersion)
                                  .arg(PromptController.databaseSchemaVersion)
                                  .arg(PromptController.trashCount)
                            color: theme.mutedText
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
            ownerWindow: root
            Layout.fillHeight: true
            Layout.preferredWidth: root.fixedInspectorWidth
            Layout.minimumWidth: root.fixedInspectorWidth
            Layout.maximumWidth: root.fixedInspectorWidth
        }
    }

    Shortcut {
        sequence: "Meta+Shift+Backspace"
        enabled: PromptController.hasSelection && !PromptController.trashMode && !editPromptPopup.visible
        onActivated: root.requestDeletePrompt(PromptController.selectedPromptId, PromptController.selectedTitle)
    }


    Shortcut {
        sequence: "Ctrl+Shift+Z"
        enabled: PromptController.canRedo && !editPromptPopup.visible
        onActivated: PromptController.redo()
    }

    Shortcut {
        sequence: "Meta+Shift+Z"
        enabled: PromptController.canRedo && !editPromptPopup.visible
        onActivated: PromptController.redo()
    }

    Shortcut {
        sequence: "Ctrl+Y"
        enabled: PromptController.canRedo && !editPromptPopup.visible
        onActivated: PromptController.redo()
    }

    Window {
        id: renamePromptWindow

        width: 460
        height: 178
        minimumWidth: 380
        minimumHeight: 160
        visible: false
        modality: Qt.ApplicationModal
        flags: Qt.Dialog
        transientParent: root
        color: theme.pane
        title: qsTr("Rename Prompt")

        function open() {
            visible = true
            raise()
            requestActivate()
            renameTitleField.forceActiveFocus()
            renameTitleField.selectAll()
        }

        function commitRename() {
            if (renameTitleField.text.trim().length === 0) {
                return
            }
            PromptController.saveSelectedPrompt(renameTitleField.text.trim(),
                                                PromptController.selectedBody,
                                                PromptController.selectedDescription,
                                                PromptController.selectedTags)
            close()
        }

        Rectangle {
            anchors.fill: parent
            color: theme.pane
            border.width: 1
            border.color: theme.border
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 18
            spacing: 12

            Label {
                text: qsTr("Rename Prompt")
                color: theme.text
                font.pixelSize: 17
                font.bold: true
                Layout.fillWidth: true
            }

            TextField {
                id: renameTitleField
                Layout.fillWidth: true
                selectByMouse: true
                placeholderText: qsTr("Prompt title")
                onAccepted: renamePromptWindow.commitRename()
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Item { Layout.fillWidth: true }

                Button {
                    text: qsTr("Cancel")
                    onClicked: renamePromptWindow.close()
                }

                Button {
                    id: renameSaveButton
                    text: qsTr("Rename")
                    highlighted: true
                    enabled: renameTitleField.text.trim().length > 0
                    onClicked: renamePromptWindow.commitRename()
                }
            }
        }
    }

    CommandPalette {
        id: commandPalette
        onCommandTriggered: function(commandId) { root.executePaletteCommand(commandId) }
        onPromptJumpRequested: function(promptId) { PromptController.selectPrompt(promptId) }
        onMovePromptRequested: function(promptId) {
            if (promptId.length === 0) {
                PromptController.moveSelectedPromptToRoot()
            } else {
                PromptController.moveSelectedPromptUnder(promptId)
            }
        }
        onLinkPromptRequested: function(promptId) { PromptController.linkSelectedPromptBranchUnder(promptId) }
        onCopyBranchRequested: function(promptId) { PromptController.copySelectedPromptBranchUnder(promptId) }
    }

    CustomCopyDialog {
        id: customCopyDialog
        ownerWindow: root
    }

    PromptEditPopup {
        id: editPromptPopup
        ownerWindow: root
        onDirtyChanged: root.promptDirty = dirty
        onVisibleChanged: if (!visible) root.promptDirty = false
        onSaved: root.promptDirty = false
    }

    FileDialog {
        id: exportFileDialog
        fileMode: FileDialog.SaveFile
        onAccepted: PromptController.exportSelectedPromptToFile(selectedFile, root.pendingExportFormat)
    }

    FolderDialog {
        id: exportMarkdownLibraryDialog
        title: qsTr("Export Markdown Workspace")
        onAccepted: PromptController.exportMarkdownLibraryToFolder(selectedFolder)
    }

    FolderDialog {
        id: exportMarkdownSubtreeDialog
        title: qsTr("Export Selected Subtree as Markdown Workspace")
        onAccepted: PromptController.exportSelectedSubtreeToMarkdownFolder(selectedFolder)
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

    PromoutMessageWindow {
        id: confirmImportDatabaseDialog
        ownerWindow: root
        title: qsTr("Replace Current Database?")
        messageText: qsTr("Importing a Promout database replaces the current local database file. Export a backup first if needed.")
        acceptText: qsTr("Replace")
        rejectText: qsTr("Cancel")
        onAccepted: PromptController.importDatabaseFromFile(root.pendingImportDatabaseUrl)
    }

    FolderDialog {
        id: importMarkdownFolderDialog
        onAccepted: {
            root.pendingImportMarkdownFolderUrl = selectedFolder
            if (root.pendingMarkdownImportMode === "replace") {
                confirmReplaceMarkdownDialog.open()
            } else if (root.pendingMarkdownImportMode === "underSelected") {
                PromptController.importMarkdownFolderUnderSelected(selectedFolder)
            } else {
                PromptController.importMarkdownFolderMerge(selectedFolder)
            }
        }
    }

    PromoutMessageWindow {
        id: confirmReplaceMarkdownDialog
        ownerWindow: root
        title: qsTr("Replace Library from Markdown Folder?")
        messageText: qsTr("This replaces the current prompt library with the selected Markdown workspace. Promout will try to create a database backup first.")
        acceptText: qsTr("Replace")
        rejectText: qsTr("Cancel")
        onAccepted: PromptController.replaceLibraryWithMarkdownFolder(root.pendingImportMarkdownFolderUrl)
    }

    PromoutMessageWindow {
        id: confirmDeletePromptDialog
        ownerWindow: root
        title: qsTr("Move Prompt to Trash?")
        messageText: qsTr("Move '%1' and its subtree (%2 prompt(s)) to Trash? You can restore it later from the Trash view.")
                     .arg(root.pendingDeletePromptTitle)
                     .arg(PromptController.subtreeCount(root.pendingDeletePromptId))
        acceptText: qsTr("Move to Trash")
        rejectText: qsTr("Cancel")
        onAccepted: PromptController.deletePrompt(root.pendingDeletePromptId)
    }

    PromoutMessageWindow {
        id: confirmPermanentDeletePromptDialog
        ownerWindow: root
        title: qsTr("Permanently Delete Prompt?")
        messageText: qsTr("Permanently delete '%1' and its subtree (%2 prompt(s)) from Trash? This cannot be undone.")
                     .arg(root.pendingPermanentDeletePromptTitle)
                     .arg(PromptController.subtreeCount(root.pendingPermanentDeletePromptId))
        acceptText: qsTr("Delete Permanently")
        rejectText: qsTr("Cancel")
        onAccepted: PromptController.permanentlyDeletePrompt(root.pendingPermanentDeletePromptId)
    }

    PromoutMessageWindow {
        id: settingsDialog
        ownerWindow: root
        title: qsTr("Settings")
        messageText: qsTr("Promout is local-first and stores its active SQLite library at:\n%1\n\nCommand palette:\n- Ctrl+K / Cmd+K opens commands and prompt jump search.\n- Type a prompt title, tag, or path to jump directly.\n\nCurrent schema: v%2\nPrompt count: %3\nTrash count: %4")
                     .arg(PromptController.databasePath)
                     .arg(PromptController.databaseSchemaVersion)
                     .arg(PromptController.promptCount)
                     .arg(PromptController.trashCount)
        showRejectButton: false
        acceptText: qsTr("OK")
    }

    PromoutMessageWindow {
        id: licensesDialog
        ownerWindow: root
        title: qsTr("Licenses")
        messageText: qsTr("Promout includes Qt libraries distributed under LGPL/GPL-compatible open-source terms.\n\nBundled documents in this distribution:\n- LICENSES/qt/QT_NOTICE.txt\n- LICENSES/qt/LGPL-3.0.txt\n- LICENSES/qt/GPL-3.0.txt\n- LGPL_SOURCE_OFFER.md\n- DISTRIBUTION_TERMS.md\n\nUpstream references:\n- Qt licensing: https://doc.qt.io/qt-6/licensing.html\n- Qt source packages: https://download.qt.io/official_releases/qt/\n\nFor binary distribution, keep these documents bundled and ensure store/EULA terms do not conflict with LGPL rights.")
        showRejectButton: false
        acceptText: qsTr("OK")
    }

    PromoutMessageWindow {
        id: aboutDialog
        ownerWindow: root
        title: qsTr("About Promout")
        messageText: qsTr("Promout is a local-first prompt management application for reusable, branching prompt assets.\n\nApplication version: %1\nDatabase schema version: %2\n\nThird-party licensing notice:\nThis application uses the Qt framework and related Qt modules licensed under GNU LGPL v3 (or compatible open-source terms from The Qt Company).\n\nLGPL rights summary:\n- You may replace or modify LGPL-covered Qt libraries used by this app.\n- Distribution of this app must not restrict reverse engineering for debugging such modifications.\n\nLicense texts:\n- GNU LGPL v3: https://www.gnu.org/licenses/lgpl-3.0.html\n- GNU GPL v3: https://www.gnu.org/licenses/gpl-3.0.html\n- Qt licensing overview: https://doc.qt.io/qt-6/licensing.html\n\nCorresponding source for Qt libraries:\n- Official Qt source packages are available from: https://download.qt.io/official_releases/qt/\n- If this app distribution includes modified Qt libraries, the distributor must provide the corresponding modified source under LGPL terms.")
                     .arg(AppCore.appVersion)
                     .arg(PromptController.databaseSchemaVersion)
        showRejectButton: false
        acceptText: qsTr("OK")
    }
}
