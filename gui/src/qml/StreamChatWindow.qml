import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import QtQuick.Window

import org.streetpea.chiaking

import "controls" as C

// The viewers' chat in a window of its own (Chiaki.streamChat, docs/live-streaming.md, "One chat for every platform"):
// Twitch, YouTube and TikTok in one, each message with the sign of its platform. A message can be shown big on the
// stream or hidden there, and the streamer writes back where the platform lets the app. Opened from the stream menu's
// Go live and from Settings › Chat; where it was, how large and the size of its letters are kept.
Window {
    id: win

    /** The stream view while a session is shown, null on the start page. */
    property Item view: null
    readonly property var chat: Chiaki.streamChat
    readonly property var session: Chiaki.session
    readonly property var queue: session ? (session.coplayQueue || ({})) : ({})
    readonly property int size: [15, 18, 22][Math.max(0, Math.min(2, Number(chat.values.size) || 0))]
    readonly property var counts: chat.counts
    readonly property var names: ({ twitch: "Twitch", youtube: "YouTube", tiktok: "TikTok" })
    readonly property var tints: ({ follow: "#8ff7ff", sub: "#d8c6ff", gift: "#ffb3e6", paid: "#ffd479", raid: "#b7f08a" })
    readonly property var badgeIcons: ({ sub: "star", bits: "gem", mod: "mod", vip: "vip", broadcaster: "broadcaster" })
    /** Where the app can write now. */
    readonly property var writes: chat.platforms.filter((p) => p.writes).map((p) => p.name)
    readonly property bool anyOn: chat.platforms.some((p) => p.state === "on")

    /** On the game's own monitor it has to stay in front of the game to be seen at all. */
    property bool inFront: false
    /** The messages by their key, and the one chosen. */
    property var byKey: ({})
    property string chosenKey: ""
    readonly property var chosen: byKey[chosenKey] || null
    /** The last gift, sub or paid message: above the chat, so none is missed. */
    property var gift: null

    title: qsTr("Chat")
    color: C.Theme.ground
    flags: inFront ? Qt.Tool : Qt.Window
    transientParent: inFront && view ? view.streamWindow : null
    minimumWidth: 320
    minimumHeight: 360
    visible: false

    // Copies a text: a text item is the one thing in QML that reaches the clipboard
    TextEdit {
        id: clipboard
        visible: false
    }

    // The list follows the messages one by one: made anew each time it would jump, and every line be drawn again
    ListModel {
        id: lines
    }

    function sync() {
        const now = chat.messages;
        const known = {};
        let last = null;
        for (const m of now) {
            known[m.key] = m;
            if (m.kind === "gift" || m.kind === "paid" || m.kind === "sub")
                last = m;
        }
        byKey = known;
        gift = last;
        const stay = list.atEnd;
        for (let i = lines.count - 1; i >= 0; --i) {
            if (!known[lines.get(i).key])
                lines.remove(i);
        }
        // They only ever come at the end
        let at = 0;
        for (const m of now) {
            if (at < lines.count && lines.get(at).key === m.key) {
                if (lines.get(at).off !== !!m.hidden)
                    lines.setProperty(at, "off", !!m.hidden);
            } else {
                lines.insert(at, { key: m.key, off: !!m.hidden });
            }
            ++at;
        }
        if (stay)
            Qt.callLater(list.positionViewAtEnd);
    }

    Connections {
        target: win.chat
        function onMessagesChanged() { win.sync(); }
    }

    function send() {
        const text = field.text.trim();
        if (text.length === 0 || writes.length === 0)
            return;
        chat.send(text);
        field.text = "";
    }

    function keep() {
        if (visibility === Window.Windowed && visible && width > 0)
            chat.set("window_at", [x, y, width, height].join(","));
    }

    Component.onCompleted: {
        const screens = Qt.application.screens;
        const on = (midX, midY) => screens.findIndex((s) => midX >= s.virtualX && midX < s.virtualX + s.width && midY >= s.virtualY && midY < s.virtualY + s.height);
        const at = view ? Math.max(0, on(view.streamGlobalX + view.width / 2, view.streamGlobalY + view.height / 2)) : 0;
        const own = screens[at];
        const other = view ? screens.find((s, i) => i !== at) || null : null;
        inFront = !!view && !other;
        const kept = String(chat.values.window_at || "").split(",").map(Number);
        // Where it was, if that is still on a monitor
        const there = kept.length === 4 && kept.every((n) => isFinite(n)) && kept[2] > 0
            && screens.some((s) => kept[0] + 60 < s.virtualX + s.width && kept[0] + kept[2] - 60 > s.virtualX && kept[1] >= s.virtualY - 1 && kept[1] + 60 < s.virtualY + s.height);
        if (there) {
            x = kept[0];
            y = kept[1];
            width = kept[2];
            height = kept[3];
            inFront = inFront || (!!view && on(x + width / 2, y + height / 2) === at);
        } else {
            const s = other || own;
            width = Math.min(460, s.width - 80);
            height = Math.min(820, s.height - 160);
            x = s.virtualX + s.width - width - 40;
            y = s.virtualY + 80;
        }
        sync();
        visible = true;
        list.positionViewAtEnd();
        Qt.callLater(() => {
            win.raise();
            if (!inFront)
                win.requestActivate();
        });
    }

    onXChanged: keepTimer.restart()
    onYChanged: keepTimer.restart()
    onWidthChanged: keepTimer.restart()
    onHeightChanged: keepTimer.restart()
    onClosing: chat.window = false

    Timer {
        id: keepTimer
        interval: 600
        onTriggered: win.keep()
    }

    Shortcut {
        sequence: "Escape"
        enabled: win.chosenKey.length > 0
        onActivated: win.chosenKey = ""
    }

    // One platform, or all: its sign and how many are here
    component Filter: AbstractButton {
        id: filter
        property string which
        readonly property bool on: win.chat.from === which
        // A platform only where the app reads its chat, or something came from it; as on phones (livechat.html)
        visible: which === "all" || on || (win.counts[which] || 0) > 0 || win.chat.platforms.some((p) => p.id === which)
        hoverEnabled: true
        implicitHeight: 36
        implicitWidth: filterRow.implicitWidth + 22
        Accessible.role: Accessible.RadioButton
        Accessible.name: which === "all" ? qsTr("Every chat") : win.names[which]
        Accessible.checked: on
        onClicked: win.chat.from = which
        background: Rectangle {
            radius: 11
            color: filter.on ? Qt.rgba(140 / 255, 82 / 255, 1, 0.26) : Qt.rgba(1, 1, 1, filter.hovered ? 0.08 : 0.04)
            border.width: filter.visualFocus ? 2 : 1
            border.color: filter.visualFocus ? C.Theme.focus : filter.on ? C.Theme.brandFrom : C.Theme.lineStrong
        }
        contentItem: Item {
            Row {
                id: filterRow
                anchors.centerIn: parent
                spacing: 7
                Image {
                    visible: filter.which !== "all"
                    anchors.verticalCenter: parent.verticalCenter
                    width: 17
                    height: 17
                    sourceSize: Qt.size(34, 34)
                    source: filter.which === "all" ? "" : "qrc:/twitch/from-" + filter.which + ".svg"
                }
                Text {
                    visible: filter.which === "all"
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("All")
                    font.pixelSize: 13
                    font.weight: Font.ExtraBold
                    color: C.Theme.text
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    textFormat: Text.PlainText
                    text: win.counts[filter.which] || 0
                    font.pixelSize: 13
                    font.weight: Font.Bold
                    color: C.Theme.textSoft
                }
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 14
        spacing: 10

        RowLayout {
            Layout.fillWidth: true
            spacing: 7

            Filter { which: "all" }
            Filter { which: "twitch" }
            Filter { which: "youtube" }
            Filter { which: "tiktok" }
            Item { Layout.fillWidth: true }
            AbstractButton {
                id: larger
                implicitWidth: 40
                implicitHeight: 36
                hoverEnabled: true
                Accessible.name: qsTr("Size of the letters")
                ToolTip.visible: hovered
                ToolTip.delay: 600
                ToolTip.text: qsTr("Size of the letters")
                onClicked: win.chat.set("size", String((Number(win.chat.values.size || 0) + 1) % 3))
                background: Rectangle {
                    radius: 11
                    color: Qt.rgba(1, 1, 1, larger.hovered ? 0.09 : 0.05)
                    border.width: larger.visualFocus ? 2 : 1
                    border.color: larger.visualFocus ? C.Theme.focus : Qt.rgba(1, 1, 1, 0.09)
                }
                contentItem: Text {
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    textFormat: Text.PlainText
                    text: "A" + ["", "+", "++"][Math.max(0, Math.min(2, Number(win.chat.values.size) || 0))]
                    font.pixelSize: 15
                    font.weight: Font.ExtraBold
                    color: C.Theme.text
                }
            }
        }

        // The last gift, so none is missed
        Rectangle {
            visible: !!win.gift
            Layout.fillWidth: true
            implicitHeight: giftRow.implicitHeight + 18
            radius: 13
            color: Qt.rgba(1, 1, 1, 0.05)
            border.width: 1
            border.color: C.Theme.line

            RowLayout {
                id: giftRow
                anchors.fill: parent
                anchors.margins: 9
                anchors.leftMargin: 12
                spacing: 9

                C.Icon {
                    iconName: "gift"
                    size: 18
                    color: win.gift ? win.tints[win.gift.kind] : "white"
                }
                Text {
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                    textFormat: Text.PlainText
                    text: win.gift ? win.gift.name + " " + win.gift.what : ""
                    font.pixelSize: 14
                    font.weight: Font.Bold
                    color: win.gift ? win.tints[win.gift.kind] : "white"
                }
                Image {
                    Layout.preferredWidth: 18
                    Layout.preferredHeight: 18
                    sourceSize: Qt.size(36, 36)
                    source: win.gift ? "qrc:/twitch/from-" + win.gift.from + ".svg" : ""
                }
            }
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true

            ListView {
                id: list
                anchors.fill: parent
                model: lines
                spacing: 2
                boundsBehavior: Flickable.StopAtBounds
                cacheBuffer: 400
                readonly property bool atEnd: contentHeight <= height || contentY + height >= originY + contentHeight - 30
                onHeightChanged: if (atEnd) positionViewAtEnd()
                ScrollBar.vertical: ScrollBar {}
                Accessible.role: Accessible.List
                Accessible.name: qsTr("Messages")

                delegate: Rectangle {
                    id: row
                    required property string key
                    required property bool off
                    readonly property var m: win.byKey[key] || ({})
                    readonly property string tint: win.tints[m.kind] || ""
                    readonly property bool picked: win.chosenKey === key
                    readonly property bool shownBig: (win.chat.big.key || "") === key
                    width: ListView.view.width - 10
                    height: words.height + 14
                    radius: 11
                    color: picked ? Qt.rgba(140 / 255, 82 / 255, 1, 0.24)
                         : tint ? Qt.rgba(1, 1, 1, 0.055) : rowMouse.containsMouse ? Qt.rgba(1, 1, 1, 0.05) : "transparent"
                    border.width: shownBig ? 1.5 : 0
                    border.color: C.Theme.good
                    opacity: off ? 0.5 : 1
                    Accessible.role: Accessible.ListItem
                    Accessible.name: (win.names[m.from] || "") + ", " + (m.name || "") + ": " + (tint ? m.what + " " : "") + (m.text || "")
                                     + (off ? ", " + qsTr("hidden on the stream") : "")

                    Rectangle {
                        visible: row.tint.length > 0
                        x: 0
                        y: 7
                        width: 3
                        height: parent.height - 14
                        radius: 2
                        color: row.tint || "white"
                    }

                    Image {
                        id: sign
                        x: 11
                        y: 7 + Math.round(win.size * 0.12)
                        width: Math.round(win.size * 1.15)
                        height: width
                        sourceSize: Qt.size(width * 2, height * 2)
                        source: row.m.from ? "qrc:/twitch/from-" + row.m.from + ".svg" : ""
                    }

                    Row {
                        id: marks
                        x: sign.x + sign.width + 7
                        y: sign.y
                        spacing: 4
                        Repeater {
                            model: (row.m.badges || []).filter((b) => !!win.badgeIcons[b])
                            Image {
                                required property string modelData
                                width: sign.width
                                height: width
                                sourceSize: Qt.size(width * 2, height * 2)
                                source: "qrc:/twitch/" + win.badgeIcons[modelData] + ".svg"
                            }
                        }
                    }

                    Text {
                        id: words
                        y: 7
                        x: marks.x + (marks.width > 0 ? marks.width + 7 : 0)
                        width: parent.width - x - 10
                        wrapMode: Text.Wrap
                        textFormat: Text.StyledText
                        font.pixelSize: win.size
                        font.weight: Font.Medium
                        font.strikeout: row.off
                        lineHeight: 1.25
                        color: C.Theme.text
                        function safe(text) {
                            return String(text || "").replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;");
                        }
                        // StyledText only for the bold name in its colour: strangers' words are escaped before they go in
                        text: "<b><font color=\"" + safe(row.m.color) + "\">" + safe(row.m.name) + "</font></b>&nbsp; "
                              + (row.tint ? "<font color=\"" + row.tint + "\">" + safe(row.m.what) + "</font>" + (row.m.text ? ": " + safe(row.m.text) : "")
                                          : safe(row.m.text))
                    }

                    MouseArea {
                        id: rowMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: win.chosenKey = row.picked ? "" : row.key
                    }
                }
            }

            ColumnLayout {
                visible: lines.count === 0
                anchors.centerIn: parent
                width: Math.min(parent.width - 30, 340)
                spacing: 12

                C.Icon {
                    Layout.alignment: Qt.AlignHCenter
                    iconName: "chat"
                    size: 30
                    color: C.Theme.textDim
                }
                Text {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    text: win.anyOn ? qsTr("Nobody has written yet. What your viewers write shows here.")
                                    : qsTr("No chat is connected yet. Settings › Chat shows how each one comes in.")
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                    color: C.Theme.textSoft
                }
                C.PillButton {
                    Layout.alignment: Qt.AlignHCenter
                    small: true
                    text: qsTr("Try it with test messages")
                    onClicked: win.chat.test()
                }
            }

            C.PillButton {
                visible: !list.atEnd && lines.count > 0
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 8
                small: true
                kind: "light"
                iconName: "chevron-down"
                text: qsTr("Newest")
                onClicked: list.positionViewAtEnd()
            }
        }

        // What can be done with the chosen message
        Rectangle {
            visible: !!win.chosen
            Layout.fillWidth: true
            implicitHeight: chosenColumn.implicitHeight + 24
            radius: 15
            color: C.Theme.raised
            border.width: 1
            border.color: C.Theme.lineStrong

            ColumnLayout {
                id: chosenColumn
                x: 12
                y: 12
                width: parent.width - 24
                spacing: 9

                Text {
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                    textFormat: Text.PlainText
                    text: win.chosen ? qsTr("%1 on %2").arg(win.chosen.name).arg(win.names[win.chosen.from]) : ""
                    font.pixelSize: 13
                    font.weight: Font.ExtraBold
                    color: C.Theme.textSoft
                }

                Flow {
                    Layout.fillWidth: true
                    spacing: 7

                    C.PillButton {
                        readonly property bool there: !!win.chosen && win.chat.big.key === win.chosen.key
                        small: true
                        kind: "primary"
                        iconName: "tv"
                        enabled: there || (!!win.chosen && !win.chosen.hidden)
                        text: there ? qsTr("Take it off the stream") : qsTr("Show big")
                        Accessible.description: qsTr("Large on the stream, for everybody watching")
                        onClicked: win.chat.showBig(there ? "" : win.chosen.key)
                    }
                    C.PillButton {
                        small: true
                        iconName: win.chosen && win.chosen.hidden ? "eye" : "block"
                        text: win.chosen && win.chosen.hidden ? qsTr("Show again") : qsTr("Hide on the stream")
                        onClicked: win.chat.hide(win.chosen.key, !win.chosen.hidden)
                    }
                    // The queue lets nobody in who has not opened its page: the link is what the viewer needs
                    C.PillButton {
                        visible: !!win.queue.on && !!win.queue.link && !!win.chosen
                            && win.chat.platforms.some((p) => p.id === win.chosen.from && p.writes)
                        small: true
                        iconName: "people"
                        text: qsTr("Send the queue's link")
                        Accessible.description: qsTr("Writes into the chat, to this viewer")
                        onClicked: {
                            win.chat.send("@" + (win.chosen.login || win.chosen.name) + " " + qsTr("Play with us, get in line here: %1").arg(win.queue.link));
                            win.chosenKey = "";
                        }
                    }
                    C.PillButton {
                        small: true
                        iconName: "copy"
                        text: qsTr("Copy")
                        onClicked: {
                            clipboard.text = win.chosen.text || win.chosen.what;
                            clipboard.selectAll();
                            clipboard.copy();
                            clipboard.text = "";
                            win.chosenKey = "";
                        }
                    }
                }
            }
        }

        Text {
            visible: text.length > 0
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            textFormat: Text.PlainText
            text: win.chat.problem || (win.chat.values.voice ? win.chat.voiceProblem : "")
            font.pixelSize: 13
            font.weight: Font.Bold
            color: "#ffc2d1"
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            C.Field {
                id: field
                Layout.fillWidth: true
                implicitHeight: 44
                enabled: win.writes.length > 0
                hint: enabled ? qsTr("Write to %1").arg(win.writes.join(qsTr(" and "))) : qsTr("Log in to Twitch to write here")
                maximumLength: 500
                Accessible.name: hint
                // The first Return begins to type, as in every field; from then on it sends
                Keys.onReturnPressed: readOnly ? readOnly = false : win.send()
                Keys.onEnterPressed: readOnly ? readOnly = false : win.send()
            }
            C.IconButton {
                iconName: "send"
                tip: qsTr("Send")
                enabled: field.enabled && field.text.trim().length > 0
                opacity: enabled ? 1 : 0.45
                onClicked: win.send()
            }
        }
    }
}
