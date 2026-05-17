import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Promout.Backend 1.0

Dialog {
    id: root

    PromoutTheme {
        id: theme
    }

    title: qsTr("Choose Prompt Parts to Copy")
    modal: true
    width: Math.min(620, parent ? parent.width - 80 : 620)
    height: Math.min(520, parent ? parent.height - 80 : 520)
    anchors.centerIn: parent

    property int checkedCount: 0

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
    }

    ListModel {
        id: partsModel
    }

    contentItem: ColumnLayout {
        spacing: 10

        Label {
            text: qsTr("Select the prompt bodies to concatenate. They are copied in root-to-current order.")
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }

        Frame {
            Layout.fillWidth: true
            Layout.fillHeight: true

            ScrollView {
                anchors.fill: parent
                clip: true

                ColumnLayout {
                    width: parent.width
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

        Label {
            text: qsTr("%1 of %2 parts selected").arg(root.checkedCount).arg(partsModel.count)
            color: theme.mutedText
            Layout.fillWidth: true
        }
    }

    footer: DialogButtonBox {
        Button {
            text: qsTr("Cancel")
            DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
        }

        Button {
            text: qsTr("Copy Selected")
            enabled: root.checkedCount > 0
            DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
        }
    }

    onAccepted: copySelectedParts()
}
