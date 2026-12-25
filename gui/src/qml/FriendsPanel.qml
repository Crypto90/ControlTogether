import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Effects

import org.streetpea.chiaking

import "chatdrafts.js" as Drafts
import "controls" as C

// Friends: who is online and what they play, friend requests, a friend code or link to add
// somebody, and the chats with friends. A panel on the right of the window, over the
// page. Everything that is sealed, sent and kept is FriendsClient's (friends.h,
// Chiaki.friends); this only shows it and passes on what the player does.
//
// Three faces: friends switched off (what they are, and the switch), the lists (status,
// add a friend, requests, friends, chats), and one chat.
Popup {
    id: panel

    readonly property var fr: Chiaki.friends
    /** The friend whose chat is open; empty for the lists. */
    property string chat: ""
    /** The lists: 0 friends, 1 chats */
    property int tab: 0
    /** What the link in the field leads to: {fp, name, avatar}, or null. */
    property var looked: null
    property string lookError: ""
    property bool looking: false
    /** What was copied last: "code" or "link" (its title says Copied for a moment). */
    property string copiedWhat: ""
    /** The messages of the open chat, read again whenever the friends change. */
    property var messages: []
    /** The message being answered: id, name, text; null if none. */
    property var replyTo: null
    onReplyToChanged: keepDraft()
    /** The chat whose text is in the composer; empty while it is changed for another's. */
    property string draftOf: ""

    /** What is being written and what it answers belong to their chat (chatdrafts.js): kept as it is typed, gone once sent. */
    function keepDraft() {
        if (draftOf)
            Drafts.keep(draftOf, composer.text, replyTo);
    }

    /** The open chat's own text into the composer; a message to answer that has gone meanwhile is not answered. */
    function takeDraft() {
        const draft = Drafts.of(chat);
        const at = draft.replyTo ? indexOfMessage(draft.replyTo.id) : -1;
        draftOf = "";
        composer.write(draft.text);
        replyTo = at >= 0 && !messages[at].deleted ? draft.replyTo : null;
        draftOf = chat;
    }
    /** Messages can be written in the open chat (a friend, or a group one is still in). */
    readonly property bool canWrite: !!chatFriend || (!!chatGroup && !chatGroup.left)
    /** Until when the open chat is muted (0: not). */
    readonly property double mutedUntil: fr && chat && messages ? fr.mutedUntil(chat) : 0
    /** Whom "@" offers in the open chat (a group's members; nobody with one friend). */
    readonly property var mentionable: fr && chatGroup && messages ? fr.mentionable(chat) : []

    function indexOfMessage(id) {
        for (let i = 0; i < messages.length; ++i) {
            if (messages[i].id === id)
                return i;
        }
        return -1;
    }

    /** Goes to a message and lights it up. */
    function goTo(id) {
        const at = indexOfMessage(id);
        if (at < 0)
            return;
        messageList.stickToEnd = false;
        messageList.positionViewAtIndex(at, ListView.Center);
        Qt.callLater(() => {
            const item = messageList.itemAtIndex(at);
            if (item)
                item.highlight();
        });
    }

    /** The message a reply answers, as its quote shows it. */
    function quoteOf(m) {
        const to = m.replyTo;
        if (!to)
            return null;
        return { name: to.name || "", text: to.text || "", deleted: !!to.deleted, color: "" };
    }

    function muteFor(minutes) {
        fr.mute(chat, minutes);
        readMessages();
    }
    readonly property var chatFriend: friendFor(chat)
    readonly property int incomingCount: {
        let n = 0;
        const list = fr ? fr.requests : [];
        for (let i = 0; i < list.length; ++i) {
            if (list[i].incoming)
                n++;
        }
        return n;
    }
    /** The clock for "open now" and "probably over", moved on every minute while the panel is open. */
    property double now: Date.now()
    /** The session this computer hosts, to invite a friend into. */
    readonly property var hosted: Chiaki.session && Chiaki.session.coplayHosting ? Chiaki.session : null

    /** Opens the panel at the lists, or at a friend's chat. */
    function show(fp) {
        chat = fp || "";
        if (chat)
            tab = 1;
        readMessages();
        open();
    }

    /**
     * Asks before something that cannot be undone: over the main window, or beside the game in
     * the friends' own window (StreamFriendsWindow.qml), which puts its own question here.
     */
    property var confirm: function(title, text, callback, options) {
        root.showConfirmDialog(title, text, callback, null, options);
    }
    /** Says something, with OK: over the main window, or beside the game in the friends' own window. */
    property var inform: function(title, text, options) {
        root.showInfoDialog(title, text, options);
    }
    /** The friends settings: the settings window's Friends & chats page, or over the game its own window. */
    property var openSettings: function() {
        panel.close();
        root.showSettingsDialog("friends");
    }

    /** A settings page by its key ("skins", "scenes"): over the main window, or beside the game. */
    property var openPlace: function(page) {
        panel.close();
        root.showSettingsDialog(page);
    }

    /** A friend link to look up, from the Join field: taken once friends are on. */
    property string pendingLink: ""

    /** Opens the panel with a friend link to add (the Join field takes them, as the page's does). */
    function showLink(link) {
        pendingLink = (link || "").trim();
        show("");
        takePendingLink();
    }

    function takePendingLink() {
        if (!pendingLink || !fr || !fr.enabled)
            return;
        sheet = "";
        chat = "";
        tab = 0;
        linkField.text = pendingLink;
        pendingLink = "";
        lookTimer.restart();
        linkField.forceActiveFocus(Qt.TabFocusReason);
    }

    /** The tray hears while a panel is open: it shows what comes itself, also beside the game. */
    property bool toldTray: false
    function tellTray(open) {
        if (open === toldTray || !Chiaki.tray)
            return;
        toldTray = open;
        Chiaki.tray.setPanelOpen(open);
    }
    onClosed: tellTray(false)
    Component.onDestruction: tellTray(false)

    function friendFor(fp) {
        const list = fr ? fr.friends : [];
        for (let i = 0; i < list.length; ++i) {
            if (list[i].fp === fp)
                return list[i];
        }
        return null;
    }

    function readMessages() {
        messages = fr && fr.enabled && chat ? fr.messages(chat) : [];
        readMarks = fr && fr.enabled && chat ? placeReaders(messages, fr.readers(chat)) : ({});
        chatGroup = fr && fr.enabled && chat && fr.isGroup(chat) ? fr.group(chat) : null;
        if (opened && chat && fr)
            fr.markRead(chat);
    }

    // ---- gifts (friendgift.h): given from a friend's row or chat, opened from their card
    /** The gift being opened here: {chat, id, name}; its card shows busy, then what redeeming said. */
    property var openingGift: null
    /** What opening each gift said, by its message id: {note, failed}. */
    property var giftNotes: ({})

    /** The gift shop for a friend; with ref, one of the linked Ko-fi purchases already picked. */
    function giveGift(f, ref) {
        if (!f || !f.fp)
            return;
        // The friend as the list has them: their picture, nameplate and what they own (docs/friends-protocol.md "Owned")
        let full = f;
        const list = fr ? fr.friends || [] : [];
        for (let i = 0; i < list.length; ++i) {
            if (list[i].fp === f.fp)
                full = list[i];
        }
        giftShop.show({ mode: "friend", ref: ref || "", friend: { fp: f.fp, name: full.name || f.name || "", owned: full.owned || null },
                        who: { name: full.name || f.name || "", picture: full.avatar || "", plate: full.plate || "" } });
    }

    function openGift(m) {
        // Another code being redeemed meanwhile (Settings): this one waits for a click after it
        if (!m || !m.gift || openingGift || !Chiaki.settings || !Chiaki.settings.redeemCode || Chiaki.settings.codeBusy || Chiaki.settings.moveBusy)
            return;
        // Opened before (on another device): redeemed here too, without a second receipt to the giver
        openingGift = { chat: panel.chat, id: m.id, name: m.gift.name || "", kind: (m.gift.what || "").split(":")[0], before: !!m.giftOpened, code: m.gift.code };
        Chiaki.settings.redeemCode(m.gift.code, "gift");
    }

    function useGift(m) {
        const kind = m && m.gift ? (m.gift.what || "").split(":")[0] : "";
        // A look and its whole set in Stream scenes; a nameplate, an emote pack and an entrance in Your style; skins in
        // Controller skins
        openPlace(kind === "look" || kind === "set" ? "scenes" : kind === "plate" || kind === "emotes" || kind === "entrance" ? "style" : "skins");
    }

    function giftNoteOf(id) {
        return giftNotes[id] || null;
    }

    // Keep it safe (docs/kofi-link.md "Gifts kept"): a gift opened here, kept with an e-mail address of this player's own
    /** The message id of the gift being kept right now, or "". */
    property string keepingGift: ""
    /** Goes up whenever what is kept may have changed, so that the cards ask again. */
    property int keptRev: 0

    /** Whether a gift (a message) opened by this player is kept with their e-mail: true, false, or null (nothing to say). */
    function keptOf(m, rev) {
        if (!m || !m.gift || m.mine || !m.giftOpened || !Chiaki.settings || !Chiaki.settings.giftIsKept)
            return null;
        return rev >= 0 && Chiaki.settings.giftIsKept(m.gift.code);
    }

    function keepGift(m) {
        if (!m || !m.gift || keepingGift.length > 0 || !Chiaki.settings || !Chiaki.settings.keepGift)
            return;
        if (Chiaki.settings.kofiLinked) {
            keepingGift = m.id;
            Chiaki.settings.keepGift(m.gift.code);
            return;
        }
        keepCard.gift = m;
        keepCard.open();
    }

    /** A sheet over the panel: "" none, "newgroup", "members" (of the open group), "plan" (for the open chat), "gift" (for a friend). */
    property string sheet: ""
    /** The open chat's group: id, name, admin, add, left, members, banned; null for a friend's chat. */
    property var chatGroup: null

    function memberName(fp) {
        if (!chatGroup)
            return "";
        for (let i = 0; i < chatGroup.members.length; ++i) {
            if (chatGroup.members[i].fp === fp)
                return chatGroup.members[i].name;
        }
        return "";
    }

    function askReport() {
        // The chat asked about, also when another one is opened meanwhile (a click in the tray)
        const asked = chat;
        const theirs = messages;
        const who = chatGroup ? chatGroup.name : (chatFriend ? chatFriend.name : qsTr("this chat"));
        panel.confirm(qsTr("Report %1?").arg(who),
            qsTr("The last ten messages others wrote here go, opened, to the people who run the friends server. Nobody else gets to read them, and the server could not read them before. You can block somebody as well."),
            () => {
                const ids = [];
                for (let i = theirs.length - 1; i >= 0 && ids.length < 10; --i) {
                    if (!theirs[i].mine && !theirs[i].system)
                        ids.push(theirs[i].id);
                }
                fr.report(asked, ids, "");
            }, { kind: "warning", icon: "shield", kicker: qsTr("Friends"), yes: qsTr("Report"), no: qsTr("Cancel") });
    }

    function askLeave() {
        const asked = chat;
        panel.confirm(qsTr("Leave %1?").arg(chatGroup.name),
            qsTr("You no longer get its messages. The chat so far stays on this computer."),
            () => fr.leaveGroup(asked), { kind: "danger", icon: "leave", kicker: qsTr("Group"), yes: qsTr("Leave"), no: qsTr("Cancel") });
    }

    function askRemoveMember(title, text, fp, ban, options) {
        const asked = chat;
        panel.confirm(title, text, () => fr.removeFromGroup(asked, fp, ban), options);
    }

    /** One line for what a friend does right now. */
    function stateText(f) {
        if (!f || f.state === "offline")
            return qsTr("Offline");
        // What their app says ("Hosting Friday racing (2 / 4 players)") says the most
        if (f.activity)
            return f.activity;
        if (f.room && f.room.title)
            return qsTr("Hosting %1").arg(f.room.title);
        if (f.state === "away")
            return qsTr("Away");
        if (f.state === "busy")
            return qsTr("Busy");
        if (f.state === "web")
            return qsTr("Online in a web browser");
        return qsTr("Online");
    }

    function stateColor(state) {
        if (state === "online" || state === "web")
            return C.Theme.good;
        if (state === "away")
            return C.Theme.wait;
        if (state === "busy")
            return C.Theme.bad;
        return C.Theme.textDim;
    }

    function timeText(ms) {
        const d = new Date(ms);
        const today = new Date();
        if (d.toDateString() === today.toDateString())
            return Qt.formatTime(d, "hh:mm");
        return Qt.formatDateTime(d, "d MMM hh:mm");
    }

    /** The pictures of whoever read up to a message and no further, by the message's place. */
    property var readMarks: ({})

    /**
     * Instagram's way: each reader's picture under the newest message they have seen (or written).
     * Under their own message it says nothing new, so it is left out there.
     */
    function placeReaders(list, readers) {
        const marks = {};
        for (let r = 0; r < readers.length; ++r) {
            const reader = readers[r];
            for (let i = list.length - 1; i >= 0; --i) {
                const m = list[i];
                if (m.system)
                    continue;
                if (m.from === reader.fp || m.at <= reader.at) {
                    if (m.from !== reader.fp) {
                        if (!marks[i])
                            marks[i] = [];
                        marks[i].push({ name: reader.name, avatar: reader.avatar });
                    }
                    break;
                }
            }
        }
        return marks;
    }

    function reactionsOf(message) {
        const out = [];
        const all = message.reactions || {};
        const me = fr ? fr.fingerprint : "";
        for (const emoji in all) {
            const who = all[emoji] || [];
            if (who.length > 0)
                out.push({ emoji: emoji, count: who.length, mine: who.indexOf(me) >= 0 });
        }
        return out;
    }

    function avatarOf(fp) {
        const f = friendFor(fp);
        return f ? (f.avatar || "") : "";
    }

    /** All emoji, to react to a message with. */
    property string reactingTo: ""
    function pickReaction(id) {
        reactingTo = id;
        reactionPicker.open();
    }

    function copyText(text, what) {
        clipboard.text = text;
        clipboard.selectAll();
        clipboard.copy();
        clipboard.text = "";
        copiedWhat = what;
        copied.restart();
    }

    function openLink(link) {
        if (/^https?:\/\//i.test(link))
            Qt.openUrlExternally(link);
    }

    function joinRoom(room) {
        if (!room || !room.invite)
            return;
        // Said here: beside the game, the main window's note would be behind it
        if (Chiaki.session) {
            inform(qsTr("You are in a session"), qsTr("Leave this session first, then join %1.").arg(room.title || qsTr("your friend's")),
                   { kicker: qsTr("Play Together"), icon: "people" });
            return;
        }
        close();
        root.joinFriendRoom(room);
    }

    /** The keys and a controller start at the first control of what shows. */
    function focusFirst() {
        const first = contentItem ? contentItem.nextItemInFocusChain(true) : null;
        if (first)
            first.forceActiveFocus(Qt.TabFocusReason);
    }

    function showSafetyCode(f) {
        panel.confirm(qsTr("Safety code with %1").arg(f.name),
            qsTr("%1\n\nCompare these numbers with the ones %2 sees, in person or in a session. If they are the same, your chats go straight to %2 and nobody is in between.\n\nMark %2 as checked?").arg(f.safety).arg(f.name),
            () => fr.setChecked(f.fp, true), { kind: "question", icon: "shield", kicker: qsTr("Friends"), yes: qsTr("Mark as checked"), no: qsTr("Not now") });
    }

    /**
     * The choice in both questions below: who goes may have the private invite, which stays from session to session.
     * On for a friend; whoever only asked to be one has none from here.
     */
    function inviteChoice(fp, name) {
        // Who in the room is this friend: asked now, for the answer
        if (hosted)
            hosted.coplayLookForFriends();
        return {
            text: qsTr("Also make a new private invite"),
            note: hosted && !hosted.coplayPublic
                  ? qsTr("%1 may have the one you use now. If your session recognises them by their app or their name, they are removed and who else is in gets the new one; if not, you are told.").arg(name)
                  : qsTr("%1 may have the one you use now. Send the new one to friends who join with an invite.").arg(name),
            on: !!friendFor(fp)
        };
    }

    function askUnfriend(f) {
        panel.confirm(qsTr("Remove %1 as a friend?").arg(f.name),
            qsTr("%1 no longer sees your status, and you no longer see theirs. Your chat stays on this computer. You can become friends again with a new request.").arg(f.name),
            (newInvite) => {
                if (chat === f.fp)
                    chat = "";
                // First out of the friends, whose status carries the invite
                fr.unfriend(f.fp);
                if (newInvite)
                    Chiaki.coplayNewInvite(f.fp, f.name);
            }, { kind: "danger", icon: "remove-person", kicker: qsTr("Friends"), yes: qsTr("Remove"), no: qsTr("Cancel"),
                 choice: inviteChoice(f.fp, f.name) });
    }

    function askBlock(fp, name) {
        panel.confirm(qsTr("Block %1?").arg(name || qsTr("this player")),
            qsTr("%1 can no longer send you messages or friend requests, and no longer sees your status. They are not told.").arg(name || qsTr("This player")),
            (newInvite) => {
                if (chat === fp)
                    chat = "";
                fr.block(fp);
                if (newInvite)
                    Chiaki.coplayNewInvite(fp, name || "");
            }, { kind: "danger", icon: "block", kicker: qsTr("Friends"), yes: qsTr("Block"), no: qsTr("Cancel"),
                 choice: inviteChoice(fp, name || qsTr("This player")) });
    }

    function sendMessage(text) {
        // Only what was written in this chat goes into it
        if (!text || !chat || draftOf !== chat)
            return;
        fr.send(chat, text, replyTo ? replyTo.id : "");
        composer.clear();
        replyTo = null;
        messageList.stickToEnd = true;
        Qt.callLater(messageList.positionViewAtEnd);
    }

    function inviteToRoom() {
        if (!hosted || !chat)
            return;
        // The session's own card: title, game and its picture, console, places, how one gets in
        fr.sendJoin(chat, hosted.coplayInviteCard);
        Qt.callLater(messageList.positionViewAtEnd);
    }

    /** Whether an invite in the chat leads to a session that is open now: "open", "old" or "" (not known). */
    function liveFor(message, nowMs) {
        const card = message.join;
        if (!card)
            return "";
        // The session shows "controltogether://…", a card carries "psrpt://…" (older apps read only that)
        const same = (a, b) => (a || "").replace(/^controltogether:\/\//, "psrpt://") === (b || "").replace(/^controltogether:\/\//, "psrpt://");
        const open = message.mine ? (!!hosted && same(hosted.coplayInvite, card.invite))
                                  : (!!chatFriend && !!chatFriend.room && same(chatFriend.room.invite, card.invite));
        if (open)
            return "open";
        // Sessions rarely last longer; their status may just not show it (hidden, offline for us)
        return nowMs - message.at > 6 * 3600 * 1000 ? "old" : "";
    }

    parent: Overlay.overlay
    modal: true
    dim: true
    focus: true
    padding: 0
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    x: parent ? parent.width - width : 0
    y: 0
    width: parent ? Math.min(460, parent.width) : 460
    height: parent ? parent.height : 640

    // The same chat may have been written in beside the game meanwhile, or over the start page
    onAboutToShow: takeDraft()
    onOpened: {
        tellTray(true);
        if (fr && fr.enabled)
            fr.refresh();
        readMessages();
        if (chat)
            Qt.callLater(() => { messageList.positionViewAtEnd(); composer.focusInput(); });
    }
    onChatChanged: {
        sheet = "";
        writePicker.close();
        reactionPicker.close();
        messageList.stickToEnd = true;
        readMessages();
        takeDraft();
        if (chat)
            Qt.callLater(messageList.positionViewAtEnd);
    }

    enter: Transition {
        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 140; easing.type: Easing.OutCubic }
    }
    exit: Transition {
        NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 110 }
    }

    Overlay.modal: Rectangle {
        color: Qt.rgba(4 / 255, 3 / 255, 12 / 255, 0.55)
    }

    background: Rectangle {
        color: C.Theme.ground

        Rectangle {
            anchors {
                left: parent.left
                top: parent.top
                bottom: parent.bottom
            }
            width: 1
            color: C.Theme.lineStrong
        }
    }

    Connections {
        target: panel.fr
        function onChanged() {
            // Switched off: the chats are gone, and what was begun in them
            if (!panel.fr.enabled) {
                Drafts.clear();
                panel.takeDraft();
            }
            panel.readMessages();
            // Switched on meanwhile: the friend link from the Join field goes into its field now
            if (panel.pendingLink && panel.opened)
                panel.takePendingLink();
        }
        function onLinkLooked(ok, fp, name, avatar, error, link) {
            panel.looking = false;
            panel.looked = ok ? { fp: fp, name: name || qsTr("Somebody without a name"), avatar: avatar, link: link } : null;
            panel.lookError = ok ? "" : error;
        }
    }

    // Keeping a gift said (QmlSettings::keepGift, or a link for a gift)
    Connections {
        target: Chiaki.settings || null
        ignoreUnknownSignals: true
        function onGiftKept(code, kept, reason) {
            const fromCard = panel.keepingGift.length > 0;
            panel.keepingGift = "";
            panel.keptRev++;
            if (keepCard.opened && keepCard.gift && keepCard.gift.gift && keepCard.gift.gift.code === code) {
                if (kept)
                    keepCard.close();
                else
                    keepCard.problem = qsTr("Linked, but this gift could not be kept with it: open it on this computer first (⋯ › Open on this device too), then choose Keep it safe again.");
            } else if (fromCard && !kept && reason === "not_here") {
                panel.inform(qsTr("Open it here first"),
                    qsTr("This gift can be kept with your e-mail once it is opened on this computer: choose ⋯ › Open on this device too, then Keep it safe."),
                    { kind: "info", icon: "shield", kicker: qsTr("Your gift") });
            } else if (fromCard && !kept && reason === "not_linked") {
                // Unlinked elsewhere meanwhile: with an address and its number then
                panel.keptRev++;
            }
        }
        function onKofiChanged() {
            panel.keptRev++;
        }
    }

    C.ModalDialog {
        id: keepCard
        objectName: "keepCard"
        /** The gift's message being kept. */
        property var gift: null
        property string problem: ""
        readonly property bool waiting: !!Chiaki.settings && Chiaki.settings.kofiWaiting
        title: qsTr("Keep it safe")
        kind: "neutral"
        iconName: "shield"
        kicker: qsTr("Your gift")
        text: qsTr("Your gift from %1 lives on this computer. Keep it with an e-mail address of yours, and it is yours again on a new phone or computer: link the address there, and it is back. No account, no password, and no Ko-fi purchase needed.")
              .arg(gift && gift.name ? gift.name : (panel.chatFriend ? panel.chatFriend.name : qsTr("your friend")))
        primaryText: waiting ? qsTr("Keep it") : qsTr("Send a number")
        primaryCloses: false
        primaryEnabled: !!Chiaki.settings && !Chiaki.settings.kofiBusy
        secondaryText: qsTr("Not now")
        onPrimaryChosen: keepCard.go()
        onOpened: {
            problem = "";
            keepAddress.text = Chiaki.settings ? Chiaki.settings.kofiEmail || "" : "";
            keepNumber.text = "";
            Qt.callLater(() => (waiting ? keepNumber : keepAddress).forceActiveFocus(Qt.TabFocusReason));
        }
        onClosed: {
            // Not kept: the address may be typed again next time
            if (Chiaki.settings && Chiaki.settings.kofiWaiting && !Chiaki.settings.kofiLinked)
                Chiaki.settings.linkKofi("");
            gift = null;
        }

        function go() {
            if (!Chiaki.settings || !gift || !gift.gift)
                return;
            problem = "";
            if (waiting)
                Chiaki.settings.confirmKofi(keepNumber.text);
            else
                Chiaki.settings.linkKofi(keepAddress.text, gift.gift.code);
            if (!waiting)
                Qt.callLater(() => keepNumber.forceActiveFocus(Qt.TabFocusReason));
        }

        C.Field {
            id: keepAddress
            width: parent ? parent.width : 380
            visible: !keepCard.waiting
            iconName: "link"
            hint: qsTr("Your e-mail address")
            Accessible.name: qsTr("Your e-mail address")
            inputMethodHints: Qt.ImhEmailCharactersOnly | Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
            Keys.onReturnPressed: keepCard.go()
            Keys.onEnterPressed: keepCard.go()
            Keys.onEscapePressed: keepCard.close()
        }

        C.Field {
            id: keepNumber
            width: parent ? parent.width : 380
            visible: keepCard.waiting
            iconName: "lock"
            hint: qsTr("The number from the e-mail (6 digits)")
            Accessible.name: qsTr("The number from the e-mail")
            inputMethodHints: Qt.ImhDigitsOnly
            Keys.onReturnPressed: keepCard.go()
            Keys.onEnterPressed: keepCard.go()
            Keys.onEscapePressed: keepCard.close()
        }

        C.ModalText {
            visible: text.length > 0
            color: keepCard.problem.length > 0 || (Chiaki.settings && Chiaki.settings.kofiFailed) ? C.Theme.bad : C.Theme.good
            text: keepCard.problem.length > 0 ? keepCard.problem
                : !Chiaki.settings ? ""
                : Chiaki.settings.kofiWaiting && !Chiaki.settings.kofiFailed
                    ? Chiaki.settings.kofiNote + " " + qsTr("Nothing came? Look in the spam folder, or open the gift on this computer first.")
                : Chiaki.settings.kofiNote
        }
    }

    // What opening a gift said (QmlSettings::redeemCode with "gift"): opened, the giver hears of it
    Connections {
        target: Chiaki.settings || null
        ignoreUnknownSignals: true
        function onCodeChanged() {
            const s = Chiaki.settings;
            if (!panel.openingGift || s.codeWhere !== "gift" || s.codeBusy)
                return;
            const g = panel.openingGift;
            panel.openingGift = null;
            const notes = Object.assign({}, panel.giftNotes);
            notes[g.id] = { note: s.codeNote || "", failed: !!s.codeFailed };
            panel.giftNotes = notes;
            if (!s.codeFailed) {
                if (!g.before)
                    panel.fr.sendGiftOpened(g.chat, g.id);
                // On an app linked to an e-mail address the server keeps a gift with it as it opens; one from an
                // older app (never marked as a gift) is kept here
                if (s.kofiLinked && g.code && s.keepGift)
                    s.keepGift(g.code);
                // The skins and looks it brought show in the lists at once
                if (Chiaki.skins && Chiaki.skins.refresh)
                    Chiaki.skins.refresh();
                if (Chiaki.scenes && Chiaki.scenes.refreshStore)
                    Chiaki.scenes.refreshStore();
            }
        }
    }

    TextEdit {
        id: clipboard
        visible: false
    }

    Timer {
        id: copied
        interval: 1800
    }

    Timer {
        interval: 60000
        repeat: true
        running: panel.opened
        onTriggered: panel.now = Date.now()
    }

    // Looks a pasted link up a moment after typing stops
    Timer {
        id: lookTimer
        interval: 350
        onTriggered: {
            const text = linkField.text.trim();
            if (text.length === 0) {
                panel.looked = null;
                panel.lookError = "";
                return;
            }
            panel.looking = true;
            panel.fr.lookUp(text);
        }
    }

    // ---- a friend's controller big (docs/friends.md "Their controller"): under their row, with its
    // name, and where one gets it (a skin) or picks one (a colour): Settings › Controller skins

    Popup {
        id: padCard
        property var friend: null
        property var pad: null
        property string name: ""
        readonly property bool skin: !!pad && pad.kind === "skin"

        function openFor(f, badge, row) {
            friend = f;
            pad = f.pad || null;
            name = badge.name;
            parent = panel.contentItem;
            width = row.width - 8;
            const at = row.mapToItem(panel.contentItem, 4, row.height + 2);
            x = at.x;
            y = Math.max(8, Math.min(at.y, panel.contentItem.height - implicitHeight - 8));
            open();
        }

        padding: 0
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        enter: Transition {
            NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 160 }
            NumberAnimation { property: "scale"; from: 0.97; to: 1; duration: 220; easing.type: Easing.OutBack }
        }
        background: Rectangle {
            radius: 18
            border.width: 1
            border.color: padCard.skin ? Qt.rgba(1, 184 / 255, 77 / 255, 0.3) : C.Theme.lineStrong
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0.0; color: padCard.skin ? "#3a2c2a" : "#2a2150" }
                GradientStop { position: 0.55; color: C.Theme.popup }
            }
        }

        contentItem: RowLayout {
            spacing: 12

            Item {
                Layout.preferredWidth: 140
                Layout.preferredHeight: 112
                Layout.leftMargin: 4

                C.PadBadge {
                    anchors.centerIn: parent
                    width: 128
                    pad: padCard.pad
                    rotation: -6
                    layer.enabled: true
                    layer.effect: MultiEffect {
                        shadowEnabled: true
                        shadowColor: Qt.rgba(0, 0, 0, 0.55)
                        shadowVerticalOffset: 10
                        shadowBlur: 0.7
                    }
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.topMargin: 12
                Layout.bottomMargin: 14
                Layout.rightMargin: 14
                spacing: 2

                Label {
                    textFormat: Text.PlainText
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                    font.pixelSize: 12
                    color: C.Theme.textSoft
                    text: qsTr("%1's controller").arg(padCard.friend ? padCard.friend.name || qsTr("A friend") : "")
                }

                Label {
                    textFormat: Text.PlainText
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                    font.pixelSize: 17
                    font.bold: true
                    color: C.Theme.text
                    text: padCard.name !== "" ? padCard.name : padCard.skin ? qsTr("A controller skin") : qsTr("A free colour")
                }

                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    font.pixelSize: 12
                    lineHeight: 1.15
                    color: C.Theme.textSoft
                    text: padCard.skin ? qsTr("A controller skin. Friends and the people you play with see it too.")
                                       : qsTr("A free colour, for everybody.")
                }

                C.PillButton {
                    Layout.topMargin: 6
                    kind: padCard.skin ? "primary" : "ghost"
                    small: true
                    text: padCard.skin ? qsTr("Get %1").arg(padCard.name !== "" ? padCard.name : qsTr("this skin")) : qsTr("Choose a colour")
                    onClicked: {
                        padCard.close();
                        panel.openPlace("skins");
                    }
                }
            }
        }
    }

    // ------------------------------------------------------------ pieces

    /** A round picture with the status as a dot on its edge. */
    component FriendAvatar: Item {
        id: fa
        property string source
        property string name
        /** online, away, busy, web, offline; empty: no dot */
        property string presence: ""
        property int size: 40
        /** Their nameplate's id (controls/nameplates.mjs), "" for none; it moves while `moving`. */
        property string plate: ""
        property bool moving: false
        implicitWidth: size
        implicitHeight: size

        C.Avatar {
            anchors.fill: parent
            source: fa.source
            name: fa.name || "?"
        }

        C.Nameplate {
            anchors.centerIn: parent
            radius: fa.size / 2
            plateId: fa.plate
            running: fa.moving
        }

        Rectangle {
            visible: fa.presence.length > 0
            width: Math.round(fa.size * 0.32)
            height: width
            radius: width / 2
            x: fa.size - width + 1
            y: fa.size - height + 1
            color: panel.stateColor(fa.presence)
            border.width: 2
            border.color: C.Theme.ground
        }
    }

    /** A group's picture: the brand's colours with people on them. */
    component GroupTile: Rectangle {
        property int size: 40
        property bool dim: false
        implicitWidth: size
        implicitHeight: size
        radius: size * 0.3
        opacity: dim ? 0.5 : 1
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#00b8d4" }
            GradientStop { position: 1.0; color: C.Theme.brandFrom }
        }

        C.Icon {
            anchors.centerIn: parent
            iconName: "people"
            size: Math.round(parent.size * 0.5)
            color: "#ffffff"
        }
    }

    component Heading: Label {
        textFormat: Text.PlainText
        Layout.fillWidth: true
        Layout.topMargin: 6
        font.pixelSize: 12
        font.weight: Font.Bold
        font.letterSpacing: 0.6
        color: C.Theme.headingSoft
    }

    // ------------------------------------------------------------ the three faces

    contentItem: Item {
        Material.theme: Material.Dark
        Material.accent: C.Theme.brandFrom

        // A controller's Circle is an Escape the app makes, which no shortcut sees: it closes too
        Keys.onEscapePressed: panel.close()

        // ---------------------------------------------------- switched off
        Flickable {
            id: offView
            anchors.fill: parent
            visible: !panel.fr || !panel.fr.enabled
            contentHeight: offColumn.implicitHeight + 48
            clip: true
            boundsBehavior: Flickable.StopAtBounds

            ColumnLayout {
                id: offColumn
                x: 24
                y: 20
                width: offView.width - 48
                spacing: 14

                RowLayout {
                    Layout.fillWidth: true

                    Label {
                        textFormat: Text.PlainText
                        Layout.fillWidth: true
                        text: qsTr("Friends")
                        font.pixelSize: 22
                        font.bold: true
                        color: C.Theme.text
                    }

                    C.IconButton {
                        iconName: "close"
                        tip: qsTr("Close")
                        onClicked: panel.close()
                    }
                }

                C.Icon {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.topMargin: 16
                    iconName: "people"
                    size: 56
                    color: C.Theme.brandFrom
                }

                Label {
                    textFormat: Text.PlainText
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    font.pixelSize: 18
                    font.bold: true
                    color: C.Theme.text
                    text: qsTr("See who plays, chat, agree on a time")
                }

                Label {
                    textFormat: Text.PlainText
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    font.pixelSize: 14
                    lineHeight: 1.2
                    color: C.Theme.textSoft
                    text: qsTr("Your friends see whether you are online and what you play, and join your sessions with one click. Chats work outside of sessions too.")
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.topMargin: 4
                    radius: C.Theme.radiusField
                    color: C.Theme.card
                    border.width: 1
                    border.color: C.Theme.line
                    implicitHeight: privacyColumn.implicitHeight + 24

                    ColumnLayout {
                        id: privacyColumn
                        anchors {
                            left: parent.left
                            right: parent.right
                            top: parent.top
                            margins: 12
                        }
                        spacing: 6

                        RowLayout {
                            spacing: 8

                            C.Icon {
                                iconName: "lock"
                                size: 16
                                color: C.Theme.good
                            }

                            Label {
                                textFormat: Text.PlainText
                                text: qsTr("Private by design")
                                font.pixelSize: 14
                                font.bold: true
                                color: C.Theme.text
                            }
                        }

                        Label {
                            textFormat: Text.PlainText
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            font.pixelSize: 13
                            color: C.Theme.textSoft
                            text: qsTr("No account, no e-mail address. Chats and statuses are end-to-end encrypted: the friends server only passes on sealed notes it cannot read. Your keys and chats stay on your devices.")
                        }
                    }
                }

                Label {
                    textFormat: Text.PlainText
                    Layout.fillWidth: true
                    visible: text.length > 0
                    wrapMode: Text.WordWrap
                    font.pixelSize: 13
                    color: C.Theme.bad
                    text: panel.fr ? panel.fr.problem : ""
                }

                C.PillButton {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.topMargin: 6
                    kind: "brand"
                    iconName: "people"
                    text: qsTr("Switch on friends")
                    onClicked: panel.fr.enable()
                }

                C.TextLink {
                    Layout.alignment: Qt.AlignHCenter
                    text: qsTr("From a backup or my other device…")
                    onClicked: panel.openSettings()
                }

                Label {
                    textFormat: Text.PlainText
                    Layout.fillWidth: true
                    Layout.topMargin: 8
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    font.pixelSize: 12
                    color: C.Theme.textDim
                    text: qsTr("Friends see the name and picture of your profile.")
                }
            }
        }

        // ---------------------------------------------------- the lists
        ColumnLayout {
            id: listsView
            anchors.fill: parent
            visible: !!panel.fr && panel.fr.enabled && panel.chat === ""
            spacing: 0

            // Title, own status
            ColumnLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 20
                Layout.rightMargin: 12
                Layout.topMargin: 14
                spacing: 10

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    Label {
                        textFormat: Text.PlainText
                        Layout.fillWidth: true
                        text: qsTr("Friends")
                        font.pixelSize: 22
                        font.bold: true
                        color: C.Theme.text
                    }

                    C.IconButton {
                        iconName: "sliders"
                        tip: qsTr("Friends settings")
                        onClicked: panel.openSettings()
                    }

                    C.IconButton {
                        iconName: "close"
                        tip: qsTr("Close")
                        onClicked: panel.close()
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    Layout.rightMargin: 8
                    spacing: 10

                    FriendAvatar {
                        size: 36
                        source: Chiaki.settings.coplayAvatarUrl
                        name: Chiaki.settings.coplayName
                        presence: panel.fr.myState === "invisible" ? "offline" : panel.fr.myState
                        plate: Chiaki.skins ? Chiaki.skins.plate : ""
                    }

                    C.NameText {
                        Layout.fillWidth: true
                        maxWidth: width
                        pixelSize: 15
                        plainColor: C.Theme.text
                        text: Chiaki.settings.coplayName || qsTr("No name yet")
                        plateId: Chiaki.settings.coplayName && Chiaki.skins ? Chiaki.skins.plate : ""
                    }

                    // Your controller as your friends see it beside your name (a skin or your colour, on its shape)
                    C.PadBadge {
                        id: ownPadBadge
                        readonly property var own: Chiaki.skins ? Chiaki.skins.ownPad : null
                        visible: !!own && !!own.kind
                        Layout.preferredWidth: 46
                        Layout.preferredHeight: Math.round(46 * 672 / 868)
                        pad: own && own.kind ? own : null
                        rotation: ownPadHover.hovered ? -2 : -9
                        scale: ownPadHover.hovered ? 1.14 : 1
                        Behavior on rotation { NumberAnimation { duration: 200; easing.type: Easing.OutBack } }
                        Behavior on scale { NumberAnimation { duration: 200; easing.type: Easing.OutBack } }
                        ToolTip.visible: ownPadHover.hovered
                        ToolTip.delay: 500
                        ToolTip.text: ownPadBadge.name ? qsTr("Your controller, as your friends see it: %1").arg(ownPadBadge.name)
                                                       : qsTr("Your controller, as your friends see it")
                        Accessible.role: Accessible.Graphic
                        Accessible.name: ToolTip.text

                        HoverHandler {
                            id: ownPadHover
                        }
                    }

                    C.Dropdown {
                        id: stateBox
                        Accessible.name: qsTr("Your status")
                        model: [qsTr("Online"), qsTr("Away"), qsTr("Busy"), qsTr("Invisible")]
                        readonly property var states: ["online", "away", "busy", "invisible"]
                        currentIndex: Math.max(0, states.indexOf(panel.fr.myState))
                        onActivated: (index) => panel.fr.myState = states[index]
                    }
                }

                C.Field {
                    id: freeField
                    Layout.fillWidth: true
                    Layout.rightMargin: 8
                    iconName: "clock"
                    hint: qsTr("When you're free, e.g. “tonight from 8”")
                    maximumLength: 80
                    text: panel.fr.myFree
                    onEditingFinished: panel.fr.myFree = text.trim()
                }

                // The server cannot be reached: what is shown is from the last time
                Label {
                    textFormat: Text.PlainText
                    Layout.fillWidth: true
                    Layout.rightMargin: 8
                    visible: !panel.fr.online
                    wrapMode: Text.WordWrap
                    font.pixelSize: 12
                    color: C.Theme.wait
                    text: qsTr("The friends server cannot be reached right now. Messages are sent once it answers again.")
                }

                C.Segmented {
                    Layout.fillWidth: true
                    Layout.rightMargin: 8
                    Layout.topMargin: 2
                    model: [panel.incomingCount > 0 ? qsTr("Friends (%1 new)").arg(panel.incomingCount) : qsTr("Friends"),
                        panel.fr.unread > 0 ? qsTr("Chats (%1)").arg(panel.fr.unread) : qsTr("Chats")]
                    currentIndex: panel.tab
                    onActivated: (index) => panel.tab = index
                }
            }

            Flickable {
                id: listFlick
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.topMargin: 8
                contentHeight: listColumn.implicitHeight + 24
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {}

                ColumnLayout {
                    id: listColumn
                    x: 12
                    width: listFlick.width - 24
                    spacing: 4

                    // ---------------- friends: add, requests, the list
                    ColumnLayout {
                        Layout.fillWidth: true
                        visible: panel.tab === 0
                        spacing: 4

                        // Add a friend with their code or link; one's own code and link to give out
                        Rectangle {
                            Layout.fillWidth: true
                            radius: C.Theme.radiusCard - 6
                            color: C.Theme.card
                            border.width: 1
                            border.color: C.Theme.line
                            implicitHeight: addColumn.implicitHeight + 24

                            ColumnLayout {
                                id: addColumn
                                anchors {
                                    left: parent.left
                                    right: parent.right
                                    top: parent.top
                                    margins: 12
                                }
                                spacing: 8

                                Label {
                                    textFormat: Text.PlainText
                                    text: qsTr("Add a friend")
                                    font.pixelSize: 14
                                    font.bold: true
                                    color: C.Theme.text
                                }

                                C.Field {
                                    id: linkField
                                    Layout.fillWidth: true
                                    iconName: "link"
                                    hint: qsTr("Their friend code or link")
                                    onTextChanged: lookTimer.restart()
                                }

                                Label {
                                    textFormat: Text.PlainText
                                    Layout.fillWidth: true
                                    visible: panel.lookError.length > 0 && linkField.text.trim().length > 0
                                    wrapMode: Text.WordWrap
                                    font.pixelSize: 12
                                    color: C.Theme.bad
                                    text: panel.lookError
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    visible: !!panel.looked && linkField.text.trim().length > 0
                                    spacing: 10

                                    C.Avatar {
                                        Layout.preferredWidth: 36
                                        Layout.preferredHeight: 36
                                        source: panel.looked ? panel.looked.avatar : ""
                                        name: panel.looked ? panel.looked.name : "?"
                                    }

                                    Label {
                                        textFormat: Text.PlainText
                                        Layout.fillWidth: true
                                        elide: Text.ElideRight
                                        font.pixelSize: 15
                                        font.bold: true
                                        color: C.Theme.text
                                        text: panel.looked ? panel.looked.name : ""
                                    }
                                }

                                C.Field {
                                    id: noteField
                                    Layout.fillWidth: true
                                    visible: !!panel.looked && linkField.text.trim().length > 0 && !panel.friendFor(panel.looked.fp)
                                    maximumLength: 200
                                    hint: qsTr("A line for them (optional): who you are")
                                }

                                Label {
                                    textFormat: Text.PlainText
                                    Layout.fillWidth: true
                                    visible: !!panel.looked && linkField.text.trim().length > 0 && !!panel.friendFor(panel.looked.fp)
                                    wrapMode: Text.WordWrap
                                    font.pixelSize: 13
                                    color: C.Theme.good
                                    text: qsTr("%1 is your friend already.").arg(panel.looked ? panel.looked.name : "")
                                }

                                C.PillButton {
                                    visible: !!panel.looked && linkField.text.trim().length > 0 && !panel.friendFor(panel.looked.fp)
                                    kind: "primary"
                                    small: true
                                    iconName: "plus"
                                    text: qsTr("Send friend request")
                                    onClicked: {
                                        panel.fr.sendRequest(panel.looked.link || linkField.text.trim(), noteField.text.trim());
                                        linkField.clear();
                                        noteField.clear();
                                        panel.looked = null;
                                    }
                                }

                                Rectangle {
                                    Layout.fillWidth: true
                                    Layout.topMargin: 2
                                    implicitHeight: 1
                                    color: C.Theme.line
                                }

                                // One's own code: twelve digits, easy to say or type (once the server has it)
                                RowLayout {
                                    Layout.fillWidth: true
                                    visible: panel.fr.friendCode.length > 0
                                    spacing: 8

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 1

                                        Label {
                                            readonly property bool justCopied: copied.running && panel.copiedWhat === "code"
                                            textFormat: Text.PlainText
                                            text: justCopied ? qsTr("Copied") : qsTr("Your friend code")
                                            font.pixelSize: 13
                                            font.bold: true
                                            color: justCopied ? C.Theme.good : C.Theme.text
                                        }

                                        Label {
                                            textFormat: Text.PlainText
                                            text: panel.fr.friendCode
                                            font.pixelSize: 22
                                            font.weight: Font.ExtraBold
                                            font.letterSpacing: 1.5
                                            color: C.Theme.focus
                                            Accessible.name: qsTr("Your friend code: %1").arg(panel.fr.friendCode)
                                        }

                                        Label {
                                            textFormat: Text.PlainText
                                            Layout.fillWidth: true
                                            wrapMode: Text.WordWrap
                                            font.pixelSize: 12
                                            color: C.Theme.textDim
                                            text: qsTr("Easy to tell somebody: they type it in under Add a friend. Whoever has it can send you a request.")
                                        }
                                    }

                                    C.PillButton {
                                        small: true
                                        iconName: "copy"
                                        text: qsTr("Copy")
                                        Accessible.name: qsTr("Copy your friend code")
                                        onClicked: panel.copyText(panel.fr.friendCode, "code")
                                    }
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 8

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 1

                                        Label {
                                            readonly property bool justCopied: copied.running && panel.copiedWhat === "link"
                                            textFormat: Text.PlainText
                                            text: justCopied ? qsTr("Copied") : qsTr("Your friend link")
                                            font.pixelSize: 13
                                            font.bold: true
                                            color: justCopied ? C.Theme.good : C.Theme.text
                                        }

                                        Label {
                                            textFormat: Text.PlainText
                                            Layout.fillWidth: true
                                            wrapMode: Text.WordWrap
                                            font.pixelSize: 12
                                            color: C.Theme.textDim
                                            text: qsTr("Give it to the people you want as friends. Whoever has it can send you a request.")
                                        }
                                    }

                                    C.PillButton {
                                        id: copyButton
                                        small: true
                                        iconName: "copy"
                                        text: qsTr("Copy")
                                        onClicked: copyMenu.popup(copyButton, 0, copyButton.height + 4)

                                        C.Menu {
                                            id: copyMenu

                                            C.MenuEntry {
                                                iconName: "gamepad"
                                                text: qsTr("For the app")
                                                onTriggered: panel.copyText(panel.fr.link, "link")
                                            }
                                            C.MenuEntry {
                                                iconName: "browser"
                                                text: qsTr("For a web browser")
                                                onTriggered: panel.copyText(panel.fr.webLink, "link")
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        // Bring your friends: the Kindred set for three new friends (BringFriendsCard.qml)
                        BringFriendsCard {
                            Layout.fillWidth: true
                            Layout.topMargin: 10
                            fr: panel.fr
                            onCopyLink: (text) => panel.copyText(text, "link")
                        }

                        // Requests: theirs to answer, ours waiting
                        Heading {
                            visible: panel.fr.requests.length > 0
                            text: qsTr("REQUESTS")
                        }

                        Repeater {
                            model: panel.fr.requests

                            delegate: Rectangle {
                                id: req
                                required property var modelData
                                Layout.fillWidth: true
                                radius: 14
                                color: modelData.incoming ? Qt.rgba(140 / 255, 82 / 255, 1, 0.10) : "transparent"
                                border.width: modelData.incoming ? 1 : 0
                                border.color: Qt.rgba(140 / 255, 82 / 255, 1, 0.35)
                                implicitHeight: reqRow.implicitHeight + 20

                                RowLayout {
                                    id: reqRow
                                    anchors {
                                        left: parent.left
                                        right: parent.right
                                        verticalCenter: parent.verticalCenter
                                        leftMargin: 10
                                        rightMargin: 8
                                    }
                                    spacing: 10

                                    C.Avatar {
                                        Layout.alignment: Qt.AlignTop
                                        Layout.preferredWidth: 38
                                        Layout.preferredHeight: 38
                                        source: req.modelData.avatar || ""
                                        name: req.modelData.name || "?"
                                    }

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 2

                                        Label {
                                            textFormat: Text.PlainText
                                            Layout.fillWidth: true
                                            elide: Text.ElideRight
                                            font.pixelSize: 14
                                            font.bold: true
                                            color: C.Theme.text
                                            text: req.modelData.name || qsTr("Somebody")
                                        }

                                        Label {
                                            textFormat: Text.PlainText
                                            Layout.fillWidth: true
                                            wrapMode: Text.WordWrap
                                            font.pixelSize: 12
                                            color: req.modelData.unsent ? C.Theme.bad : C.Theme.textSoft
                                            text: req.modelData.incoming
                                                  ? (req.modelData.text ? "“" + req.modelData.text + "”" : qsTr("wants to be your friend"))
                                                  : req.modelData.unsent ? qsTr("Not sent: the friends server did not take it")
                                                                         : qsTr("Waiting for an answer")
                                        }

                                        RowLayout {
                                            visible: req.modelData.incoming
                                            Layout.topMargin: 4
                                            spacing: 6

                                            C.PillButton {
                                                kind: "success"
                                                small: true
                                                text: qsTr("Accept")
                                                onClicked: panel.fr.accept(req.modelData.fp)
                                            }

                                            C.PillButton {
                                                small: true
                                                text: qsTr("Decline")
                                                onClicked: panel.fr.decline(req.modelData.fp)
                                            }

                                            C.IconButton {
                                                iconName: "block"
                                                small: true
                                                tip: qsTr("Block")
                                                onClicked: panel.askBlock(req.modelData.fp, req.modelData.name)
                                            }
                                        }
                                    }

                                    C.TextLink {
                                        visible: !req.modelData.incoming && req.modelData.unsent
                                        text: qsTr("Send again")
                                        onClicked: panel.fr.resendRequest(req.modelData.fp)
                                    }

                                    C.IconButton {
                                        visible: !req.modelData.incoming
                                        iconName: "close"
                                        small: true
                                        tip: qsTr("Take back the request")
                                        onClicked: panel.fr.decline(req.modelData.fp)
                                    }
                                }
                            }
                        }

                        Heading {
                            visible: panel.fr.friends.length > 0
                            text: qsTr("FRIENDS")
                        }

                        Label {
                            textFormat: Text.PlainText
                            Layout.fillWidth: true
                            Layout.topMargin: 18
                            visible: panel.fr.friends.length === 0 && panel.fr.requests.length === 0
                            horizontalAlignment: Text.AlignHCenter
                            wrapMode: Text.WordWrap
                            font.pixelSize: 13
                            color: C.Theme.textDim
                            text: qsTr("No friends yet. Give somebody your friend code or link, or enter theirs above.")
                        }

                        Repeater {
                            model: panel.fr.friends

                            delegate: Rectangle {
                                id: row
                                required property var modelData
                                readonly property bool canJoin: !!modelData.room && !!modelData.room.invite
                                Layout.fillWidth: true
                                radius: 14
                                color: rowHover.hovered ? Qt.rgba(1, 1, 1, 0.05) : "transparent"
                                implicitHeight: friendRow.implicitHeight + 16

                                HoverHandler {
                                    id: rowHover
                                }

                                TapHandler {
                                    onTapped: panel.chat = row.modelData.fp
                                }

                                RowLayout {
                                    id: friendRow
                                    anchors {
                                        left: parent.left
                                        right: parent.right
                                        verticalCenter: parent.verticalCenter
                                        leftMargin: 10
                                        rightMargin: 4
                                    }
                                    spacing: 10

                                    FriendAvatar {
                                        size: 40
                                        source: row.modelData.avatar || ""
                                        name: row.modelData.name
                                        presence: row.modelData.state
                                        plate: row.modelData.plate || ""
                                        moving: rowHover.hovered
                                    }

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 1

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 5

                                            C.NameText {
                                                Layout.fillWidth: true
                                                maxWidth: width
                                                pixelSize: 14
                                                plainColor: C.Theme.text
                                                text: row.modelData.name || qsTr("A friend")
                                                plateId: row.modelData.name ? row.modelData.plate || "" : ""
                                            }

                                            C.Icon {
                                                visible: row.modelData.checked
                                                iconName: "shield"
                                                size: 13
                                                color: C.Theme.good
                                                Accessible.name: qsTr("Safety code checked")
                                            }
                                        }

                                        Label {
                                            textFormat: Text.PlainText
                                            Layout.fillWidth: true
                                            elide: Text.ElideRight
                                            font.pixelSize: 12
                                            color: row.modelData.state === "offline" ? C.Theme.textDim : C.Theme.textSoft
                                            text: panel.stateText(row.modelData)
                                        }

                                        Label {
                                            textFormat: Text.PlainText
                                            Layout.fillWidth: true
                                            visible: !!row.modelData.free
                                            elide: Text.ElideRight
                                            font.pixelSize: 12
                                            color: C.Theme.focus
                                            text: qsTr("Free: %1").arg(row.modelData.free || "")
                                        }
                                    }

                                    // Their controller in their look, a little tilted, as if put down on the
                                    // table; straight under the pointer, and bigger with its name on a click
                                    AbstractButton {
                                        id: rowPad
                                        visible: rowBadge.ready
                                        Layout.preferredWidth: 60
                                        Layout.preferredHeight: 46
                                        focusPolicy: Qt.StrongFocus
                                        hoverEnabled: true
                                        Accessible.name: rowBadge.name !== "" ? qsTr("%1's controller: %2").arg(row.modelData.name).arg(rowBadge.name)
                                                                            : qsTr("%1's controller").arg(row.modelData.name)
                                        ToolTip.visible: hovered
                                        ToolTip.delay: 500
                                        ToolTip.text: Accessible.name
                                        onClicked: padCard.openFor(row.modelData, rowBadge, row)
                                        background: Rectangle {
                                            radius: 12
                                            color: "transparent"
                                            border.width: rowPad.visualFocus ? 2 : 0
                                            border.color: C.Theme.focus
                                        }
                                        contentItem: Item {
                                            C.PadBadge {
                                                id: rowBadge
                                                anchors.centerIn: parent
                                                width: 50
                                                pad: row.modelData.pad || null
                                                rotation: rowPad.hovered || rowPad.visualFocus ? -2 : -9
                                                scale: rowPad.hovered || rowPad.visualFocus ? 1.14 : 1
                                                Behavior on rotation { NumberAnimation { duration: 200; easing.type: Easing.OutBack } }
                                                Behavior on scale { NumberAnimation { duration: 200; easing.type: Easing.OutBack } }
                                                layer.enabled: true
                                                layer.effect: MultiEffect {
                                                    shadowEnabled: true
                                                    shadowColor: Qt.rgba(0, 0, 0, 0.5)
                                                    shadowVerticalOffset: 4
                                                    shadowBlur: 0.45
                                                }
                                            }
                                        }
                                    }

                                    C.PillButton {
                                        visible: row.canJoin
                                        kind: "success"
                                        small: true
                                        text: qsTr("Join")
                                        onClicked: panel.joinRoom(row.modelData.room)
                                    }

                                    C.IconButton {
                                        iconName: "chat"
                                        small: true
                                        tip: qsTr("Chat with %1").arg(row.modelData.name)
                                        onClicked: panel.chat = row.modelData.fp
                                    }

                                    C.IconButton {
                                        id: friendMore
                                        iconName: "more"
                                        small: true
                                        tip: qsTr("More")
                                        onClicked: friendMenu.popup(friendMore, 0, friendMore.height + 4)

                                        C.Menu {
                                            id: friendMenu

                                            C.MenuEntry {
                                                iconName: "gift"
                                                text: qsTr("Give a gift…")
                                                onTriggered: panel.giveGift(row.modelData)
                                            }
                                            C.MenuEntry {
                                                iconName: "shield"
                                                text: row.modelData.checked ? qsTr("Safety code (checked)…") : qsTr("Safety code…")
                                                onTriggered: panel.showSafetyCode(row.modelData)
                                            }
                                            C.MenuEntry {
                                                iconName: "remove-person"
                                                danger: true
                                                text: qsTr("Remove as friend…")
                                                onTriggered: panel.askUnfriend(row.modelData)
                                            }
                                            C.MenuEntry {
                                                iconName: "block"
                                                danger: true
                                                text: qsTr("Block…")
                                                onTriggered: panel.askBlock(row.modelData.fp, row.modelData.name)
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // ---------------- chats
                    ColumnLayout {
                        Layout.fillWidth: true
                        visible: panel.tab === 1
                        spacing: 2

                        C.PillButton {
                            visible: panel.fr.friends.length > 0
                            Layout.bottomMargin: 6
                            small: true
                            iconName: "plus"
                            text: qsTr("New group")
                            onClicked: panel.sheet = "newgroup"
                        }

                        Label {
                            textFormat: Text.PlainText
                            Layout.fillWidth: true
                            Layout.topMargin: 18
                            visible: panel.fr.chats.length === 0
                            horizontalAlignment: Text.AlignHCenter
                            wrapMode: Text.WordWrap
                            font.pixelSize: 13
                            color: C.Theme.textDim
                            text: qsTr("No chats yet. Open a friend to write to them.")
                        }

                        Repeater {
                            model: panel.fr.chats

                            delegate: Rectangle {
                                id: chatRow
                                required property var modelData
                                readonly property var who: panel.friendFor(modelData.id)
                                Layout.fillWidth: true
                                radius: 14
                                color: chatHover.hovered ? Qt.rgba(1, 1, 1, 0.05) : "transparent"
                                implicitHeight: chatLine.implicitHeight + 16

                                HoverHandler {
                                    id: chatHover
                                    cursorShape: Qt.PointingHandCursor
                                }

                                TapHandler {
                                    onTapped: panel.chat = chatRow.modelData.id
                                }

                                RowLayout {
                                    id: chatLine
                                    anchors {
                                        left: parent.left
                                        right: parent.right
                                        verticalCenter: parent.verticalCenter
                                        leftMargin: 10
                                        rightMargin: 10
                                    }
                                    spacing: 10

                                    FriendAvatar {
                                        visible: chatRow.modelData.kind !== "group"
                                        size: 40
                                        source: chatRow.modelData.avatar || ""
                                        name: chatRow.modelData.title
                                        presence: chatRow.who ? chatRow.who.state : ""
                                    }

                                    GroupTile {
                                        visible: chatRow.modelData.kind === "group"
                                        size: 40
                                        dim: !!chatRow.modelData.left
                                    }

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 1

                                        RowLayout {
                                            Layout.fillWidth: true

                                            Label {
                                                textFormat: Text.PlainText
                                                Layout.fillWidth: true
                                                elide: Text.ElideRight
                                                font.pixelSize: 14
                                                font.bold: true
                                                color: C.Theme.text
                                                text: chatRow.modelData.title || qsTr("A former friend")
                                            }

                                            C.Icon {
                                                visible: !!chatRow.modelData.muted
                                                iconName: "bell-off"
                                                size: 13
                                                color: C.Theme.textDim
                                            }

                                            Label {
                                                textFormat: Text.PlainText
                                                font.pixelSize: 11
                                                color: C.Theme.textDim
                                                text: panel.timeText(chatRow.modelData.at)
                                            }
                                        }

                                        RowLayout {
                                            Layout.fillWidth: true

                                            Label {
                                                textFormat: Text.PlainText
                                                Layout.fillWidth: true
                                                elide: Text.ElideRight
                                                font.pixelSize: 12
                                                // What is new stands out; in a muted chat only a mention of you
                                                color: (chatRow.modelData.muted ? chatRow.modelData.mentions > 0 : chatRow.modelData.unread > 0)
                                                       ? C.Theme.text : C.Theme.textDim
                                                text: chatRow.modelData.last
                                            }

                                            // How many are unread (up to 99+): dimmed in a muted chat, "@" for a mention of you
                                            Rectangle {
                                                readonly property bool quiet: !!chatRow.modelData.muted && !(chatRow.modelData.mentions > 0)
                                                visible: chatRow.modelData.unread > 0
                                                Layout.preferredWidth: Math.max(20, unreadLabel.implicitWidth + 10)
                                                Layout.preferredHeight: 20
                                                radius: 10
                                                color: quiet ? Qt.rgba(1, 1, 1, 0.14) : C.Theme.brandTo

                                                Label {
                                                    textFormat: Text.PlainText
                                                    id: unreadLabel
                                                    anchors.centerIn: parent
                                                    font.pixelSize: 11
                                                    font.bold: true
                                                    color: parent.quiet ? C.Theme.textSoft : "white"
                                                    text: chatRow.modelData.mentions > 0 ? "@"
                                                          : chatRow.modelData.unread > 99 ? "99+" : chatRow.modelData.unread
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        // ---------------------------------------------------- one chat
        ColumnLayout {
            id: chatView
            anchors.fill: parent
            visible: !!panel.fr && panel.fr.enabled && panel.chat !== ""
            spacing: 0

            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 8
                Layout.rightMargin: 8
                Layout.topMargin: 12
                Layout.bottomMargin: 8
                spacing: 8

                C.IconButton {
                    iconName: "back"
                    tip: qsTr("Back to the lists")
                    onClicked: panel.chat = ""
                }

                FriendAvatar {
                    visible: !panel.chatGroup
                    size: 38
                    source: panel.chatFriend ? panel.chatFriend.avatar || "" : ""
                    name: panel.chatFriend ? panel.chatFriend.name : "?"
                    presence: panel.chatFriend ? panel.chatFriend.state : ""
                }

                GroupTile {
                    visible: !!panel.chatGroup
                    size: 38
                    dim: !!panel.chatGroup && panel.chatGroup.left
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0

                    Label {
                        textFormat: Text.PlainText
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        font.pixelSize: 16
                        font.bold: true
                        color: C.Theme.text
                        text: panel.chatGroup ? panel.chatGroup.name
                              : panel.chatFriend ? panel.chatFriend.name : qsTr("No longer a friend")
                    }

                    RowLayout {
                        visible: panel.mutedUntil > 0
                        spacing: 4

                        C.Icon {
                            iconName: "bell-off"
                            size: 12
                            color: C.Theme.textDim
                        }

                        Label {
                            textFormat: Text.PlainText
                            font.pixelSize: 11
                            color: C.Theme.textDim
                            text: panel.mutedUntil > 9.0e14 ? qsTr("Muted")
                                  : qsTr("Muted until %1").arg(Qt.formatTime(new Date(panel.mutedUntil), "hh:mm"))
                        }
                    }

                    Label {
                        textFormat: Text.PlainText
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        font.pixelSize: 12
                        color: C.Theme.textSoft
                        text: panel.chatGroup
                              ? (panel.chatGroup.left ? qsTr("You are no longer in this group")
                                                      : (panel.chatGroup.members.length === 1 ? qsTr("1 member") : qsTr("%1 members").arg(panel.chatGroup.members.length)))
                              : panel.chatFriend ? panel.stateText(panel.chatFriend) : qsTr("Messages can no longer be sent")
                    }
                }

                C.PillButton {
                    visible: !!panel.chatFriend && !!panel.chatFriend.room && !!panel.chatFriend.room.invite
                    kind: "success"
                    small: true
                    text: qsTr("Join")
                    onClicked: panel.joinRoom(panel.chatFriend.room)
                }

                C.IconButton {
                    id: chatMore
                    visible: !!panel.chatFriend || (!!panel.chatGroup && !panel.chatGroup.left)
                    iconName: "more"
                    tip: qsTr("More")
                    onClicked: chatMenu.popup(chatMore, 0, chatMore.height + 4)

                    C.Menu {
                        id: chatMenu

                        C.MenuEntry {
                            iconName: "people"
                            visible: !!panel.chatGroup
                            height: visible ? implicitHeight : 0
                            text: qsTr("Members…")
                            onTriggered: panel.sheet = "members"
                        }
                        // Muting: no notifications, unless a message mentions you
                        C.MenuEntry {
                            iconName: "bell-off"
                            visible: panel.mutedUntil === 0
                            height: visible ? implicitHeight : 0
                            text: qsTr("Mute for 1 hour")
                            onTriggered: panel.muteFor(60)
                        }
                        C.MenuEntry {
                            iconName: "bell-off"
                            visible: panel.mutedUntil === 0
                            height: visible ? implicitHeight : 0
                            text: qsTr("Mute for 8 hours")
                            onTriggered: panel.muteFor(480)
                        }
                        C.MenuEntry {
                            iconName: "bell-off"
                            visible: panel.mutedUntil === 0
                            height: visible ? implicitHeight : 0
                            text: qsTr("Mute until I turn it back on")
                            onTriggered: panel.muteFor(-1)
                        }
                        C.MenuEntry {
                            iconName: "speaker"
                            visible: panel.mutedUntil > 0
                            height: visible ? implicitHeight : 0
                            text: qsTr("Unmute")
                            onTriggered: panel.muteFor(0)
                        }
                        C.MenuEntry {
                            iconName: "calendar"
                            text: qsTr("Plan a time…")
                            onTriggered: panel.sheet = "plan"
                        }
                        C.MenuEntry {
                            iconName: "gift"
                            visible: !panel.chatGroup && !!panel.chatFriend
                            height: visible ? implicitHeight : 0
                            text: qsTr("Give a gift…")
                            onTriggered: panel.giveGift(panel.chatFriend)
                        }
                        C.MenuEntry {
                            iconName: "shield"
                            visible: !panel.chatGroup
                            height: visible ? implicitHeight : 0
                            text: qsTr("Safety code…")
                            onTriggered: panel.showSafetyCode(panel.chatFriend)
                        }
                        C.MenuEntry {
                            iconName: "alert"
                            text: qsTr("Report…")
                            onTriggered: panel.askReport()
                        }
                        C.MenuEntry {
                            iconName: "leave"
                            danger: true
                            visible: !!panel.chatGroup
                            height: visible ? implicitHeight : 0
                            text: qsTr("Leave group…")
                            onTriggered: panel.askLeave()
                        }
                        C.MenuEntry {
                            iconName: "remove-person"
                            danger: true
                            visible: !panel.chatGroup
                            height: visible ? implicitHeight : 0
                            text: qsTr("Remove as friend…")
                            onTriggered: panel.askUnfriend(panel.chatFriend)
                        }
                        C.MenuEntry {
                            iconName: "block"
                            danger: true
                            visible: !panel.chatGroup
                            height: visible ? implicitHeight : 0
                            text: qsTr("Block…")
                            onTriggered: panel.askBlock(panel.chatFriend.fp, panel.chatFriend.name)
                        }
                    }
                }

                C.IconButton {
                    iconName: "close"
                    tip: qsTr("Close")
                    onClicked: panel.close()
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: C.Theme.line
            }

            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

                Column {
                    anchors.centerIn: parent
                    width: parent.width - 60
                    visible: messageList.count === 0
                    spacing: 6

                    C.Icon {
                        anchors.horizontalCenter: parent.horizontalCenter
                        iconName: "lock"
                        size: 30
                        color: C.Theme.good
                    }

                    Label {
                        textFormat: Text.PlainText
                        width: parent.width
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WordWrap
                        font.pixelSize: 13
                        color: C.Theme.textSoft
                        text: panel.chatGroup
                              ? qsTr("Messages in %1 are end-to-end encrypted. They are kept on your devices, not on the server.").arg(panel.chatGroup.name)
                              : qsTr("Messages with %1 are end-to-end encrypted. They are kept on your devices, not on the server.").arg(panel.chatFriend ? panel.chatFriend.name : qsTr("this friend"))
                    }
                }

                ListView {
                    id: messageList
                    anchors.fill: parent
                    anchors.margins: 8
                    clip: true
                    spacing: 4
                    model: panel.messages
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar {}
                    /** At the newest message: it stays there as messages, reactions and pictures come. */
                    property bool stickToEnd: true
                    onMovementEnded: stickToEnd = atYEnd
                    onCountChanged: {
                        if (stickToEnd || count < 6)
                            Qt.callLater(positionViewAtEnd);
                    }
                    onContentHeightChanged: {
                        if (stickToEnd)
                            Qt.callLater(positionViewAtEnd);
                    }
                    // Smaller while answering or choosing whom to mention: the end stays in view
                    onHeightChanged: {
                        if (stickToEnd)
                            Qt.callLater(positionViewAtEnd);
                    }

                    delegate: Item {
                        id: bubble
                        required property var modelData
                        required property int index
                        readonly property bool mine: !!modelData.mine
                        readonly property bool system: !!modelData.system
                        // A run of messages by one writer shows their picture and name once
                        readonly property var previous: index > 0 ? panel.messages[index - 1] : null
                        readonly property bool first: system || !(previous && previous.from === modelData.from && !previous.system)
                        readonly property bool deleted: !!modelData.deleted
                        width: messageList.width

                        function highlight() {
                            message.highlight();
                        }
                        height: (system ? systemText.implicitHeight + 10 : message.implicitHeight) + 2

                        Label {
                            id: systemText
                            textFormat: Text.PlainText
                            visible: bubble.system
                            anchors.horizontalCenter: parent.horizontalCenter
                            y: 5
                            width: Math.min(implicitWidth, parent.width - 40)
                            horizontalAlignment: Text.AlignHCenter
                            wrapMode: Text.WordWrap
                            font.pixelSize: 12
                            color: C.Theme.textDim
                            text: bubble.modelData.text || ""
                        }

                        ChatBubble {
                            id: message
                            visible: !bubble.system
                            width: parent.width
                            mine: bubble.mine
                            first: bubble.first
                            showAuthor: !!panel.chatGroup
                            name: bubble.modelData.name || qsTr("A member")
                            avatar: panel.avatarOf(bubble.modelData.from)
                            html: bubble.modelData.html || ""
                            embed: bubble.modelData.embed || null
                            status: bubble.modelData.state === "failed" ? qsTr("Not sent")
                                    : bubble.modelData.state === "sending" ? qsTr("Sending…") : panel.timeText(bubble.modelData.at)
                            statusBad: bubble.modelData.state === "failed"
                            reactions: bubble.deleted ? [] : panel.reactionsOf(bubble.modelData)
                            readers: panel.readMarks[bubble.index] || []
                            card: bubble.deleted ? null : bubble.modelData.join ? inviteCardComponent : bubble.modelData.plan ? planCardComponent
                                  : bubble.modelData.gift && !panel.chatGroup ? giftCardComponent : null
                            deleted: bubble.deleted
                            mentionsMe: !!bubble.modelData.mentionsMe
                            quote: bubble.deleted ? null : panel.quoteOf(bubble.modelData)
                            canReact: !bubble.deleted
                            canReply: !bubble.deleted && panel.canWrite
                            canDelete: bubble.mine && !bubble.deleted
                            onReplyRequested: {
                                const m = bubble.modelData;
                                panel.replyTo = { id: m.id, name: bubble.mine ? qsTr("yourself") : (m.name || qsTr("a member")),
                                                  text: m.join ? (m.join.title || m.text || "") : m.plan ? (m.plan.title || m.text || "")
                                                        : m.gift ? "🎁 " + (m.gift.name || qsTr("A gift")) : (m.text || "") };
                                composer.focusInput();
                            }
                            onDeleteRequested: {
                                const id = bubble.modelData.id;
                                const chat = panel.chat;
                                deleteDialog.ask(() => panel.fr.deleteMessage(chat, id));
                            }
                            onQuoteClicked: panel.goTo(bubble.modelData.replyTo ? bubble.modelData.replyTo.id : "")
                            onReact: (emoji) => panel.fr.react(panel.chat, bubble.modelData.id, emoji)
                            onMoreReactions: panel.pickReaction(bubble.modelData.id)
                            onLinkActivated: (link) => panel.openLink(link)

                            Component {
                                id: inviteCardComponent

                                InviteCard {
                                    card: bubble.modelData.join || ({})
                                    mine: bubble.mine
                                    person: panel.chatGroup ? (bubble.modelData.name || qsTr("A member"))
                                            : panel.chatFriend ? panel.chatFriend.name : qsTr("A friend")
                                    live: bubble.modelData.join ? panel.liveFor(bubble.modelData, panel.now) : ""
                                    time: bubble.modelData.state === "failed" ? qsTr("Not sent")
                                          : bubble.modelData.state === "sending" ? qsTr("Sending…") : panel.timeText(bubble.modelData.at)
                                    onJoin: panel.joinRoom(bubble.modelData.join)
                                }
                            }

                            Component {
                                id: giftCardComponent

                                GiftCard {
                                    readonly property var said: panel.giftNotes[bubble.modelData.id] || null
                                    gift: bubble.modelData.gift || ({})
                                    mine: bubble.mine
                                    person: bubble.mine ? (panel.chatFriend ? panel.chatFriend.name : qsTr("your friend"))
                                            : (bubble.modelData.name || (panel.chatFriend ? panel.chatFriend.name : qsTr("A friend")))
                                    opened: !!bubble.modelData.giftOpened
                                    busy: !!panel.openingGift && panel.openingGift.id === bubble.modelData.id
                                    note: said ? said.note : ""
                                    failed: said ? said.failed : false
                                    time: bubble.modelData.state === "failed" ? qsTr("Not sent")
                                          : bubble.modelData.state === "sending" ? qsTr("Sending…") : panel.timeText(bubble.modelData.at)
                                    kept: panel.keptOf(bubble.modelData, panel.keptRev)
                                    keeping: panel.keepingGift === bubble.modelData.id
                                    onKeep: panel.keepGift(bubble.modelData)
                                    onOpen: panel.openGift(bubble.modelData)
                                    onUse: panel.useGift(bubble.modelData)
                                    onCopyCode: panel.copyText(bubble.modelData.gift.code, qsTr("The code"))
                                }
                            }

                            Component {
                                id: planCardComponent

                                PlanCard {
                                    plan: bubble.modelData.plan || ({})
                                    votes: bubble.modelData.votes || ({})
                                    me: panel.fr ? panel.fr.fingerprint : ""
                                    mine: bubble.mine
                                    person: bubble.modelData.name || qsTr("A friend")
                                    people: panel.chatGroup ? panel.chatGroup.members.length : 2
                                    time: panel.timeText(bubble.modelData.at)
                                    onAnswer: (answers) => panel.fr.vote(panel.chat, bubble.modelData.id, answers)
                                }
                            }
                        }
                    }
                }
            }

            EmojiPicker {
                id: writePicker
                x: 10
                y: chatView.height - height - 70
                width: chatView.width - 20
                height: Math.min(300, chatView.height - 160)
                onPicked: (emoji) => composer.insert(emoji)
                onClosed: composer.focusInput()
            }

            EmojiPicker {
                id: reactionPicker
                once: true
                x: 10
                y: Math.max(60, chatView.height / 2 - height / 2)
                width: chatView.width - 20
                height: Math.min(300, chatView.height - 160)
                onPicked: (emoji) => panel.fr.react(panel.chat, panel.reactingTo, emoji)
            }

            ChatDeleteDialog {
                id: deleteDialog
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: C.Theme.line
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.margins: 10
                spacing: 8
                visible: !!panel.chatFriend || (!!panel.chatGroup && !panel.chatGroup.left)

                C.PillButton {
                    visible: !!panel.hosted
                    small: true
                    iconName: "enter"
                    text: panel.hosted && panel.hosted.coplayInviteCard.title
                          ? qsTr("Invite to %1").arg(panel.hosted.coplayInviteCard.title) : qsTr("Invite to my session")
                    onClicked: panel.inviteToRoom()
                }

                // As in a session's chat
                ChatComposer {
                    id: composer
                    objectName: "composer"
                    Layout.fillWidth: true
                    hint: qsTr("Message")
                    maximumLength: 4000
                    accessibleName: qsTr("Message to %1").arg(panel.chatGroup ? panel.chatGroup.name : panel.chatFriend ? panel.chatFriend.name : "")
                    members: panel.mentionable
                    replyTo: panel.replyTo
                    onTextChanged: panel.keepDraft()
                    onSend: (text) => panel.sendMessage(text)
                    onEmojiClicked: writePicker.opened ? writePicker.close() : writePicker.open()
                    onReplyCancelled: panel.replyTo = null
                }
            }
        }

        // ---------------------------------------------------- sheets over the panel
        Rectangle {
            id: sheetView
            anchors.fill: parent
            visible: panel.sheet !== "" && panel.sheet !== "gift" && !!panel.fr && panel.fr.enabled
            color: C.Theme.ground

            /** Friends picked on the new-group sheet or to add to a group. */
            property var picked: []
            /** The times of a plan being made (ms). */
            property var planTimes: []

            function togglePick(fp) {
                const list = picked.slice();
                const at = list.indexOf(fp);
                if (at >= 0)
                    list.splice(at, 1);
                else
                    list.push(fp);
                picked = list;
            }

            function inGroup(fp) {
                if (!panel.chatGroup)
                    return false;
                for (let i = 0; i < panel.chatGroup.members.length; ++i) {
                    if (panel.chatGroup.members[i].fp === fp)
                        return true;
                }
                return false;
            }

            /** The days to choose from for a plan: today and the next six. */
            readonly property var days: {
                const out = [];
                const now = new Date();
                for (let i = 0; i < 7; ++i) {
                    const d = new Date(now.getFullYear(), now.getMonth(), now.getDate() + i);
                    out.push({ date: d, label: i === 0 ? qsTr("Today") : i === 1 ? qsTr("Tomorrow") : Qt.formatDate(d, "dddd d MMM") });
                }
                return out;
            }
            readonly property var hours: ["14:00", "15:00", "16:00", "17:00", "18:00", "19:00", "19:30", "20:00", "20:30", "21:00", "22:00", "23:00"]

            onVisibleChanged: {
                picked = [];
                planTimes = [];
                groupName.text = "";
                planTitle.text = "";
            }

            ColumnLayout {
                anchors.fill: parent
                spacing: 0

                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 8
                    Layout.rightMargin: 8
                    Layout.topMargin: 12
                    Layout.bottomMargin: 8
                    spacing: 8

                    C.IconButton {
                        iconName: "back"
                        tip: qsTr("Back")
                        onClicked: panel.sheet = ""
                    }

                    Label {
                        textFormat: Text.PlainText
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        font.pixelSize: 18
                        font.bold: true
                        color: C.Theme.text
                        text: panel.sheet === "newgroup" ? qsTr("New group")
                              : panel.sheet === "members" ? (panel.chatGroup ? panel.chatGroup.name : "")
                              : qsTr("Plan a time")
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    color: C.Theme.line
                }

                Flickable {
                    id: sheetFlick
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    contentHeight: sheetColumn.implicitHeight + 32
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar {}

                    ColumnLayout {
                        id: sheetColumn
                        x: 16
                        y: 14
                        width: sheetFlick.width - 32
                        spacing: 10

                        // ---------------- a new group
                        C.Field {
                            id: groupName
                            visible: panel.sheet === "newgroup"
                            Layout.fillWidth: true
                            maximumLength: 48
                            hint: qsTr("The group's name, e.g. “Friday racing”")
                        }

                        // ---------------- members
                        Heading {
                            visible: panel.sheet === "members"
                            text: qsTr("MEMBERS")
                        }

                        Repeater {
                            model: panel.sheet === "members" && panel.chatGroup ? panel.chatGroup.members : []

                            delegate: RowLayout {
                                id: memberRow
                                required property var modelData
                                Layout.fillWidth: true
                                spacing: 10

                                FriendAvatar {
                                    size: 34
                                    name: memberRow.modelData.name
                                    presence: ""
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 0

                                    Label {
                                        textFormat: Text.PlainText
                                        Layout.fillWidth: true
                                        elide: Text.ElideRight
                                        font.pixelSize: 14
                                        font.bold: true
                                        color: C.Theme.text
                                        text: memberRow.modelData.me ? qsTr("%1 (you)").arg(memberRow.modelData.name) : memberRow.modelData.name
                                    }

                                    Label {
                                        textFormat: Text.PlainText
                                        visible: !memberRow.modelData.friend && !memberRow.modelData.me
                                        font.pixelSize: 11
                                        color: C.Theme.textDim
                                        text: qsTr("Not your friend: known from this group")
                                    }
                                }

                                C.Badge {
                                    visible: memberRow.modelData.admin
                                    small: true
                                    tone: "brand"
                                    text: qsTr("Admin")
                                }

                                C.IconButton {
                                    id: memberMore
                                    visible: !!panel.chatGroup && panel.chatGroup.admin && !memberRow.modelData.me
                                    iconName: "more"
                                    small: true
                                    tip: qsTr("More")
                                    onClicked: memberMenu.popup(memberMore, 0, memberMore.height + 4)

                                    C.Menu {
                                        id: memberMenu

                                        C.MenuEntry {
                                            iconName: "key"
                                            text: memberRow.modelData.admin ? qsTr("No longer admin") : qsTr("Make admin")
                                            onTriggered: panel.fr.setGroupAdmin(panel.chat, memberRow.modelData.fp, !memberRow.modelData.admin)
                                        }
                                        C.MenuEntry {
                                            iconName: "remove-person"
                                            danger: true
                                            text: qsTr("Remove from the group…")
                                            onTriggered: panel.askRemoveMember(qsTr("Remove %1?").arg(memberRow.modelData.name),
                                                qsTr("%1 no longer gets the group's messages. They can be added again.").arg(memberRow.modelData.name),
                                                memberRow.modelData.fp, false,
                                                { kind: "danger", icon: "remove-person", kicker: qsTr("Group"), yes: qsTr("Remove"), no: qsTr("Cancel") })
                                        }
                                        C.MenuEntry {
                                            iconName: "block"
                                            danger: true
                                            text: qsTr("Remove and ban…")
                                            onTriggered: panel.askRemoveMember(qsTr("Ban %1?").arg(memberRow.modelData.name),
                                                qsTr("%1 no longer gets the group's messages, and nobody but an admin can add them again.").arg(memberRow.modelData.name),
                                                memberRow.modelData.fp, true,
                                                { kind: "danger", icon: "block", kicker: qsTr("Group"), yes: qsTr("Ban"), no: qsTr("Cancel") })
                                        }
                                    }
                                }
                            }
                        }

                        Heading {
                            visible: panel.sheet === "members" && !!panel.chatGroup && panel.chatGroup.banned.length > 0
                            text: qsTr("BANNED")
                        }

                        Repeater {
                            model: panel.sheet === "members" && panel.chatGroup ? panel.chatGroup.banned : []

                            delegate: Label {
                                required property var modelData
                                Layout.fillWidth: true
                                font.pixelSize: 13
                                color: C.Theme.textSoft
                                textFormat: Text.PlainText
                                text: modelData.name
                            }
                        }

                        Heading {
                            visible: panel.sheet === "newgroup" || (panel.sheet === "members" && !!panel.chatGroup
                                     && (panel.chatGroup.admin || panel.chatGroup.add === "all"))
                            text: panel.sheet === "newgroup" ? qsTr("WHO IS IN IT") : qsTr("ADD FRIENDS")
                        }

                        Repeater {
                            model: panel.sheet === "newgroup" || (panel.sheet === "members" && !!panel.chatGroup
                                   && (panel.chatGroup.admin || panel.chatGroup.add === "all")) ? panel.fr.friends : []

                            delegate: Rectangle {
                                id: pickRow
                                required property var modelData
                                readonly property bool already: panel.sheet === "members" && sheetView.inGroup(modelData.fp)
                                readonly property bool on: sheetView.picked.indexOf(modelData.fp) >= 0
                                visible: !already
                                Layout.fillWidth: true
                                Layout.preferredHeight: visible ? 52 : 0
                                radius: 12
                                color: on ? Qt.rgba(140 / 255, 82 / 255, 1, 0.16) : pickHover.hovered ? Qt.rgba(1, 1, 1, 0.05) : "transparent"

                                HoverHandler {
                                    id: pickHover
                                    cursorShape: Qt.PointingHandCursor
                                }

                                TapHandler {
                                    onTapped: sheetView.togglePick(pickRow.modelData.fp)
                                }

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 8
                                    anchors.rightMargin: 8
                                    spacing: 10

                                    FriendAvatar {
                                        size: 34
                                        source: pickRow.modelData.avatar || ""
                                        name: pickRow.modelData.name
                                        presence: pickRow.modelData.state
                                    }

                                    Label {
                                        textFormat: Text.PlainText
                                        Layout.fillWidth: true
                                        elide: Text.ElideRight
                                        font.pixelSize: 14
                                        font.bold: true
                                        color: C.Theme.text
                                        text: pickRow.modelData.name || qsTr("A friend")
                                    }

                                    C.CheckBox {
                                        checked: pickRow.on
                                        Accessible.name: pickRow.modelData.name
                                        onClicked: sheetView.togglePick(pickRow.modelData.fp)
                                    }
                                }
                            }
                        }

                        C.PillButton {
                            visible: panel.sheet === "newgroup"
                            Layout.topMargin: 6
                            kind: "brand"
                            iconName: "people"
                            enabled: sheetView.picked.length > 0
                            text: sheetView.picked.length > 0 ? qsTr("Make the group (%1 friends)").arg(sheetView.picked.length) : qsTr("Pick friends first")
                            onClicked: {
                                const id = panel.fr.createGroup(groupName.text.trim(), sheetView.picked);
                                panel.sheet = "";
                                if (id) {
                                    panel.tab = 1;
                                    panel.chat = id;
                                }
                            }
                        }

                        C.PillButton {
                            visible: panel.sheet === "members" && sheetView.picked.length > 0
                            kind: "primary"
                            small: true
                            iconName: "plus"
                            text: qsTr("Add %1").arg(sheetView.picked.length)
                            onClicked: {
                                panel.fr.addToGroup(panel.chat, sheetView.picked);
                                sheetView.picked = [];
                            }
                        }

                        Heading {
                            visible: panel.sheet === "members" && !!panel.chatGroup && panel.chatGroup.admin
                            text: qsTr("SETTINGS")
                        }

                        C.Field {
                            id: renameField
                            visible: panel.sheet === "members" && !!panel.chatGroup && panel.chatGroup.admin
                            Layout.fillWidth: true
                            maximumLength: 48
                            hint: qsTr("The group's name")
                            text: panel.chatGroup ? panel.chatGroup.name : ""
                            onEditingFinished: {
                                if (panel.chatGroup && text.trim() && text.trim() !== panel.chatGroup.name)
                                    panel.fr.renameGroup(panel.chat, text.trim());
                            }
                        }

                        Label {
                            textFormat: Text.PlainText
                            visible: panel.sheet === "members" && !!panel.chatGroup && panel.chatGroup.admin
                            font.pixelSize: 13
                            font.bold: true
                            color: C.Theme.text
                            text: qsTr("Who may add people")
                        }

                        C.Segmented {
                            visible: panel.sheet === "members" && !!panel.chatGroup && panel.chatGroup.admin
                            Layout.fillWidth: true
                            model: [qsTr("Admins"), qsTr("Everybody")]
                            currentIndex: panel.chatGroup && panel.chatGroup.add === "all" ? 1 : 0
                            onActivated: (index) => panel.fr.setGroupAdd(panel.chat, index === 1 ? "all" : "admins")
                        }

                        // ---------------- a plan
                        C.Field {
                            id: planTitle
                            visible: panel.sheet === "plan"
                            Layout.fillWidth: true
                            maximumLength: 80
                            hint: qsTr("What for (optional), e.g. “Racing”")
                        }

                        Heading {
                            visible: panel.sheet === "plan"
                            text: qsTr("TIMES TO CHOOSE FROM")
                        }

                        Repeater {
                            model: panel.sheet === "plan" ? sheetView.planTimes : []

                            delegate: RowLayout {
                                id: timeRow
                                required property var modelData
                                required property int index
                                Layout.fillWidth: true

                                C.Icon {
                                    iconName: "clock"
                                    size: 16
                                    color: C.Theme.focus
                                }

                                Label {
                                    textFormat: Text.PlainText
                                    Layout.fillWidth: true
                                    font.pixelSize: 14
                                    font.bold: true
                                    color: C.Theme.text
                                    text: Qt.formatDateTime(new Date(timeRow.modelData), "dddd d MMM, hh:mm")
                                }

                                C.IconButton {
                                    iconName: "close"
                                    small: true
                                    tip: qsTr("Remove this time")
                                    onClicked: {
                                        const list = sheetView.planTimes.slice();
                                        list.splice(timeRow.index, 1);
                                        sheetView.planTimes = list;
                                    }
                                }
                            }
                        }

                        RowLayout {
                            visible: panel.sheet === "plan" && sheetView.planTimes.length < 8
                            Layout.fillWidth: true
                            spacing: 6

                            C.Dropdown {
                                id: dayBox
                                Layout.fillWidth: true
                                Accessible.name: qsTr("Day")
                                model: sheetView.days.map((d) => d.label)
                                currentIndex: 0
                                onActivated: (index) => currentIndex = index
                            }

                            C.Dropdown {
                                id: hourBox
                                Accessible.name: qsTr("Time")
                                model: sheetView.hours
                                currentIndex: 7
                                onActivated: (index) => currentIndex = index
                            }

                            C.PillButton {
                                small: true
                                iconName: "plus"
                                text: qsTr("Add")
                                onClicked: {
                                    const day = sheetView.days[dayBox.currentIndex].date;
                                    const parts = sheetView.hours[hourBox.currentIndex].split(":");
                                    const at = new Date(day.getFullYear(), day.getMonth(), day.getDate(), Number(parts[0]), Number(parts[1])).getTime();
                                    if (sheetView.planTimes.indexOf(at) < 0 && at > Date.now())
                                        sheetView.planTimes = sheetView.planTimes.concat([at]).sort((a, b) => a - b);
                                }
                            }
                        }

                        C.PillButton {
                            visible: panel.sheet === "plan"
                            Layout.topMargin: 6
                            kind: "brand"
                            iconName: "calendar"
                            enabled: sheetView.planTimes.length > 0
                            text: sheetView.planTimes.length > 0 ? qsTr("Ask: when?") : qsTr("Add a time first")
                            onClicked: {
                                panel.fr.sendPlan(panel.chat, planTitle.text.trim(), sheetView.planTimes);
                                panel.sheet = "";
                                Qt.callLater(messageList.positionViewAtEnd);
                            }
                        }
                    }
                }
            }
        }

        // ---------------------------------------------------- a gift for a friend: the shop over the window
        ShopPopup {
            id: giftShop
            objectName: "giftSheet"
            onSent: (fp) => {
                if (fp && panel.chat !== fp)
                    panel.chat = fp;
                Qt.callLater(messageList.positionViewAtEnd);
            }
        }
    }
}
