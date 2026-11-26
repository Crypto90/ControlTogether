import QtQuick

// A paragraph in a ModalDialog's body: plain text always (names of friends and computers
// come into it). "soft" is the body's colour, "strong" for what matters, "note" small and dim.
Text {
    property string tone: "soft"
    width: parent ? parent.width : implicitWidth
    textFormat: Text.PlainText
    wrapMode: Text.WordWrap
    lineHeight: tone === "note" ? 1.2 : 1.3
    font.pixelSize: tone === "note" ? 13 : 15
    font.weight: tone === "strong" ? Font.Bold : Font.Normal
    color: tone === "strong" ? Theme.text : tone === "note" ? Theme.textDim : Theme.textSoft
}
