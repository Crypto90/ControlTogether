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
    readonly property url people: Qt.resolvedUrl("../../../../data/people/")
    readonly property url rooms: Qt.resolvedUrl("../../../../data/rooms/")
    readonly property url covers: Qt.resolvedUrl("../../../../data/covers/")

    settings: SettingsBase {
        coplayName: "Alex"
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
        coplayAvatarUrl: chiaki.people + "alex.jpg"
        introState: "done"
        coplayRoomsOn: true
        fullscreenDoubleClick: true
        // the Host page: a public room, ask to join, four players together, browsers welcome
        // "host:private" shows the Host page of a private session, with its room code
        coplayHostPublic: chiaki.page !== "host:private"
        coplayRoomTitle: "Late night boss practice"
        coplayRoomLanguage: "en"
        coplayLanguages: [["en", "English"], ["de", "Deutsch"], ["fr", "Français"], ["es", "Español"], ["pt", "Português"], ["ja", "日本語"]]
        coplayJoinPolicy: 0
        coplayMaxGuests: 3
        coplayMixMode: 0
        coplayMeetOn: true
        coplayWebSupported: true
        coplayWebGuests: true
        coplayRoomPreview: true
        coplayPort: 9410
        coplayInvite: "psrpt://203.0.113.24:9410/kF2mP8vQx1LzR7tYw3cN5A"
        coplayInviteLan: "psrpt://192.168.1.12:9410/kF2mP8vQx1LzR7tYw3cN5A"
        coplayInviteIPv6: "psrpt://[2001:db8::24]:9410/kF2mP8vQx1LzR7tYw3cN5A"
        coplayInviteWeb: "https://play.controltogether.com/#kF2mP8vQx1LzR7tYw3cN5A?n=Alex"
        coplayInvitePublic: "psrpt://203.0.113.24:9410/Rm4tQ9wZ2bN7xK1pV6sH8D"
        coplayRoomCode: "4721 0386 5590"
        function stringForStreamMenuShortcut() { return "⌘O"; }
        overlaySkins: ["PS5", "PS5 (30th anniversary)", "PS5 (black)", "PS5 (chroma indigo)", "PS5 (chroma pearl)", "PS5 (chroma teal)",
                       "PS5 (cobalt blue)", "PS5 (cosmic red)", "PS5 (galactic purple)", "PS5 (gray camouflage)", "PS5 (nova pink)",
                       "PS5 (starlight blue)", "PS5 (sterling silver)", "PS5 (volcanic red)", "PS4", "PS4 (blue)", "PS4 (crystal)",
                       "PS4 (dracula)", "PS4 (electric purple)", "PS4 (gold)", "PS4 (green camouflage)", "PS4 (midnight blue)", "PS4 (red)",
                       "PS4 (rose gold)", "PS4 (silver)", "PS4 (steel black)", "PS4 (sunset orange)", "PS4 (titanium blue)", "PS4 (white)",
                       "Xbox", "Xbox (arctic camo)", "Xbox (astral purple)", "Xbox (blue)", "Xbox (deep pink)", "Xbox (dracula)",
                       "Xbox (electric volt)", "Xbox (elite core blue)", "Xbox (elite core red)", "Xbox (elite core white)",
                       "Xbox (elite series 2)", "Xbox (mineral camo)", "Xbox (pulse red)", "Xbox (shock blue)", "Xbox (stellar shift)",
                       "Xbox (velocity green)", "Xbox (white)"]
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
        function grabInput() {}
        function releaseInput() {}
    }
    // Which picture this is: page=… of render.sh, as the stage gets it
    readonly property string page: {
        const arg = Qt.application.arguments.find((a) => String(a).startsWith("page="));
        return arg ? String(arg).slice(5) : "start";
    }
    readonly property bool inSession: page.startsWith("stream")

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
    ]
    session: inSession ? demoSession : null
    // the display lies in the stream window's own scene, as with the Vulkan renderer
    hudInline: true
    readonly property var demoSession: SessionBase {
        connected: true
        // The host plays its own music to the room (the music player's pictures: data/covers)
        coplayMusicShared: true
        coplayMusicFiles: true
        coplayMusicTitle: "Nightdrive"
        coplayMusicMayPlay: true
        coplayMusicNow: ({ kind: 2, playing: true, mine: true, title: "Nightdrive", artist: "Neon Harbor", album: "Late Signals",
            cover: chiaki.covers + "late-signals.png", positionMs: 84000, at: chiaki.now, durationMs: 243000, index: 3, count: 12 })
        coplayMusicCurrent: 2
        coplayMusicMayChoose: true
        coplayMusicJam: "https://spotify.link/demo"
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
        ps5: true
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
        coplayPublic: true
        coplayRoomTitle: "Late night boss practice"
        coplayTalking: ({ "1": true })
        coplayCamSerial: 1
        coplayPlayers: chiaki.players
        nickname: "PS5 Living Room"
        host: "192.168.1.20"
        measuredBitrate: 15.2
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
    property var thisComputer: QtObject {
        property bool showHint: false
        property bool busy: false
    }

    // Not live and Twitch not signed in (the menu's Go live as anyone sees it first); on the
    // stream-twitch picture live on Twitch for two hours, with the Twitch elements on the game
    readonly property bool onAir: page === "stream-twitch"
    readonly property bool turns: page === "stream-turns"
    live: LiveBase {
        state: chiaki.onAir ? "live" : "off"
        live: chiaki.onAir
        server: "Twitch"
        keySaved: true
        keyStore: "the macOS keychain"
        defaultKbps: 6000
        stats: chiaki.onAir ? ({ kbps: 6000, frames: 480300, dropped: 0, seconds: 8045, reconnects: 0, encoder: "VideoToolbox" }) : ({})
        // livecontroller.cpp's values, at 1080p and 60 frames a second
        values: ({ service: "twitch", server: "", quality: "1080p60", video_kbps: 6000, voices: true,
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
        data: chiaki.page.startsWith("scene:") ? chiaki.sceneData : ({})
    }
    readonly property var sceneData: {
        const who = (slot, name, extra) => Object.assign({ slot: slot, name: name, initial: name[0], host: slot === 0,
            you: slot === 0, live: false, voice: true, muted: false, talking: false, camera: false,
            avatarUrl: chiaki.players[slot].avatarUrl, camUrl: "" }, extra || {});
        return {
            players: [who(0, "Alex"), who(1, "Nova", { talking: true, camera: true, camUrl: "image://coplaycam/1/1" }),
                      who(2, "Leo"), who(3, "Mia", { camera: true, camUrl: "image://coplaycam/3/1" })],
            playerCount: 4, maxPlayers: 5, freePlaces: 1, inVoice: 4, hostName: "Alex", ownName: "Alex",
            game: "Hollow Crown", roomTitle: "Late night boss practice", public: true, browsers: true,
            mixText: "Everybody plays together", policyText: "Ask to join", joinLink: false, joinMode: "web",
            steps: ["Open the link below in Chrome, Edge, Firefox or Safari.",
                    "Pick “Late night boss practice” under Public rooms.",
                    "Plug in a controller and knock – Alex lets you in."],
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
    alerts: AlertsBase {}
    twitchElements: TwitchElementsBase {
        active: chiaki.onAir
        // only on the Twitch picture: the others show the display alone, also while arranging
        values: Twitch.values((id, on) => chiaki.onAir && on)
        data: chiaki.onAir ? Twitch.data(chiaki.now) : ({})
    }
    viewerActions: ViewerActionsBase {}
    keyMouse: KeyMouseBase {}
    // Controller skins (Settings › Controller skins): Cosmic Red on the PS5, white on the Xbox, the
    // PS4 following; Demo plays on the stage
    skins: SkinsBase {
        colours: ["PS5", "PS5 (30th anniversary)", "PS5 (black)", "PS5 (chroma indigo)", "PS5 (chroma pearl)", "PS5 (chroma teal)",
            "PS5 (cobalt blue)", "PS5 (cosmic red)", "PS5 (galactic purple)", "PS5 (gray camouflage)", "PS5 (nova pink)",
            "PS5 (starlight blue)", "PS5 (sterling silver)", "PS5 (volcanic red)"]
        mine: "colour:PS5 (cosmic red)"
        colourDs: "PS5 (cosmic red)"
        colourXb: "Xbox (white)"
        shown: ({ kind: "colour", colour: "PS5 (cosmic red)", colourDs4: "", colourXb: "Xbox (white)" })
        demo: true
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
        friends: [
            { fp: "fp-nova", name: "Nova", avatar: chiaki.people + "nova.jpg", state: "online", checked: true,
              activity: "Playing Hollow Crown with Alex", room: null, free: "" },
            { fp: "fp-leo", name: "Leo", avatar: chiaki.people + "leo.jpg", state: "online", checked: true,
              activity: "", room: { title: "Friday racing", invite: "https://play.controltogether.com/#demo" }, free: "" },
            { fp: "fp-mia", name: "Mia", avatar: chiaki.people + "mia.jpg", state: "web", checked: true,
              activity: "", room: null, free: "" },
            { fp: "fp-ravi", name: "Ravi", avatar: chiaki.people + "ravi.jpg", state: "away", checked: false,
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
        function isGroup(id) { return String(id).startsWith("g-"); }
        function group(id) { return ({ name: "Friday racing", members: [], admin: true }); }
    }

    discoveryEnabled: true
    hosts: [
        { name: "PS5 Living Room", ps5: true, registered: true, discovered: true, state: "standby", display: true,
          address: "192.168.1.20", mac: "a4:5e:60:c2:11:08" },
        { name: "Steam Deck", gameComputer: true, kind: "steamdeck", state: "ready", paired: true, discovered: true,
          registered: true, display: true, system: "SteamOS", version: "0.9.1", address: "192.168.1.34" },
        { name: "PS4 Bedroom", ps5: false, registered: true, discovered: true, state: "ready", display: true,
          app: "Hollow Crown", address: "192.168.1.27", mac: "70:9e:29:41:b3:5c" }
    ]
}
