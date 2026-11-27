import QtQuick
import "../../gui/src/qml/connect" as Connect

// The connecting screen (gui/src/qml/connect/ConnectScene.qml) for filmshot (scripts/intro), with
// the words the stream view gives it. `look=` picks a state: connecting, starting, joining,
// waking, asleep, controller, failed, guestfailed, gc, ps4, screen, quiet (sound off). `deck=1`
// shows a controller's keys, `calm=1` less motion. `story=1` plays connecting, the picture
// starting and the fade into the game (`cover=` the game's picture behind), as a video:
//
//   build/filmshot/filmshot scripts/connect/stage.qml 960 540 shot frame.png 2.4 look=joining
//   build/filmshot/filmshot scripts/connect/stage.qml 960 540 raw 30 0 7 story=1 cover=file:///…/game.png | ffmpeg …
Item {
    id: root
    property real t: 0
    property string look: "connecting"
    property string story: ""
    property string deck: ""
    property string calm: ""
    property string cover: ""

    FontLoader { id: jakarta; source: "qrc:/fonts/PlusJakartaSans.ttf" }

    readonly property bool storyOn: story === "1"
    // Connected at 3.4 s, the first picture at 5.2 s: the scene fades into the game (StreamView)
    readonly property string now: !storyOn ? look : t < 3.4 ? "connecting" : "starting"
    readonly property real fade: !storyOn ? 0 : Math.max(0, Math.min(1, (t - 5.2) / 0.5))
    readonly property real eased: 1 - Math.pow(1 - fade, 3)

    readonly property var menuKeys: deck === "1" ? ["L1", "R1", "Options"] : ["⌘", "O"]
    readonly property var menuHint: [{ keys: root.menuKeys, label: "Stream menu" }]

    // What StreamView gives the scene in each state
    readonly property var looks: ({
        connecting: { mode: "connecting", device: "ps5", title: "Connecting to Wohnzimmer", subtitle: "PS5 · 192.168.178.24",
                      steps: ["Reaching the console", "Starting the picture"], step: 0, hints: menuHint },
        starting: { mode: "starting", device: "ps5", title: "Connecting to Wohnzimmer", subtitle: "PS5 · 192.168.178.24",
                    steps: ["Reaching the console", "Starting the picture"], step: 1, hints: menuHint },
        quiet: { mode: "connecting", device: "ps5", title: "Connecting to Wohnzimmer", subtitle: "PS5 · 192.168.178.24",
                 steps: ["Reaching the console", "Starting the picture"], step: 0, hints: menuHint,
                 note: "Sound is switched off for this computer" },
        ps4: { mode: "connecting", device: "ps4", title: "Connecting to Kinderzimmer", subtitle: "PS4 · 192.168.178.31",
               steps: ["Reaching the console", "Starting the picture"], step: 0,
               hints: [{ keys: root.menuKeys, label: "Stream menu" }, { keys: ["L3", "R3"], label: "Swipe with the D-pad" }] },
        gc: { mode: "connecting", device: "steammachine", title: "Connecting to Steam-Machine", subtitle: "Game computer · Steam Machine",
              steps: ["Reaching the game computer", "Starting the picture"], step: 0, hints: menuHint },
        screen: { mode: "starting", device: "screen", title: "Sharing Elden Ring", subtitle: "This computer · a window",
                  steps: ["Finding the window", "Starting the picture"], step: 1, hints: menuHint },
        joining: { mode: "joining", device: "ps5", title: "Joining Mara’s room", subtitle: "Neon Rally · Friday racing", host: "Mara",
                   steps: ["Mara let you in", "The picture comes"], step: 1, hints: menuHint, cover: true },
        waking: { mode: "waking", device: "ps5", title: "Waking the console…", subtitle: "The room stays while it wakes.",
                  steps: ["Waking it", "Reaching the console", "Starting the picture"], step: 0, hints: menuHint },
        asleep: { mode: "asleep", device: "ps5", title: "The console is asleep",
                  subtitle: "The room stays. To play on, wake the console in the stream menu.", hints: menuHint },
        controller: { mode: "controller", device: "ps5", title: "Controller only",
                      subtitle: "The game is on your TV. This computer sends your controller and feeds the overlays.\nFriends who join still get picture and sound.\nTo get picture and sound back, switch off \"Controller only\" under Play Together before you connect.",
                      hints: menuHint },
        // as QmlBackend's quitWords() says them
        failed: { mode: "failed", device: "ps5", title: "Couldn’t reach Wohnzimmer",
                  subtitle: "It did not answer. Check that it is on or in rest mode, and that Remote Play is allowed on it.",
                  detail: "Details: Ctrl failed to connect", action: "Back to your consoles" },
        guestfailed: { mode: "failed", device: "ps5", title: "The session with Mara ended",
                       subtitle: "The host ended the session.", action: "Back" },
    })
    readonly property var shown: looks[now] || looks.connecting

    Image {
        anchors.fill: parent
        source: root.cover
        fillMode: Image.PreserveAspectCrop
        visible: root.storyOn
    }

    Connect.ConnectScene {
        anchors.fill: parent
        t: root.t
        family: jakarta.font.family
        calm: root.calm === "1"
        opacity: 1 - root.eased
        scale: 1 + 0.035 * root.eased
        mode: root.shown.mode
        device: root.shown.device
        title: root.shown.title
        subtitle: root.shown.subtitle || ""
        detail: root.shown.detail || ""
        steps: root.shown.steps || []
        step: root.shown.step || 0
        hints: root.shown.hints || []
        note: root.shown.note || ""
        hostName: root.shown.host || ""
        action: root.shown.action || ""
        cover: root.shown.cover && !root.storyOn ? root.cover : ""
    }
}
