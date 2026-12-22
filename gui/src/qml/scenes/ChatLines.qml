import QtQuick

// The viewers' chat on a picture of the stream (Chiaki.streamChat, docs/live-streaming.md): the last lines, each with
// the sign of the platform it is from, on the wide picture (TwitchLayer.qml) and the upright one (UprightHud.qml).
// Browsers draw the same (gui/res/overlay/twitch.js, web/js/live/uprighthud.js). Names and texts are strangers':
// they are escaped, never markup.
Column {
    id: chat

    /** As chat.js has them: {from, name, color, text, badges, kind, what}. */
    property var lines: []
    /** The platform's sign before every name. */
    property bool signs: true
    property int most: 5
    /** So much height is free: an older line that would reach beyond it is left out. 0 for no end. */
    property real free: 0
    property real size: 18
    property real room: 480
    property string family: ""
    property color ink: "white"
    property color boxColor: Qt.rgba(12 / 255, 10 / 255, 29 / 255, 0.86)
    property color boxBorder: "transparent"
    readonly property var shown: (lines || []).slice(-most)
    readonly property var badgeIcons: ({ sub: "star", bits: "gem", mod: "mod", vip: "vip", broadcaster: "broadcaster" })
    /** What happened is marked in colour. */
    readonly property var tints: ({ follow: "#8ff7ff", sub: "#d8c6ff", gift: "#ffb3e6", paid: "#ffd479", raid: "#b7f08a" })

    function safe(text) {
        return String(text || "").replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;");
    }

    spacing: size * 0.33

    Repeater {
        model: chat.shown

        Rectangle {
            id: line
            required property var modelData
            required property int index
            readonly property int fromEnd: chat.shown.length - 1 - index
            readonly property string tint: chat.tints[modelData.kind] || ""
            readonly property bool signed: chat.signs && ["twitch", "youtube", "tiktok"].indexOf(modelData.from) >= 0
            width: Math.min(chat.room, lineRow.implicitWidth + chat.size * 1.55)
            height: lineRow.implicitHeight + chat.size * 0.9
            radius: chat.size * 0.78
            color: chat.boxColor
            border.width: chat.boxBorder.a > 0 ? 1 : 0
            border.color: chat.boxBorder
            // Older lines fade
            opacity: chat.free > 0 && fromEnd > 0 && chat.height - y > chat.free ? 0 : fromEnd >= 4 ? 0.55 : fromEnd === 3 ? 0.7 : fromEnd === 2 ? 0.85 : 1

            Rectangle {
                visible: line.tint.length > 0
                x: 0
                y: chat.size * 0.45
                width: chat.size * 0.22
                height: parent.height - chat.size * 0.9
                radius: width / 2
                color: line.tint || "white"
            }

            Row {
                id: lineRow
                x: chat.size * 0.78
                y: chat.size * 0.45
                spacing: chat.size * 0.45

                Row {
                    id: marks
                    visible: line.signed || badges.count > 0
                    spacing: chat.size * 0.22
                    y: chat.size * 0.11

                    Image {
                        visible: line.signed
                        width: chat.size * 1.11
                        height: width
                        sourceSize: Qt.size(width * 2, height * 2)
                        source: line.signed ? "qrc:/twitch/from-" + line.modelData.from + ".svg" : ""
                    }

                    Repeater {
                        id: badges
                        model: (line.modelData.badges || []).filter((b) => !!chat.badgeIcons[b])

                        Image {
                            required property string modelData
                            width: chat.size * 1.11
                            height: width
                            sourceSize: Qt.size(width * 2, height * 2)
                            source: "qrc:/twitch/" + chat.badgeIcons[modelData] + ".svg"
                        }
                    }
                }

                Text {
                    width: Math.min(implicitWidth, chat.room - chat.size * 1.55 - (marks.visible ? marks.width + chat.size * 0.45 : 0))
                    font.family: chat.family
                    font.pixelSize: chat.size
                    font.weight: Font.DemiBold
                    lineHeight: 1.35
                    wrapMode: Text.Wrap
                    maximumLineCount: 3
                    elide: Text.ElideRight
                    textFormat: Text.StyledText
                    color: chat.ink
                    // StyledText only for the bold name in its colour: both are escaped before they go in
                    text: "<b><font color=\"" + chat.safe(line.modelData.color) + "\">" + chat.safe(line.modelData.name) + "</font></b>&nbsp;&nbsp;"
                          + (line.tint ? "<font color=\"" + line.tint + "\">" + chat.safe(line.modelData.what) + "</font>"
                                         + (line.modelData.text ? ": " + chat.safe(line.modelData.text) : "")
                                       : chat.safe(line.modelData.text))
                }
            }
        }
    }
}
