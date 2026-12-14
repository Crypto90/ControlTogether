import QtQuick
import org.streetpea.chiaking
import "../../gui/src/qml" as App
import "../../gui/src/qml/controls" as C
import "../../gui/src/qml/controls/entrancemotion.js" as Motion

// The entrances (gui/src/qml/controls/EntranceView.qml, moved by web/js/entrancemotion.js):
//   part=board   every entrance at six moments of its motion, one row each
//   part=reel    a function of t: one entrance after another over the stream view, each for another
//                player coming in (for a film with their sounds; caption=none leaves the label out)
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
    function art(entrance, piece) {
        return stage.artBase + entrance + "/" + piece + ".svg";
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
        model: stage.part === "reel" ? Motion.ENTRANCES : []
        C.EntranceView {
            required property var modelData
            required property int index
            anchors.fill: parent
            entrance: modelData.id
            elapsed: stage.t - (0.5 + index * stage.step)
            seed: 3 + index
            name: stage.people[index].name
            picture: Qt.resolvedUrl("data/people/" + stage.people[index].pic + ".jpg")
            accent: stage.people[index].accent
            art: stage.art
            atY: 0.42
            unit: stage.height * 0.08
        }
    }
    Rectangle {
        readonly property int now: Math.max(0, Math.min(Motion.ENTRANCES.length - 1, Math.floor((stage.t - 0.2) / stage.step)))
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
            readonly property var e: Motion.ENTRANCES[parent.now]
            text: "Mockup · entrance " + e.name + (e.earned ? " (earned)" : e.premium ? " (premium)" : " (free)")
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
            model: stage.part === "board" ? Motion.ENTRANCES : []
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
                            name: stage.people[line.index].name
                            picture: Qt.resolvedUrl("data/people/" + stage.people[line.index].pic + ".jpg")
                            accent: stage.people[line.index].accent
                            art: stage.art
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
