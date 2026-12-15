import QtQuick
import org.streetpea.chiaking
import "../../gui/src/qml" as App
import "../../gui/src/qml/controls" as C
import "../../gui/src/qml/controls/entrancemotion.js" as Motion

// The entrances (gui/src/qml/controls/EntranceView.qml, moved by web/js/entrancemotion.js):
//   part=board   every entrance at six moments of its motion, one row each
//   part=reel    a function of t: one entrance after another over the stream view, each for another
//                player coming in (for a film with their sounds; caption=none leaves the label out)
//   sets=a,b     the looks' entrances that come as data instead (promo/sets/<look>/entrance.json, its
//                drawings and typeface in promo/sets/<look>/entrance/, private; QML_XHR_ALLOW_FILE_READ=1)
// Every entrance but Pop in moves by its file's data: a look's style, or its motion recorded. Where this
// checkout has the private recordings (promo/motion/entrances: premium.json, timelines/<id>.json), the premium
// entrances and the looks' recorded ones move by them, as their signed files carry them.
//   FILMSHOT_SETTLE=300 QML_IMPORT_PATH=$PWD/scripts/appshot/qml:$PWD/gui/src/qml build/appshot/appshot \
//     scripts/appshot/entrances.qml 1500 1300 shot out.png 0 part=board
Item {
    id: stage
    property real t: 0
    property string part: "board"
    property string caption: "mockup"
    /** The stand-in's page (Chiaki.page reads it from the arguments): "stream" for the reel. */
    property string page: ""

    readonly property var people: [
        { name: "Nova", pic: "nova", accent: "#5ff0ff" }, { name: "Leo", pic: "leo", accent: "#34d399" },
        { name: "Mia", pic: "mia", accent: "#ff5fa2" }, { name: "Ravi", pic: "ravi", accent: "#ffd84d" },
        { name: "Lena", pic: "lena", accent: "#c77dff" }, { name: "Alex", pic: "alex", accent: "#8c52ff" },
        { name: "Mia", pic: "mia", accent: "#ff5fa2" }, { name: "Nova", pic: "nova", accent: "#5ff0ff" }
    ]
    readonly property real step: 4.1
    readonly property var moments: [0.3, 0.75, 1.1, 1.6, 2.4, 3.45]
    /** The entrances' drawings: private ones in promo/entrances/art (the free one too, until it is approved). */
    readonly property url artBase: Qt.resolvedUrl("../../promo/entrances/art/")
    readonly property url setsBase: Qt.resolvedUrl("../../promo/sets/")
    function art(entrance, piece) {
        if (stage.setIds.indexOf(entrance) >= 0)
            return stage.setsBase + entrance + "/entrance/" + piece + ".svg";
        return stage.artBase + entrance + "/" + piece + ".svg";
    }

    /** The looks' entrances as data (their entrance.json), and their typefaces. */
    property string sets: ""
    readonly property var setIds: sets.split(",").filter((s) => !!s)
    readonly property url recordings: Qt.resolvedUrl("../../promo/motion/entrances/")
    /** A private file's JSON, or null where this checkout has none. */
    function readJson(url) {
        const r = new XMLHttpRequest();
        r.open("GET", url, false);
        r.send();
        try {
            return JSON.parse(r.responseText);
        } catch (e) {
            return null;
        }
    }
    readonly property var setData: {
        const out = [];
        for (const id of setIds) {
            const json = stage.readJson(stage.setsBase + id + "/entrance.json");
            if (!json) {
                console.warn("entrances.qml: no entrance.json for", id);
                continue;
            }
            const timeline = stage.readJson(stage.recordings + "timelines/" + id + ".json");
            if (timeline) {
                json.timeline = timeline;
                delete json.style;
                delete json.palette;
            }
            out.push(json);
        }
        return out;
    }
    /** The premium entrances, recorded (their name, colour and plate from the recordings' catalogue). */
    readonly property var premium: {
        const c = stage.readJson(stage.recordings + "premium.json");
        const out = [];
        for (const e of c && c.entrances ? c.entrances : []) {
            const timeline = stage.readJson(stage.recordings + "timelines/" + e.id + ".json");
            if (timeline)
                out.push(Object.assign({}, e, { timeline: timeline }));
        }
        return out;
    }
    readonly property var known: Motion.setEntranceData(setIds.length ? setData : premium)
    readonly property var list: setIds.length ? known.filter((e) => setIds.indexOf(e.id) >= 0)
        : Motion.ENTRANCES.concat(premium.map((e) => known.find((k) => k.id === e.id)).filter((e) => e && e.data))
    property var fonts: ({})
    Instantiator {
        model: stage.setIds
        delegate: FontLoader {
            required property string modelData
            source: stage.setsBase + modelData + "/entrance/font.ttf"
            onStatusChanged: if (status === FontLoader.Ready) {
                const f = Object.assign({}, stage.fonts);
                f[modelData] = font.family;
                stage.fonts = f;
            }
        }
    }

    Image {
        anchors.fill: parent
        fillMode: Image.PreserveAspectCrop
        source: "data/game/tower.jpg"
    }

    // ---------------------------------------------------------------- reel
    Loader {
        id: app
        anchors.fill: parent
        // the game picture alone: the entrance plays over it as in a session
        active: false
        sourceComponent: App.Main {}
    }
    Repeater {
        model: stage.part === "reel" ? stage.list : []
        C.EntranceView {
            required property var modelData
            required property int index
            anchors.fill: parent
            entrance: modelData.id
            elapsed: stage.t - (0.5 + index * stage.step)
            seed: 3 + index
            name: stage.people[index % stage.people.length].name
            picture: Qt.resolvedUrl("data/people/" + stage.people[index % stage.people.length].pic + ".jpg")
            accent: stage.people[index % stage.people.length].accent
            art: stage.art
            lookFont: stage.fonts[modelData.id] || ""
            atY: 0.42
            unit: stage.height * 0.08
        }
    }
    Rectangle {
        readonly property int now: Math.max(0, Math.min(stage.list.length - 1, Math.floor((stage.t - 0.2) / stage.step)))
        visible: stage.part === "reel" && stage.caption !== "none"
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        anchors.topMargin: 18
        width: label.implicitWidth + 28
        height: 34
        radius: 17
        color: Qt.rgba(0, 0, 0, 0.6)
        Text {
            id: label
            anchors.centerIn: parent
            color: "white"
            font.pixelSize: 14
            font.weight: Font.Bold
            readonly property var e: stage.list[parent.now]
            text: !e ? "" : "Mockup · entrance " + e.name + (e.earned ? " (earned)" : e.premium ? " (premium)" : " (free)")
        }
    }

    // ---------------------------------------------------------------- board
    Rectangle {
        visible: stage.part === "board"
        anchors.fill: parent
        color: Qt.rgba(10 / 255, 8 / 255, 24 / 255, 0.6)
    }
    Column {
        visible: stage.part === "board"
        x: 20
        y: 16
        spacing: 8
        Row {
            spacing: 8
            Item { width: 150; height: 26 }
            Repeater {
                model: stage.moments
                Text {
                    required property real modelData
                    width: 300
                    horizontalAlignment: Text.AlignHCenter
                    color: Qt.rgba(1, 1, 1, 0.7)
                    font.pixelSize: 13
                    font.weight: Font.Bold
                    text: modelData.toFixed(2) + " s"
                }
            }
        }
        Repeater {
            model: stage.part === "board" ? stage.list : []
            Row {
                id: line
                required property var modelData
                required property int index
                spacing: 8
                Column {
                    width: 150
                    anchors.verticalCenter: parent.verticalCenter
                    Text {
                        color: "white"
                        font.pixelSize: 17
                        font.weight: Font.ExtraBold
                        text: line.modelData.name
                    }
                    Text {
                        color: line.modelData.earned ? "#ff8fc0" : line.modelData.premium ? "#ffd84d" : Qt.rgba(1, 1, 1, 0.6)
                        font.pixelSize: 12
                        font.weight: Font.Bold
                        text: line.modelData.earned ? "♥ earned" : line.modelData.premium ? "✦ premium" : "free"
                    }
                }
                Repeater {
                    model: stage.moments
                    Rectangle {
                        required property real modelData
                        width: 300
                        height: 176
                        radius: 8
                        clip: true
                        color: "#1b1735"
                        Image {
                            anchors.fill: parent
                            fillMode: Image.PreserveAspectCrop
                            source: "data/game/tower.jpg"
                            opacity: 0.8
                        }
                        C.EntranceView {
                            anchors.fill: parent
                            entrance: line.modelData.id
                            elapsed: modelData
                            seed: 3 + line.index
                            name: stage.people[line.index % stage.people.length].name
                            picture: Qt.resolvedUrl("data/people/" + stage.people[line.index % stage.people.length].pic + ".jpg")
                            accent: stage.people[line.index % stage.people.length].accent
                            art: stage.art
                            lookFont: stage.fonts[line.modelData.id] || ""
                            atX: 0.47
                            atY: 0.5
                            unit: 34
                        }
                    }
                }
            }
        }
    }
}
