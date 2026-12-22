import QtQuick

// The technical reason under a plain sentence ("REASON  Failed to create Vulkan instance").
Rectangle {
    property string label: qsTr("Reason")
    property string detail: ""
    width: parent ? parent.width : 400
    height: line.implicitHeight + 16
    radius: 10
    color: "#0d0a20"
    border.width: 1
    border.color: Qt.rgba(1, 1, 1, 0.08)

    Row {
        id: line
        x: 12
        y: 8
        width: parent.width - 24
        spacing: 8

        Text {
            id: tag
            textFormat: Text.PlainText
            text: parent.parent.label.toUpperCase()
            font.pixelSize: 11
            font.weight: Font.Bold
            font.letterSpacing: 0.9
            color: Theme.textDim
            topPadding: 1
        }

        Text {
            width: parent.width - tag.width - 8
            text: parent.parent.detail
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            font.family: Theme.mono
            font.pixelSize: 12
            color: Theme.textSoft
        }
    }
}
