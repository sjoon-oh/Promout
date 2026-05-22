import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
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
    property int layoutEpoch: 0
    property bool layoutInMotion: false
    property real selectedPathPulse: 0.0
    property real selectedPathEmphasis: 0.0
    property real motionBlend: 0.0
    property real targetZoom: 1.0
    property real targetContentX: 0
    property real targetContentY: 0
    property bool autoFitAfterLayout: true
    property bool pendingAutoFit: false
    property bool alignmentIsManual: false
    property var selectedNodeSet: ({})
    property bool selectingBox: false
    property real selectionStartX: 0
    property real selectionStartY: 0
    property real selectionEndX: 0
    property real selectionEndY: 0
    property string nodePaneQuery: ""
    property string hiddenPaneQuery: ""
    property string mapFilterText: ""
    property string workspaceNameText: ""
    property var visibleNodeList: []
    property var hiddenNodeList: []
    property bool showNodePane: false
    property int batchSelectionCount: 0
    readonly property bool bottomSingleFabMode: width < 980
    readonly property bool compactBottomActions: width < 1080
    readonly property int actionTargetCount: batchSelectionCount > 0 ? batchSelectionCount : (PromptController.selectedPromptId.length > 0 ? 1 : 0)
    readonly property string activeAlignmentName: qsTr("Radial")
    readonly property string alignmentButtonText: alignmentIsManual ? qsTr("Manual") : activeAlignmentName
    Component.onCompleted: refreshNodePanes()

    function clearBatchSelection() {
        selectedNodeSet = ({})
        batchSelectionCount = 0
    }

    function isBatchSelected(nodeId) {
        return selectedNodeSet[nodeId] === true
    }

    function collectSelectedNodeIds() {
        const ids = []
        for (const id in selectedNodeSet) {
            if (selectedNodeSet[id]) {
                ids.push(id)
            }
        }
        return ids
    }

    function replaceBatchSelection(nextSet) {
        selectedNodeSet = nextSet
        batchSelectionCount = collectSelectedNodeIds().length
    }

    function actionTargetIds() {
        const ids = collectSelectedNodeIds()
        if (ids.length > 0) {
            return ids
        }
        if (PromptController.selectedPromptId && PromptController.selectedPromptId.length > 0) {
            return [PromptController.selectedPromptId]
        }
        return []
    }

    function allActionTargetsHidden() {
        const ids = actionTargetIds()
        if (ids.length === 0) {
            return false
        }
        const hidden = PromptGraphModel.hiddenNodeIds()
        const hiddenSet = ({})
        for (let i = 0; i < hidden.length; ++i) {
            hiddenSet[hidden[i]] = true
        }
        for (let i = 0; i < ids.length; ++i) {
            if (!hiddenSet[ids[i]]) {
                return false
            }
        }
        return true
    }

    function allActionTargetsLocked() {
        const ids = actionTargetIds()
        if (ids.length === 0) {
            return false
        }
        for (let i = 0; i < ids.length; ++i) {
            if (!PromptGraphModel.isNodeLocked(ids[i])) {
                return false
            }
        }
        return true
    }

    function pileIndexFor(nodeId, parentId) {
        let index = 0
        for (let i = 0; i < nodeRepeater.count; ++i) {
            const card = nodeRepeater.itemAt(i)
            if (!card || card.parentId !== parentId || card.outlineVisible || card.isHidden) {
                continue
            }
            if (card.nodeId === nodeId) {
                return index
            }
            index += 1
        }
        return index
    }

    function pilePosition(nodeId, parentId, outlineVisible, hidden) {
        if (outlineVisible || hidden || !parentId || parentId.length === 0) {
            return { active: false, x: 0, y: 0 }
        }
        let anchorId = parentId
        let parentCard = cardForNodeId(anchorId)
        let guard = 0
        while (parentCard && (!parentCard.outlineVisible || parentCard.isHidden) && parentCard.parentId && parentCard.parentId.length > 0 && guard < 200) {
            anchorId = parentCard.parentId
            parentCard = cardForNodeId(anchorId)
            guard += 1
        }
        if (!parentCard || !parentCard.outlineVisible || parentCard.isHidden) {
            return { active: false, x: 0, y: 0 }
        }
        const index = pileIndexFor(nodeId, anchorId)
        const dx = (index % 3) * 5
        const dy = Math.floor(index / 3) * 4
        return { active: true, x: parentCard.x + dx, y: parentCard.y + parentCard.height + 10 + dy }
    }

    function refreshNodePanes() {
        visibleNodeList = PromptGraphModel.visibleNodeItems(nodePaneQuery)
        hiddenNodeList = PromptGraphModel.hiddenNodeItems(hiddenPaneQuery)
        const visibleSet = ({})
        for (let i = 0; i < visibleNodeList.length; ++i) {
            visibleSet[visibleNodeList[i].id] = true
        }
        const kept = ({})
        let count = 0
        for (const id in selectedNodeSet) {
            if (selectedNodeSet[id] && visibleSet[id]) {
                kept[id] = true
                count += 1
            }
        }
        selectedNodeSet = kept
        batchSelectionCount = count
    }

    function applyMapFilter() {
        PromptGraphModel.mapFilterQuery = mapFilterText
    }

    function escapeHtml(value) {
        return String(value)
            .replace(/&/g, "&amp;")
            .replace(/</g, "&lt;")
            .replace(/>/g, "&gt;")
            .replace(/\"/g, "&quot;")
    }

    function inlineMarkdown(value) {
        var text = escapeHtml(value)
        text = text.replace(/`([^`]+)`/g, "<code style='font-family: monospace; background-color: " + theme.field + "; padding: 1px 3px; border-radius: 4px;'>$1</code>")
        text = text.replace(/\*\*([^*]+)\*\*/g, "<b>$1</b>")
        text = text.replace(/\*([^*]+)\*/g, "<i>$1</i>")
        return text
    }

    function promptMarkdownHtml(markdown) {
        if (!PromptController.hasSelection || markdown.length === 0) {
            return "<p style='color:" + theme.mutedText + ";'>" + qsTr("No prompt content.") + "</p>"
        }

        var lines = String(markdown).split(/\r?\n/)
        var html = []
        var inCode = false
        var inList = false
        var listType = ""
        var paragraph = []

        function flushParagraph() {
            if (paragraph.length > 0) {
                html.push("<p style='margin: 0 0 8px 0; line-height: 1.4;'>" + inlineMarkdown(paragraph.join(" ")) + "</p>")
                paragraph = []
            }
        }

        function closeList() {
            if (inList) {
                html.push(listType === "ol" ? "</ol>" : "</ul>")
                inList = false
                listType = ""
            }
        }

        for (var i = 0; i < lines.length; ++i) {
            var raw = lines[i]
            var trimmed = raw.trim()

            if (trimmed.indexOf("```") === 0) {
                flushParagraph()
                closeList()
                if (!inCode) {
                    html.push("<pre style='font-family: monospace; font-size: 12px; white-space: pre-wrap; background-color:" + theme.field + "; border: 1px solid " + theme.borderSubtle + "; border-radius: 8px; padding: 8px;'>")
                    inCode = true
                } else {
                    html.push("</pre>")
                    inCode = false
                }
                continue
            }

            if (inCode) {
                html.push(escapeHtml(raw) + "\n")
                continue
            }

            if (trimmed.length === 0) {
                flushParagraph()
                closeList()
                continue
            }

            if (trimmed.indexOf("# ") === 0) {
                flushParagraph()
                closeList()
                html.push("<p style='font-size:17px; font-weight:700; margin: 4px 0 6px 0;'>" + inlineMarkdown(trimmed.substring(2)) + "</p>")
                continue
            }
            if (trimmed.indexOf("## ") === 0) {
                flushParagraph()
                closeList()
                html.push("<p style='font-size:15px; font-weight:700; margin: 4px 0 6px 0;'>" + inlineMarkdown(trimmed.substring(3)) + "</p>")
                continue
            }
            if (trimmed.indexOf("### ") === 0) {
                flushParagraph()
                closeList()
                html.push("<p style='font-size:13px; font-weight:700; margin: 3px 0 5px 0;'>" + inlineMarkdown(trimmed.substring(4)) + "</p>")
                continue
            }

            var isBullet = (trimmed.indexOf("- ") === 0 || trimmed.indexOf("* ") === 0)
            var isOrdered = /^\d+\.\s+/.test(trimmed)
            if (isBullet || isOrdered) {
                flushParagraph()
                var nextType = isOrdered ? "ol" : "ul"
                if (!inList || listType !== nextType) {
                    closeList()
                    html.push(nextType === "ol"
                              ? "<ol style='margin: 0 0 8px 0; padding-left: 12px;'>"
                              : "<ul style='margin: 0 0 8px 0; padding-left: 12px;'>")
                    inList = true
                    listType = nextType
                }
                var itemText = isOrdered ? trimmed.replace(/^\d+\.\s+/, "") : trimmed.substring(2)
                html.push("<li style='margin-bottom: 2px;'>" + inlineMarkdown(itemText) + "</li>")
                continue
            }

            closeList()
            paragraph.push(trimmed)
        }

        flushParagraph()
        closeList()
        if (inCode) {
            html.push("</pre>")
        }

        return html.join("\n")
    }

    function clampZoom(value) {
        return Math.max(root.minimumZoom, Math.min(root.maximumZoom, value))
    }

    function markLayoutMotion() {
        root.layoutEpoch += 1
        root.layoutInMotion = true
        settleTimer.restart()
        motionBlend = 1.0
    }

    function cardForNodeId(nodeId) {
        if (!nodeRepeater) {
            return null
        }
        for (let i = 0; i < nodeRepeater.count; ++i) {
            const card = nodeRepeater.itemAt(i)
            if (card && card.nodeId === nodeId) {
                return card
            }
        }
        return null
    }

    function fitSelectionAnimated() {
        if (PromptController.trashMode) {
            return
        }
        const selectedId = PromptController.selectedPromptId
        if (!selectedId || selectedId.length === 0) {
            return
        }

        const selectedCard = cardForNodeId(selectedId)
        if (!selectedCard) {
            return
        }

        const idsToFit = ({})
        idsToFit[selectedId] = true
        for (let i = 0; i < PromptGraphModel.edgeCount(); ++i) {
            const edge = PromptGraphModel.edgeAt(i)
            if (edge.linkEdge) {
                continue
            }
            if (edge.sourceId === selectedId) {
                idsToFit[edge.targetId] = true
            } else if (edge.targetId === selectedId) {
                idsToFit[edge.sourceId] = true
            }
        }

        let minX = Number.POSITIVE_INFINITY
        let minY = Number.POSITIVE_INFINITY
        let maxX = Number.NEGATIVE_INFINITY
        let maxY = Number.NEGATIVE_INFINITY
        let found = 0
        for (const nodeId in idsToFit) {
            const card = cardForNodeId(nodeId)
            if (!card) {
                continue
            }
            minX = Math.min(minX, card.x)
            minY = Math.min(minY, card.y)
            maxX = Math.max(maxX, card.x + card.width)
            maxY = Math.max(maxY, card.y + card.height)
            found += 1
        }
        if (found === 0) {
            return
        }

        const padding = 120
        minX -= padding
        minY -= padding
        maxX += padding
        maxY += padding

        const boundsW = Math.max(1, maxX - minX)
        const boundsH = Math.max(1, maxY - minY)
        const fitZoomX = flick.width / boundsW
        const fitZoomY = flick.height / boundsH
        const fittedZoom = root.clampZoom(Math.min(fitZoomX, fitZoomY))
        root.targetZoom = fittedZoom

        const centerX = (minX + maxX) / 2
        const centerY = (minY + maxY) / 2
        root.targetContentX = Math.max(0, centerX * fittedZoom - flick.width / 2)
        root.targetContentY = Math.max(0, centerY * fittedZoom - flick.height / 2)

        fitZoomAnim.to = root.targetZoom
        fitXAnim.to = root.targetContentX
        fitYAnim.to = root.targetContentY
        fitParallel.restart()
    }

    function fitAllAnimated() {
        if (PromptController.trashMode || !nodeRepeater || nodeRepeater.count === 0) {
            return
        }

        let minX = Number.POSITIVE_INFINITY
        let minY = Number.POSITIVE_INFINITY
        let maxX = Number.NEGATIVE_INFINITY
        let maxY = Number.NEGATIVE_INFINITY
        let found = 0
        for (let i = 0; i < nodeRepeater.count; ++i) {
            const card = nodeRepeater.itemAt(i)
            if (!card) {
                continue
            }
            minX = Math.min(minX, card.x)
            minY = Math.min(minY, card.y)
            maxX = Math.max(maxX, card.x + card.width)
            maxY = Math.max(maxY, card.y + card.height)
            found += 1
        }
        if (found === 0) {
            return
        }

        const padding = 140
        minX -= padding
        minY -= padding
        maxX += padding
        maxY += padding
        const boundsW = Math.max(1, maxX - minX)
        const boundsH = Math.max(1, maxY - minY)
        const fitZoomX = flick.width / boundsW
        const fitZoomY = flick.height / boundsH
        const fittedZoom = root.clampZoom(Math.min(fitZoomX, fitZoomY))
        root.targetZoom = fittedZoom
        root.targetContentX = Math.max(0, ((minX + maxX) / 2) * fittedZoom - flick.width / 2)
        root.targetContentY = Math.max(0, ((minY + maxY) / 2) * fittedZoom - flick.height / 2)
        fitZoomAnim.to = root.targetZoom
        fitXAnim.to = root.targetContentX
        fitYAnim.to = root.targetContentY
        fitParallel.restart()
    }

    function resetDefaultViewAnimated() {
        fitZoomAnim.to = 1.0
        fitXAnim.to = 0
        fitYAnim.to = 0
        fitParallel.restart()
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
    onSelectedPathPulseChanged: queueEdgeRepaint()
    onSelectedPathEmphasisChanged: queueEdgeRepaint()
    onMotionBlendChanged: queueEdgeRepaint()
    onNodePaneQueryChanged: refreshNodePanes()
    onHiddenPaneQueryChanged: refreshNodePanes()

    Behavior on selectedPathEmphasis {
        NumberAnimation { duration: 180; easing.type: Easing.OutBack; easing.overshoot: 1.22 }
    }

    Behavior on motionBlend {
        NumberAnimation { duration: 290; easing.type: Easing.OutBack; easing.overshoot: 1.16 }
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

                Timer {
                    id: settleTimer
                    interval: 520
                    repeat: false
                    onTriggered: {
                        root.layoutInMotion = false
                        root.motionBlend = 0.0
                    }
                }

                NumberAnimation {
                    id: selectedPathPulseAnim
                    target: root
                    property: "selectedPathPulse"
                    running: PromptController.selectedPromptId.length > 0 && !PromptController.trashMode
                    loops: Animation.Infinite
                    from: 0.0
                    to: 1.0
                    duration: 900
                    easing.type: Easing.InOutQuad
                    onRunningChanged: root.queueEdgeRepaint()
                }

                ParallelAnimation {
                    id: fitParallel
                    NumberAnimation {
                        id: fitZoomAnim
                        target: root
                        property: "zoom"
                        duration: 420
                        easing.type: Easing.OutBack
                        easing.overshoot: 1.18
                    }
                    NumberAnimation {
                        id: fitXAnim
                        target: flick
                        property: "contentX"
                        duration: 430
                        easing.type: Easing.OutBack
                        easing.overshoot: 1.14
                    }
                    NumberAnimation {
                        id: fitYAnim
                        target: flick
                        property: "contentY"
                        duration: 430
                        easing.type: Easing.OutBack
                        easing.overshoot: 1.14
                    }
                }

                MouseArea {
                    anchors.fill: parent
                    acceptedButtons: Qt.LeftButton
                    onPressed: function(mouse) {
                        if ((mouse.modifiers & Qt.ShiftModifier) !== 0) {
                            root.selectingBox = true
                            root.selectionStartX = mouse.x
                            root.selectionStartY = mouse.y
                            root.selectionEndX = mouse.x
                            root.selectionEndY = mouse.y
                            mouse.accepted = true
                        }
                    }
                    onPositionChanged: function(mouse) {
                        if (!root.selectingBox) {
                            return
                        }
                        root.selectionEndX = mouse.x
                        root.selectionEndY = mouse.y
                    }
                    onReleased: function(mouse) {
                        if (!root.selectingBox) {
                            return
                        }
                        root.selectingBox = false
                        const left = Math.min(root.selectionStartX, root.selectionEndX)
                        const right = Math.max(root.selectionStartX, root.selectionEndX)
                        const top = Math.min(root.selectionStartY, root.selectionEndY)
                        const bottom = Math.max(root.selectionStartY, root.selectionEndY)
                        const next = ({})
                        for (let i = 0; i < nodeRepeater.count; ++i) {
                            const card = nodeRepeater.itemAt(i)
                            if (!card) {
                                continue
                            }
                            const centerX = card.x + card.width / 2
                            const centerY = card.y + card.height / 2
                            if (centerX >= left && centerX <= right && centerY >= top && centerY <= bottom) {
                                next[card.nodeId] = true
                            }
                        }
                        root.replaceBatchSelection(next)
                    }
                    onClicked: function(mouse) {
                        if (!root.selectingBox && (mouse.modifiers & Qt.ShiftModifier) === 0) {
                            PromptController.clearSelection()
                            root.clearBatchSelection()
                        }
                    }
                }

                Rectangle {
                    visible: root.selectingBox
                    x: Math.min(root.selectionStartX, root.selectionEndX)
                    y: Math.min(root.selectionStartY, root.selectionEndY)
                    width: Math.abs(root.selectionEndX - root.selectionStartX)
                    height: Math.abs(root.selectionEndY - root.selectionStartY)
                    color: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.16)
                    border.width: 1
                    border.color: theme.accent
                    radius: 4
                    z: 3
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
                        const pulse = 0.5 + 0.5 * Math.sin(root.selectedPathPulse * Math.PI * 2)
                        const endpoints = ({})
                        const cardById = ({})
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
                        const hasSelectedPath = Object.keys(selectedPathEdges).length > 0
                        root.selectedPathEmphasis = hasSelectedPath ? 1.0 : 0.0

                        for (let i = 0; i < nodeRepeater.count; ++i) {
                            const card = nodeRepeater.itemAt(i)
                            if (card) {
                                cardById[card.nodeId] = card
                                endpoints[card.nodeId] = {
                                    leftX: card.x,
                                    rightX: card.x + card.width,
                                    y: card.y + card.height / 2
                                }
                            }
                        }

                        function nearestVisibleAncestor(id) {
                            let cursorId = id
                            let guard = 0
                            while (cursorId && guard < 400) {
                                const card = cardById[cursorId]
                                if (!card) {
                                    return ""
                                }
                                if (!card.isHidden && card.outlineVisible) {
                                    return cursorId
                                }
                                cursorId = parentByChild[cursorId]
                                guard += 1
                            }
                            return ""
                        }

                        function directionalEdgePoint(fromCard, toCard) {
                            if (!fromCard || !toCard) {
                                return null
                            }
                            const cx = fromCard.x + fromCard.width / 2
                            const cy = fromCard.y + fromCard.height / 2
                            const tx = toCard.x + toCard.width / 2
                            const ty = toCard.y + toCard.height / 2
                            const dx = tx - cx
                            const dy = ty - cy
                            if (Math.abs(dx) >= Math.abs(dy)) {
                                return { x: dx >= 0 ? fromCard.x + fromCard.width : fromCard.x, y: cy }
                            }
                            return { x: cx, y: dy >= 0 ? fromCard.y + fromCard.height : fromCard.y }
                        }

                        for (let i = 0; i < PromptGraphModel.edgeCount(); ++i) {
                            const edge = PromptGraphModel.edgeAt(i)
                            const rawSourceCard = cardById[edge.sourceId]
                            const rawTargetCard = cardById[edge.targetId]

                            if (edge.linkEdge) {
                                if (!rawSourceCard || !rawTargetCard || rawSourceCard.isHidden || rawTargetCard.isHidden
                                        || !rawSourceCard.outlineVisible || !rawTargetCard.outlineVisible) {
                                    continue
                                }
                            } else {
                                if (!rawTargetCard || rawTargetCard.isHidden || !rawTargetCard.outlineVisible) {
                                    continue
                                }
                            }

                            const effectiveSourceId = edge.linkEdge ? edge.sourceId : nearestVisibleAncestor(edge.sourceId)
                            if (!effectiveSourceId || effectiveSourceId.length === 0) {
                                continue
                            }
                            if (!edge.linkEdge && effectiveSourceId === edge.targetId) {
                                continue
                            }

                            const sourceCard = cardById[effectiveSourceId]
                            const targetCard = cardById[edge.targetId]
                            const sourceEndpoint = endpoints[effectiveSourceId]
                            const targetEndpoint = endpoints[edge.targetId]
                            const dynamicSource = directionalEdgePoint(sourceCard, targetCard)
                            const dynamicTarget = directionalEdgePoint(targetCard, sourceCard)
                            const source = sourceEndpoint
                                    ? (dynamicSource ? dynamicSource : { x: sourceEndpoint.rightX, y: sourceEndpoint.y })
                                    : { x: edge.sourceX, y: edge.sourceY }
                            const target = targetEndpoint
                                    ? (dynamicTarget ? dynamicTarget : { x: targetEndpoint.leftX, y: targetEndpoint.y })
                                    : { x: edge.targetX, y: edge.targetY }
                            const isSelectedPath = !!selectedPathEdges[effectiveSourceId + "->" + edge.targetId]
                            const dx = Math.max(48, Math.abs(target.x - source.x) / 2)
                            const baseWidth = edge.linkEdge ? 1.7 : 2.0
                            const semanticBoost = root.layoutInMotion ? (0.4 + 0.3 * root.motionBlend) : 0.0
                            const selectedWidth = 2.4 + 1.0 * root.selectedPathEmphasis + (pulse * 0.8)
                            ctx.lineWidth = isSelectedPath ? selectedWidth : (baseWidth + semanticBoost)
                            if (isSelectedPath) {
                                const selectedAlpha = 0.68 + 0.22 * pulse
                                ctx.strokeStyle = Qt.rgba(theme.selection.r, theme.selection.g, theme.selection.b, selectedAlpha)
                            } else if (edge.linkEdge) {
                                const linkAlpha = 0.56 + 0.20 * root.motionBlend
                                ctx.strokeStyle = Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, linkAlpha)
                            } else {
                                const edgeAlpha = 0.48 + 0.14 * root.motionBlend
                                ctx.strokeStyle = Qt.rgba(theme.edge.r, theme.edge.g, theme.edge.b, edgeAlpha)
                            }
                            if (ctx.setLineDash) {
                                ctx.setLineDash(edge.linkEdge ? [7, 6] : (isSelectedPath ? [3, 4] : []))
                            }
                            ctx.beginPath()
                            ctx.moveTo(source.x, source.y)
                            ctx.bezierCurveTo(source.x + dx, source.y,
                                              target.x - dx, target.y,
                                              target.x, target.y)
                            ctx.stroke()
                            if (isSelectedPath) {
                                ctx.lineWidth = 5.2 + pulse * 1.8
                                ctx.strokeStyle = Qt.rgba(theme.selection.r, theme.selection.g, theme.selection.b, 0.14 + pulse * 0.10)
                                ctx.beginPath()
                                ctx.moveTo(source.x, source.y)
                                ctx.bezierCurveTo(source.x + dx, source.y,
                                                  target.x - dx, target.y,
                                                  target.x, target.y)
                                ctx.stroke()
                            }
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
                            root.markLayoutMotion()
                            root.queueEdgeRepaint()
                            root.refreshNodePanes()
                            edgePulse.restart()
                            if (root.pendingAutoFit && root.autoFitAfterLayout) {
                                root.pendingAutoFit = false
                                root.fitAllAnimated()
                            }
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
                        layoutEpoch: root.layoutEpoch
                        nodeDepth: depth
                        staggerSeed: index
                        multiSelected: root.isBatchSelected(nodeId)
                        property var pileInfo: root.pilePosition(nodeId, parentId, outlineVisible, isHidden)
                        useOverridePosition: pileInfo.active
                        overrideX: pileInfo.x
                        overrideY: pileInfo.y
                        visible: {
                            if (isHidden) {
                                return false
                            }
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
                            if (!PromptController.trashMode && !isLocked) {
                            root.promptOpened()
                            }
                        }
                        onEditCurrentRequested: root.editCurrentRequested()
                        onDeleteRequested: (promptId, promptTitle) => root.promptDeleteRequested(promptId, promptTitle)
                        onRestoreRequested: promptId => root.promptRestoreRequested(promptId)
                        onPermanentDeleteRequested: (promptId, promptTitle) => root.promptPermanentDeleteRequested(promptId, promptTitle)
                        onNodeMoved: (promptId, x, y) => {
                            root.alignmentIsManual = true
                            PromptController.movePromptInOverview(promptId, x, y)
                        }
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

        Connections {
            target: PromptController
            function onSelectedPromptChanged() {
                if (!PromptController.selectedPromptId || PromptController.selectedPromptId.length === 0) {
                    root.resetDefaultViewAnimated()
                } else {
                    root.fitSelectionAnimated()
                }
                root.queueEdgeRepaint()
            }
        }

        Connections {
            target: PromptGraphModel
            function onMapFilterQueryChanged() {
                root.mapFilterText = PromptGraphModel.mapFilterQuery
                root.refreshNodePanes()
            }
            function onWorkspaceNamesChanged() {
                root.refreshNodePanes()
            }
        }

        RowLayout {
            id: mapTopBar
            visible: !PromptController.trashMode
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.margins: 14
            spacing: 6

            TextField {
                id: mapFilterField
                width: 240
                Layout.alignment: Qt.AlignVCenter
                placeholderText: qsTr("Map filter: tag:, title:, path:, linked:, locked:")
                text: root.mapFilterText
                onTextChanged: root.mapFilterText = text
                onAccepted: root.applyMapFilter()
                background: Rectangle {
                    radius: 10
                    color: theme.field
                    border.width: mapFilterField.activeFocus ? 2 : 1
                    border.color: mapFilterField.activeFocus ? theme.accent : theme.borderSubtle
                }
            }

            Button {
                text: qsTr("Apply")
                Layout.alignment: Qt.AlignVCenter
                Layout.preferredHeight: mapFilterField.implicitHeight
                onClicked: root.applyMapFilter()
            }

            Button {
                text: qsTr("Clear")
                Layout.alignment: Qt.AlignVCenter
                Layout.preferredHeight: mapFilterField.implicitHeight
                onClicked: {
                    root.mapFilterText = ""
                    root.applyMapFilter()
                    root.resetDefaultViewAnimated()
                }
            }

        }

        Flow {
            id: overviewActionBar
            visible: !PromptController.trashMode
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: 14
            rightPadding: 14
            spacing: 6

            PromoutToolButton {
                id: newRootButton
                visible: !root.bottomSingleFabMode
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
                visible: !root.bottomSingleFabMode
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
                id: alignmentMenuButton
                visible: !root.bottomSingleFabMode
                text: root.alignmentButtonText
                iconName: "align"
                iconColor: theme.icon
                iconSize: 14
                font.pixelSize: 12
                onClicked: alignmentMenu.open()

                background: Rectangle {
                    radius: 9
                    color: alignmentMenuButton.down || alignmentMenuButton.hovered ? theme.hover : theme.card
                    border.width: 1
                    border.color: theme.border
                }
            }

            Menu {
                id: alignmentMenu
                y: overviewActionBar.y
                x: alignmentMenuButton.x + alignmentMenuButton.width + 8
                closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside | Popup.CloseOnReleaseOutside

                function applyLayout(action) {
                    root.alignmentIsManual = false
                    root.pendingAutoFit = root.autoFitAfterLayout
                    root.resetDefaultViewAnimated()
                    action()
                    close()
                }

                MenuItem {
                    text: qsTr("Radial")
                    onTriggered: alignmentMenu.applyLayout(function() { PromptGraphModel.layoutMode = 0 })
                }
            }

            PromoutToolButton {
                id: perfToggleButton
                visible: !root.bottomSingleFabMode
                text: PromptGraphModel.performanceMode ? qsTr("Perf On") : qsTr("Perf Off")
                iconName: "stats"
                iconColor: theme.icon
                iconSize: 14
                font.pixelSize: 12
                enabled: !PromptController.trashMode
                onClicked: {
                    PromptGraphModel.performanceMode = !PromptGraphModel.performanceMode
                    root.pendingAutoFit = root.autoFitAfterLayout
                }

                background: Rectangle {
                    radius: 9
                    color: PromptGraphModel.performanceMode ? theme.selection : (perfToggleButton.down || perfToggleButton.hovered ? theme.hover : theme.card)
                    border.width: 1
                    border.color: theme.border
                }
            }

            PromoutToolButton {
                id: batchHideButton
                visible: !root.bottomSingleFabMode && !root.compactBottomActions
                text: root.allActionTargetsHidden() ? qsTr("Unhide") : qsTr("Hide")
                iconName: "preview"
                iconColor: theme.icon
                iconSize: 14
                font.pixelSize: 12
                enabled: root.actionTargetCount > 0 && !PromptController.trashMode
                onClicked: {
                    const ids = root.actionTargetIds()
                    if (ids.length === 0) {
                        return
                    }
                    if (root.allActionTargetsHidden()) {
                        for (let i = 0; i < ids.length; ++i) {
                            PromptGraphModel.unhideNode(ids[i])
                        }
                    } else {
                        root.captureGhostCards()
                        root.markLayoutMotion()
                        PromptGraphModel.hideNodes(ids)
                    }
                    root.clearBatchSelection()
                }

                background: Rectangle {
                    radius: 9
                    color: batchHideButton.enabled && (batchHideButton.down || batchHideButton.hovered) ? theme.hover : theme.card
                    border.width: 1
                    border.color: theme.border
                }
            }

            PromoutToolButton {
                id: batchLockButton
                visible: !root.bottomSingleFabMode && !root.compactBottomActions
                text: root.allActionTargetsLocked() ? qsTr("Unlock") : qsTr("Lock")
                iconName: "link"
                iconColor: theme.icon
                iconSize: 14
                font.pixelSize: 12
                enabled: root.actionTargetCount > 0 && !PromptController.trashMode
                onClicked: {
                    const ids = root.actionTargetIds()
                    root.markLayoutMotion()
                    for (let i = 0; i < ids.length; ++i) {
                        PromptGraphModel.toggleLockedNode(ids[i])
                    }
                }

                background: Rectangle {
                    radius: 9
                    color: batchLockButton.enabled && (batchLockButton.down || batchLockButton.hovered) ? theme.hover : theme.card
                    border.width: 1
                    border.color: theme.border
                }
            }

            PromoutToolButton {
                id: nodesPaneToggleButton
                visible: !root.bottomSingleFabMode
                text: root.showNodePane ? qsTr("Nodes On") : qsTr("Nodes")
                iconName: "navigator"
                iconColor: theme.icon
                iconSize: 14
                font.pixelSize: 12
                enabled: !PromptController.trashMode
                onClicked: root.showNodePane = !root.showNodePane

                background: Rectangle {
                    radius: 9
                    color: root.showNodePane ? theme.selection : (nodesPaneToggleButton.down || nodesPaneToggleButton.hovered ? theme.hover : theme.card)
                    border.width: 1
                    border.color: theme.border
                }
            }

            PromoutToolButton {
                id: bottomMoreButton
                visible: !root.bottomSingleFabMode && root.compactBottomActions
                text: qsTr("More")
                iconName: "navigator"
                iconColor: theme.icon
                iconSize: 14
                font.pixelSize: 12
                onClicked: bottomMoreMenu.open()

                background: Rectangle {
                    radius: 9
                    color: bottomMoreButton.down || bottomMoreButton.hovered ? theme.hover : theme.card
                    border.width: 1
                    border.color: theme.border
                }
            }

            PromoutToolButton {
                id: bottomFabButton
                visible: root.bottomSingleFabMode
                text: qsTr("Actions")
                iconName: "plus"
                iconColor: theme.icon
                iconSize: 14
                font.pixelSize: 12
                onClicked: bottomFabMenu.open()

                background: Rectangle {
                    radius: 9
                    color: bottomFabButton.down || bottomFabButton.hovered ? theme.hover : theme.card
                    border.width: 1
                    border.color: theme.border
                }
            }

            Menu {
                id: bottomFabMenu
                y: overviewActionBar.y
                x: bottomFabButton.x + bottomFabButton.width + 8

                MenuItem {
                    text: qsTr("Root")
                    enabled: !PromptController.trashMode
                    onTriggered: {
                        const promptId = PromptController.createRootPrompt()
                        if (promptId.length === 0) {
                            return
                        }
                        edgeCanvas.requestPaint()
                        root.editCurrentRequested()
                    }
                }
                MenuItem {
                    text: qsTr("Branch")
                    enabled: PromptController.hasSelection && !PromptController.trashMode
                    onTriggered: {
                        const promptId = PromptController.createBranchFromSelected()
                        if (promptId.length === 0) {
                            return
                        }
                        edgeCanvas.requestPaint()
                        root.editCurrentRequested()
                    }
                }
                MenuSeparator {}
                MenuItem {
                    text: qsTr("Radial")
                    onTriggered: alignmentMenu.applyLayout(function() { PromptGraphModel.layoutMode = 0 })
                }
                MenuItem {
                    text: PromptGraphModel.performanceMode ? qsTr("Perf On") : qsTr("Perf Off")
                    onTriggered: {
                        PromptGraphModel.performanceMode = !PromptGraphModel.performanceMode
                        root.pendingAutoFit = root.autoFitAfterLayout
                    }
                }
                MenuSeparator {}
                MenuItem {
                    text: root.allActionTargetsHidden() ? qsTr("Unhide") : qsTr("Hide")
                    enabled: root.actionTargetCount > 0 && !PromptController.trashMode
                    onTriggered: {
                        const ids = root.actionTargetIds()
                        if (ids.length === 0) {
                            return
                        }
                        if (root.allActionTargetsHidden()) {
                            for (let i = 0; i < ids.length; ++i) {
                                PromptGraphModel.unhideNode(ids[i])
                            }
                        } else {
                            root.captureGhostCards()
                            root.markLayoutMotion()
                            PromptGraphModel.hideNodes(ids)
                        }
                        root.clearBatchSelection()
                    }
                }
                MenuItem {
                    text: root.allActionTargetsLocked() ? qsTr("Unlock") : qsTr("Lock")
                    enabled: root.actionTargetCount > 0 && !PromptController.trashMode
                    onTriggered: {
                        const ids = root.actionTargetIds()
                        root.markLayoutMotion()
                        for (let i = 0; i < ids.length; ++i) {
                            PromptGraphModel.toggleLockedNode(ids[i])
                        }
                    }
                }
                MenuSeparator {}
                MenuItem {
                    text: root.showNodePane ? qsTr("Nodes Off") : qsTr("Nodes On")
                    enabled: !PromptController.trashMode
                    onTriggered: root.showNodePane = !root.showNodePane
                }
            }

            Menu {
                id: bottomMoreMenu
                y: overviewActionBar.y
                x: bottomMoreButton.x + bottomMoreButton.width + 8

                MenuItem {
                    text: root.allActionTargetsHidden() ? qsTr("Unhide") : qsTr("Hide")
                    enabled: root.actionTargetCount > 0 && !PromptController.trashMode
                    onTriggered: {
                        const ids = root.actionTargetIds()
                        if (ids.length === 0) {
                            return
                        }
                        if (root.allActionTargetsHidden()) {
                            for (let i = 0; i < ids.length; ++i) {
                                PromptGraphModel.unhideNode(ids[i])
                            }
                        } else {
                            root.captureGhostCards()
                            root.markLayoutMotion()
                            PromptGraphModel.hideNodes(ids)
                        }
                        root.clearBatchSelection()
                    }
                }
                MenuItem {
                    text: root.allActionTargetsLocked() ? qsTr("Unlock") : qsTr("Lock")
                    enabled: root.actionTargetCount > 0 && !PromptController.trashMode
                    onTriggered: {
                        const ids = root.actionTargetIds()
                        root.markLayoutMotion()
                        for (let i = 0; i < ids.length; ++i) {
                            PromptGraphModel.toggleLockedNode(ids[i])
                        }
                    }
                }
            }
        }

        Pane {
            id: nodePane
            visible: !PromptController.trashMode && root.showNodePane
            anchors.top: parent.top
            anchors.right: parent.right
            anchors.bottom: promptContentPane.visible ? promptContentPane.top : overviewActionBar.top
            anchors.margins: 12
            width: 280
            padding: 8

            background: Rectangle {
                radius: 10
                color: theme.card
                border.width: 1
                border.color: theme.border
            }

            Column {
                anchors.fill: parent
                spacing: 6

                Label {
                    text: qsTr("Nodes")
                    color: theme.text
                    font.bold: true
                }
                TextField {
                    width: parent.width
                    placeholderText: qsTr("Search visible nodes")
                    text: root.nodePaneQuery
                    onTextChanged: root.nodePaneQuery = text
                }
                ListView {
                    width: parent.width
                    height: Math.max(90, parent.height * 0.42)
                    clip: true
                    model: root.visibleNodeList
                    delegate: Rectangle {
                        required property var modelData
                        width: ListView.view.width
                        height: 28
                        color: mouse.containsMouse ? theme.hover : "transparent"
                        Label {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.leftMargin: 6
                            anchors.rightMargin: 6
                            text: modelData.title
                            color: theme.text
                            elide: Text.ElideRight
                        }
                        MouseArea {
                            id: mouse
                            anchors.fill: parent
                            hoverEnabled: true
                            onClicked: PromptController.selectPrompt(modelData.id)
                        }
                    }
                }

                Row {
                    spacing: 6
                    Label {
                        text: qsTr("Hidden Nodes")
                        color: theme.text
                        font.bold: true
                    }
                    Item { width: 8; height: 1 }
                    PromoutToolButton {
                        text: qsTr("Unhide All")
                        iconName: "plus"
                        iconColor: theme.icon
                        iconSize: 12
                        onClicked: PromptGraphModel.unhideAllNodes()
                    }
                }
                TextField {
                    width: parent.width
                    placeholderText: qsTr("Search hidden nodes")
                    text: root.hiddenPaneQuery
                    onTextChanged: root.hiddenPaneQuery = text
                }
                ListView {
                    width: parent.width
                    height: Math.max(90, parent.height * 0.35)
                    clip: true
                    model: root.hiddenNodeList
                    delegate: Rectangle {
                        required property var modelData
                        width: ListView.view.width
                        height: 28
                        color: mouseHidden.containsMouse ? theme.hover : "transparent"
                        Label {
                            anchors.left: parent.left
                            anchors.right: restoreButton.left
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.leftMargin: 6
                            anchors.rightMargin: 6
                            text: modelData.title
                            color: theme.text
                            elide: Text.ElideRight
                        }
                        PromoutToolButton {
                            id: restoreButton
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            text: qsTr("Show")
                            iconName: "overview"
                            iconColor: theme.icon
                            iconSize: 11
                            onClicked: PromptGraphModel.unhideNode(modelData.id)
                        }
                        MouseArea {
                            id: mouseHidden
                            anchors.left: parent.left
                            anchors.top: parent.top
                            anchors.bottom: parent.bottom
                            anchors.right: restoreButton.left
                            hoverEnabled: true
                            onClicked: PromptController.selectPrompt(modelData.id)
                        }
                    }
                }
            }
        }

        Pane {
            id: promptContentPane
            visible: !PromptController.trashMode && PromptController.hasSelection
            anchors.right: parent.right
            anchors.bottom: overviewActionBar.top
            anchors.margins: 12
            width: Math.min(480, Math.max(360, parent.width * 0.40))
            height: root.showNodePane ? Math.max(190, parent.height * 0.34) : Math.max(230, parent.height * 0.45)
            padding: 8

            background: Rectangle {
                radius: 10
                color: theme.card
                border.width: 1
                border.color: theme.border
            }

            Column {
                anchors.fill: parent
                spacing: 6

                Label {
                    width: parent.width
                    text: qsTr("Prompt Content")
                    color: theme.mutedText
                    font.pixelSize: 11
                }

                Row {
                    width: parent.width
                    spacing: 8

                    Rectangle {
                        width: 4
                        height: titleText.implicitHeight + 4
                        radius: 2
                        color: theme.accent
                    }

                    Label {
                        id: titleText
                        width: parent.width - 12
                        text: PromptController.selectedTitle.length > 0 ? PromptController.selectedTitle : qsTr("Untitled")
                        color: theme.selection
                        font.bold: true
                        font.pixelSize: 17
                        elide: Text.ElideRight
                    }
                }

                ScrollView {
                    id: contentPreviewScroll
                    width: parent.width
                    height: parent.height - 92
                    clip: true
                    contentWidth: availableWidth
                    contentHeight: contentText.implicitHeight
                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                    ScrollBar.vertical.policy: ScrollBar.AsNeeded

                    Text {
                        id: contentText
                        width: parent.width
                        text: root.promptMarkdownHtml(PromptController.selectedBody)
                        textFormat: Text.RichText
                        wrapMode: Text.WordWrap
                        color: theme.text
                        linkColor: theme.accent
                        font.pixelSize: 12
                    }
                }

                Row {
                    width: parent.width
                    spacing: 6
                    layoutDirection: Qt.RightToLeft

                    PromoutToolButton {
                        text: qsTr("Copy Chain")
                        iconName: "copy"
                        iconColor: theme.icon
                        iconSize: 13
                        onClicked: PromptController.copySelectedPromptWithAncestorsToClipboard()
                    }
                    PromoutToolButton {
                        text: qsTr("Copy")
                        iconName: "copy"
                        iconColor: theme.icon
                        iconSize: 13
                        onClicked: PromptController.copySelectedPromptToClipboard()
                    }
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
