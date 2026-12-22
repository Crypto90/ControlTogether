import QtQuick
import QtQuick.Layouts
import QtQuick.Controls

// What the room's music is now (StreamSession::coplayMusicNow), in the room panel: the cover, the
// title and the artist on a wash of the cover's colours, how far the track is, and for the host
// the controls and the way to its whole list. Everybody in the room sees the same card.
Rectangle {
    id: card

    /** StreamSession::coplayMusicNow: kind, playing, title, artist, album, cover, positionMs, at, durationMs, index, count. */
    property var now: ({})
    /** The host: its whole list (the player). */
    property bool host: false
    /** Play, pause, skip and seek: the host, and the others where the host lets them. */
    property bool controls: host
    /** What comes next in the host's list (StreamSession::coplayMusicUpNext). */
    property var upNext: []
    /** Choosing from it: play now, play next. */
    property bool mayChoose: false
    /** The host's Spotify Jam, or empty; `jamMine`: it is ours (the host's card). */
    property string jam: ""
    property bool jamMine: false
    property bool showAll: false

    signal chooseRequested(int index, bool next)
    signal jamRequested()

    signal toggleRequested()
    signal nextRequested()
    signal previousRequested()
    signal seekRequested(real ms)
    signal playerRequested()

    readonly property int kind: now && now.kind ? now.kind : 0
    readonly property bool music: kind > 0
    readonly property bool files: kind === 2
    readonly property bool playing: !!(now && now.playing)
    readonly property string cover: now && now.cover ? now.cover : ""
    readonly property real duration: now && now.durationMs ? now.durationMs : 0

    /** Where the track is: counted on from what was said while it plays. */
    property real clock: Date.now()
    readonly property real position: {
        if (!now || !files)
            return 0;
        const at = Number(now.positionMs || 0) + (playing ? Math.max(0, clock - Number(now.at || clock)) : 0);
        return duration > 0 ? Math.min(duration, at) : at;
    }
    /** While the host drags along the bar: where it would go. */
    property real dragging: -1

    function time(ms) {
        const s = Math.max(0, Math.floor(ms / 1000));
        const h = Math.floor(s / 3600), m = Math.floor((s % 3600) / 60), r = s % 60;
        const two = (n) => (n < 10 ? "0" : "") + n;
        return h > 0 ? h + ":" + two(m) + ":" + two(r) : m + ":" + two(r);
    }

    Timer {
        interval: 250
        repeat: true
        running: card.visible && card.playing && card.files
        onTriggered: card.clock = Date.now()
    }
    onNowChanged: clock = Date.now()

    implicitHeight: content.implicitHeight + 24
    radius: 16
    clip: true
    color: Qt.rgba(1, 1, 1, 0.04)
    border.width: 1
    border.color: Qt.rgba(1, 1, 1, 0.1)

    // The cover's colours, softly, behind everything
    Image {
        anchors.fill: parent
        source: card.cover
        sourceSize: Qt.size(6, 6)
        smooth: true
        fillMode: Image.Stretch
        opacity: status === Image.Ready ? 0.9 : 0
        Behavior on opacity { NumberAnimation { duration: 400 } }
    }
    // Without a cover: the app's own colours
    Rectangle {
        anchors.fill: parent
        radius: card.radius
        visible: card.cover.length === 0
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: Qt.rgba(140 / 255, 82 / 255, 1, 0.22) }
            GradientStop { position: 1.0; color: Qt.rgba(0, 242 / 255, 1, 0.08) }
        }
    }
    // Dark enough to read on, whatever the cover's colours
    Rectangle {
        anchors.fill: parent
        radius: card.radius
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: Qt.rgba(12 / 255, 10 / 255, 29 / 255, 0.35) }
            GradientStop { position: 1.0; color: Qt.rgba(12 / 255, 10 / 255, 29 / 255, 0.72) }
        }
    }

    ColumnLayout {
        id: content
        anchors {
            left: parent.left
            right: parent.right
            top: parent.top
            margins: 12
        }
        spacing: 10

        RowLayout {
            Layout.fillWidth: true
            visible: card.music
            spacing: 12

            CoverArt {
                Layout.alignment: Qt.AlignTop
                Layout.preferredWidth: 56
                Layout.preferredHeight: 56
                source: card.cover

                // The host opens its list from here too
                MouseArea {
                    anchors.fill: parent
                    enabled: card.host
                    cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                    onClicked: card.playerRequested()
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    Text {
                        textFormat: Text.PlainText
                        // A friend's music, by name
                        text: (card.kind === 1 ? qsTr("Music from a program") : qsTr("Now playing"))
                              + (card.now.djName ? " · " + (card.now.mine ? qsTr("yours") : card.now.djName) : "")
                        font.pixelSize: 11
                        font.weight: Font.ExtraBold
                        font.letterSpacing: 1.4
                        font.capitalization: Font.AllUppercase
                        color: Theme.headingSoft
                    }

                    Text {
                        visible: card.files && (card.now.count || 0) > 1
                        textFormat: Text.PlainText
                        text: qsTr("%1 of %2").arg(card.now.index || 0).arg(card.now.count || 0)
                        font.pixelSize: 11
                        font.weight: Font.Bold
                        font.features: { "tnum": 1 }
                        color: Theme.textDim
                    }

                    Item { Layout.fillWidth: true }

                    MusicBars {
                        playing: card.playing
                        barHeight: 12
                        barWidth: 3
                    }
                }

                Text {
                    Layout.fillWidth: true
                    text: card.now.title || qsTr("Music")
                    elide: Text.ElideRight
                    textFormat: Text.PlainText
                    font.pixelSize: 15
                    font.weight: Font.ExtraBold
                    color: Theme.text
                }

                Text {
                    Layout.fillWidth: true
                    visible: text.length > 0
                    text: card.kind === 1
                          ? (card.now.mine ? qsTr("Its sound goes to everybody in the room")
                             : card.now.djName ? qsTr("The sound of a program on %1's computer").arg(card.now.djName)
                             : qsTr("The sound of a program on the host's computer"))
                          : [card.now.artist || "", card.now.album || ""].filter((t) => t.length > 0).join(" · ")
                    elide: Text.ElideRight
                    textFormat: Text.PlainText
                    font.pixelSize: 12
                    color: Theme.textSoft
                }
            }
        }

        // How far the track is; the host moves it along
        ColumnLayout {
            Layout.fillWidth: true
            visible: card.files && card.duration > 0
            spacing: 3

            Item {
                id: bar
                Layout.fillWidth: true
                implicitHeight: 14
                readonly property real shown: card.dragging >= 0 ? card.dragging : card.position
                readonly property real fraction: card.duration > 0 ? Math.max(0, Math.min(1, shown / card.duration)) : 0

                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width
                    height: 4
                    radius: 2
                    color: Qt.rgba(1, 1, 1, 0.14)

                    Rectangle {
                        width: parent.width * bar.fraction
                        height: parent.height
                        radius: 2
                        gradient: Gradient {
                            orientation: Gradient.Horizontal
                            GradientStop { position: 0.0; color: "#8c52ff" }
                            GradientStop { position: 1.0; color: "#00f2ff" }
                        }
                    }
                }

                Rectangle {
                    visible: card.controls && (seek.containsMouse || seek.pressed)
                    x: parent.width * bar.fraction - width / 2
                    anchors.verticalCenter: parent.verticalCenter
                    width: 12
                    height: 12
                    radius: 6
                    color: "white"
                    border.width: 3
                    border.color: Qt.rgba(0, 242 / 255, 1, 0.45)
                }

                MouseArea {
                    id: seek
                    anchors.fill: parent
                    anchors.margins: -4
                    enabled: card.controls
                    hoverEnabled: true
                    cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                    function at(x) { return Math.max(0, Math.min(1, x / bar.width)) * card.duration; }
                    onPressed: (mouse) => card.dragging = at(mouse.x - 4)
                    onPositionChanged: (mouse) => { if (pressed) card.dragging = at(mouse.x - 4); }
                    onReleased: (mouse) => {
                        card.seekRequested(at(mouse.x - 4));
                        card.dragging = -1;
                    }
                    onCanceled: card.dragging = -1
                }
            }

            RowLayout {
                Layout.fillWidth: true

                Text {
                    textFormat: Text.PlainText
                    text: card.time(bar.shown)
                    font.pixelSize: 11
                    font.features: { "tnum": 1 }
                    color: Theme.textDim
                }
                Item { Layout.fillWidth: true }
                Text {
                    textFormat: Text.PlainText
                    text: card.time(card.duration)
                    font.pixelSize: 11
                    font.features: { "tnum": 1 }
                    color: Theme.textDim
                }
            }
        }

        // The controls: the host's, and the others' where the host lets them
        RowLayout {
            Layout.fillWidth: true
            visible: card.controls && card.files
            spacing: 6

            IconButton {
                small: true
                round: true
                iconName: "skip-back"
                tip: qsTr("Previous")
                onClicked: card.previousRequested()
            }

            Rectangle {
                id: playButton
                width: 38
                height: 38
                radius: 19
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0.0; color: "#8c52ff" }
                    GradientStop { position: 1.0; color: "#00c8e0" }
                }
                scale: playArea.pressed ? 0.94 : playArea.containsMouse ? 1.05 : 1
                Behavior on scale { NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }

                Icon {
                    anchors.centerIn: parent
                    anchors.horizontalCenterOffset: card.playing ? 0 : 1
                    iconName: card.playing ? "pause" : "play"
                    size: 18
                    color: "white"
                }

                MouseArea {
                    id: playArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: card.toggleRequested()
                }

                Accessible.role: Accessible.Button
                Accessible.name: card.playing ? qsTr("Pause") : qsTr("Play")
            }

            IconButton {
                small: true
                round: true
                iconName: "skip"
                tip: qsTr("Next")
                onClicked: card.nextRequested()
            }

            Item { Layout.fillWidth: true }

            PillButton {
                visible: card.host
                small: true
                implicitHeight: 30
                iconName: "music"
                text: qsTr("Your music")
                Accessible.name: qsTr("Open your music: the whole list")
                onClicked: card.playerRequested()
            }
        }

        // What comes next: everybody sees it, who may chooses from it
        ColumnLayout {
            Layout.fillWidth: true
            visible: card.music && card.files && card.upNext.length > 0
            spacing: 2

            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 2
                spacing: 8

                Text {
                    text: qsTr("Up next")
                    font.pixelSize: 11
                    font.weight: Font.ExtraBold
                    font.letterSpacing: 1.4
                    font.capitalization: Font.AllUppercase
                    color: Theme.headingSoft
                }
                Item { Layout.fillWidth: true }
                Text {
                    visible: card.upNext.length > 3
                    textFormat: Text.PlainText
                    text: card.showAll ? qsTr("Fewer") : qsTr("All %1").arg(card.upNext.length)
                    font.pixelSize: 12
                    font.weight: Font.Bold
                    color: Theme.focus
                    MouseArea {
                        anchors.fill: parent
                        anchors.margins: -6
                        cursorShape: Qt.PointingHandCursor
                        onClicked: card.showAll = !card.showAll
                    }
                }
            }

            ListView {
                id: nextList
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(contentHeight, card.showAll ? 230 : 3 * 36)
                clip: true
                interactive: card.showAll
                model: card.showAll ? card.upNext : card.upNext.slice(0, 3)
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar { policy: card.showAll ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff }

                delegate: Rectangle {
                    id: nextRow
                    required property var modelData
                    width: ListView.view.width
                    height: 36
                    radius: 9
                    color: nextArea.containsMouse ? Qt.rgba(1, 1, 1, 0.07) : "transparent"

                    MouseArea {
                        id: nextArea
                        anchors.fill: parent
                        hoverEnabled: true
                        acceptedButtons: Qt.NoButton
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 6
                        anchors.rightMargin: 4
                        spacing: 8

                        Text {
                            Layout.preferredWidth: 18
                            horizontalAlignment: Text.AlignRight
                            textFormat: Text.PlainText
                            text: nextRow.modelData.index + 1
                            font.pixelSize: 11
                            font.features: { "tnum": 1 }
                            color: Theme.textDim
                        }
                        Text {
                            Layout.fillWidth: true
                            text: nextRow.modelData.title + (nextRow.modelData.artist ? "  ·  " + nextRow.modelData.artist : "")
                            elide: Text.ElideRight
                            textFormat: Text.PlainText
                            font.pixelSize: 13
                            color: Theme.text
                        }
                        Text {
                            visible: !(card.mayChoose && nextArea.containsMouse) && (nextRow.modelData.durationMs || 0) > 0
                            textFormat: Text.PlainText
                            text: card.time(nextRow.modelData.durationMs || 0)
                            font.pixelSize: 11
                            font.features: { "tnum": 1 }
                            color: Theme.textDim
                        }
                        IconButton {
                            visible: card.mayChoose && nextArea.containsMouse
                            small: true
                            round: true
                            implicitWidth: 28
                            iconName: "skip"
                            tip: qsTr("Play next")
                            onClicked: card.chooseRequested(nextRow.modelData.index, true)
                        }
                        IconButton {
                            visible: card.mayChoose && nextArea.containsMouse
                            small: true
                            round: true
                            implicitWidth: 28
                            iconName: "play"
                            tip: qsTr("Play now")
                            onClicked: card.chooseRequested(nextRow.modelData.index, false)
                        }
                    }
                }
            }
        }

        // The host's Spotify Jam: listen along in Spotify
        RowLayout {
            Layout.fillWidth: true
            visible: card.jam.length > 0
            spacing: 10

            Rectangle {
                width: 30
                height: 30
                radius: 15
                color: "#1ed760"
                Icon {
                    anchors.centerIn: parent
                    iconName: "music"
                    size: 15
                    color: "#0c0a1d"
                }
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0
                Text {
                    text: card.jamMine ? qsTr("Your Spotify Jam") : qsTr("Spotify Jam")
                    font.pixelSize: 13
                    font.weight: Font.ExtraBold
                    color: Theme.text
                }
                Text {
                    Layout.fillWidth: true
                    text: card.jamMine ? qsTr("Your friends can join it from here") : qsTr("Listen along in Spotify, on your own account")
                    elide: Text.ElideRight
                    font.pixelSize: 11
                    color: Theme.textSoft
                }
            }
            PillButton {
                small: true
                implicitHeight: 30
                iconName: card.jamMine ? "pencil" : "external"
                text: card.jamMine ? qsTr("Change") : qsTr("Join the Jam")
                onClicked: card.jamMine ? card.jamRequested() : Qt.openUrlExternally(card.jam)
            }
        }
    }
}
