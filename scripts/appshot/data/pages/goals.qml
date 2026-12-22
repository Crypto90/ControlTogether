import QtQuick

// TikNova's goals, drawn for the pictures
Item {
    readonly property string title: "Goals"

    Column {
        anchors.fill: parent
        anchors.margins: 12
        spacing: 16

        Repeater {
            model: [["Likes for a dance", "8,240 / 10,000", 0.82], ["New followers", "37 / 50", 0.74]]

            Rectangle {
                required property var modelData
                width: parent.width
                height: 128
                radius: 30
                color: Qt.rgba(14 / 255, 11 / 255, 30 / 255, 0.86)
                Text {
                    x: 26
                    y: 20
                    text: modelData[0]
                    color: "#ffffff"
                    font.pixelSize: 30
                    font.weight: Font.ExtraBold
                }
                Text {
                    anchors.right: parent.right
                    anchors.rightMargin: 26
                    y: 20
                    text: modelData[1]
                    color: "#5ff0ff"
                    font.pixelSize: 30
                    font.weight: Font.ExtraBold
                }
                Rectangle {
                    x: 26
                    y: 82
                    width: parent.width - 52
                    height: 22
                    radius: 11
                    color: Qt.rgba(1, 1, 1, 0.14)
                    Rectangle {
                        width: parent.width * modelData[2]
                        height: parent.height
                        radius: 11
                        gradient: Gradient {
                            orientation: Gradient.Horizontal
                            GradientStop { position: 0; color: "#8c52ff" }
                            GradientStop { position: 1; color: "#5ff0ff" }
                        }
                    }
                }
            }
        }
    }
}
