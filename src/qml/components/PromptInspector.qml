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

    padding: 12
    clip: true

    readonly property int titleSize: 17
    readonly property int sectionTitleSize: 13
    readonly property int bodyTextSize: 13
    property var revisionItems: []
    property var selectedRevisionDetails: ({})
    property var revisionDiffLines: []
    property var libraryGlobal: ({})
    property var popularPrompts: []
    property var treeStats: []
    property var timelineDay: []
    property var timelineWeek: []
    readonly property int maxDiffLines: 6000
    property Window ownerWindow: null

    function refreshRevisionItems() {
        revisionItems = PromptController.hasSelection ? PromptController.selectedPromptRevisions() : []
    }

    function openRevisionDetails(revisionId) {
        selectedRevisionDetails = PromptController.revisionDetails(revisionId)
        revisionDiffLines = buildApproxLineDiff(PromptController.selectedBody,
                                                selectedRevisionDetails.body ? selectedRevisionDetails.body : "")
        revisionDetailsWindow.open()
    }

    function refreshLibraryIntelligence() {
        libraryGlobal = PromptController.libraryGlobalStats()
        popularPrompts = PromptController.libraryPopularPrompts(5)
        treeStats = PromptController.libraryTreeStats()
        timelineDay = PromptController.libraryTimelineStats("day", 15)
        timelineWeek = PromptController.libraryTimelineStats("week", 15)
    }

    function maxUses(items) {
        let maxValue = 1
        for (let i = 0; i < items.length; ++i) {
            const uses = Number(items[i].uses || 0)
            if (uses > maxValue) {
                maxValue = uses
            }
        }
        return maxValue
    }

    function latestChronological(items, maxBars) {
        const count = Math.min(maxBars, items.length)
        return items.slice(0, count).reverse()
    }

    function buildApproxLineDiff(currentText, revisionText) {
        const currentLines = String(currentText || "").split(/\r?\n/)
        const revisionLines = String(revisionText || "").split(/\r?\n/)
        const rows = []
        const lookahead = 20
        let i = 0
        let j = 0

        function pushRow(leftText, rightText, leftType, rightType) {
            if (rows.length >= root.maxDiffLines) {
                return false
            }
            rows.push({
                left: leftText,
                right: rightText,
                leftType: leftType,
                rightType: rightType
            })
            return true
        }

        while (i < currentLines.length && j < revisionLines.length) {
            if (currentLines[i] === revisionLines[j]) {
                if (!pushRow(currentLines[i], revisionLines[j], "same", "same")) {
                    break
                }
                ++i
                ++j
                continue
            }

            let matched = false
            for (let offset = 1; offset <= lookahead && (j + offset) < revisionLines.length; ++offset) {
                if (currentLines[i] === revisionLines[j + offset]) {
                    for (let k = 0; k < offset; ++k) {
                        if (!pushRow("", revisionLines[j + k], "empty", "added")) {
                            matched = true
                            break
                        }
                    }
                    j += offset
                    matched = true
                    break
                }
            }
            if (matched) {
                continue
            }

            for (let offset = 1; offset <= lookahead && (i + offset) < currentLines.length; ++offset) {
                if (currentLines[i + offset] === revisionLines[j]) {
                    for (let k = 0; k < offset; ++k) {
                        if (!pushRow(currentLines[i + k], "", "deleted", "empty")) {
                            matched = true
                            break
                        }
                    }
                    i += offset
                    matched = true
                    break
                }
            }
            if (matched) {
                continue
            }

            if (!pushRow(currentLines[i], revisionLines[j], "modified", "modified")) {
                break
            }
            ++i
            ++j
        }

        while (i < currentLines.length && rows.length < root.maxDiffLines) {
            if (!pushRow(currentLines[i], "", "deleted", "empty")) {
                break
            }
            ++i
        }

        while (j < revisionLines.length && rows.length < root.maxDiffLines) {
            if (!pushRow("", revisionLines[j], "empty", "added")) {
                break
            }
            ++j
        }

        const overflow = i < currentLines.length || j < revisionLines.length
        if (overflow) {
            rows.push({
                left: qsTr("… diff truncated for performance …"),
                right: qsTr("… diff truncated for performance …"),
                leftType: "info",
                rightType: "info"
            })
        }

        return rows
    }


    background: Rectangle {
        radius: 12
        color: theme.pane
        border.width: 1
        border.color: theme.border
    }

    Component.onCompleted: {
        refreshRevisionItems()
        refreshLibraryIntelligence()
    }

    Connections {
        target: PromptController
        function onSelectedPromptChanged() {
            root.refreshRevisionItems()
            if (!PromptController.hasSelection) {
                root.refreshLibraryIntelligence()
            }
        }
        function onRevisionHistoryChanged() { root.refreshRevisionItems() }
        function onPromptCountChanged() {
            if (!PromptController.hasSelection) {
                root.refreshLibraryIntelligence()
            }
        }
        function onTrashCountChanged() {
            if (!PromptController.hasSelection) {
                root.refreshLibraryIntelligence()
            }
        }
    }

    Timer {
        interval: 4000
        running: root.visible && !PromptController.hasSelection
        repeat: true
        onTriggered: root.refreshLibraryIntelligence()
    }

    function statusValue(value) {
        return PromptController.hasSelection ? value : qsTr("—")
    }

    function countValue(value) {
        return PromptController.hasSelection ? PromptController.compactCount(value) : qsTr("—")
    }

    function byteValue(value) {
        return PromptController.hasSelection ? PromptController.compactBytes(value) : qsTr("—")
    }


    component StatRow: RowLayout {
        property string labelText: ""
        property string valueText: "—"
        property color labelColor: theme.mutedText

        Layout.fillWidth: true
        Layout.preferredWidth: 0

        Label {
            text: labelText
            color: labelColor
            elide: Text.ElideRight
            Layout.fillWidth: true
        }
        Label {
            text: valueText
            horizontalAlignment: Text.AlignRight
            font.bold: true
            Layout.preferredWidth: 76
        }
    }

    ScrollView {
        id: inspectorScroll
        anchors.fill: parent
        clip: true
        contentWidth: availableWidth
        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
        ScrollBar.vertical.policy: ScrollBar.AsNeeded

        ColumnLayout {
            width: inspectorScroll.availableWidth
            spacing: 12

            ColumnLayout {
                Layout.fillWidth: true
                Layout.preferredWidth: 0
                spacing: 2

                RowLayout {
                    Layout.fillWidth: true
                    Layout.preferredWidth: 0
                    spacing: 8

                    PromoutIcon {
                        Layout.preferredWidth: 19
                        Layout.preferredHeight: 19
                        name: "inspector"
                        color: theme.icon
                        strokeWidth: 1.8
                    }

                    Label {
                        text: qsTr("Prompt Inspector")
                        font.pixelSize: root.titleSize
                        font.bold: true
                        Layout.fillWidth: true
                        Layout.preferredWidth: 0
                    }
                }

                Label {
                    text: PromptController.hasSelection ? PromptController.selectedTitle : qsTr("No prompt selected")
                    color: theme.mutedText
                    wrapMode: Text.WordWrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                    clip: true
                    Layout.fillWidth: true
                    Layout.preferredWidth: 0
                }
            }

            Frame {
                visible: !PromptController.hasSelection
                Layout.fillWidth: true
                Layout.preferredWidth: 0
                padding: 12
                clip: true

                background: Rectangle {
                    radius: 12
                    color: theme.card
                    border.width: 1
                    border.color: theme.border
                }

                ColumnLayout {
                    anchors.fill: parent
                    spacing: 8

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6

                        PromoutIcon {
                            Layout.preferredWidth: 14
                            Layout.preferredHeight: 14
                            name: "stats"
                            color: theme.icon
                            strokeWidth: 1.6
                        }

                        Label {
                            text: qsTr("Library Intelligence")
                            font.pixelSize: root.sectionTitleSize
                            font.bold: true
                            Layout.fillWidth: true
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 6
                        StatRow { labelText: qsTr("Active prompts"); valueText: PromptController.compactCount(root.libraryGlobal.promptCount || 0) }
                        StatRow { labelText: qsTr("Library chars"); valueText: PromptController.compactCount(root.libraryGlobal.totalCharacters || 0) }
                        StatRow { labelText: qsTr("Library tokens"); valueText: PromptController.compactCount(root.libraryGlobal.totalEstimatedTokens || 0) }
                        StatRow { labelText: qsTr("Total copies"); valueText: PromptController.compactCount(root.libraryGlobal.usageEventCount || 0) }
                    }

                    Rectangle { Layout.fillWidth: true; height: 1; color: theme.borderSubtle }

                    Label {
                        text: qsTr("Popular prompts")
                        color: theme.subtleText
                        font.pixelSize: 11
                        font.bold: true
                    }
                    Repeater {
                        model: root.popularPrompts
                        delegate: Item {
                            Layout.fillWidth: true
                            implicitHeight: 18

                            Text {
                                id: popularLink
                                anchors.fill: parent
                                verticalAlignment: Text.AlignVCenter
                                color: linkHover.containsMouse ? theme.accentHover : theme.accent
                                font.underline: true
                                elide: Text.ElideRight
                                text: qsTr("%1 · %2 uses").arg(modelData.title).arg(PromptController.compactCount(modelData.uses || 0))
                            }

                            MouseArea {
                                id: linkHover
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: PromptController.selectPrompt(modelData.id)
                            }
                        }
                    }
                    Label {
                        visible: root.popularPrompts.length === 0
                        text: qsTr("No usage data yet. Copy prompts to build stats.")
                        color: theme.mutedText
                        wrapMode: Text.WordWrap
                    }

                    Rectangle { Layout.fillWidth: true; height: 1; color: theme.borderSubtle }

                    Label {
                        text: qsTr("Tree breakdown")
                        color: theme.subtleText
                        font.pixelSize: 11
                        font.bold: true
                    }
                    Repeater {
                        model: root.treeStats
                        delegate: Label {
                            Layout.fillWidth: true
                            color: theme.mutedText
                            elide: Text.ElideRight
                            text: qsTr("%1 · %2 nodes · %3 uses")
                                .arg(modelData.title)
                                .arg(PromptController.compactCount(modelData.nodeCount || 0))
                                .arg(PromptController.compactCount(modelData.uses || 0))
                        }
                    }

                    Rectangle { Layout.fillWidth: true; height: 1; color: theme.borderSubtle }

                    Label {
                        visible: root.timelineDay.length > 0
                        text: qsTr("Daily usage")
                        color: theme.subtleText
                        font.pixelSize: 11
                        font.bold: true
                    }
                    RowLayout {
                        visible: root.timelineDay.length > 0
                        Layout.fillWidth: true
                        spacing: 4

                        ColumnLayout {
                            Layout.preferredWidth: 32
                            Layout.fillHeight: true
                            spacing: 0
                            Label {
                                Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                                text: PromptController.compactCount(root.maxUses(root.timelineDay))
                                font.pixelSize: 9
                                color: theme.subtleText
                            }
                            Item { Layout.fillHeight: true }
                            Label {
                                Layout.alignment: Qt.AlignLeft | Qt.AlignBottom
                                text: "0"
                                font.pixelSize: 9
                                color: theme.subtleText
                            }
                        }

                        Rectangle {
                            width: 1
                            Layout.fillHeight: true
                            color: theme.border
                        }

                        Repeater {
                            model: root.latestChronological(root.timelineDay, 15)
                            delegate: Rectangle {
                                required property var modelData
                                readonly property real maxDailyUses: root.maxUses(root.timelineDay)
                                readonly property real normalized: maxDailyUses <= 0 ? 0 : (Number(modelData.uses || 0) / maxDailyUses)
                                readonly property real barHeight: Math.max(4, normalized * 48)
                                readonly property real targetWidth: (parent.width - ((15 - 1) * 4) - 32 - 1 - 4) / 15
                                width: Math.max(10, Math.min(24, Math.floor(targetWidth)))
                                height: 54
                                radius: 4
                                color: "transparent"
                                border.width: 0

                                Rectangle {
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.bottom: parent.bottom
                                    height: parent.barHeight
                                    radius: 3
                                    color: theme.accentHover
                                }

                                ToolTip.visible: dailyMouse.containsMouse
                                ToolTip.text: qsTr("%1: %2 uses").arg(modelData.bucket).arg(PromptController.compactCount(modelData.uses || 0))
                                MouseArea {
                                    id: dailyMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                }
                            }
                        }
                    }

                    Rectangle { visible: root.timelineDay.length > 0; Layout.fillWidth: true; height: 1; color: theme.borderSubtle }

                    Label {
                        text: qsTr("Weekly usage")
                        color: theme.subtleText
                        font.pixelSize: 11
                        font.bold: true
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 4

                        ColumnLayout {
                            Layout.preferredWidth: 32
                            Layout.fillHeight: true
                            spacing: 0
                            Label {
                                Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                                text: PromptController.compactCount(root.maxUses(root.timelineWeek))
                                font.pixelSize: 9
                                color: theme.subtleText
                            }
                            Item { Layout.fillHeight: true }
                            Label {
                                Layout.alignment: Qt.AlignLeft | Qt.AlignBottom
                                text: "0"
                                font.pixelSize: 9
                                color: theme.subtleText
                            }
                        }

                        Rectangle {
                            width: 1
                            Layout.fillHeight: true
                            color: theme.border
                        }

                        Repeater {
                            model: root.latestChronological(root.timelineWeek, 15)
                            delegate: Rectangle {
                                required property var modelData
                                readonly property real maxWeeklyUses: root.maxUses(root.timelineWeek)
                                readonly property real normalized: maxWeeklyUses <= 0 ? 0 : (Number(modelData.uses || 0) / maxWeeklyUses)
                                readonly property real barHeight: Math.max(6, normalized * 64)
                                readonly property real targetWidth: (parent.width - ((15 - 1) * 4) - 32 - 1 - 4) / 15
                                width: Math.max(10, Math.min(24, Math.floor(targetWidth)))
                                height: 70
                                radius: 4
                                color: "transparent"
                                border.width: 0

                                Rectangle {
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.bottom: parent.bottom
                                    height: parent.barHeight
                                    radius: 3
                                    color: theme.accentHover
                                }

                                ToolTip.visible: weeklyMouse.containsMouse
                                ToolTip.text: qsTr("%1: %2 uses").arg(modelData.bucket).arg(PromptController.compactCount(modelData.uses || 0))
                                MouseArea {
                                    id: weeklyMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                }
                            }
                        }
                    }
                }
            }

            Frame {
                visible: PromptController.hasSelection
                Layout.fillWidth: true
                Layout.preferredWidth: 0
                padding: 12
                clip: true

                background: Rectangle {
                    radius: 12
                    color: theme.card
                    border.width: 1
                    border.color: theme.border
                }

                ColumnLayout {
                    anchors.fill: parent
                    spacing: 9

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6

                        PromoutIcon {
                            Layout.preferredWidth: 14
                            Layout.preferredHeight: 14
                            name: "stats"
                            color: theme.icon
                            strokeWidth: 1.6
                        }

                        Label {
                            text: qsTr("Text Status")
                            font.pixelSize: root.sectionTitleSize
                            font.bold: true
                            Layout.fillWidth: true
                        }
                    }

                    Label {
                        text: qsTr("Current prompt")
                        color: theme.subtleText
                        font.pixelSize: 11
                        font.bold: true
                        Layout.fillWidth: true
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.preferredWidth: 0
                        spacing: 7

                        StatRow { labelColor: theme.mutedText; labelText: qsTr("Characters"); valueText: root.countValue(PromptController.selectedCharacterCount) }
                        StatRow { labelColor: theme.mutedText; labelText: qsTr("Words"); valueText: root.countValue(PromptController.selectedWordCount) }
                        StatRow { labelColor: theme.mutedText; labelText: qsTr("Est. tokens"); valueText: root.countValue(PromptController.selectedEstimatedTokenCount) }
                        StatRow { labelColor: theme.mutedText; labelText: qsTr("UTF-8 bytes"); valueText: root.byteValue(PromptController.selectedTextSizeBytes) }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        height: 1
                        color: theme.borderSubtle
                    }

                    Label {
                        text: qsTr("Root-to-current chain")
                        color: theme.subtleText
                        font.pixelSize: 11
                        font.bold: true
                        Layout.fillWidth: true
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.preferredWidth: 0
                        spacing: 7

                        StatRow { labelColor: theme.mutedText; labelText: qsTr("Characters"); valueText: root.countValue(PromptController.selectedChainCharacterCount) }
                        StatRow { labelColor: theme.mutedText; labelText: qsTr("Words"); valueText: root.countValue(PromptController.selectedChainWordCount) }
                        StatRow { labelColor: theme.mutedText; labelText: qsTr("Est. tokens"); valueText: root.countValue(PromptController.selectedChainEstimatedTokenCount) }
                        StatRow { labelColor: theme.mutedText; labelText: qsTr("UTF-8 bytes"); valueText: root.byteValue(PromptController.selectedChainTextSizeBytes) }
                    }
                }
            }

            Frame {
                visible: PromptController.hasSelection
                Layout.fillWidth: true
                Layout.preferredWidth: 0
                padding: 12
                clip: true

                background: Rectangle {
                    radius: 12
                    color: theme.card
                    border.width: 1
                    border.color: theme.border
                }

                ColumnLayout {
                    anchors.fill: parent
                    spacing: 8

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6

                        PromoutIcon {
                            Layout.preferredWidth: 14
                            Layout.preferredHeight: 14
                            name: "link"
                            color: theme.icon
                            strokeWidth: 1.6
                        }

                        Label {
                            text: qsTr("Link Status")
                            font.pixelSize: root.sectionTitleSize
                            font.bold: true
                            Layout.fillWidth: true
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.preferredWidth: 0
                        spacing: 7

                        StatRow { labelColor: theme.mutedText; labelText: qsTr("Depth"); valueText: root.statusValue(PromptController.selectedPromptDepth) }
                        StatRow { labelColor: theme.mutedText; labelText: qsTr("Parents"); valueText: root.statusValue(PromptController.selectedParentCount) }
                        StatRow { labelColor: theme.mutedText; labelText: qsTr("Children"); valueText: root.statusValue(PromptController.selectedDirectChildCount) }
                        StatRow { labelColor: theme.mutedText; labelText: qsTr("Tree neighbors"); valueText: root.statusValue(PromptController.selectedNeighborCount) }
                        StatRow {
                            labelColor: theme.mutedText
                            labelText: qsTr("Type")
                            valueText: !PromptController.hasSelection
                                       ? qsTr("—")
                                       : PromptController.selectedIsLinkedPrompt
                                         ? (PromptController.selectedLinkBroken ? qsTr("Broken ref") : qsTr("Reference"))
                                         : qsTr("Original")
                        }
                        StatRow {
                            labelColor: theme.mutedText
                            labelText: qsTr("Original")
                            valueText: PromptController.selectedIsLinkedPrompt
                                       ? (PromptController.selectedLinkTargetTitle.length > 0 ? PromptController.selectedLinkTargetTitle : qsTr("Missing"))
                                       : qsTr("—")
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            visible: PromptController.selectedIsLinkedPrompt
                            spacing: 6

                            Button {
                                Layout.fillWidth: true
                                text: qsTr("Open Original")
                                enabled: !PromptController.selectedLinkBroken
                                onClicked: PromptController.openOriginalOfSelectedLink()
                            }

                            Button {
                                Layout.fillWidth: true
                                text: qsTr("Unlink")
                                enabled: !PromptController.selectedLinkBroken
                                onClicked: PromptController.unlinkSelectedPrompt()
                            }
                        }
                    }
                }
            }

            Frame {
                visible: PromptController.hasSelection && root.revisionItems.length > 0
                Layout.fillWidth: true
                Layout.preferredWidth: 0
                Layout.preferredHeight: 214
                padding: 12
                clip: true

                background: Rectangle {
                    radius: 12
                    color: theme.card
                    border.width: 1
                    border.color: theme.border
                }

                ColumnLayout {
                    anchors.fill: parent
                    spacing: 8

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6

                        PromoutIcon {
                            Layout.preferredWidth: 14
                            Layout.preferredHeight: 14
                            name: "history"
                            color: theme.icon
                            strokeWidth: 1.6
                        }

                        Label {
                            text: qsTr("Revision History")
                            font.pixelSize: root.sectionTitleSize
                            font.bold: true
                            Layout.fillWidth: true
                        }

                        Label {
                            text: PromptController.hasSelection ? PromptController.compactCount(root.revisionItems.length) : qsTr("—")
                            color: theme.mutedText
                            font.pixelSize: 11
                        }
                    }

                    ListView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        spacing: 6
                        model: root.revisionItems

                        delegate: Rectangle {
                            width: ListView.view.width
                            height: 58
                            radius: 10
                            color: theme.field
                            border.width: 1
                            border.color: theme.borderSubtle

                            RowLayout {
                                anchors.fill: parent
                                anchors.margins: 8
                                spacing: 8

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2

                                    Label {
                                        text: modelData.changeSummary.length > 0 ? modelData.changeSummary : qsTr("Saved previous state")
                                        font.pixelSize: 12
                                        font.bold: true
                                        color: theme.text
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }

                                    Label {
                                        text: modelData.createdAt
                                        font.pixelSize: 10
                                        color: theme.subtleText
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }

                                    Label {
                                        text: modelData.title
                                        font.pixelSize: 10
                                        color: theme.mutedText
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }
                                }

                                Button {
                                    text: qsTr("View")
                                    implicitHeight: 28
                                    onClicked: root.openRevisionDetails(modelData.id)
                                }
                            }
                        }
                    }
                }
            }

            Frame {
                visible: PromptController.hasSelection
                Layout.fillWidth: true
                Layout.preferredWidth: 0
                Layout.preferredHeight: 138
                padding: 12
                clip: true

                background: Rectangle {
                    radius: 12
                    color: theme.card
                    border.width: 1
                    border.color: theme.border
                }

                ColumnLayout {
                    anchors.fill: parent
                    spacing: 8

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6

                        PromoutIcon {
                            Layout.preferredWidth: 14
                            Layout.preferredHeight: 14
                            name: "path"
                            color: theme.icon
                            strokeWidth: 1.6
                        }

                        Label {
                            text: qsTr("Prompt Path")
                            font.pixelSize: root.sectionTitleSize
                            font.bold: true
                            Layout.fillWidth: true
                            Layout.preferredWidth: 0
                        }
                    }

                    Label {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.preferredWidth: 0
                        text: PromptController.hasSelection ? PromptController.selectedPromptPath : qsTr("No prompt selected")
                        color: theme.mutedText
                        wrapMode: Text.WordWrap
                        maximumLineCount: 5
                        clip: true
                    }
                }
            }

            Item {
                Layout.fillHeight: true
            }
        }
    }

    Window {
        id: revisionDetailsWindow

        title: qsTr("Revision Details")
        visible: false
        width: 820
        height: 600
        minimumWidth: 680
        minimumHeight: 460
        modality: Qt.ApplicationModal
        flags: Qt.Dialog
        transientParent: root.ownerWindow
        color: theme.pane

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

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 14
            spacing: 10

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    Label {
                        text: revisionDetailsWindow.title
                        color: theme.text
                        font.pixelSize: 17
                        font.bold: true
                        Layout.fillWidth: true
                    }

                    Label {
                        text: root.selectedRevisionDetails.createdAt
                              ? qsTr("Saved at %1 · %2").arg(root.selectedRevisionDetails.createdAt).arg(root.selectedRevisionDetails.changeSummary)
                              : qsTr("No revision selected")
                        color: theme.mutedText
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }
                }

                Button {
                    text: qsTr("Close")
                    onClicked: revisionDetailsWindow.close()
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 10

                Frame {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    padding: 8
                    background: Rectangle {
                        radius: 10
                        color: theme.card
                        border.width: 1
                        border.color: theme.borderSubtle
                    }

                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 6

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            Label {
                                text: qsTr("Current")
                                font.bold: true
                                color: theme.text
                                Layout.fillWidth: true
                            }

                            Label {
                                text: qsTr("Revision")
                                font.bold: true
                                color: theme.text
                                Layout.fillWidth: true
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            radius: 8
                            color: theme.field
                            border.width: 1
                            border.color: theme.borderSubtle

                            ListView {
                                anchors.fill: parent
                                anchors.margins: 4
                                clip: true
                                model: root.revisionDiffLines
                                spacing: 0

                                delegate: RowLayout {
                                    required property var modelData
                                    width: ListView.view.width
                                    height: 22
                                    spacing: 8

                                    Rectangle {
                                        Layout.fillWidth: true
                                        Layout.fillHeight: true
                                        radius: 4
                                        color: {
                                            if (modelData.leftType === "added") return Qt.rgba(theme.success.r, theme.success.g, theme.success.b, theme.dark ? 0.34 : 0.22)
                                            if (modelData.leftType === "deleted") return Qt.rgba(theme.warning.r, theme.warning.g, theme.warning.b, theme.dark ? 0.32 : 0.20)
                                            if (modelData.leftType === "modified") return Qt.rgba(theme.accentHover.r, theme.accentHover.g, theme.accentHover.b, theme.dark ? 0.30 : 0.20)
                                            if (modelData.leftType === "info") return theme.hover
                                            return "transparent"
                                        }

                                        Label {
                                            anchors.fill: parent
                                            anchors.leftMargin: 6
                                            anchors.rightMargin: 6
                                            verticalAlignment: Text.AlignVCenter
                                            text: modelData.left
                                            color: theme.text
                                            elide: Text.ElideRight
                                            font.family: "monospace"
                                            font.pixelSize: 12
                                        }
                                    }

                                    Rectangle {
                                        Layout.fillWidth: true
                                        Layout.fillHeight: true
                                        radius: 4
                                        color: {
                                            if (modelData.rightType === "added") return Qt.rgba(theme.success.r, theme.success.g, theme.success.b, theme.dark ? 0.34 : 0.22)
                                            if (modelData.rightType === "deleted") return Qt.rgba(theme.warning.r, theme.warning.g, theme.warning.b, theme.dark ? 0.32 : 0.20)
                                            if (modelData.rightType === "modified") return Qt.rgba(theme.accentHover.r, theme.accentHover.g, theme.accentHover.b, theme.dark ? 0.30 : 0.20)
                                            if (modelData.rightType === "info") return theme.hover
                                            return "transparent"
                                        }

                                        Label {
                                            anchors.fill: parent
                                            anchors.leftMargin: 6
                                            anchors.rightMargin: 6
                                            verticalAlignment: Text.AlignVCenter
                                            text: modelData.right
                                            color: theme.text
                                            elide: Text.ElideRight
                                            font.family: "monospace"
                                            font.pixelSize: 12
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Item { Layout.fillWidth: true }
                Button {
                    text: qsTr("Restore Revision")
                    enabled: root.selectedRevisionDetails.id !== undefined && root.selectedRevisionDetails.id.length > 0 && !PromptController.trashMode
                    onClicked: {
                        PromptController.restoreRevision(root.selectedRevisionDetails.id)
                        revisionDetailsWindow.close()
                    }
                }
            }
        }
    }

}
