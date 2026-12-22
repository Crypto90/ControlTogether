import QtQuick
import org.streetpea.chiaking
import "../../gui/src/qml" as App

// One picture of the app's own window (gui/src/qml/Main.qml) on one of its pages, with the stand-in
// data of qml/org/streetpea/chiaking/Chiaki.qml. render.sh sets page=… (start, host, rooms, join,
// start:new and start:found, host:new and host:found, regist:new, :signed and :known,
// stream-first and stream-unreached (the card over the game),
// settings:<page>, friends, stream, stream-menu, stream-turns, stream-chat, stream-friends, stream-music,
// stream-overlays, stream-settings:<page>, stream-arrange, stream-golive, stream-live, stream-twitch) and FILMSHOT_SETTLE, so that the
// page has slid in.
Item {
    id: stage
    property real t: 0
    property string page: "start"
    // The console's picture, which the app's window draws behind its pages while playing
    Image {
        anchors.fill: parent
        visible: stage.page.startsWith("stream")
        fillMode: Image.PreserveAspectCrop
        source: "data/game/tower.jpg"
    }
    App.Main {
        id: main
        anchors.fill: parent
    }
    Component.onCompleted: Qt.callLater(open)
    // the page comes at once, not sliding in
    function stack(item) {
        for (const c of item.children) {
            if (c.pushEnter !== undefined) return c;
            const s = stack(c);
            if (s) return s;
        }
        return null;
    }
    function open() {
        const s = stack(main);
        if (s) {
            s.pushEnter = null; s.pushExit = null; s.popEnter = null; s.popExit = null;
            s.replaceEnter = null; s.replaceExit = null;
        }
        const parts = page.split(":");
        switch (parts[0]) {
        case "host": main.showHostDialog(); if (parts[1] === "pc") hostPc.start(); break;
        case "regist": main.showRegistDialog("192.168.1.20", true); break;
        case "rooms": main.showJoinDialog(1); break;
        case "join": main.showJoinDialog(0); break;
        case "settings":
            main.showSettingsDialog(parts[1] || "general", parts[1] === "sources" ? "" : parts[2] || "");
            // settings:sources:<id in data/sources.json>, :all (TikNova's whole list) or :add
            if (parts[1] === "sources" && parts[2])
                sourcesOpen.start();
            break;
        case "friends": main.showFriends(parts[1] || ""); break;
        case "stream-menu":
        case "stream-turns":
        case "stream-gc":
        case "stream-chat":
        case "stream-friends":
        case "stream-music":
        case "stream-overlays":
        case "stream-settings":
        case "stream-arrange":
        case "stream-viewers":
        case "stream-first":
        case "stream-unreached":
        case "stream-golive":
        case "stream-live":
        case "stream-twitch": streamOpen.start(); break;
        }
    }

    /** The first object under `o` (its items, and objects such as windows) that passes `test`. */
    function walk(o, test) {
        if (!o)
            return null;
        if (test(o))
            return o;
        const kids = o.data;
        if (kids && typeof kids.length === "number" && typeof kids !== "string")
            for (let i = 0; i < kids.length; ++i) {
                const r = walk(kids[i], test);
                if (r)
                    return r;
            }
        return null;
    }
    function named(type) {
        return walk(main, (o) => String(o).startsWith(type + "_QMLTYPE") || String(o).startsWith(type + "("));
    }

    // The stream view's menu, chat, friends and settings, once the view stands. The app opens
    // them from the window's keys (Chiaki.window's menuRequested, chatRequested) and the menu.
    Timer {
        id: streamOpen
        interval: 300
        onTriggered: {
            const view = stage.named("StreamView");
            switch (stage.page.split(":")[0]) {
            case "stream-menu":
            case "stream-gc": Chiaki.window.menuRequested(); break;
            case "stream-golive":
            case "stream-live": Chiaki.window.menuRequested(); livePress.start(); break;
            case "stream-turns": Chiaki.window.menuRequested(); turnsScroll.start(); break;
            case "stream-chat": stage.liftWindow("StreamChatPanel", (w) => Chiaki.window.chatRequested()); break;
            case "stream-friends": stage.liftWindow("StreamFriendsWindow", (w) => w.open = true); break;
            case "stream-music": stage.liftWindow("StreamMusicWindow", (w) => w.open = true); break;
            case "stream-overlays": stage.liftWindow("StreamSettingsWindow", (w) => w.page = "overlays"); break;
            case "stream-settings": stage.liftWindow("StreamSettingsWindow", (w) => w.page = stage.page.split(":")[1] || "live"); break;
            case "stream-arrange": view.hud.editing = true; break;
            // the viewers' chat beside the game (APPSHOT_CHAT=1); stream-viewers:pick with a message chosen
            case "stream-viewers": Chiaki.streamChat.window = true; viewersPick.start(); break;
            case "stream-first":
            case "stream-unreached": stage.placeFirst(); break;
            }
        }
    }

    Timer {
        id: viewersPick
        interval: 600
        onTriggered: stage.liftWindow("StreamChatWindow", (w) => { pickLate.window = w; pickLate.start(); })
    }
    Timer {
        id: pickLate
        property var window: null
        interval: 6500
        onTriggered: {
            const said = Chiaki.streamChat.messages.filter((m) => m.kind === "say");
            if (stage.page.split(":")[1] === "pick" && said.length > 1)
                window.chosenKey = said[1].key;
        }
    }

    Timer {
        id: sourcesOpen
        interval: 400
        onTriggered: {
            const what = stage.page.split(":")[2];
            const settings = stage.named("BrowserSourcesPage");
            if (what === "all")
                settings.allOverlays = true;
            else if (what === "add")
                settings.adding = true;
            else
                settings.chosen = what;
        }
    }

    // stream-golive and stream-live: the menu with the panel of the places the stream goes to
    Timer {
        id: livePress
        interval: 700
        onTriggered: {
            // There are two menus (StreamMenuWindow has one of its own): the button of each; where a place needs the
            // player the panel is open already
            if (stage.walk(main, (o) => o.maximumHeight !== undefined && o.onAir !== undefined))
                return;
            stage.walk(main, (o) => {
                if (o.iconName === "broadcast" && o.kind !== undefined && (o.text === "Go live" || o.text === "Live"))
                    o.clicked();
                return false;
            });
        }
    }

    // stream-turns: the menu scrolled to Who controls (taking turns and the clock), below React and the music since 1.3
    Timer {
        id: turnsScroll
        // once the menu stands (it slides open and lays itself out first)
        interval: 2000
        onTriggered: {
            // every "Who controls" (the menu is in the stream view twice: docked, and as its window), and of the scroll
            // areas round them the tallest: the one on the screen
            const headings = [];
            stage.walk(main, (o) => { if (o.text === "Who controls" && typeof o.mapToItem === "function") headings.push(o); return false; });
            let best = null;
            for (const h of headings) {
                for (let f = h.parent; f; f = f.parent) {
                    if (f.contentItem !== undefined && f.contentY !== undefined && f.contentHeight > f.height && (!best || f.height > best.flick.height))
                        best = { flick: f, heading: h };
                }
            }
            if (!best)
                return;
            const y = best.heading.mapToItem(best.flick.contentItem, 0, 0).y;
            best.flick.contentY = Math.max(0, Math.min(best.flick.contentHeight - best.flick.height, y - 14));
        }
    }

    // host:pc: the Host page with This computer chosen (its picture and bit rate)
    Timer {
        id: hostPc
        interval: 300
        onTriggered: {
            const d = stage.named("HostDialog");
            if (d) d.picked = "pc";
        }
    }

    // The card over the game (FirstFriendCard.qml) is in a window of its own too: put where it stands
    function placeFirst() {
        const card = named("FirstFriendCard");
        const w = card.parent;
        card.parent = lift;
        lift.x = stage.width - card.width - 24;
        lift.y = 24;
        lift.width = card.width;
        lift.height = card.height;
    }

    // The chat, the friends and the settings are windows of their own over the stream window
    // (Qt.Tool). They are kept hidden (nothing shows on the desktop while rendering), and their
    // page is put into this picture where the window would stand.
    function liftWindow(type, open) {
        // a window its page makes only when it opens stands in a Loader
        const w = named(type) || walk(main, (o) => String(o.item || "").startsWith(type + "_QMLTYPE")).item;
        w.visible = false;
        open(w);
        lift.target = w;
        liftLater.start();
    }
    Item {
        id: lift
        property var target: null
        z: 100
        // the window's own ground, where it has one
        Rectangle {
            anchors.fill: parent
            color: lift.target ? lift.target.color : "transparent"
        }
    }
    Timer {
        id: liftLater
        interval: 300
        onTriggered: {
            const w = lift.target;
            lift.x = w.x;
            lift.y = w.y;
            lift.width = w.width;
            lift.height = w.height;
            const c = w.contentItem;
            c.parent = lift;
            c.x = 0;
            c.y = 0;
            c.width = w.width;
            c.height = w.height;
            // a page that loads only while its window shows (StreamSettingsWindow's)
            stage.walk(c, (o) => {
                if (String(o).startsWith("QQuickLoader") && !o.active && String(o.source).endsWith("Page.qml"))
                    o.active = true;
                return false;
            });
        }
    }
}
