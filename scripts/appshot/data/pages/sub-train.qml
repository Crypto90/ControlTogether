import QtQuick

// A page of one's own, drawn for the pictures: a train that grows with every new subscriber
Item {
    readonly property string title: "Sub train"

    Row {
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        spacing: 14

        Repeater {
            model: ["Nova", "Mika", "Leo", "Ava", "12"]

            Rectangle {
                required property string modelData
                required property int index
                width: 190
                height: 130
                radius: index === 4 ? 40 : 22
                color: ["#8c52ff", "#3f8cff", "#2fc7a0", "#ff5fa2", "#ffb84d"][index]
                Text {
                    anchors.centerIn: parent
                    text: modelData
                    color: "#ffffff"
                    font.pixelSize: index === 4 ? 64 : 42
                    font.weight: Font.ExtraBold
                }
                Repeater {
                    model: 2
                    Rectangle {
                        required property int index
                        x: 28 + index * 98
                        y: 116
                        width: 36
                        height: 36
                        radius: 18
                        color: "#1b1730"
                        border.width: 5
                        border.color: "#ffffff"
                    }
                }
            }
        }
    }
}
