import QtQuick

// Small facts as chips, an arrow between them when "arrows" is set (You have 0.8.0 → 0.8.1):
// ModalFacts { items: [qsTr("You have %1").arg(…), "0.8.1"]; arrows: true; newLast: true }.
Flow {
    property var items: []
    property bool arrows: false
    /** The last chip is what is new: in the brand's colour. */
    property bool newLast: false
    width: parent ? parent.width : implicitWidth
    spacing: 8

    Repeater {
        model: parent.items

        Row {
            id: fact
            required property string modelData
            required property int index
            readonly property bool last: index === fact.parent.items.length - 1
            spacing: 8

            Text {
                visible: fact.parent.arrows && fact.index > 0
                anchors.verticalCenter: parent.verticalCenter
                text: "→"
                font.pixelSize: 14
                font.weight: Font.ExtraBold
                color: Theme.textDim
            }

            Rectangle {
                readonly property bool fresh: fact.parent.newLast && fact.last
                width: chipText.implicitWidth + 24
                height: 30
                radius: 15
                color: fresh ? Qt.rgba(140 / 255, 82 / 255, 1, 0.16) : Qt.rgba(1, 1, 1, 0.05)
                border.width: 1
                border.color: fresh ? Qt.rgba(140 / 255, 82 / 255, 1, 0.4) : Qt.rgba(1, 1, 1, 0.08)

                Text {
                    id: chipText
                    anchors.centerIn: parent
                    text: fact.modelData
                    textFormat: Text.PlainText
                    font.pixelSize: 13
                    font.weight: Font.Bold
                    color: parent.fresh ? "#e8dcff" : Theme.textSoft
                }
            }
        }
    }
}
