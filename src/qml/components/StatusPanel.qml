import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Pane {
    id: root

    PromoutTheme {
        id: theme
    }

    property string message: ""
    property string platformName: ""
    signal resetRequested()

    ColumnLayout {
        anchors.fill: parent
        spacing: 8

        Label {
            text: qsTr("Backend status")
            font.bold: true
        }

        Label {
            text: root.message
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }

        Label {
            text: qsTr("Platform: %1").arg(root.platformName)
            color: theme.mutedText
            Layout.fillWidth: true
        }

        Button {
            text: qsTr("Reset")
            onClicked: root.resetRequested()
        }
    }
}
