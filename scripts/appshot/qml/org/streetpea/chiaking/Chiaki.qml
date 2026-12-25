pragma Singleton
import QtQuick
import "twitch.js" as Twitch

// The stand-in for the app's QmlBackend (gui/src/qmlbackend.cpp), registered as "Chiaki" in
// org.streetpea.chiaking. BackendBase.qml, SettingsBase.qml, WindowBase.qml and SessionBase.qml
// (written by stand-in.py from the app's headers) give every property an empty value; this file
// fills in the demonstration data of the README's and the website's pictures. Made-up people, games
// and addresses only (203.0.113.x is the documentation range).
BackendBase {
    id: chiaki
    // How often the console was sent to its home screen (test/qml/tst_overgame.qml)
    property int wentHome: 0
    function sessionGoHome() { wentHome++; }
    // The new private invites asked for, and whom without (test/qml/tst_newinvite.qml)
    property var newInvites: []
    function coplayNewInvite(fp, name) { newInvites = newInvites.concat([[fp || "", name || ""]]); }
    // How often a new code for the place in a viewer queue was asked for (test/qml/tst_queuecard.qml)
    property int newCodesAsked: 0
    function coplayQueueNewCode() { newCodesAsked++; }
    readonly property url people: Qt.resolvedUrl("../../../../data/people/")
    readonly property url rooms: Qt.resolvedUrl("../../../../data/rooms/")
    readonly property url covers: Qt.resolvedUrl("../../../../data/covers/")

    settings: SettingsBase {
        function coplayNewInviteSaid() { coplayNewInviteUnsaid = false; }
        // Emotes: their sounds on, the controller's wheel on, the free pack
        coplayEmoteSounds: true
        coplayEmoteCombo: true
        coplayEmotePack: "free"
        // settings:quality:gc: a game computer's picture in 4K at 120, Auto, HEVC and HDR, its screen matched
        gameComputerHeight: chiaki.page === "settings:quality:gc" ? 2160 : 1080
        gameComputerFps: chiaki.page === "settings:quality:gc" ? 120 : 60
        gameComputerBitrate: 0
        // host:pc: This computer at 1080p with a fixed 8 Mbit/s for each friend
        coplayPcHeight: 1080
        coplayPcBitrate: chiaki.page === "host:pc" ? 8000 : 0
        gameComputerCodec: chiaki.page === "settings:quality:gc" ? 2 : 0
        gameComputerHdr: chiaki.page === "settings:quality:gc"
        gameComputerMatchScreen: chiaki.page === "settings:quality:gc"
        coplayName: chiaki.fresh ? "" : "Alex"
        // settings:sound: the statistics in Compact with the guests' line, the key that shows or hides them
        streamStatsLevel: chiaki.page.startsWith("settings:sound") ? 1 : 0
        streamStatsItems: 1 | 4 | 8 | 16
        streamStatsGuests: true
        streamStatsGuestItems: 1 | 2 | 8 | 128
        streamStatsKey: "Ctrl+Shift+S"
        streamStatsKeyText: "⇧⌘S"
        clipKey: "Ctrl+K"
        clipKeyText: "⌘K"
        function shortcutText(key) { return ({ "Ctrl+Shift+S": "⇧⌘S", "Ctrl+K": "⌘K" })[key] || key }
        // the game's sound at 80 % (128 is full)
        audioVolume: 102
        // the OBS overlay, on at its usual address (http://localhost:9412/)
        overlayEnabled: true
        overlayPort: 9412
        overlayPlayers: true
        overlayWebcams: true
        overlayPads: true
        overlayCombined: true
        overlayVoice: true
        overlayScale: 30
        coplayAvatarUrl: chiaki.fresh ? "" : chiaki.people + "alex.jpg"
        introState: "done"
        coplayRoomsOn: true
        fullscreenDoubleClick: true
        // the Host page: a public room, ask to join, four players together, browsers welcome
        // "host:private" shows the Host page of a private session, with its room code
        coplayHostPublic: chiaki.page !== "host:private" && !chiaki.fresh
        psnAccountId: chiaki.page === "regist:signed" ? "aBcD1234eFg=" : ""
        coplayRoomTitle: "Late night boss practice"
        coplayRoomLanguage: "en"
        coplayLanguages: [["en", "English"], ["de", "Deutsch"], ["fr", "Français"], ["es", "Español"], ["pt", "Português"], ["ja", "日本語"]]
        coplayJoinPolicy: 0
        coplayPrivateJoinPolicy: 2
        coplayMaxGuests: 3
        coplayMixMode: 0
        coplayMeetOn: true
        coplayWebSupported: true
        coplayWebGuests: true
        coplayRoomPreview: true
        coplayPort: 9410
        coplayInvite: "controltogether://203.0.113.24:9410/kF2mP8vQx1LzR7tYw3cN5A"
        coplayInviteLan: "controltogether://192.168.1.12:9410/kF2mP8vQx1LzR7tYw3cN5A"
        coplayInviteIPv6: "controltogether://[2001:db8::24]:9410/kF2mP8vQx1LzR7tYw3cN5A"
        coplayInviteWeb: "https://play.controltogether.com/#kF2mP8vQx1LzR7tYw3cN5A?n=Alex"
        coplayInvitePublic: "controltogether://203.0.113.24:9410/Rm4tQ9wZ2bN7xK1pV6sH8D"
        coplayRoomCode: "4721 0386 5590"
        function stringForStreamMenuShortcut() { return "⌘O"; }
        overlaySkins: ["PS5", "PS5 (30th anniversary)", "PS5 (black)", "PS5 (chroma indigo)", "PS5 (chroma pearl)", "PS5 (chroma teal)",
                       "PS5 (cobalt blue)", "PS5 (cosmic red)", "PS5 (galactic purple)", "PS5 (gray camouflage)", "PS5 (nova pink)",
                       "PS5 (starlight blue)", "PS5 (sterling silver)", "PS5 (volcanic red)"]
        // Join → Public rooms: rooms of made-up hosts and games, each with a live picture
        coplayRoomsState: 2
        coplayRooms: [
            { title: "Late night boss practice", host: "Nova", game: "Hollow Crown", console: "ps5", lang: "en", policy: "play",
              players: 3, max: 5, initials: ["N", "L", "M"], faces: [chiaki.people + "nova.jpg", chiaki.people + "leo.jpg", chiaki.people + "mia.jpg"],
              web: true, supporter: true, twitch: ["nova_plays"], picture: chiaki.rooms + "tower.jpg", invite: "psrpt://-/Nb1", compatible: true, control: "together" },
            { title: "Couch co-op on a Sunday", host: "Lena", game: "Wild Grove", console: "xbox", lang: "de", policy: "watch",
              players: 3, max: 5, initials: ["L", "R", "A"], faces: [chiaki.people + "lena.jpg", chiaki.people + "ravi.jpg", ""],
              web: true, picture: chiaki.rooms + "grove.jpg", invite: "psrpt://-/Lw2", compatible: true, control: "turns" },
            { title: "First playthrough, be kind", host: "Kenji", game: "Astral Drift", console: "ps5", lang: "en", policy: "ask",
              players: 2, max: 4, initials: ["K", "S"], faces: ["", ""], picture: chiaki.rooms + "astral.jpg", invite: "psrpt://-/Ka3", compatible: true, control: "host" },
            { title: "Speedrun practice", host: "Ravi", game: "Neon Runner", console: "pc", lang: "en", policy: "ask",
              players: 2, max: 4, initials: ["R", "O"], faces: [chiaki.people + "ravi.jpg", ""], picture: chiaki.rooms + "runner.jpg", invite: "psrpt://-/Rn4", compatible: true, control: "each" },
            { title: "Story night, all welcome", host: "Mia", game: "Hollow Crown", console: "ps4", lang: "fr", policy: "play",
              players: 4, max: 4, full: true, initials: ["M", "J", "P", "E"], faces: [chiaki.people + "mia.jpg", "", "", ""],
              web: true, picture: chiaki.rooms + "dusk.jpg", invite: "psrpt://-/Ms5", compatible: true, control: "together" }
        ]
    }
    window: WindowBase {
        // the game picture lies behind the window's pages on the stream pages (shot.qml)
        hasVideo: chiaki.inSession
        loadingTransitionComplete: chiaki.inSession
        // a QWindow's own: shown, not hidden or minimized (the pages' scenes move only then)
        property int visibility: 2
        systemKeys: true
        // how often the menus and pages hold the input, as QmlMainWindow counts it (test/qml/tst_overgame.qml)
        property int held: 0
        function grabInput() { held++; }
        function releaseInput() { held = Math.max(0, held - 1); }
        // ... and forgets it all with a session
        function dropHolds() { held = 0; inputHoldsDropped(); }
        // the scene on the screen has the pointer, and the keys
        property bool scenePointer: false
        property bool sceneKeys: false
        function setSceneInput(pointer, keys) { scenePointer = pointer; sceneKeys = keys; }
    }
    // host:pc: this computer's main screen to share (QmlBackend::pcTargets), and what it sends for a height
    // and bit rate (QmlBackend::pcPicture, PcSource::BitrateFor), at the stream's 60 frames a second
    function pcTargets() {
        return (page === "host:pc" || fresh ? [{ kind: "screen", handle: 1, title: "Main screen", name: "Main screen", width: 2560, height: 1440 }] : []).concat(cards);
    }
    function pcLastTarget() { return lastTarget || pcTargets()[0] || ({}); }
    // the capture cards and webcams plugged in, and what was shared last (test/qml/tst_hostcard.qml)
    property var cards: []
    property var lastTarget: null
    function cardDevices() { return cards; }
    function pcPicture(target, height, kbps) {
        const h = Math.min(Math.max(height || 1080, 360), 2160);
        const width = (Math.floor(h * 16 / 9) + 1) & ~1;
        const share = Math.pow(width * h * 60 / (1920 * 1080 * 60), 0.8);
        const sent = kbps > 0 ? kbps : Math.min(Math.max(Math.round(15000 * share), 4000), 40000);
        return { width: width, height: h, fps: 60, auto: kbps <= 0, kbps: sent, mbps: Math.round(sent / 1000) };
    }
    // What a game computer sends for a height, frame rate and bit rate (QmlBackend::gameComputerPicture,
    // PcSource::BitrateFor and AutoMaxBitrateFor)
    function gameComputerPicture(height, fps, kbps) {
        const h = Math.min(Math.max(height, 360), 2160);
        const width = (Math.floor(h * 16 / 9) + 1) & ~1;
        const rate = Math.min(Math.max(fps, 15), 120);
        const share = Math.pow(width * h * Math.max(10, rate) / (1920 * 1080 * 60), 0.8);
        const clamp = (v, a, b) => Math.min(Math.max(v, a), b);
        return { width: width, height: h, fps: rate, auto: kbps <= 0,
                 startMbps: Math.round(clamp(Math.round(15000 * share), 4000, 40000) / 1000),
                 maxMbps: Math.round(clamp(Math.round(30000 * share), 10000, 100000) / 1000),
                 mbps: kbps > 0 ? Math.round(kbps / 1000) : 0, friendsMbps: 40 };
    }
    // Which picture this is: page=… of render.sh, as the stage gets it
    readonly property string page: {
        const arg = Qt.application.arguments.find((a) => String(a).startsWith("page="));
        return arg ? String(arg).slice(5) : "start";
    }
    readonly property bool inSession: page.startsWith("upright:") || page.startsWith("stream")
    // A new installation: no name, no console (start:new, host:new), or one found and not registered yet
    // (start:found, host:found, regist); and the room with nobody in it yet (stream-first, stream-unreached)
    readonly property bool fresh: /:(new|found)$|^regist/.test(page)
    readonly property bool found: /:found$|^regist/.test(page)
    readonly property bool alone: page === "stream-first" || page === "stream-unreached"

    // What lies on the game picture (Chiaki.hud.values, gui/src/qmlbackend_display.cpp): players and
    // webcams as by default, and everybody's controller and the console's
    hud: QtObject {
        property var values: ({
            // the Twitch picture (onAir) shows the Twitch elements alone, in their glass boxes
            players_show: !chiaki.onAir, players_x: 0, players_y: 0, players_scale: 100,
            cams_show: !chiaki.onAir, cams_x: 1, cams_y: 0, cams_scale: 100,
            pads_show: !chiaki.onAir, pads_x: 0, pads_y: 1, pads_scale: 100,
            combined_show: !chiaki.onAir, combined_x: 1, combined_y: 1, combined_scale: 100,
            avatars: true, names: true, talking: true, battery: true, vertical: true,
            skin: "own", style: chiaki.onAir ? "glass" : "transparent", opacity: 100, solo: false, notices: true, chat: true, pads_separate: false
        })
        // the presets of gui/src/qmlbackend_display.cpp, "Everything" chosen
        property var presets: ["Players and webcams", "Everything", "Everything, in boxes", "Players in a row along the top", "Nothing"]
        property int active: 1
        function set() {}
        function resetPlacement() {}
    }
    // The OBS overlay: on, with everything, as it comes
    overlayLayout: QtObject {
        property var values: ({
            players: true, pads: true, combined: true, webcams: true, battery: true, voice: true, own_voice: false,
            skin: "auto", style: "transparent", scale: 30, layout: "row", notices: true, chat: true, free: false
        })
        property var presets: ["Everything", "Players only", "Players below each other", "Controllers only",
            "Console controller only", "Webcams and voices", "Everything, in glass boxes", "Everything, in dark boxes"]
        property int active: 0
        function set() {}
        function resetPlacement() {}
    }

    // A session: you host the PS5 for Nova, Leo (Xbox controller) and Mia (in a browser, a PS4
    // controller); Nova and Mia have their webcams on (data/cams, people.py), Nova is talking
    readonly property var players: [
        { slot: 0, name: "Alex", you: true, host: true, avatarUrl: chiaki.people + "alex.jpg", controller: 1, voice: true,
          look: "colour", lookColour: "PS5 (galactic purple)", battery: 90, inControl: true, canControl: true },
        { slot: 1, name: "Nova", avatarUrl: chiaki.people + "nova.jpg", controller: 1, camera: true, voice: true, supporter: true,
          look: "colour", lookColour: "PS5 (starlight blue)", battery: 70, inControl: true, canControl: true },
        { slot: 2, name: "Leo", avatarUrl: chiaki.people + "leo.jpg", controller: 2, voice: true,
          look: "colour", lookColour: "PS5 (sterling silver)", battery: 55, inControl: true, canControl: true },
        { slot: 3, name: "Mia", avatarUrl: chiaki.people + "mia.jpg", controller: 4, camera: true, voice: true, web: true,
          look: "colour", lookColour: "PS5 (cosmic red)", battery: 40, inControl: true, canControl: true }
    ].map((p) => {
        // stream-skins: everybody in a skin drawn from the files of APPSHOT_SKINS (providers.cpp)
        const worn = ["kindred", "golden-hour", "blue-hour", "ace-of-hearts"][p.slot];
        const store = typeof appshotSkins !== "undefined" ? appshotSkins[worn] || "" : "";
        return page === "stream-skins" && store ? Object.assign({}, p, { look: "skin", skin: store, lookColour: "" }) : p;
    })
    session: inSession ? demoSession : null
    // the display lies in the stream window's own scene, as with the Vulkan renderer
    hudInline: true
    // upright:<what>:<people>: as many as asked for, the four of them over again
    property int crowd: page.startsWith("upright:") ? Number(page.split(":")[2]) || 4 : 4
    readonly property var uprightPlayers: Array.from({ length: crowd }, (_, i) => Object.assign({}, players[i % 4],
        { slot: i, name: i < 4 ? players[i].name : ["Sam", "Ravi", "Lena", "Jo", "Kim", "Toni", "Robin", "Alexandra", "Noa", "Luca", "Charlie", "Max", "Finn"][i - 4],
          you: i === 0, host: i === 0 }))
    readonly property var demoSession: SessionBase {
        connected: true
        // Emotes: the free pack only (Neon Nights shows as a pack to try)
        coplayEmoteWheel: ({ shown: false, pack: "free", lit: -1, litAt: 0, holdName: "Create", padKind: "ps" })
        function coplayEmotePacks() { return ["free"]; }
        // The host plays its own music to the room (the music player's pictures: data/covers)
        coplayMusicShared: !chiaki.gcEvening && !chiaki.alone
        coplayMusicFiles: true
        coplayMusicTitle: "Nightdrive"
        coplayMusicMayPlay: true
        coplayMusicNow: chiaki.gcEvening ? ({}) : ({ kind: 2, playing: true, mine: true, title: "Nightdrive", artist: "Neon Harbor", album: "Late Signals",
            cover: chiaki.covers + "late-signals.png", positionMs: 84000, at: chiaki.now, durationMs: 243000, index: 3, count: 12 })
        coplayMusicCurrent: 2
        coplayMusicMayChoose: true
        coplayMusicJam: chiaki.gcEvening ? "" : "https://spotify.link/demo"
        coplayMusicUpNext: coplayMusicTracks.slice(3).map((t, i) => Object.assign({ index: i + 3 }, t))
        coplayMusicRepeat: 1
        coplayMusicTracks: [
            { title: "Harbor Lights", artist: "Neon Harbor", album: "Late Signals", durationMs: 212000, cover: chiaki.covers + "late-signals.png" },
            { title: "Static Bloom", artist: "Neon Harbor", album: "Late Signals", durationMs: 198000, cover: chiaki.covers + "late-signals.png" },
            { title: "Nightdrive", artist: "Neon Harbor", album: "Late Signals", durationMs: 243000, cover: chiaki.covers + "late-signals.png" },
            { title: "Afterglow Avenue", artist: "Neon Harbor", album: "Late Signals", durationMs: 227000, cover: chiaki.covers + "late-signals.png" },
            { title: "Velvet Static", artist: "Mira Vale", album: "Velvet Static", durationMs: 254000, cover: chiaki.covers + "velvet-static.png" },
            { title: "Low Tide Choir", artist: "Mira Vale", album: "Velvet Static", durationMs: 189000, cover: chiaki.covers + "velvet-static.png" },
            { title: "Polar Bloom", artist: "Aurel North", album: "Polar Bloom", durationMs: 301000, cover: chiaki.covers + "polar-bloom.png" },
            { title: "Glass Meridian", artist: "Aurel North", album: "Polar Bloom", durationMs: 266000, cover: chiaki.covers + "polar-bloom.png" },
            { title: "Somewhere Warm", artist: "Aurel North", album: "Polar Bloom", durationMs: 241000, cover: chiaki.covers + "polar-bloom.png" },
            { title: "Northern Static", artist: "Aurel North", album: "Polar Bloom", durationMs: 205000, cover: chiaki.covers + "polar-bloom.png" },
            { title: "Last Train Home", artist: "Neon Harbor", album: "Late Signals", durationMs: 233000, cover: chiaki.covers + "late-signals.png" },
            { title: "Untitled demo 4", artist: "", album: "", durationMs: 96000, cover: "" }
        ]
        ps5: !chiaki.gcEvening
        gameComputer: chiaki.gcEvening
        gameComputerName: chiaki.gcEvening ? "Steam Machine" : ""
        gameComputerKind: chiaki.gcEvening ? "steammachine" : ""
        gameComputerMode: chiaki.gcEvening ? 1 : 0
        gameComputerDesktop: chiaki.gcEvening
        gameComputerCanLaunch: chiaki.gcEvening
        gameComputerCanPower: chiaki.gcEvening
        gameComputerWakes: chiaki.gcEvening
        coplayDesktopPossible: chiaki.gcEvening
        coplayFriendsDesktop: chiaki.gcEvening
        coplayActive: true
        coplayHosting: true
        // the stream-turns picture: one at a time, taking turns on a ten-minute clock, Nova's turn
        coplayMixMode: chiaki.turns ? 1 : 0
        coplayControl: chiaki.turns ? ({
            has: true, policy: 2, holder: 1, next: 2, turnMs: 600000, leftMs: 437000, at: chiaki.now,
            paused: false, mayPass: true, skipAbsent: true, noSystemButtons: true, order: [0, 1, 2, 3],
            you: 0, hostTakesTurns: true
        }) : ({})
        coplayMaxGuests: 3
        coplayVoiceOn: true
        coplayCameraOn: false
        coplayPublic: !chiaki.alone
        coplayReachText: "Friends over the internet can join without a forwarded port, through the meeting point."
        coplayReachGood: chiaki.page !== "stream-unreached"
        coplayHadFriend: !chiaki.alone
        coplayUnreached: chiaki.page === "stream-unreached" ? 1 : 0
        // as coplay/src/reachhelp.cpp says it
        coplayHelpSteps: [{ title: "Are they on mobile data?", text: "Home Wi-Fi usually works." },
            { title: "Open two ports on your router", text: "UDP 9410 and 9411 to this computer. Your router did not do it by itself." },
            { title: "Share through a relay", text: "Then everybody gets in, whatever the routers do. The project's is for supporters." }]
        coplayRoomTitle: chiaki.gcEvening ? "Co-op night" : "Late night boss practice"
        coplayTalking: ({ "1": true })
        coplayCamSerial: 1
        coplayPlayers: chiaki.alone ? [chiaki.players[0]] : chiaki.page.startsWith("upright:") ? chiaki.uprightPlayers : chiaki.players
        nickname: chiaki.gcEvening ? "Steam Machine" : "PS5 Living Room"
        host: chiaki.gcEvening ? "192.168.1.34" : "192.168.1.20"
        measuredBitrate: chiaki.gcEvening ? 38.4 : 15.2
        coplayInvite: chiaki.settings.coplayInvite
        coplayInviteLan: chiaki.settings.coplayInviteLan
        coplayInviteWeb: chiaki.settings.coplayInviteWeb
        coplayInvitePublic: chiaki.settings.coplayInvitePublic
        coplayRoomCode: chiaki.settings.coplayRoomCode
        // the room's chat: a few lines from the evening
        coplayChat: {
            const t0 = chiaki.evening - 9 * 60000;
            const line = (seq, slot, name, text, min) => ({
                key: "m" + seq, seq: seq, slot: slot, name: name, you: slot === 0, host: slot === 0,
                text: text, html: text, reply: 0, mentionsMe: text.indexOf("@Alex") >= 0, time: t0 + min * 60000,
                history: false, pending: false, failed: false
            });
            return [
                line(1, 1, "Nova", "ready when you are 🎮", 0),
                line(2, 2, "Leo", "my Xbox controller just works on your PS5, what is this magic", 1),
                line(3, 0, "Alex", "Boss is behind the tower. Mia, can you take the map?", 3),
                line(4, 3, "Mia", "on it! I'm in the browser on my tablet 😄", 4),
                line(5, 1, "Nova", "@Alex jump on three", 7)
            ];
        }
        coplayChatMarks: ({
            reactions: { "2": [{ emoji: "😂", slots: [0, 1], mine: true }], "4": [{ emoji: "🔥", slots: [0, 2], mine: true }] },
            read: { "1": 5, "2": 5, "3": 4 }
        })
        function coplayOwnPlayer() { return chiaki.players[0]; }
        function coplayStreamPlayers() { return coplayPlayers; }
        // a moment of play: Alex runs with the left stick and holds R2, Nova jumps (Cross),
        // Leo looks around, Mia opens the map (Triangle); the console gets all of it
        function coplayPadStates() {
            return ({
                "0": { b: 0, r2: 210, lx: 21000, ly: -9000 },
                "1": { b: 1 },
                "2": { b: 0, rx: -16000, ry: 4000 },
                "3": { b: 8 },
                "combined": { b: 9, r2: 210, lx: 21000, ly: -9000, rx: -16000, ry: 4000 }
            });
        }
    }
    property var updater: QtObject { property bool possible: true }
    // The premium emote packs' pictures, from their private sources (promo/emotes/packs, not in the
    // repository) where this checkout has them; none otherwise, as the app before its packs arrive
    emotes: QtObject {
        readonly property int revision: 0
        readonly property url art: Qt.resolvedUrl("../../../../../../promo/emotes/packs/")
        // Kindred (earned, approved 2026-12-14) is kept in promo/kindred until its signed file is made
        readonly property url drafts: Qt.resolvedUrl("../../../../../../promo/kindred/packs/")
        // The looks' packs (promo/sets/<look>/emotes, the look sets' sources) for any pack not of the eight
        readonly property url sets: Qt.resolvedUrl("../../../../../../promo/sets/")
        readonly property var own: ["neon", "pixel", "comic", "critters", "space", "snacks", "quest"]
        function picture(pack, emote) {
            if (pack === "kindred")
                return drafts + pack + "/" + emote + ".svg";
            return own.indexOf(pack) >= 0 ? art + pack + "/" + emote + ".svg" : sets + pack + "/emotes/" + emote + ".svg";
        }
        function shop(pack) { return "https://ko-fi.com/crypto90/shop" }
        function want(pack) {}
    }
    // The premium entrances' drawings, from their private sources (promo/entrances/art, not in the repository)
    // where this checkout has them, as the app has them once their files are here
    entrances: QtObject {
        readonly property int revision: 0
        readonly property url art: Qt.resolvedUrl("../../../../../../promo/entrances/art/")
        function picture(entrance, piece) { return art + entrance + "/" + piece + ".svg" }
        function ready(entrance) { return true }
        function shop(entrance) { return "https://ko-fi.com/crypto90/shop" }
        function font(entrance) { return "" }
        function want(entrance) {}
        function refresh() {}
    }
    // Your game night (gamenight.h): nothing is counted here; gamenight.qml gives the picker its evening
    clips: ClipsBase {
        wanted: true
        seconds: 30
        lengths: [15, 30, 60, 120]
        function words(seconds) { return seconds === 120 ? "2 minutes" : seconds + " seconds" }
    }
    gameNight: QtObject {
        property bool running: false
        function start() {}
        function finish() { return ({}); }
        function discard() {}
        function copyPicture(image) { return false; }
    }
    property var thisComputer: QtObject {
        property bool showHint: false
        property bool busy: false
    }

    // Not live and Twitch not signed in (the menu's Go live as anyone sees it first); on the
    // stream-twitch picture live on Twitch for two hours, with the Twitch elements on the game
    readonly property bool onAir: page === "stream-twitch" || page === "stream-live"
        // upright.qml with chat=on or chat=big
        || Qt.application.arguments.some((a) => String(a).startsWith("chat="))
    /** stream-live: YouTube is on as well, and TikTok's key of last time does not work any more. */
    readonly property bool deadKey: page === "stream-live"
    /** TikTok before its two steps (tiktok=new), and with a key from another day (tiktok=old). */
    readonly property bool newTikTok: Qt.application.arguments.includes("tiktok=new")
    readonly property bool oldKey: Qt.application.arguments.includes("tiktok=old")
    readonly property bool turns: page === "stream-turns"
    // the stream-gc pictures: Alex plays their Steam Machine from afar (in Game Mode) with Nova, Leo and Mia,
    // with Control the game computer and Friends may control the game computer on
    readonly property bool gcEvening: page.startsWith("stream-gc")
    sources: appshotSources
    streamChat: appshotChat
    // the companion's page: Alex's tablet is in, a phone was let in once; companion=ask: another one asks
    companion: QtObject {
        property bool on: true
        property bool supported: true
        property string problem: ""
        property string link: "https://play.controltogether.com/companion/#an-example"
        property var asking: Qt.application.arguments.includes("companion=ask") ? ({ peer: "1", name: "Nova’s phone", kind: "phone", number: "47", another: false }) : ({})
        property int here: 1
        property var devices: [
            { id: "a", name: "Alex’s tablet", kind: "tablet", rights: 3, here: true },
            { id: "b", name: "Old phone", kind: "phone", rights: 2, here: false }
        ]
        function pairing(on) { }
        function allow(peer, rights) { asking = ({}); }
        function deny(peer) { asking = ({}); }
        function setRights(id, rights) { }
        function rename(id, name) { }
        function forget(id) { }
    }
    companionPictures: QtObject {
        property bool scenesWanted: false
        function takeScene(id, image) { }
    }
    // any link's code: the picture of one that leads to an example
    function qrRows(url) {
        return "111111100100010000110111001111111 100000101101101111101000001000001 101110100111001110011100001011101 101110101101011001010000101011101 101110100010101010110001001011101 100000101010001110100010101000001 111111101010101010101010101111111 000000000000100010011100100000000 111110111110111001010011110101010 000100001100010011111101001000111 101100100101100101001000111011010 101100010111000000111110001010100 000000111101011111110010010111000 000100000010100011111001011000011 001001111010001100001010010010010 110111001110101010000110000100100 001011100010110101010010110110010 000011011000010010111001011001011 101100101111101110000110000111010 100010000001001110011111001010100 100001100001101001010000110110010 100100001110101001011001001101011 100101101010010110101010011001010 100011000000000110100111011111100 100100101110101101000011111111001 000000001000000010111100100010101 111111101110001100100001101010110 100000100100001110000111100011101 101110101011101001001010111110010 101110101010000011111000110011000 101110101000100100001011101000110 100000101000001100001111011001100 111111101000101111010011100100010".split(" ");
    }
    live: LiveBase {
        state: chiaki.onAir ? "live" : "off"
        live: chiaki.onAir
        knowsUpright: true
        // where Alex streams: Twitch, wide, and TikTok, upright; a YouTube switched off
        readonly property var all: [
            { id: "twitch", service: "twitch", name: "Twitch", on: true, shape: "wide", server: "", keySaved: true, keyAt: 1766000000000, missing: "" },
            { id: "tiktok", service: "tiktok", name: "TikTok", on: true, shape: "upright", server: chiaki.newTikTok ? "" : "rtmps://push.example.com/live", keySaved: !chiaki.newTikTok, keyAt: Date.now() - (chiaki.oldKey ? 50 : 2) * 3600 * 1000, missing: chiaki.newTikTok ? "Needs its stream URL" : "" },
            { id: "youtube", service: "youtube", name: "YouTube", on: chiaki.deadKey, shape: "wide", server: "rtmps://a.rtmps.youtube.com/live2", keySaved: chiaki.deadKey, keyAt: 0, missing: chiaki.deadKey ? "" : "Needs its stream key" }
        ]
        places: all
        where: "Twitch and TikTok"
        wide: true
        upright: true
        upload: 10320
        placeStates: chiaki.onAir ? ({ twitch: { state: "live", error: "", kbps: 6160, seconds: 8045, dropped: 0, reconnects: 0 },
                                       youtube: { state: "live", error: "", kbps: 6160, seconds: 8044, dropped: 0, reconnects: 0 },
                                       tiktok: chiaki.deadKey ? { state: "failed", error: "It did not take the stream key. Paste the new one.", kbps: 0, seconds: 0, dropped: 0, reconnects: 0 }
                                                              : { state: "live", error: "", kbps: 4160, seconds: 7980, dropped: 0, reconnects: 0 } }) : ({})
        keyStore: "the macOS keychain"
        streamSize: Qt.size(1920, 1080)
        uprightSize: Qt.size(1080, 1920)
        defaultKbps: 6000
        uprightDefaultKbps: 4000
        stats: chiaki.onAir ? ({ kbps: 6000, frames: 480300, dropped: 0, seconds: 8045, reconnects: 0, encoder: "VideoToolbox" }) : ({})
        // livecontroller.cpp's values, at 1080p and 60 frames a second
        readonly property string layout: chiaki.page.startsWith("upright:") ? (chiaki.page.split(":")[3] || "friends") : "friends"
        values: ({ quality: "1080p60", video_kbps: 0, voices: true, upright_quality: "1080p30", upright_kbps: 0,
                   upright_layout: layout, upright_webcams: true, upright_controllers: true, upright_queue: true,
                   upright_clear: true, upright_x: 50, upright_y: 50, upright_zoom: 100,
                   // on the Twitch picture the display stays off the stream, whose own copy would stand in front
                   overlays: !chiaki.onAir,
                   own_mic: true, game_level: 100, voices_level: 80, mic_level: 100, leave_me_out: false })
    }
    // the game itself is on air, no stream scene; on the scene pictures (scene.qml) the data
    // LiveScenes (gui/src/livescenes.cpp) builds for this room: Alex hosts a public room that
    // browsers may join, with Nova, Leo and Mia, live on twitch.tv/alex_plays
    scenes: ScenesBase {
        current: "game"
        shown: "game"
        data: chiaki.page.startsWith("scene:") || chiaki.page.startsWith("upright:") ? chiaki.sceneData : ({})
    }
    readonly property var sceneData: {
        const who = (slot, name, extra) => Object.assign({ slot: slot, name: name, initial: name[0], host: slot === 0,
            you: slot === 0, live: false, voice: true, muted: false, talking: false, camera: false,
            avatarUrl: chiaki.players[slot].avatarUrl, camUrl: "" }, extra || {});
        return {
            players: [who(0, "Alex"), who(1, "Nova", { talking: true, camera: true, camUrl: "image://coplaycam/1/1" }),
                      who(2, "Leo"), who(3, "Mia", { camera: true, camUrl: "image://coplaycam/3/1" })],
            playerCount: 4, maxPlayers: 5, freePlaces: 1, inVoice: 4, hostName: "Alex", ownName: "Alex",
            game: "Hollow Crown", roomTitle: "Late night boss practice", "public": true, browsers: true,
            mixText: "Everybody plays together", policyText: "Ask to join", joinLink: false, joinMode: "web",
            steps: ["Open the link below in Chrome, Edge, Firefox or Safari.",
                    "Pick “Late night boss practice” under Public rooms.",
                    "Connect a controller and knock – Alex lets you in."],
            joinUrl: "https://play.controltogether.com/", joinShown: "play.controltogether.com",
            qrRows: typeof appshotQrRows !== "undefined" ? appshotQrRows : [], showBrand: true,
            countdown: "04:12", countdownDone: false, progress: 0.16, breakMinutes: 5,
            togetherText: "2 h 14 min", seenNames: ["Alex", "Nova", "Leo", "Mia"], seenCount: 4,
            connection: [{ what: "Console", state: "Reconnecting…", tone: "wait" },
                         { what: "Voice chat", state: "Connected", tone: "good" },
                         { what: "Players", state: "4 in the room", tone: "good" }],
            channelLine: "twitch.tv/alex_plays", nextLine: "Next stream: Friday, 8 pm",
            // the scenes' texts as they come (LiveScenes' defaults), their placeholders filled in
            texts: {
                starting_title: "Starting soon", starting_line: "Tonight: Hollow Crown",
                lobby_title: "Just chatting", lobby_line: "Hosted by Alex",
                brb_title: "Be right back", brb_line: "Alex is away for a moment. The others are still in the room.",
                play_title: "Want to play with us?",
                play_line: "No download, no PlayStation, no account. Your own controller plays along.",
                difficulties_title: "Hang tight",
                difficulties_line: "We lost the picture for a moment. The app is reconnecting by itself.",
                difficulties_footer: "Chat is still open – say hi while we wait.",
                ending_title: "Thanks for watching!"
            },
            hasGamePicture: true, gamePicture: Qt.resolvedUrl("../../../../data/game/tower.jpg")
        };
    }
    twitch: TwitchBase {
        state: chiaki.onAir ? "logged_in" : "logged_out"
        login: chiaki.onAir ? "alex_plays" : ""
        channelLive: chiaki.onAir
    }
    alerts: AlertsBase {
        kinds: [{ id: "follow", name: qsTr("Follows"), what: qsTr("Somebody follows your channel.") },
                { id: "sub", name: qsTr("Subscriptions"), what: qsTr("A new subscriber, or a gifted sub arrives.") },
                { id: "raid", name: qsTr("Raids"), what: qsTr("Another channel raids yours."), hasMin: true, minKey: "raid_min", minName: qsTr("From this many viewers") }]
        values: ({ on_screen: false, sound_on: true, sound_volume: 80, chat_sound: true, chat_volume: 60, hold_scenes: true, blocked: "", raid_min: 5,
                   follow_on: true, follow_volume: 80, follow_seconds: 6, follow_where: "wide", sub_on: true, sub_volume: 80, sub_seconds: 8,
                   sub_where: "both", raid_on: true, raid_volume: 80, raid_seconds: 8, raid_where: "wide" })
    }
    twitchElements: TwitchElementsBase {
        active: chiaki.onAir
        // only on the Twitch picture: the others show the display alone, also while arranging
        values: Twitch.values((id, on) => chiaki.onAir && on)
        // chat=big: one message shown big, as the streamer does it in the chat's window
        data: chiaki.onAir ? Object.assign(Twitch.data(chiaki.now), { chat_signs: true, chat_live: true,
            chat_big: Qt.application.arguments.includes("chat=big") ? { key: "b1", from: "tiktok", kind: "say", name: "Mina", text: "greetings from the train, one more round please" } : ({}) }) : ({})
    }
    viewerActions: ViewerActionsBase {}
    keyMouse: KeyMouseBase {}
    // Controller skins (Settings › Controller skins): Cosmic Red on the PS5, white on the Xbox, the
    // PS4 following; Demo plays on the stage
    skins: SkinsBase {
        // Alex's controller as friends see it: the purple DualSense of the session pictures
        ownPad: ({ kind: "colour", colour: "PS5 (galactic purple)", own: "", shape: "ds" })
        // settings:skins:elite: the Xbox Elite Series 2 on the stage, one of the free colours since 1.0.0
        readonly property bool elite: chiaki.page === "settings:skins:elite"
        colours: colourNames
        readonly property var colourNames: ["PS5", "PS5 (30th anniversary)", "PS5 (black)", "PS5 (chroma indigo)", "PS5 (chroma pearl)", "PS5 (chroma teal)",
            "PS5 (cobalt blue)", "PS5 (cosmic red)", "PS5 (galactic purple)", "PS5 (gray camouflage)", "PS5 (nova pink)",
            "PS5 (starlight blue)", "PS5 (sterling silver)", "PS5 (volcanic red)"]
        shape: elite ? "xb" : ""
        mine: elite ? "colour:Xbox (elite series 2)" : "colour:PS5 (cosmic red)"
        colourDs: "PS5 (cosmic red)"
        colourXb: elite ? "Xbox (elite series 2)" : "Xbox (white)"
        shown: elite ? ({ kind: "colour", colour: "PS5 (cosmic red)", colourDs4: "", colourXb: "Xbox (elite series 2)" })
                     : ({ kind: "colour", colour: "PS5 (cosmic red)", colourDs4: "", colourXb: "Xbox (white)" })
        demo: true
        // settings:skins:sets (and gift:…): the project's skins drawn from real skin files
        // (APPSHOT_SKINS, providers.cpp), the matching ones in their sets; Night Drive is one's own
        readonly property bool drawn: chiaki.page.startsWith("settings:skins:sets") || chiaki.page.startsWith("gift")
        readonly property var setNames: ({
            "perfect-fit": { setName: "Perfect Fit", setOf: 2, setKofi: "", setAbout: "Two skies cut as one jigsaw: Golden Hour and Blue Hour, each with a piece of the other's sky." },
            "four-of-a-kind": { setName: "Four of a Kind", setOf: 4, setKofi: "", setAbout: "The four aces of a four-colour deck: hearts, diamonds, clubs and spades." }
        })
        readonly property var drawnList: [
            ["night-drive", "Night Drive", "look", "", "neon-night", "Neon Night"], ["ember-glow", "Ember Glow", "look", "", "ember", "Ember"],
            ["frost-fern", "Frost Fern", "look", "", "hoarfrost", "Hoarfrost"], ["sugar-glaze", "Sugar Glaze", "look", "", "gingerbread", "Gingerbread"],
            ["harbour-light", "Harbour Light", "look", "", "lighthouse", "Lighthouse"],
            ["kindred", "Kindred", "friends", ""],
            ["golden-hour", "Golden Hour", "matching", "perfect-fit"], ["blue-hour", "Blue Hour", "matching", "perfect-fit"],
            ["ace-of-hearts", "Ace of Hearts", "matching", "four-of-a-kind"], ["ace-of-diamonds", "Ace of Diamonds", "matching", "four-of-a-kind"],
            ["ace-of-clubs", "Ace of Clubs", "matching", "four-of-a-kind"], ["ace-of-spades", "Ace of Spades", "matching", "four-of-a-kind"],
            ["glass-grape", "Glass Grape", "classic", ""], ["eighty-three", "Eighty-Three", "classic", ""], ["walnut", "Walnut", "classic", ""], ["arcade-candy", "Arcade Candy", "classic", ""],
            ["forged-iron", "Forged Iron", "own", ""], ["carbon-racer", "Carbon Racer", "own", ""], ["prism-foil", "Prism Foil", "own", ""], ["pixel-quest", "Pixel Quest", "own", ""]
        ].map((q) => Object.assign({ id: q[0], name: q[1], family: q[2], look: q[4] || "", lookName: q[5] || "", version: 1, kofi: "", lookKofi: "",
                                     owned: q[0] === "night-drive", store: (typeof appshotSkins !== "undefined" && appshotSkins[q[0]]) || "" },
                                   q[3] ? Object.assign({ set: q[3] }, setNames[q[3]]) : {}, q[2] === "friends" ? { earned: true } : {}))
        skins: drawn ? drawnList : []
        function describe(store) {
            return (typeof appshotSkinInfo !== "undefined" && appshotSkinInfo[store]) || ({});
        }
        // Nameplates: Aurora on, three more one's own (settings:skins:plates scrolls down to them)
        plate: "aurora"
        plates: ["aurora", "laurel", "neon", "ember", "frost", "pixel", "galaxy", "sweetheart", "sakura", "deepsea", "thunder", "royal",
            "orbit", "slime", "jungle", "turbo", "rhythm", "jewel", "winter", "kitty", "imp", "angel", "glitch", "sunburst"]
            .map((id) => ({ id: id, owned: ["aurora", "galaxy", "thunder", "kitty"].includes(id) }))
    }

    // Friends: who is around tonight, and the chats with them
    readonly property double now: Date.now()
    // the evening of the pictures: chat and friends' times are around 21:45, whenever they are rendered
    readonly property double evening: {
        const d = new Date();
        d.setHours(21, 47, 0, 0);
        return d.getTime();
    }
    friends: FriendsBase {
        enabled: true
        online: true
        friendCode: "4821 0397 5562"
        myState: "online"
        // Bring your friends: Nova came and played 20 minutes, Leo is on his way
        invite: ({ r: "k7m2p9x4qa", rewarded: false, code: "" })
        bring: ({ brought: [{ fp: "fp-nova", name: "Nova", avatar: chiaki.people + "nova.jpg", minutes: 20, done: true },
            { fp: "fp-leo", name: "Leo", avatar: chiaki.people + "leo.jpg", minutes: 12, done: false }], came: null })
        friends: [
            { fp: "fp-nova", name: "Nova", avatar: chiaki.people + "nova.jpg", state: "online", checked: true, plate: "galaxy",
              activity: "Playing Hollow Crown with Alex", room: null, free: "" },
            { fp: "fp-leo", name: "Leo", avatar: chiaki.people + "leo.jpg", state: "online", checked: true, plate: "sweetheart",
              activity: "", room: { title: "Friday racing", invite: "https://play.controltogether.com/#demo" }, free: "" },
            { fp: "fp-mia", name: "Mia", avatar: chiaki.people + "mia.jpg", state: "web", checked: true,
              activity: "", room: null, free: "" },
            { fp: "fp-ravi", name: "Ravi", avatar: chiaki.people + "ravi.jpg", state: "away", checked: false, plate: "thunder",
              activity: "", room: null, free: "Free after 9" },
            { fp: "fp-sam", name: "Sam", avatar: "", state: "offline", checked: false,
              activity: "", room: null, free: "" }
        ]
        chats: [
            { id: "fp-nova", kind: "friend", title: "Nova", avatar: chiaki.people + "nova.jpg",
              last: "Boss tonight? I'll bring the strategy 😄", at: chiaki.evening - 4 * 60000, unread: 2, mentions: 0, muted: false },
            { id: "g-friday", kind: "group", title: "Friday racing", avatar: "", members: 5, left: false,
              last: "Leo: same track as last week?", at: chiaki.evening - 52 * 60000, unread: 0, mentions: 0, muted: false },
            { id: "fp-ravi", kind: "friend", title: "Ravi", avatar: chiaki.people + "ravi.jpg",
              last: "You: sent you the room link", at: chiaki.evening - 26 * 3600000, unread: 0, mentions: 0, muted: false }
        ]
        unread: 2
        // the messages of a chat, and what was sent (test/qml/tst_chatdrafts.qml)
        property var said: ({})
        property var sent: []
        property var removed: []
        // whom it removed or blocked (test/qml/tst_newinvite.qml)
        property var gone: []
        function unfriend(fp) { gone = gone.concat([["removed", fp]]); }
        function block(fp) { gone = gone.concat([["blocked", fp]]); }
        function removeFromGroup(chat, fp, ban) { removed = [chat, fp, ban]; }
        function messages(chat) { return said[chat] || []; }
        function send(chat, text, answers) { sent = sent.concat([[chat, text, answers]]); }
        function isGroup(id) { return String(id).startsWith("g-"); }
        function group(id) { return ({ name: "Friday racing", members: [], admin: true }); }
    }

    discoveryEnabled: true
    hosts: fresh ? (found ? [{ name: "PS5-482", ps5: true, registered: false, discovered: true, state: "ready", display: true,
          address: "192.168.1.20", mac: "a4:5e:60:c2:11:08", duid: page === "regist:known" ? "demo" : "" }] : []) : [
        { name: "PS5 Living Room", ps5: true, registered: true, discovered: true, state: "standby", display: true,
          address: "192.168.1.20", mac: "a4:5e:60:c2:11:08" },
        { name: "Steam Deck", gameComputer: true, kind: "steamdeck", state: "ready", paired: true, discovered: true,
          registered: true, display: true, system: "SteamOS", version: "0.9.1", address: "192.168.1.34" },
        { name: "PS4 Bedroom", ps5: false, registered: true, discovered: true, state: "ready", display: true,
          app: "Hollow Crown", address: "192.168.1.27", mac: "70:9e:29:41:b3:5c" }
    ]
}
