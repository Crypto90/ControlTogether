import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Window

import org.streetpea.chiaking

import "controls" as C

// Play Together in the stream menu: a panel beside the game picture. From the top: the
// room and its invites, who knocks, who controls, everybody who is here (with their
// webcam), one's own microphone, voices and webcam, and the chat. The host lets players
// in and out here; a click on a player opens what can be done with them, to the left of
// the panel where there is room. Scrolls where the window is too small for all of it.
Rectangle {
    id: panel

    /** Open the big chat (StreamChatPanel). */
    signal chatRequested()
    /** An emote went from the picker: the menu goes, so that it is seen playing. */
    signal emoteSent()
    /** Friends: the friends panel beside the picture (StreamFriendsWindow.qml). */
    signal friendsRequested()
    /** The shop (where the app has one, Main's showShop): a shelf ("emotes") or one item ("emotes:<pack>"). */
    signal shopRequested(string shelf, string item)
    /** Whether the app has a shop to open (then the emote picker's "More packs" opens it). */
    property bool shopAvailable: false
    /** The host's music player beside the picture (StreamMusicWindow.qml). */
    signal musicRequested()
    /** The viewer queue's window (docs/viewer-queue.md). */
    signal queueRequested()
    /** Voice & webcam: its settings page in front of the game (StreamSettingsWindow.qml). */
    signal voiceSettingsRequested()
    /** Your style (the emotes' settings): its page in front of the game. */
    signal styleSettingsRequested()
    /** Share something else, the room staying: the Host page in its switching way (Main.showHostDialog). */
    signal sourceRequested()

    readonly property var session: Chiaki.session
    readonly property bool active: !!session && session.coplayActive
    readonly property bool guest: !!session && session.coplayGuest
    readonly property bool voiceOn: active && session.coplayVoiceOn
    readonly property bool hosting: active && session.coplayHosting
    readonly property bool publicRoom: hosting && session.coplayPublic
    readonly property var players: active ? session.coplayPlayers : []
    readonly property var pending: hosting ? (session.coplayPending || []) : []
    readonly property var talking: active ? session.coplayTalking : ({})
    readonly property int camSerial: active ? session.coplayCamSerial : 0
    readonly property var messages: active ? (session.coplayChat || []) : []
    readonly property int unread: active ? session.coplayChatUnread : 0
    readonly property var hostPlayer: players.find((p) => p.host) || null
    /** Who controls: only the host. Guests watch then, whatever they may do otherwise. */
    readonly property bool hostOnly: active && session.coplayMixMode === 2

    /** Whether a player's buttons reach the console now: the host always, guests when allowed and not "Only me". */
    /** Each their own controller (a game on this computer): every player has a number. */
    readonly property bool eachOwn: active && session.coplayMixMode === 3

    function playsNow(p) {
        // Each their own controller: a guest without a controller of its own watches
        return !!p && (!!p.host || (!!p.canControl && !hostOnly && (!eachOwn || p.player > 0)));
    }

    /** Player tiles side by side: two in the side panel, more when it has the whole width. */
    property int tileColumns: 2
    /** Space between the panel's edge and what is in it. */
    readonly property int inset: 16
    /** How tall the panel wants to be. With Play Together on it takes all the height it is given. */
    readonly property int wantedHeight: Math.ceil(column.implicitHeight) + 2 * inset

    // The invites of the running session: one per way a friend can reach this computer
    readonly property string inviteLan: hosting ? (session.coplayInviteLan || session.coplayInvite || "") : ""
    readonly property string invitePublic: hosting ? (session.coplayInvitePublic || "") : ""
    readonly property string inviteIPv6: hosting ? (session.coplayInviteIPv6 || "") : ""
    /** The link everybody can open: the page for web browsers, which opens the app for one who has it. */
    readonly property string inviteWeb: hosting ? (session.coplayInviteWeb || "") : ""

    /** The line under the room's name: the game, who hosts, how many are here. */
    readonly property string roomLine: {
        if (!active)
            return "";
        let parts = [];
        const game = hosting ? (session.coplayRoomGame || "") : "";
        if (game.length > 0)
            parts.push(game);
        if (guest && hostPlayer && hostPlayer.name)
            parts.push(qsTr("Hosted by %1").arg(hostPlayer.name));
        parts.push(players.length === 1 ? qsTr("1 player") : qsTr("%1 players").arg(players.length));
        return parts.join(" · ");
    }

    // One colour per place in the session, the same as in the big chat
    readonly property var slotColors: ["#b18cff", "#00f2ff", "#34d399", "#f472b6", "#fbbf24", "#60a5fa", "#fb923c", "#a3e635", "#e879f9"]

    color: Qt.rgba(16 / 255, 13 / 255, 34 / 255, 0.96)
    radius: 22
    border.width: 1
    border.color: Qt.rgba(1, 1, 1, 0.10)

    // Sharing has started: now the public address is worth asking for. Asked a moment later: the
    // asking tells the session it changed, which would come back into this very property
    // ("Binding loop detected for property hosting")
    onHostingChanged: {
        if (hosting && Chiaki.settings.coplayLookupPublicAddress && (Chiaki.settings.coplayPublicLookupState || 0) === 0)
            Qt.callLater(() => {
                if (panel.hosting)
                    Chiaki.settings.coplayLookupPublicAddress();
            });
    }

    // Copies any text: a text item is the one thing in QML that reaches the clipboard
    TextEdit {
        id: clipboard
        visible: false
    }

    function copyText(text) {
        clipboard.text = text;
        clipboard.selectAll();
        clipboard.copy();
        clipboard.text = "";
        inviteCopied.restart();
    }

    function copyInvite() {
        // One invite: copy it. Several: ask which friend it is for.
        if (invitePublic.length === 0 && inviteIPv6.length === 0 && inviteWeb.length === 0) {
            session.coplayCopyInvite();
            inviteCopied.restart();
        } else {
            openMenu(inviteMenu, inviteButton, "below");
        }
    }

    function send() {
        if (!session || chatInput.text.trim().length === 0)
            return;
        session.coplaySendChat(chatInput.text);
        chatInput.text = "";
    }

    function openLink(link) {
        if (/^https?:\/\//i.test(link))
            Qt.openUrlExternally(link);
    }

    function escaped(text) {
        return String(text).replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;").replace(/"/g, "&quot;");
    }

    function nameOf(player) {
        return player ? (player.name || qsTr("Player %1").arg(player.slot + 1)) : "";
    }

    /** How tall a menu is, from its entries: right while it opens, before it has been laid out. */
    function menuHeight(m) {
        let h = m.topPadding + m.bottomPadding;
        for (let i = 0; i < m.count; ++i) {
            const item = m.itemAt(i);
            if (item && item.visible)
                h += item.height > 0 ? item.height : item.implicitHeight;
        }
        return h;
    }

    /**
     * Opens a menu next to `item` where there is room in the window: "below" it (lined up
     * with its right edge), "above" it, or "beside" it (to the right if that fits, else to
     * the left, else below). The menu itself keeps the last bit inside the window. It hangs
     * on `host` (the panel if not given), which stays while the menu is open. The menu has
     * to call its `placement` in onAboutToShow: only then do its entries know their size.
     */
    function openMenu(m, item, where, host) {
        const owner = host || panel;
        m.placement = () => placeMenu(m, item, where, owner);
        m.popup(owner, 0, 0);
    }

    function placeMenu(m, item, where, owner) {
        m.fit();
        const w = m.width;
        const h = menuHeight(m);
        const win = panel.Window.window;
        const winW = win ? win.width : 1e6;
        const winH = win ? win.height : 1e6;
        const p = item.mapToItem(null, 0, 0);
        let x = 0;
        let y = item.height + 6;
        if (where === "beside") {
            y = 0;
            if (p.x + item.width + 8 + w <= winW - 8) {
                x = item.width + 8;
            } else if (p.x - 8 - w >= 8) {
                x = -w - 8;
            } else {
                x = Math.round((item.width - w) / 2);
                y = item.height + 6;
            }
        } else {
            x = Math.round(item.width - w);
            if (where === "above" || (p.y + item.height + 6 + h > winH - 8 && p.y - 6 - h >= 8))
                y = -h - 6;
        }
        const q = item.mapToItem(owner, x, y);
        m.x = q.x;
        m.y = q.y;
    }

    function openPlayerMenu(tile) {
        playerMenu.slot = tile.player.slot;
        openMenu(playerMenu, tile, "beside");
    }

    function closeMenus() {
        inviteMenu.close();
        playerMenu.close();
    }

    /** Scrolls the panel so that an item that just got the focus can be seen. */
    function ensureVisible(item) {
        let inside = false;
        for (let p = item; p; p = p.parent) {
            if (p === column) {
                inside = true;
                break;
            }
        }
        if (!inside || flick.contentHeight <= flick.height)
            return;
        const r = item.mapToItem(flick.contentItem, 0, 0);
        const top = r.y - 12;
        const bottom = r.y + item.height + 12;
        if (top < flick.contentY)
            flick.contentY = Math.max(0, top);
        else if (bottom > flick.contentY + flick.height)
            flick.contentY = Math.min(flick.contentHeight - flick.height, bottom - flick.height);
    }

    // ------------------------------------------------------------ building blocks

    /** The small capital heading over a part of the panel. */
    component PanelLabel: C.SectionLabel {
        font.pixelSize: 11
        font.letterSpacing: 1.3
    }

    /** A line of a menu: an icon, the text, a tick for the one that is chosen. */
    component MenuEntry: C.MenuEntry {}

    /** The ground of every menu of the stream menu. */
    component MenuGround: Rectangle {
        implicitWidth: 220
        radius: 16
        color: C.Theme.popup
        border.width: 1
        border.color: C.Theme.lineStrong
    }

    component MenuLine: C.MenuLine {}

    /** One of one's own switches: an icon over a word. */
    component OwnSwitch: AbstractButton {
        id: sw
        property string iconName
        /** "bad" (switched off: muted), "good" (running: the webcam), "dim" (leaving), or neutral. */
        property string tone: ""

        Layout.fillWidth: true
        Layout.preferredWidth: 1
        implicitHeight: 50
        hoverEnabled: true
        focusPolicy: Qt.StrongFocus
        padding: 2
        font.pixelSize: 11
        font.weight: Font.Bold
        Accessible.name: text

        readonly property color foreground: tone === "bad" ? "#ffc2d1" : tone === "good" ? "#c9f7e3" : tone === "dim" ? "#d9d5f2" : C.Theme.text

        Keys.onPressed: (event) => C.FocusChain.handle(sw, event)

        background: Item {
            Rectangle {
                anchors.fill: parent
                radius: 12
                color: sw.tone === "bad" ? Qt.rgba(240 / 255, 70 / 255, 110 / 255, 0.16)
                     : sw.tone === "good" ? Qt.rgba(52 / 255, 211 / 255, 153 / 255, 0.16)
                     : Qt.rgba(1, 1, 1, sw.tone === "dim" ? 0.04 : 0.07)
                border.width: 1
                border.color: sw.tone === "bad" ? Qt.rgba(240 / 255, 70 / 255, 110 / 255, 0.5)
                            : sw.tone === "good" ? Qt.rgba(52 / 255, 211 / 255, 153 / 255, 0.5)
                            : Qt.rgba(1, 1, 1, sw.tone === "dim" ? 0.10 : 0.12)
            }

            Rectangle {
                anchors.fill: parent
                radius: 12
                color: "#ffffff"
                opacity: sw.down ? 0.12 : sw.hovered ? 0.06 : 0
            }

            Rectangle {
                anchors.fill: parent
                anchors.margins: -4
                radius: 15
                color: "transparent"
                border.width: 2
                border.color: C.Theme.focus
                visible: sw.visualFocus
            }
        }

        contentItem: Item {
            Column {
                anchors.centerIn: parent
                width: parent.width
                spacing: 4

                C.Icon {
                    anchors.horizontalCenter: parent.horizontalCenter
                    iconName: sw.iconName
                    size: 18
                    color: sw.foreground
                }

                Text {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    elide: Text.ElideRight
                    textFormat: Text.PlainText
                    text: sw.text
                    font: sw.font
                    color: sw.foreground
                }
            }
        }
    }

    /** A tag on a player's tile: LIVE, HOST, WEB, WATCHING, MUTED. */
    component Tag: Rectangle {
        property alias text: tagText.text
        implicitWidth: tagText.implicitWidth + 14
        implicitHeight: 17
        radius: 8.5

        Text {
            id: tagText
            textFormat: Text.PlainText
            anchors.centerIn: parent
            font.pixelSize: 9
            font.weight: Font.ExtraBold
            font.letterSpacing: 0.6
            color: "#ffffff"
        }
    }

    /** Three bars that move while somebody talks. */
    component TalkBars: Item {
        id: bars
        property bool running: false
        property real phase: 0
        implicitWidth: 13
        implicitHeight: 11

        NumberAnimation on phase {
            from: 0
            to: 1
            duration: 700
            loops: Animation.Infinite
            running: bars.running && bars.visible
        }

        Repeater {
            model: 3

            Rectangle {
                required property int index
                x: index * 5
                width: 3
                radius: 1.5
                height: Math.round(bars.height * (0.45 + 0.55 * (0.5 + 0.5 * Math.sin(2 * Math.PI * (bars.phase - index * 0.29)))))
                y: bars.height - height
                color: C.Theme.good
            }
        }
    }

    /** A player: their webcam, picture or initial, their name and what they do. */
    component PlayerTile: AbstractButton {
        id: tile
        required property int index
        readonly property var player: panel.players[index] || ({})
        readonly property bool you: !!player.you
        readonly property bool isTalking: !!panel.talking[String(player.slot)]
        readonly property bool isMuted: !!player.muted || !!player.silenced
        readonly property bool menuOpen: playerMenu.visible && playerMenu.slot === player.slot

        implicitHeight: 84
        padding: 0
        hoverEnabled: !you
        // One's own tile has nothing to choose
        focusPolicy: you ? Qt.NoFocus : Qt.StrongFocus
        Accessible.name: panel.nameOf(player)
        Accessible.description: you ? "" : qsTr("Click for more")

        Keys.onPressed: (event) => C.FocusChain.handle(tile, event)
        onClicked: if (!you) panel.openPlayerMenu(tile)

        HoverHandler {
            cursorShape: tile.you ? Qt.ArrowCursor : Qt.PointingHandCursor
        }

        background: Item {
            // Talking: a soft green glow around the ring
            Rectangle {
                anchors.fill: parent
                anchors.margins: -4
                radius: 14
                color: "transparent"
                border.width: 4
                border.color: Qt.rgba(52 / 255, 211 / 255, 153 / 255, 0.22)
                visible: tile.isTalking
            }

            Rectangle {
                anchors.fill: parent
                anchors.margins: -5
                radius: 15
                color: "transparent"
                border.width: 2
                border.color: C.Theme.focus
                visible: tile.visualFocus
            }
        }

        // Rounded without a shader: the webcam sits a little inside the rounded frame, as on the
        // game picture (StreamHud), so that its square corners never show
        contentItem: Item {
            Item {
                anchors.fill: parent

                Rectangle {
                    anchors.fill: parent
                    radius: 10
                    color: tile.hovered ? "#1a1630" : "#141126"
                }

                // The player's picture or initial; the webcam covers it while it runs
                C.Avatar {
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: 11
                    width: 40
                    height: 40
                    source: tile.player.avatarUrl || ""
                    name: tile.player.name || "?"
                }

                Image {
                    anchors.fill: parent
                    anchors.margins: 3
                    visible: !!tile.player.camera
                    cache: false
                    fillMode: Image.PreserveAspectCrop
                    source: tile.player.camera ? "image://coplaycam/" + tile.player.slot + "/" + panel.camSerial : ""
                }

                // Live right now, host, from a browser, only watching
                Row {
                    x: 6
                    y: 6
                    spacing: 4

                    Tag {
                        // Each their own controller: the player the game sees; a game computer's host
                        // with more controllers that are players of their own: each of them ("P1 P2")
                        visible: (tile.player.player || 0) > 0
                        color: Qt.rgba(14 / 255, 165 / 255, 233 / 255, 0.92)
                        text: [tile.player.player].concat(tile.player.localPlayers || [])
                              .map((n) => qsTr("P%1").arg(n)).join(" ")
                    }

                    Tag {
                        // Plays with mouse and keyboard in the game on the host's computer
                        visible: !!tile.player.keyMouse
                        color: Qt.rgba(99 / 255, 102 / 255, 241 / 255, 0.92)
                        text: qsTr("M+K")
                    }

                    Tag {
                        // Streams the session live (Twitch, say): everybody sees it
                        visible: !!tile.player.live
                        color: "#e91916"
                        text: qsTr("LIVE")
                    }

                    Tag {
                        // We are live and this player asked to be left out of streams: not in ours
                        visible: Chiaki.live.live && !!tile.player.noStreams && !tile.player.you
                        color: Qt.rgba(0, 0, 0, 0.65)
                        text: qsTr("NOT IN STREAM")
                    }

                    Tag {
                        visible: !!tile.player.host
                        color: Qt.rgba(122 / 255, 60 / 255, 245 / 255, 0.92)
                        text: qsTr("HOST")
                    }

                    Tag {
                        // Runs the host's viewer queue for their stream
                        visible: !!tile.player.runsQueue
                        color: Qt.rgba(167 / 255, 123 / 255, 255 / 255, 0.92)
                        text: qsTr("QUEUE")
                        Accessible.name: qsTr("Runs the viewer queue")
                    }

                    Tag {
                        // Supports the project (the host checked the key): a heart
                        visible: !!tile.player.supporter
                        color: Qt.rgba(255 / 255, 94 / 255, 91 / 255, 0.92)
                        text: "♥"
                        Accessible.name: qsTr("Supporter")
                    }

                    Tag {
                        // Joined from a web browser, without the app
                        visible: !!tile.player.web
                        color: Qt.rgba(16 / 255, 140 / 255, 98 / 255, 0.92)
                        text: qsTr("WEB")
                    }

                    Tag {
                        visible: !panel.playsNow(tile.player)
                        color: Qt.rgba(0, 0, 0, 0.65)
                        text: qsTr("WATCHING")
                    }
                }

                // Name and state along the bottom, rounded with the frame
                Item {
                    anchors {
                        left: parent.left
                        right: parent.right
                        bottom: parent.bottom
                        margins: 1
                    }
                    height: 24
                    clip: true

                    Rectangle {
                        anchors {
                            left: parent.left
                            right: parent.right
                            bottom: parent.bottom
                        }
                        height: parent.height + 12
                        radius: 9
                        color: Qt.rgba(0, 0, 0, 0.62)
                    }

                    RowLayout {
                        anchors {
                            fill: parent
                            leftMargin: 8
                            rightMargin: 7
                        }
                        spacing: 6

                        Text {
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                            textFormat: Text.PlainText
                            font.pixelSize: 12
                            font.weight: Font.ExtraBold
                            color: C.Theme.text
                            text: panel.nameOf(tile.player) + (tile.you ? qsTr(" (you)") : "")
                        }

                        // Plays along, or only watches (the host always plays); faint while
                        // no controller is connected (the keyboard counts as one)
                        C.Icon {
                            readonly property bool noPad: panel.playsNow(tile.player) && tile.player.controller === 0
                            visible: !tile.player.host
                            iconName: panel.playsNow(tile.player) ? "gamepad" : "eye"
                            size: 14
                            color: panel.playsNow(tile.player) ? "#cdb6ff" : C.Theme.textSoft
                            opacity: noPad ? 0.35 : 1
                            Accessible.name: noPad ? qsTr("No controller connected") : ""
                        }

                        Rectangle {
                            visible: tile.isMuted || !!tile.player.mutedHere
                            implicitWidth: mutedText.implicitWidth + 12
                            implicitHeight: 15
                            radius: 7.5
                            color: "#d93a61"

                            Text {
                                id: mutedText
                                anchors.centerIn: parent
                                font.pixelSize: 9
                                font.weight: Font.ExtraBold
                                font.letterSpacing: 0.5
                                color: "#ffffff"
                                text: tile.player.mutedHere && !tile.isMuted ? qsTr("MUTED HERE") : qsTr("MUTED")
                            }
                        }

                        TalkBars {
                            visible: !!tile.player.voice && !tile.isMuted && !tile.player.mutedHere && tile.isTalking
                            running: visible
                        }

                        // In voice chat, quiet
                        Rectangle {
                            visible: !!tile.player.voice && !tile.isMuted && !tile.player.mutedHere && !tile.isTalking
                            implicitWidth: 8
                            implicitHeight: 8
                            radius: 4
                            color: Qt.rgba(1, 1, 1, 0.35)
                        }
                    }
                }
            }

            // Talking, the open menu, who has the controller
            Rectangle {
                anchors.fill: parent
                radius: 10
                color: "transparent"
                border.width: tile.isTalking || tile.menuOpen || tile.player.inControl ? 2 : 1
                border.color: tile.isTalking ? C.Theme.good
                            : tile.menuOpen ? C.Theme.headingSoft
                            : tile.player.inControl ? C.Theme.brandFrom
                            : Qt.rgba(1, 1, 1, 0.12)
            }
        }
    }

    // ------------------------------------------------------------ the panel

    Flickable {
        id: flick
        anchors {
            fill: parent
            topMargin: 8
            bottomMargin: 8
        }
        clip: true
        contentWidth: width
        contentHeight: column.height + 2 * (panel.inset - 8)
        flickableDirection: Flickable.VerticalFlick
        boundsBehavior: Flickable.StopAtBounds
        // A thin bar in the panel's margin, there whenever not everything fits
        ScrollBar.vertical: ScrollBar {
            id: panelScroll
            policy: flick.contentHeight > flick.height + 1 ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
            padding: 3
            background: Item {}
            contentItem: Rectangle {
                implicitWidth: 4
                radius: 2
                color: Qt.rgba(1, 1, 1, panelScroll.pressed ? 0.4 : panelScroll.hovered ? 0.3 : 0.18)
            }
        }

        ColumnLayout {
            id: column
            x: panel.inset
            y: panel.inset - 8
            width: flick.width - 2 * panel.inset
            // The chat takes what is left
            height: Math.max(implicitHeight, flick.height - 2 * (panel.inset - 8))
            spacing: 10

            // ---------------------------------------- the room
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 8

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignTop
                        spacing: 2

                        Row {
                            visible: panel.publicRoom
                            spacing: 6

                            C.Icon {
                                anchors.verticalCenter: parent.verticalCenter
                                iconName: "globe"
                                size: 12
                                color: C.Theme.headingSoft
                            }

                            PanelLabel {
                                anchors.verticalCenter: parent.verticalCenter
                                text: qsTr("Public room")
                            }
                        }

                        Text {
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                            textFormat: Text.PlainText
                            font.pixelSize: 17
                            font.weight: Font.ExtraBold
                            color: C.Theme.text
                            text: panel.publicRoom && (panel.session.coplayRoomTitle || "").length > 0
                                  ? panel.session.coplayRoomTitle : qsTr("Play Together")
                        }

                        Text {
                            Layout.fillWidth: true
                            visible: text.length > 0
                            wrapMode: Text.WordWrap
                            textFormat: Text.PlainText
                            font.pixelSize: 12
                            color: C.Theme.textSoft
                            text: panel.roomLine
                        }
                    }

                    C.PillButton {
                        id: inviteButton
                        Layout.alignment: Qt.AlignTop
                        visible: panel.hosting
                        small: true
                        iconName: inviteCopied.running ? "check" : "copy"
                        text: inviteCopied.running ? qsTr("Copied") : qsTr("Invite")
                        Accessible.name: qsTr("Copy invite")
                        onClicked: panel.copyInvite()

                        Timer {
                            id: inviteCopied
                            interval: 1500
                        }
                    }

                    // A new invite, for when one went where it should not: the old ones stop working
                    C.IconButton {
                        id: newInviteButton
                        Layout.alignment: Qt.AlignTop
                        visible: panel.hosting
                        small: true
                        iconName: "refresh"
                        tip: qsTr("New invite")
                        onClicked: panel.openMenu(newInviteMenu, newInviteButton, "below")
                    }
                }

                // Reactions: an emote at your name and over everybody's picture (keys 1 to 8, or
                // the controller's Create held with the D-pad or a face button)
                C.EmotePicker {
                    id: emotePicker
                    Layout.fillWidth: true
                    Layout.topMargin: 4
                    visible: panel.active
                    owned: panel.active ? panel.session.coplayEmotePacks() : ["free"]
                    packId: Chiaki.settings.coplayEmotePack
                    soundsOn: Chiaki.settings.coplayEmoteSounds
                    showControllerHint: Chiaki.controllers.length > 0 && Chiaki.settings.coplayEmoteCombo
                    holdName: panel.session && panel.session.coplayEmoteWheel.holdName ? panel.session.coplayEmoteWheel.holdName : "Create"
                    onPackChosen: (pack) => Chiaki.settings.coplayEmotePack = pack
                    onSoundsToggled: Chiaki.settings.coplayEmoteSounds = !Chiaki.settings.coplayEmoteSounds
                    onSettingsRequested: panel.styleSettingsRequested()
                    onSent: (pack, index) => {
                        // Back to the game, where it plays
                        if (panel.session.coplaySendEmote(pack, index))
                            panel.emoteSent();
                    }
                    shopAvailable: panel.shopAvailable
                    onShopRequested: (pack) => panel.shopRequested(pack ? "" : "emotes", pack ? "emotes:" + pack : "")
                    // An earned pack (Kindred) is never sold: its button opens one's friends, to bring three
                    onGetPack: (pack) => {
                        if (pack === "kindred")
                            panel.friendsRequested();
                        else if (panel.shopAvailable)
                            panel.shopRequested("", "emotes:" + pack);
                        else
                            Qt.openUrlExternally(Chiaki.emotes ? Chiaki.emotes.shop(pack) : "https://ko-fi.com/crypto90/shop");
                    }
                }

                // What the room's music is now: the same card for everybody, with the controls for
                // the host (and for the others where the host lets them)
                C.NowPlaying {
                    id: nowPlaying
                    Layout.fillWidth: true
                    Layout.topMargin: 2
                    readonly property var music: panel.active ? (panel.session.coplayMusicNow || ({})) : ({})
                    visible: panel.active && ((music.kind || 0) > 0 || jam.length > 0)
                    now: music
                    upNext: panel.active ? (panel.session.coplayMusicUpNext || []) : []
                    mayChoose: panel.active && panel.session.coplayMusicMayChoose
                    jam: panel.active ? (panel.session.coplayMusicJam || "") : ""
                    jamMine: panel.hosting
                    onChooseRequested: (index, next) => panel.session.coplayMusicChoose(index, next)
                    onJamRequested: jamPopup.openFor(panel.session.coplayMusicJam || "")
                    // The player: the host's own list, or a friend's where the host lets friends play theirs
                    host: panel.active && panel.session.coplayMusicMayPlay
                    controls: !!music.mine || (!panel.hosting && !!music.guestsControl && !music.dj)
                    onToggleRequested: panel.hosting ? panel.session.coplayMusicToggle() : panel.session.coplayMusicPress("toggle")
                    onNextRequested: panel.hosting ? panel.session.coplayMusicNext() : panel.session.coplayMusicPress("next")
                    onPreviousRequested: panel.hosting ? panel.session.coplayMusicPrevious() : panel.session.coplayMusicPress("previous")
                    onSeekRequested: (ms) => panel.hosting ? panel.session.coplayMusicSeek(ms) : panel.session.coplayMusicPress("seek", ms)
                    onPlayerRequested: panel.musicRequested()
                }

                // The room code: twelve digits a friend can type instead of the invite
                RowLayout {
                    Layout.fillWidth: true
                    visible: panel.hosting && (panel.session.coplayRoomCode || "").length > 0
                    spacing: 8

                    C.Icon {
                        iconName: "hash"
                        size: 13
                        color: C.Theme.headingSoft
                    }

                    C.RoomCodeDigits {
                        id: roomCodeTiles
                        code: panel.session ? (panel.session.coplayRoomCode || "") : ""
                        secret: !!Chiaki.settings.streamerMode
                        size: 13
                    }

                    Item {
                        Layout.fillWidth: true
                    }

                    C.PillButton {
                        small: true
                        iconName: roomCodeCopied.running ? "check" : "copy"
                        text: roomCodeCopied.running ? qsTr("Copied") : qsTr("Room code")
                        Accessible.name: qsTr("Copy the room code")
                        ToolTip.visible: hovered
                        ToolTip.delay: 600
                        ToolTip.text: qsTr("Friends type it under Join in the app, or at play.controltogether.com.")
                        onClicked: {
                            panel.copyText(panel.session.coplayRoomCode);
                            roomCodeCopied.restart();
                            roomCodeTiles.flash();
                        }

                        Timer {
                            id: roomCodeCopied
                            interval: 1500
                        }
                    }
                }

                // Supporters: one's room link, which leads to this session while it runs
                RowLayout {
                    Layout.fillWidth: true
                    visible: panel.hosting && (panel.session.coplayRoomLink || "").length > 0
                    spacing: 8

                    Text {
                        text: "♥"
                        font.pixelSize: 13
                        color: "#ff8a87"
                    }

                    Text {
                        Layout.fillWidth: true
                        elide: Text.ElideMiddle
                        textFormat: Text.PlainText
                        font.pixelSize: 12
                        color: C.Theme.textSoft
                        text: (panel.session.coplayRoomLink || "").replace(/^https:\/\//, "")
                    }

                    C.PillButton {
                        small: true
                        iconName: roomLinkCopied.running ? "check" : "link"
                        text: roomLinkCopied.running ? qsTr("Copied") : qsTr("Room link")
                        Accessible.name: qsTr("Copy your room link")
                        onClicked: {
                            panel.copyText(panel.session.coplayRoomLink);
                            roomLinkCopied.restart();
                        }

                        Timer {
                            id: roomLinkCopied
                            interval: 1500
                        }
                    }
                }

                // Nobody else can come into this session
                Text {
                    Layout.fillWidth: true
                    visible: !!panel.session && !panel.active
                    wrapMode: Text.WordWrap
                    font.pixelSize: 13
                    color: C.Theme.textSoft
                    text: qsTr("Nobody can join this session: you chose Play. To play, talk and use the webcam with friends, choose Host on the start page instead.")
                }

                // The console sleeps and the room stays: who may, wakes it from here
                RowLayout {
                    Layout.fillWidth: true
                    visible: panel.active && !!panel.session && panel.session.coplayConsoleAsleep
                    spacing: 10

                    C.Icon {
                        iconName: "moon"
                        size: 22
                        color: "#c4b5fd"
                    }

                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        font.pixelSize: 13
                        color: C.Theme.textSoft
                        text: !!panel.session && panel.session.coplayWaking ? qsTr("Waking the console…")
                              : (!!panel.session && panel.session.coplayMayWake ? qsTr("The console is asleep. Wake it to play on.")
                                                                                 : qsTr("The console is asleep. The host can wake it."))
                    }

                    C.PillButton {
                        kind: "primary"
                        visible: !!panel.session && panel.session.coplayMayWake && !panel.session.coplayWaking
                        text: qsTr("Wake the console")
                        onClicked: panel.session.coplayWake()
                    }
                }

                // A guest the host lets play with mouse and keyboard: this window takes them for the game
                C.ToggleRow {
                    visible: panel.guest && panel.active && !!panel.session && panel.session.coplayKeyMouseAllowed
                    implicitHeight: 48
                    title: qsTr("Mouse and keyboard")
                    subtitle: checked ? qsTr("They go to the game. %1 opens this menu and lets go.").arg(Chiaki.settings.stringForStreamMenuShortcut())
                                      : qsTr("The host lets you play with them too")
                    checked: !!panel.session && panel.session.coplayKeyMouse
                    onToggled: panel.session.coplayKeyMouse = checked
                }

                // A guest the host lets control its computer (remote desktop): the pointer, clicks and every
                // key go there, the menu's shortcut stays
                C.ToggleRow {
                    visible: panel.guest && panel.active && !!panel.session && panel.session.coplayDesktopAllowed
                    implicitHeight: 48
                    title: qsTr("Control the computer")
                    subtitle: checked ? qsTr("Your pointer and keys go to the host's computer. %1 brings the menu.").arg(Chiaki.settings.stringForStreamMenuShortcut())
                                      : qsTr("The host lets you use their computer: your pointer and keys go there")
                    checked: !!panel.session && panel.session.coplayDesktopOn
                    onToggled: panel.session.coplayDesktopOn = checked
                }

                // The host of a game computer: its own mouse and keyboard there, over its picture, as a
                // guest's are (docs/remote-desktop.md). On by default on its desktop, off in Game Mode;
                // what the host switches is kept for that game computer and that mode (gcdesktop.h). Not for a
                // console, and not for this computer: the host sits at it. It wins over mouse and
                // keyboard as a controller, which play again once it is off
                C.ToggleRow {
                    readonly property string there: !!panel.session && panel.session.gameComputerName
                                                    ? panel.session.gameComputerName : qsTr("the game computer")
                    readonly property string menuKeys: Qt.platform.os === "osx" ? "⌘O" : "Ctrl+O"
                    visible: !panel.guest && !!panel.session && panel.session.gameComputer
                    title: qsTr("Control the game computer")
                    subtitle: Chiaki.settings.keyboardEnabled
                              ? qsTr("Your mouse and keyboard work on %1 over its picture, and play as a controller only while this is off. On by default on its desktop, off in Game Mode. %2 opens this menu.").arg(there).arg(menuKeys)
                              : qsTr("Your mouse and keyboard work on %1 over its picture. On by default on its desktop, off in Game Mode. %2 opens this menu.").arg(there).arg(menuKeys)
                    checked: !!panel.session && panel.session.gameComputerDesktop
                    onToggled: panel.session.gameComputerDesktop = checked
                }

                // A guest decides here, any time, whether picture and sound come to this computer
                C.ToggleRow {
                    visible: panel.guest && panel.active
                    implicitHeight: 48
                    title: qsTr("Picture and sound")
                    subtitle: checked ? qsTr("The game on this computer too, as the host sends it")
                                      : qsTr("Controller only: your controller plays along, rumble too")
                    checked: !!panel.session && panel.session.coplayVideoEnabled
                    onToggled: panel.session.coplayVideoEnabled = checked
                }

                Text {
                    readonly property string problem: panel.hosting ? (panel.session.coplayRoomProblem || "") : ""
                    Layout.fillWidth: true
                    visible: problem.length > 0
                    wrapMode: Text.WordWrap
                    font.pixelSize: 12
                    color: C.Theme.wait
                    textFormat: Text.PlainText
                    text: problem
                }

                // As a guest: whether the host has shown that it made the invite (docs/host-proof.md)
                Text {
                    readonly property string check: panel.guest && panel.active ? (panel.session.coplayHostCheck || "") : ""
                    Layout.fillWidth: true
                    visible: check.length > 0
                    wrapMode: Text.WordWrap
                    font.pixelSize: 12
                    color: C.Theme.textDim
                    textFormat: Text.PlainText
                    text: check
                }

                // While sharing: whether friends elsewhere get in without a forwarded port
                Text {
                    readonly property string reach: panel.hosting ? (panel.session.coplayReachText || "") : ""
                    Layout.fillWidth: true
                    visible: reach.length > 0
                    wrapMode: Text.WordWrap
                    font.pixelSize: 12
                    color: panel.hosting && panel.session.coplayReachGood ? C.Theme.textDim : C.Theme.wait
                    textFormat: Text.PlainText
                    text: reach
                }

                // The viewer queue: its own window, beside the game. Also for a guest the host lets run it
                RowLayout {
                    readonly property var q: !!panel.session ? (panel.session.coplayQueue || ({})) : ({})
                    readonly property bool remote: !panel.hosting && !!q.remote
                    Layout.fillWidth: true
                    visible: panel.hosting || remote
                    spacing: 10
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 1
                        Text {
                            text: qsTr("Viewer queue")
                            font.pixelSize: 14
                            font.weight: Font.Bold
                            color: C.Theme.text
                        }
                        Text {
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            font.pixelSize: 12
                            readonly property var q: parent.parent.q
                            readonly property int waiting: q.lineCount !== undefined ? q.lineCount : (q.line || []).length
                            color: q.on ? C.Theme.good : C.Theme.textDim
                            textFormat: Text.PlainText
                            text: q.on ? (q.managerName ? qsTr("%1 runs it · %2 playing, %3 in line").arg(q.managerName).arg((q.playing || []).length).arg(waiting)
                                                        : qsTr("On · %1 playing, %2 in line").arg((q.playing || []).length).arg(waiting))
                                 : parent.parent.remote ? qsTr("%1 lets you run their queue for your stream").arg(q.hostName || qsTr("The host"))
                                 : q.managerName ? qsTr("%1 runs it for their stream").arg(q.managerName)
                                 : qsTr("Your viewers line up and play with you, in turns")
                        }
                    }
                    C.PillButton {
                        small: true
                        iconName: "people"
                        text: qsTr("Open")
                        onClicked: panel.queueRequested()
                    }
                }

                C.ToggleRow {
                    id: lockRow
                    visible: panel.hosting
                    implicitHeight: 48
                    title: qsTr("Open to newcomers")
                    subtitle: checked ? qsTr("Switch off to keep the room as it is") : qsTr("Closed: nobody new gets in")
                    checked: panel.hosting && !panel.session.coplayLocked
                    onToggled: panel.session.coplayLocked = !checked
                }

                // Remote desktop for everybody on the friends list who joins, each proved by their friends
                // identity (docs/remote-desktop.md): this session only, private sessions only. Players the
                // host took it back from in their menu stay without it; the red bar's Stop switches it off.
                C.ToggleRow {
                    readonly property bool gameComputer: !!panel.session && panel.session.gameComputer
                    readonly property bool friendsOn: !!Chiaki.friends && Chiaki.friends.enabled
                    visible: panel.hosting && panel.session.coplayDesktopPossible
                    enabled: friendsOn || checked
                    title: gameComputer ? qsTr("Friends may control the game computer") : qsTr("Friends may control this computer")
                    subtitle: friendsOn || checked ? qsTr("Everybody on your friends list who joins directly with a current app can use the pointer and keys. Others: let them in their menu. Only for this session.")
                                                   : qsTr("Switch on friends first: only people on your friends list get it.")
                    checked: panel.hosting && panel.session.coplayFriendsDesktop
                    onToggled: panel.session.coplayFriendsDesktop = checked
                }

                // How many may be in, changed while playing; fewer than are in removes nobody
                RowLayout {
                    Layout.fillWidth: true
                    visible: panel.hosting
                    spacing: 12

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 1

                        Text {
                            id: playersTitle
                            Layout.fillWidth: true
                            text: qsTr("Room size")
                            font.pixelSize: 13
                            font.weight: Font.ExtraBold
                            color: C.Theme.text
                        }

                        Text {
                            readonly property int places: panel.hosting ? panel.session.coplayMaxGuests : 0
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            font.pixelSize: 12
                            color: panel.players.length > places + 1 ? C.Theme.wait : C.Theme.textDim
                            textFormat: Text.PlainText
                            text: (places === 1 ? qsTr("You and 1 friend") : qsTr("You and up to %1 friends").arg(places))
                                  + " · " + (panel.players.length > places + 1 ? qsTr("%1 here: nobody new gets in").arg(panel.players.length)
                                                                              : qsTr("%1 here").arg(panel.players.length))
                        }
                    }

                    C.Stepper {
                        Accessible.name: playersTitle.text
                        from: 2
                        // More with a relay, whose upload carries them
                        to: (panel.hosting ? (panel.session.coplayMaxGuestsLimit || 7) : 7) + 1
                        value: panel.hosting ? panel.session.coplayMaxGuests + 1 : 2
                        onMoved: (n) => panel.session.coplayMaxGuests = n - 1
                    }
                }

                // Open to newcomers: how they get in (the words of the room list)
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: panel.hosting && !panel.session.coplayLocked
                    spacing: 6

                    PanelLabel {
                        text: qsTr("Who gets in")
                    }

                    C.Segmented {
                        Layout.fillWidth: true
                        implicitHeight: 36
                        model: [qsTr("Ask to join"), qsTr("Join as viewers"), qsTr("Join and play")]
                        currentIndex: panel.hosting ? panel.session.coplayJoinPolicy : 0
                        onActivated: (index) => {
                            panel.session.coplayJoinPolicy = index;
                            // Kept for the next private session, as on phones
                            if (!panel.publicRoom)
                                Chiaki.settings.coplayPrivateJoinPolicy = index;
                        }
                        Accessible.name: qsTr("Who gets in")
                    }
                }

                // What is shared, and another source in the same room (the Host page in its switching way):
                // the friends wait a moment and come back by themselves, to the room as it was
                ColumnLayout {
                    readonly property var s: panel.session
                    readonly property string what: !panel.hosting ? ""
                        : s.coplayTalkOnly ? qsTr("Nothing: just talking")
                        : s.coplayConsoleAsleep ? qsTr("%1, asleep").arg(s.nickname || (s.ps5 ? "PS5" : "PS4"))
                        : s.gameComputer ? (s.gameComputerName || qsTr("Your game computer"))
                        : s.pcSource ? (s.pcSourceName ? qsTr("This computer: %1").arg(s.pcSourceName) : qsTr("This computer"))
                        : (s.nickname || (s.ps5 ? "PS5" : "PS4"))
                    Layout.fillWidth: true
                    visible: panel.hosting && !Chiaki.reconnecting
                    spacing: 6

                    PanelLabel {
                        text: qsTr("You share")
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10

                        Text {
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                            font.pixelSize: 14
                            font.weight: Font.DemiBold
                            color: C.Theme.text
                            textFormat: Text.PlainText
                            text: parent.parent.what
                        }

                        C.PillButton {
                            kind: "ghost"
                            small: true
                            text: qsTr("Change…")
                            onClicked: panel.sourceRequested()
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        font.pixelSize: 12
                        color: C.Theme.textDim
                        text: qsTr("Another console, this computer or a game computer, in the same room: your friends wait a moment and come back by themselves.")
                    }
                }

                // The bit rate while playing: This computer, a capture card and a game computer take it at
                // once (Settings keeps it for the next session); a console's is set as its stream starts
                ColumnLayout {
                    id: bitrateBox
                    readonly property var rate: panel.hosting ? (panel.session.coplayBitrate || ({})) : ({})
                    readonly property string kind: rate.kind || ""
                    readonly property bool live: kind === "pc" || kind === "card" || kind === "gc"
                    // While the handle is held: what it says, sent once it is let go
                    property int held: 0
                    // A console's Fixed chosen, its slider shown, nothing started anew yet
                    property bool consoleFixed: false
                    Layout.fillWidth: true
                    visible: kind.length > 0
                    spacing: 6

                    function choose(kbps) {
                        // A console takes another bit rate only as its stream starts: it starts anew, the room stays
                        if (kind === "console") {
                            if (kbps > 0 && kbps === rate.kbps)
                                return;
                            Chiaki.restartConsoleStream(kbps);
                            return;
                        }
                        panel.session.setCoPlayBitrate(kbps);
                        if (kind === "pc")
                            Chiaki.settings.coplayPcBitrate = kbps;
                        else if (kind === "gc")
                            Chiaki.settings.gameComputerBitrate = kbps;
                    }

                    PanelLabel {
                        text: qsTr("Bit rate")
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        visible: (bitrateBox.live && bitrateBox.kind !== "card") || (bitrateBox.kind === "console" && !Chiaki.reconnecting)
                        spacing: 12

                        C.Segmented {
                            Accessible.name: qsTr("Bit rate")
                            implicitHeight: 36
                            model: [qsTr("Auto"), qsTr("Fixed")]
                            currentIndex: bitrateBox.rate.auto && !bitrateBox.consoleFixed ? 0 : 1
                            // Fixed starts where it is now; a console's only shows its slider (starting its stream
                            // anew at the same rate would be for nothing), and starts anew once another is chosen
                            onActivated: (index) => {
                                if (bitrateBox.kind === "console") {
                                    bitrateBox.consoleFixed = index === 1;
                                    if (index === 0 && !bitrateBox.rate.auto)
                                        bitrateBox.choose(0);
                                    return;
                                }
                                bitrateBox.choose(index === 0 ? 0
                                    : Math.max(1, Math.round((bitrateBox.rate.kbps || bitrateBox.rate.autoKbps || 10000) / 1000)) * 1000);
                            }
                        }

                        C.ValueSlider {
                            id: bitrateSlider
                            Layout.fillWidth: true
                            visible: !bitrateBox.rate.auto || bitrateBox.consoleFixed
                            Accessible.name: qsTr("Bit rate in Mbit/s")
                            valueWidth: 84
                            from: 1
                            to: 100
                            stepSize: 1
                            value: pressed && bitrateBox.held ? bitrateBox.held / 1000 : (bitrateBox.rate.kbps || 1000) / 1000
                            valueText: qsTr("%1 Mbit/s").arg(Math.round(value))
                            onMoved: bitrateBox.held = Math.round(value) * 1000
                            onPressedChanged: {
                                if (!pressed && bitrateBox.held > 0) {
                                    bitrateBox.choose(bitrateBox.held);
                                    bitrateBox.held = 0;
                                }
                            }
                            // The keys (and a TV remote) move it a step at a time: each step taken at once
                            Keys.onReleased: (event) => {
                                if (bitrateBox.held > 0 && !pressed) {
                                    bitrateBox.choose(bitrateBox.held);
                                    bitrateBox.held = 0;
                                }
                            }
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        font.pixelSize: 12
                        color: C.Theme.textDim
                        readonly property real mbps: Math.round((bitrateBox.rate.kbps || 0) / 100) / 10
                        textFormat: Text.PlainText
                        text: bitrateBox.kind === "console"
                              ? (bitrateBox.rate.auto ? qsTr("%1 Mbit/s, as Settings, Stream quality says. Another one starts the console's stream anew: a few seconds without a picture, everybody stays.").arg(mbps)
                                                      : qsTr("%1 Mbit/s for this session. Another one starts the console's stream anew: a few seconds without a picture, everybody stays.").arg(mbps))
                              : bitrateBox.kind === "gc"
                              ? (bitrateBox.rate.auto ? qsTr("About %1 Mbit/s now, as the network allows. Changes at once.").arg(mbps)
                                                      : qsTr("%1 Mbit/s. Changes at once.").arg(mbps))
                              : bitrateBox.kind === "card"
                              ? qsTr("About %1 Mbit/s for the capture card's picture.").arg(mbps)
                              : bitrateBox.rate.relayKbps > 0 && (bitrateBox.rate.kbps || 0) >= bitrateBox.rate.relayKbps
                              ? qsTr("%1 Mbit/s, the most the relay asks for each friend. Changes at once.").arg(mbps)
                              : bitrateBox.rate.auto
                              ? qsTr("About %1 Mbit/s for each friend. Less plays better for friends on a phone or a slow connection. Changes at once.").arg(mbps)
                              : qsTr("At most %1 Mbit/s for each friend. Changes at once.").arg(mbps)
                    }
                }

                // This computer's sound while playing (the Host page's Sound): its capture starts anew with it
                ColumnLayout {
                    readonly property var sound: panel.hosting ? (panel.session.coplayPcSound || ({})) : ({})
                    Layout.fillWidth: true
                    visible: !!sound.available
                    spacing: 6

                    PanelLabel {
                        text: qsTr("Sound")
                    }

                    PcSoundChoice {
                        Layout.fillWidth: true
                        from: parent.sound.from || ({})
                        window: !!parent.sound.window
                        onChosen: (from) => {
                            panel.session.setCoPlayPcSound(from);
                            Chiaki.settings.coplayPcSound = from;
                        }
                    }
                }
            }

            // ---------------------------------------- who knocks
            Repeater {
                model: panel.pending.length

                Rectangle {
                    id: knock
                    required property int index
                    readonly property var knocker: panel.pending[index] || ({})

                    Layout.fillWidth: true
                    implicitHeight: knockRow.implicitHeight + 18
                    radius: 14
                    color: Qt.rgba(245 / 255, 185 / 255, 66 / 255, 0.11)
                    border.width: 1
                    border.color: Qt.rgba(245 / 255, 185 / 255, 66 / 255, 0.45)

                    RowLayout {
                        id: knockRow
                        anchors {
                            left: parent.left
                            right: parent.right
                            verticalCenter: parent.verticalCenter
                            leftMargin: 10
                            rightMargin: 9
                        }
                        spacing: 10

                        Rectangle {
                            Layout.preferredWidth: 32
                            Layout.preferredHeight: 32
                            radius: 16
                            gradient: Gradient {
                                GradientStop { position: 0.0; color: "#fb923c" }
                                GradientStop { position: 1.0; color: "#ea580c" }
                            }

                            Text {
                                anchors.centerIn: parent
                                font.pixelSize: 13
                                font.weight: Font.ExtraBold
                                color: "#2a0f02"
                                textFormat: Text.PlainText
                                text: (knock.knocker.name || "?").trim().charAt(0).toUpperCase()
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 1

                            Text {
                                Layout.fillWidth: true
                                elide: Text.ElideRight
                                textFormat: Text.PlainText
                                font.pixelSize: 13
                                font.weight: Font.ExtraBold
                                color: "#fde4a8"
                                text: qsTr("%1 wants to join").arg(knock.knocker.name || "?")
                            }

                            Text {
                                Layout.fillWidth: true
                                visible: !!knock.knocker.web
                                elide: Text.ElideRight
                                font.pixelSize: 11
                                color: "#d8c9a3"
                                text: qsTr("From a web browser")
                            }
                        }

                        C.PillButton {
                            kind: "success"
                            small: true
                            text: qsTr("Let in")
                            onClicked: panel.session.coplayAdmit(knock.knocker.id, true)
                        }

                        C.PillButton {
                            small: true
                            text: qsTr("No")
                            onClicked: panel.session.coplayAdmit(knock.knocker.id, false)
                        }
                    }
                }
            }

            // ---------------------------------------- who controls, and who plays when one plays at a time
            ColumnLayout {
                Layout.fillWidth: true
                visible: panel.hosting || whoPlays.visible
                spacing: 6

                PanelLabel {
                    visible: panel.hosting
                    text: qsTr("Who controls")
                }

                C.Segmented {
                    visible: panel.hosting
                    Layout.fillWidth: true
                    implicitHeight: 38
                    // Each their own controller only for a game on this computer: a console takes one
                    model: panel.hosting && panel.session.pcSource
                           ? [qsTr("Together"), qsTr("One at a time"), qsTr("Only me"), qsTr("Each their own")]
                           : [qsTr("Together"), qsTr("One at a time"), qsTr("Only me")]
                    Accessible.name: qsTr("Who controls")
                    currentIndex: panel.hosting ? panel.session.coplayMixMode : 0
                    onActivated: (index) => panel.session.coplayMixMode = index
                }

                Text {
                    visible: panel.hosting
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    font.pixelSize: 12
                    color: C.Theme.textDim
                    textFormat: Text.PlainText
                    text: [qsTr("Everybody's buttons count at the same time."), qsTr("One player at a time, the others rest."), qsTr("Your friends watch."),
                           qsTr("Every player is a player of their own: you 1, your friends 2, 3 and 4.")][panel.hosting ? panel.session.coplayMixMode : 0] || ""
                }

                WhoPlays {
                    id: whoPlays
                    Layout.fillWidth: true
                    Layout.topMargin: panel.hosting ? 6 : 0
                    session: panel.session
                    hosting: panel.hosting
                    players: panel.players
                }
            }

            // ---------------------------------------- everybody
            ColumnLayout {
                Layout.fillWidth: true
                visible: panel.active && panel.players.length > 0
                spacing: 6

                PanelLabel {
                    text: panel.players.length > 1 ? qsTr("Players · click one for more") : qsTr("Players")
                }

                Grid {
                    id: tiles
                    Layout.fillWidth: true
                    columns: Math.max(1, panel.tileColumns)
                    spacing: 8
                    readonly property int tileWidth: Math.floor((width - (columns - 1) * spacing) / columns)

                    // By place, not by player: the tiles stay (and keep the focus) while the
                    // players' states change, and only come and go with the players
                    Repeater {
                        model: panel.players.length

                        PlayerTile {
                            width: tiles.tileWidth
                        }
                    }
                }

                // The overlay leaves them out as our own stream does; what else OBS takes from this computer has them
                Text {
                    Layout.fillWidth: true
                    visible: Chiaki.overlayUrl.length > 0 && panel.players.some((p) => !!p.noStreams && !p.you)
                    wrapMode: Text.WordWrap
                    font.pixelSize: 12
                    color: C.Theme.textSoft
                    text: qsTr("Somebody here asked to be left out of streams. The OBS overlay leaves them out. If OBS captures this window or the computer's sound, they are in it.")
                }
            }

            // ---------------------------------------- one's own microphone, voices and webcam
            RowLayout {
                Layout.fillWidth: true
                visible: panel.active
                spacing: 6

                OwnSwitch {
                    id: voiceButton
                    visible: !panel.voiceOn
                    iconName: "headphones"
                    text: qsTr("Join voice chat")
                    onClicked: panel.session.coplayVoiceOn = true
                }

                OwnSwitch {
                    id: micButton
                    readonly property bool muted: panel.active && panel.session.coplayMicMuted
                    visible: panel.voiceOn
                    iconName: muted ? "mic-off" : "mic"
                    tone: muted ? "bad" : ""
                    text: muted ? qsTr("Mic muted") : qsTr("Mic on")
                    onClicked: panel.session.coplayMicMuted = !panel.session.coplayMicMuted
                }

                OwnSwitch {
                    id: soundButton
                    readonly property bool deafened: panel.active && panel.session.coplayDeafened
                    visible: panel.voiceOn
                    iconName: deafened ? "speaker-off" : "headphones"
                    tone: deafened ? "bad" : ""
                    text: deafened ? qsTr("Voices off") : qsTr("Voices on")
                    onClicked: panel.session.coplayDeafened = !panel.session.coplayDeafened
                }

                OwnSwitch {
                    id: camButton
                    readonly property bool running: panel.active && panel.session.coplayCameraOn
                    iconName: "camera"
                    tone: running ? "good" : ""
                    text: running ? qsTr("Webcam on") : qsTr("Webcam off")
                    onClicked: panel.session.coplayCameraOn = !panel.session.coplayCameraOn
                }

                OwnSwitch {
                    id: leaveVoiceButton
                    visible: panel.voiceOn
                    iconName: "leave"
                    tone: "dim"
                    text: qsTr("Leave voice")
                    Accessible.name: qsTr("Leave voice chat")
                    onClicked: panel.session.coplayVoiceOn = false
                }
            }

            // ---------------------------------------- the rest of voice and webcam, and friends
            // As on the page for web browsers: the others' volume, the webcam's size and being
            // left out of streams on the settings page of that name, in front of the game. Onto a
            // second line where the panel is narrow (the music's program name can be long)
            Flow {
                Layout.fillWidth: true
                visible: panel.active
                spacing: 8

                C.PillButton {
                    small: true
                    implicitHeight: 30
                    iconName: "sliders"
                    text: qsTr("Voice & webcam…")
                    onClicked: panel.voiceSettingsRequested()
                }

                C.PillButton {
                    visible: !!Chiaki.friends && Chiaki.friends.enabled
                    small: true
                    implicitHeight: 30
                    iconName: "people"
                    text: qsTr("Friends")
                    Accessible.name: qsTr("Open your friends")
                    onClicked: panel.friendsRequested()
                }

                // The room's music: the host shares a program's sound, everybody else hears it and
                // switches it off for themselves here (the volume is on Voice & webcam)
                C.PillButton {
                    id: musicButton
                    readonly property bool shared: panel.active && panel.session.coplayMusicShared
                    readonly property bool muted: Chiaki.settings.coplayMusicMuted
                    // A friend the host lets play music to the room: the menu, as the host has it
                    readonly property bool mayPlay: panel.active && !panel.hosting && panel.session.coplayMusicMayPlay
                    visible: panel.active && (panel.hosting || shared || mayPlay)
                    small: true
                    implicitHeight: 30
                    iconName: panel.hosting || mayPlay || !muted ? "music" : "speaker-off"
                    text: panel.hosting ? (shared ? qsTr("Music: %1").arg(panel.session.coplayMusicTitle) : qsTr("Music…"))
                        : mayPlay ? qsTr("Music…")
                        : (muted ? qsTr("Music off") : qsTr("Music on"))
                    Accessible.name: panel.hosting ? qsTr("Share music with the room")
                                                   : (muted ? qsTr("Switch the room's music on") : qsTr("Switch the room's music off"))
                    onClicked: {
                        if (panel.hosting || mayPlay) {
                            musicMenu.programs = panel.session.coplayMusicPrograms();
                            panel.openMenu(musicMenu, musicButton, "below");
                        } else {
                            Chiaki.settings.coplayMusicMuted = !muted;
                            // On at no volume would still be silent: back to the usual level
                            if (muted && Chiaki.settings.coplayMusicVolume === 0)
                                Chiaki.settings.coplayMusicVolume = 70;
                        }
                    }
                }
            }

            // ---------------------------------------- the chat
            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: panel.active
                spacing: 8

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    Layout.bottomMargin: 2
                    color: C.Theme.line
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    PanelLabel {
                        text: qsTr("Chat")
                    }

                    Rectangle {
                        visible: panel.unread > 0
                        implicitWidth: Math.max(18, unreadText.implicitWidth + 12)
                        implicitHeight: 18
                        radius: 9
                        color: "#d92f7f"

                        Text {
                            id: unreadText
                            anchors.centerIn: parent
                            font.pixelSize: 10
                            font.weight: Font.ExtraBold
                            color: "#ffffff"
                            textFormat: Text.PlainText
                            // A message that mentions you: "@"
                            text: panel.session && panel.session.coplayChatMentioned ? "@" : panel.unread > 99 ? "99+" : panel.unread
                        }
                    }

                    Item {
                        Layout.fillWidth: true
                    }

                    Text {
                        font.pixelSize: 11
                        color: C.Theme.textDim
                        // Ctrl+T, ⌘T on a Mac: the stream window's shortcut for the big chat
                        text: Qt.platform.os === "osx" ? "⌘T" : "Ctrl+T"
                    }

                    C.PillButton {
                        id: chatOpenButton
                        small: true
                        implicitHeight: 30
                        iconName: "chat"
                        text: qsTr("Open big")
                        Accessible.name: qsTr("Open the chat")
                        onClicked: panel.chatRequested()
                    }

                }

                // The last messages, newest at the bottom; older ones go out at the top
                Item {
                    id: chatView
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.minimumHeight: 56
                    Layout.preferredHeight: 76
                    clip: true

                    Text {
                        anchors {
                            left: parent.left
                            right: parent.right
                            bottom: parent.bottom
                        }
                        visible: panel.messages.length === 0
                        wrapMode: Text.WordWrap
                        font.pixelSize: 12
                        color: C.Theme.textDim
                        text: qsTr("No messages yet. Say hi!")
                    }

                    Column {
                        anchors {
                            left: parent.left
                            right: parent.right
                            bottom: parent.bottom
                        }
                        spacing: 4

                        Repeater {
                            model: panel.messages.slice(-30)

                            Text {
                                required property var modelData
                                width: parent ? parent.width : 0
                                wrapMode: Text.Wrap
                                textFormat: Text.StyledText
                                font.pixelSize: 13
                                color: "#e7e4fa"
                                linkColor: C.Theme.focus
                                opacity: modelData.pending ? 0.55 : 1
                                text: "<b><font color=\"" + panel.slotColors[modelData.slot % panel.slotColors.length] + "\">"
                                      + panel.escaped(modelData.name || qsTr("Player %1").arg(modelData.slot + 1))
                                      + "</font></b>&nbsp; " + (modelData.html || "")
                                      + (modelData.failed ? " <font color=\"#f0466e\">· " + qsTr("not sent") + "</font>" : "")
                                onLinkActivated: (link) => panel.openLink(link)

                                HoverHandler {
                                    cursorShape: parent.hoveredLink ? Qt.PointingHandCursor : Qt.ArrowCursor
                                }
                            }
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 40
                    radius: 12
                    color: C.Theme.field
                    border.width: chatInput.activeFocus ? 2 : 1
                    border.color: chatInput.activeFocus ? C.Theme.focus : Qt.rgba(1, 1, 1, 0.10)

                    RowLayout {
                        anchors {
                            fill: parent
                            leftMargin: 12
                            rightMargin: 4
                        }
                        spacing: 6

                        // Return starts writing (and sends), as everywhere with the controller
                        C.TextField {
                            id: chatInput
                            Layout.fillWidth: true
                            implicitHeight: 36
                            leftPadding: 0
                            rightPadding: 0
                            topPadding: 0
                            bottomPadding: 0
                            verticalAlignment: TextInput.AlignVCenter
                            font.pixelSize: 13
                            color: C.Theme.text
                            maximumLength: 400
                            selectByMouse: true
                            Accessible.name: qsTr("Message to everybody")
                            onAccepted: panel.send()

                            background: Item {
                                Text {
                                    anchors {
                                        left: parent.left
                                        right: parent.right
                                        verticalCenter: parent.verticalCenter
                                    }
                                    visible: chatInput.length === 0 && chatInput.preeditText.length === 0
                                    elide: Text.ElideRight
                                    font.pixelSize: 13
                                    color: C.Theme.textDim
                                    text: qsTr("Message everybody…")
                                }
                            }
                        }

                        AbstractButton {
                            id: sendButton
                            implicitWidth: 32
                            implicitHeight: 32
                            enabled: chatInput.text.trim().length > 0
                            hoverEnabled: true
                            focusPolicy: Qt.StrongFocus
                            Accessible.name: qsTr("Send")
                            Keys.onPressed: (event) => C.FocusChain.handle(sendButton, event)
                            onClicked: panel.send()

                            background: Rectangle {
                                radius: 9
                                color: sendButton.enabled ? Qt.lighter(C.Theme.button, sendButton.down ? 0.9 : sendButton.hovered ? 1.12 : 1)
                                                          : Qt.rgba(1, 1, 1, 0.08)
                                border.width: sendButton.visualFocus ? 2 : 0
                                border.color: C.Theme.focus
                            }

                            contentItem: Item {
                                C.Icon {
                                    anchors.centerIn: parent
                                    iconName: "send"
                                    size: 15
                                    color: sendButton.enabled ? "#ffffff" : C.Theme.textDim
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // ------------------------------------------------------------ menus

    // Hosting: which program's sound the room hears as music
    C.Menu {
        id: musicMenu
        property var placement: null
        property var programs: []
        readonly property string unsupported: panel.active ? panel.session.coplayMusicUnsupported : ""
        onAboutToShow: if (placement) placement()
        padding: 6
        font.pixelSize: 14
        background: MenuGround {}

        // The music player: files from this computer
        MenuEntry {
            iconName: "folder"
            chosen: panel.active && panel.session.coplayMusicFiles
            text: qsTr("Your own music…")
            detail: panel.hosting ? qsTr("Music files from this computer, played to the room")
                                  : qsTr("Music files from this computer, played to everybody: the last who starts plays")
            onTriggered: panel.musicRequested()
        }

        MenuLine {}

        MenuEntry {
            visible: musicMenu.unsupported.length > 0
            enabled: false
            iconName: "music"
            text: musicMenu.unsupported
        }

        MenuEntry {
            visible: musicMenu.unsupported.length === 0 && musicMenu.programs.length === 0
            enabled: false
            iconName: "music"
            text: qsTr("No program to share")
            detail: qsTr("Open the music player first: its window has to be open.")
        }

        Instantiator {
            model: musicMenu.unsupported.length > 0 ? [] : musicMenu.programs
            delegate: MenuEntry {
                required property var modelData
                // Linux names the program as it calls itself, elsewhere its file says it
                readonly property string name: modelData.kind === "program" ? modelData.title
                                             : (modelData.app || "").replace(/\.exe$/i, "")
                iconName: "music"
                text: name.length > 0 ? name : modelData.title
                detail: name.length > 0 && modelData.title !== name ? modelData.title : ""
                chosen: panel.active && panel.session.coplayMusicShared && !panel.session.coplayMusicFiles && panel.session.coplayMusicTitle === text
                onTriggered: panel.session.coplayShareMusic(modelData)
            }
            onObjectAdded: (index, object) => musicMenu.insertItem(index + 4, object)
            onObjectRemoved: (index, object) => musicMenu.removeItem(object)
        }

        MenuLine {}

        // A friend: whether the room's music is heard here
        MenuEntry {
            visible: !panel.hosting
            enabled: visible
            iconName: Chiaki.settings.coplayMusicMuted ? "speaker-off" : "music"
            chosen: !Chiaki.settings.coplayMusicMuted
            text: qsTr("Hear the room's music")
            detail: Chiaki.settings.coplayMusicMuted ? qsTr("Off: it is not even sent to you") : qsTr("On: at your Music volume")
            onTriggered: {
                Chiaki.settings.coplayMusicMuted = !Chiaki.settings.coplayMusicMuted;
                if (!Chiaki.settings.coplayMusicMuted && Chiaki.settings.coplayMusicVolume === 0)
                    Chiaki.settings.coplayMusicVolume = 70;
            }
        }

        MenuEntry {
            visible: panel.hosting
            enabled: visible
            iconName: "broadcast"
            chosen: Chiaki.settings.coplayMusicInStreams
            text: qsTr("Music in live streams")
            detail: chosen ? qsTr("On: yours and the players' streams carry it")
                           : qsTr("Off: most music may not be streamed")
            onTriggered: Chiaki.settings.coplayMusicInStreams = !Chiaki.settings.coplayMusicInStreams
        }

        MenuEntry {
            visible: panel.hosting
            enabled: visible
            iconName: "link"
            chosen: panel.active && (panel.session.coplayMusicJam || "").length > 0
            text: qsTr("Share your Spotify Jam…")
            detail: qsTr("Friends listen along in Spotify, from a button in the room")
            onTriggered: jamPopup.openFor(panel.session.coplayMusicJam || "")
        }

        MenuEntry {
            visible: panel.hosting
            enabled: visible
            iconName: "music"
            chosen: Chiaki.settings.coplayGuestsPlayMusic
            text: qsTr("Guests play music to the room")
            detail: chosen ? qsTr("On: friends play their own music to everybody, the last who starts")
                           : qsTr("Off: only you play music to the room")
            onTriggered: Chiaki.settings.coplayGuestsPlayMusic = !Chiaki.settings.coplayGuestsPlayMusic
        }

        MenuEntry {
            visible: panel.hosting
            enabled: visible
            iconName: "people"
            chosen: Chiaki.settings.coplayGuestsControlMusic
            text: qsTr("Guests control the music")
            detail: chosen ? qsTr("On: friends play, pause and skip your music too")
                           : qsTr("Off: only you play, pause and skip it")
            onTriggered: Chiaki.settings.coplayGuestsControlMusic = !Chiaki.settings.coplayGuestsControlMusic
        }

        MenuEntry {
            // Hosting: what plays; a friend: their own, where it plays
            visible: panel.active && (panel.hosting ? panel.session.coplayMusicShared
                                                    : (!!panel.session.coplayMusicNow && !!panel.session.coplayMusicNow.mine))
            enabled: visible
            iconName: "speaker-off"
            text: panel.hosting ? qsTr("Stop the music") : qsTr("Stop playing your music")
            onTriggered: panel.session.coplayStopMusic()
        }
    }

    // Hosting: the link of our Spotify Jam, for the friends' "Join the Jam"
    Popup {
        id: jamPopup
        parent: panel
        anchors.centerIn: parent
        width: Math.min(panel.width - 24, 420)
        modal: true
        focus: true
        padding: 18
        property string problem: ""
        function openFor(link) {
            jamField.text = link;
            problem = "";
            open();
            jamField.forceActiveFocus();
        }
        function save(link) {
            if (panel.session.coplaySetMusicJam(link))
                close();
            else
                problem = qsTr("That is no Spotify link. In Spotify: Start a Jam, then Share → Copy link.");
        }
        background: Rectangle {
            radius: 18
            color: C.Theme.popup
            border.width: 1
            border.color: C.Theme.lineStrong
        }
        contentItem: ColumnLayout {
            spacing: 10
            Text {
                text: qsTr("Your Spotify Jam")
                font.pixelSize: 17
                font.weight: Font.ExtraBold
                color: C.Theme.text
            }
            Text {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: qsTr("Start a Jam in Spotify (Premium), choose Share → Copy link, and paste it here. Everybody in the room gets Join the Jam, and listens along in Spotify on their own account.")
                font.pixelSize: 13
                color: C.Theme.textSoft
            }
            TextField {
                id: jamField
                Layout.fillWidth: true
                placeholderText: "https://spotify.link/…"
                selectByMouse: true
                onAccepted: jamPopup.save(text)
            }
            Text {
                Layout.fillWidth: true
                visible: jamPopup.problem.length > 0
                wrapMode: Text.WordWrap
                textFormat: Text.PlainText
                text: jamPopup.problem
                font.pixelSize: 12
                color: C.Theme.bad
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                C.PillButton {
                    visible: (panel.session && panel.session.coplayMusicJam || "").length > 0
                    small: true
                    kind: "danger"
                    text: qsTr("Remove")
                    onClicked: jamPopup.save("")
                }
                Item { Layout.fillWidth: true }
                C.PillButton {
                    small: true
                    text: qsTr("Cancel")
                    onClicked: jamPopup.close()
                }
                C.PillButton {
                    small: true
                    kind: "primary"
                    text: qsTr("Share")
                    onClicked: jamPopup.save(jamField.text)
                }
            }
        }
    }

    C.Menu {
        id: inviteMenu
        property var placement: null
        onAboutToShow: if (placement) placement()
        padding: 6
        font.pixelSize: 14
        background: MenuGround {}

        // The link everybody can open comes first; the others are for the app only
        MenuEntry {
            visible: panel.inviteWeb.length > 0
            enabled: visible
            iconName: "link"
            text: qsTr("Link for everybody: opens in any browser")
            onTriggered: panel.copyText(panel.inviteWeb)
        }

        MenuLine {
            visible: panel.inviteWeb.length > 0
        }

        MenuEntry {
            // With a relay both lead there: one entry is enough
            visible: panel.inviteLan.length > 0 && panel.inviteLan !== panel.invitePublic
            enabled: visible
            iconName: "home"
            text: qsTr("For the app, in the same network")
            onTriggered: panel.copyText(panel.inviteLan)
        }

        MenuEntry {
            visible: panel.invitePublic.length > 0
            enabled: visible
            iconName: "globe"
            text: panel.inviteLan === panel.invitePublic ? qsTr("For the app, at home or elsewhere")
                                                         : qsTr("For the app, over the internet")
            onTriggered: panel.copyText(panel.invitePublic)
        }

        MenuEntry {
            visible: panel.inviteIPv6.length > 0
            enabled: visible
            iconName: "globe"
            text: qsTr("For the app, over the internet with IPv6")
            onTriggered: panel.copyText(panel.inviteIPv6)
        }
    }

    // A new invite: what it does, and the way back
    C.Menu {
        id: newInviteMenu
        property var placement: null
        onAboutToShow: if (placement) placement()
        padding: 6
        font.pixelSize: 14
        background: MenuGround {}

        // Wrapped at this width: without it the menu would be as wide as the whole sentence
        Item {
            implicitWidth: 300
            implicitHeight: newInviteText.implicitHeight
            width: 300

            Label {
                id: newInviteText
                width: parent.width
                leftPadding: 10
                rightPadding: 10
                topPadding: 6
                bottomPadding: 6
                wrapMode: Text.WordWrap
                font.pixelSize: 13
                color: C.Theme.textSoft
                text: qsTr("The invites and links you handed out stop working. Who is in stays and gets the new one by itself: remove first whom you do not want back. With an older app they need it from you once their connection breaks.")
            }
        }

        MenuEntry {
            danger: true
            iconName: "refresh"
            text: qsTr("Make a new invite")
            onTriggered: {
                panel.session.coplayNewInvite();
                panel.copyInvite();
            }
        }

        MenuLine {}

        // The next group: everybody out at once, and only the new invite gets in
        Item {
            implicitWidth: 300
            implicitHeight: startOverText.implicitHeight
            width: 300

            Label {
                id: startOverText
                width: parent.width
                leftPadding: 10
                rightPadding: 10
                topPadding: 6
                bottomPadding: 6
                wrapMode: Text.WordWrap
                font.pixelSize: 13
                color: C.Theme.textSoft
                text: qsTr("Or start over for the next group: everybody leaves, the chat starts empty, the game goes on.")
            }
        }

        MenuEntry {
            danger: true
            iconName: "leave"
            text: qsTr("End for everyone, new invite")
            onTriggered: {
                panel.session.coplayStartOver();
                panel.copyInvite();
            }
        }

        MenuLine {}

        MenuEntry {
            iconName: "close"
            text: qsTr("Keep the invite")
        }
    }

    // What can be done with one player. One menu for all tiles, so that it stays open
    // while the players' states change.
    C.Menu {
        id: playerMenu
        property var placement: null
        onAboutToShow: if (placement) placement()
        property int slot: -1
        readonly property var player: panel.players.find((p) => p.slot === slot) || null
        readonly property string name: panel.nameOf(player)

        padding: 6
        font.pixelSize: 14
        background: MenuGround {}
        // The player has left
        onPlayerChanged: if (visible && !player) close()

        // Who it is, and how they are here (measured at once, like the entries)
        Item {
            implicitWidth: 10 + 26 + 8 + Math.max(headName.implicitWidth, headState.implicitWidth) + 12
            implicitHeight: 50

            C.Avatar {
                x: 10
                y: 10
                width: 26
                height: 26
                source: playerMenu.player ? (playerMenu.player.avatarUrl || "") : ""
                name: playerMenu.name
            }

            Text {
                id: headName
                x: 44
                y: 6
                textFormat: Text.PlainText
                font.pixelSize: 13
                font.weight: Font.ExtraBold
                color: C.Theme.text
                text: playerMenu.name
            }

            Text {
                id: headState
                x: 44
                y: 24
                font.pixelSize: 11
                color: C.Theme.textDim
                textFormat: Text.PlainText
                text: {
                    const p = playerMenu.player;
                    if (!p)
                        return "";
                    if (panel.eachOwn && p.host)
                        return qsTr("Host · player 1");
                    if (p.host)
                        return qsTr("Host");
                    if (panel.eachOwn)
                        return p.player > 0 ? (p.canControl ? qsTr("Player %1").arg(p.player) : qsTr("Player %1 · watching").arg(p.player))
                                            : qsTr("Watching · no controller of their own free");
                    if (panel.hostOnly)
                        return panel.hosting ? qsTr("Watching · only you play") : qsTr("Watching · only the host plays");
                    const noPad = p.controller === 0 ? " · " + qsTr("no controller connected") : "";
                    if (p.web)
                        return p.canControl ? qsTr("From a web browser · plays along") + noPad : qsTr("From a web browser · watching");
                    return p.canControl ? qsTr("Plays along") + noPad : qsTr("Watching");
                }
            }

            Rectangle {
                anchors {
                    left: parent.left
                    right: parent.right
                    bottom: parent.bottom
                    leftMargin: 4
                    rightMargin: 4
                }
                height: 1
                color: C.Theme.line
            }
        }

        // Each their own controller: which player they are; whoever was it gets their old number
        MenuEntry {
            readonly property int number: 2
            visible: panel.hosting && panel.eachOwn && !!playerMenu.player && !playerMenu.player.host
            enabled: visible
            chosen: visible && playerMenu.player.player === number
            iconName: "gamepad"
            text: qsTr("Player %1").arg(number)
            onTriggered: panel.session.coplaySetPlayerNumber(playerMenu.slot, number)
        }

        MenuEntry {
            readonly property int number: 3
            visible: panel.hosting && panel.eachOwn && !!playerMenu.player && !playerMenu.player.host
            enabled: visible
            chosen: visible && playerMenu.player.player === number
            iconName: "gamepad"
            text: qsTr("Player %1").arg(number)
            onTriggered: panel.session.coplaySetPlayerNumber(playerMenu.slot, number)
        }

        MenuEntry {
            readonly property int number: 4
            visible: panel.hosting && panel.eachOwn && !!playerMenu.player && !playerMenu.player.host
            enabled: visible
            chosen: visible && playerMenu.player.player === number
            iconName: "gamepad"
            text: qsTr("Player %1").arg(number)
            onTriggered: panel.session.coplaySetPlayerNumber(playerMenu.slot, number)
        }

        MenuLine {
            visible: panel.hosting && panel.eachOwn && !!playerMenu.player && !playerMenu.player.host
        }

        // A game on this computer (not a game computer's): mouse and keyboard, for the players the host allows,
        // while they may play
        MenuEntry {
            readonly property bool allowed: !!playerMenu.player && !!playerMenu.player.keyMouse
            visible: panel.hosting && !!panel.session && panel.session.pcSource && !panel.session.gameComputer
                     && Chiaki.settings.coplayPcKeyMouse && !!playerMenu.player && !playerMenu.player.host
            enabled: visible && !!playerMenu.player && !!playerMenu.player.canControl && !panel.hostOnly
            iconName: "keyboard"
            text: allowed ? qsTr("No mouse and keyboard") : qsTr("Allow mouse and keyboard")
            onTriggered: panel.session.coplaySetKeyMouse(playerMenu.slot, !allowed)
        }

        // Remote desktop: this computer (or the game computer) for a friend the host trusts with it,
        // in a private session, for this session only; a red bar says so while it lasts
        MenuEntry {
            readonly property bool allowed: !!playerMenu.player && !!playerMenu.player.desktop
            readonly property bool gameComputer: !!panel.session && panel.session.gameComputer
            visible: panel.hosting && !!panel.session && panel.session.coplayDesktopPossible
                     && !!playerMenu.player && !playerMenu.player.host
            enabled: visible
            iconName: "remote-desktop"
            text: allowed ? (gameComputer ? qsTr("Take back the game computer") : qsTr("Take back this computer"))
                          : (gameComputer ? qsTr("Let them control the game computer") : qsTr("Let them control this computer"))
            onTriggered: panel.session.coplaySetDesktop(playerMenu.slot, !allowed)
        }

        MenuEntry {
            readonly property bool plays: !!playerMenu.player && playerMenu.player.canControl
            visible: panel.hosting
            // While only the host controls, letting somebody play would change nothing yet
            enabled: visible && !panel.hostOnly
            iconName: plays ? "eye" : "gamepad"
            text: plays ? qsTr("Only let them watch") : qsTr("Let them play")
            onTriggered: panel.session.coplaySetCanControl(playerMenu.slot, !plays)
        }

        MenuEntry {
            readonly property bool mutedHere: !!playerMenu.player && playerMenu.player.mutedHere
            iconName: mutedHere ? "speaker" : "speaker-off"
            text: mutedHere ? qsTr("Hear %1 again").arg(playerMenu.name) : qsTr("Mute %1 for me").arg(playerMenu.name)
            onTriggered: panel.session.coplaySetPlayerMuted(playerMenu.slot, !mutedHere)
        }

        MenuEntry {
            readonly property bool silenced: !!playerMenu.player && playerMenu.player.silenced
            visible: panel.hosting
            enabled: visible
            iconName: silenced ? "mic" : "mic-off"
            text: silenced ? qsTr("Let everybody hear them again") : qsTr("Mute for everybody")
            onTriggered: panel.session.coplaySetSilenced(playerMenu.slot, !silenced)
        }

        // What the host passes on of this player: its webcam and what it writes (also for the viewer queue)
        MenuEntry {
            readonly property bool blocked: !!playerMenu.player && playerMenu.player.camBlocked
            visible: panel.hosting
            enabled: visible
            iconName: "camera"
            text: blocked ? qsTr("Let everybody see their webcam") : qsTr("Webcam off for everybody")
            onTriggered: panel.session.coplaySetCamBlocked(playerMenu.slot, !blocked)
        }

        MenuEntry {
            readonly property bool blocked: !!playerMenu.player && playerMenu.player.chatBlocked
            visible: panel.hosting
            enabled: visible
            iconName: "chat"
            text: blocked ? qsTr("Let them write in the chat") : qsTr("Chat off for them")
            onTriggered: panel.session.coplaySetChatBlocked(playerMenu.slot, !blocked)
        }

        // A streaming friend runs the viewer queue for their stream: their app shows it and reads their chat,
        // this room lets the viewers in through the relay (docs/viewer-queue.md). Not for a web browser
        // (it cannot go live) nor for a viewer from the queue itself
        MenuEntry {
            readonly property bool runs: !!playerMenu.player && !!playerMenu.player.runsQueue
            visible: panel.hosting && !!playerMenu.player && !playerMenu.player.host && !playerMenu.player.web
                     && !playerMenu.player.fromQueue
            enabled: visible
            iconName: "people"
            text: runs ? qsTr("Take the viewer queue back") : qsTr("Let %1 run the viewer queue").arg(playerMenu.name)
            onTriggered: panel.session.coplayQueueManager(runs ? 0 : playerMenu.slot)
        }

        MenuLine {
            visible: panel.hosting
        }

        MenuEntry {
            visible: panel.hosting
            enabled: visible
            danger: true
            iconName: "remove-person"
            text: qsTr("Remove from the session")
            onTriggered: panel.session.coplayKick(playerMenu.slot)
        }

        MenuEntry {
            visible: panel.hosting
            enabled: visible
            danger: true
            iconName: "block"
            text: qsTr("Remove and block")
            onTriggered: panel.session.coplayBlock(playerMenu.slot)
        }
    }
}
