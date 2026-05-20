import QtQuick
import QtQuick.Controls
import Promout.Backend 1.0

Pane {
    id: root

    PromoutTheme {
        id: theme
    }

    padding: 0

    signal promptOpened()
    signal editCurrentRequested()
    signal promptDeleteRequested(string promptId, string promptTitle)
    signal promptRestoreRequested(string promptId)
    signal promptPermanentDeleteRequested(string promptId, string promptTitle)

    property real zoom: 1.0
    readonly property real minimumZoom: 0.55
    readonly property real maximumZoom: 1.8

    function clampZoom(value) {
        return Math.max(root.minimumZoom, Math.min(root.maximumZoom, value))
    }

    function captureGhostCards() {
        if (!nodeRepeater || nodeRepeater.count === 0) {
            return
        }

        ghostCardModel.clear()
        for (let i = 0; i < nodeRepeater.count; ++i) {
            const card = nodeRepeater.itemAt(i)
            if (!card || card.opacity <= 0) {
                continue
            }
            ghostCardModel.append({
                title: card.title,
                tagsDisplay: card.tagsDisplay,
                nodeX: card.x,
                nodeY: card.y,
                selected: card.isSelected,
                matched: card.matchesSearch
            })
            if (ghostCardModel.count >= 80) {
                break
            }
        }
        ghostCleanupTimer.restart()
    }

    function liveEndpoint(nodeId, fallbackX, fallbackY, sourceSide) {
        return { x: fallbackX, y: fallbackY }
    }

    function queueEdgeRepaint() {
        if (!edgeRepaintTimer.running) {
            edgeRepaintTimer.start()
        }
    }

    clip: true

    background: Item {}


    Pane {
        anchors.fill: parent
        padding: 0
        clip: true

        background: Rectangle {
            radius: 12
            color: theme.pane
            border.width: 1
            border.color: theme.border
        }

        Flickable {
            id: flick
            visible: !PromptController.trashMode
            anchors.fill: parent
            anchors.margins: 10
            contentWidth: Math.max(width, PromptGraphModel.contentWidth * root.zoom)
            contentHeight: Math.max(height, PromptGraphModel.contentHeight * root.zoom)
            boundsBehavior: Flickable.StopAtBounds
            clip: true

            Item {
                id: canvasRoot
                width: PromptGraphModel.contentWidth
                height: PromptGraphModel.contentHeight
                scale: root.zoom
                transformOrigin: Item.TopLeft

                ListModel {
                    id: ghostCardModel
                }

                Timer {
                    id: ghostCleanupTimer
                    interval: 260
                    repeat: false
                    onTriggered: ghostCardModel.clear()
                }

                Timer {
                    id: edgeRepaintTimer
                    interval: 16
                    repeat: false
                    onTriggered: edgeCanvas.requestPaint()
                }

                MouseArea {
                    anchors.fill: parent
                    acceptedButtons: Qt.LeftButton
                    onClicked: PromptController.clearSelection()
                }

                Canvas {
                    id: edgeCanvas
                    anchors.fill: parent
                    opacity: 1

                    function repaintWithPulse() {
                        requestPaint()
                        edgePulse.restart()
                    }

                    SequentialAnimation {
                        id: edgePulse
                        alwaysRunToEnd: false
                        NumberAnimation { target: edgeCanvas; property: "opacity"; to: 0.42; duration: 55; easing.type: Easing.OutCubic }
                        NumberAnimation { target: edgeCanvas; property: "opacity"; to: 1.0; duration: 180; easing.type: Easing.OutCubic }
                    }

                    onPaint: {
                        const ctx = getContext("2d")
                        ctx.clearRect(0, 0, width, height)
                        ctx.lineCap = "round"
                        ctx.lineJoin = "round"
                        const selectedId = PromptController.selectedPromptId
                        const endpoints = ({})
                        const parentByChild = ({})
                        const selectedPathEdges = ({})

                        for (let i = 0; i < PromptGraphModel.edgeCount(); ++i) {
                            const edge = PromptGraphModel.edgeAt(i)
                            if (!edge.linkEdge) {
                                parentByChild[edge.targetId] = edge.sourceId
                            }
                        }

                        let cursor = selectedId
                        while (cursor && parentByChild[cursor]) {
                            const parentId = parentByChild[cursor]
                            selectedPathEdges[parentId + "->" + cursor] = true
                            cursor = parentId
                        }

                        for (let i = 0; i < nodeRepeater.count; ++i) {
                            const card = nodeRepeater.itemAt(i)
                            if (card) {
                                endpoints[card.nodeId] = {
                                    leftX: card.x,
                                    rightX: card.x + card.width,
                                    y: card.y + card.height / 2
                                }
                            }
                        }

                        for (let i = 0; i < PromptGraphModel.edgeCount(); ++i) {
                            const edge = PromptGraphModel.edgeAt(i)
                            const sourceEndpoint = endpoints[edge.sourceId]
                            const targetEndpoint = endpoints[edge.targetId]
                            const source = sourceEndpoint
                                    ? { x: sourceEndpoint.rightX, y: sourceEndpoint.y }
                                    : { x: edge.sourceX, y: edge.sourceY }
                            const target = targetEndpoint
                                    ? { x: targetEndpoint.leftX, y: targetEndpoint.y }
                                    : { x: edge.targetX, y: edge.targetY }
                            const isSelectedPath = !!selectedPathEdges[edge.sourceId + "->" + edge.targetId]
                            const dx = Math.max(48, Math.abs(target.x - source.x) / 2)
                            ctx.lineWidth = isSelectedPath ? 3.0 : (edge.linkEdge ? 1.7 : 2.0)
                            ctx.strokeStyle = isSelectedPath ? theme.selection : (edge.linkEdge ? theme.accent : theme.edge)
                            if (ctx.setLineDash) {
                                ctx.setLineDash(edge.linkEdge ? [7, 6] : (isSelectedPath ? [3, 4] : []))
                            }
                            ctx.beginPath()
                            ctx.moveTo(source.x, source.y)
                            ctx.bezierCurveTo(source.x + dx, source.y,
                                              target.x - dx, target.y,
                                              target.x, target.y)
                            ctx.stroke()
                        }
                        if (ctx.setLineDash) {
                            ctx.setLineDash([])
                        }
                    }

                    Connections {
                        target: PromptGraphModel
                        function onModelAboutToBeReset() {
                            root.captureGhostCards()
                        }
                        function onMapGeometryChanged() {
                            root.queueEdgeRepaint()
                            edgePulse.restart()
                        }
                        function onSelectedPromptIdChanged() {
                            root.queueEdgeRepaint()
                        }
                    }

                    Component.onCompleted: requestPaint()
                    onWidthChanged: requestPaint()
                    onHeightChanged: requestPaint()
                }

                Repeater {
                    id: ghostRepeater
                    model: ghostCardModel

                    Pane {
                        x: nodeX
                        y: nodeY
                        width: 178
                        height: 64
                        padding: 8
                        opacity: 0.58
                        scale: 1.0
                        z: 1

                        background: Rectangle {
                            radius: 12
                            color: matched ? theme.searchMatch : selected ? theme.selection : theme.card
                            border.width: selected ? 2 : 1
                            border.color: selected ? theme.selection : matched ? theme.accent : theme.border
                        }

                        Column {
                            anchors.fill: parent
                            spacing: 4

                            Label {
                                width: parent.width
                                text: title
                                color: selected ? theme.selectionText : theme.text
                                font.bold: true
                                font.pixelSize: 13
                                elide: Text.ElideRight
                                maximumLineCount: 1
                            }

                            Label {
                                width: parent.width
                                text: tagsDisplay.length > 0 ? tagsDisplay : qsTr("No tags")
                                color: selected ? theme.selectionText : theme.mutedText
                                font.pixelSize: 10
                                elide: Text.ElideRight
                                maximumLineCount: 1
                            }
                        }

                        SequentialAnimation on opacity {
                            running: true
                            NumberAnimation { to: 0.0; duration: 210; easing.type: Easing.OutCubic }
                        }

                        NumberAnimation on scale {
                            running: true
                            to: 0.88
                            duration: 210
                            easing.type: Easing.OutBack
                        }
                    }
                }

                Repeater {
                    id: nodeRepeater
                    model: PromptGraphModel

                    PromptNodeCard {
                        z: 2
                        visible: {
                            const margin = 220
                            const leftBound = flick.contentX / root.zoom - margin
                            const rightBound = (flick.contentX + flick.width) / root.zoom + margin
                            const topBound = flick.contentY / root.zoom - margin
                            const bottomBound = (flick.contentY + flick.height) / root.zoom + margin
                            const cardRight = x + width
                            const cardBottom = y + height
                            return cardRight >= leftBound && x <= rightBound && cardBottom >= topBound && y <= bottomBound
                        }
                        onXChanged: root.queueEdgeRepaint()
                        onYChanged: root.queueEdgeRepaint()
                        onClicked: promptId => PromptController.selectPrompt(promptId)
                        onDoubleClicked: promptId => {
                            PromptController.selectPrompt(promptId)
                            if (!PromptController.trashMode) {
                                root.promptOpened()
                            }
                        }
                        onEditCurrentRequested: root.editCurrentRequested()
                        onDeleteRequested: (promptId, promptTitle) => root.promptDeleteRequested(promptId, promptTitle)
                        onRestoreRequested: promptId => root.promptRestoreRequested(promptId)
                        onPermanentDeleteRequested: (promptId, promptTitle) => root.promptPermanentDeleteRequested(promptId, promptTitle)
                        onNodeMoved: (promptId, x, y) => PromptController.movePromptInOverview(promptId, x, y)
                    }
                }

                Label {
                    anchors.centerIn: parent
                    visible: PromptGraphModel.hasActiveFilter && PromptGraphModel.visiblePromptCount === 0
                    text: PromptGraphModel.hasActiveTagFilter && !PromptGraphModel.hasActiveSearch
                              ? qsTr("No prompts with this tag")
                              : qsTr("No matching prompts")
                    color: theme.mutedText
                    font.pixelSize: 14
                    padding: 10

                    background: Rectangle {
                        radius: 10
                        color: theme.card
                        border.width: 1
                        border.color: theme.border
                    }
                }
            }
        }

        MouseArea {
            visible: !PromptController.trashMode
            anchors.fill: parent
            acceptedButtons: Qt.NoButton
            onWheel: function(wheel) {
                const factor = wheel.angleDelta.y > 0 ? 1.08 : 0.92
                root.zoom = root.clampZoom(root.zoom * factor)
                wheel.accepted = true
            }
        }

        Row {
            id: overviewActionBar
            visible: !PromptController.trashMode
            anchors.left: parent.left
            anchors.bottom: parent.bottom
            anchors.margins: 14
            spacing: 6

            PromoutToolButton {
                id: newRootButton
                text: qsTr("Root")
                iconName: "plus"
                iconColor: theme.icon
                iconSize: 14
                font.pixelSize: 12
                enabled: !PromptController.trashMode
                onClicked: {
                    const promptId = PromptController.createRootPrompt()
                    if (promptId.length === 0) {
                        return
                    }
                    edgeCanvas.requestPaint()
                    root.editCurrentRequested()
                }

                background: Rectangle {
                    radius: 9
                    color: newRootButton.down || newRootButton.hovered ? theme.hover : theme.card
                    border.width: 1
                    border.color: theme.border
                }
            }

            PromoutToolButton {
                id: newBranchButton
                text: qsTr("Branch")
                iconName: "branch"
                iconColor: theme.icon
                iconSize: 14
                enabled: PromptController.hasSelection && !PromptController.trashMode
                font.pixelSize: 12
                onClicked: {
                    const promptId = PromptController.createBranchFromSelected()
                    if (promptId.length === 0) {
                        return
                    }
                    edgeCanvas.requestPaint()
                    root.editCurrentRequested()
                }

                background: Rectangle {
                    radius: 9
                    color: newBranchButton.enabled && (newBranchButton.down || newBranchButton.hovered) ? theme.hover : theme.card
                    border.width: 1
                    border.color: theme.border
                }
            }

            PromoutToolButton {
                id: autoAlignButton
                text: qsTr("Auto Align")
                iconName: "align"
                iconColor: theme.icon
                iconSize: 14
                font.pixelSize: 12
                onClicked: {
                    root.zoom = 1.0
                    flick.contentX = 0
                    flick.contentY = 0
                    PromptController.autoAlignOverview()
                    edgeCanvas.requestPaint()
                }

                background: Rectangle {
                    radius: 9
                    color: autoAlignButton.down || autoAlignButton.hovered ? theme.hover : theme.card
                    border.width: 1
                    border.color: theme.border
                }
            }
        }

        Label {
            id: zoomBadge
            visible: !PromptController.trashMode
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: 14
            height: overviewActionBar.height
            text: qsTr("Zoom %1% · drag nodes to reposition").arg(Math.round(root.zoom * 100))
            color: theme.mutedText
            font.pixelSize: 11
            verticalAlignment: Text.AlignVCenter
            leftPadding: 9
            rightPadding: 9
            topPadding: 0
            bottomPadding: 0

            background: Rectangle {
                radius: 9
                color: theme.card
                border.width: 1
                border.color: theme.border
            }
        }

        Label {
            anchors.centerIn: parent
            visible: PromptController.trashMode
            text: qsTr("Empty")
            color: theme.mutedText
            font.pixelSize: 20
            font.bold: true
        }
    }
}
