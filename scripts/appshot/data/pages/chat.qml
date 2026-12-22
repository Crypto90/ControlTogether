import QtQuick

// TikNova's chat, drawn for the pictures
Item {
    readonly property string title: "Chat"

    Column {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 10
        spacing: 12

        Repeater {
            model: [["Luna", "hello from Lisbon", "#ff5fa2"], ["Ben", "that jump was close", "#5ff0ff"], ["Mia", "one more round?", "#ffb84d"],
                    ["Theo", "Leo is so good at this", "#2fc7a0"], ["Luna", "good night everybody", "#ff5fa2"]]

            Rectangle {
                required property var modelData
                width: parent.width
                height: 104
                radius: 24
                color: Qt.rgba(14 / 255, 11 / 255, 30 / 255, 0.82)
                Text {
                    x: 22
                    y: 14
                    text: modelData[0]
                    color: modelData[2]
                    font.pixelSize: 28
                    font.weight: Font.ExtraBold
                }
                Text {
                    x: 22
                    y: 52
                    text: modelData[1]
                    color: "#ffffff"
                    font.pixelSize: 30
                    font.weight: Font.DemiBold
                }
            }
        }
    }
}
