import QtQuick

// A room code as three tiles of four digits ("1234 5678 9012"), easy to read out loud:
// even figures, a little air between them. flash() lights the tiles up for a moment,
// as when the code was just copied.
Row {
    id: digits
    /** "1234 5678 9012" */
    property string code
    /** Hidden (streamer mode): dots instead of the figures. */
    property bool secret: false
    property int size: 17

    spacing: Math.round(size * 0.4)

    readonly property var groups: {
        const plain = String(code || "").replace(/[^0-9]/g, "");
        return plain.length === 12 ? [plain.slice(0, 4), plain.slice(4, 8), plain.slice(8)] : [];
    }

    function flash() {
        glow.restart();
    }

    property real lit: 0
    SequentialAnimation {
        id: glow
        NumberAnimation { target: digits; property: "lit"; to: 1; duration: 120; easing.type: Easing.OutCubic }
        PauseAnimation { duration: 260 }
        NumberAnimation { target: digits; property: "lit"; to: 0; duration: 700; easing.type: Easing.InOutQuad }
    }

    Repeater {
        model: digits.groups

        Rectangle {
            required property string modelData
            required property int index
            width: figures.implicitWidth + Math.round(digits.size * 0.9)
            height: Math.round(digits.size * 1.9)
            radius: Math.round(height * 0.3)
            // Purple, to the brand's cyan along the code; brighter while lit
            color: Qt.rgba(140 / 255, 82 / 255, 1, 0.13 + 0.12 * digits.lit)
            border.width: 1
            border.color: Qt.tint(Qt.rgba(167 / 255, 123 / 255, 1, 0.38),
                                  Qt.rgba(0, 242 / 255, 1, 0.25 + 0.55 * digits.lit * (0.6 + 0.2 * index)))
            scale: 1 + 0.04 * digits.lit

            Text {
                id: figures
                anchors.centerIn: parent
                textFormat: Text.PlainText
                text: digits.secret ? "••••" : parent.modelData
                color: Qt.tint(Theme.text, Qt.rgba(0, 242 / 255, 1, 0.35 * digits.lit))
                font.pixelSize: digits.size
                font.weight: Font.ExtraBold
                font.letterSpacing: Math.round(digits.size * 0.12)
                font.features: { "tnum": 1 }
            }
        }
    }
}
