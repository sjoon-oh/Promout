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
    required property bool isLinked
    required property string linkTargetTitle
    required property bool linkBroken
    required property bool isLocked
    required property bool isHidden
    required property string parentId
    required property bool outlineVisible
    property bool multiSelected: false
    property bool useOverridePosition: false
    property real overrideX: 0
    property real overrideY: 0
    property int layoutEpoch: 0
    property int nodeDepth: 0
    property int staggerSeed: 0
    property bool cardReady: false

    property real dragStartX: 0
    property real dragStartY: 0
    property bool dragged: false
    readonly property bool animatePosition: !pointerArea.pressed

    signal clicked(string promptId)
    signal doubleClicked(string promptId)
    signal editCurrentRequested()
    signal deleteRequested(string promptId, string promptTitle)
    signal restoreRequested(string promptId)
    signal permanentDeleteRequested(string promptId, string promptTitle)
    signal nodeMoved(string promptId, int x, int y)

    x: useOverridePosition ? overrideX : nodeX
    y: useOverridePosition ? overrideY : nodeY
    width: 178
    height: 64
    padding: 8
    hoverEnabled: true
    opacity: 0
    scale: 0.82
    transformOrigin: Item.Center

    Behavior on x {
        enabled: root.animatePosition
        NumberAnimation { duration: 500; easing.type: Easing.OutBack; easing.overshoot: 1.95 }
    }

    Behavior on y {
        enabled: root.animatePosition
        NumberAnimation { duration: 520; easing.type: Easing.OutBack; easing.overshoot: 2.05 }
    }

    Behavior on opacity {
        NumberAnimation { duration: 180; easing.type: Easing.OutCubic }
    }

    SequentialAnimation {
        id: appearAnimation
        alwaysRunToEnd: true
        ParallelAnimation {
            NumberAnimation { target: root; property: "opacity"; to: 1.0; duration: 120; easing.type: Easing.OutCubic }
            NumberAnimation { target: root; property: "scale"; to: 1.1; duration: 220; easing.type: Easing.OutBack; easing.overshoot: 1.9 }
        }
        NumberAnimation { target: root; property: "scale"; to: 1.0; duration: 160; easing.type: Easing.OutCubic }
    }

    SequentialAnimation {
        id: dropBounceAnimation
        alwaysRunToEnd: true
        NumberAnimation { target: root; property: "scale"; to: 1.11; duration: 90; easing.type: Easing.OutCubic }
        NumberAnimation { target: root; property: "scale"; to: 0.95; duration: 130; easing.type: Easing.OutCubic }
        NumberAnimation { target: root; property: "scale"; to: 1.0; duration: 170; easing.type: Easing.OutBack; easing.overshoot: 1.48 }
    }

    SequentialAnimation {
        id: stateChangeAnimation
        alwaysRunToEnd: true
        ParallelAnimation {
            NumberAnimation { target: root; property: "scale"; to: 1.05; duration: 80; easing.type: Easing.OutCubic }
            NumberAnimation { target: root; property: "opacity"; to: 0.78; duration: 90; easing.type: Easing.OutCubic }
        }
        ParallelAnimation {
            NumberAnimation { target: root; property: "scale"; to: 1.0; duration: 150; easing.type: Easing.OutBack; easing.overshoot: 1.25 }
            NumberAnimation { target: root; property: "opacity"; to: 1.0; duration: 150; easing.type: Easing.OutCubic }
        }
    }

    function animateThen(actionFn) {
        stateChangeAnimation.restart()
        stateActionTimer.pending = actionFn
        stateActionTimer.restart()
    }

    Timer {
        id: stateActionTimer
        property var pending
        interval: 95
        repeat: false
        onTriggered: {
            if (pending) {
                pending()
            }
            pending = null
        }
    }

    SequentialAnimation {
        id: relayoutPulseAnimation
        alwaysRunToEnd: true
        ParallelAnimation {
            NumberAnimation { target: root; property: "opacity"; to: 0.78; duration: 70; easing.type: Easing.OutCubic }
            NumberAnimation { target: root; property: "scale"; to: 1.03; duration: 85; easing.type: Easing.OutCubic }
        }
        ParallelAnimation {
            NumberAnimation { target: root; property: "opacity"; to: 1.0; duration: 160; easing.type: Easing.OutCubic }
            NumberAnimation { target: root; property: "scale"; to: 1.0; duration: 180; easing.type: Easing.OutBack; easing.overshoot: 1.2 }
        }
    }

    Timer {
        id: relayoutStaggerTimer
        interval: 0
        repeat: false
        onTriggered: {
            if (!pointerArea.pressed) {
                relayoutPulseAnimation.restart()
            }
        }
    }

    Component.onCompleted: {
        root.cardReady = true
        appearAnimation.start()
    }
    onLayoutEpochChanged: {
        if (!root.cardReady || pointerArea.pressed) {
            return
        }
        relayoutStaggerTimer.interval = Math.min(260, Math.max(0, root.nodeDepth * 26 + (root.staggerSeed % 9) * 14))
        relayoutStaggerTimer.restart()
    }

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
                      : root.multiSelected
                        ? theme.accent
                      : root.matchesSearch
                        ? theme.accent
                        : theme.border

        Behavior on color {
            ColorAnimation { duration: 140; easing.type: Easing.OutCubic }
        }
    }

    MouseArea {
        id: pointerArea
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton
        hoverEnabled: true
        preventStealing: true
        drag.target: root.isLocked ? null : root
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
                dropBounceAnimation.restart()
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
            enabled: !root.isLocked
            onTriggered: {
                PromptController.selectPrompt(root.nodeId)
                root.editCurrentRequested()
            }
        }
        MenuItem {
            text: qsTr("Open Original")
            visible: root.isLinked && !PromptController.trashMode
            enabled: !root.linkBroken
            onTriggered: {
                PromptController.selectPrompt(root.nodeId)
                PromptController.openOriginalOfSelectedLink()
            }
        }
        MenuItem {
            text: qsTr("Unlink Reference")
            visible: root.isLinked && !PromptController.trashMode
            enabled: !root.linkBroken
            onTriggered: {
                PromptController.selectPrompt(root.nodeId)
                PromptController.unlinkSelectedPrompt()
            }
        }
        MenuSeparator {}
        MenuItem {
            text: qsTr("New Branch Here")
            visible: !PromptController.trashMode
            enabled: !root.isLocked
            onTriggered: {
                const promptId = PromptController.createBranchFromPrompt(root.nodeId)
                if (promptId.length > 0) {
                    root.editCurrentRequested()
                }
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
            text: root.isCollapsed ? qsTr("Expand Branch") : qsTr("Collapse Branch")
            visible: !PromptController.trashMode
            onTriggered: root.animateThen(function() { PromptGraphModel.toggleCollapsed(root.nodeId) })
        }
        MenuItem {
            text: qsTr("Hide from Map")
            visible: !PromptController.trashMode
            onTriggered: root.animateThen(function() { PromptGraphModel.hideNode(root.nodeId) })
        }
        MenuItem {
            text: root.isLocked ? qsTr("Unlock Position") : qsTr("Lock Position")
            visible: !PromptController.trashMode
            onTriggered: root.animateThen(function() { PromptGraphModel.toggleLockedNode(root.nodeId) })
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
            text: qsTr("Link Selected Prompt Here")
            visible: !PromptController.trashMode
            enabled: PromptController.hasSelection && PromptController.selectedPromptId !== root.nodeId
            onTriggered: PromptController.linkSelectedPromptBranchUnder(root.nodeId)
        }
        MenuItem {
            text: qsTr("Copy Branch Here")
            visible: !PromptController.trashMode
            enabled: PromptController.hasSelection && PromptController.selectedPromptId !== root.nodeId
            onTriggered: PromptController.copySelectedPromptBranchUnder(root.nodeId)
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
                name: root.isLinked ? "link" : "prompt"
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

            Label {
                visible: root.isLinked
                text: root.linkBroken ? qsTr("BROKEN") : qsTr("REF")
                color: root.isSelected ? theme.selectionText : theme.accent
                font.pixelSize: 9
                font.bold: true
                Layout.preferredWidth: implicitWidth
            }

            Label {
                visible: root.isLocked
                text: qsTr("LOCK")
                color: root.isSelected ? theme.selectionText : theme.warning
                font.pixelSize: 9
                font.bold: true
                Layout.preferredWidth: implicitWidth
            }
        }

        Label {
            text: root.linkBroken
                  ? qsTr("Broken reference")
                  : root.isLinked
                    ? qsTr("Reference to %1").arg(root.linkTargetTitle.length > 0 ? root.linkTargetTitle : qsTr("original"))
                    : (root.tagsDisplay.length > 0 ? root.tagsDisplay : qsTr("No tags"))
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
