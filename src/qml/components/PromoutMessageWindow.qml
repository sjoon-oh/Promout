import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window

Window {
    id: root

    PromoutTheme {
        id: theme
    }

    property string messageText: ""
    property string acceptText: qsTr("OK")
    property string rejectText: qsTr("Cancel")
    property bool showRejectButton: true
    property bool danger: false
    property Window ownerWindow: null
    property bool closingFromButton: false

    signal accepted()
    signal rejected()

    width: 520
    height: Math.max(190, contentColumn.implicitHeight + 42)
    minimumWidth: 420
    minimumHeight: 180
    visible: false
    modality: Qt.ApplicationModal
    flags: Qt.Dialog
    transientParent: ownerWindow
    color: theme.pane

    function open() {
        visible = true
        raise()
        requestActivate()
    }

    function accept() {
        closingFromButton = true
        accepted()
        close()
    }

    function reject() {
        closingFromButton = true
        rejected()
        close()
    }

    onClosing: function(closeEvent) {
        if (closingFromButton) {
            closingFromButton = false
        } else {
            rejected()
        }
    }

    Rectangle {
        anchors.fill: parent
        color: theme.pane
        border.width: 1
        border.color: theme.border
    }

    ColumnLayout {
        id: contentColumn
        anchors.fill: parent
        anchors.margins: 18
        spacing: 14

        Label {
            text: root.title
            color: theme.text
            font.pixelSize: 17
            font.bold: true
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
        }

        Label {
            text: root.messageText
            color: theme.text
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
            Layout.fillHeight: true
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Item { Layout.fillWidth: true }

            Button {
                visible: root.showRejectButton
                text: root.rejectText
                onClicked: root.reject()
            }

            Button {
                text: root.acceptText
                highlighted: true
                onClicked: root.accept()
            }
        }
    }
}
