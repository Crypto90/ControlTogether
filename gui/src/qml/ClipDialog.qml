import QtCore
import QtQuick
import QtQuick.Dialogs

import org.streetpea.chiaking

import "controls" as C
import "controls/emotemotion.js" as Motion
import "controls/pieces.js" as Pieces

// Your clip (docs/clips.md), as the page's web/js/clip/dialog.js shows it: one of the kept clips to cut,
// wide or upright, with what is in it and where, and its video. What is chosen is the page's own `look`
// (web/js/clip/scene.js), worked on with its own functions; ClipEditor (clips.h) plays the clip and draws
// each picture the way the video will have it. The other kept clips are in a row under the picture.
C.ModalDialog {
    id: dialog

    /** The open clip (ClipEditor), or null. */
    property var editor: null
    property string clipId: ""
    property string said: ""
    /** The video just made, for "Show in folder". */
    property url madeFile: ""
    readonly property bool ready: !!editor && editor.ready
    readonly property bool making: !!editor && editor.progress >= 0
    readonly property var kept: Chiaki.clips.kept

    /** web/js/clip/scene.js itself: where everything goes, and working on the look. */
    readonly property var scene: Chiaki.clips.scene
    /** What the clip shows (scene.js usualLook()); `rev` goes up with every change, for whoever reads it. */
    property var look: scene.usualLook()
    property int rev: 0
    /** scene.js's ClipOver of this clip: where is what. */
    property var over: null
    /** What is taken hold of in the picture: "pads", "cams", "added" (heldIndex) or "". */
    property string held: ""
    property int heldIndex: -1
    /** The page of choices: "people", "picture", "extras", "sound". */
    property string tab: "people"
    readonly property bool upright: rev >= 0 && look.format === 1
    readonly property var players: ready ? editor.players : []
    readonly property var slots: players.map((p) => p.slot)
    readonly property bool anyCams: players.some((p) => p.cam)
    readonly property bool anyPads: players.some((p) => p.pad)
    readonly property bool anyVoices: players.some((p) => p.voice)
    readonly property var info: ready ? JSON.parse(editor.info) : ({ emotes: [], entrances: [] })
    readonly property var canMove: rev >= 0 && over ? over.canMoveGame(look) : ({ x: false, y: false })
    /** The emote packs one has: those can be put into a clip. */
    readonly property var packs: Pieces.packs(Chiaki.emotes).filter((p) => p.id === "free" || (Chiaki.skins && Chiaki.skins.emotePackOwned(p.id)))
    property string packId: "free"
    readonly property var pack: packs.find((p) => p.id === packId) || packs[0]

    /** The look changed: the picture, the sound, and the next clip's choices with it. */
    function changed() {
        rev++;
        if (!editor)
            return;
        editor.look = JSON.stringify(look);
        editor.keep(scene.keepLook(look));
    }
    function set(key, value) {
        look[key] = value;
        changed();
    }
    function take(what, index) {
        held = what;
        heldIndex = index === undefined ? -1 : index;
    }
    function heldEmote() {
        return rev >= 0 && held === "added" ? look.added[heldIndex] : undefined;
    }
    /** Of this clip's shape: "padsAt", "padsSize", "padsOwn" of a wide one or an upright one. */
    function pads(key) {
        return scene.padKey(look, key);
    }
    function emotePicture(id, emote) {
        if (id === "free")
            return "qrc:/emotes/free/" + emote + ".svg";
        return Chiaki.emotes ? (Chiaki.emotes.revision, Chiaki.emotes.picture(id, emote)) : "";
    }
    function addEmote(index) {
        editor.pause();
        const at = editor.position;
        const n = scene.addEmote(look, pack.id, index, at);
        if (n < 0)
            return;
        take("added", n);
        changed();
        // Its motion comes out of nothing: a moment later it is there to be moved
        editor.seek(Math.min(editor.length, at + 700));
    }
    function removeEmote(index) {
        look.added.splice(index, 1);
        take("");
        changed();
    }
    onReadyChanged: {
        over = ready ? new scene.ClipOver(JSON.parse(editor.info)) : null;
        rev++;
    }

    function show(id) {
        pickClip(id);
        if (editor)
            open();
    }

    function pickClip(id) {
        if (editor && clipId === id)
            return;
        const next = Chiaki.clips.open(id);
        if (!next)
            return;
        drop();
        clipId = id;
        editor = next;
        // Last time's choices; what belongs to one clip only begins anew
        look = scene.readLook(next.savedLook, next.mayLeaveOutMark);
        changed();
    }

    function drop() {
        const old = editor;
        editor = null;
        clipId = "";
        said = "";
        madeFile = "";
        take("");
        if (old)
            old.close();
    }

    function removeClip(id) {
        const at = kept.findIndex((c) => c.id === id);
        const next = kept[at + 1] || kept[at - 1];
        if (id === clipId) {
            if (next)
                pickClip(next.id);
            else
                close();
        }
        Chiaki.clips.remove(id);
    }

    function time(ms) {
        const s = Math.round(ms / 1000);
        return Math.floor(s / 60) + ":" + String(s % 60).padStart(2, "0");
    }

    kind: "app"
    iconName: "clip"
    kicker: !ready ? "" : editor.game && editor.people ? qsTr("%1 with %2").arg(editor.game).arg(editor.people)
                                                       : editor.people ? qsTr("With %1").arg(editor.people) : editor.game
    title: qsTr("Your clip")
    size: "editor"
    bodyBesideBadge: false
    glowColour: Qt.rgba(140 / 255, 82 / 255, 1, 0.26)
    kickerColour: "#cdb6ff"
    primaryText: making ? "" : qsTr("Save video…")
    primaryEnabled: ready
    primaryCloses: false
    secondaryText: making ? qsTr("Stop") : qsTr("Close")
    tertiaryText: madeFile.toString().length > 0 && !making ? qsTr("Show in folder") : ""
    tertiaryCloses: false
    cancelWith: "secondary"
    // Stop while the video is made: the dialog stays
    secondaryCloses: !making
    onSecondaryChosen: if (making) editor.stopVideo()
    onPrimaryChosen: {
        editor.pause();
        saveDialog.selectedFile = editor.suggestedFile;
        saveDialog.open();
    }
    onTertiaryChosen: Chiaki.clips.showFolder(madeFile)
    onAboutToShow: if (Chiaki.session) Chiaki.window.grabInput()
    onClosed: {
        drop();
        if (Chiaki.session)
            Chiaki.window.releaseInput();
    }

    /** What the ring reaches in the body: everything one can choose, in reading order (a controller, a remote). */
    readonly property var options: {
        if (!ready || rev < 0)
            return [];
        const list = ["play", "wide", "upright"];
        if (upright)
            list.push("layout0", "layout1", "layout2");
        list.push("tab:people", "tab:picture", "tab:extras", "tab:sound");
        const things = [["cam", anyCams], ["pad", anyPads], ["voice", anyVoices]].filter((t) => t[1]).map((t) => t[0]);
        if (tab === "people") {
            if (players.length > 1)
                list.push(...things.map((t) => "all:" + t));
            for (const p of players)
                list.push(...things.filter((t) => p[t]).map((t) => "has:" + t + ":" + p.slot));
            list.push("names");
        } else if (tab === "picture") {
            list.push("step:zoom");
            if (upright && look.layout === scene.FRIENDS)
                list.push("step:height");
            if (canMove.x)
                list.push("step:x");
            if (canMove.y)
                list.push("step:y");
            if (!upright && anyCams)
                list.push("step:camsAt", "step:camsSize");
            if (anyPads) {
                if (anyCams && !(upright && look.layout === scene.GAME))
                    list.push("where");
                if (!scene.padsOnCams(look))
                    list.push("step:" + pads("padsAt"));
                list.push("step:" + pads("padsSize"));
            }
        } else if (tab === "extras") {
            list.push("text");
            if (info.emotes.length > 0)
                list.push("emotes");
            for (let i = 0; i < 8; i++)
                list.push("add" + i);
            for (let i = 0; i < look.added.length; i++)
                list.push("added" + i);
            if (info.entrances.length > 0)
                list.push("entrances");
            if (editor.mayLeaveOutMark)
                list.push("mark");
        } else {
            list.push("step:game");
            if (anyVoices)
                list.push("step:voice");
            list.push("step:extra");
        }
        if (kept.length > 1) {
            for (const c of kept)
                list.push("clip" + c.id);
        }
        return list;
    }
    picks: options.length
    onPicked: (index) => act(options[index])
    function ringed(name) {
        return ringShown && dialog.pick >= 0 && options[dialog.pick] === name;
    }

    /** Every choice by its name: a click, and Cross where the ring is. A number goes on to its next step, and round again. */
    function act(name) {
        if (!ready || making)
            return;
        const steps = { zoom: [1, 1.25, 1.5, 2, 2.5, 3], height: [0.4, 0.5, 0.578, 0.66, 0.75], x: [0, 0.25, 0.5, 0.75, 1], y: [0, 0.25, 0.5, 0.75, 1],
                        camsSize: [0.6, 0.8, 1, 1.25, 1.6], padsSize: [0.6, 0.8, 1, 1.25, 1.6], upPadsSize: [0.6, 0.8, 1, 1.25, 1.6],
                        camsAt: [0, 1, 2, 3, 4, 5], padsAt: [0, 1, 2, 3, 4, 5], upPadsAt: [0, 1, 2, 3, 4, 5],
                        game: [0, 25, 50, 75, 100, 125, 150], voice: [0, 25, 50, 75, 100, 125, 150], extra: [0, 25, 50, 75, 100, 125, 150] };
        const parts = name.split(":");
        if (name === "play")
            editor.playing ? editor.pause() : editor.play();
        else if (name === "wide" || name === "upright") {
            take("");
            set("format", name === "upright" ? 1 : 0);
        } else if (name.startsWith("layout")) {
            take("");
            set("layout", parseInt(name.slice(6)));
        } else if (name.startsWith("clip"))
            dialog.pickClip(name.slice(4));
        else if (parts[0] === "tab")
            tab = parts[1];
        else if (parts[0] === "all") {
            const those = players.filter((p) => p[parts[1]]).map((p) => p.slot);
            scene.setAll(look, parts[1], scene.howMany(look, parts[1], those) !== 1);
            changed();
        } else if (parts[0] === "has") {
            const slot = parseInt(parts[2]);
            scene.setOn(look, parts[1], slot, !scene.hasOn(look, parts[1], slot), slots);
            changed();
        } else if (parts[0] === "step") {
            const all = steps[parts[1]];
            set(parts[1], all[(all.findIndex((v) => v > look[parts[1]] + 0.001) + all.length) % all.length]);
        } else if (name === "names")
            set("names", (look.names + 1) % 3);
        else if (name === "where")
            set(pads("padsOwn"), !look[pads("padsOwn")]);
        else if (name === "text")
            words.forceActiveFocus(Qt.MouseFocusReason);
        else if (name.startsWith("added")) {
            const i = parseInt(name.slice(5));
            editor.pause();
            take("added", i);
            editor.seek(Math.min(editor.length, look.added[i].ms + 700));
        } else if (name.startsWith("add"))
            addEmote(parseInt(name.slice(3)));
        else
            set(name, !look[name]);
    }

    FileDialog {
        id: saveDialog
        title: qsTr("Save the video")
        fileMode: FileDialog.SaveFile
        currentFolder: StandardPaths.writableLocation(StandardPaths.MoviesLocation)
        nameFilters: [qsTr("Videos (*.mp4)")]
        defaultSuffix: "mp4"
        onAccepted: {
            dialog.said = "";
            dialog.madeFile = "";
            if (dialog.editor)
                dialog.editor.makeVideo(selectedFile);
        }
    }

    Connections {
        target: dialog.editor
        function onVideoDone(file) {
            dialog.madeFile = file;
            dialog.said = qsTr("Saved. Share it wherever you like.");
        }
        function onVideoFailed(why) {
            dialog.said = why;
        }
    }

    /** One of a few: a rounded card, lit when chosen, with the ring of the keys around it. */
    component Choice: Rectangle {
        property bool on: false
        property string name: ""
        property alias area: mouse
        radius: 14
        color: on ? Qt.rgba(140 / 255, 82 / 255, 1, 0.2) : mouse.containsMouse ? Qt.rgba(1, 1, 1, 0.05) : C.Theme.field
        border.width: dialog.ringed(name) ? 2 : 1.5
        border.color: dialog.ringed(name) ? C.Theme.focus : on ? C.Theme.brandFrom : C.Theme.lineStrong
        MouseArea {
            id: mouse
            anchors.fill: parent
            hoverEnabled: true
            enabled: !dialog.making
            cursorShape: Qt.PointingHandCursor
            onClicked: dialog.act(parent.name)
        }
    }

    component SwitchLine: Item {
        property string name: ""
        property string title: ""
        property string words: ""
        width: parent ? parent.width : 300
        height: 54
        Rectangle {
            anchors.fill: parent
            anchors.margins: 2
            radius: 10
            color: "transparent"
            border.width: dialog.ringed(parent.name) ? 2 : 0
            border.color: C.Theme.focus
        }
        Column {
            anchors { left: parent.left; leftMargin: 8; right: knob.left; rightMargin: 12; verticalCenter: parent.verticalCenter }
            spacing: 1
            Text { width: parent.width; text: title; textFormat: Text.PlainText; elide: Text.ElideRight; font.pixelSize: 14; font.bold: true; color: C.Theme.text }
            Text { width: parent.width; text: words; textFormat: Text.PlainText; elide: Text.ElideRight; font.pixelSize: 12; color: C.Theme.textDim }
        }
        C.Toggle {
            id: knob
            anchors { right: parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter }
            focusPolicy: Qt.NoFocus
            enabled: !dialog.making
            checked: dialog.rev >= 0 && dialog.look[parent.name] === true
            onToggled: dialog.set(parent.name, checked)
            Accessible.name: parent.title
        }
    }

    /** A card of choices with its heading. */
    component Part: Rectangle {
        property string iconName: ""
        property string title: ""
        default property alias rows: column.data
        width: parent ? parent.width : 300
        height: column.implicitHeight + 24
        radius: 16
        color: Qt.rgba(1, 1, 1, 0.025)
        border.width: 1
        border.color: C.Theme.line
        Column {
            id: column
            anchors { left: parent.left; right: parent.right; top: parent.top; leftMargin: 14; rightMargin: 14; topMargin: 12 }
            spacing: 8
            Row {
                spacing: 9
                visible: parent.parent.title.length > 0
                C.Icon { anchors.verticalCenter: parent.verticalCenter; iconName: parent.parent.parent.iconName; size: 18; color: C.Theme.headingSoft }
                Text { text: parent.parent.parent.title; textFormat: Text.PlainText; font.pixelSize: 14; font.weight: Font.ExtraBold; color: C.Theme.text }
            }
        }
    }

    /** A choice's name with its control at the right. */
    component Line: Item {
        property string name: ""
        property string title: ""
        default property alias control: holder.data
        width: parent ? parent.width : 300
        height: Math.max(34, holder.height)
        Rectangle {
            anchors { fill: parent; margins: -3 }
            radius: 10
            color: "transparent"
            border.width: dialog.ringed(parent.name) ? 2 : 0
            border.color: C.Theme.focus
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: parent.title
            textFormat: Text.PlainText
            font.pixelSize: 13
            font.bold: true
            color: C.Theme.textSoft
        }
        Item {
            id: holder
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
            width: childrenRect.width
            height: childrenRect.height
        }
    }

    /** A number of the look on a line, in percent. */
    component Amount: Line {
        id: amount
        property string key: ""
        property real low: 0
        property real high: 1
        /** Kept as a part of one (zoom, a size), not as percent (a volume). */
        property bool part: true
        property bool said: true
        signal changedByHand()
        name: "step:" + key
        C.ValueSlider {
            width: Math.min(232, amount.width - 96)
            focusPolicy: Qt.NoFocus
            enabled: !dialog.making
            from: Math.round(amount.low * 100)
            to: Math.round(amount.high * 100)
            stepSize: amount.key === "x" || amount.key === "y" || amount.key === "height" ? 1 : 5
            value: dialog.rev >= 0 ? Math.round(dialog.look[amount.key] * (amount.part ? 100 : 1)) : 0
            valueWidth: 46
            valueText: amount.said ? Math.round(value) + " %" : " "
            onMoved: {
                amount.changedByHand();
                dialog.set(amount.key, amount.part ? value / 100 : Math.round(value));
            }
            Accessible.name: amount.title
        }
    }

    /** A small picture of the picture: the six places something can stand. */
    component Spots: Rectangle {
        id: spots
        property int at: -1
        signal chosen(int index)
        width: dialog.upright ? 70 : 108
        height: dialog.upright ? 92 : 61
        radius: 9
        color: "#0b0820"
        border.width: 1.5
        border.color: C.Theme.lineStrong
        Grid {
            anchors { fill: parent; margins: 5 }
            columns: 3
            spacing: 3
            Repeater {
                model: [qsTr("Top left"), qsTr("Top middle"), qsTr("Top right"), qsTr("Bottom left"), qsTr("Bottom middle"), qsTr("Bottom right")]
                Rectangle {
                    required property int index
                    required property string modelData
                    width: (spots.width - 16) / 3
                    height: (spots.height - 13) / 2
                    radius: 4
                    color: Qt.rgba(1, 1, 1, spot.containsMouse ? 0.2 : 0.08)
                    gradient: index === spots.at ? lit : null
                    Gradient {
                        id: lit
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0; color: C.Theme.brandFrom }
                        GradientStop { position: 1; color: C.Theme.brandTo }
                    }
                    MouseArea {
                        id: spot
                        anchors.fill: parent
                        hoverEnabled: true
                        enabled: !dialog.making
                        cursorShape: Qt.PointingHandCursor
                        onClicked: spots.chosen(parent.index)
                    }
                    Accessible.role: Accessible.RadioButton
                    Accessible.name: modelData
                    Accessible.checked: index === spots.at
                }
            }
        }
    }

    /** Somebody's webcam, controller or voice: on, off, or (everybody's) some of them. */
    component Has: Rectangle {
        id: has
        property string name: ""
        property string iconName: ""
        property string words: ""
        property real on: 1
        width: 46
        height: 40
        radius: 12
        color: on === 1 ? Qt.rgba(140 / 255, 82 / 255, 1, 0.26) : on > 0 ? Qt.rgba(140 / 255, 82 / 255, 1, 0.1) : Qt.rgba(1, 1, 1, 0.04)
        border.width: dialog.ringed(name) ? 2 : hover.containsMouse ? 1.5 : 0
        border.color: dialog.ringed(name) ? C.Theme.focus : C.Theme.brandFrom
        C.Icon { anchors.centerIn: parent; iconName: has.iconName; size: 20; color: has.on > 0 ? "#e4d8ff" : "#6d6790" }
        Rectangle { visible: has.on === 0; anchors.centerIn: parent; width: 26; height: 2; radius: 1; rotation: -45; antialiasing: true; color: "#a9a3cc" }
        MouseArea {
            id: hover
            anchors.fill: parent
            hoverEnabled: true
            enabled: !dialog.making
            cursorShape: Qt.PointingHandCursor
            onClicked: dialog.act(has.name)
        }
        Accessible.role: Accessible.CheckBox
        Accessible.name: words
        Accessible.checked: on === 1
    }

    component Hint: Text {
        width: parent ? parent.width : 300
        textFormat: Text.PlainText
        wrapMode: Text.WordWrap
        font.pixelSize: 12
        color: C.Theme.textDim
    }

    Item {
        id: page
        width: parent ? parent.width : 1000
        readonly property bool beside: width >= 720
        readonly property real sideWidth: beside ? Math.min(366, width * 0.38) : width
        height: beside ? Math.max(stage.height, side.height) : stage.height + 18 + side.height

        // ---------------------------------------------------------------- the clip itself
        Column {
            id: stage
            width: page.beside ? page.width - page.sideWidth - 26 : page.width
            spacing: 14

            Rectangle {
                id: box
                width: parent.width
                height: Math.max(200, Math.min(width * 9 / 16, (dialog.parent ? dialog.parent.height : 800) - (dialog.kept.length > 1 ? 440 : 330)))
                radius: 16
                color: "#08061a"
                clip: true

                ClipView {
                    anchors.fill: parent
                    editor: dialog.editor
                }

                C.Shimmer {
                    anchors.fill: parent
                    radius: 16
                    waiting: !dialog.ready && !(dialog.editor && dialog.editor.problem)
                }

                Text {
                    anchors.centerIn: parent
                    width: parent.width - 40
                    visible: !!dialog.editor && dialog.editor.problem.length > 0
                    text: dialog.editor ? dialog.editor.problem : ""
                    textFormat: Text.PlainText
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    font.pixelSize: 15
                    color: C.Theme.textSoft
                }

                // What one has taken hold of: a frame, its name, a corner to make it larger or smaller
                Rectangle {
                    id: grab
                    readonly property var at: dialog.rev >= 0 && dialog.over && dialog.held && dialog.ready && !dialog.editor.playing && !dialog.making
                                              ? dialog.over.box(dialog.look, dialog.held, dialog.heldIndex, dialog.over.info.startMs + dialog.editor.position) : null
                    visible: !!at
                    x: at ? touch.padLeft + at.x * touch.k - 6 : 0
                    y: at ? touch.padTop + at.y * touch.k - 6 : 0
                    width: at ? at.w * touch.k + 12 : 0
                    height: at ? at.h * touch.k + 12 : 0
                    radius: 12
                    color: Qt.rgba(140 / 255, 82 / 255, 1, 0.12)
                    border.width: 2
                    border.color: "#b79bff"
                    Rectangle {
                        x: 0
                        y: grab.y < 34 ? parent.height + 4 : -height - 4
                        width: label.implicitWidth + 20
                        height: 24
                        radius: 8
                        color: "#8c52ff"
                        Text {
                            id: label
                            anchors.centerIn: parent
                            text: dialog.held === "pads" ? qsTr("Controllers") : dialog.held === "cams" ? qsTr("Webcams") : qsTr("Emote")
                            font.pixelSize: 12
                            font.weight: Font.ExtraBold
                            color: "white"
                        }
                    }
                    Rectangle { x: parent.width - 9; y: -9; width: 18; height: 18; radius: 9; color: "white"; border.width: 4; border.color: "#8c52ff" }
                }

                // A click plays and pauses. In a clip that stands still the webcams, the controllers and added emotes can
                // be taken and dragged; everywhere else the game is, where not all of it shows. The wheel zooms it
                MouseArea {
                    id: touch
                    anchors.fill: parent
                    enabled: dialog.ready && !dialog.making && !!dialog.over
                    hoverEnabled: true
                    readonly property real sceneW: dialog.upright ? 1080 : 1920
                    readonly property real sceneH: dialog.upright ? 1920 : 1080
                    readonly property real k: Math.min(width / sceneW, height / sceneH)
                    readonly property real padLeft: (width - sceneW * k) / 2
                    readonly property real padTop: (height - sceneH * k) / 2
                    property var grip: null
                    function point(mouse) { return Qt.point((mouse.x - padLeft) / k, (mouse.y - padTop) / k); }
                    function onCorner(mouse) { return grab.visible && Math.hypot(mouse.x - (grab.x + grab.width), mouse.y - grab.y) < 16; }
                    function sizeKey() { return dialog.held === "cams" ? "camsSize" : dialog.pads("padsSize"); }
                    cursorShape: grip && grip.moved ? Qt.ClosedHandCursor : dialog.ready && onCorner({ x: mouseX, y: mouseY }) ? Qt.SizeBDiagCursor
                               : dialog.canMove.x || dialog.canMove.y ? Qt.OpenHandCursor : Qt.PointingHandCursor
                    onPressed: (mouse) => {
                        const p = point(mouse), look = dialog.look;
                        const corner = onCorner(mouse);
                        const on = corner ? { what: dialog.held, index: dialog.heldIndex }
                                 : dialog.editor.playing ? { what: "game", index: -1 } : dialog.over.at(look, p.x, p.y, dialog.over.info.startMs + dialog.editor.position);
                        const e = on.what === "added" ? look.added[on.index] : null;
                        grip = { what: on.what, index: on.index, corner: corner, p: p, at: Qt.point(mouse.x, mouse.y), x: look.x, y: look.y, moved: false,
                                 size: !corner ? 1 : e ? e.size : look[sizeKey()], box: corner ? grab.at : null,
                                 dx: e ? e.x * sceneW - p.x : 0, dy: e ? e.y * sceneH - p.y : 0 };
                    }
                    onPositionChanged: (mouse) => {
                        if (!grip || (!grip.moved && Math.hypot(mouse.x - grip.at.x, mouse.y - grip.at.y) < 6))
                            return;
                        const p = point(mouse), look = dialog.look;
                        if (!grip.moved && grip.what !== "game")
                            dialog.take(grip.what, grip.index);
                        grip.moved = true;
                        const e = grip.what === "added" ? look.added[grip.index] : null;
                        if (grip.corner) {
                            // As much larger as the corner is further from the middle of the frame
                            const mx = grip.box.x + grip.box.w / 2, my = grip.box.y + grip.box.h / 2;
                            const by = Math.hypot(p.x - mx, p.y - my) / (Math.hypot(grip.p.x - mx, grip.p.y - my) || 1);
                            const range = e ? scene.EMOTE_SIZE : scene.SIZE;
                            const size = Math.max(range[0], Math.min(range[1], grip.size * by));
                            if (e)
                                e.size = size;
                            else
                                look[sizeKey()] = size;
                        } else if (e) {
                            e.x = Math.max(0.03, Math.min(0.97, (p.x + grip.dx) / sceneW));
                            e.y = Math.max(0.03, Math.min(0.97, (p.y + grip.dy) / sceneH));
                        } else if (grip.what === "game")
                            dialog.over.moveGame(look, grip.x, grip.y, p.x - grip.p.x, p.y - grip.p.y);
                        else
                            look[grip.what === "cams" ? "camsAt" : dialog.pads("padsAt")] = scene.placeAt(p.x / sceneW, p.y / sceneH);
                        dialog.changed();
                    }
                    onReleased: {
                        const was = grip;
                        grip = null;
                        if (!was || was.moved || was.corner)
                            return;
                        // A click: on something that can be taken it is taken; on the game what one had is let go, or it plays
                        if (was.what !== "game") {
                            dialog.take(was.what, was.index);
                            dialog.tab = was.what === "added" ? "extras" : "picture";
                        } else if (dialog.held && !dialog.editor.playing)
                            dialog.take("");
                        else
                            dialog.act("play");
                    }
                    onCanceled: grip = null
                    onWheel: (wheel) => {
                        dialog.set("zoom", Math.max(scene.ZOOM[0], Math.min(scene.ZOOM[1], dialog.look.zoom * Math.exp(wheel.angleDelta.y * 0.0012))));
                    }
                }

                Rectangle {
                    anchors.centerIn: parent
                    width: 64
                    height: 64
                    radius: 32
                    visible: dialog.ready && !dialog.editor.playing && !dialog.making
                    color: Qt.rgba(12 / 255, 9 / 255, 30 / 255, 0.66)
                    border.width: 2
                    border.color: dialog.ringed("play") ? C.Theme.focus : Qt.rgba(1, 1, 1, 0.85)
                    C.Icon {
                        anchors.centerIn: parent
                        anchors.horizontalCenterOffset: 2
                        iconName: "play"
                        size: 26
                    }
                }

                // The video being made
                Rectangle {
                    anchors.fill: parent
                    visible: dialog.making
                    color: Qt.rgba(8 / 255, 6 / 255, 22 / 255, 0.72)
                    Column {
                        anchors.centerIn: parent
                        width: Math.min(300, parent.width - 48)
                        spacing: 12
                        Text {
                            width: parent.width
                            horizontalAlignment: Text.AlignHCenter
                            textFormat: Text.PlainText
                            text: qsTr("Making the video… %1 %").arg(Math.round(100 * Math.max(0, dialog.editor ? dialog.editor.progress : 0)))
                            font.pixelSize: 15
                            font.bold: true
                            color: C.Theme.text
                        }
                        Rectangle {
                            width: parent.width
                            height: 6
                            radius: 3
                            color: Qt.rgba(1, 1, 1, 0.16)
                            Rectangle {
                                height: 6
                                radius: 3
                                width: parent.width * Math.max(0.02, dialog.editor ? dialog.editor.progress : 0)
                                gradient: Gradient {
                                    orientation: Gradient.Horizontal
                                    GradientStop { position: 0; color: C.Theme.brandFrom }
                                    GradientStop { position: 1; color: C.Theme.brandTo }
                                }
                            }
                        }
                    }
                }
            }

            // ------------------------------------------------------------ what of it: two ends to drag
            Item {
                id: cut
                width: parent.width
                height: 50
                enabled: dialog.ready && !dialog.making
                readonly property real inset: 48
                readonly property real span: width - 2 * inset
                readonly property int length: dialog.ready ? Math.max(1, dialog.editor.length) : 1
                function xOf(ms) { return inset + span * ms / length; }
                function msOf(x) { return Math.round((x - inset) / span * length); }

                Text {
                    anchors { left: parent.left; verticalCenter: parent.verticalCenter }
                    textFormat: Text.PlainText
                    text: dialog.ready ? dialog.time(dialog.editor.from) : ""
                    font.pixelSize: 13
                    font.bold: true
                    color: C.Theme.textSoft
                }
                Text {
                    anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                    textFormat: Text.PlainText
                    text: dialog.ready ? dialog.time(dialog.editor.to) : ""
                    font.pixelSize: 13
                    font.bold: true
                    color: C.Theme.textSoft
                }

                Rectangle {
                    x: cut.inset
                    width: cut.span
                    height: parent.height
                    radius: 10
                    color: "#08061a"
                    clip: true
                    Row {
                        anchors.fill: parent
                        Repeater {
                            model: dialog.editor ? dialog.editor.strip : []
                            Image {
                                required property string modelData
                                width: cut.span / 12
                                height: cut.height
                                source: modelData
                                fillMode: Image.PreserveAspectCrop
                            }
                        }
                    }
                }
                MouseArea {
                    x: cut.inset
                    width: cut.span
                    height: parent.height
                    onPressed: (mouse) => dialog.editor.seek(cut.msOf(mouse.x + cut.inset))
                    onPositionChanged: (mouse) => dialog.editor.seek(cut.msOf(mouse.x + cut.inset))
                }
                // What is left out, darker
                Rectangle {
                    x: cut.inset
                    width: dialog.ready ? cut.xOf(dialog.editor.from) - cut.inset : 0
                    height: parent.height
                    color: Qt.rgba(8 / 255, 6 / 255, 22 / 255, 0.74)
                }
                Rectangle {
                    x: dialog.ready ? cut.xOf(dialog.editor.to) : 0
                    width: cut.inset + cut.span - x
                    visible: dialog.ready
                    height: parent.height
                    color: Qt.rgba(8 / 255, 6 / 255, 22 / 255, 0.74)
                }
                Rectangle {
                    visible: dialog.ready
                    x: dialog.ready ? cut.xOf(dialog.editor.from) : 0
                    width: dialog.ready ? cut.xOf(dialog.editor.to) - x : 0
                    height: parent.height
                    radius: 10
                    color: "transparent"
                    border.width: 3
                    border.color: C.Theme.brandFrom
                }
                Rectangle {
                    visible: dialog.ready
                    x: dialog.ready ? cut.xOf(dialog.editor.position) - 1.5 : 0
                    y: -2
                    width: 3
                    height: parent.height + 4
                    radius: 1.5
                    color: "white"
                }
                Repeater {
                    model: 2
                    Rectangle {
                        id: handle
                        required property int index
                        visible: dialog.ready
                        x: dialog.ready ? cut.xOf(index ? dialog.editor.to : dialog.editor.from) - (index ? width : 0) : 0
                        width: 14
                        height: cut.height
                        radius: 7
                        color: C.Theme.brandFrom
                        Row {
                            anchors.centerIn: parent
                            spacing: 2
                            Repeater { model: 2; Rectangle { width: 1.5; height: 16; color: Qt.rgba(1, 1, 1, 0.9) } }
                        }
                        MouseArea {
                            anchors.fill: parent
                            anchors.margins: -8
                            cursorShape: Qt.SizeHorCursor
                            preventStealing: true
                            onPositionChanged: (mouse) => {
                                const ms = cut.msOf(mapToItem(cut, mouse.x, 0).x);
                                if (handle.index)
                                    dialog.editor.to = ms;
                                else
                                    dialog.editor.from = ms;
                            }
                        }
                    }
                }
            }

            // ------------------------------------------------------------ the other ones
            Column {
                width: parent.width
                visible: dialog.kept.length > 1
                spacing: 8

                Text {
                    text: qsTr("Your clips")
                    font.pixelSize: 13
                    font.bold: true
                    color: C.Theme.textSoft
                }

                ListView {
                    id: shelf
                    width: parent.width
                    height: 76
                    orientation: ListView.Horizontal
                    spacing: 10
                    clip: true
                    model: dialog.kept
                    delegate: Rectangle {
                        id: one
                        required property var modelData
                        readonly property string name: "clip" + modelData.id
                        readonly property bool on: dialog.clipId === modelData.id
                        width: 135
                        height: 76
                        radius: 12
                        color: "#08061a"
                        clip: true
                        Image {
                            anchors.fill: parent
                            source: one.modelData.thumb || ""
                            fillMode: Image.PreserveAspectCrop
                            opacity: one.on || over.containsMouse ? 1 : 0.62
                        }
                        Rectangle {
                            anchors.fill: parent
                            radius: 12
                            color: "transparent"
                            border.width: one.on || dialog.ringed(one.name) ? 2 : 1
                            border.color: dialog.ringed(one.name) ? C.Theme.focus : one.on ? C.Theme.brandFrom : C.Theme.lineStrong
                        }
                        MouseArea {
                            id: over
                            anchors.fill: parent
                            hoverEnabled: true
                            enabled: !dialog.making
                            cursorShape: Qt.PointingHandCursor
                            onClicked: dialog.pickClip(one.modelData.id)
                        }
                        Rectangle {
                            anchors { right: parent.right; bottom: parent.bottom; margins: 6 }
                            width: seconds.implicitWidth + 12
                            height: 18
                            radius: 9
                            color: Qt.rgba(0, 0, 0, 0.66)
                            Text { id: seconds; anchors.centerIn: parent; textFormat: Text.PlainText; text: dialog.time((one.modelData.seconds || 0) * 1000); font.pixelSize: 11; font.bold: true; color: "white" }
                        }
                        C.IconButton {
                            anchors { right: parent.right; top: parent.top; margins: 4 }
                            visible: over.containsMouse || hovered
                            small: true
                            iconName: "trash"
                            tip: qsTr("Remove this clip")
                            enabled: !dialog.making
                            onClicked: dialog.removeClip(one.modelData.id)
                        }
                    }
                }
            }
        }

        // ---------------------------------------------------------------- what it becomes
        Column {
            id: side
            x: page.beside ? page.width - page.sideWidth : 0
            y: page.beside ? 0 : stage.height + 18
            width: page.sideWidth
            spacing: 14

            Row {
                width: parent.width
                spacing: 10
                Repeater {
                    model: [{ name: "wide", title: qsTr("Wide"), words: qsTr("YouTube, TV"), w: 26, h: 15 },
                            { name: "upright", title: qsTr("Upright"), words: qsTr("Shorts, Reels"), w: 15, h: 26 }]
                    Choice {
                        required property var modelData
                        name: modelData.name
                        on: dialog.upright === (modelData.name === "upright")
                        width: (side.width - 10) / 2
                        height: 58
                        Accessible.role: Accessible.RadioButton
                        Accessible.name: modelData.title
                        Accessible.checked: on
                        Rectangle {
                            id: shape
                            anchors { verticalCenter: parent.verticalCenter; horizontalCenter: parent.left; horizontalCenterOffset: 27 }
                            width: modelData.w
                            height: modelData.h
                            radius: 3
                            color: "transparent"
                            border.width: 2
                            border.color: C.Theme.text
                        }
                        Column {
                            anchors { left: parent.left; leftMargin: 50; right: parent.right; rightMargin: 6; verticalCenter: parent.verticalCenter }
                            Text { width: parent.width; textFormat: Text.PlainText; text: modelData.title; elide: Text.ElideRight; font.pixelSize: 14; font.weight: Font.ExtraBold; color: C.Theme.text }
                            Text { width: parent.width; textFormat: Text.PlainText; text: modelData.words; elide: Text.ElideRight; font.pixelSize: 11; color: C.Theme.textDim }
                        }
                    }
                }
            }

            // An upright one's layouts, each a small picture of this clip
            Row {
                width: parent.width
                spacing: 8
                visible: dialog.upright
                Repeater {
                    model: [qsTr("Friends"), qsTr("Whole game"), qsTr("Game only")]
                    Choice {
                        id: card
                        required property string modelData
                        required property int index
                        name: "layout" + index
                        on: dialog.rev >= 0 && dialog.look.layout === index
                        width: Math.min(132, (side.width - 16) / 3)
                        height: width * 1.36 + 28
                        Accessible.role: Accessible.RadioButton
                        Accessible.name: modelData
                        Accessible.checked: on
                        Rectangle {
                            id: shot
                            anchors { top: parent.top; topMargin: 6; horizontalCenter: parent.horizontalCenter }
                            height: parent.height - 34
                            width: height * 9 / 16
                            radius: 7
                            color: "transparent"
                            clip: true
                            Image {
                                id: small
                                anchors.fill: parent
                                source: dialog.editor && dialog.editor.layouts[card.index] ? dialog.editor.layouts[card.index] : ""
                                fillMode: Image.PreserveAspectCrop
                                mipmap: true
                            }
                            C.Shimmer { anchors.fill: parent; radius: 7; waiting: small.status !== Image.Ready }
                        }
                        Text {
                            anchors { bottom: parent.bottom; bottomMargin: 7; horizontalCenter: parent.horizontalCenter }
                            textFormat: Text.PlainText
                            text: card.modelData
                            font.pixelSize: 11
                            font.bold: true
                            color: card.on ? C.Theme.text : C.Theme.textSoft
                        }
                    }
                }
            }

            // What is in it: four pages
            C.Segmented {
                id: tabs
                width: parent.width
                readonly property var pages: ["people", "picture", "extras", "sound"]
                model: [qsTr("People"), qsTr("Picture"), qsTr("Extras"), qsTr("Sound")]
                currentIndex: pages.indexOf(dialog.tab)
                enabled: !dialog.making
                onActivated: (index) => dialog.tab = pages[index]
                Rectangle {
                    anchors { fill: parent; margins: -3 }
                    radius: 14
                    color: "transparent"
                    border.width: 2
                    border.color: C.Theme.focus
                    visible: tabs.pages.some((n) => dialog.ringed("tab:" + n))
                }
            }

            // -------------------------------------------------------- People: who is in it with what, and their names
            Part {
                visible: dialog.tab === "people" && dialog.ready && (dialog.anyCams || dialog.anyPads || dialog.anyVoices)
                Grid {
                    id: who
                    width: parent.width
                    readonly property var things: [{ key: "cam", icon: "camera", title: qsTr("Webcam"), any: dialog.anyCams }, { key: "pad", icon: "gamepad", title: qsTr("Controller"), any: dialog.anyPads },
                                                   { key: "voice", icon: "mic", title: qsTr("Voice"), any: dialog.anyVoices }].filter((t) => t.any)
                    readonly property real nameWidth: width - things.length * 54
                    columns: things.length + 1
                    columnSpacing: 8
                    rowSpacing: 7
                    verticalItemAlignment: Grid.AlignVCenter

                    Item { width: who.nameWidth; height: 14 }
                    Repeater {
                        model: who.things
                        Item {
                            id: column
                            required property var modelData
                            width: 46
                            height: 14
                            Text {
                                anchors.centerIn: parent
                                width: 54
                                horizontalAlignment: Text.AlignHCenter
                                textFormat: Text.PlainText
                                text: column.modelData.title
                                font.pixelSize: 10
                                // A system's wide letters (Linux) must not run into the next column's
                                fontSizeMode: Text.HorizontalFit
                                minimumPixelSize: 7
                                font.bold: true
                                color: C.Theme.textDim
                            }
                        }
                    }
                    Text {
                        visible: dialog.players.length > 1
                        width: who.nameWidth
                        text: qsTr("Everybody")
                        font.pixelSize: 15
                        font.weight: Font.ExtraBold
                        color: C.Theme.text
                    }
                    Repeater {
                        model: dialog.players.length > 1 ? who.things : []
                        Has {
                            required property var modelData
                            name: "all:" + modelData.key
                            iconName: modelData.icon
                            words: qsTr("Everybody: %1").arg(modelData.title)
                            on: dialog.rev >= 0 ? scene.howMany(dialog.look, modelData.key, dialog.players.filter((p) => p[modelData.key]).map((p) => p.slot)) : 1
                        }
                    }
                }
                Rectangle { width: parent.width; height: 1; color: C.Theme.line; visible: dialog.players.length > 1 }
                Repeater {
                    model: dialog.players
                    Item {
                        id: person
                        required property var modelData
                        readonly property string plate: dialog.rev >= 0 && dialog.look.names === scene.PLATES ? modelData.plate || "" : ""
                        width: parent.width
                        height: 44
                        C.Avatar {
                            id: avatar
                            x: 7
                            anchors.verticalCenter: parent.verticalCenter
                            width: 30
                            height: 30
                            source: person.modelData.avatar || ""
                            name: person.modelData.name
                        }
                        C.Nameplate {
                            anchors.centerIn: avatar
                            plateId: person.plate
                            radius: 15
                        }
                        Column {
                            anchors { left: avatar.right; leftMargin: 15; verticalCenter: parent.verticalCenter }
                            C.NameText {
                                text: person.modelData.name || qsTr("Player")
                                plateId: person.plate
                                pixelSize: 15
                                weight: Font.ExtraBold
                                maxWidth: who.nameWidth - 62
                            }
                            Text { visible: !!person.modelData.self; text: qsTr("You"); font.pixelSize: 12; color: C.Theme.textDim }
                        }
                        Row {
                            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                            spacing: 8
                            Repeater {
                                model: who.things
                                Item {
                                    id: thing
                                    required property var modelData
                                    width: 46
                                    height: 40
                                    Has {
                                        visible: !!person.modelData[thing.modelData.key]
                                        name: "has:" + thing.modelData.key + ":" + person.modelData.slot
                                        iconName: thing.modelData.icon
                                        words: person.modelData.name + ": " + thing.modelData.title
                                        on: dialog.rev >= 0 && scene.hasOn(dialog.look, thing.modelData.key, person.modelData.slot) ? 1 : 0
                                    }
                                    Text { anchors.centerIn: parent; visible: !person.modelData[thing.modelData.key]; text: "–"; color: C.Theme.textDim }
                                }
                            }
                        }
                    }
                }
            }
            Part {
                visible: dialog.tab === "people" && dialog.ready
                iconName: "people"
                title: qsTr("Names")
                C.Segmented {
                    id: nameChoice
                    width: parent.width
                    model: [qsTr("With nameplate"), qsTr("Plain"), qsTr("Off")]
                    currentIndex: dialog.rev >= 0 ? dialog.look.names : 0
                    enabled: !dialog.making
                    onActivated: (index) => dialog.set("names", index)
                    Rectangle { anchors { fill: parent; margins: -3 } radius: 14; color: "transparent"; border.width: 2; border.color: C.Theme.focus; visible: dialog.ringed("names") }
                }
            }

            // -------------------------------------------------------- Picture: what one sees of the game, where the rest stands
            Part {
                visible: dialog.tab === "picture" && dialog.ready
                iconName: "monitor"
                title: qsTr("Game")
                Amount { title: qsTr("Zoom"); key: "zoom"; low: 1; high: 3 }
                Amount { title: qsTr("Height"); key: "height"; low: 0.35; high: 0.8; visible: dialog.upright && dialog.look.layout === scene.FRIENDS }
                Amount { title: qsTr("Left to right"); key: "x"; said: false; visible: dialog.canMove.x }
                Amount { title: qsTr("Top to bottom"); key: "y"; said: false; visible: dialog.canMove.y }
                Hint { visible: dialog.canMove.x || dialog.canMove.y; text: qsTr("Drag the game in the picture to choose what you see of it.") }
            }
            Part {
                visible: dialog.tab === "picture" && dialog.ready && dialog.anyCams && !dialog.upright
                iconName: "camera"
                title: qsTr("Webcams")
                Line {
                    title: qsTr("Place")
                    name: "step:camsAt"
                    Spots {
                        at: dialog.rev >= 0 ? dialog.look.camsAt : 0
                        onChosen: (index) => {
                            dialog.take("cams");
                            dialog.set("camsAt", index);
                        }
                    }
                }
                Amount { title: qsTr("Size"); key: "camsSize"; low: 0.5; high: 1.6; onChangedByHand: dialog.take("cams") }
            }
            Part {
                visible: dialog.tab === "picture" && dialog.ready && dialog.anyPads
                iconName: "gamepad"
                title: qsTr("Controllers")
                readonly property bool inRow: dialog.rev >= 0 && !scene.padsOnCams(dialog.look)
                Line {
                    title: qsTr("Where")
                    name: "where"
                    visible: dialog.anyCams && !(dialog.upright && dialog.look.layout === scene.GAME)
                    C.Segmented {
                        implicitHeight: 36
                        model: [qsTr("On each webcam"), qsTr("In a row")]
                        currentIndex: dialog.rev >= 0 && dialog.look[dialog.pads("padsOwn")] ? 0 : 1
                        enabled: !dialog.making
                        onActivated: (index) => {
                            dialog.take(index ? "pads" : "");
                            dialog.set(dialog.pads("padsOwn"), index === 0);
                        }
                    }
                }
                Line {
                    title: qsTr("Place")
                    name: "step:" + (dialog.upright ? "upPadsAt" : "padsAt")
                    visible: parent.parent.inRow
                    Spots {
                        at: dialog.rev >= 0 ? dialog.look[dialog.pads("padsAt")] : 0
                        onChosen: (index) => {
                            dialog.take("pads");
                            dialog.set(dialog.pads("padsAt"), index);
                        }
                    }
                }
                Amount {
                    title: qsTr("Size")
                    key: dialog.upright ? "upPadsSize" : "padsSize"
                    low: 0.5
                    high: 1.6
                    onChangedByHand: dialog.take(parent.parent.inRow ? "pads" : "")
                }
            }

            // -------------------------------------------------------- Extras: one's own line, emotes, entrances
            Part {
                visible: dialog.tab === "extras" && dialog.ready
                iconName: "chat"
                title: qsTr("Your text")
                C.Field {
                    id: words
                    width: parent.width
                    hint: qsTr("For example: Wait for it…")
                    maximumLength: scene.TEXT_LENGTH
                    enabled: !dialog.making
                    onTextEdited: dialog.set("text", text)
                    // Another clip begins without one
                    Connections {
                        target: dialog
                        function onClipIdChanged() { words.text = ""; }
                    }
                    Rectangle { anchors { fill: parent; margins: -3 } radius: 14; color: "transparent"; border.width: 2; border.color: C.Theme.focus; visible: dialog.ringed("text") }
                }
                Line {
                    title: qsTr("Place")
                    visible: dialog.rev >= 0 && dialog.look.text.trim().length > 0
                    C.Segmented {
                        implicitHeight: 36
                        model: [qsTr("Top"), qsTr("Middle"), qsTr("Bottom")]
                        currentIndex: dialog.rev >= 0 ? dialog.look.textAt : 0
                        onActivated: (index) => dialog.set("textAt", index)
                    }
                }
                Line {
                    title: qsTr("Shown")
                    visible: dialog.rev >= 0 && dialog.look.text.trim().length > 0
                    C.Segmented {
                        implicitHeight: 36
                        model: [qsTr("Whole clip"), qsTr("First 3 seconds")]
                        currentIndex: dialog.rev >= 0 && dialog.look.textFirst ? 1 : 0
                        onActivated: (index) => dialog.set("textFirst", index === 1)
                    }
                }
            }
            Part {
                visible: dialog.tab === "extras" && dialog.ready
                iconName: "heart"
                title: qsTr("Emotes")
                SwitchLine {
                    name: "emotes"
                    visible: dialog.info.emotes.length > 0
                    title: qsTr("Thrown in the game")
                    words: dialog.info.emotes.length === 1 ? qsTr("One, when it was thrown") : qsTr("%1, when each was thrown").arg(dialog.info.emotes.length)
                }
                Hint { text: qsTr("Add one of yours at this moment of the clip, then drag it where you want it.") }
                ListView {
                    width: parent.width
                    height: 36
                    visible: dialog.packs.length > 1
                    orientation: ListView.Horizontal
                    spacing: 6
                    clip: true
                    model: dialog.packs
                    delegate: Rectangle {
                        id: packTile
                        required property var modelData
                        width: 36
                        height: 36
                        radius: 10
                        color: modelData.id === dialog.pack.id ? Qt.rgba(140 / 255, 82 / 255, 1, 0.2) : Qt.rgba(1, 1, 1, packArea.containsMouse ? 0.12 : 0.05)
                        border.width: modelData.id === dialog.pack.id ? 1.5 : 0
                        border.color: C.Theme.brandFrom
                        Image { anchors.centerIn: parent; width: 24; height: 24; sourceSize: Qt.size(48, 48); source: dialog.emotePicture(packTile.modelData.id, packTile.modelData.emotes[0].id) }
                        MouseArea { id: packArea; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: dialog.packId = packTile.modelData.id }
                        Accessible.role: Accessible.RadioButton
                        Accessible.name: modelData.name
                    }
                }
                Row {
                    id: tiles
                    width: parent.width
                    spacing: 6
                    Repeater {
                        model: dialog.pack ? dialog.pack.emotes : []
                        Rectangle {
                            id: tile
                            required property var modelData
                            required property int index
                            width: (tiles.width - 42) / 8
                            height: width
                            radius: 10
                            color: Qt.rgba(1, 1, 1, tileArea.containsMouse ? 0.12 : 0.05)
                            opacity: dialog.rev >= 0 && dialog.look.added.length >= scene.MOST_ADDED ? 0.4 : 1
                            border.width: dialog.ringed("add" + index) ? 2 : 0
                            border.color: C.Theme.focus
                            Image { anchors.centerIn: parent; width: parent.width * 0.74; height: width; sourceSize: Qt.size(64, 64); source: dialog.emotePicture(dialog.pack.id, tile.modelData.id) }
                            MouseArea { id: tileArea; anchors.fill: parent; hoverEnabled: true; enabled: !dialog.making; cursorShape: Qt.PointingHandCursor; onClicked: dialog.act("add" + tile.index) }
                            Accessible.role: Accessible.Button
                            Accessible.name: qsTr("Add %1").arg(modelData.name)
                        }
                    }
                }
                Flow {
                    width: parent.width
                    spacing: 6
                    visible: dialog.rev >= 0 && dialog.look.added.length > 0
                    Repeater {
                        model: dialog.rev >= 0 ? dialog.look.added.map((e) => ({ pack: e.pack, index: e.index, ms: e.ms })) : []
                        Rectangle {
                            id: put
                            required property var modelData
                            required property int index
                            readonly property var of: Motion.emoteOf(modelData.pack, modelData.index)
                            width: 92
                            height: 36
                            radius: 12
                            color: dialog.held === "added" && dialog.heldIndex === index ? Qt.rgba(140 / 255, 82 / 255, 1, 0.2) : C.Theme.field
                            border.width: dialog.ringed("added" + index) ? 2 : 1.5
                            border.color: dialog.ringed("added" + index) ? C.Theme.focus : dialog.held === "added" && dialog.heldIndex === index ? C.Theme.brandFrom : C.Theme.lineStrong
                            Image { x: 8; anchors.verticalCenter: parent.verticalCenter; width: 22; height: 22; sourceSize: Qt.size(44, 44); source: put.of ? dialog.emotePicture(put.modelData.pack, put.of.emote.id) : "" }
                            Text { x: 36; anchors.verticalCenter: parent.verticalCenter; textFormat: Text.PlainText; text: dialog.time(put.modelData.ms); font.pixelSize: 12; font.bold: true; color: C.Theme.text }
                            MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: dialog.act("added" + put.index) }
                            Text {
                                anchors { right: parent.right; rightMargin: 9; verticalCenter: parent.verticalCenter }
                                text: "×"
                                font.pixelSize: 17
                                color: C.Theme.textSoft
                                MouseArea { anchors { fill: parent; margins: -8 } cursorShape: Qt.PointingHandCursor; onClicked: dialog.removeEmote(put.index) }
                                Accessible.role: Accessible.Button
                                Accessible.name: qsTr("Take it out again")
                            }
                        }
                    }
                }
                Line {
                    title: qsTr("Place")
                    visible: !!dialog.heldEmote()
                    Spots {
                        onChosen: (index) => {
                            Object.assign(dialog.heldEmote(), scene.spotOf(index));
                            dialog.changed();
                        }
                    }
                }
                Line {
                    title: qsTr("Size")
                    visible: !!dialog.heldEmote()
                    C.ValueSlider {
                        width: 232
                        focusPolicy: Qt.NoFocus
                        from: 40
                        to: 250
                        stepSize: 5
                        value: dialog.heldEmote() ? Math.round(dialog.heldEmote().size * 100) : 100
                        valueWidth: 46
                        valueText: Math.round(value) + " %"
                        onMoved: {
                            dialog.heldEmote().size = value / 100;
                            dialog.changed();
                        }
                    }
                }
            }
            Part {
                visible: dialog.tab === "extras" && dialog.ready && (dialog.info.entrances.length > 0 || dialog.editor.mayLeaveOutMark)
                SwitchLine { name: "entrances"; visible: dialog.info.entrances.length > 0; title: qsTr("Entrances"); words: qsTr("Who came in while the clip runs") }
                SwitchLine { name: "mark"; visible: dialog.ready && dialog.editor.mayLeaveOutMark; title: qsTr("Made with ControlTogether"); words: qsTr("Small in a corner of the picture") }
            }

            // -------------------------------------------------------- Sound: how loud each is
            Part {
                visible: dialog.tab === "sound" && dialog.ready
                iconName: "speaker"
                title: qsTr("Sound")
                Amount { title: qsTr("Game"); key: "game"; high: 1.5; part: false }
                Amount { title: qsTr("Voices"); key: "voice"; high: 1.5; part: false; visible: dialog.anyVoices }
                Amount {
                    title: qsTr("Emotes")
                    key: "extra"
                    high: 1.5
                    part: false
                    visible: dialog.rev >= 0 && (dialog.look.added.length > 0 || (dialog.look.emotes && dialog.info.emotes.length > 0) || (dialog.look.entrances && dialog.info.entrances.length > 0))
                }
            }
        }
    }

    Text {
        width: parent ? parent.width : 400
        visible: dialog.said.length > 0
        text: dialog.said
        textFormat: Text.PlainText
        wrapMode: Text.WordWrap
        font.pixelSize: 14
        font.bold: true
        color: dialog.madeFile.toString().length > 0 ? C.Theme.good : C.Theme.wait
    }
}
