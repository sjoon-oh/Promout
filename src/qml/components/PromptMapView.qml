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

                Canvas {
                    id: edgeCanvas
                    anchors.fill: parent

                    onPaint: {
                        const ctx = getContext("2d")
                        ctx.clearRect(0, 0, width, height)
                        ctx.lineWidth = 2
                        ctx.strokeStyle = theme.edge

                        for (let i = 0; i < PromptGraphModel.edgeCount(); ++i) {
                            const edge = PromptGraphModel.edgeAt(i)
                            const dx = Math.max(48, Math.abs(edge.targetX - edge.sourceX) / 2)
                            ctx.beginPath()
                            ctx.moveTo(edge.sourceX, edge.sourceY)
                            ctx.bezierCurveTo(edge.sourceX + dx, edge.sourceY,
                                              edge.targetX - dx, edge.targetY,
                                              edge.targetX, edge.targetY)
                            ctx.stroke()
                        }
                    }

                    Connections {
                        target: PromptGraphModel
                        function onMapGeometryChanged() {
                            edgeCanvas.requestPaint()
                        }
                    }

                    Component.onCompleted: requestPaint()
                    onWidthChanged: requestPaint()
                    onHeightChanged: requestPaint()
                }

                Repeater {
                    model: PromptGraphModel

                    PromptNodeCard {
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
            }
        }

        MouseArea {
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
                    PromptController.createRootPrompt()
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
                    PromptController.createBranchFromSelected()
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
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: 14
            text: qsTr("Zoom %1% · drag nodes to reposition").arg(Math.round(root.zoom * 100))
            color: theme.mutedText
            font.pixelSize: 11
            padding: 6

            background: Rectangle {
                radius: 9
                color: theme.card
                border.width: 1
                border.color: theme.border
            }
        }
    }
}
