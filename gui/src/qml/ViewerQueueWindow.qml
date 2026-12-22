import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import QtQuick.Window

import org.streetpea.chiaking

import "controls" as C

// The streamer's viewer queue (docs/viewer-queue.md) during a session: a window of its own beside the
// game picture, as the music is. The link and how viewers get in line, what everybody from the queue
// may use, who plays now with "Round over", who waits, each one's microphone, webcam and chat, and how
// the queue works. While it is open it holds the controller, as the friends panel does.
Window {
    id: win

    /** The stream view: gives the place of the game picture on screen. */
    required property Item view
    property bool open: false
    property bool holding: false

    readonly property var session: Chiaki.session
    readonly property var q: session ? (session.coplayQueue || ({})) : ({})
    readonly property bool on: !!q.on
    /** We run the host's queue for our stream (docs/viewer-queue.md, "A guest runs the queue"). */
    readonly property bool remote: !!q.remote
    readonly property string hostName: q.hostName || qsTr("the host")
    readonly property var playing: q.playing || []
    readonly property var line: q.line || []
    /** How many wait: who runs the host's queue gets at most the first 100 of the line. */
    readonly property int waiting: Math.max(line.length, q.lineCount || 0)

    // Copies any text: a text item is the one thing in QML that reaches the clipboard
    TextEdit {
        id: clipboard
        visible: false
    }

    function hold(on) {
        if (on === holding)
            return;
        holding = on;
        if (on)
            view.grabInput(null);
        else
            view.releaseInput();
    }

    function minutes(ms) {
        const m = Math.floor(Math.max(0, ms) / 60000);
        return m < 1 ? qsTr("less than a minute") : (m === 1 ? qsTr("1 min") : qsTr("%1 min").arg(m));
    }

    function clock(ms) {
        const s = Math.max(0, Math.ceil(ms / 1000));
        return Math.floor(s / 60) + ":" + (s % 60 < 10 ? "0" : "") + (s % 60);
    }

    /** "Since 9 min · browser" and the like, under a name. */
    function about(e) {
        const how = e.kind === "phone" ? qsTr("phone") : e.kind === "app" ? qsTr("app") : qsTr("browser");
        if (e.state === "called")
            return qsTr("Called, coming in · %1").arg(how);
        if (e.state === "playing")
            return e.away ? qsTr("Connection lost, may come back") : qsTr("Plays · %1").arg(how);
        return (e.ready ? qsTr("Controller ready") : qsTr("No controller yet")) + " · " + how;
    }

    transientParent: view.streamWindow
    flags: Qt.Tool | Qt.FramelessWindowHint
    color: "transparent"
    width: Math.min(620, Math.max(420, view.width - 40))
    height: Math.max(480, view.height - 80)
    x: view.streamGlobalX + view.width - width - 20
    y: view.streamGlobalY + 40
    visible: open && !!session && (session.coplayHosting || remote)

    onVisibleChanged: hold(visible)
    onOpenChanged: {
        if (open) {
            raise();
            requestActivate();
        } else if (view.streamWindow) {
            view.streamWindow.requestActivate();
        }
    }

    // A right of one player: lit when allowed, struck through when not, an amber ring when changed for this one
    component Right: Rectangle {
        id: right
        property string entry
        property int which
        property bool allowed
        property bool own
        property string iconName
        property string tip
        implicitWidth: 44
        implicitHeight: 34
        radius: 10
        color: allowed ? Qt.rgba(140 / 255, 82 / 255, 1, rightMouse.containsMouse ? 0.38 : 0.26)
                       : Qt.rgba(1, 1, 1, rightMouse.containsMouse ? 0.09 : 0.04)
        border.width: own ? 1.5 : 0
        border.color: C.Theme.wait
        Accessible.role: Accessible.CheckBox
        Accessible.name: tip
        Accessible.checked: allowed

        C.Icon {
            anchors.centerIn: parent
            iconName: right.iconName
            size: 17
            color: right.allowed ? "#e4d8ff" : "#6d6790"
        }
        Rectangle {
            visible: !right.allowed
            anchors.centerIn: parent
            width: 22
            height: 2
            radius: 1
            rotation: -45
            color: "#8d87b0"
        }
        Rectangle {
            visible: right.own
            width: 8
            height: 8
            radius: 4
            x: parent.width - 5
            y: -3
            color: C.Theme.wait
        }
        MouseArea {
            id: rightMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: win.session.coplayQueueOwn(right.entry, right.which, !right.allowed)
        }
        ToolTip.visible: rightMouse.containsMouse
        ToolTip.delay: 500
        ToolTip.text: tip
    }

    // One viewer: its place, its letter, its name and badges, what it is doing, its three rights, and out
    component Viewer: RowLayout {
        id: row
        property var e: ({})
        property bool numbered: false
        Layout.fillWidth: true
        spacing: 8

        Text {
            visible: row.numbered
            Layout.preferredWidth: 22
            horizontalAlignment: Text.AlignHCenter
            textFormat: Text.PlainText
            text: row.e.place || ""
            font.pixelSize: 13
            font.weight: Font.ExtraBold
            color: C.Theme.textDim
        }
        Rectangle {
            Layout.preferredWidth: 32
            Layout.preferredHeight: 32
            radius: 16
            color: Qt.hsla(((row.e.name || "?").charCodeAt(0) * 37 % 360) / 360, 0.65, 0.62, 1)
            Text {
                anchors.centerIn: parent
                textFormat: Text.PlainText
                text: (row.e.name || "?").charAt(0).toUpperCase()
                font.pixelSize: 14
                font.weight: Font.Black
                color: "#120e26"
            }
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 1
            RowLayout {
                spacing: 6
                Text {
                    textFormat: Text.PlainText
                    text: row.e.name || ""
                    elide: Text.ElideRight
                    Layout.maximumWidth: 180
                    font.pixelSize: 14
                    font.weight: Font.ExtraBold
                    color: C.Theme.text
                }
                Repeater {
                    model: [row.e.sub ? "SUB" : "", row.e.vip ? "VIP" : "", row.e.mod ? "MOD" : "", !row.e.twitch ? qsTr("typed name") : row.e.from === "youtube" ? "YouTube" : row.e.from === "tiktok" ? "TikTok" : ""].filter(s => s)
                    Rectangle {
                        required property string modelData
                        implicitWidth: badge.implicitWidth + 12
                        implicitHeight: 17
                        radius: 5
                        color: modelData === "VIP" ? Qt.rgba(240 / 255, 70 / 255, 155 / 255, 0.22)
                             : modelData === "SUB" || modelData === "MOD" ? Qt.rgba(169 / 255, 112 / 255, 1, 0.24) : Qt.rgba(1, 1, 1, 0.07)
                        Text {
                            id: badge
                            anchors.centerIn: parent
                            textFormat: Text.PlainText
                            text: parent.modelData
                            font.pixelSize: 10
                            font.weight: Font.Black
                            color: parent.modelData === "VIP" ? "#ffc3df" : parent.modelData.length <= 3 ? "#d9c4ff" : C.Theme.textDim
                        }
                    }
                }
            }
            Text {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                text: win.about(row.e)
                elide: Text.ElideRight
                font.pixelSize: 12
                font.weight: Font.DemiBold
                color: row.e.state === "playing" && row.e.away ? C.Theme.wait
                     : row.e.ready || row.e.state === "playing" ? "#9ce9c8" : "#f3cf86"
            }
        }
        Right { entry: row.e.id || ""; which: 0; allowed: !!row.e.mic; own: !!row.e.ownMic; iconName: "mic"; tip: qsTr("Microphone for %1").arg(row.e.name) }
        Right { entry: row.e.id || ""; which: 1; allowed: !!row.e.camera; own: !!row.e.ownCamera; iconName: "camera"; tip: qsTr("Webcam for %1").arg(row.e.name) }
        Right { entry: row.e.id || ""; which: 2; allowed: !!row.e.chat; own: !!row.e.ownChat; iconName: "chat"; tip: qsTr("Chat for %1").arg(row.e.name) }
        C.IconButton {
            small: true
            iconName: "close"
            tip: row.numbered ? qsTr("Take %1 out of the line").arg(row.e.name) : qsTr("End %1's turn").arg(row.e.name)
            onClicked: win.session.coplayQueueRemove(row.e.id)
        }
    }

    Rectangle {
        anchors.fill: parent
        radius: 22
        clip: true
        color: Qt.rgba(12 / 255, 10 / 255, 29 / 255, 0.97)
        border.width: 1
        border.color: Qt.rgba(1, 1, 1, 0.1)
        Keys.onEscapePressed: win.open = false

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 20
            spacing: 14

            // ------------------------------------------------ the head
            RowLayout {
                Layout.fillWidth: true
                spacing: 12
                Rectangle {
                    width: 40
                    height: 40
                    radius: 12
                    color: Qt.rgba(140 / 255, 82 / 255, 1, 0.18)
                    C.Icon {
                        anchors.centerIn: parent
                        iconName: "people"
                        size: 20
                        color: "#cdb8ff"
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0
                    Text {
                        text: qsTr("Viewer queue")
                        font.pixelSize: 20
                        font.weight: Font.ExtraBold
                        color: C.Theme.text
                    }
                    Text {
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        text: win.remote ? qsTr("Your viewers line up and play in %1's room, in turns.").arg(win.hostName)
                                         : qsTr("Your viewers line up and play with you, in turns.")
                        elide: Text.ElideRight
                        font.pixelSize: 12
                        color: C.Theme.textSoft
                    }
                }
                Text {
                    text: win.on ? qsTr("On") : qsTr("Off")
                    font.pixelSize: 14
                    font.weight: Font.ExtraBold
                    color: C.Theme.text
                }
                C.Toggle {
                    enabled: !!win.q.allowed || win.on
                    checked: win.on
                    Accessible.name: qsTr("Viewer queue on")
                    onToggled: win.session.coplayQueueOn(checked)
                }
                C.IconButton {
                    small: true
                    iconName: "close"
                    tip: qsTr("Close")
                    onClicked: win.open = false
                }
            }

            // Through a relay, or why not
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: relayText.implicitHeight + 18
                radius: 12
                color: win.q.allowed ? Qt.rgba(52 / 255, 211 / 255, 153 / 255, 0.07) : Qt.rgba(245 / 255, 185 / 255, 66 / 255, 0.08)
                border.width: 1
                border.color: win.q.allowed ? Qt.rgba(52 / 255, 211 / 255, 153 / 255, 0.28) : Qt.rgba(245 / 255, 185 / 255, 66 / 255, 0.3)
                Text {
                    id: relayText
                    anchors.fill: parent
                    anchors.margins: 9
                    anchors.leftMargin: 12
                    wrapMode: Text.WordWrap
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                    color: win.q.allowed ? "#bff3dd" : "#f6d28d"
                    textFormat: Text.PlainText
                    text: win.q.error ? win.q.error
                        : win.q.allowed ? (win.remote ? qsTr("Through %1's relay: nobody in the queue learns an address.").arg(win.hostName)
                                                      : qsTr("Through your relay: nobody in the queue learns your address."))
                        : (win.q.why || "")
                }
            }

            // A guest runs it for their stream: the host still may press everything, and take it back
            RowLayout {
                Layout.fillWidth: true
                visible: !win.remote && !!win.q.managerName
                spacing: 10
                Text {
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                    color: "#d9cbff"
                    textFormat: Text.PlainText
                    text: qsTr("%1 runs the queue from their app: the card is on their stream, \"!join\" works in their chat. You can still change everything here.").arg(win.q.managerName || "")
                }
                C.PillButton {
                    small: true
                    text: qsTr("Take it back")
                    onClicked: win.session.coplayQueueManager(0)
                }
            }

            Flickable {
                id: flick
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                contentWidth: width
                contentHeight: body.implicitHeight
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {}

                ColumnLayout {
                    id: body
                    width: flick.width - 8
                    spacing: 14

                    // ------------------------------------------------ the way in
                    C.SectionLabel { text: qsTr("Your link") }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: 38
                            radius: 10
                            color: C.Theme.field
                            border.width: 1
                            border.color: C.Theme.lineStrong
                            Text {
                                anchors.fill: parent
                                anchors.leftMargin: 12
                                anchors.rightMargin: 12
                                verticalAlignment: Text.AlignVCenter
                                elide: Text.ElideMiddle
                                font.family: C.Theme.mono
                                font.pixelSize: 13
                                font.weight: Font.Bold
                                color: "#e4dcff"
                                textFormat: Text.PlainText
                                text: win.q.link || qsTr("Turn the queue on to get its link")
                            }
                        }
                        C.PillButton {
                            small: true
                            enabled: !!win.q.link
                            iconName: copied.running ? "check" : "copy"
                            text: copied.running ? qsTr("Copied") : qsTr("Copy")
                            onClicked: {
                                clipboard.text = win.q.link;
                                clipboard.selectAll();
                                clipboard.copy();
                                clipboard.text = "";
                                copied.restart();
                            }
                            Timer { id: copied; interval: 1500 }
                        }
                    }
                    Text {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        font.pixelSize: 12
                        color: C.Theme.textDim
                        text: (win.q.roomLink ? qsTr("Your room link leads to the queue while it is on; the stream shows it with a QR code for phones.")
                                              : qsTr("Without a room link of your own (a membership) the link is a long one; the stream shows it with a QR code for phones."))
                              + " " + qsTr("Viewers type !join and the code their page shows in your chat, on Twitch or, with TikNova, on TikTok: that proves their name.")
                    }

                    // ------------------------------------------------ for everybody
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: everybody.implicitHeight + 20
                        radius: 14
                        color: Qt.rgba(1, 1, 1, 0.025)
                        border.width: 1
                        border.color: C.Theme.line
                        RowLayout {
                            id: everybody
                            anchors.fill: parent
                            anchors.margins: 10
                            anchors.leftMargin: 14
                            spacing: 10
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 1
                                Text {
                                    text: qsTr("For everybody from the queue")
                                    font.pixelSize: 14
                                    font.weight: Font.ExtraBold
                                    color: C.Theme.text
                                }
                                Text {
                                    Layout.fillWidth: true
                                    wrapMode: Text.WordWrap
                                    text: qsTr("What each one gets; a change here goes to all at once. In the lists, a click changes it for one.")
                                    font.pixelSize: 12
                                    color: C.Theme.textDim
                                }
                            }
                            Repeater {
                                model: [{ key: "mic", title: qsTr("Mic") }, { key: "camera", title: qsTr("Webcam") }, { key: "chat", title: qsTr("Chat") }]
                                ColumnLayout {
                                    required property var modelData
                                    spacing: 3
                                    Text {
                                        Layout.alignment: Qt.AlignHCenter
                                        textFormat: Text.PlainText
                                        text: parent.modelData.title
                                        font.pixelSize: 11
                                        font.weight: Font.Bold
                                        color: C.Theme.textDim
                                    }
                                    C.Toggle {
                                        Layout.alignment: Qt.AlignHCenter
                                        checked: !!win.q[parent.modelData.key]
                                        Accessible.name: parent.modelData.title
                                        onToggled: {
                                            const c = {};
                                            c[parent.modelData.key] = checked;
                                            win.session.coplayQueueSet(c);
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // ------------------------------------------------ who plays
                    Rectangle {
                        Layout.fillWidth: true
                        visible: win.on
                        implicitHeight: now.implicitHeight + 24
                        radius: 16
                        color: Qt.rgba(140 / 255, 82 / 255, 1, 0.06)
                        border.width: 1
                        border.color: Qt.rgba(140 / 255, 82 / 255, 1, 0.4)
                        ColumnLayout {
                            id: now
                            anchors.fill: parent
                            anchors.margins: 12
                            spacing: 6
                            Text {
                                Layout.fillWidth: true
                                wrapMode: Text.WordWrap
                                font.pixelSize: 14
                                font.weight: Font.ExtraBold
                                color: C.Theme.text
                                textFormat: Text.PlainText
                                text: qsTr("Playing now") + (win.q.round > 0
                                    ? "  ·  " + (win.q.roundLeft > 0 ? qsTr("Round %1, %2 left").arg(win.q.round).arg(win.clock(win.q.roundLeft))
                                                                    : qsTr("Round %1, for %2").arg(win.q.round).arg(win.minutes(win.q.roundStartedAgo)))
                                    : "")
                            }
                            Text {
                                visible: win.playing.length === 0
                                Layout.fillWidth: true
                                wrapMode: Text.WordWrap
                                font.pixelSize: 13
                                color: C.Theme.textDim
                                text: win.waiting === 0 ? qsTr("Nobody yet. As soon as somebody is in line, they are called.")
                                                            : qsTr("Calling the first ones…")
                            }
                            Repeater {
                                model: win.playing
                                Viewer {
                                    required property var modelData
                                    e: modelData
                                }
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                Layout.topMargin: 4
                                spacing: 10
                                C.PillButton {
                                    kind: "brand"
                                    iconName: "skip"
                                    enabled: win.waiting > 0 || win.playing.length > 0
                                    text: win.waiting > 0 ? qsTr("Round over: next %1").arg(Math.min(win.q.seats || 1, win.waiting))
                                                              : qsTr("Round over")
                                    onClicked: win.session.coplayQueueRoundOver()
                                }
                                Text {
                                    Layout.fillWidth: true
                                    wrapMode: Text.WordWrap
                                    font.pixelSize: 12
                                    color: C.Theme.textDim
                                    textFormat: Text.PlainText
                                    text: Chiaki.settings.queueKeyText ? qsTr("Or press %1, or a Stream Deck button").arg(Chiaki.settings.queueKeyText)
                                                                       : qsTr("Or a Stream Deck button")
                                }
                                C.PillButton {
                                    small: true
                                    iconName: "clock"
                                    enabled: win.playing.length > 0
                                    text: qsTr("Keep them a round")
                                    onClicked: win.session.coplayQueueKeepRound()
                                }
                            }
                        }
                    }

                    // ------------------------------------------------ who waits
                    Rectangle {
                        Layout.fillWidth: true
                        visible: win.on
                        implicitHeight: waits.implicitHeight + 24
                        radius: 16
                        color: Qt.rgba(1, 1, 1, 0.025)
                        border.width: 1
                        border.color: C.Theme.line
                        ColumnLayout {
                            id: waits
                            anchors.fill: parent
                            anchors.margins: 12
                            spacing: 6
                            Text {
                                Layout.fillWidth: true
                                font.pixelSize: 14
                                font.weight: Font.ExtraBold
                                color: C.Theme.text
                                textFormat: Text.PlainText
                                text: qsTr("In line") + "  ·  " + win.waiting + (win.q.subscribersFirst ? " · " + qsTr("subscribers and VIPs first") : "")
                            }
                            Text {
                                visible: win.waiting === 0
                                Layout.fillWidth: true
                                wrapMode: Text.WordWrap
                                font.pixelSize: 13
                                color: C.Theme.textDim
                                text: qsTr("Nobody waits. Put the link on your stream.")
                            }
                            Repeater {
                                model: win.line
                                Viewer {
                                    required property var modelData
                                    e: modelData
                                    numbered: true
                                }
                            }
                        }
                    }

                    // ------------------------------------------------ how it works
                    C.SectionLabel { text: qsTr("Turns") }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 12
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 1
                            Text { text: qsTr("Viewers at once"); font.pixelSize: 14; font.weight: Font.Bold; color: C.Theme.text }
                            Text {
                                Layout.fillWidth: true
                                wrapMode: Text.WordWrap
                                font.pixelSize: 12
                                color: C.Theme.textDim
                                text: (win.q.seats || 1) > 4
                                      ? qsTr("Many games only see 4 controllers. On a console, everybody plays on the one controller.")
                                      : qsTr("How many play with you in one round; on a console they share your one controller.")
                            }
                        }
                        C.Stepper {
                            from: 1
                            to: Math.max(1, win.q.seatsMost || 1)
                            value: Math.min(win.q.seats || 1, to)
                            onMoved: (n) => win.session.coplayQueueSet({ seats: n })
                        }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 6
                        Text { text: qsTr("A turn lasts"); font.pixelSize: 14; font.weight: Font.Bold; color: C.Theme.text }
                        C.Segmented {
                            readonly property var lengths: [5, 15, 30, 0]
                            model: [qsTr("5 min"), qsTr("15 min"), qsTr("30 min"), qsTr("No limit")]
                            currentIndex: Math.max(0, lengths.indexOf(win.q.turnMinutes || 0))
                            onActivated: (index) => win.session.coplayQueueSet({ turnMinutes: lengths[index] })
                        }
                        Text {
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            font.pixelSize: 12
                            color: C.Theme.textDim
                            text: (win.q.turnMinutes || 0) === 0 ? qsTr("No limit: until you press Round over, for whole rounds of a game.")
                                                                 : qsTr("The round ends by itself; Round over ends it sooner.")
                        }
                    }
                    C.ToggleRow {
                        Layout.fillWidth: true
                        title: qsTr("Subscribers first")
                        subtitle: qsTr("Subscribers, VIPs and moderators go ahead of the others")
                        checked: !!win.q.subscribersFirst
                        onToggled: win.session.coplayQueueSet({ subscribersFirst: checked })
                    }
                    C.ToggleRow {
                        Layout.fillWidth: true
                        title: qsTr("Skip who isn't there")
                        subtitle: qsTr("Who does not come in within a minute of being called loses the turn")
                        checked: win.q.skipAbsent !== false
                        onToggled: win.session.coplayQueueSet({ skipAbsent: checked })
                    }
                    C.ToggleRow {
                        Layout.fillWidth: true
                        title: qsTr("Only with a name from the chat")
                        subtitle: checked ? qsTr("Only who typed !join and their code in your chat is called")
                                          : qsTr("Off: a name typed on the page gets a turn too")
                        checked: !!win.q.twitchOnly
                        onToggled: win.session.coplayQueueSet({ twitchOnly: checked })
                    }
                    C.ToggleRow {
                        Layout.fillWidth: true
                        visible: win.on
                        title: qsTr("Newcomers may get in line")
                        subtitle: checked ? qsTr("Switch off to let only who waits play") : qsTr("Closed: nobody new gets in line")
                        checked: win.q.open !== false
                        onToggled: win.session.coplayQueueSet({ open: checked })
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 12
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 1
                            Text { text: qsTr("Round over key"); font.pixelSize: 14; font.weight: Font.Bold; color: C.Theme.text }
                            Text {
                                Layout.fillWidth: true
                                wrapMode: Text.WordWrap
                                font.pixelSize: 12
                                color: C.Theme.textDim
                                text: qsTr("Works while the game or another program is in front, only while the queue is on")
                            }
                        }
                        C.KeyButton {
                            key: Chiaki.settings.queueKey
                            own: "queue"
                            what: qsTr("Round over")
                            onChosen: (key) => Chiaki.settings.queueKey = key
                        }
                    }
                }
            }
        }
    }
}
