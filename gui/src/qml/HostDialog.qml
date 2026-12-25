import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Effects
import QtQuick.Shapes

import org.streetpea.chiaking

import "controls" as C

// Host: everything about a session friends join, set up before it starts. Private:
// only friends with the invite get in. Public: the room is listed for everybody,
// with a title, a language and the game, and the host decides who gets in.
// "Start" connects to the console with all of this; "Play" on the start page plays
// without anybody.
//
// The page draws its own title bar and, at the bottom, what is about to start with
// Cancel and Start. DialogView underneath still does the rest: Escape goes back,
// Menu (Options on a controller) starts, and the focus comes back where it was.
DialogView {
    id: dialog
    title: switching ? qsTr("Share something else") : qsTr("Host a session")

    /**
     * While hosting, over the game (the room panel's Change…): only what to share; the room, its players
     * and its invites stay as they are (QmlBackend::switchSource), so their parts of the page are not here.
     */
    property bool switching: false
    /** The room it was opened in is over: nothing is left to share something else in. */
    readonly property bool roomGone: switching && !Chiaki.session
    onRoomGoneChanged: {
        if (roomGone && StackView.status === StackView.Active)
            close();
    }
    /** For Main.qml: registering a console through PSN began here, and comes back here. */
    readonly property bool hostPage: true

    /**
     * The consoles that can be played: index into Chiaki.hosts, name, state. After them those the app
     * found in the network and that still have to be set up once (setup: registered, or a game computer
     * paired): the button at the foot of the page does that, and comes back here.
     */
    readonly property var consoles: {
        let list = [];
        let found = [];
        for (let i = 0; i < Chiaki.hosts.length; ++i) {
            const h = Chiaki.hosts[i];
            const setup = !h.registered;
            if (h.display && (!setup || (h.discovered && !switching)))
                (setup ? found : list).push({ index: i, setup: setup, name: h.name, discovered: h.discovered, state: h.state, app: h.app || "", titleId: h.titleId || "", psn: !!h.duid, ps5: !!h.ps5,
                            mac: h.mac || "", duid: h.duid || "", address: h.address || "",
                            gc: !!h.gameComputer, gcId: h.gcId || "", kind: h.kind || "", busyWith: h.busyWith || "", target: h.target || {} });
        }
        return list.concat(found);
    }
    /**
     * What is shared: "pc" (this computer), "talk", or a console out of consoles; null until there is
     * one or somebody chose. Kept as what it is, never as a place in the list: consoles come and go
     * while the page is open, and no choice may turn into another, least of all into this screen.
     */
    property var picked: null
    function sameConsole(a, b) {
        return a.gc || b.gc ? a.gc === b.gc && a.gcId === b.gcId
            : a.mac && b.mac ? a.mac === b.mac
            : a.duid && b.duid ? a.duid === b.duid
            : a.address.length > 0 && a.address === b.address;
    }
    readonly property bool pcChosen: picked === "pc" || (!picked && consoles.length === 0)
    /** No game: voice, webcams and chat only, to meet before playing or to talk while each plays their own. */
    readonly property bool talkChosen: picked === "talk"
    /** The console as it is now; null for the two above, and while the one chosen is not there. */
    readonly property var chosen: {
        if (picked === "pc" || picked === "talk")
            return null;
        return (picked ? consoles.find((c) => sameConsole(c, picked)) : consoles[0]) || null;
    }
    // The first one stays the choice until somebody makes another, also when more are found before it
    // (later: the list may be read for the first time by what depends on the choice)
    onConsolesChanged: Qt.callLater(keepFirst)
    function keepFirst() {
        if (!picked && consoles.length > 0)
            picked = consoles[0];
    }
    /** The one chosen was only found so far: it is set up first. */
    readonly property bool settingUp: !!chosen && chosen.setup
    /** A game computer (docs/game-computer.md): its game takes several controllers, as one on this computer. */
    readonly property bool gcChosen: !!chosen && chosen.gc

    // This computer as the game source: a window or a screen of it (pcsource.h)
    /** Why this computer cannot share a game; empty if it can. */
    readonly property string pcUnsupported: Chiaki.pcUnsupported()
    /** The windows and screens there are, read when this computer is chosen and on Refresh. */
    property var pcTargets: []
    /** The one chosen, or null. */
    property var pcTarget: null
    /** The capture card chosen before that is not plugged in now, or null: another one is only taken when chosen. */
    property var pcGone: null
    /** Why friends could only watch (no controller driver); empty if they can play. */
    property string pcPadsProblem: ""
    /** Set up controllers (Chiaki.pcSetUpControllers): one click where the system can ask for permission. */
    readonly property bool pcCanSetUp: Chiaki.pcCanSetUpControllers()
    property bool pcSettingUp: false
    /** What came of it, when it was not simply done. */
    property string pcSetUpNote: ""
    /** Its one click did not work: the command is shown after all (Linux). */
    property bool pcSetUpFailed: false
    /** A permission the system wants first (macOS: Screen Recording); empty if none. */
    property string pcPermission: ""
    /** Why friends' mouse and keyboard cannot reach the game (macOS: Accessibility); empty if they can. */
    property string pcKeyMouseProblem: ""
    /** What to know when a single window is chosen (Windows 10: its own yellow border); empty if nothing. */
    property string pcWindowNote: ""
    /** The game found in what is chosen, for the room. */
    property string pcGame: ""

    function refreshPc() {
        if (pcUnsupported)
            return;
        const list = Chiaki.pcTargets();
        // The same one as before, else what was shared last time, else the first (a game, if one runs). Never the
        // first capture device, nor anything in the place of a card that is gone: it could be the webcam
        const keep = pcTarget || pcGone || Chiaki.pcLastTarget();
        let found = null;
        if (keep && keep.kind) {
            found = list.find((t) => t.kind === keep.kind && t.handle === keep.handle)
                || list.find((t) => t.kind === keep.kind && t.kind === "window" && t.app && t.app === keep.app && t.title === keep.title)
                || list.find((t) => t.kind === keep.kind && t.kind === "device" && t.title === keep.title)
                || null;
        }
        pcTargets = list;
        pcGone = !found && keep && keep.kind === "device" ? keep : null;
        pcTarget = found || (pcGone ? null : list.find((t) => t.kind !== "device")) || null;
        pcPadsProblem = Chiaki.pcPadsProblem();
        pcPermission = Chiaki.pcPermission();
        pcKeyMouseProblem = Chiaki.pcKeyMouseProblem();
        pcWindowNote = Chiaki.pcWindowNote();
    }
    onPcTargetChanged: pcGame = pcTarget ? Chiaki.pcGameIn(pcTarget) : ""
    onPcChosenChanged: if (pcChosen) refreshPc(); else refreshCard()
    Component.onCompleted: {
        keepFirst();
        if (pcChosen)
            refreshPc();
        else
            refreshCard();
    }

    // A console on a capture card: friends get the card's picture and sound (pcsource.h)
    /** The capture devices there are, read when a console is chosen. */
    property var cardDevices: []
    /**
     * Which of them is the card chosen (Chiaki.settings.coplayCardTarget): the same device, else the same name; -1
     * when it is not plugged in or none was chosen yet. Never another in its place: the system cannot tell a capture
     * card from a webcam, and the friends would see the room instead of the game.
     */
    readonly property int cardIndex: {
        const t = Chiaki.settings.coplayCardTarget;
        if (!t || !t.kind)
            return -1;
        const i = cardDevices.findIndex((d) => d.token === t.token);
        return i >= 0 ? i : cardDevices.findIndex((d) => d.title === t.title);
    }
    /** The name of the card chosen when it is not plugged in; else empty. */
    readonly property string cardGone: cardIndex < 0 && Chiaki.settings.coplayCardTarget ? Chiaki.settings.coplayCardTarget.title || "" : ""
    /** The card as it is plugged in now is the one to use; one that is not there stays the one chosen. */
    function keepCard() {
        if (Chiaki.settings.coplayCard && cardIndex >= 0)
            Chiaki.settings.coplayCardTarget = cardDevices[cardIndex];
    }
    function refreshCard() {
        cardDevices = Chiaki.cardDevices();
    }

    /** What a window or screen of this computer is, under its name. */
    function pcLine(t) {
        if (!t)
            return "";
        if (t.kind === "screen")
            return qsTr("Whole screen · %1 × %2").arg(t.width).arg(t.height);
        if (t.kind === "test")
            return qsTr("Moving test picture and a beep, for trying it out");
        if (t.kind === "device")
            return qsTr("Capture device or camera · up to %1 × %2").arg(t.width).arg(t.height);
        if (t.kind === "portal")
            return t.handle === "1" ? qsTr("Shared again without asking · %1 × %2").arg(t.width).arg(t.height)
                                    : qsTr("Your system asks which one when you start");
        if (t.xbox)
            return qsTr("Xbox app · Remote Play or cloud gaming");
        return t.app || "";
    }
    readonly property bool resting: !!chosen && chosen.state === "standby"
    readonly property bool publicRoom: !!Chiaki.settings.coplayHostPublic
    /** "relay.example.org:9410" while guests are to join through a relay of the host's own, else empty. */
    readonly property string relayAddress: Chiaki.settings.coplayRelayAddress || ""
    readonly property bool roomsOn: !!Chiaki.settings.coplayRoomsOn && !!Chiaki.settings.coplayMeetOn

    // The room as Join shows it to everybody else (StreamSession::CoPlayStartRoom
    // describes it the same way when the session starts)
    readonly property string hostName: (Chiaki.settings.coplayName || "").trim() || qsTr("Host")
    readonly property string defaultTitle: qsTr("%1's room").arg(hostName)
    readonly property string roomTitle: titleField.text.replace(/\s+/g, " ").trim() || defaultTitle
    /** The game the console runs, where the console was found in the network. */
    readonly property string roomGame: pcChosen ? pcGame : chosen && chosen.discovered ? chosen.app : ""
    /** The game's picture, only where the app already has one: a room in the list it read plays the same game. */
    readonly property string roomCover: {
        const id = chosen && chosen.discovered ? chosen.titleId : "";
        if (!id)
            return "";
        const rooms = Chiaki.settings.coplayRooms || [];
        for (let i = 0; i < rooms.length; ++i) {
            if (rooms[i].titleId === id && rooms[i].cover)
                return rooms[i].cover;
        }
        return "";
    }
    readonly property bool roomWeb: !!Chiaki.settings.coplayWebSupported && !!Chiaki.settings.coplayWebGuests
    /** How the room is played, by Chiaki.settings.coplayMixMode, in the words of the room list. */
    readonly property var controlNames: [qsTr("Together"), qsTr("One at a time"), qsTr("Only me"), qsTr("Each their own")]
    /** How one gets in, by door, in the words of the room list. */
    readonly property var doorNames: [qsTr("Ask to join"), qsTr("Join as viewers"), qsTr("Join and play")]
    /** Who gets in: a private session and a public room each keep a choice of their own. */
    readonly property int door: publicRoom ? Chiaki.settings.coplayJoinPolicy : Chiaki.settings.coplayPrivateJoinPolicy
    function chooseDoor(index) {
        if (publicRoom)
            Chiaki.settings.coplayJoinPolicy = index;
        else
            Chiaki.settings.coplayPrivateJoinPolicy = index;
    }
    /** What each way of controlling means, under the choice. */
    readonly property var controlHints: [qsTr("Everybody's buttons count at the same time."), qsTr("Whoever moves takes over; the others rest."), qsTr("Your friends watch."), qsTr("Every player is a player of their own: you 1, your friends 2, 3 and 4. For games with local multiplayer.")]
    /** Each their own controller only for a game on this computer: a console takes one. */
    readonly property int mixMode: !pcChosen && !gcChosen && Chiaki.settings.coplayMixMode === 3 ? 0 : Chiaki.settings.coplayMixMode
    readonly property string controlName: controlNames[mixMode] || controlNames[0]
    /** What the game runs on, as the room list says it. */
    readonly property string consoleName: talkChosen ? "" : pcChosen ? (pcTarget && pcTarget.xbox ? "Xbox" : qsTr("PC")) : gcChosen ? qsTr("PC") : chosen ? (chosen.ps5 ? "PS5" : "PS4") : ""
    readonly property string guestsText: qsTr("%1 players").arg(Chiaki.settings.coplayMaxGuests + 1)

    /** One line about what Start is about to start. */
    readonly property string summary: {
        if (!chosen && !(pcChosen && pcTarget) && !talkChosen)
            return "";
        if (switching)
            return qsTr("The room and everybody in it stay. Your friends wait a moment while it changes.");
        let parts = [];
        if (publicRoom) {
            parts.push(qsTr("Public room “%1”").arg(roomTitle));
            if (Chiaki.settings.coplayRoomLanguage)
                parts.push(languageName(Chiaki.settings.coplayRoomLanguage));
        } else {
            parts.push(qsTr("Private session"));
        }
        parts.push(guestsText);
        parts.push(talkChosen ? qsTr("Just talk") : controlName);
        return parts.join("  ·  ");
    }

    /** What a console card says about its console. */
    function consoleLine(c) {
        if (!c)
            return "";
        if (c.setup)
            return c.gc ? qsTr("Found in your network · pair it once, then start") : qsTr("Found in your network · set it up once, then start");
        if (c.gc) {
            if (c.state === "busy")
                return c.busyWith ? qsTr("%1 plays on it now").arg(c.busyWith) : qsTr("In use by another app");
            if (c.state !== "ready")
                return qsTr("Game computer · not found right now");
            return c.app ? qsTr("Game computer · running %1").arg(c.app) : qsTr("Game computer · ready");
        }
        if (c.state === "standby")
            return qsTr("Rest mode · woken up when you start");
        if (c.app)
            return qsTr("On · running %1").arg(c.app);
        if (c.psn && !c.discovered)
            return qsTr("Over the internet (PSN).");
        return c.discovered ? qsTr("Ready.") : "";
    }

    function languageName(code) {
        if (!code)
            return qsTr("Any language");
        const list = Chiaki.settings.coplayLanguages;
        for (let i = 0; i < list.length; ++i) {
            if (list[i][0] === code)
                return list[i][1];
        }
        return code.toUpperCase();
    }

    function back() {
        dialog.rejected();
        dialog.close();
    }

    buttonText: switching ? (resting ? qsTr("Wake up & share it instead") : qsTr("Share it instead"))
                          : settingUp ? (chosen.gc ? qsTr("Pair it") : qsTr("Set up this %1").arg(chosen.ps5 ? "PS5" : "PS4"))
                          : resting ? qsTr("Wake up & start") : qsTr("Start")
    buttonEnabled: (talkChosen || (pcChosen ? !pcUnsupported && !pcPermission && !!pcTarget : !!chosen)) && (switching || settingUp || !(publicRoom && !roomsOn))
    // Start is in the bar at the bottom of the page (it shows buttonText and buttonEnabled)
    buttonVisible: false
    onAccepted: {
        if (!chosen && !(pcChosen && pcTarget) && !talkChosen)
            return;
        if (switching) {
            // The room stays as it is: only what is shared changes
            if (talkChosen)
                Chiaki.switchSource({ kind: "talk" });
            else if (pcChosen)
                Chiaki.switchSource({ kind: "pc", target: pcTarget });
            else {
                keepCard();
                Chiaki.switchSource({ kind: "console", index: chosen.index, nickname: chosen.discovered ? chosen.name : "" });
            }
            // A session that started anew took the window already (Main.showStreamView, which takes this page
            // with it); one that waits for an answer first (the system's question on Linux): back to the game
            if (dialog.StackView.status === StackView.Active)
                dialog.close();
            return;
        }
        // Whatever was typed last counts, also without pressing Enter
        Chiaki.settings.coplayRoomTitle = titleField.text;
        // Registering or pairing opens over this page and comes back to it
        if (settingUp) {
            Chiaki.connectToHost(chosen.index, chosen.gc ? "" : chosen.name);
            return;
        }
        if (talkChosen) {
            Chiaki.hostTalk();
            return;
        }
        if (pcChosen) {
            // A console's way to play that this computer does not have stays as it was
            Chiaki.settings.coplayMixMode = mixMode;
            Chiaki.hostThisComputer(pcTarget);
            return;
        }
        // The capture card shown is the one the friends get the picture of
        keepCard();
        Chiaki.hostConsole(chosen.index, chosen.discovered ? chosen.name : "");
    }

    // ------------------------------------------------------------ pieces of this page

    /** A choice that is one card: a console, private or public, who gets in. */
    component ChoiceCard: AbstractButton {
        id: card
        property bool chosen: false
        property string title
        property string subtitle
        property color subtitleColor: C.Theme.textSoft
        /** The round tick on the right, for choices that are things (consoles). */
        property bool tick: false
        /** Smaller, for the choices inside a group. */
        property bool compact: false
        property bool firstInFocusChain: false
        property bool lastInFocusChain: false
        /** What stands in front: an icon, a console. */
        default property alias leading: leadingSlot.data

        Layout.fillWidth: true
        Layout.preferredWidth: 100
        hoverEnabled: true
        focusPolicy: Qt.StrongFocus
        implicitHeight: Math.max(compact ? 48 : 60, cardRow.implicitHeight + topPadding + bottomPadding)
        leftPadding: compact ? 12 : 14
        rightPadding: compact ? 12 : 14
        topPadding: 8
        bottomPadding: 8
        Accessible.role: Accessible.RadioButton
        Accessible.name: title
        Accessible.description: subtitle
        Accessible.checked: chosen

        Keys.onPressed: (event) => C.FocusChain.handle(card, event)

        background: Item {
            Rectangle {
                anchors.fill: parent
                radius: card.compact ? 14 : 16
                color: card.chosen ? Qt.rgba(140 / 255, 82 / 255, 1, card.compact ? 0.16 : 0.14)
                                   : Qt.rgba(1, 1, 1, card.down ? 0.09 : card.hovered ? 0.065 : 0.04)
                border.width: card.chosen || !card.compact ? 2 : 1
                border.color: card.chosen ? C.Theme.brandFrom : Qt.rgba(1, 1, 1, card.hovered ? 0.18 : 0.1)
            }

            Rectangle {
                anchors.fill: parent
                anchors.margins: -4
                radius: (card.compact ? 14 : 16) + 4
                color: "transparent"
                border.width: 2
                border.color: C.Theme.focus
                visible: card.visualFocus
            }
        }

        contentItem: RowLayout {
            id: cardRow
            spacing: card.compact ? 10 : 12

            Row {
                id: leadingSlot
                Layout.alignment: Qt.AlignVCenter
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignVCenter
                spacing: 2

                Label {
                    Layout.fillWidth: true
                    textFormat: Text.PlainText
                    text: card.title
                    color: card.compact && !card.chosen ? "#e7e4fa" : C.Theme.text
                    font.pixelSize: card.compact ? 13 : 15
                    font.weight: card.compact ? Font.Bold : Font.ExtraBold
                    wrapMode: card.compact ? Text.WordWrap : Text.NoWrap
                    elide: card.compact ? Text.ElideNone : Text.ElideRight
                }

                Label {
                    Layout.fillWidth: true
                    visible: text.length > 0
                    textFormat: Text.PlainText
                    text: card.subtitle
                    color: card.subtitleColor
                    font.pixelSize: 13
                    wrapMode: Text.WordWrap
                }
            }

            Rectangle {
                visible: card.tick
                Layout.alignment: Qt.AlignVCenter
                implicitWidth: 22
                implicitHeight: 22
                radius: 11
                color: card.chosen ? C.Theme.brandFrom : "transparent"
                border.width: 2
                border.color: card.chosen ? C.Theme.brandFrom : Qt.rgba(1, 1, 1, 0.28)

                C.Icon {
                    anchors.centerIn: parent
                    visible: card.chosen
                    iconName: "check"
                    size: 12
                    color: "#ffffff"
                }
            }
        }
    }

    /** A line icon on a small tinted square. */
    component IconTile: Rectangle {
        id: tile
        property string iconName
        property color iconColor: "#d9d5f2"
        implicitWidth: 34
        implicitHeight: 34
        radius: 10
        color: Qt.rgba(1, 1, 1, 0.07)

        C.Icon {
            anchors.centerIn: parent
            iconName: tile.iconName
            size: 18
            color: tile.iconColor
        }
    }

    /** A console standing upright, with its light: long when on, short in rest mode. */
    component ConsoleGlyph: Item {
        id: glyph
        property bool resting: false
        property color light: C.Theme.good
        implicitWidth: 26
        implicitHeight: 34

        Rectangle {
            x: 6
            y: 1
            width: 14
            height: 32
            radius: 5
            color: glyph.resting ? "#221d3c" : "#2a2448"
            border.width: 1
            border.color: glyph.resting ? "#3a3360" : "#4a4173"

            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                y: glyph.resting ? 13 : 5
                width: 2
                height: glyph.resting ? 5 : 22
                radius: 1
                color: glyph.light
            }
        }
    }

    /** An invite row in the look of this page: the same row, copying the same way. */
    component Invite: C.InviteRow {
        id: inviteRow
        /** The one most friends need: its Copy is filled. */
        property bool emphasised: false

        radius: 14
        color: Qt.rgba(1, 1, 1, 0.03)
        border.color: C.Theme.line

        // Up and Down go on from Copy and "Try again", as everywhere else on the page
        Keys.onPressed: (event) => {
            if (event.key !== Qt.Key_Up && event.key !== Qt.Key_Down)
                return;
            const window = inviteRow.Window.window;
            const item = window ? window.activeFocusItem : null;
            const next = item ? item.nextItemInFocusChain(event.key === Qt.Key_Down) : null;
            if (next)
                next.forceActiveFocus(Qt.TabFocusReason);
            event.accepted = true;
        }

        copyButton.implicitHeight: 34
        copyButton.topInset: 0
        copyButton.bottomInset: 0
        copyButton.leftInset: 0
        copyButton.rightInset: 0
        copyButton.topPadding: 0
        copyButton.bottomPadding: 0
        copyButton.leftPadding: 14
        copyButton.rightPadding: 14
        copyButton.font.pixelSize: 13
        copyButton.font.weight: Font.ExtraBold
        copyButton.background: Rectangle {
            implicitWidth: 64
            implicitHeight: 34
            radius: height / 2
            opacity: inviteRow.copyButton.enabled ? 1 : 0.45
            color: inviteRow.emphasised
                   ? Qt.lighter(C.Theme.button, inviteRow.copyButton.down ? 0.9 : inviteRow.copyButton.hovered ? 1.12 : 1)
                   : Qt.rgba(1, 1, 1, inviteRow.copyButton.down ? 0.16 : inviteRow.copyButton.hovered ? 0.12 : 0.08)
            border.width: inviteRow.copyButton.visualFocus ? 2 : inviteRow.emphasised ? 0 : 1
            border.color: inviteRow.copyButton.visualFocus ? C.Theme.focus : Qt.rgba(1, 1, 1, 0.12)
        }
        copyButton.contentItem: Text {
            textFormat: Text.PlainText
            text: inviteRow.copyButton.text
            font: inviteRow.copyButton.font
            color: C.Theme.text
            opacity: inviteRow.copyButton.enabled ? 1 : 0.7
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
    }

    // ------------------------------------------------------------ the page

    Item {
        // Keyboard and controller: whatever gets the focus is scrolled into view
        Connections {
            target: Chiaki
            function onPcControllersSetUp(result, why) {
                if (!dialog.pcSettingUp)
                    return;
                dialog.pcSettingUp = false;
                // 0 done, 1 restart first, 2 cancelled, 3 failed (QmlBackend::pcControllersSetUp)
                dialog.pcSetUpFailed = result === 3;
                dialog.pcSetUpNote = result === 1 ? qsTr("Set up. Restart the computer, then your friends' controllers work.")
                    : result === 2 ? qsTr("Not set up: the question was answered with no.")
                    : result === 3 ? why : "";
                dialog.pcPadsProblem = Chiaki.pcPadsProblem();
            }
        }

        Connections {
            target: dialog.Window.window
            function onActiveFocusItemChanged() {
                const item = dialog.Window.window ? dialog.Window.window.activeFocusItem : null;
                if (!item)
                    return;
                let inside = false;
                for (let p = item; p; p = p.parent) {
                    if (p === flick.contentItem) {
                        inside = true;
                        break;
                    }
                }
                if (!inside)
                    return;
                const top = item.mapToItem(flick.contentItem, 0, 0).y - 24;
                const bottom = top + item.height + 48;
                const max = Math.max(0, flick.contentHeight - flick.height);
                if (top < flick.contentY)
                    flick.contentY = Math.max(0, top);
                else if (bottom > flick.contentY + flick.height)
                    flick.contentY = Math.min(max, bottom - flick.height);
            }
        }

        // The whole window, over DialogView's own bar
        Item {
            id: page
            parent: dialog
            anchors.fill: parent
            z: 10

            /** Two columns side by side; below about 900 px they stack. */
            readonly property bool wide: width >= 900
            readonly property int gutter: width < 600 ? 16 : 32
            readonly property real innerWidth: Math.max(0, Math.min(width - 2 * gutter, 1336))
            readonly property real sideWidth: wide ? Math.min(440, Math.max(360, Math.round(innerWidth * 0.3))) : innerWidth
            readonly property real mainWidth: wide ? innerWidth - sideWidth - 24 : innerWidth

            // Nothing under the page is pressed by mistake
            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.AllButtons
            }

            Rectangle {
                anchors.fill: parent
                color: C.Theme.ground
            }

            // A soft purple glow from the top left corner
            Shape {
                width: parent.width
                height: 900
                transform: Scale { yScale: 400 / 900 }

                ShapePath {
                    strokeWidth: 0
                    strokeColor: "transparent"
                    fillGradient: RadialGradient {
                        centerX: 0
                        centerY: -90
                        focalX: 0
                        focalY: -90
                        centerRadius: 900
                        GradientStop { position: 0.0; color: Qt.rgba(140 / 255, 82 / 255, 1, 0.16) }
                        GradientStop { position: 0.7; color: Qt.rgba(140 / 255, 82 / 255, 1, 0) }
                    }
                    startX: 0
                    startY: 0
                    PathLine { x: page.width; y: 0 }
                    PathLine { x: page.width; y: 900 }
                    PathLine { x: 0; y: 900 }
                    PathLine { x: 0; y: 0 }
                }
            }

            Flickable {
                id: flick
                anchors {
                    top: titleBar.bottom
                    left: parent.left
                    right: parent.right
                    bottom: actionBar.top
                }
                contentWidth: width
                contentHeight: pageColumns.implicitHeight + 20 + 28
                clip: true
                flickableDirection: Flickable.VerticalFlick
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {
                    policy: flick.contentHeight > flick.height ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
                    width: 12
                }

                GridLayout {
                    id: pageColumns
                    x: Math.round((flick.width - width) / 2)
                    y: 20
                    width: page.innerWidth
                    columns: page.wide ? 2 : 1
                    columnSpacing: 24
                    rowSpacing: 18

                    // ==================================================== settings, top to bottom

                    ColumnLayout {
                        id: column
                        Layout.preferredWidth: page.mainWidth
                        Layout.maximumWidth: page.mainWidth
                        // Only as high as what is in it, whatever the other column needs
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignTop
                        spacing: 18

                        // ------------------------------------------------ console

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            C.SectionLabel {
                                text: qsTr("Console")
                            }

                            Label {
                                Layout.fillWidth: true
                                visible: dialog.consoles.length === 0
                                wrapMode: Text.WordWrap
                                color: "#fbd98c"
                                font.pixelSize: 14
                                text: qsTr("No console found yet. Switch your PS5 or PS4 on, in the same network as this computer: it shows up here by itself. Or share a game on this computer.")
                            }

                            GridLayout {
                                Layout.fillWidth: true
                                columns: Math.max(1, Math.min(dialog.consoles.length + 2, Math.floor((page.mainWidth + 10) / 270)))
                                columnSpacing: 10
                                rowSpacing: 10

                                Repeater {
                                    model: dialog.consoles

                                    ChoiceCard {
                                        id: consoleCard
                                        required property var modelData
                                        required property int index
                                        readonly property bool awake: modelData.discovered && modelData.state === "ready"

                                        chosen: !!dialog.chosen && dialog.chosen.index === modelData.index
                                        tick: true
                                        title: modelData.name
                                        subtitle: dialog.consoleLine(modelData)
                                        subtitleColor: modelData.setup ? "#9ff0cc"
                                                     : modelData.state === "standby" ? "#fbd98c"
                                                     : consoleCard.awake ? "#9ff0cc" : C.Theme.textSoft
                                        onClicked: dialog.picked = modelData

                                        ConsoleGlyph {
                                            visible: !consoleCard.modelData.gc
                                            resting: consoleCard.modelData.state === "standby"
                                            light: consoleCard.modelData.state === "standby" ? C.Theme.wait
                                                 : consoleCard.awake ? C.Theme.good : C.Theme.textDim
                                        }

                                        // A game computer: its own drawing, as on the start page
                                        Image {
                                            visible: consoleCard.modelData.gc
                                            width: 34
                                            height: 34
                                            fillMode: Image.PreserveAspectFit
                                            source: visible ? "image://svg/gc-" + (consoleCard.modelData.kind || "tower")
                                                              + (consoleCard.awake ? "#light_on" : consoleCard.modelData.state === "busy" ? "#light_standby" : "#light_off") : ""
                                            sourceSize: Qt.size(68, 68)
                                        }
                                    }
                                }

                                // A game on this computer: a window or a whole screen of it
                                ChoiceCard {
                                    chosen: dialog.pcChosen
                                    tick: true
                                    title: qsTr("This computer")
                                    subtitle: dialog.pcUnsupported || qsTr("Share a game running here: a window or a whole screen")
                                    subtitleColor: dialog.pcUnsupported ? "#fbd98c" : C.Theme.textSoft
                                    onClicked: dialog.picked = "pc"

                                    IconTile {
                                        iconName: "monitor"
                                    }
                                }

                                // No game at all: the players talk, see each other and write
                                ChoiceCard {
                                    chosen: dialog.talkChosen
                                    tick: true
                                    title: qsTr("Just talk")
                                    subtitle: qsTr("Voice, webcams and chat, no game: to meet before playing")
                                    onClicked: dialog.picked = "talk"

                                    IconTile {
                                        iconName: "chat"
                                    }
                                }
                            }

                            // What of this computer friends see
                            C.Card {
                                Layout.fillWidth: true
                                visible: dialog.pcChosen && !dialog.pcUnsupported
                                radius: 18
                                implicitHeight: pcColumn.implicitHeight + 28

                                ColumnLayout {
                                    id: pcColumn
                                    anchors {
                                        left: parent.left
                                        right: parent.right
                                        top: parent.top
                                        margins: 14
                                    }
                                    spacing: 10

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 8

                                        Label {
                                            Layout.fillWidth: true
                                            text: qsTr("What to share")
                                            color: C.Theme.text
                                            font.pixelSize: 14
                                            font.weight: Font.ExtraBold
                                        }

                                        C.PillButton {
                                            kind: "ghost"
                                            text: qsTr("Refresh")
                                            onClicked: dialog.refreshPc()
                                        }
                                    }

                                    Label {
                                        Layout.fillWidth: true
                                        visible: dialog.pcTargets.length === 0
                                        wrapMode: Text.WordWrap
                                        color: C.Theme.textSoft
                                        font.pixelSize: 13
                                        text: qsTr("Nothing to share yet. Start your game, then press Refresh.")
                                    }

                                    Label {
                                        Layout.fillWidth: true
                                        visible: !!dialog.pcGone && !dialog.pcTarget
                                        wrapMode: Text.WordWrap
                                        textFormat: Text.PlainText
                                        color: C.Theme.wait
                                        font.pixelSize: 13
                                        text: dialog.pcGone ? qsTr("“%1” is not plugged in. Plug it in and press Refresh, or choose something else.").arg(dialog.pcGone.title) : ""
                                    }

                                    // Games first, then the other windows, then the screens
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 6

                                        Repeater {
                                            model: dialog.pcTargets

                                            ChoiceCard {
                                                required property var modelData
                                                compact: true
                                                chosen: !!dialog.pcTarget && dialog.pcTarget.kind === modelData.kind
                                                        && dialog.pcTarget.handle === modelData.handle
                                                title: modelData.title
                                                subtitle: dialog.pcLine(modelData)
                                                onClicked: {
                                                    dialog.pcTarget = modelData;
                                                    dialog.picked = "pc";
                                                }

                                                IconTile {
                                                    iconName: modelData.kind === "screen" || modelData.kind === "portal" ? "monitor"
                                                              : modelData.kind === "device" ? "tv"
                                                              : modelData.game ? "gamepad" : "layers"
                                                    iconColor: modelData.game ? "#9ef7ff" : "#d9d5f2"
                                                }
                                            }
                                        }
                                    }

                                    // A capture card: what it can and cannot do, before it is shared
                                    Label {
                                        Layout.fillWidth: true
                                        visible: !!dialog.pcTarget && dialog.pcTarget.kind === "device"
                                        wrapMode: Text.WordWrap
                                        color: C.Theme.textSoft
                                        font.pixelSize: 13
                                        text: qsTr("A capture device brings the picture and sound of what is plugged into it, a console or another computer. Your friends watch and hear it with you; their controllers cannot reach what is plugged into the card.")
                                    }

                                    // Windows 10: its own yellow border around a shared window, which a whole screen goes without
                                    Label {
                                        Layout.fillWidth: true
                                        visible: !!dialog.pcTarget && dialog.pcTarget.kind === "window" && dialog.pcWindowNote !== ""
                                        wrapMode: Text.WordWrap
                                        color: C.Theme.textSoft
                                        font.pixelSize: 13
                                        textFormat: Text.PlainText
                                        text: dialog.pcWindowNote
                                    }

                                    // How sharp: the window's own shape, as high as chosen
                                    ColumnLayout {
                                        id: pcQuality
                                        Layout.fillWidth: true
                                        visible: !!dialog.pcTarget
                                        spacing: 6

                                        readonly property var heights: [720, 1080, 1440, 2160]
                                        readonly property var picture: dialog.pcTarget ? Chiaki.pcPicture(dialog.pcTarget, Chiaki.settings.coplayPcHeight, Chiaki.settings.coplayPcBitrate) : null
                                        // Through a relay this computer sends the picture once, and the relay may ask for less
                                        readonly property bool throughRelay: (Chiaki.settings.coplayRelayAddress || "").length > 0
                                        readonly property int relayKbps: throughRelay ? (Chiaki.settings.coplayRelayMaxKbps || 0) : 0
                                        readonly property bool relayLimited: !!picture && relayKbps > 0 && picture.kbps > relayKbps

                                        Label {
                                            text: qsTr("Picture")
                                            color: C.Theme.text
                                            font.pixelSize: 14
                                            font.weight: Font.ExtraBold
                                        }

                                        C.Segmented {
                                            Layout.fillWidth: true
                                            model: ["720p", "1080p", "1440p", "4K"]
                                            currentIndex: Math.max(0, parent.heights.indexOf(Chiaki.settings.coplayPcHeight))
                                            onActivated: (index) => Chiaki.settings.coplayPcHeight = parent.heights[index]
                                        }

                                        Label {
                                            Layout.fillWidth: true
                                            visible: !!parent.picture
                                            wrapMode: Text.WordWrap
                                            color: C.Theme.textDim
                                            font.pixelSize: 12
                                            textFormat: Text.PlainText
                                            text: parent.picture
                                                  ? qsTr("%1 × %2 in the window's own shape, wide screens too, at %3 frames a second (Settings, Stream quality).")
                                                    .arg(parent.picture.width).arg(parent.picture.height).arg(parent.picture.fps)
                                                  : ""
                                        }

                                        // How much of the upload each friend's copy may take: by the picture, or at most
                                        // a limit (issue #4: a 4K share at 120 fps took 60 Mbit/s, too much for a phone;
                                        // any limit in steps of 1 Mbit/s, as a game computer's under Stream quality)
                                        Label {
                                            Layout.topMargin: 6
                                            text: qsTr("Bit rate")
                                            color: C.Theme.text
                                            font.pixelSize: 14
                                            font.weight: Font.ExtraBold
                                        }

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 12

                                            C.Segmented {
                                                Accessible.name: qsTr("This computer's bit rate")
                                                model: [qsTr("Auto"), qsTr("Fixed")]
                                                currentIndex: Chiaki.settings.coplayPcBitrate > 0 ? 1 : 0
                                                // Fixed starts where Auto is for this picture
                                                onActivated: (index) => Chiaki.settings.coplayPcBitrate = index === 0 ? 0
                                                    : Math.max(1, pcQuality.picture ? pcQuality.picture.mbps : 10) * 1000
                                            }

                                            C.ValueSlider {
                                                Layout.fillWidth: true
                                                visible: Chiaki.settings.coplayPcBitrate > 0
                                                Accessible.name: qsTr("This computer's bit rate in Mbit/s")
                                                valueWidth: 84
                                                from: 1
                                                to: 100
                                                stepSize: 1
                                                value: Chiaki.settings.coplayPcBitrate / 1000
                                                valueText: qsTr("%1 Mbit/s").arg(Math.round(value))
                                                onMoved: Chiaki.settings.coplayPcBitrate = Math.round(value) * 1000
                                            }
                                        }

                                        Label {
                                            Layout.fillWidth: true
                                            visible: !!parent.picture
                                            wrapMode: Text.WordWrap
                                            color: C.Theme.textDim
                                            font.pixelSize: 12
                                            textFormat: Text.PlainText
                                            text: !parent.picture ? ""
                                                  : parent.relayLimited
                                                  ? qsTr("%1 Mbit/s, the most the relay asks for each friend. This computer sends it once, and the relay sends each friend a copy.").arg(Math.round(parent.relayKbps / 100) / 10)
                                                  : parent.throughRelay
                                                  ? (parent.picture.auto
                                                     ? qsTr("About %1 Mbit/s. This computer sends it once, and the relay sends each friend a copy. Less plays better for friends on a phone or a slow connection.").arg(parent.picture.mbps)
                                                     : qsTr("At most %1 Mbit/s. This computer sends it once, and the relay sends each friend a copy.").arg(parent.picture.mbps))
                                                  : parent.picture.auto
                                                  ? qsTr("About %1 Mbit/s of your upload for each friend: each gets a copy of their own. Less plays better for friends on a phone or a slow connection.").arg(parent.picture.mbps)
                                                  : qsTr("At most %1 Mbit/s of your upload for each friend: each gets a copy of their own.").arg(parent.picture.mbps)
                                        }
                                    }

                                    // Whose sound friends hear: with what is shared, everything, one program, or none
                                    // (also while playing: the room panel's Sharing)
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        visible: !!dialog.pcTarget && dialog.pcTarget.kind !== "test"
                                        spacing: 6

                                        Label {
                                            Layout.topMargin: 6
                                            text: qsTr("Sound")
                                            color: C.Theme.text
                                            font.pixelSize: 14
                                            font.weight: Font.ExtraBold
                                        }

                                        PcSoundChoice {
                                            Layout.fillWidth: true
                                            from: Chiaki.settings.coplayPcSound || ({})
                                            window: !!dialog.pcTarget && dialog.pcTarget.kind === "window"
                                            onChosen: (from) => Chiaki.settings.coplayPcSound = from
                                        }
                                    }

                                    // Windows: our frame around what is shared, in the app's colours (Windows' yellow one is off)
                                    C.ToggleRow {
                                        Layout.fillWidth: true
                                        implicitHeight: 52
                                        visible: Qt.platform.os === "windows"
                                        title: qsTr("Frame around what you share")
                                        subtitle: checked ? qsTr("Stays in the app's colours while you share. Your friends never see it.")
                                                          : qsTr("Off: it glows for a moment when sharing starts. Your friends never see it.")
                                        checked: Chiaki.settings.coplayPcFrame
                                        onToggled: Chiaki.settings.coplayPcFrame = checked
                                    }

                                    // Games played with mouse and keyboard: the friends' go into the game too
                                    C.ToggleRow {
                                        Layout.fillWidth: true
                                        implicitHeight: 52
                                        title: qsTr("Mouse and keyboard")
                                        subtitle: checked ? qsTr("For friends you allow in the player menu: the mouse one at a time, keys together. Never in other windows.")
                                                          : qsTr("Off: friends play with controllers only")
                                        checked: Chiaki.settings.coplayPcKeyMouse
                                        onToggled: {
                                            Chiaki.settings.coplayPcKeyMouse = checked;
                                            dialog.pcKeyMouseProblem = Chiaki.pcKeyMouseProblem();
                                        }
                                    }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        visible: Chiaki.settings.coplayPcKeyMouse && !!dialog.pcKeyMouseProblem
                                        spacing: 8

                                        Label {
                                            Layout.fillWidth: true
                                            wrapMode: Text.WordWrap
                                            color: "#fbd98c"
                                            font.pixelSize: 13
                                            textFormat: Text.PlainText
                                            text: dialog.pcKeyMouseProblem
                                        }

                                        C.PillButton {
                                            kind: "ghost"
                                            text: qsTr("Allow")
                                            visible: Qt.platform.os === "osx" || Qt.platform.os === "macos"
                                            onClicked: {
                                                Chiaki.pcAskKeyMouse();
                                                dialog.pcKeyMouseProblem = Chiaki.pcKeyMouseProblem();
                                            }
                                        }
                                    }

                                    Label {
                                        Layout.fillWidth: true
                                        visible: !!dialog.pcGame
                                        wrapMode: Text.WordWrap
                                        color: "#9ff0cc"
                                        font.pixelSize: 13
                                        textFormat: Text.PlainText
                                        text: qsTr("Found: %1. The room says so, and changes when you start another game.").arg(dialog.pcGame)
                                    }

                                    Label {
                                        Layout.fillWidth: true
                                        visible: !!dialog.pcTarget && !!dialog.pcTarget.xbox
                                        wrapMode: Text.WordWrap
                                        color: C.Theme.textSoft
                                        font.pixelSize: 13
                                        text: qsTr("Start Remote Play to your Xbox, or a cloud game, in the Xbox app. Your friends' controllers become Xbox controllers on this computer, which the Xbox app takes.")
                                    }

                                    // macOS: nothing can be shared before Screen Recording is allowed
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        visible: !!dialog.pcPermission
                                        spacing: 8

                                        Label {
                                            Layout.fillWidth: true
                                            wrapMode: Text.WordWrap
                                            color: "#fbd98c"
                                            font.pixelSize: 13
                                            textFormat: Text.PlainText
                                            text: dialog.pcPermission
                                        }

                                        RowLayout {
                                            spacing: 8

                                            C.PillButton {
                                                kind: "primary"
                                                text: qsTr("Allow")
                                                onClicked: Chiaki.pcAskPermission()
                                            }

                                            C.PillButton {
                                                kind: "ghost"
                                                text: qsTr("Check again")
                                                onClicked: dialog.refreshPc()
                                            }
                                        }
                                    }

                                    // Without the driver, friends can only watch
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        visible: !!dialog.pcPadsProblem
                                        spacing: 8

                                        Label {
                                            Layout.fillWidth: true
                                            wrapMode: Text.WordWrap
                                            color: "#fbd98c"
                                            font.pixelSize: 13
                                            textFormat: Text.PlainText
                                            text: dialog.pcPadsProblem
                                        }

                                        Label {
                                            Layout.fillWidth: true
                                            visible: !!dialog.pcSetUpNote
                                            wrapMode: Text.WordWrap
                                            color: C.Theme.textSoft
                                            font.pixelSize: 13
                                            textFormat: Text.PlainText
                                            text: dialog.pcSetUpNote
                                        }

                                        // Linux, where the one click cannot ask: the one command that lets the app add controllers
                                        Label {
                                            Layout.fillWidth: true
                                            visible: text !== "" && (!dialog.pcCanSetUp || dialog.pcSetUpFailed)
                                            textFormat: Text.PlainText
                                            text: Chiaki.pcFixCommand()
                                            wrapMode: Text.WrapAnywhere
                                            color: C.Theme.textSoft
                                            font.family: "monospace"
                                            font.pixelSize: 11
                                        }

                                        RowLayout {
                                            spacing: 8
                                            visible: dialog.pcCanSetUp || Chiaki.pcFixCommand() !== ""

                                            // Windows: the driver's setup that comes with the app (Windows asks for
                                            // permission); Linux: the rule, through pkexec (asks for the password)
                                            C.PillButton {
                                                kind: "primary"
                                                visible: dialog.pcCanSetUp
                                                enabled: !dialog.pcSettingUp
                                                text: dialog.pcSettingUp ? qsTr("Setting up…") : qsTr("Set up controllers")
                                                onClicked: {
                                                    dialog.pcSettingUp = true;
                                                    dialog.pcSetUpNote = "";
                                                    Chiaki.pcSetUpControllers();
                                                }
                                            }

                                            C.PillButton {
                                                kind: dialog.pcCanSetUp ? "ghost" : "primary"
                                                visible: Chiaki.pcFixCommand() !== "" && (!dialog.pcCanSetUp || dialog.pcSetUpFailed)
                                                text: qsTr("Copy the command")
                                                onClicked: Chiaki.pcCopyFixCommand()
                                            }

                                            C.PillButton {
                                                kind: "ghost"
                                                visible: !dialog.pcSettingUp
                                                text: qsTr("Check again")
                                                onClicked: dialog.pcPadsProblem = Chiaki.pcPadsProblem()
                                            }
                                        }
                                    }

                                    Label {
                                        Layout.fillWidth: true
                                        wrapMode: Text.WordWrap
                                        color: C.Theme.textDim
                                        font.pixelSize: 12
                                        textFormat: Text.PlainText
                                        text: Chiaki.pcNote()
                                    }
                                }
                            }

                            // A game computer: what it shares, changed on a page of its own (as from its card)
                            RowLayout {
                                Layout.fillWidth: true
                                visible: dialog.gcChosen
                                spacing: 12

                                Label {
                                    Layout.fillWidth: true
                                    wrapMode: Text.WordWrap
                                    color: C.Theme.textSoft
                                    font.pixelSize: 13
                                    textFormat: Text.PlainText
                                    text: dialog.gcChosen && dialog.chosen.target && dialog.chosen.target.kind
                                          ? qsTr("It shares “%1”.").arg(dialog.chosen.target.title)
                                          : qsTr("It shares its whole screen, as a console does.")
                                }

                                C.PillButton {
                                    small: true
                                    kind: "ghost"
                                    text: qsTr("What it shares…")
                                    onClicked: root.showGameComputerShareDialog(dialog.chosen.gcId, dialog.chosen.name, dialog.chosen.target)
                                }
                            }

                            // Its picture, frame rate and bit rate are a game computer's own (from 1.0.0)
                            Label {
                                readonly property var picture: dialog.gcChosen
                                    ? Chiaki.gameComputerPicture(Chiaki.settings.gameComputerHeight, Chiaki.settings.gameComputerFps,
                                                                 Chiaki.settings.gameComputerBitrate) : null
                                Layout.fillWidth: true
                                visible: dialog.gcChosen
                                wrapMode: Text.WordWrap
                                color: C.Theme.textDim
                                font.pixelSize: 12
                                textFormat: Text.PlainText
                                text: !picture ? ""
                                      : qsTr("%1p at %2 frames a second, %3 (Settings, Stream quality). While friends are there, at most %4 Mbit/s for each.")
                                        .arg(picture.height).arg(picture.fps)
                                        .arg(picture.auto ? qsTr("bit rate Auto") : qsTr("%1 Mbit/s").arg(picture.mbps))
                                        .arg(picture.friendsMbps)
                            }

                            // A console whose HDMI goes through a capture card: friends get the card's
                            // picture and sound, their controllers still reach the console
                            ColumnLayout {
                                Layout.fillWidth: true
                                visible: !dialog.pcChosen && !!dialog.chosen && !dialog.gcChosen
                                spacing: 8

                                C.ToggleRow {
                                    readonly property bool found: dialog.cardDevices.length > 0
                                    Layout.fillWidth: true
                                    // Without a card, only there to be switched off
                                    enabled: found || checked
                                    toggle.visible: found || checked
                                    iconName: "tv"
                                    title: qsTr("Picture from a capture card")
                                    subtitle: found ? qsTr("Your friends see and hear the card; their controllers still play through Remote Play")
                                                    : qsTr("No capture card found on this computer. Plug one in, then open this page again.")
                                    checked: !!Chiaki.settings.coplayCard
                                    onToggled: Chiaki.settings.coplayCard = checked
                                }

                                C.Dropdown {
                                    Layout.fillWidth: true
                                    visible: !!Chiaki.settings.coplayCard && dialog.cardDevices.length > 0
                                    Accessible.name: qsTr("Capture card")
                                    model: dialog.cardDevices.map((d) => d.title)
                                    currentIndex: dialog.cardIndex
                                    // A new list alone would select its first one
                                    onModelChanged: currentIndex = Qt.binding(() => dialog.cardIndex)
                                    displayText: currentIndex < 0 ? qsTr("Choose a capture card") : currentText
                                    onActivated: (index) => {
                                        if (dialog.cardDevices[index])
                                            Chiaki.settings.coplayCardTarget = dialog.cardDevices[index];
                                    }
                                }

                                // Without the card the console's own picture goes out, and the page says so
                                Label {
                                    Layout.fillWidth: true
                                    visible: !!Chiaki.settings.coplayCard && dialog.cardIndex < 0 && text.length > 0
                                    wrapMode: Text.WordWrap
                                    textFormat: Text.PlainText
                                    color: C.Theme.wait
                                    font.pixelSize: 13
                                    text: dialog.cardGone.length > 0
                                          ? qsTr("Your capture card “%1” is not plugged in. Without it your friends get the console's own picture.").arg(dialog.cardGone)
                                          : dialog.cardDevices.length > 0 ? qsTr("Choose your capture card. Without one your friends get the console's own picture.") : ""
                                }
                            }
                        }

                        // ------------------------------------------------ who can join

                        ColumnLayout {
                            Layout.fillWidth: true
                            visible: !dialog.switching
                            spacing: 8

                            C.SectionLabel {
                                text: qsTr("Who can join")
                            }

                            GridLayout {
                                Layout.fillWidth: true
                                columns: page.mainWidth >= 540 ? 2 : 1
                                columnSpacing: 10
                                rowSpacing: 10

                                ChoiceCard {
                                    chosen: !dialog.publicRoom
                                    title: qsTr("Private")
                                    subtitle: qsTr("Only friends I send my invite to")
                                    onClicked: Chiaki.settings.coplayHostPublic = false

                                    IconTile {
                                        iconName: "lock"
                                    }
                                }

                                ChoiceCard {
                                    chosen: dialog.publicRoom
                                    title: qsTr("Public room")
                                    subtitle: qsTr("Listed for everybody under Join")
                                    onClicked: Chiaki.settings.coplayHostPublic = true

                                    IconTile {
                                        iconName: "globe"
                                        color: Qt.rgba(124 / 255, 134 / 255, 1, 0.18)
                                        iconColor: "#b9bfff"
                                    }
                                }
                            }

                            // What a public room is called, and who gets in, which a private session has too
                            C.Card {
                                Layout.fillWidth: true
                                radius: 18
                                implicitHeight: publicColumn.implicitHeight + 28

                                ColumnLayout {
                                    id: publicColumn
                                    anchors {
                                        top: parent.top
                                        left: parent.left
                                        right: parent.right
                                        topMargin: 14
                                        leftMargin: 16
                                        rightMargin: 16
                                    }
                                    spacing: 12

                                    Rectangle {
                                        Layout.fillWidth: true
                                        visible: dialog.publicRoom && !dialog.roomsOn
                                        implicitHeight: roomsOffLabel.implicitHeight + 20
                                        radius: 12
                                        color: Qt.rgba(245 / 255, 185 / 255, 66 / 255, 0.12)
                                        border.width: 1
                                        border.color: Qt.rgba(245 / 255, 185 / 255, 66 / 255, 0.4)

                                        Label {
                                            id: roomsOffLabel
                                            anchors {
                                                left: parent.left
                                                right: parent.right
                                                verticalCenter: parent.verticalCenter
                                                leftMargin: 12
                                                rightMargin: 12
                                            }
                                            wrapMode: Text.WordWrap
                                            color: "#fbd98c"
                                            font.pixelSize: 13
                                            text: !Chiaki.settings.coplayRoomsOn
                                                  ? qsTr("Public rooms are switched off in the Play Together settings (Network).")
                                                  : qsTr("A public room needs the meeting point, which is switched off in the Play Together settings (Network).")
                                        }
                                    }

                                    GridLayout {
                                        Layout.fillWidth: true
                                        visible: dialog.publicRoom
                                        columns: page.mainWidth >= 560 ? 2 : 1
                                        columnSpacing: 12
                                        rowSpacing: 12

                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            Layout.preferredWidth: 300
                                            spacing: 5

                                            Label {
                                                text: qsTr("Title")
                                                color: C.Theme.textSoft
                                                font.pixelSize: 13
                                                font.weight: Font.Bold
                                            }

                                            C.TextField {
                                                id: titleField
                                                Layout.fillWidth: true
                                                maximumLength: 60
                                                text: Chiaki.settings.coplayRoomTitle
                                                onEditingFinished: Chiaki.settings.coplayRoomTitle = text
                                                Accessible.name: qsTr("Title")
                                                Accessible.description: dialog.defaultTitle

                                                leftPadding: 12
                                                rightPadding: 12
                                                topPadding: 0
                                                bottomPadding: 0
                                                color: C.Theme.text
                                                font.pixelSize: 14
                                                font.weight: Font.DemiBold
                                                // The field's own placeholder would float onto its border
                                                background: Rectangle {
                                                    implicitWidth: 120
                                                    implicitHeight: 40
                                                    radius: C.Theme.radiusField
                                                    color: C.Theme.field
                                                    border.width: titleField.activeFocus ? 2 : 1
                                                    border.color: !titleField.activeFocus ? Qt.rgba(1, 1, 1, 0.12)
                                                                : titleField.readOnly ? C.Theme.focus : C.Theme.brandFrom

                                                    Text {
                                                        anchors {
                                                            left: parent.left
                                                            right: parent.right
                                                            verticalCenter: parent.verticalCenter
                                                            leftMargin: titleField.leftPadding
                                                            rightMargin: titleField.rightPadding
                                                        }
                                                        visible: titleField.length === 0 && titleField.preeditText.length === 0
                                                        elide: Text.ElideRight
                                                        textFormat: Text.PlainText
                                                        text: dialog.defaultTitle
                                                        color: C.Theme.textDim
                                                        font: titleField.font
                                                    }
                                                }
                                            }
                                        }

                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            Layout.preferredWidth: 170
                                            spacing: 5

                                            Label {
                                                text: qsTr("Language")
                                                color: C.Theme.textSoft
                                                font.pixelSize: 13
                                                font.weight: Font.Bold
                                            }

                                            C.ComboBox {
                                                id: languageCombo
                                                Layout.fillWidth: true
                                                // The first entry is "any": the room does not say
                                                readonly property var codes: [""].concat(Chiaki.settings.coplayLanguages.map((l) => l[0]))
                                                model: [qsTr("Any language")].concat(Chiaki.settings.coplayLanguages.map((l) => l[1]))
                                                currentIndex: Math.max(0, codes.indexOf(Chiaki.settings.coplayRoomLanguage))
                                                onActivated: (index) => Chiaki.settings.coplayRoomLanguage = codes[index]
                                                Accessible.name: qsTr("Language")

                                                implicitHeight: 40
                                                font.pixelSize: 14
                                                font.weight: Font.DemiBold
                                                leftPadding: 0
                                                rightPadding: 36
                                                background: Rectangle {
                                                    implicitWidth: 120
                                                    implicitHeight: 40
                                                    radius: C.Theme.radiusField
                                                    color: C.Theme.field
                                                    border.width: languageCombo.visualFocus ? 2 : 1
                                                    border.color: languageCombo.visualFocus ? C.Theme.focus
                                                                : Qt.rgba(1, 1, 1, languageCombo.hovered ? 0.2 : 0.12)
                                                }
                                                indicator: C.Icon {
                                                    x: languageCombo.width - width - 12
                                                    y: (languageCombo.height - height) / 2
                                                    iconName: "chevron-down"
                                                    size: 16
                                                    color: C.Theme.textSoft
                                                }
                                                popup.background: Rectangle {
                                                    radius: 10
                                                    color: C.Theme.popup
                                                    border.width: 1
                                                    border.color: Qt.rgba(1, 1, 1, 0.16)
                                                }
                                            }
                                        }
                                    }

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 6

                                        Label {
                                            text: qsTr("Who gets in")
                                            color: C.Theme.textSoft
                                            font.pixelSize: 13
                                            font.weight: Font.Bold
                                        }

                                        GridLayout {
                                            Layout.fillWidth: true
                                            columns: page.mainWidth >= 600 ? 3 : 1
                                            columnSpacing: 8
                                            rowSpacing: 8

                                            Repeater {
                                                model: [
                                                    { icon: "door", text: qsTr("Ask to join"), sub: qsTr("You approve each player first") },
                                                    { icon: "eye", text: qsTr("Join as viewers"), sub: qsTr("They play once you allow it") },
                                                    { icon: "people", text: qsTr("Join and play"), sub: qsTr("No approval, they play right away") },
                                                ]

                                                ChoiceCard {
                                                    id: doorChoice
                                                    required property var modelData
                                                    required property int index

                                                    compact: true
                                                    chosen: dialog.door === index
                                                    title: modelData.text
                                                    subtitle: modelData.sub
                                                    onClicked: dialog.chooseDoor(index)

                                                    C.Icon {
                                                        iconName: doorChoice.modelData.icon
                                                        size: 18
                                                        color: doorChoice.chosen ? "#cdb6ff" : C.Theme.textSoft
                                                    }
                                                }
                                            }
                                        }

                                        // "Only me" leaves nobody else at the controller, whatever the door says
                                        Label {
                                            Layout.fillWidth: true
                                            visible: Chiaki.settings.coplayMixMode === 2
                                            wrapMode: Text.WordWrap
                                            color: C.Theme.textDim
                                            font.pixelSize: 12
                                            text: qsTr("While only you control (Who controls: Only me), everybody watches either way.")
                                        }
                                    }

                                    // A picture of the game now and then, taken from the stream on this
                                    // computer (StreamSession, CoPlayRoomAnnouncer); none in streamer mode
                                    C.ToggleRow {
                                        visible: dialog.publicRoom && dialog.roomsOn
                                        iconName: "monitor"
                                        title: qsTr("Live picture in the list")
                                        subtitle: Chiaki.settings.streamerMode ? qsTr("Off while streamer mode is on.")
                                                : (Chiaki.settings.audioVideoDisabled & 0x02) !== 0 ? qsTr("Needs the picture on this computer: “I play on the TV” is on.")
                                                : qsTr("A small picture of your game every 45 seconds, so that people see what you play.")
                                        enabled: !Chiaki.settings.streamerMode
                                        checked: !!Chiaki.settings.coplayRoomPreview && !Chiaki.settings.streamerMode
                                        onToggled: Chiaki.settings.coplayRoomPreview = checked
                                    }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        visible: dialog.publicRoom && dialog.roomsOn
                                        spacing: 8

                                        C.Icon {
                                            Layout.alignment: Qt.AlignTop
                                            Layout.topMargin: 1
                                            iconName: "shield"
                                            size: 16
                                            color: C.Theme.headingSoft
                                        }

                                        Label {
                                            Layout.fillWidth: true
                                            wrapMode: Text.WordWrap
                                            color: C.Theme.textSoft
                                            font.pixelSize: 13
                                            lineHeight: 1.15
                                            text: qsTr("Players connect to your computer directly and so learn its internet address; in a public room, anybody who reads the list. Your private invites stay private.")
                                        }
                                    }
                                }
                            }
                        }

                        // ------------------------------------------------ players

                        ColumnLayout {
                            Layout.fillWidth: true
                            visible: !dialog.switching
                            spacing: 8

                            C.SectionLabel {
                                text: qsTr("Players")
                            }

                            GridLayout {
                                id: playersGrid
                                readonly property bool sideBySide: page.mainWidth >= 600
                                Layout.fillWidth: true
                                columns: sideBySide ? 2 : 1
                                columnSpacing: 12
                                rowSpacing: 12

                                C.Card {
                                    Layout.fillWidth: !playersGrid.sideBySide
                                    Layout.preferredWidth: playersGrid.sideBySide ? 230 : -1
                                    Layout.fillHeight: true
                                    radius: 16
                                    implicitWidth: friendsColumn.implicitWidth + 24
                                    implicitHeight: friendsColumn.implicitHeight + 16

                                    // The title and the stepper on one line, what it means below across the whole
                                    // card: "You and up to 15 friends" does not fit beside the stepper in 230 px
                                    ColumnLayout {
                                        id: friendsColumn
                                        anchors {
                                            left: parent.left
                                            right: parent.right
                                            verticalCenter: parent.verticalCenter
                                            leftMargin: 14
                                            rightMargin: 10
                                        }
                                        spacing: 2

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 10

                                            // Everybody counts, you too: "2" is you and one friend, as the room list counts
                                            Label {
                                                id: roomSizeTitle
                                                Layout.fillWidth: true
                                                elide: Text.ElideRight
                                                text: qsTr("Room size")
                                                color: C.Theme.text
                                                font.pixelSize: 14
                                                font.weight: Font.ExtraBold
                                            }

                                            C.Stepper {
                                                Accessible.name: roomSizeTitle.text
                                                // A room of 8 from this computer, 16 through a relay, you with them
                                                to: dialog.relayAddress.length > 0 ? 16 : 8
                                                value: Math.min(Chiaki.settings.coplayMaxGuests + 1, to)
                                                from: 2
                                                lessText: qsTr("Fewer players")
                                                moreText: qsTr("More players")
                                                onMoved: (n) => Chiaki.settings.coplayMaxGuests = n - 1
                                            }
                                        }

                                        Label {
                                            readonly property int friends: Math.min(Chiaki.settings.coplayMaxGuests, dialog.relayAddress.length > 0 ? 15 : 7)
                                            Layout.fillWidth: true
                                            wrapMode: Text.WordWrap
                                            textFormat: Text.PlainText
                                            text: friends === 1 ? qsTr("You and 1 friend")
                                                : qsTr("You and up to %1 friends").arg(friends)
                                            color: C.Theme.textDim
                                            font.pixelSize: 12
                                        }
                                    }
                                }

                                C.Card {
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                    // Who controls a game: there is none to talk about
                                    visible: !dialog.talkChosen
                                    radius: 16
                                    implicitHeight: controlColumn.implicitHeight + 18

                                    ColumnLayout {
                                        id: controlColumn
                                        anchors {
                                            left: parent.left
                                            right: parent.right
                                            verticalCenter: parent.verticalCenter
                                            leftMargin: 14
                                            rightMargin: 10
                                        }
                                        spacing: 6

                                        Label {
                                            text: qsTr("Who controls")
                                            color: C.Theme.text
                                            font.pixelSize: 14
                                            font.weight: Font.ExtraBold
                                        }

                                        C.Segmented {
                                            Layout.fillWidth: true
                                            model: dialog.pcChosen || dialog.gcChosen ? [qsTr("Together"), qsTr("One at a time"), qsTr("Only me"), qsTr("Each their own")]
                                                                   : [qsTr("Together"), qsTr("One at a time"), qsTr("Only me")]
                                            currentIndex: dialog.mixMode
                                            onActivated: (index) => Chiaki.settings.coplayMixMode = index
                                        }

                                        Label {
                                            Layout.fillWidth: true
                                            wrapMode: Text.WordWrap
                                            color: C.Theme.textDim
                                            font.pixelSize: 12
                                            textFormat: Text.PlainText
                                            text: dialog.controlHints[dialog.mixMode] || dialog.controlHints[0]
                                        }
                                    }
                                }
                            }

                            GridLayout {
                                Layout.fillWidth: true
                                columns: Math.max(1, Math.min(Chiaki.settings.coplayWebSupported || dialog.relayAddress.length > 0 ? 3 : 2, Math.floor((page.mainWidth + 10) / 270)))
                                columnSpacing: 10
                                rowSpacing: 10

                                C.ToggleRow {
                                    // With a relay, the relay takes the browsers
                                    visible: !!Chiaki.settings.coplayWebSupported || dialog.relayAddress.length > 0
                                    iconName: "browser"
                                    title: qsTr("Browsers allowed")
                                    subtitle: qsTr("Friends without the app")
                                    checked: !!Chiaki.settings.coplayWebGuests
                                    onToggled: Chiaki.settings.coplayWebGuests = checked
                                }

                                C.ToggleRow {
                                    visible: !!dialog.chosen
                                    iconName: "moon"
                                    // Only the last friend out is asked (coplay Host::MaySleep())
                                    title: qsTr("Last one out may rest it")
                                    subtitle: qsTr("For lending it while you’re out")
                                    checked: !!Chiaki.settings.coplayGuestsMaySleep
                                    onToggled: Chiaki.settings.coplayGuestsMaySleep = checked
                                }

                                // The room stays while the console sleeps, and friends wake it to play on
                                C.ToggleRow {
                                    visible: !!dialog.chosen
                                    iconName: "power"
                                    title: qsTr("Room stays while it sleeps")
                                    subtitle: qsTr("Friends can wake the console")
                                    checked: !!Chiaki.settings.coplayKeepRoomAsleep
                                    onToggled: Chiaki.settings.coplayKeepRoomAsleep = checked
                                }

                                // The same setting as "On this computer" (Settings › General), where picture and
                                // sound can also be switched off one by one
                                C.ToggleRow {
                                    visible: !!dialog.chosen
                                    iconName: "tv"
                                    title: qsTr("I play on the TV")
                                    subtitle: qsTr("No picture or sound here")
                                    checked: (Chiaki.settings.audioVideoDisabled & 0x02) !== 0
                                    onToggled: Chiaki.settings.audioVideoDisabled = checked ? 3 : 0
                                }
                            }

                            // A relay (docs/relay.md): for an upload too small for everybody. None, the
                            // project's for supporters, or a server of the host's own.
                            C.Card {
                                id: relayCard
                                readonly property bool offered: !!Chiaki.settings.coplayProjectRelayOffered
                                /** 0 none, 1 the project's, 2 the host's own (the setting) */
                                readonly property int mode: Chiaki.settings.coplayRelayMode || 0
                                /** The choices on screen: the project's only where this build knows it */
                                readonly property var modes: offered ? [0, 1, 2] : [0, 2]
                                Layout.fillWidth: true
                                radius: 16
                                implicitHeight: relayColumn.implicitHeight + 26

                                ColumnLayout {
                                    id: relayColumn
                                    anchors {
                                        top: parent.top
                                        left: parent.left
                                        right: parent.right
                                        topMargin: 13
                                        leftMargin: 12
                                        rightMargin: 14
                                    }
                                    spacing: 10

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 12

                                        Rectangle {
                                            Layout.preferredWidth: 34
                                            Layout.preferredHeight: 34
                                            Layout.alignment: Qt.AlignTop
                                            radius: 10
                                            color: Qt.rgba(0.49, 0.53, 1, 0.14)

                                            C.Icon {
                                                anchors.centerIn: parent
                                                iconName: "cloud"
                                                size: 18
                                                color: C.Theme.headingSoft
                                            }
                                        }

                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 1

                                            Label {
                                                Layout.fillWidth: true
                                                text: qsTr("Relay")
                                                color: C.Theme.text
                                                font.pixelSize: 14
                                                font.weight: Font.Bold
                                            }

                                            Label {
                                                Layout.fillWidth: true
                                                wrapMode: Text.WordWrap
                                                color: C.Theme.textDim
                                                font.pixelSize: 12
                                                text: relayCard.mode === 1
                                                      ? qsTr("For supporters of the project: its server sends the game to every friend, so this computer sends it only once, and a room holds up to 16 players, you included.")
                                                      : relayCard.mode === 2
                                                        ? qsTr("A server of yours sends the game to every friend, so this computer sends it only once, and a room holds up to 16 players, you included.")
                                                        : qsTr("Friends join this computer directly, and its upload carries them all. A relay helps when it cannot, or when a friend's router and yours cannot connect.")
                                            }
                                        }
                                    }

                                    C.Segmented {
                                        Layout.fillWidth: true
                                        model: relayCard.offered ? [qsTr("Off"), qsTr("The project's relay"), qsTr("Your own relay")]
                                                                 : [qsTr("Off"), qsTr("Your own relay")]
                                        currentIndex: Math.max(0, relayCard.modes.indexOf(relayCard.mode))
                                        onActivated: (index) => Chiaki.settings.coplayRelayMode = relayCard.modes[index]
                                    }

                                    // The project's relay: the supporter key of Settings › Supporter, kept there only
                                    RowLayout {
                                        Layout.fillWidth: true
                                        visible: relayCard.mode === 1
                                        spacing: 10

                                        Text {
                                            Layout.fillWidth: true
                                            wrapMode: Text.WordWrap
                                            font.pixelSize: 13
                                            color: C.Theme.textSoft
                                            textFormat: Text.PlainText
                                            text: (Chiaki.settings.supporterStatus || {}).valid
                                                  ? qsTr("♥ With your supporter key, valid until %1.").arg(Chiaki.settings.supporterStatus.until)
                                                  : qsTr("Needs your supporter key, under Settings › Supporter.")
                                        }

                                        C.PillButton {
                                            small: true
                                            iconName: "heart"
                                            text: qsTr("Supporter")
                                            onClicked: root.showSettingsDialog("supporter")
                                        }
                                    }

                                    // The host's own relay: the link it printed, with its access key
                                    C.Field {
                                        Layout.fillWidth: true
                                        visible: relayCard.mode === 2
                                        Accessible.name: qsTr("Relay link")
                                        hint: qsTr("Paste the link your relay printed: controltogether-relay://…")
                                        echoMode: Chiaki.settings.streamerMode && readOnly ? TextInput.Password : TextInput.Normal
                                        text: Chiaki.settings.coplayRelay || ""
                                        onEditingFinished: Chiaki.settings.coplayRelay = text
                                    }

                                    Label {
                                        Layout.fillWidth: true
                                        visible: relayCard.mode !== 0 && text.length > 0
                                        wrapMode: Text.WordWrap
                                        font.pixelSize: 12
                                        color: (Chiaki.settings.coplayRelayProblem || "").length > 0 ? "#ffb4a2" : "#9ff0cc"
                                        textFormat: Text.PlainText
                                        text: (Chiaki.settings.coplayRelayProblem || "").length > 0 ? Chiaki.settings.coplayRelayProblem
                                              : relayCard.mode === 1
                                                ? qsTr("Friends join through the project's relay. If it does not take the key, they join this computer directly.")
                                                : dialog.relayAddress.length > 0
                                                  ? qsTr("Friends join through your relay at %1.").arg(dialog.relayAddress)
                                                  : ""
                                    }

                                    // The most the relay asks for each friend, as it said the last time (the project's: 10 Mbit/s)
                                    Label {
                                        readonly property int kbps: Chiaki.settings.coplayRelayMaxKbps || 0
                                        Layout.fillWidth: true
                                        visible: relayCard.mode !== 0 && kbps > 0 && (Chiaki.settings.coplayRelayProblem || "").length === 0
                                        wrapMode: Text.WordWrap
                                        font.pixelSize: 12
                                        color: C.Theme.textDim
                                        textFormat: Text.PlainText
                                        text: qsTr("Through the relay at most %1 Mbit/s for each friend: the picture keeps within it.").arg(Math.round(kbps / 100) / 10)
                                    }

                                    C.TextLink {
                                        visible: relayCard.mode === 1
                                        text: qsTr("Get a key: support the project")
                                        iconName: "external"
                                        onClicked: Qt.openUrlExternally("https://ko-fi.com/crypto90")
                                    }

                                    C.TextLink {
                                        visible: relayCard.mode === 2
                                        text: dialog.relayAddress.length > 0 ? qsTr("How the relay works…") : qsTr("Set up a relay…")
                                        iconName: "external"
                                        onClicked: Qt.openUrlExternally("https://github.com/Crypto90/ControlTogether/blob/main/docs/relay.md")
                                    }
                                }
                            }

                        }
                    }

                    // ==================================================== what others see, and the invites

                    ColumnLayout {
                        visible: !dialog.switching
                        Layout.preferredWidth: page.sideWidth
                        Layout.maximumWidth: page.sideWidth
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignTop
                        spacing: 16

                        // ------------------------------------------------ the room as the list shows it

                        ColumnLayout {
                            Layout.fillWidth: true
                            visible: dialog.publicRoom
                            spacing: 8

                            C.SectionLabel {
                                text: qsTr("Your room in the list")
                            }

                            Item {
                                id: preview
                                Layout.fillWidth: true
                                implicitHeight: previewRow.implicitHeight + 24
                                // Not listed while public rooms or the meeting point are off
                                opacity: dialog.roomsOn ? 1 : 0.5

                                Shape {
                                    anchors.fill: parent
                                    layer.enabled: true
                                    layer.samples: 4

                                    ShapePath {
                                        fillColor: C.Theme.card
                                        strokeColor: Qt.rgba(124 / 255, 134 / 255, 1, 0.45)
                                        strokeWidth: 1
                                        strokeStyle: ShapePath.DashLine
                                        dashPattern: [4, 3]
                                        startX: 18.5
                                        startY: 0.5
                                        PathLine { x: preview.width - 0.5 - 18; y: 0.5 }
                                        PathArc { x: preview.width - 0.5; y: 18.5; radiusX: 18; radiusY: 18 }
                                        PathLine { x: preview.width - 0.5; y: preview.height - 0.5 - 18 }
                                        PathArc { x: preview.width - 0.5 - 18; y: preview.height - 0.5; radiusX: 18; radiusY: 18 }
                                        PathLine { x: 18.5; y: preview.height - 0.5 }
                                        PathArc { x: 0.5; y: preview.height - 0.5 - 18; radiusX: 18; radiusY: 18 }
                                        PathLine { x: 0.5; y: 18.5 }
                                        PathArc { x: 18.5; y: 0.5; radiusX: 18; radiusY: 18 }
                                    }
                                }

                                RowLayout {
                                    id: previewRow
                                    anchors {
                                        left: parent.left
                                        right: parent.right
                                        verticalCenter: parent.verticalCenter
                                        margins: 12
                                    }
                                    spacing: 12

                                    // The game's picture where the app has one, otherwise its initial, as in the list
                                    Item {
                                        Layout.preferredWidth: 64
                                        Layout.preferredHeight: 64
                                        Layout.alignment: Qt.AlignTop

                                        Rectangle {
                                            anchors.fill: parent
                                            radius: 14
                                            gradient: Gradient {
                                                GradientStop { position: 0.0; color: C.Theme.brandFrom }
                                                GradientStop { position: 1.0; color: C.Theme.brandTo }
                                            }

                                            Label {
                                                anchors.centerIn: parent
                                                visible: cover.status !== Image.Ready
                                                color: "#ffffff"
                                                font.pixelSize: 28
                                                font.weight: Font.ExtraBold
                                                textFormat: Text.PlainText
                                                text: (dialog.roomGame || dialog.roomTitle || "?").trim().charAt(0).toUpperCase()
                                            }
                                        }

                                        Image {
                                            id: cover
                                            anchors.fill: parent
                                            visible: false
                                            layer.enabled: true
                                            fillMode: Image.PreserveAspectCrop
                                            asynchronous: true
                                            sourceSize.width: 128
                                            sourceSize.height: 128
                                            // Sony's image server makes a small one
                                            source: dialog.roomCover ? dialog.roomCover + "?w=192" : ""
                                        }

                                        Rectangle {
                                            id: coverMask
                                            anchors.fill: parent
                                            radius: 14
                                            visible: false
                                            layer.enabled: true
                                        }

                                        MultiEffect {
                                            anchors.fill: parent
                                            visible: cover.status === Image.Ready
                                            source: cover
                                            maskEnabled: true
                                            maskSource: coverMask
                                        }
                                    }

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 4

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 6

                                            Label {
                                                Layout.fillWidth: true
                                                Layout.maximumWidth: implicitWidth
                                                elide: Text.ElideRight
                                                color: C.Theme.text
                                                font.pixelSize: 15
                                                font.weight: Font.ExtraBold
                                                textFormat: Text.PlainText
                                                text: dialog.roomTitle
                                            }

                                            // A supporter's room has a heart and comes first, in the project's own list
                                            Label {
                                                visible: !!(Chiaki.settings.supporterStatus || {}).valid && !!Chiaki.settings.coplayRoomsProject
                                                color: "#ff8a87"
                                                font.pixelSize: 14
                                                font.weight: Font.ExtraBold
                                                text: "♥"
                                                Accessible.name: qsTr("Hosted by a supporter of the project")
                                            }

                                            Item {
                                                Layout.fillWidth: true
                                            }
                                        }

                                        Label {
                                            Layout.fillWidth: true
                                            elide: Text.ElideRight
                                            color: C.Theme.textSoft
                                            font.pixelSize: 12
                                            textFormat: Text.PlainText
                                            text: dialog.roomGame
                                                  ? qsTr("%1 plays %2").arg(dialog.hostName).arg(dialog.roomGame)
                                                  : qsTr("Hosted by %1").arg(dialog.hostName)
                                        }

                                        Flow {
                                            Layout.fillWidth: true
                                            Layout.topMargin: 2
                                            spacing: 5

                                            C.Badge {
                                                small: true
                                                tone: "system"
                                                visible: text !== ""
                                                text: dialog.consoleName
                                            }
                                            C.Badge {
                                                small: true
                                                text: qsTr("%1 / %2 players").arg(1).arg(Chiaki.settings.coplayMaxGuests + 1)
                                            }
                                            C.Badge {
                                                small: true
                                                text: dialog.languageName(Chiaki.settings.coplayRoomLanguage)
                                            }
                                            C.Badge {
                                                small: true
                                                tone: "play"
                                                text: dialog.controlName
                                            }
                                            C.Badge {
                                                small: true
                                                tone: "door"
                                                text: dialog.doorNames[dialog.door] || dialog.doorNames[0]
                                            }
                                            C.Badge {
                                                small: true
                                                visible: dialog.roomWeb
                                                tone: "web"
                                                text: qsTr("Browsers welcome")
                                            }
                                        }
                                    }
                                }
                            }

                            Label {
                                Layout.fillWidth: true
                                wrapMode: Text.WordWrap
                                color: C.Theme.textDim
                                font.pixelSize: 12
                                lineHeight: 1.15
                                text: qsTr("The list shows the title, the language, the game your console runs and how many play, and with the live picture on a small picture of your game. It names no address: players find you through the meeting point. A public room has an invite of its own, which changes when the room closes, so that strangers cannot come back later; your private invite does not lead into it. While playing, the menu shows who knocks, and lets you close the room to newcomers and remove and block a player.")
                            }
                        }

                        // ------------------------------------------------ invites

                        C.Card {
                            Layout.fillWidth: true
                            implicitHeight: inviteColumn.implicitHeight + 28

                            ColumnLayout {
                                id: inviteColumn
                                anchors {
                                    top: parent.top
                                    left: parent.left
                                    right: parent.right
                                    topMargin: 14
                                    leftMargin: 16
                                    rightMargin: 16
                                }
                                spacing: 10

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 4

                                    C.SectionLabel {
                                        text: qsTr("Invites")
                                    }

                                    Label {
                                        Layout.fillWidth: true
                                        wrapMode: Text.WordWrap
                                        color: C.Theme.textSoft
                                        font.pixelSize: 13
                                        lineHeight: 1.15
                                        text: dialog.publicRoom
                                              ? qsTr("Players find your room in the list. To send friends straight to it, copy its invite. It is new for every public session.")
                                              : qsTr("Send this to your friends, now or while you play. It stays the same every time you host privately, until you make a new one under Settings › Network & invites, or strangers may have it from the viewer queue or your room link: then the app makes a new one and says so.")
                                    }
                                }

                                ColumnLayout {
                                    id: invites
                                    Layout.fillWidth: true
                                    spacing: 8

                                    readonly property int port: Chiaki.settings.coplayPort
                                    /** 0 nothing asked yet, 1 looking, 2 found, 3 not found */
                                    readonly property int lookup: Chiaki.settings.coplayPublicLookupState || 0
                                    readonly property string publicInvite: Chiaki.settings.coplayInvitePublic || ""
                                    readonly property string ipv6Invite: Chiaki.settings.coplayInviteIPv6 || ""
                                    /** The link everybody can open, with or without the app; empty when browsers cannot join. */
                                    readonly property string webLink: !!Chiaki.settings.coplayMeetOn && !!Chiaki.settings.coplayWebGuests
                                                                      ? (Chiaki.settings.coplayInviteWeb || "") : ""
                                    /** The app's own invites: shown at once only where there is no such link. */
                                    property bool more: false
                                    readonly property bool showApp: more || webLink.length === 0

                                    // The address on the internet is asked from a server out there: only now
                                    // that somebody wants an invite
                                    Component.onCompleted: {
                                        if (lookup === 0 && Chiaki.settings.coplayLookupPublicAddress)
                                            Chiaki.settings.coplayLookupPublicAddress();
                                    }

                                    C.InviteLinkCard {
                                        visible: invites.webLink.length > 0
                                        link: invites.webLink
                                        secret: Chiaki.settings.streamerMode
                                    }

                                    // Twelve digits to say or type instead of an invite (docs/room-codes.md).
                                    // A public room's invites are new for every session: its code is in the room panel.
                                    C.RoomCodeRow {
                                        visible: !dialog.publicRoom && code.length > 0
                                        code: Chiaki.settings.coplayRoomCode || ""
                                        secret: Chiaki.settings.streamerMode
                                        note: qsTr("To say out loud: friends type it at play.controltogether.com or under Join in the app. It works while you host.")
                                    }

                                    // The app's own invites, for whom they help (a forwarded port, IPv6, a network of one's own)
                                    AbstractButton {
                                        id: moreInvites
                                        Layout.fillWidth: true
                                        visible: invites.webLink.length > 0
                                        hoverEnabled: true
                                        focusPolicy: Qt.StrongFocus
                                        implicitHeight: 58
                                        leftPadding: 16
                                        rightPadding: 14
                                        Accessible.name: qsTr("Other invites")
                                        onClicked: invites.more = !invites.more
                                        Keys.onPressed: (event) => C.FocusChain.handle(moreInvites, event)

                                        background: Rectangle {
                                            radius: 14
                                            color: Qt.rgba(1, 1, 1, moreInvites.down ? 0.09 : moreInvites.hovered ? 0.06 : 0.03)
                                            border.width: moreInvites.visualFocus ? 2 : 1
                                            border.color: moreInvites.visualFocus ? C.Theme.focus : C.Theme.line
                                        }

                                        contentItem: RowLayout {
                                            spacing: 12

                                            ColumnLayout {
                                                Layout.fillWidth: true
                                                spacing: 2

                                                Label {
                                                    Layout.fillWidth: true
                                                    elide: Text.ElideRight
                                                    text: qsTr("Other invites")
                                                    color: C.Theme.text
                                                    font.pixelSize: 14
                                                    font.weight: Font.Bold
                                                }

                                                Label {
                                                    Layout.fillWidth: true
                                                    elide: Text.ElideRight
                                                    text: dialog.relayAddress.length > 0 ? qsTr("For the app only") : qsTr("For the app only: internet, same network")
                                                    color: C.Theme.textDim
                                                    font.pixelSize: 12
                                                }
                                            }

                                            C.Icon {
                                                iconName: "chevron-down"
                                                size: 18
                                                color: C.Theme.textSoft
                                                rotation: invites.more ? 180 : 0
                                                Behavior on rotation { NumberAnimation { duration: 150 } }
                                            }
                                        }
                                    }

                                    Invite {
                                        visible: invites.showApp
                                        emphasised: invites.webLink.length === 0
                                        title: qsTr("Internet")
                                        secret: Chiaki.settings.streamerMode
                                        invite: invites.publicInvite
                                        busy: invites.lookup === 1
                                        actionText: invites.lookup === 3 ? qsTr("Try again") : ""
                                        onAction: Chiaki.settings.coplayLookupPublicAddress()
                                        note: {
                                            const meet = !!Chiaki.settings.coplayMeetOn;
                                            if (dialog.relayAddress.length > 0)
                                                return qsTr("For friends anywhere, also at home: they join through your relay at %1. Nothing to open on this computer.").arg(dialog.relayAddress);
                                            if (meet && invites.lookup === 1)
                                                return qsTr("Finding your public address…");
                                            if (meet && invites.publicInvite.length > 0) {
                                                return qsTr("For friends anywhere. With most routers they get in by themselves, through the meeting point. If a friend cannot connect, forward UDP port %1 to this computer in your router.").arg(invites.port)
                                                    + (invites.lookup === 3 ? " " + qsTr("Your public address could not be found, so this invite works through the meeting point only.") : "");
                                            }
                                            if (invites.publicInvite.length > 0)
                                                return qsTr("For friends anywhere. UDP port %1 has to reach this computer: forward it in your router.").arg(invites.port);
                                            if (invites.lookup === 1)
                                                return qsTr("Finding your public address…");
                                            if (invites.lookup === 3)
                                                return qsTr("Your public address could not be found. Check the internet connection, or enter your address in the Play Together settings.");
                                            return qsTr("For friends anywhere.");
                                        }
                                    }

                                    Invite {
                                        // With a relay, the invite above leads everybody there
                                        visible: invites.showApp && dialog.relayAddress.length === 0
                                        title: qsTr("Same network")
                                        dot: "#00f2ff"
                                        secret: Chiaki.settings.streamerMode
                                        invite: Chiaki.settings.coplayInviteLan || Chiaki.settings.coplayInvite
                                        note: qsTr("For friends in your home network or in the same VPN. Works right away.")
                                    }

                                    Invite {
                                        visible: invites.showApp && invites.ipv6Invite.length > 0
                                        title: qsTr("Internet, IPv6")
                                        dot: "#f0469b"
                                        secret: Chiaki.settings.streamerMode
                                        invite: invites.ipv6Invite
                                        note: qsTr("Try this one if the other internet invite does not work: many connections share their IPv4 address with others and can only be reached over IPv6. Your friend needs IPv6 too, and your router has to let UDP port %1 through.").arg(invites.port)
                                    }

                                    Label {
                                        Layout.fillWidth: true
                                        visible: !Chiaki.settings.coplayMeetOn && !!Chiaki.settings.coplayWebGuests
                                        wrapMode: Text.WordWrap
                                        color: C.Theme.textDim
                                        font.pixelSize: 12
                                        text: qsTr("Friends without the app could join from a web browser, but the meeting point that leads a browser to you is switched off in the Play Together settings.")
                                    }
                                }

                                // The meeting point
                                RowLayout {
                                    Layout.fillWidth: true
                                    visible: !!Chiaki.settings.coplayMeetOn
                                    spacing: 8

                                    C.Icon {
                                        Layout.alignment: Qt.AlignTop
                                        Layout.topMargin: 1
                                        iconName: "check"
                                        size: 15
                                        color: "#9ff0cc"
                                    }

                                    Label {
                                        Layout.fillWidth: true
                                        wrapMode: Text.WordWrap
                                        color: "#9ff0cc"
                                        font.pixelSize: 12
                                        text: dialog.relayAddress.length > 0
                                              ? qsTr("Friends find your relay through the meeting point: only the relay's ports need to be open.")
                                              : qsTr("Friends get in through the meeting point: with most routers, no port to open.")
                                    }
                                }
                            }
                        }

                        C.PillButton {
                            Layout.alignment: Qt.AlignLeft
                            kind: "ghost"
                            small: true
                            iconName: "sliders"
                            text: qsTr("Network settings…")
                            onClicked: root.showSettingsDialog("network")
                        }
                    }
                }
            }

            // ------------------------------------------------ what is about to start, and Start

            Rectangle {
                id: actionBar
                readonly property bool narrow: page.width < 640
                anchors {
                    left: parent.left
                    right: parent.right
                    bottom: parent.bottom
                }
                height: barLayout.implicitHeight + 28
                color: Qt.rgba(12 / 255, 10 / 255, 29 / 255, 0.92)

                Rectangle {
                    anchors {
                        top: parent.top
                        left: parent.left
                        right: parent.right
                    }
                    height: 1
                    color: C.Theme.line
                }

                GridLayout {
                    id: barLayout
                    anchors {
                        left: parent.left
                        right: parent.right
                        verticalCenter: parent.verticalCenter
                        leftMargin: page.gutter
                        rightMargin: page.gutter
                    }
                    // Narrow: the line above the buttons
                    columns: actionBar.narrow ? 1 : 2
                    columnSpacing: 14
                    rowSpacing: 10

                    Label {
                        Layout.fillWidth: true
                        visible: text.length > 0 || !actionBar.narrow
                        elide: Text.ElideRight
                        maximumLineCount: 1
                        color: C.Theme.textSoft
                        font.pixelSize: 14
                        textFormat: Text.PlainText
                        text: dialog.summary
                    }

                    RowLayout {
                        Layout.alignment: Qt.AlignRight
                        spacing: 14

                        C.PillButton {
                            kind: "ghost"
                            text: qsTr("Cancel")
                            onClicked: dialog.back()
                        }

                        C.PillButton {
                            kind: "brand"
                            iconName: dialog.settingUp ? "link" : dialog.resting ? "power" : "play"
                            text: dialog.buttonText
                            enabled: dialog.buttonEnabled
                            onClicked: dialog.accepted()
                        }
                    }
                }
            }

            // ------------------------------------------------ title bar

            Item {
                id: titleBar
                anchors {
                    top: parent.top
                    left: parent.left
                    right: parent.right
                }
                height: 64

                Rectangle {
                    anchors {
                        left: parent.left
                        right: parent.right
                        bottom: parent.bottom
                    }
                    height: 1
                    color: Qt.rgba(1, 1, 1, 0.06)
                }

                RowLayout {
                    anchors {
                        fill: parent
                        leftMargin: page.gutter
                        rightMargin: page.gutter
                    }
                    spacing: 14

                    // As DialogView's own: Escape and Cancel do the same, so it stays out of the focus chain
                    C.IconButton {
                        iconName: "back"
                        tip: qsTr("Back")
                        focusPolicy: Qt.NoFocus
                        onClicked: dialog.back()
                    }

                    Label {
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        color: C.Theme.text
                        font.pixelSize: 22
                        font.weight: Font.ExtraBold
                        textFormat: Text.PlainText
                        text: dialog.title
                    }

                    C.Avatar {
                        Layout.preferredWidth: 28
                        Layout.preferredHeight: 28
                        source: Chiaki.settings.coplayAvatarUrl
                        name: dialog.hostName
                    }

                    Label {
                        Layout.maximumWidth: Math.max(80, page.width * 0.3)
                        visible: page.width >= 520
                        elide: Text.ElideRight
                        color: C.Theme.textSoft
                        font.pixelSize: 13
                        textFormat: Text.StyledText
                        text: qsTr("Hosting as %1").arg("<b><font color=\"#f3f1ff\">" + dialog.hostName.replace(/&/g, "&amp;").replace(/</g, "&lt;") + "</font></b>")
                    }
                }
            }
        }
    }
}
