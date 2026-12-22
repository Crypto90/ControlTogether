import QtQuick

// One viewer's message, large on the stream: the streamer chose it in the chat's window (Chiaki.streamChat.showBig).
// In browsers: .chat-big (gui/res/overlay/twitch.js) and .uhud-big (web/js/live/uprighthud.js).
Rectangle {
    id: big

    /** As chat.js has it; empty for none. */
    property var message: ({})
    property real size: 34
    property real room: 930
    property string family: ""
    readonly property bool there: !!message && !!message.key

    visible: there
    width: room
    height: words.implicitHeight + size * 1.5
    radius: size * 0.75
    color: "#f3f1ff"

    Image {
        id: sign
        x: big.size
        anchors.verticalCenter: parent.verticalCenter
        width: big.size * 2
        height: width
        sourceSize: Qt.size(width * 2, height * 2)
        source: big.there ? "qrc:/twitch/from-" + big.message.from + ".svg" : ""
    }

    Column {
        id: words
        anchors.verticalCenter: parent.verticalCenter
        x: sign.x + sign.width + big.size * 0.7
        width: parent.width - x - big.size
        spacing: big.size * 0.1

        Text {
            width: parent.width
            text: big.there ? big.message.name : ""
            textFormat: Text.PlainText
            font.family: big.family
            font.pixelSize: big.size * 0.72
            font.weight: Font.ExtraBold
            color: "#5a2bc4"
            elide: Text.ElideRight
        }

        Text {
            width: parent.width
            text: big.there ? (big.message.text || big.message.what || "") : ""
            textFormat: Text.PlainText
            font.family: big.family
            font.pixelSize: big.size
            font.weight: Font.Bold
            lineHeight: 1.3
            color: "#1a1436"
            wrapMode: Text.Wrap
            maximumLineCount: 4
            elide: Text.ElideRight
        }
    }
}
