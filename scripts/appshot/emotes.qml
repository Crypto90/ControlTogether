import QtQuick
import org.streetpea.chiaking
import "../../gui/src/qml" as App
import "../../gui/src/qml/controls" as C
import "../../gui/src/qml/controls/emotemotion.js" as Motion

// The emotes of a session (gui/src/qml/controls/EmoteView.qml, moved by web/js/emotemotion.js):
//   part=board pack=free   every emote of a pack at seven moments of its motion, one row each
//   part=reel packs=a,b    a function of t: the emotes of those packs one after another over the game
//                          picture, as the stream view shows them (for a film with their sounds)
//   part=menu-<pack>       the stream menu's picker on that pack, an emote being tried (menu-more: More packs)
//   sets=a,b               the looks' packs that come as data (promo/sets/<look>/pack.json and emotes/, private;
//                          QML_XHR_ALLOW_FILE_READ=1 lets it read them), to be named in pack= and packs=; an
//                          emote whose motion is recorded (promo/motion/tracks/looks.json, private, as its signed
//                          file carries it) moves by its recording
//   FILMSHOT_SETTLE=300 QML_IMPORT_PATH=$PWD/scripts/appshot/qml:$PWD/gui/src/qml build/appshot/appshot \
//     scripts/appshot/emotes.qml 1180 1200 shot out.png 0 part=board pack=free
Item {
    id: stage
    property real t: 0
    property string part: "board"
    property string pack: "free"
    /** The packs the reel goes through, in turn. */
    property string packs: "free,neon"
    /** The reel's label of what it shows ("none": without, as for a shop's pictures). */
    property string caption: "mockup"
    /** The stand-in's page (Chiaki.page reads it from the arguments): "stream" for the reel. */
    property string page: ""

    /** The looks' packs as data: their pack.json, read from the private sources. */
    property string sets: ""
    readonly property var setData: {
        const out = [];
        let recorded = {};
        if (sets) {
            const t = new XMLHttpRequest();
            t.open("GET", Qt.resolvedUrl("../../promo/motion/tracks/looks.json"), false);
            t.send();
            try {
                recorded = JSON.parse(t.responseText) || {};
            } catch (e) {
                recorded = {};
            }
        }
        for (const id of sets.split(",").filter((s) => !!s)) {
            const r = new XMLHttpRequest();
            r.open("GET", Qt.resolvedUrl("../../promo/sets/" + id + "/pack.json"), false);
            r.send();
            try {
                const pack = JSON.parse(r.responseText);
                for (const e of pack.emotes || []) {
                    const track = recorded[id] && recorded[id][e.id];
                    if (track) {
                        e.track = track;
                        delete e.motion;
                        delete e.recolor;
                    }
                }
                out.push(pack);
            } catch (e) {
                console.warn("emotes.qml: no pack.json for", id);
            }
        }
        return out;
    }
    readonly property var known: Motion.setPackData(setData)
    readonly property var packInfo: (known, Motion.packOf(stage.pack))
    readonly property var moments: [0.06, 0.16, 0.26, 0.42, 0.7, 1.0, 1.4]

    Image {
        anchors.fill: parent
        fillMode: Image.PreserveAspectCrop
        source: "data/game/tower.jpg"
    }
    Rectangle {
        anchors.fill: parent
        color: Qt.rgba(10 / 255, 8 / 255, 24 / 255, stage.part === "board" ? 0.55 : 0)
    }

    // ---------------------------------------------------------------- reel
    Loader {
        id: app
        anchors.fill: parent
        active: stage.part === "reel" || stage.part === "wheel" || stage.part.startsWith("menu") || stage.part.startsWith("hud")
        sourceComponent: App.Main {}
    }

    /** Who sends what when (seconds), in turn by the evening's players (Alex, Nova, Leo, Mia): each
     *  pack's eight 1.3 s apart, a pause between packs (the same times scripts reading it use). */
    readonly property real step: 1.3
    readonly property real packSeconds: 7 * step + 2.1
    readonly property var reelPacks: (known, packs.split(",").map((id) => Motion.packOf(id)).filter((p) => !!p))
    readonly property var script: {
        const out = [];
        reelPacks.forEach((p, k) => p.emotes.forEach((e, i) => out.push({
            at: 0.6 + k * packSeconds + i * step, slot: (i + 1 + k * 2) % 4, pack: p.id, emote: e.id
        })));
        return out;
    }
    readonly property var lanes: [0.36, 0.62, 0.48, 0.7, 0.3, 0.56, 0.42, 0.66]
    readonly property var names: ["Alex", "Nova", "Leo", "Mia"]
    /** Where each player's picture is on the HUD, found once the stream view stands. */
    property var avatars: []

    function walk(o, test, out) {
        if (!o)
            return;
        if (test(o))
            out.push(o);
        const kids = o.data;
        if (kids && typeof kids.length === "number" && typeof kids !== "string")
            for (let i = 0; i < kids.length; ++i)
                walk(kids[i], test, out);
    }
    Timer {
        running: stage.part === "reel"
        interval: 700
        onTriggered: {
            const huds = [];
            stage.walk(app.item, (o) => String(o).startsWith("StreamHud_QMLTYPE"), huds);
            const found = [];
            if (huds.length > 0)
                stage.walk(huds[0], (o) => String(o).startsWith("Avatar_QMLTYPE") && o.width === 34, found);
            stage.avatars = found.map((a) => {
                const p = a.mapToItem(stage, 0, 0);
                return { x: p.x, y: p.y, w: a.width };
            });
        }
    }

    Repeater {
        model: stage.part === "reel" ? stage.script : []
        Item {
            id: shot
            required property var modelData
            required property int index
            readonly property real since: stage.t - modelData.at
            readonly property var info: Motion.packOf(modelData.pack).emotes.find((e) => e.id === modelData.emote)
            readonly property var av: stage.avatars[modelData.slot] || null
            readonly property var chip: Motion.chipFrame(since)
            readonly property var lift: Motion.floatFrame(since)
            anchors.fill: parent
            visible: since >= 0 && since < Motion.EMOTE_SECONDS

            // At the player's name: the ring lights up, the emote bursts out of the picture's corner
            Rectangle {
                visible: !!shot.av && shot.since < Motion.CHIP_SECONDS
                x: shot.av ? shot.av.x - 3 : 0
                y: shot.av ? shot.av.y - 3 : 0
                width: shot.av ? shot.av.w + 6 : 0
                height: width
                radius: width / 2
                color: "transparent"
                border.width: 3
                border.color: shot.info.color
                opacity: shot.chip.ring
            }
            C.EmoteView {
                visible: !!shot.av && shot.since < Motion.CHIP_SECONDS
                size: 46
                x: shot.av ? shot.av.x + shot.av.w / 2 - size / 2 : 0
                y: shot.av ? shot.av.y + shot.av.w / 2 - size / 2 + shot.chip.y * size : 0
                scale: shot.chip.s
                opacity: shot.chip.o
                pack: shot.modelData.pack
                emote: shot.modelData.emote
                seed: 11 + shot.index
                elapsed: shot.since
            }

            // Over the picture, rising a little, with the sender's name under it
            Item {
                readonly property real size: 132
                x: stage.width * stage.lanes[shot.index % stage.lanes.length] - size / 2
                y: stage.height * 0.5 - size / 2 + shot.lift.y * size
                width: size
                height: size
                scale: shot.lift.s
                opacity: shot.lift.o

                C.EmoteView {
                    anchors.centerIn: parent
                    size: parent.size
                    pack: shot.modelData.pack
                    emote: shot.modelData.emote
                    seed: 31 + shot.index
                    elapsed: shot.since
                }
                Rectangle {
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.top: parent.bottom
                    anchors.topMargin: 10
                    width: who.implicitWidth + 30
                    height: 26
                    radius: 13
                    color: Qt.rgba(12 / 255, 10 / 255, 26 / 255, 0.72)
                    border.width: 1
                    border.color: Qt.rgba(1, 1, 1, 0.16)
                    opacity: shot.lift.label
                    Rectangle {
                        x: 10
                        anchors.verticalCenter: parent.verticalCenter
                        width: 7
                        height: 7
                        radius: 3.5
                        color: shot.info.color
                    }
                    Text {
                        id: who
                        x: 22
                        anchors.verticalCenter: parent.verticalCenter
                        color: "white"
                        font.pixelSize: 13
                        font.weight: Font.ExtraBold
                        text: stage.names[shot.modelData.slot]
                    }
                }
            }
        }
    }

    // ---------------------------------------------------------------- wheel: Create held, Haha just sent
    App.EmoteWheel {
        visible: stage.part === "wheel"
        anchors.centerIn: parent
        lit: 5
        litElapsed: 0.42
    }

    // ---------------------------------------------------------------- hud: the app's own display, as the session's signals reach it
    //   part=hud: Nova's fire and Leo's GG through StreamSession::coplayEmote; part=hud-wheel: Create held
    Timer {
        running: stage.part.startsWith("hud")
        interval: 900
        onTriggered: {
            const s = Chiaki.session;
            s.coplayEmote({ slot: 1, id: 7, pack: "free", emote: "fire", index: 2, mine: false });
            s.coplayEmote({ slot: 2, id: 3, pack: "free", emote: "gg", index: 0, mine: false });
            if (stage.part === "hud-wheel")
                s.coplayEmoteWheel = ({ shown: true, pack: "free", lit: 5, litAt: Date.now() - 400, holdName: "Create", padKind: "ps" });
        }
    }

    // ---------------------------------------------------------------- menu: the stream menu, the picker in its panel
    Timer {
        running: stage.part.startsWith("menu")
        interval: 300
        onTriggered: Chiaki.window.menuRequested()
    }
    Timer {
        running: stage.part.startsWith("menu-")
        interval: 900
        onTriggered: {
            const found = [];
            stage.walk(app.item, (o) => String(o).startsWith("EmotePicker_QMLTYPE"), found);
            for (const p of found) {
                // part=menu-more: "More packs", the packs one does not have
                if (stage.part === "menu-more") {
                    p.browsing = true;
                    continue;
                }
                p.packId = stage.part.slice(5);
                p.trying = 4;
                p.tryNow = 0.3;
            }
        }
    }

    // What the film shows now (the mockup's own words, not the app's)
    Rectangle {
        visible: stage.part === "reel" && stage.caption !== "none"
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        anchors.topMargin: 18
        width: caption.implicitWidth + 28
        height: 34
        radius: 17
        color: Qt.rgba(0, 0, 0, 0.6)
        Text {
            id: caption
            anchors.centerIn: parent
            color: "white"
            font.pixelSize: 14
            font.weight: Font.Bold
            readonly property var now: stage.reelPacks[Math.max(0, Math.min(stage.reelPacks.length - 1, Math.floor((stage.t - 0.1) / stage.packSeconds)))]
            text: !now ? "" : now.premium ? "Mockup · " + now.name + " (premium pack)" : "Mockup · free emotes"
        }
    }

    // ---------------------------------------------------------------- board
    Column {
        visible: stage.part === "board"
        x: 24
        y: 18
        spacing: 0

        Row {
            height: 40
            Text {
                width: 150
                anchors.verticalCenter: parent.verticalCenter
                color: "#a9b0ff"
                font.pixelSize: 13
                font.weight: Font.ExtraBold
                font.letterSpacing: 2
                text: (stage.packInfo ? stage.packInfo.name : "").toUpperCase()
            }
            Repeater {
                model: stage.moments
                Text {
                    required property var modelData
                    width: 140
                    anchors.verticalCenter: parent.verticalCenter
                    horizontalAlignment: Text.AlignHCenter
                    color: "#8f8aad"
                    font.pixelSize: 12
                    font.weight: Font.Bold
                    text: modelData.toFixed(2) + " s"
                }
            }
        }

        Repeater {
            model: stage.packInfo ? stage.packInfo.emotes : []
            Row {
                id: row
                required property var modelData
                required property int index
                height: 140
                Column {
                    width: 150
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 2
                    Text {
                        color: "white"
                        font.pixelSize: 17
                        font.weight: Font.ExtraBold
                        text: row.modelData.name
                    }
                    Text {
                        color: "#b9b4d6"
                        font.pixelSize: 12
                        text: qsTr("Key %1").arg(row.index + 1)
                    }
                }
                Repeater {
                    model: stage.moments
                    Item {
                        required property var modelData
                        width: 140
                        height: 140
                        C.EmoteView {
                            anchors.centerIn: parent
                            size: 76
                            pack: stage.pack
                            emote: row.modelData.id
                            seed: 3 + row.index
                            elapsed: parent.modelData
                        }
                    }
                }
            }
        }
    }
}
