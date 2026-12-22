import QtQuick

// TikNova's alerts, drawn for the pictures: a gift of roses
Item {
    readonly property string title: "Alerts"

    Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter
        y: parent.height * 0.44
        width: 760
        height: 184
        radius: 44
        color: Qt.rgba(14 / 255, 11 / 255, 30 / 255, 0.9)
        border.width: 4
        border.color: "#ff5fa2"

        Rectangle {
            x: 30
            y: 30
            width: 124
            height: 124
            radius: 62
            color: "#ff5fa2"
            Text {
                anchors.centerIn: parent
                text: "×5"
                color: "#ffffff"
                font.pixelSize: 54
                font.weight: Font.ExtraBold
            }
        }
        Text {
            x: 186
            y: 36
            text: "Luna"
            color: "#ffffff"
            font.pixelSize: 54
            font.weight: Font.ExtraBold
        }
        Text {
            x: 186
            y: 104
            text: "sent 5 roses"
            color: "#ffc2d8"
            font.pixelSize: 40
            font.weight: Font.Bold
        }
    }
}
