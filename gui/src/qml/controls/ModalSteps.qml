import QtQuick

// Steps to follow, numbered in the brand's gradient: ModalSteps { items: [qsTr("Open …"), …] }.
Column {
    property var items: []
    width: parent ? parent.width : implicitWidth
    spacing: 9

    Repeater {
        model: parent.items

        Row {
            required property string modelData
            required property int index
            width: parent.width
            spacing: 10

            Rectangle {
                width: 24
                height: 24
                radius: 12
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0; color: Theme.brandFrom }
                    GradientStop { position: 1; color: Theme.brandTo }
                }

                Text {
                    anchors.centerIn: parent
                    textFormat: Text.PlainText
                    text: index + 1
                    font.pixelSize: 12
                    font.weight: Font.ExtraBold
                    color: "#ffffff"
                }
            }

            Text {
                width: parent.width - 34
                topPadding: 2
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
