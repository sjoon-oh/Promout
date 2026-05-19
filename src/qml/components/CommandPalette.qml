import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Promout.Backend 1.0

Popup {
    id: root

    PromoutTheme {
        id: theme
    }

    signal commandTriggered(string commandId)
    signal promptJumpRequested(string promptId)
    signal movePromptRequested(string promptId)
    signal linkPromptRequested(string promptId)
    signal copyBranchRequested(string promptId)

    property string mode: "default"
    property int selectedRow: 0
    property int maxResults: 40
    readonly property bool moving: mode === "move"
    readonly property bool linking: mode === "link"
    readonly property bool copyingBranch: mode === "copyBranch"
    readonly property bool targetPicking: moving || linking || copyingBranch

    parent: Overlay.overlay
    modal: true
    focus: true
    padding: 0
    width: Math.min(740, Math.max(480, parent ? parent.width - 120 : 640))
    height: Math.min(560, Math.max(320, contentColumn.implicitHeight + 2))
    x: parent ? Math.round((parent.width - width) / 2) : 0
    y: parent ? Math.max(32, Math.round(parent.height * 0.14)) : 0
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    function openPalette() {
        mode = "default"
        searchField.text = ""
        rebuildResults()
        open()
        searchField.forceActiveFocus()
    }

    function openMovePalette() {
        mode = "move"
        searchField.text = ""
        rebuildResults()
        open()
        searchField.forceActiveFocus()
    }

    function openLinkPalette() {
        mode = "link"
        searchField.text = ""
        rebuildResults()
        open()
        searchField.forceActiveFocus()
    }

    function openCopyBranchPalette() {
        mode = "copyBranch"
        searchField.text = ""
        rebuildResults()
        open()
        searchField.forceActiveFocus()
    }

    function normalize(value) {
        return String(value || "").toLowerCase().replace(/^#+/, "").trim()
    }

    function scoreText(query, title, detail, keywords) {
        const q = normalize(query)
        if (q.length === 0) {
            return 1
        }
        const titleText = normalize(title)
        const detailText = normalize(detail)
        const keywordText = normalize(keywords)
        const tokens = q.split(/\s+/).filter(function(token) { return token.length > 0 })
        let score = 0
        for (let i = 0; i < tokens.length; ++i) {
            const token = tokens[i]
            if (titleText === token) {
                score += 90
            } else if (titleText.indexOf(token) === 0) {
                score += 70
            } else if (titleText.indexOf(token) >= 0) {
                score += 45
            } else if (detailText.indexOf(token) >= 0) {
                score += 28
            } else if (keywordText.indexOf(token) >= 0) {
                score += 22
            } else {
                return 0
            }
        }
        return score
    }

    function appendResult(kind, id, title, subtitle, keywords, enabled, score) {
        resultsModel.append({
            kind: kind,
            itemId: id,
            title: title,
            subtitle: subtitle,
            keywords: keywords,
            itemEnabled: enabled,
            score: score
        })
    }

    function rebuildResults() {
        const query = searchField.text
        const rows = []

        function addRow(kind, id, title, subtitle, keywords, enabled, score) {
            rows.push({
                kind: kind,
                itemId: id,
                title: title,
                subtitle: subtitle,
                keywords: keywords,
                itemEnabled: enabled,
                score: score
            })
        }

        if (targetPicking) {
            if (moving) {
                const rootScore = scoreText(query, qsTr("Move to Root"), qsTr("Promote selected prompt to top level"), qsTr("root parent move"))
                if (rootScore > 0) {
                    addRow("moveRoot", "", qsTr("Move to Root"), qsTr("Promote selected prompt to the root level"), qsTr("root parent move"), PromptController.hasSelection, rootScore + 4)
                }
            }

            const prompts = PromptController.promptPaletteItems()
            for (let i = 0; i < prompts.length; ++i) {
                const prompt = prompts[i]
                if (prompt.id === PromptController.selectedPromptId) {
                    continue
                }
                const detail = String(prompt.path || "") + " " + String(prompt.tags || "") + " " + String(prompt.description || "")
                const score = scoreText(query, prompt.title, detail, prompt.tags)
                if (score <= 0) {
                    continue
                }
                if (moving) {
                    addRow("moveTarget", prompt.id, qsTr("Move under: %1").arg(prompt.title), prompt.path, prompt.tags, true, score)
                } else if (linking) {
                    addRow("linkTarget", prompt.id, qsTr("Link under: %1").arg(prompt.title), prompt.path, prompt.tags, true, score)
                } else {
                    addRow("copyTarget", prompt.id, qsTr("Copy branch under: %1").arg(prompt.title), prompt.path, prompt.tags, true, score)
                }
            }
        } else {
            const commands = PromptController.commandPaletteCommands()
            for (let i = 0; i < commands.length; ++i) {
                const command = commands[i]
                const detail = String(command.category || "") + " " + String(command.keywords || "")
                const score = scoreText(query, command.title, detail, command.keywords)
                if (score <= 0) {
                    continue
                }
                addRow("command", command.id, command.title, command.category, command.keywords, command.enabled, score + 2)
            }

            const prompts = PromptController.promptPaletteItems()
            for (let i = 0; i < prompts.length; ++i) {
                const prompt = prompts[i]
                const detail = String(prompt.path || "") + " " + String(prompt.tags || "") + " " + String(prompt.description || "") + " " + String(prompt.body || "")
                const score = scoreText(query, prompt.title, detail, prompt.tags)
                if (score <= 0) {
                    continue
                }
                const tags = String(prompt.tags || "").length > 0 ? " · #" + String(prompt.tags).split(",").join(" #") : ""
                addRow("prompt", prompt.id, prompt.title, qsTr("Jump to prompt · %1%2").arg(prompt.path).arg(tags), prompt.tags, true, score)
            }
        }

        rows.sort(function(a, b) {
            if (a.itemEnabled !== b.itemEnabled) {
                return a.itemEnabled ? -1 : 1
            }
            if (b.score !== a.score) {
                return b.score - a.score
            }
            return String(a.title).localeCompare(String(b.title))
        })

        resultsModel.clear()
        const count = Math.min(rows.length, maxResults)
        for (let i = 0; i < count; ++i) {
            resultsModel.append(rows[i])
        }
        selectedRow = resultsModel.count > 0 ? Math.max(0, Math.min(selectedRow, resultsModel.count - 1)) : -1
        resultList.currentIndex = selectedRow
    }

    function activateCurrent() {
        if (resultsModel.count === 0 || selectedRow < 0 || selectedRow >= resultsModel.count) {
            return
        }
        const item = resultsModel.get(selectedRow)
        if (!item.itemEnabled) {
            return
        }
        if (item.kind === "command") {
            close()
            root.commandTriggered(item.itemId)
        } else if (item.kind === "prompt") {
            close()
            root.promptJumpRequested(item.itemId)
        } else if (item.kind === "moveRoot") {
            close()
            root.movePromptRequested("")
        } else if (item.kind === "moveTarget") {
            close()
            root.movePromptRequested(item.itemId)
        } else if (item.kind === "linkTarget") {
            close()
            root.linkPromptRequested(item.itemId)
        } else if (item.kind === "copyTarget") {
            close()
            root.copyBranchRequested(item.itemId)
        }
    }

    onOpened: rebuildResults()

    Connections {
        target: PromptController
        function onSelectedPromptChanged() { if (root.visible) root.rebuildResults() }
        function onTrashModeChanged() { if (root.visible) root.rebuildResults() }
        function onPromptCountChanged() { if (root.visible) root.rebuildResults() }
        function onTagsChanged() { if (root.visible) root.rebuildResults() }
    }

    Connections {
        target: PromptGraphModel
        function onModelReset() { if (root.visible) root.rebuildResults() }
    }

    ListModel {
        id: resultsModel
    }

    background: Rectangle {
        radius: 18
        color: theme.pane
        border.width: 1
        border.color: theme.border
    }

    contentItem: ColumnLayout {
        id: contentColumn
        width: root.width
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 14
            spacing: 10

            PromoutIcon {
                Layout.preferredWidth: 20
                Layout.preferredHeight: 20
                name: root.targetPicking ? (root.linking ? "link" : "move") : "search"
                color: theme.icon
                strokeWidth: 1.8
            }

            TextField {
                id: searchField
                Layout.fillWidth: true
                placeholderText: root.moving
                                 ? qsTr("Move selected prompt under…")
                                 : root.linking
                                   ? qsTr("Create reference under…")
                                   : root.copyingBranch
                                     ? qsTr("Copy branch under…")
                                     : qsTr("Search commands and prompts…")
                selectByMouse: true
                font.pixelSize: 17
                background: Rectangle {
                    radius: 10
                    color: theme.field
                    border.width: 1
                    border.color: searchField.activeFocus ? theme.accent : theme.borderSubtle
                }
                onTextChanged: root.rebuildResults()

                Keys.onPressed: function(event) {
                    if (event.key === Qt.Key_Down) {
                        root.selectedRow = Math.min(resultsModel.count - 1, root.selectedRow + 1)
                        resultList.currentIndex = root.selectedRow
                        event.accepted = true
                    } else if (event.key === Qt.Key_Up) {
                        root.selectedRow = Math.max(0, root.selectedRow - 1)
                        resultList.currentIndex = root.selectedRow
                        event.accepted = true
                    } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                        root.activateCurrent()
                        event.accepted = true
                    } else if (event.key === Qt.Key_Escape) {
                        root.close()
                        event.accepted = true
                    }
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            height: 1
            color: theme.borderSubtle
        }

        ListView {
            id: resultList
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(420, Math.max(96, resultsModel.count * 58))
            clip: true
            model: resultsModel
            currentIndex: root.selectedRow
            boundsBehavior: Flickable.StopAtBounds

            delegate: ItemDelegate {
                id: rowDelegate
                width: resultList.width
                height: 58
                enabled: model.itemEnabled
                hoverEnabled: true
                highlighted: ListView.isCurrentItem
                opacity: model.itemEnabled ? 1.0 : 0.45

                onClicked: {
                    root.selectedRow = index
                    resultList.currentIndex = index
                    root.activateCurrent()
                }

                background: Rectangle {
                    color: rowDelegate.highlighted || rowDelegate.hovered ? theme.hover : "transparent"
                }

                contentItem: RowLayout {
                    spacing: 10

                    Rectangle {
                        Layout.leftMargin: 14
                        Layout.preferredWidth: 32
                        Layout.preferredHeight: 32
                        radius: 10
                        color: model.kind === "prompt" ? theme.searchMatch : theme.cardAlt
                        border.width: 1
                        border.color: theme.borderSubtle

                        PromoutIcon {
                            anchors.centerIn: parent
                            width: 16
                            height: 16
                            name: model.kind === "prompt" ? "prompt" : model.kind.indexOf("move") === 0 ? "move" : model.kind.indexOf("link") === 0 ? "link" : "command"
                            color: theme.icon
                            strokeWidth: 1.8
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2

                        Label {
                            Layout.fillWidth: true
                            text: model.title
                            color: theme.text
                            font.pixelSize: 14
                            font.bold: true
                            elide: Text.ElideRight
                        }

                        Label {
                            Layout.fillWidth: true
                            text: model.itemEnabled ? model.subtitle : qsTr("Unavailable in the current context")
                            color: theme.mutedText
                            font.pixelSize: 11
                            elide: Text.ElideMiddle
                        }
                    }
                }
            }

            ScrollBar.vertical: ScrollBar { }
        }

        Label {
            Layout.fillWidth: true
            visible: resultsModel.count === 0
            text: root.moving ? qsTr("No possible move target found.") : root.targetPicking ? qsTr("No possible target found.") : qsTr("No command or prompt found.")
            color: theme.mutedText
            horizontalAlignment: Text.AlignHCenter
            padding: 20
        }

        Rectangle {
            Layout.fillWidth: true
            height: 1
            color: theme.borderSubtle
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 12
            spacing: 8

            Label {
                Layout.fillWidth: true
                text: root.targetPicking
                      ? qsTr("Enter chooses target · Esc cancels")
                      : qsTr("Enter runs · ↑/↓ selects · type title, tag, path, or command")
                color: theme.subtleText
                font.pixelSize: 11
            }

            Button {
                text: qsTr("Close")
                onClicked: root.close()
            }
        }
    }
}
