import QtQuick
import org.streetpea.chiaking
import "../../gui/src/qml" as App

// Your game night (gui/src/qml/GameNight.qml, GameNightCard.qml) with the stand-in evening's friends,
// the page's made-up evening (web/js/recap.js's pictures were made from the same): page=picker the
// picker over the start page; page=evening, page=moment or page=numbers one card at 1080 x 1350.
// Skins are drawn from their signed files where the renderer has them (reelshot, REEL_SKINS):
//
//   REEL_SKINS=<folder of .psrptskin> QML_IMPORT_PATH=<stand-in qml with the skins>:$PWD/gui/src/qml \
//     QT_QUICK_CONTROLS_STYLE=ControlTogetherStyle QT_QUICK_CONTROLS_CONF=$PWD/gui/src/qml/qtquickcontrols2.conf \
//     build/reelshot/reelshot scripts/appshot/gamenight.qml 1080 1350 shot out.png 3 page=numbers
Item {
    id: stage
    property real t: 0
    property string page: ""

    readonly property url people: Qt.resolvedUrl("data/people/")
    readonly property var everybody: [
        { name: "Alex", avatarUrl: people + "alex.jpg", pad: { kind: "colour", colour: "PS5 (galactic purple)", shape: "ds" }, store: "", plate: "aurora" },
        { name: "Nova", avatarUrl: people + "nova.jpg", pad: { kind: "skin", id: "night-drive", shape: "ds" }, store: "", plate: "galaxy" },
        { name: "Leo", avatarUrl: people + "leo.jpg", pad: { kind: "colour", colour: "PS5", own: "Xbox (electric volt)", shape: "xb" }, store: "" },
        { name: "Mia", avatarUrl: people + "mia.jpg", pad: { kind: "colour", colour: "PS5 (cosmic red)", shape: "ds" }, store: "", plate: "imp" }
    ]
    readonly property var numbers: ({
        lengthMs: 102 * 60000, laughs: 7, longestQuietMs: 150000,
        curve: Array.from({ length: 102 }, (_, m) => Math.round(28 + 14 * Math.sin(m / 7) + (Math.abs(m - 38) < 2 ? 40 : 0)
                                                                    + (Math.abs(m - 72) < 2 ? 55 : 0) + (Math.abs(m - 95) < 2 ? 45 : 0))),
        players: [
            { id: 1, name: "Alex", talkMs: 31 * 60000, presses: 3912, emotes: 4, loudest: 0.52 },
            { id: 2, name: "Nova", talkMs: 38 * 60000, presses: 2210, emotes: 9, loudest: 0.81 },
            { id: 3, name: "Leo", talkMs: 22 * 60000, presses: 4812, emotes: 2, loudest: 0.44 },
            { id: 4, name: "Mia", talkMs: 27 * 60000, presses: 1503, emotes: 5, loudest: 0.6 }
        ]
    })
    readonly property var moments: [
        { kind: "laugh", minute: 72, words: "Everybody laughed", frame: Qt.resolvedUrl("data/rooms/dusk.jpg").toString(), rank: 1 },
        { kind: "rush", minute: 38, words: "The wildest minute", frame: Qt.resolvedUrl("data/game/tower.jpg").toString(), rank: 2 },
        { kind: "cheer", minute: 95, words: "Everybody cheered", frame: Qt.resolvedUrl("data/game/tower.jpg").toString(), rank: 3 },
        { kind: "lostIt", minute: 22, words: "Nova lost it", frame: Qt.resolvedUrl("data/rooms/dusk.jpg").toString(), rank: 4 }
    ]
    readonly property var evening: ({
        minutes: 102, gameFrame: Qt.resolvedUrl("data/game/tower.jpg").toString(), moments: stage.moments, numbers: stage.numbers,
        people: stage.everybody, game: "Hollow Crown", consoleName: "PS5", day: new Date(2026, 11, 12)
    })

    App.Main {
        id: main
        anchors.fill: parent
        visible: stage.page === "picker" || stage.page === ""

        App.GameNight {
            id: picker
            parent: main
            evening: stage.evening
        }
    }

    App.GameNightCard {
        visible: stage.page !== "picker" && stage.page !== ""
        kind: stage.page === "moment" ? "moment" : stage.page === "numbers" ? "numbers" : "evening"
        frame: stage.page === "moment" ? stage.moments[0].frame : stage.evening.gameFrame
        game: "Hollow Crown"
        consoleName: "PS5"
        minutes: 102
        day: new Date(2026, 11, 12)
        people: stage.everybody
        momentKind: "laugh"
        words: "Everybody laughed"
        minute: 72
        rank: 1
        numbers: stage.numbers
        stars: [{ kind: "rush", minute: 38 }, { kind: "laugh", minute: 72 }, { kind: "cheer", minute: 95 }]
    }

    // The renderer sets the page after the stage is made (as page=…): the picker opens then, on its page only
    onPageChanged: if (stage.page === "picker") Qt.callLater(() => picker.open())
}
