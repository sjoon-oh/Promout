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

    title: qsTr("Choose Prompt Parts to Copy")
    visible: false
    width: 640
    height: 540
    minimumWidth: 520
    minimumHeight: 420
    modality: Qt.ApplicationModal
    flags: Qt.Dialog
    transientParent: ownerWindow
    color: theme.pane

    property Window ownerWindow: null
    property int checkedCount: 0

    function open() {
        visible = true
        raise()
        requestActivate()
    }

    function openForCurrentPrompt() {
        partsModel.clear()
        const chain = PromptController.selectedPromptChain()
        for (let i = 0; i < chain.length; ++i) {
            partsModel.append({
                promptId: chain[i].id,
                title: chain[i].title,
                bodyPreview: chain[i].bodyPreview,
                depth: chain[i].depth,
                isCurrent: chain[i].isCurrent,
                checked: true
            })
        }
        recalculateCheckedCount()
        open()
    }

    function recalculateCheckedCount() {
        let count = 0
        for (let i = 0; i < partsModel.count; ++i) {
            if (partsModel.get(i).checked) {
                count += 1
            }
        }
        checkedCount = count
    }

    function copySelectedParts() {
        const ids = []
        for (let i = 0; i < partsModel.count; ++i) {
            const item = partsModel.get(i)
            if (item.checked) {
                ids.push(item.promptId)
            }
        }
        PromptController.copyPromptSelectionToClipboard(ids)
        close()
    }

    ListModel {
        id: partsModel
    }

    Rectangle {
        anchors.fill: parent
        color: theme.pane
        border.width: 1
        border.color: theme.border
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 16
        spacing: 10

        Label {
            text: root.title
            color: theme.text
            font.pixelSize: 17
            font.bold: true
            Layout.fillWidth: true
        }

        Label {
            text: qsTr("Select the prompt bodies to concatenate. They are copied in root-to-current order.")
            color: theme.mutedText
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }

        Frame {
            Layout.fillWidth: true
            Layout.fillHeight: true
            padding: 8
            background: Rectangle {
                radius: 12
                color: theme.card
                border.width: 1
                border.color: theme.borderSubtle
            }

            ScrollView {
                id: copyScroll
                anchors.fill: parent
                clip: true
                contentWidth: availableWidth
                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                ScrollBar.vertical.policy: ScrollBar.AsNeeded

                ColumnLayout {
                    width: copyScroll.availableWidth
                    spacing: 6

                    Repeater {
                        model: partsModel

                        delegate: Frame {
                            id: row

                            required property int index
                            required property string promptId
                            required property string title
                            required property string bodyPreview
                            required property int depth
                            required property bool isCurrent
                            required property bool checked

                            Layout.fillWidth: true
                            padding: 8
                            background: Rectangle {
                                radius: 10
                                color: theme.field
                                border.width: 1
                                border.color: theme.borderSubtle
                            }

                            RowLayout {
                                anchors.fill: parent
                                spacing: 8

                                CheckBox {
                                    id: checkBox
                                    checked: row.checked
                                    onToggled: {
                                        partsModel.setProperty(row.index, "checked", checked)
                                        root.recalculateCheckedCount()
                                    }
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 6

                                        Label {
                                            text: qsTr("Depth %1").arg(row.depth)
                                            color: theme.mutedText
                                            font.pixelSize: 11
                                        }

                                        Label {
                                            text: row.title
                                            color: theme.text
                                            font.bold: true
                                            elide: Text.ElideRight
                                            Layout.fillWidth: true
                                        }

                                        Label {
                                            visible: row.isCurrent
                                            text: qsTr("current")
                                            color: theme.mutedText
                                            font.pixelSize: 11
                                            font.bold: true
                                        }
                                    }

                                    Label {
                                        text: row.bodyPreview.length > 0 ? row.bodyPreview : qsTr("Empty body")
                                        color: theme.mutedText
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                        font.pixelSize: 11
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
            spacing: 8

            Label {
                text: qsTr("%1 of %2 parts selected").arg(root.checkedCount).arg(partsModel.count)
                color: theme.mutedText
                Layout.fillWidth: true
            }

            Button {
                text: qsTr("Cancel")
                onClicked: root.close()
            }

            Button {
                text: qsTr("Copy Selected")
                enabled: root.checkedCount > 0
                highlighted: true
                onClicked: root.copySelectedParts()
            }
        }
    }
}
