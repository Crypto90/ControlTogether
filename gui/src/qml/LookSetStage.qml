import QtQuick
import QtQuick.Controls as QQC

import org.streetpea.chiaking

import "controls" as C
import "scenes" as Scenes
import "controls/padshapes.js" as Shapes
import "controls/emotemotion.js" as EmoteMotion
import "controls/entrancemotion.js" as EntranceMotion

// A look's whole set on a stage (docs/stream-scenes.md "The look's set"), as Controller skins' stage
// shows a controller: its scene as a screen standing on the stage's floor (drawn live by the app's own
// scenes, StreamScene.qml, for the look in use; else the look's picture), its controller skin standing
// beside it and playing by itself, you as everybody sees you with it (your picture in its nameplate,
// your name in its colours, its emotes rising from you), and its entrance playing over the screen as
// the look comes on. Each piece only where the look has it. Settings › Stream scenes shows the look in
// use with it; this week's look's window (WeeklyLookNotice.qml) shows the week's.
Item {
    id: stage

    /** The look: {id, name, accent, colors, previewUrl}; null for the app's own. */
    property var look: null
    /** The scenes drawn live (the look in use, its pack here); else the look's picture. */
    property bool live: false
    /** The scene drawn live: "starting", "lobby", "brb", "play", "difficulties" or "ending". */
    property string scene: "starting"
    /** Seen now (the page shown, the window open): only then are the scene made and the clock running. */
    property bool active: true
    /** The words on the stage's corner ("Lighthouse · in use"); none when empty. */
    property string status: ""

    readonly property string lookId: look ? (look.id || "") : ""
    readonly property color accent: look ? (look.accent || (look.colors || {}).accent || C.Theme.focus) : C.Theme.focus

    // ---- the look's own pieces, where it has them
    /** Its controller skin (the skins' list: family "look"), drawn when its file is here. */
    readonly property var skin: {
        if (!lookId)
            return null;
        // its own, or the one it was made for (the project's list's "skin": a skin out before it, a matching one)
        const listed = (Chiaki.scenes ? Chiaki.scenes.storeLooks : []).find((l) => l.id === lookId);
        const made = listed && listed.skin ? listed.skin : "";
        return (Chiaki.skins ? Chiaki.skins.skins : []).find((k) => (k.family === "look" && k.look === lookId) || (made && k.id === made)) || null;
    }
    readonly property bool hasSkin: !!skin && (skin.store || "").length > 0
    /** The controller the skin stands on: the shape chosen under Controller skins, else the one held (a DualSense
        first), else the PS5's, as the skins page draws it. */
    readonly property string padShape: {
        const chosen = Chiaki.skins ? (Chiaki.skins.shape || "") : "";
        if (chosen.length > 0)
            return chosen;
        const kinds = (Chiaki.controllers || []).map((c) => c.kind || 3);
        const held = kinds.indexOf(1) >= 0 ? 1 : (kinds.length ? kinds[0] : 0);
        return held ? Shapes.shapeOfKind(held) : "ds";
    }
    /** Its nameplate: one the looks server lists for it (`look`), or the app's own of its id. */
    readonly property string plateId: {
        if (!lookId)
            return "";
        const served = Chiaki.skins ? (Chiaki.skins.servedPlates || []) : [];
        const p = served.find((x) => x.look === lookId);
        // The looks server's list names it (its numbers; its pictures come as a file, Nameplate.qml)
        const own = served.find((x) => x.id === lookId);
        return p ? p.id : own ? own.id : "";
    }
    /**
     * Its emote pack and its entrance: one whose `look` it is, or of its id. Both come as signed files (the
     * app knows only the free pack and Pop in): the pack as the server lists it (`listedPack`, which is
     * enough to own and choose it), its emotes once its file is here (`emotePack`); the entrance once its
     * file is here. Both are asked for as the look comes on.
     */
    readonly property var listedPack: lookId ? (Chiaki.emotes ? Chiaki.emotes.packs : []).find((p) => p.id !== "free" && (p.look === lookId || p.id === lookId)) || null : null
    readonly property var emotePack: {
        if (!listedPack)
            return null;
        const known = EmoteMotion.setPackData(Chiaki.emotes ? Chiaki.emotes.packData : []);
        return known.find((p) => p.id === listedPack.id) || null;
    }
    readonly property var entrance: {
        if (!lookId)
            return null;
        const known = EntranceMotion.setEntranceData(Chiaki.entrances ? Chiaki.entrances.entrances : []);
        return known.find((e) => e.id !== "hello" && (e.look === lookId || e.id === lookId)) || null;
    }
    onListedPackChanged: if (listedPack && Chiaki.emotes) Chiaki.emotes.want(listedPack.id)
    /** The look's emote pack and entrance asked for (each comes once, if the look has one). */
    function wantPieces() {
        if (!lookId)
            return;
        if (Chiaki.emotes)
            Chiaki.emotes.want(lookId);
        if (Chiaki.entrances)
            Chiaki.entrances.want(lookId);
    }

    // ---- Use the whole set (Settings › Stream scenes): of its pieces, which are one's own and in use.
    // Each stays changeable on its own afterwards; the entrance joins once one can choose one's own.
    readonly property bool skinOwned: !!skin && !!skin.owned
    readonly property bool skinInUse: !!skin && (Chiaki.skins ? Chiaki.skins.mine : "") === "skin:" + skin.id
    readonly property bool plateOwned: plateId.length > 0 && ((Chiaki.skins ? Chiaki.skins.plates : []).find((p) => p.id === plateId) || {}).owned === true
    readonly property bool plateInUse: plateId.length > 0 && (Chiaki.skins ? Chiaki.skins.plate : "") === plateId
    readonly property bool packOwned: {
        if (!listedPack || !Chiaki.skins)
            return false;
        // Asked again when the supporter key or the proofs change, which the skins' list follows
        const ownership = [Chiaki.skins.skins, Chiaki.skins.supporter];
        return ownership.length > 0 && Chiaki.skins.emotePackOwned(listedPack.id);
    }
    readonly property bool packInUse: !!listedPack && Chiaki.settings.coplayEmotePack === listedPack.id
    /** The set's pieces this look has: {name, owned, inUse}. */
    readonly property var setPieces: [
        { name: qsTr("controller skin"), has: !!skin, owned: skinOwned, inUse: skinInUse },
        { name: qsTr("nameplate"), has: plateId.length > 0, owned: plateOwned, inUse: plateInUse },
        { name: qsTr("emotes"), has: !!listedPack, owned: packOwned, inUse: packInUse }
    ].filter((p) => p.has)

    /** Puts in use every piece of the set that is one's own. */
    function useWholeSet() {
        if (stage.skinOwned && !stage.skinInUse)
            Chiaki.skins.mine = "skin:" + stage.skin.id;
        if (stage.plateOwned && !stage.plateInUse)
            Chiaki.skins.plate = stage.plateId;
        if (stage.packOwned && !stage.packInUse)
            Chiaki.settings.coplayEmotePack = stage.listedPack.id;
    }

    // ---- what plays now
    property var pad: null
    property int emoteIndex: 0
    property real emoteAt: -1
    property real entranceAt: -1
    property double started: 0

    /** The entrance from its start (as the look comes on, or asked for). */
    function playEntrance() {
        stage.started = Date.now();
        stage.entranceAt = stage.entrance ? 0 : -1;
    }
    /** The next emote now. */
    function playEmote() {
        stage.started = Date.now() - 1000 - (stage.emoteIndex + 1) * 4000;
    }

    onLookIdChanged: {
        wantPieces();
        if (active)
            playEntrance();
    }
    onActiveChanged: if (active) playEntrance()
    Component.onCompleted: {
        wantPieces();
        if (active)
            playEntrance();
    }

    implicitHeight: Math.round(Math.max(260, Math.min(400, width * 0.46)))

    // The clock: the controller plays by itself, one of the look's emotes rises every four seconds,
    // the entrance plays once
    Timer {
        interval: 33
        repeat: true
        running: stage.active && stage.visible && (stage.hasSkin || !!stage.emotePack || stage.entranceAt >= 0)
        onTriggered: {
            const now = Date.now();
            stage.pad = stage.hasSkin ? Shapes.demoPad(now / 1000) : null;
            const since = (now - stage.started) / 1000 - 1;
            stage.emoteIndex = Math.max(0, Math.floor(since / 4));
            stage.emoteAt = stage.emotePack && since >= 0 && since % 4 < 2.4 ? since % 4 : -1;
            if (stage.entranceAt >= 0)
                stage.entranceAt = stage.entranceAt + 0.033 > 3.8 ? -1 : stage.entranceAt + 0.033;
        }
        onRunningChanged: if (!running) stage.pad = null
    }

    // The ground, as Controller skins' stage has it, the shadow under the screen
    C.StageGround {
        anchors.fill: parent
        floorAt: (screenFrame.y + screenFrame.height + 4) / Math.max(1, stage.height)
        floorSpread: screenFrame.width / Math.max(1, stage.width) * 0.62
    }

    // The screen: the scene live, or the look's picture
    Rectangle {
        id: screenFrame
        height: Math.round(stage.height - stage.height * 0.19 - 20)
        width: Math.round((height - 4) * 16 / 9) + 4
        anchors.horizontalCenter: parent.horizontalCenter
        y: Math.round(stage.height * 0.11)
        radius: 10
        color: stage.look ? ((stage.look.colors || {}).ground || "#0c0a1d") : "#0c0a1d"
        border.width: 1
        border.color: "#3a4256"

        Item {
            id: screen
            anchors.fill: parent
            anchors.margins: 2
            clip: true

            Loader {
                active: stage.live && stage.active && stage.visible
                sourceComponent: Scenes.StreamScene {
                    scene: stage.scene
                    viewers: true
                    scale: screen.width / 1920
                    transformOrigin: Item.TopLeft
                }
            }

            Image {
                visible: !stage.live
                anchors.fill: parent
                source: !stage.live && stage.look ? (stage.look.previewUrl || "") : ""
                fillMode: Image.PreserveAspectCrop
                asynchronous: true
                smooth: true
            }
        }
    }

    // Its entrance over the screen, as it plays over the game picture when you come in
    C.EntranceView {
        visible: !!stage.entrance && stage.entranceAt >= 0
        x: screenFrame.x + 2
        y: screenFrame.y + 2
        width: screenFrame.width - 4
        height: screenFrame.height - 4
        clip: true
        entrance: stage.entrance ? stage.entrance.id : "hello"
        elapsed: stage.entranceAt
        name: Chiaki.settings.coplayName || qsTr("You")
        picture: Chiaki.settings.coplayAvatarUrl
        accent: stage.accent
        atY: 0.3
        unit: Math.min(height * 0.08, width / 7.4)
        art: (e, piece) => Chiaki.entrances ? Chiaki.entrances.picture(e, piece) : ""
    }

    // You, as everybody sees you with this look's set: your picture in its nameplate, your name in its
    // colours, its emotes rising from you
    Rectangle {
        id: you
        readonly property real u: stage.height / 400
        visible: stage.plateId.length > 0 || !!stage.emotePack
        x: Math.max(14, screenFrame.x - 46 * u)
        y: screenFrame.y + screenFrame.height - height + 18 * u
        width: youRow.implicitWidth + 30 * u
        height: Math.round(64 * u)
        radius: height / 2
        color: Qt.rgba(12 / 255, 14 / 255, 19 / 255, 0.82)
        border.width: 1
        border.color: "#323a4c"

        Row {
            id: youRow
            x: 12 * you.u
            anchors.verticalCenter: parent.verticalCenter
            spacing: 14 * you.u

            Item {
                width: Math.round(44 * you.u)
                height: width
                anchors.verticalCenter: parent.verticalCenter

                C.Avatar {
                    id: youPicture
                    anchors.fill: parent
                    source: Chiaki.settings.coplayAvatarUrl
                    name: Chiaki.settings.coplayName || "?"
                }

                C.Nameplate {
                    anchors.centerIn: youPicture
                    radius: youPicture.width / 2
                    plateId: stage.plateId
                    running: stage.active && stage.visible
                }
            }

            C.NameText {
                anchors.verticalCenter: parent.verticalCenter
                text: Chiaki.settings.coplayName || qsTr("You")
                plateId: stage.plateId
                pixelSize: Math.round(17 * you.u)
                weight: Font.ExtraBold
                maxWidth: 220 * you.u
            }
        }

        C.EmoteView {
            visible: !!stage.emotePack && stage.emoteAt >= 0
            size: Math.round(84 * you.u)
            x: 12 * you.u + youPicture.width / 2 - size / 2
            y: -size * 0.92
            pack: stage.emotePack ? stage.emotePack.id : ""
            emote: stage.emotePack ? (stage.emotePack.emotes[stage.emoteIndex % stage.emotePack.emotes.length] || {}).id || "" : ""
            elapsed: stage.emoteAt
        }
    }

    // Its controller skin, standing on the floor and playing by itself
    C.SkinPad {
        visible: stage.hasSkin
        store: stage.hasSkin ? stage.skin.store : ""
        shape: stage.padShape
        factor: Math.min(0.26, stage.height / 1500)
        x: Math.min(stage.width - width - 10, screenFrame.x + screenFrame.width - width * 0.55)
        y: stage.height - height - 6
        pad: stage.pad
    }

    // The words on the stage's corner
    Rectangle {
        visible: stage.status.length > 0
        x: 12
        y: 12
        width: statusText.implicitWidth + 30
        height: 24
        radius: 12
        color: Qt.rgba(12 / 255, 14 / 255, 19 / 255, 0.72)
        border.width: 1
        border.color: "#262c3a"

        Rectangle {
            x: 10
            anchors.verticalCenter: parent.verticalCenter
            width: 8
            height: 8
            radius: 4
            color: stage.accent
        }

        Text {
            id: statusText
            x: 24
            anchors.verticalCenter: parent.verticalCenter
            textFormat: Text.PlainText
            font.pixelSize: 11
            font.weight: Font.Bold
            color: C.Theme.textSoft
            text: stage.status
        }
    }
}
