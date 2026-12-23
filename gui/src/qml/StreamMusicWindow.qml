import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import QtQuick.Window

import org.streetpea.chiaking

import "controls" as C

// The host's own music during a session (docs/room-music.md, "Your own music"): a window of its
// own beside the game picture, as the friends panel is. What plays, big, on a wash of its cover's
// colours, the controls, and the whole list: add songs or a folder, drop files on it, play one,
// play one next, take one out. While it is open it holds the controller, as the friends panel does.
Window {
    id: win

    /** The stream view: gives the place of the game picture on screen. */
    required property Item view
    property bool open: false
    property bool holding: false

    readonly property var session: Chiaki.session
    readonly property var now: session ? (session.coplayMusicNow || ({})) : ({})
    readonly property var tracks: session ? (session.coplayMusicTracks || []) : []
    readonly property int current: session ? session.coplayMusicCurrent : -1
    // What plays is ours (not a friend's): the big part shows it, else our list's chosen one
    readonly property bool files: !!now && now.kind === 2 && !!now.mine
    readonly property bool playing: files && !!now.playing
    readonly property var shown: files ? now : (current >= 0 && current < tracks.length ? tracks[current] : null)

    function hold(on) {
        if (on === holding)
            return;
        holding = on;
        if (on)
            view.grabInput(null);
        else
            view.releaseInput();
    }

    function time(ms) {
        const s = Math.max(0, Math.floor(ms / 1000));
        const h = Math.floor(s / 3600), m = Math.floor((s % 3600) / 60), r = s % 60;
        const two = (n) => (n < 10 ? "0" : "") + n;
        return h > 0 ? h + ":" + two(m) + ":" + two(r) : m + ":" + two(r);
    }

    /** "12 songs · 47 min" */
    function listLine() {
        let total = 0;
        for (const t of tracks)
            total += t.durationMs || 0;
        const songs = tracks.length === 1 ? qsTr("1 song") : qsTr("%1 songs").arg(tracks.length);
        if (total <= 0)
            return songs;
        const minutes = Math.round(total / 60000);
        return minutes >= 60 ? qsTr("%1 · %2 h %3 min").arg(songs).arg(Math.floor(minutes / 60)).arg(minutes % 60)
                             : qsTr("%1 · %2 min").arg(songs).arg(minutes);
    }

    transientParent: view.streamWindow
    flags: Qt.Tool | Qt.FramelessWindowHint
    color: "transparent"
    width: Math.min(460, Math.max(340, view.width - 40))
    height: Math.max(420, view.height - 80)
    x: view.streamGlobalX + view.width - width - 20
    y: view.streamGlobalY + 40
    visible: open && !!Chiaki.session && Chiaki.session.coplayMusicMayPlay

    onVisibleChanged: hold(visible)
    onOpenChanged: {
        if (open) {
            raise();
            requestActivate();
            Qt.callLater(() => list.forceActiveFocus(Qt.TabFocusReason));
        } else if (view.streamWindow) {
            view.streamWindow.requestActivate();
        }
    }

    // Where the track is, counted on while it plays
    property real clock: Date.now()
    Timer {
        interval: 250
        repeat: true
        running: win.visible && win.playing
        onTriggered: win.clock = Date.now()
    }
    onNowChanged: clock = Date.now()
    readonly property real duration: shown && shown.durationMs ? shown.durationMs : 0
    readonly property real position: {
        if (!files)
            return 0;
        const at = Number(now.positionMs || 0) + (playing ? Math.max(0, clock - Number(now.at || clock)) : 0);
        return duration > 0 ? Math.min(duration, at) : at;
    }
    property real dragging: -1

    Rectangle {
        id: frame
        anchors.fill: parent
        radius: 22
        clip: true
        color: Qt.rgba(12 / 255, 10 / 255, 29 / 255, 0.97)
        border.width: 1
        border.color: drop.containsDrag ? C.Theme.focus : Qt.rgba(1, 1, 1, 0.1)

        Keys.onEscapePressed: win.open = false

        // The cover's colours over the top, fading into the ground
        Item {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            height: parent.height * 0.62

            Image {
                anchors.fill: parent
                source: win.shown && win.shown.cover ? win.shown.cover : ""
                sourceSize: Qt.size(6, 6)
                smooth: true
                fillMode: Image.Stretch
                opacity: status === Image.Ready ? 0.75 : 0
                Behavior on opacity { NumberAnimation { duration: 500 } }
            }
            Rectangle {
                anchors.fill: parent
                visible: !(win.shown && win.shown.cover)
                gradient: Gradient {
                    GradientStop { position: 0.0; color: Qt.rgba(140 / 255, 82 / 255, 1, 0.35) }
                    GradientStop { position: 1.0; color: Qt.rgba(0, 242 / 255, 1, 0.06) }
                }
            }
            Rectangle {
                anchors.fill: parent
                gradient: Gradient {
                    GradientStop { position: 0.0; color: Qt.rgba(12 / 255, 10 / 255, 29 / 255, 0.25) }
                    GradientStop { position: 0.7; color: Qt.rgba(12 / 255, 10 / 255, 29 / 255, 0.75) }
                    GradientStop { position: 1.0; color: Qt.rgba(12 / 255, 10 / 255, 29 / 255, 0.97) }
                }
            }
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 20
            spacing: 14

            // ------------------------------------------------ the head
            RowLayout {
                Layout.fillWidth: true
                spacing: 12

                Rectangle {
                    width: 36
                    height: 36
                    radius: 11
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.0; color: "#8c52ff" }
                        GradientStop { position: 1.0; color: "#00c8e0" }
                    }
                    C.Icon {
                        anchors.centerIn: parent
                        iconName: "music"
                        size: 18
                        color: "white"
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0

                    Text {
                        text: qsTr("Your music")
                        font.pixelSize: 20
                        font.weight: Font.ExtraBold
                        color: C.Theme.text
                    }
                    Text {
                        Layout.fillWidth: true
                        text: win.session && win.session.coplayHosting ? qsTr("Played to everybody in the room")
                                                                         : qsTr("Played to everybody: the last who starts plays")
                        elide: Text.ElideRight
                        font.pixelSize: 12
                        color: C.Theme.textSoft
                    }
                }

                C.IconButton {
                    small: true
                    round: true
                    iconName: "close"
                    tip: qsTr("Close")
                    onClicked: win.open = false
                }
            }

            // ------------------------------------------------ what plays
            ColumnLayout {
                Layout.fillWidth: true
                visible: win.tracks.length > 0
                spacing: 6

                C.CoverArt {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.topMargin: 10
                    Layout.preferredWidth: Math.round(Math.min(184, win.height * 0.25))
                    Layout.preferredHeight: Layout.preferredWidth
                    radius: 18
                    glow: true
                    source: win.shown && win.shown.cover ? win.shown.cover : ""
                }

                Text {
                    Layout.fillWidth: true
                    Layout.topMargin: 8
                    horizontalAlignment: Text.AlignHCenter
                    text: win.shown ? (win.shown.title || "") : qsTr("Nothing chosen yet")
                    elide: Text.ElideRight
                    textFormat: Text.PlainText
                    font.pixelSize: 20
                    font.weight: Font.ExtraBold
                    color: C.Theme.text
                }
                Text {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    visible: text.length > 0
                    text: win.shown ? [win.shown.artist || "", win.shown.album || ""].filter((t) => t.length > 0).join(" · ") : ""
                    elide: Text.ElideRight
                    textFormat: Text.PlainText
                    font.pixelSize: 13
                    color: C.Theme.textSoft
                }

                // How far it is: drag along to go elsewhere
                Item {
                    id: bar
                    Layout.fillWidth: true
                    Layout.topMargin: 6
                    implicitHeight: 16
                    readonly property real shownAt: win.dragging >= 0 ? win.dragging : win.position
                    readonly property real fraction: win.duration > 0 ? Math.max(0, Math.min(1, shownAt / win.duration)) : 0

                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        width: parent.width
                        height: 5
                        radius: 2.5
                        color: Qt.rgba(1, 1, 1, 0.14)

                        Rectangle {
                            width: parent.width * bar.fraction
                            height: parent.height
                            radius: 2.5
                            gradient: Gradient {
                                orientation: Gradient.Horizontal
                                GradientStop { position: 0.0; color: "#8c52ff" }
                                GradientStop { position: 1.0; color: "#00f2ff" }
                            }
                        }
                    }
                    Rectangle {
                        x: parent.width * bar.fraction - width / 2
                        anchors.verticalCenter: parent.verticalCenter
                        width: seekArea.containsMouse || seekArea.pressed ? 14 : 10
                        height: width
                        radius: width / 2
                        color: "white"
                        border.width: 3
                        border.color: Qt.rgba(0, 242 / 255, 1, 0.45)
                        Behavior on width { NumberAnimation { duration: 120 } }
                    }
                    MouseArea {
                        id: seekArea
                        anchors.fill: parent
                        anchors.margins: -4
                        enabled: win.files && win.duration > 0
                        hoverEnabled: true
                        cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                        function at(x) { return Math.max(0, Math.min(1, x / bar.width)) * win.duration; }
                        onPressed: (mouse) => win.dragging = at(mouse.x - 4)
                        onPositionChanged: (mouse) => { if (pressed) win.dragging = at(mouse.x - 4); }
                        onReleased: (mouse) => {
                            win.session.coplayMusicSeek(at(mouse.x - 4));
                            win.dragging = -1;
                        }
                        onCanceled: win.dragging = -1
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    Text {
                        textFormat: Text.PlainText
                        text: win.time(bar.shownAt)
                        font.pixelSize: 11
                        font.features: { "tnum": 1 }
                        color: C.Theme.textDim
                    }
                    Item { Layout.fillWidth: true }
                    Text {
                        textFormat: Text.PlainText
                        text: win.time(win.duration)
                        font.pixelSize: 11
                        font.features: { "tnum": 1 }
                        color: C.Theme.textDim
                    }
                }

                // The controls
                RowLayout {
                    Layout.alignment: Qt.AlignHCenter
                    spacing: 14

                    C.IconButton {
                        small: true
                        round: true
                        iconName: "shuffle"
                        tip: win.session && win.session.coplayMusicShuffle ? qsTr("Shuffle: on") : qsTr("Shuffle: off")
                        opacity: win.session && win.session.coplayMusicShuffle ? 1 : 0.6
                        onClicked: win.session.coplayMusicSetShuffle(!win.session.coplayMusicShuffle)

                        Rectangle {
                            visible: win.session && win.session.coplayMusicShuffle
                            anchors.horizontalCenter: parent.horizontalCenter
                            anchors.top: parent.bottom
                            anchors.topMargin: 3
                            width: 4
                            height: 4
                            radius: 2
                            color: C.Theme.focus
                        }
                    }

                    C.IconButton {
                        round: true
                        iconName: "skip-back"
                        tip: qsTr("Previous")
                        onClicked: win.session.coplayMusicPrevious()
                    }

                    // Play and pause: the big one
                    Item {
                        width: 64
                        height: 64

                        Rectangle {
                            anchors.centerIn: parent
                            width: 80
                            height: 80
                            radius: 40
                            color: "transparent"
                            border.width: 8
                            border.color: Qt.rgba(0, 242 / 255, 1, win.playing ? 0.14 : 0.06)
                            Behavior on border.color { ColorAnimation { duration: 300 } }
                        }
                        Rectangle {
                            id: bigPlay
                            anchors.fill: parent
                            radius: 32
                            gradient: Gradient {
                                orientation: Gradient.Horizontal
                                GradientStop { position: 0.0; color: "#8c52ff" }
                                GradientStop { position: 1.0; color: "#00c8e0" }
                            }
                            scale: bigArea.pressed ? 0.94 : bigArea.containsMouse ? 1.05 : 1
                            Behavior on scale { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }

                            C.Icon {
                                anchors.centerIn: parent
                                anchors.horizontalCenterOffset: win.playing ? 0 : 2
                                iconName: win.playing ? "pause" : "play"
                                size: 28
                                color: "white"
                            }
                            MouseArea {
                                id: bigArea
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: win.session.coplayMusicToggle()
                            }
                            Accessible.role: Accessible.Button
                            Accessible.name: win.playing ? qsTr("Pause") : qsTr("Play")
                        }
                    }

                    C.IconButton {
                        round: true
                        iconName: "skip"
                        tip: qsTr("Next")
                        onClicked: win.session.coplayMusicNext()
                    }

                    C.IconButton {
                        readonly property int mode: win.session ? win.session.coplayMusicRepeat : 1
                        small: true
                        round: true
                        iconName: mode === 2 ? "repeat-one" : "repeat"
                        tip: mode === 2 ? qsTr("Repeat: this song") : mode === 1 ? qsTr("Repeat: the whole list") : qsTr("Repeat: off")
                        opacity: mode > 0 ? 1 : 0.6
                        onClicked: win.session.coplayMusicSetRepeat((mode + 1) % 3)

                        Rectangle {
                            visible: parent.mode > 0
                            anchors.horizontalCenter: parent.horizontalCenter
                            anchors.top: parent.bottom
                            anchors.topMargin: 3
                            width: 4
                            height: 4
                            radius: 2
                            color: C.Theme.focus
                        }
                    }
                }
            }

            // ------------------------------------------------ the list
            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 4
                visible: win.tracks.length > 0
                spacing: 8

                ColumnLayout {
                    spacing: 0
                    Text {
                        text: qsTr("Up next")
                        font.pixelSize: 11
                        font.weight: Font.ExtraBold
                        font.letterSpacing: 1.4
                        font.capitalization: Font.AllUppercase
                        color: C.Theme.headingSoft
                    }
                    Text {
                        textFormat: Text.PlainText
                        text: win.listLine()
                        font.pixelSize: 12
                        color: C.Theme.textDim
                    }
                }

                Item { Layout.fillWidth: true }

                C.PillButton {
                    small: true
                    implicitHeight: 30
                    iconName: "plus"
                    text: qsTr("Add")
                    Accessible.name: qsTr("Add songs or a folder")
                    onClicked: addMenu.popup(this, 0, height + 4)
                }
            }

            ListView {
                id: list
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: win.tracks.length > 0
                clip: true
                model: win.tracks
                currentIndex: Math.max(0, win.current)
                spacing: 2
                keyNavigationEnabled: true
                /** The keys or the controller moved through it: show where. */
                property bool keyed: false
                Keys.onPressed: (event) => {
                    if (event.key === Qt.Key_Up || event.key === Qt.Key_Down)
                        keyed = true;
                    event.accepted = false;
                }
                onActiveFocusChanged: if (!activeFocus) keyed = false
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                Keys.onReturnPressed: win.session.coplayMusicPlay(currentIndex)
                Keys.onSpacePressed: win.session.coplayMusicToggle()
                Keys.onDeletePressed: win.session.coplayMusicRemove(currentIndex)

                delegate: Rectangle {
                    id: row
                    required property var modelData
                    required property int index
                    readonly property bool isCurrent: index === win.current
                    width: ListView.view.width
                    height: 54
                    radius: 12
                    color: isCurrent ? Qt.rgba(140 / 255, 82 / 255, 1, 0.16)
                         : rowArea.containsMouse || ListView.isCurrentItem && list.keyed ? Qt.rgba(1, 1, 1, 0.06) : "transparent"
                    border.width: ListView.isCurrentItem && list.keyed && list.activeFocus ? 2 : 0
                    border.color: C.Theme.focus

                    MouseArea {
                        id: rowArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        onClicked: (mouse) => {
                            if (mouse.button === Qt.RightButton) {
                                rowMenu.index = row.index;
                                rowMenu.popup();
                            } else {
                                list.currentIndex = row.index;
                            }
                        }
                        onDoubleClicked: win.session.coplayMusicPlay(row.index)
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 8
                        anchors.rightMargin: 8
                        spacing: 10

                        // The number, the bars while it plays, play on hover
                        Item {
                            width: 22
                            height: 22
                            Text {
                                anchors.centerIn: parent
                                visible: !row.isCurrent && !rowArea.containsMouse
                                textFormat: Text.PlainText
                                text: row.index + 1
                                font.pixelSize: 12
                                font.features: { "tnum": 1 }
                                color: C.Theme.textDim
                            }
                            C.MusicBars {
                                anchors.centerIn: parent
                                visible: row.isCurrent && !rowArea.containsMouse
                                playing: win.playing
                                barHeight: 12
                            }
                            C.Icon {
                                anchors.centerIn: parent
                                visible: rowArea.containsMouse
                                iconName: row.isCurrent && win.playing ? "pause" : "play"
                                size: 16
                                color: C.Theme.text
                                MouseArea {
                                    anchors.fill: parent
                                    anchors.margins: -6
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: row.isCurrent ? win.session.coplayMusicToggle() : win.session.coplayMusicPlay(row.index)
                                }
                            }
                        }

                        C.CoverArt {
                            Layout.preferredWidth: 40
                            Layout.preferredHeight: 40
                            radius: 8
                            source: row.modelData.cover || ""
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 1
                            Text {
                                Layout.fillWidth: true
                                text: row.modelData.title || row.modelData.file || ""
                                elide: Text.ElideRight
                                textFormat: Text.PlainText
                                font.pixelSize: 14
                                font.weight: row.isCurrent ? Font.ExtraBold : Font.DemiBold
                                color: row.isCurrent ? "#bff8ff" : C.Theme.text
                            }
                            Text {
                                Layout.fillWidth: true
                                visible: text.length > 0
                                text: row.modelData.artist || ""
                                elide: Text.ElideRight
                                textFormat: Text.PlainText
                                font.pixelSize: 12
                                color: C.Theme.textSoft
                            }
                        }

                        Text {
                            visible: (row.modelData.durationMs || 0) > 0 && !rowArea.containsMouse
                            textFormat: Text.PlainText
                            text: win.time(row.modelData.durationMs || 0)
                            font.pixelSize: 12
                            font.features: { "tnum": 1 }
                            color: C.Theme.textDim
                        }

                        C.IconButton {
                            visible: rowArea.containsMouse
                            small: true
                            round: true
                            iconName: "more"
                            tip: qsTr("More")
                            onClicked: {
                                rowMenu.index = row.index;
                                rowMenu.popup(this, 0, height);
                            }
                        }
                    }
                }
            }

            // ------------------------------------------------ nothing yet: where to start
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: win.tracks.length === 0
                radius: 18
                color: drop.containsDrag ? Qt.rgba(0, 242 / 255, 1, 0.06) : Qt.rgba(1, 1, 1, 0.025)
                border.width: 1
                border.color: drop.containsDrag ? C.Theme.focus : Qt.rgba(1, 1, 1, 0.12)

                ColumnLayout {
                    anchors.centerIn: parent
                    width: Math.min(parent.width - 48, 320)
                    spacing: 12

                    C.CoverArt {
                        Layout.alignment: Qt.AlignHCenter
                        Layout.preferredWidth: 88
                        Layout.preferredHeight: 88
                        radius: 22
                    }
                    Text {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        text: qsTr("Play your music to the room")
                        wrapMode: Text.WordWrap
                        font.pixelSize: 18
                        font.weight: Font.ExtraBold
                        color: C.Theme.text
                    }
                    Text {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        text: qsTr("Add songs or a whole folder, or drop them here. MP3, FLAC, M4A, Ogg and WAV; the covers come along.")
                        wrapMode: Text.WordWrap
                        font.pixelSize: 13
                        lineHeight: 1.15
                        color: C.Theme.textSoft
                    }
                    RowLayout {
                        Layout.alignment: Qt.AlignHCenter
                        Layout.topMargin: 4
                        spacing: 10
                        C.PillButton {
                            kind: "brand"
                            iconName: "plus"
                            text: qsTr("Add songs…")
                            onClicked: win.session.coplayMusicChooseFiles()
                        }
                        C.PillButton {
                            iconName: "folder"
                            text: qsTr("Add a folder…")
                            onClicked: win.session.coplayMusicChooseFolder()
                        }
                    }
                }
            }

            // What the others may do with it: set in the Music menu
            Text {
                Layout.fillWidth: true
                visible: win.tracks.length > 0
                text: !(win.session && win.session.coplayHosting) ? qsTr("While yours plays, only you play, pause and skip it. The host can take over.")
                    : Chiaki.settings.coplayGuestsControlMusic ? qsTr("Your friends can play, pause and skip too.")
                    : qsTr("Only you play, pause and skip it. Music… in the room lets friends do it too.")
                wrapMode: Text.WordWrap
                font.pixelSize: 11
                color: C.Theme.textDim
            }
        }

        // Files and folders dropped from the desktop
        DropArea {
            id: drop
            anchors.fill: parent
            keys: ["text/uri-list"]
            onDropped: (event) => {
                if (event.hasUrls)
                    win.session.coplayMusicAdd(event.urls);
                event.acceptProposedAction();
            }
        }
    }

    C.Menu {
        id: addMenu
        C.MenuEntry {
            iconName: "music"
            text: qsTr("Add songs…")
            onTriggered: win.session.coplayMusicChooseFiles()
        }
        C.MenuEntry {
            iconName: "folder"
            text: qsTr("Add a folder…")
            onTriggered: win.session.coplayMusicChooseFolder()
        }
        C.MenuLine {}
        C.MenuEntry {
            iconName: "trash"
            danger: true
            text: qsTr("Clear the list")
            onTriggered: win.session.coplayMusicClear()
        }
    }

    C.Menu {
        id: rowMenu
        property int index: -1
        C.MenuEntry {
            iconName: "play"
            text: qsTr("Play now")
            onTriggered: win.session.coplayMusicPlay(rowMenu.index)
        }
        C.MenuEntry {
            iconName: "skip"
            text: qsTr("Play next")
            enabled: win.current >= 0 && rowMenu.index !== win.current && rowMenu.index !== win.current + 1
            onTriggered: win.session.coplayMusicMove(rowMenu.index, rowMenu.index < win.current ? win.current : win.current + 1)
        }
        C.MenuLine {}
        C.MenuEntry {
            iconName: "minus"
            danger: true
            text: qsTr("Take out of the list")
            onTriggered: win.session.coplayMusicRemove(rowMenu.index)
        }
    }
}
