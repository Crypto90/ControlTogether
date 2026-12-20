import QtCore
import QtQuick
import QtQuick.Dialogs

import org.streetpea.chiaking

import "controls" as C

// Your clip (docs/clips.md), as the page's web/js/clip/dialog.js shows it: one of the kept clips to cut,
// wide or upright, with what is in it, and its video. ClipEditor (clips.h) plays it and draws each picture
// the way the video will have it; the other kept clips are in a row at the foot.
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
    readonly property bool upright: !!editor && editor.format === 1
    readonly property var kept: Chiaki.clips.kept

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
    }

    function drop() {
        const old = editor;
        editor = null;
        clipId = "";
        said = "";
        madeFile = "";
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
    size: "pictures"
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
        if (!ready)
            return [];
        const list = ["play", "wide", "upright"];
        if (upright)
            list.push("layout0", "layout1", "layout2");
        if (editor.hasCams)
            list.push("cams");
        if (editor.hasVoices)
            list.push("voices");
        list.push("names");
        if (editor.mayLeaveOutMark)
            list.push("mark");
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

    function act(name) {
        if (!ready || making)
            return;
        if (name === "play")
            editor.playing ? editor.pause() : editor.play();
        else if (name === "wide" || name === "upright")
            editor.format = name === "upright" ? 1 : 0;
        else if (name.startsWith("layout"))
            editor.layout = parseInt(name.slice(6));
        else if (name.startsWith("clip"))
            dialog.pickClip(name.slice(4));
        else
            editor[name] = !editor[name];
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
            checked: !!dialog.editor && dialog.editor[parent.name] === true
            onToggled: {
                if (dialog.editor)
                    dialog.editor[parent.name] = checked;
            }
            Accessible.name: parent.title
        }
    }

    Item {
        id: page
        width: parent ? parent.width : 1000
        readonly property bool beside: width >= 720
        readonly property real sideWidth: beside ? Math.min(320, width * 0.36) : width
        height: beside ? Math.max(stage.height, side.height) : stage.height + 18 + side.height

        // ---------------------------------------------------------------- the clip itself
        Column {
            id: stage
            width: page.beside ? page.width - page.sideWidth - 24 : page.width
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

                // A click plays and pauses; where only a part of the game fits, dragging moves that part
                MouseArea {
                    id: touch
                    anchors.fill: parent
                    enabled: dialog.ready && !dialog.making
                    property real from: 0
                    property real focusFrom: 0.5
                    property bool dragged: false
                    cursorShape: dialog.ready && dialog.editor.focusMatters ? Qt.SizeHorCursor : Qt.PointingHandCursor
                    onPressed: (mouse) => {
                        from = mouse.x;
                        dragged = false;
                        focusFrom = dialog.editor.focus;
                    }
                    onPositionChanged: (mouse) => {
                        if (!dialog.editor.focusMatters || (!dragged && Math.abs(mouse.x - from) < 6))
                            return;
                        dragged = true;
                        dialog.editor.focus = focusFrom - (mouse.x - from) / (box.height * 9 / 16);
                    }
                    onClicked: if (!dragged) dialog.act("play")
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
                    text: dialog.ready ? dialog.time(dialog.editor.from) : ""
                    font.pixelSize: 13
                    font.bold: true
                    color: C.Theme.textSoft
                }
                Text {
                    anchors { right: parent.right; verticalCenter: parent.verticalCenter }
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
                            Text { width: parent.width; text: modelData.title; elide: Text.ElideRight; font.pixelSize: 14; font.weight: Font.ExtraBold; color: C.Theme.text }
                            Text { width: parent.width; text: modelData.words; elide: Text.ElideRight; font.pixelSize: 11; color: C.Theme.textDim }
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
                        on: !!dialog.editor && dialog.editor.layout === index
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
                            text: card.modelData
                            font.pixelSize: 11
                            font.bold: true
                            color: card.on ? C.Theme.text : C.Theme.textSoft
                        }
                    }
                }
            }

            Text {
                width: parent.width
                visible: dialog.ready && dialog.editor.focusMatters
                text: qsTr("Drag the picture to choose what you see of the game.")
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
                font.pixelSize: 12
                color: C.Theme.textDim
            }

            Column {
                width: parent.width
                SwitchLine { name: "cams"; visible: dialog.ready && dialog.editor.hasCams; title: qsTr("Webcams"); words: qsTr("Everybody who has one on") }
                SwitchLine { name: "voices"; visible: dialog.ready && dialog.editor.hasVoices; title: qsTr("Voices"); words: qsTr("Your friends and you") }
                SwitchLine { name: "names"; visible: dialog.ready; title: qsTr("Names"); words: qsTr("Who is who") }
                SwitchLine { name: "mark"; visible: dialog.ready && dialog.editor.mayLeaveOutMark; title: qsTr("Made with ControlTogether"); words: qsTr("Small in the corner of the picture") }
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

    // -------------------------------------------------------------------- the other ones
    Column {
        width: parent ? parent.width : 1000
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
                    Text { id: seconds; anchors.centerIn: parent; text: dialog.time((one.modelData.seconds || 0) * 1000); font.pixelSize: 11; font.bold: true; color: "white" }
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
