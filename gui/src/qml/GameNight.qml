import QtQuick
import QtQuick.Dialogs

import org.streetpea.chiaking

import "controls" as C

// Your game night (gamenight.h), as the page's web/js/gamenight.js openGameNight() offers it: the
// evening's pictures side by side to pick from (GameNightCard.qml): the evening, the evening in
// numbers and its three best moments; "More moments" shows the others in the evening's order. Save
// picture puts the chosen one in a file (PNG), Copy picture on the clipboard. The arrows and a
// controller move between the pictures and the answers, as on the card after a good session.
C.ModalDialog {
    id: night

    /**
     * The evening (Main.qml): GameNight.finish()'s {minutes, gameFrame, moments, numbers} with game,
     * consoleName, day and people (oneself first: [{name, avatarUrl, pad, store}]).
     */
    property var evening: null
    /** The others' names for the line on top ("1 h 42 min with Nova, Leo and Mia"). */
    readonly property string names: {
        const n = ((evening && evening.people) || []).slice(1).map((p) => p.name || "").filter((s) => s.length > 0);
        if (n.length === 0)
            return "";
        if (n.length > 4)
            return qsTr("%1 and %n others", "", n.length - 3).arg(n.slice(0, 3).join(", "));
        if (n.length === 1)
            return n[0];
        return qsTr("%1 and %2").arg(n.slice(0, -1).join(", ")).arg(n[n.length - 1]);
    }
    readonly property int minutes: evening ? evening.minutes || 0 : 0
    readonly property string duration: minutes >= 60
        ? qsTr("%1 h %2 min").arg(Math.floor(minutes / 60)).arg(minutes % 60)
        : qsTr("%n min", "", Math.max(1, minutes))

    /** The pictures: the evening, in numbers, the best three first; then (on asking) the others. */
    readonly property var cards: {
        if (!evening)
            return [];
        const list = [{ kind: "evening", label: qsTr("The evening"), frame: evening.gameFrame || "" }];
        const n = evening.numbers;
        if (n && n.players && n.players.length > 0)
            list.push({ kind: "numbers", label: qsTr("In numbers"), frame: "" });
        const moments = evening.moments || [];
        for (let i = 0; i < Math.min(3, moments.length); i++)
            list.push({ kind: "moment", label: moments[i].words, frame: moments[i].frame, moment: moments[i] });
        if (showAll) {
            const rest = moments.slice(3).slice().sort((a, b) => a.minute - b.minute);
            for (const m of rest)
                list.push({ kind: "moment", label: m.words, frame: m.frame, moment: m });
        }
        return list;
    }
    readonly property int more: evening && evening.moments ? Math.max(0, evening.moments.length - 3) : 0
    property bool showAll: false
    property int chosen: 0
    readonly property var stars: (evening && evening.moments ? evening.moments.slice(0, 3) : []).map((m) => ({ kind: m.kind, minute: m.minute }))
    property string said: ""

    kind: "app"
    iconName: "gamepad"
    kicker: names.length > 0 ? qsTr("%1 with %2").arg(duration).arg(names) : duration
    title: qsTr("Your game night")
    size: "pictures"
    bodyBesideBadge: false
    glowColour: Qt.rgba(140 / 255, 82 / 255, 1, 0.26)
    kickerColour: "#cdb6ff"
    primaryText: qsTr("Copy picture")
    primaryCloses: false
    secondaryText: qsTr("Not now")
    tertiaryText: qsTr("Save picture…")
    tertiaryCloses: false
    onPrimaryChosen: night.copyChosen()
    onTertiaryChosen: saveDialog.open()
    // The pictures are in the ring too (Up from the answers), for a controller and a TV's remote
    picks: cards.length
    onPicked: (index) => night.chosen = index
    onOpened: {
        night.chosen = 0;
        night.showAll = false;
        night.said = "";
    }

    /** The chosen picture, at its full 1080 x 1350. */
    function grabChosen(done) {
        const tile = picture.itemAt(night.chosen);
        if (!tile)
            return;
        tile.card.grabToImage((result) => done(result), Qt.size(1080, 1350));
    }

    function copyChosen() {
        grabChosen((result) => {
            night.said = Chiaki.gameNight.copyPicture(result.image) ? qsTr("Copied: paste it wherever you share it.")
                                                                    : qsTr("It could not be copied.");
        });
    }

    function fileName() {
        const game = (night.evening && night.evening.game ? night.evening.game : "controltogether").toLowerCase()
            .replace(/[^a-z0-9]+/g, "-").replace(/^-|-$/g, "");
        return "game-night-" + (game || "controltogether") + ".png";
    }

    FileDialog {
        id: saveDialog
        title: qsTr("Save the picture")
        fileMode: FileDialog.SaveFile
        nameFilters: [qsTr("Pictures (*.png)")]
        defaultSuffix: "png"
        selectedFile: night.fileName()
        onAccepted: {
            const path = decodeURIComponent(String(selectedFile).replace(/^file:\/\//, ""));
            night.grabChosen((result) => {
                night.said = result.saveToFile(path) ? qsTr("Saved.") : qsTr("It could not be saved there.");
            });
        }
    }

    C.ModalText {
        text: (night.evening && night.evening.moments && night.evening.moments.length)
            ? qsTr("Pick a picture to keep or to share: the evening, its numbers, or one of its best moments.")
            : qsTr("A picture of the evening, to keep or to share.")
    }

    // The pictures side by side (and in rows, once all moments show), each its card made small
    Flow {
        id: row
        width: parent ? parent.width : 1012
        spacing: 14
        readonly property real tileWidth: (width - spacing * 4) / 5

        Repeater {
            id: picture
            model: night.cards

            Item {
                id: tile
                required property var modelData
                required property int index
                readonly property bool ringed: night.ringShown && night.pick === tile.index
                readonly property bool on: night.chosen === tile.index
                property alias card: shot
                width: row.tileWidth
                height: frameBox.height + 8 + label.implicitHeight

                Rectangle {
                    id: frameBox
                    width: parent.width
                    height: width * 1350 / 1080
                    radius: 16
                    color: "transparent"
                    border.width: tile.on || tile.ringed ? 2 : 0
                    border.color: C.Theme.focus
                    clip: false

                    Item {
                        anchors.fill: parent
                        anchors.margins: 2
                        clip: true

                        GameNightCard {
                            id: shot
                            transformOrigin: Item.TopLeft
                            scale: parent.width / 1080
                            kind: tile.modelData.kind
                            frame: tile.modelData.frame || ""
                            game: night.evening ? night.evening.game || "" : ""
                            consoleName: night.evening ? night.evening.consoleName || "" : ""
                            minutes: night.minutes
                            day: night.evening && night.evening.day ? night.evening.day : new Date()
                            people: night.evening ? night.evening.people || [] : []
                            momentKind: tile.modelData.moment ? tile.modelData.moment.kind : ""
                            words: tile.modelData.moment ? tile.modelData.moment.words : ""
                            minute: tile.modelData.moment ? tile.modelData.moment.minute : 0
                            rank: tile.modelData.moment ? tile.modelData.moment.rank : 1
                            numbers: night.evening ? night.evening.numbers || null : null
                            stars: night.stars
                        }
                    }

                    // A glow of the focus colour around the chosen one
                    Rectangle {
                        anchors.fill: parent
                        anchors.margins: -4
                        radius: 20
                        color: "transparent"
                        border.width: 4
                        border.color: Qt.rgba(0, 242 / 255, 1, 0.18)
                        visible: tile.on
                    }
                }

                Text {
                    id: label
                    y: frameBox.height + 8
                    width: parent.width
                    text: tile.modelData.label
                    textFormat: Text.PlainText
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                    font.pixelSize: 13
                    font.weight: tile.on ? Font.Bold : Font.DemiBold
                    color: tile.on ? C.Theme.text : C.Theme.textSoft
                }

                MouseArea {
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: night.chosen = tile.index
                }
            }
        }
    }

    // The evening's other moments, on asking
    C.PillButton {
        visible: night.more > 0 && !night.showAll
        small: true
        text: qsTr("More moments (%1)").arg(night.more)
        onClicked: night.showAll = true
    }

    C.ModalText {
        visible: night.said.length > 0
        text: night.said
    }
}
