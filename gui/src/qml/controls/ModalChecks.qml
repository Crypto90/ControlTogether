import QtQuick

// What something brings, as rows with a green check: ModalChecks { items: [qsTr("…"), …] }.
Column {
    property var items: []
    width: parent ? parent.width : implicitWidth
    spacing: 7

    Repeater {
        model: parent.items

        Row {
            required property string modelData
            width: parent.width
            spacing: 10

            Rectangle {
                width: 20
                height: 20
                radius: 10
                y: 1
                color: Qt.rgba(52 / 255, 211 / 255, 153 / 255, 0.15)

                Icon {
                    anchors.centerIn: parent
                    size: 12
                    iconName: "check"
                    color: Theme.good
                }
            }

            Text {
                width: parent.width - 30
                text: modelData
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
                lineHeight: 1.25
                font.pixelSize: 14
                color: Theme.text
            }
        }
    }
}
