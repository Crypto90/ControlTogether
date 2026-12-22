import QtQuick
import QtQuick.Layouts
import QtQuick.Effects

import org.streetpea.chiaking

import "../controls" as C
import "UprightLayout.js" as Upright

// A stream scene, 1920 x 1080, drawn into the app's own live stream in place of the
// game picture (StreamView's live overlay). The same scenes exist as pages of the
// overlay server for OBS (res/overlay/scene.js); both follow the designs and are
// filled from Chiaki.scenes (livescenes.h).
Item {
    id: root

    /** "starting", "lobby", "brb", "play", "difficulties" or "ending". */
    property string scene: ""
    /**
     * On this computer's own screen (StreamView), where the lobby takes clicks, keys and a
     * controller and shows its layout switch; never in the stream or OBS.
     */
    property bool interactive: false
    /** Viewers see this (the app's own stream, OBS, or the screen while either runs): the lobby's foot for them. */
    property bool viewers: true
    /** A word for a moment at the foot of the lobby (StreamView: Just talk and the stream menu's keys). */
    property string note: ""
    /** Webcams of the session: goes up with every frame, so that their pictures move. */
    readonly property int camSerial: Chiaki.session ? Chiaki.session.coplayCamSerial : 0
    readonly property var d: Chiaki.scenes ? Chiaki.scenes.data : ({})
    readonly property var texts: d.texts || ({})
    // The look's face on the big headings (theme.typeface): its family, case, tracking, size, weight
    readonly property var face: (Chiaki.scenes && Chiaki.scenes.theme ? Chiaki.scenes.theme.typeface : null) || ({})
    readonly property bool faceOn: !!face.on && !!face.family
    readonly property real faceSize: faceOn ? Math.min(1.25, Math.max(0.8, face.size || 1)) : 1
    function heading(text) {
        const t = text || "";
        return !faceOn ? t : face["case"] === "upper" ? t.toUpperCase() : face["case"] === "lower" ? t.toLowerCase() : t;
    }
    readonly property var players: d.players || []

    /**
     * The scenes standing upright, 1080 x 1920, for the upright picture of the live stream (docs/live-streaming.md):
     * the same words and people in the part TikTok and YouTube leave free, the look's picture below them.
     */
    property bool upright: false
    /** Where its words and the look's picture go; the look says which part of it (`upright`, {x, top}). */
    readonly property var standing: Upright.uprightScene(look.upright)
    readonly property var box: standing.box

    width: upright ? 1080 : 1920
    height: upright ? 1920 : 1080

    FontLoader {
        id: jakarta
        source: "qrc:/fonts/PlusJakartaSans.ttf"
    }
    readonly property string family: jakarta.status === FontLoader.Ready ? jakarta.font.family : ""

    // The look (Settings › Stream scenes, scenepacks.h): the app's own colours unless a look
    // pack sets others; the same roles as the OBS pages (res/overlay/scene.css)
    readonly property var look: Chiaki.scenes ? (Chiaki.scenes.theme || ({})) : ({})
    readonly property var lc: look.colors || ({})
    /** A look's own background picture, in place of the ground and its glows. */
    readonly property string backdrop: look.background || ""
    function a(c, alpha) { return Qt.rgba(c.r, c.g, c.b, alpha); }
    readonly property color ground: lc.ground || "#0c0a1d"
    readonly property color groundDeep: lc.groundDeep || "#0a0918"
    readonly property color groundRaised: lc.groundRaised || "#0f0c22"
    readonly property color panel: lc.panel || "#15122b"
    readonly property color shade: lc.shade || "#080614"
    readonly property color ink: lc.ink || "#f3f1ff"
    readonly property color inkSoft: lc.inkSoft || "#e7e4fa"
    readonly property color body: lc.body || "#cfc9ec"
    readonly property color lilac: lc.lilac || "#ddd0ff"
    readonly property color soft: lc.soft || "#b9b4d6"
    readonly property color dim: lc.dim || "#8f8aad"
    readonly property color label: lc.label || "#a9b0ff"
    readonly property color brandText: lc.brandText || "#cdb6ff"
    readonly property color accent: lc.accent || "#8c52ff"
    readonly property color accentDeep: lc.accentDeep || "#7a3cf5"
    readonly property color accent2: lc.accent2 || "#f0469b"
    readonly property color gradA: lc.gradA || "#a77bff"
    readonly property color gradB: lc.gradB || "#f0469b"
    readonly property color highlight: lc.highlight || "#00f2ff"
    readonly property color highlightText: lc.highlightText || "#b8f9ff"
    readonly property color good: "#34d399"
    readonly property color wait: "#f5b942"
    readonly property color bad: "#f0466e"

    /** "A", "A and B", "A, B and C" */
    function names(list) {
        if (list.length <= 1)
            return list.join("");
        return qsTr("%1 and %2").arg(list.slice(0, -1).join(", ")).arg(list[list.length - 1]);
    }

    function joinWhat() {
        if (d.joinMode === "web")
            return qsTr("Join from your browser, no download: ");
        if (d.joinMode === "app")
            return d.joinLink ? qsTr("Get the app and join with: ") : qsTr("Get the app and find the room: ");
        return qsTr("Ask in the chat for an invite.");
    }
    function joinWhere() {
        return d.joinMode === "invite" ? "" : (d.joinShown || "");
    }

    // ------------------------------------------------------------ building blocks

    component T: Text {
        color: root.ink
        font.family: root.family
        font.weight: Font.Bold
        textFormat: Text.PlainText
        elide: Text.ElideRight
    }

    /** A heading in the brand gradient; with `wrapWidth` it breaks into lines. */
    component Grad: Item {
        id: grad
        property alias text: gradLabel.text
        property alias font: gradLabel.font
        property alias horizontalAlignment: gradLabel.horizontalAlignment
        property real wrapWidth: 0
        implicitWidth: gradLabel.width
        implicitHeight: gradLabel.height

        Text {
            id: gradLabel
            width: grad.wrapWidth > 0 ? Math.min(grad.wrapWidth, implicitWidth) : implicitWidth
            wrapMode: grad.wrapWidth > 0 ? Text.WordWrap : Text.NoWrap
            textFormat: Text.PlainText
            lineHeight: 0.98
            color: "white"
            font.family: root.faceOn ? root.face.family : root.family
            font.weight: root.faceOn ? root.face.weight : Font.ExtraBold
            font.letterSpacing: root.faceOn ? root.face.tracking : 0
            visible: false
            layer.enabled: true
        }

        Rectangle {
            id: gradFill
            anchors.fill: gradLabel
            visible: false
            layer.enabled: true
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0.0; color: root.gradA }
                GradientStop { position: 1.0; color: root.gradB }
            }
        }

        MultiEffect {
            anchors.fill: gradLabel
            source: gradFill
            maskEnabled: true
            maskSource: gradLabel
        }
    }

    function players_text(n) {
        return n === 1 ? qsTr("1 player") : qsTr("%1 players").arg(n);
    }

    component Brand: Row {
        property int size: 56
        spacing: 20
        // A supporter may hide the app's name and icon (Settings › Stream scenes)
        visible: root.d.showBrand !== false

        Image {
            anchors.verticalCenter: parent.verticalCenter
            width: parent.size
            height: parent.size
            sourceSize: Qt.size(parent.size * 2, parent.size * 2)
            source: "qrc:/icons/ui/app-icon.svg"
        }

        T {
            anchors.verticalCenter: parent.verticalCenter
            text: "ControlTogether"
            color: root.brandText
            font.pixelSize: parent.size >= 64 ? 30 : 26
            font.weight: Font.ExtraBold
        }
    }

    component Pill: Rectangle {
        property string tone: "neutral"
        property alias text: pillText.text
        property string iconName: ""
        implicitWidth: pillRow.implicitWidth + 48
        implicitHeight: 52
        radius: height / 2
        color: tone === "good" ? Qt.rgba(52 / 255, 211 / 255, 153 / 255, 0.12)
             : tone === "wait" ? Qt.rgba(245 / 255, 185 / 255, 66 / 255, 0.14) : Qt.rgba(1, 1, 1, 0.06)
        border.width: 1
        border.color: tone === "good" ? Qt.rgba(52 / 255, 211 / 255, 153 / 255, 0.45)
                    : tone === "wait" ? Qt.rgba(245 / 255, 185 / 255, 66 / 255, 0.55) : Qt.rgba(1, 1, 1, 0.14)

        Row {
            id: pillRow
            anchors.centerIn: parent
            spacing: 12

            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                visible: !parent.parent.iconName
                width: 12
                height: 12
                radius: 6
                color: parent.parent.tone === "good" ? root.good : root.wait
            }

            C.Icon {
                anchors.verticalCenter: parent.verticalCenter
                visible: !!parent.parent.iconName
                iconName: parent.parent.iconName
                size: 24
                color: parent.parent.tone === "good" ? root.good : root.wait
            }

            T {
                id: pillText
                anchors.verticalCenter: parent.verticalCenter
                font.pixelSize: 22
                color: parent.parent.tone === "good" ? "#d7fbe9" : parent.parent.tone === "wait" ? "#fde4a8" : root.inkSoft
            }
        }
    }

    component Card: Rectangle {
        property bool brand: false
        radius: 28
        color: brand ? root.a(root.accentDeep, 0.16) : root.a(root.panel, 0.88)
        border.width: 1
        border.color: brand ? root.a(root.accent, 0.55) : Qt.rgba(1, 1, 1, 0.10)
    }

    component Tag: Rectangle {
        property alias text: tagText.text
        property bool live: false
        implicitWidth: tagText.implicitWidth + 28
        implicitHeight: 34
        radius: 14
        color: live ? "#e91916" : root.a(root.accentDeep, 0.9)

        T {
            id: tagText
            anchors.centerIn: parent
            font.pixelSize: 18
            font.weight: Font.ExtraBold
            font.letterSpacing: 1.4
        }
    }

    /** Overlapping pictures of the players. */
    component Stack: Row {
        property int size: 56
        property int max: 5
        property color edge: root.panel
        spacing: -Math.round(size / 4)

        Repeater {
            model: root.players.slice(0, parent.max)

            Rectangle {
                required property var modelData
                width: parent.size + 6
                height: width
                radius: width / 2
                color: parent.edge

                C.Avatar {
                    anchors.centerIn: parent
                    width: parent.width - 6
                    height: width
                    source: modelData.avatarUrl || ""
                    name: modelData.name || ""
                }
            }
        }
    }

    component Gradient2: Rectangle {
        // The scene's ground with the two coloured glows of its design
        property real ax: 0
        property real ay: 0
        property real bx: 1
        property real by: 1
        property color ca: root.a(root.accent, 0.30)
        property color cb: root.a(root.accent2, 0.20)
        anchors.fill: parent
        color: root.ground

        onCaChanged: glows.requestPaint()
        onCbChanged: glows.requestPaint()

        Canvas {
            id: glows
            anchors.fill: parent
            onPaint: {
                const ctx = getContext("2d");
                ctx.clearRect(0, 0, width, height);
                const glow = (x, y, rx, c) => {
                    const g = ctx.createRadialGradient(x, y, 0, x, y, rx);
                    g.addColorStop(0, c);
                    g.addColorStop(0.7, "rgba(0,0,0,0)");
                    ctx.fillStyle = g;
                    ctx.fillRect(0, 0, width, height);
                };
                glow(parent.ax * width, parent.ay * height, 1100, parent.ca);
                glow(parent.bx * width, parent.by * height, 950, parent.cb);
            }
        }

        // A look's own picture: in place of the ground and its glows, under everything else
        Image {
            anchors.fill: parent
            visible: root.backdrop.length > 0
            source: root.backdrop
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            cache: true
        }
    }

    // ------------------------------------------------------------ the scenes

    // Keys and a controller reach the lobby through here (StreamView gives this its focus)
    Keys.onPressed: (event) => {
        event.accepted = false;
        if (sceneLoader.item && typeof sceneLoader.item.keyPress === "function")
            sceneLoader.item.keyPress(event);
    }

    Loader {
        id: sceneLoader
        anchors.fill: parent
        sourceComponent: root.upright ? (root.scene === "starting" ? startingUpright
                                         : root.scene === "lobby" ? lobbyUpright
                                         : root.scene === "brb" ? brbUpright
                                         : root.scene === "play" ? playUpright
                                         : root.scene === "difficulties" ? difficultiesUpright
                                         : root.scene === "ending" ? endingUpright : null)
                       : root.scene === "starting" ? starting
                       : root.scene === "lobby" ? lobby
                       : root.scene === "brb" ? brb
                       : root.scene === "play" ? play
                       : root.scene === "difficulties" ? difficulties
                       : root.scene === "ending" ? ending : null
    }

    Component {
        id: starting

        Item {
            Gradient2 {}

            Brand {
                x: 104
                y: 88
                size: 64
            }

            Pill {
                x: parent.width - 104 - width
                y: 94
                text: qsTr("Stream starts soon")
            }

            ColumnLayout {
                x: 104
                width: 1920 - 104 - 104 - 600 - 96
                anchors.bottom: progress.top
                anchors.bottomMargin: 90
                spacing: 20

                T {
                    text: qsTr("Live in")
                    color: root.label
                    font.pixelSize: 28
                    font.letterSpacing: 6
                    font.capitalization: Font.AllUppercase
                }

                T {
                    text: root.d.countdown || ""
                    font.pixelSize: 260
                    font.weight: Font.ExtraBold
                    font.letterSpacing: -10
                    font.features: { "tnum": 1 }
                    Layout.preferredHeight: 240
                    verticalAlignment: Text.AlignBottom
                }

                Grad {
                    Layout.topMargin: 24
                    // A long title of the streamer's own breaks into lines, as on the OBS page
                    wrapWidth: 1920 - 104 - 104 - 600 - 96
                    text: root.heading(root.texts.starting_title)
                    font.pixelSize: 88 * root.faceSize
                }

                T {
                    visible: text.length > 0
                    Layout.fillWidth: true
                    text: root.texts.starting_line || ""
                    color: root.soft
                    font.pixelSize: 34
                    font.weight: Font.DemiBold
                    wrapMode: Text.WordWrap
                    maximumLineCount: 2
                }
            }

            ColumnLayout {
                x: 1920 - 104 - 600
                width: 600
                anchors.bottom: progress.top
                anchors.bottomMargin: 90
                spacing: 20

                Card {
                    Layout.fillWidth: true
                    Layout.preferredHeight: roomColumn.implicitHeight + 64

                    ColumnLayout {
                        id: roomColumn
                        x: 32
                        y: 32
                        width: parent.width - 64
                        spacing: 20

                        RowLayout {
                            Layout.fillWidth: true

                            T {
                                Layout.fillWidth: true
                                text: qsTr("In the room")
                                color: root.label
                                font.pixelSize: 22
                                font.weight: Font.ExtraBold
                                font.letterSpacing: 3.5
                                font.capitalization: Font.AllUppercase
                            }

                            T {
                                text: root.d.maxPlayers > 0 ? qsTr("%1 / %2 players").arg(root.d.playerCount).arg(root.d.maxPlayers)
                                                            : root.players_text(root.d.playerCount || 0)
                                color: root.soft
                                font.pixelSize: 24
                            }
                        }

                        Repeater {
                            model: root.players.slice(0, 6)

                            RowLayout {
                                required property var modelData
                                Layout.fillWidth: true
                                Layout.preferredHeight: 64
                                spacing: 18

                                C.Avatar {
                                    Layout.preferredWidth: 60
                                    Layout.preferredHeight: 60
                                    source: modelData.avatarUrl || ""
                                    name: modelData.name || ""
                                    ringWidth: 2
                                    ringColor: modelData.talking ? root.good : Qt.rgba(1, 1, 1, 0.18)
                                }

                                T {
                                    Layout.fillWidth: true
                                    text: modelData.name
                                    font.pixelSize: 28
                                }

                                Tag {
                                    visible: !!modelData.live || !!modelData.host
                                    live: !!modelData.live
                                    text: modelData.live ? qsTr("LIVE") : qsTr("HOST")
                                }
                            }
                        }
                    }
                }

                Card {
                    brand: true
                    Layout.fillWidth: true
                    Layout.preferredHeight: alongColumn.implicitHeight + 56

                    ColumnLayout {
                        id: alongColumn
                        x: 32
                        y: 28
                        width: parent.width - 64
                        spacing: 8

                        T {
                            text: qsTr("Want to play along?")
                            font.pixelSize: 24
                            font.weight: Font.ExtraBold
                        }

                        Text {
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            textFormat: Text.StyledText
                            font.family: root.family
                            font.pixelSize: 22
                            font.weight: Font.DemiBold
                            color: root.body
                            // The address is ours, never from a player: the only markup is the colour
                            text: root.joinWhat() + (root.joinWhere() ? "<font color=\"#ffffff\">" + root.joinWhere() + "</font>" : "")
                        }
                    }
                }
            }

            RowLayout {
                id: progress
                x: 104
                width: 1920 - 208
                y: 1080 - 88 - height
                spacing: 24

                Rectangle {
                    Layout.fillWidth: true
                    height: 8
                    radius: 4
                    color: Qt.rgba(1, 1, 1, 0.08)

                    Rectangle {
                        width: parent.width * (root.d.progress || 0)
                        height: 8
                        radius: 4
                        gradient: Gradient {
                            orientation: Gradient.Horizontal
                            GradientStop { position: 0.0; color: root.accent }
                            GradientStop { position: 1.0; color: root.accent2 }
                        }
                    }
                }

                T {
                    visible: text.length > 0
                    text: root.d.channelLine || ""
                    color: root.dim
                    font.pixelSize: 22
                }
            }
        }
    }

    Component {
        id: lobby

        // Its own file: the layouts, the switch, and clicks, keys and a controller
        SceneLobby {
            scene: root
        }
    }

    /** For the few places that colour part of a line: a game's name as text, never markup. */
    function escaped(text) {
        return String(text).replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;").replace(/"/g, "&quot;");
    }

    Component {
        id: brb

        Item {
            Rectangle {
                anchors.fill: parent
                color: root.ground
            }

            Image {
                id: backdrop
                x: -80
                y: -80
                width: 2080
                height: 1240
                fillMode: Image.PreserveAspectCrop
                source: root.d.gamePicture || ""
                visible: false
            }

            MultiEffect {
                anchors.fill: backdrop
                source: backdrop
                visible: !!root.d.gamePicture
                blurEnabled: true
                blur: 1.0
                blurMax: 64
                brightness: -0.45
                saturation: 0.2
            }

            Canvas {
                anchors.fill: parent
                onPaint: {
                    const ctx = getContext("2d");
                    const g = ctx.createRadialGradient(width / 2, height * 0.46, 0, width / 2, height * 0.46, 1000);
                    g.addColorStop(0, "rgba(12,10,29,0.15)");
                    g.addColorStop(1, "rgba(12,10,29,0.78)");
                    ctx.fillStyle = g;
                    ctx.fillRect(0, 0, width, height);
                }
            }

            Brand {
                x: 104
                y: 88
            }

            ColumnLayout {
                anchors.centerIn: parent
                width: 1400
                spacing: 28

                Pill {
                    Layout.alignment: Qt.AlignHCenter
                    tone: "wait"
                    implicitHeight: 56
                    iconName: "clock"
                    text: qsTr("Back in about %1 min").arg(root.d.breakMinutes || 1)
                }

                Grad {
                    Layout.alignment: Qt.AlignHCenter
                    wrapWidth: 1920 - 208
                    horizontalAlignment: Text.AlignHCenter
                    text: root.heading(root.texts.brb_title)
                    font.pixelSize: 150 * root.faceSize
                }

                T {
                    visible: text.length > 0
                    Layout.alignment: Qt.AlignHCenter
                    Layout.maximumWidth: 1100
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    text: root.texts.brb_line || ""
                    color: root.body
                    font.pixelSize: 36
                    font.weight: Font.DemiBold
                }
            }

            Rectangle {
                visible: root.players.length > 0
                anchors.horizontalCenter: parent.horizontalCenter
                y: 1080 - 88 - height
                height: 88
                width: whoRow.implicitWidth + 52
                radius: 44
                color: root.a(root.panel, 0.82)
                border.width: 1
                border.color: Qt.rgba(1, 1, 1, 0.12)

                Row {
                    id: whoRow
                    anchors.verticalCenter: parent.verticalCenter
                    x: 20
                    spacing: 22

                    Stack {
                        anchors.verticalCenter: parent.verticalCenter
                    }

                    T {
                        anchors.verticalCenter: parent.verticalCenter
                        text: root.names(root.players.map((p) => p.name))
                        font.pixelSize: 26
                    }

                    Rectangle {
                        visible: !!root.d.game
                        anchors.verticalCenter: parent.verticalCenter
                        width: 1
                        height: 36
                        color: Qt.rgba(1, 1, 1, 0.16)
                    }

                    T {
                        visible: !!root.d.game
                        anchors.verticalCenter: parent.verticalCenter
                        text: root.d.game || ""
                        color: root.soft
                        font.pixelSize: 24
                        font.weight: Font.DemiBold
                    }
                }
            }
        }
    }

    Component {
        id: play

        Item {
            Gradient2 {
                ax: 1
                ay: 0
                bx: 0
                by: 1
                cb: root.a(root.accent2, 0.18)
            }

            ColumnLayout {
                x: 104
                width: 1920 - 208 - 640 - 96
                anchors.verticalCenter: parent.verticalCenter
                spacing: 36

                Brand {}

                Grad {
                    wrapWidth: 1920 - 208 - 640 - 96
                    text: root.heading(root.texts.play_title)
                    font.pixelSize: 112 * root.faceSize
                }

                T {
                    visible: text.length > 0
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    text: root.texts.play_line || ""
                    color: root.soft
                    font.pixelSize: 32
                    font.weight: Font.DemiBold
                }

                ColumnLayout {
                    Layout.topMargin: 12
                    spacing: 22

                    Repeater {
                        model: root.d.steps || []

                        RowLayout {
                            required property string modelData
                            required property int index
                            spacing: 24

                            Rectangle {
                                Layout.preferredWidth: 60
                                Layout.preferredHeight: 60
                                radius: 30
                                color: root.a(root.accentDeep, 0.28)
                                border.width: 1
                                border.color: root.a(root.accent, 0.7)

                                T {
                                    anchors.centerIn: parent
                                    text: index + 1
                                    font.pixelSize: 28
                                    font.weight: Font.ExtraBold
                                }
                            }

                            T {
                                Layout.maximumWidth: 1920 - 208 - 640 - 96 - 84
                                wrapMode: Text.WordWrap
                                text: modelData
                                color: root.inkSoft
                                font.pixelSize: 32
                                font.weight: Font.DemiBold
                            }
                        }
                    }
                }
            }

            ColumnLayout {
                x: 1920 - 104 - 640
                width: 640
                anchors.verticalCenter: parent.verticalCenter
                spacing: 28

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 360 + cardBody.implicitHeight + 56
                    radius: 30
                    color: root.panel
                    border.width: 1
                    border.color: Qt.rgba(1, 1, 1, 0.12)
                    clip: true

                    Rectangle {
                        width: 640
                        height: 360
                        color: root.groundRaised

                        Image {
                            anchors.fill: parent
                            fillMode: Image.PreserveAspectCrop
                            source: root.d.gamePicture || ""
                        }

                        Rectangle {
                            x: 20
                            y: 20
                            height: 40
                            width: liveRow.implicitWidth + 32
                            radius: 20
                            color: root.a(root.shade, 0.78)

                            Row {
                                id: liveRow
                                anchors.centerIn: parent
                                spacing: 10

                                Rectangle {
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 10
                                    height: 10
                                    radius: 5
                                    color: root.bad
                                }

                                T {
                                    text: qsTr("Live")
                                    font.pixelSize: 20
                                    font.weight: Font.ExtraBold
                                }
                            }
                        }
                    }

                    ColumnLayout {
                        id: cardBody
                        x: 30
                        y: 360 + 26
                        width: 640 - 60
                        spacing: 16

                        T {
                            Layout.fillWidth: true
                            text: root.d.roomTitle || (root.d.hostName ? qsTr("%1's session").arg(root.d.hostName) : qsTr("Our session"))
                            font.pixelSize: 32
                            font.weight: Font.ExtraBold
                        }

                        T {
                            visible: !!root.d.game
                            Layout.fillWidth: true
                            text: root.d.hostName ? qsTr("%1 plays %2").arg(root.d.hostName).arg(root.d.game) : (root.d.game || "")
                            color: root.soft
                            font.pixelSize: 22
                            font.weight: Font.DemiBold
                        }

                        Flow {
                            Layout.fillWidth: true
                            spacing: 10

                            Repeater {
                                model: [
                                    { text: root.d.mixText || "", fill: root.a(root.highlight, 0.12), ink: root.highlightText, on: true },
                                    { text: root.d.policyText || "", fill: root.a(root.accent, 0.2), ink: root.lilac, on: !!root.d["public"] }, // "public" is a reserved word for Qt before 6.10: .public breaks the whole file there
                                    { text: qsTr("Browsers welcome"), fill: Qt.rgba(52 / 255, 211 / 255, 153 / 255, 0.14), ink: "#c6f6e2", on: !!root.d.browsers }
                                ].filter((c) => c.on && c.text)

                                Rectangle {
                                    required property var modelData
                                    height: 38
                                    width: chipText.implicitWidth + 32
                                    radius: 19
                                    color: modelData.fill

                                    T {
                                        id: chipText
                                        anchors.centerIn: parent
                                        text: parent.modelData.text
                                        color: parent.modelData.ink
                                        font.pixelSize: 19
                                    }
                                }
                            }
                        }

                        RowLayout {
                            spacing: 16

                            Stack {
                                size: 44
                            }

                            Text {
                                textFormat: Text.StyledText
                                font.family: root.family
                                font.pixelSize: 24
                                font.weight: Font.Bold
                                color: root.soft
                                text: (root.d.freePlaces >= 0
                                       ? "<font color=\"#34d399\">" + (root.d.freePlaces === 1 ? qsTr("1 place free") : qsTr("%1 places free").arg(root.d.freePlaces))
                                         + "</font> · " + qsTr("%1 / %2 players").arg(root.d.playerCount).arg(root.d.maxPlayers)
                                       : qsTr("%1 playing").arg(root.d.playerCount || 0))
                            }
                        }
                    }
                }

                Card {
                    brand: true
                    radius: 26
                    Layout.fillWidth: true
                    Layout.preferredHeight: 176

                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: 22
                        spacing: 24

                        Rectangle {
                            visible: (root.d.qrRows || []).length > 0
                            Layout.preferredWidth: 132
                            Layout.preferredHeight: 132
                            radius: 14
                            color: "#f3f1ff"

                            Canvas {
                                id: qr
                                anchors.fill: parent
                                anchors.margins: 8
                                property var rows: root.d.qrRows || []
                                onRowsChanged: requestPaint()
                                onPaint: {
                                    const ctx = getContext("2d");
                                    ctx.clearRect(0, 0, width, height);
                                    const n = rows.length;
                                    if (!n)
                                        return;
                                    const cell = width / n;
                                    ctx.fillStyle = root.panel;
                                    for (let y = 0; y < n; ++y) {
                                        const row = rows[y];
                                        for (let x = 0; x < row.length; ++x) {
                                            if (row[x] === "1")
                                                ctx.fillRect(Math.floor(x * cell), Math.floor(y * cell), Math.ceil(cell), Math.ceil(cell));
                                        }
                                    }
                                }
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            readonly property var queue: root.d.queue || ({})

                            T {
                                text: parent.queue.title ? parent.queue.title
                                    : (root.d.qrRows || []).length > 0 ? qsTr("Scan, or open") : qsTr("Want in?")
                                color: root.body
                                font.pixelSize: 22
                            }

                            T {
                                Layout.fillWidth: true
                                wrapMode: Text.WrapAnywhere
                                maximumLineCount: 2
                                text: (root.d.qrRows || []).length > 0 ? (root.d.joinShown || "") : qsTr("Ask in the chat for an invite")
                                color: "#ffffff"
                                font.pixelSize: 26
                                font.weight: Font.ExtraBold
                            }

                            // The viewer queue: how to get in line, who plays and who is next
                            T {
                                visible: !!parent.queue.then
                                Layout.fillWidth: true
                                wrapMode: Text.WordWrap
                                text: parent.queue.then || ""
                                color: root.body
                                font.pixelSize: 19
                            }
                            T {
                                visible: (parent.queue.playing || []).length > 0
                                Layout.fillWidth: true
                                elide: Text.ElideRight
                                text: qsTr("Playing: %1").arg((parent.queue.playing || []).join(", "))
                                color: "#c9c3ea"
                                font.pixelSize: 18
                            }
                            T {
                                visible: (parent.queue.next || []).length > 0
                                Layout.fillWidth: true
                                elide: Text.ElideRight
                                text: qsTr("Next: %1").arg((parent.queue.next || []).join(", ")) + (parent.queue.more ? " +" + parent.queue.more : "")
                                color: "#c9c3ea"
                                font.pixelSize: 18
                            }
                        }
                    }
                }
            }
        }
    }

    Component {
        id: difficulties

        Item {
            Rectangle {
                anchors.fill: parent
                color: root.groundDeep
            }

            Gradient2 {
                color: "transparent"
                ax: 0.5
                ay: 0
                bx: 0.5
                by: 1
                ca: Qt.rgba(245 / 255, 185 / 255, 66 / 255, 0.10)
                cb: root.a(root.accent, 0.18)
            }

            Brand {
                x: 104
                y: 88
            }

            ColumnLayout {
                anchors.centerIn: parent
                spacing: 56

                ColumnLayout {
                    Layout.alignment: Qt.AlignHCenter
                    spacing: 24

                    C.Icon {
                        Layout.alignment: Qt.AlignHCenter
                        iconName: "wifi"
                        size: 96
                        color: root.wait
                    }

                    T {
                        Layout.alignment: Qt.AlignHCenter
                        Layout.maximumWidth: 1920 - 208
                        wrapMode: Text.WordWrap
                        horizontalAlignment: Text.AlignHCenter
                        text: root.heading(root.texts.difficulties_title)
                        font.pixelSize: 120 * root.faceSize
                        font.weight: root.faceOn ? root.face.weight : Font.ExtraBold
                        font.family: root.faceOn ? root.face.family : root.family
                        font.letterSpacing: root.faceOn ? root.face.tracking : 0
                    }

                    T {
                        visible: text.length > 0
                        Layout.alignment: Qt.AlignHCenter
                        Layout.maximumWidth: 1100
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WordWrap
                        text: root.texts.difficulties_line || ""
                        color: root.body
                        font.pixelSize: 36
                        font.weight: Font.DemiBold
                    }
                }

                Card {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.preferredWidth: 920
                    Layout.preferredHeight: rowsColumn.implicitHeight + 24

                    Column {
                        id: rowsColumn
                        x: 36
                        y: 12
                        width: parent.width - 72

                        Repeater {
                            model: root.d.connection || []

                            Item {
                                required property var modelData
                                required property int index
                                width: rowsColumn.width
                                height: 84

                                Rectangle {
                                    visible: index > 0
                                    width: parent.width
                                    height: 1
                                    color: Qt.rgba(1, 1, 1, 0.08)
                                }

                                RowLayout {
                                    anchors.fill: parent
                                    spacing: 22

                                    Rectangle {
                                        Layout.preferredWidth: 16
                                        Layout.preferredHeight: 16
                                        radius: 8
                                        color: modelData.tone === "good" ? root.good : modelData.tone === "wait" ? root.wait
                                             : modelData.tone === "bad" ? root.bad : root.dim
                                    }

                                    T {
                                        Layout.fillWidth: true
                                        text: modelData.what
                                        font.pixelSize: 28
                                    }

                                    T {
                                        text: modelData.state
                                        font.pixelSize: 26
                                        color: modelData.tone === "good" ? "#c6f6e2" : modelData.tone === "wait" ? "#fde4a8"
                                             : modelData.tone === "bad" ? "#ffc2d1" : root.soft
                                    }
                                }
                            }
                        }
                    }
                }

                T {
                    visible: text.length > 0
                    Layout.alignment: Qt.AlignHCenter
                    text: root.texts.difficulties_footer || ""
                    color: root.dim
                    font.pixelSize: 24
                    font.weight: Font.DemiBold
                }
            }
        }
    }

    Component {
        id: ending

        Item {
            Gradient2 {
                ax: 0.5
                ay: -0.2
                bx: 0.5
                by: 1.2
                ca: root.a(root.accent, 0.26)
                cb: root.a(root.accent2, 0.24)
            }

            Brand {
                x: 104
                y: 88
            }

            ColumnLayout {
                anchors.centerIn: parent
                spacing: 44

                Grad {
                    Layout.alignment: Qt.AlignHCenter
                    wrapWidth: 1920 - 208
                    horizontalAlignment: Text.AlignHCenter
                    text: root.heading(root.texts.ending_title)
                    font.pixelSize: 150 * root.faceSize
                }

                RowLayout {
                    id: stats
                    readonly property var list: {
                        let l = [];
                        if (root.d.game)
                            l.push({ label: qsTr("Played"), value: root.d.game });
                        l.push({ label: qsTr("Together for"), value: root.d.togetherText || "" });
                        l.push({ label: qsTr("Players"), value: root.players_text(root.d.seenCount || 0) });
                        return l;
                    }
                    Layout.alignment: Qt.AlignHCenter
                    Layout.preferredWidth: 1360
                    spacing: 24

                    Repeater {
                        model: stats.list

                        Card {
                            required property var modelData
                            Layout.fillWidth: true
                            Layout.preferredWidth: 100
                            Layout.preferredHeight: 150
                            radius: 26

                            ColumnLayout {
                                x: 32
                                y: 30
                                width: parent.width - 64
                                spacing: 8

                                T {
                                    text: modelData.label
                                    color: root.label
                                    font.pixelSize: 20
                                    font.weight: Font.ExtraBold
                                    font.letterSpacing: 3.2
                                    font.capitalization: Font.AllUppercase
                                }

                                T {
                                    Layout.fillWidth: true
                                    text: modelData.value
                                    font.pixelSize: 46
                                    font.weight: Font.ExtraBold
                                }
                            }
                        }
                    }
                }

                RowLayout {
                    visible: (root.d.seenNames || []).length > 0
                    Layout.alignment: Qt.AlignHCenter
                    spacing: 18

                    Stack {
                        size: 60
                        max: 6
                        edge: root.ground
                    }

                    T {
                        text: qsTr("Played by %1").arg(root.names(root.d.seenNames || []))
                        color: root.body
                        font.pixelSize: 30
                        font.weight: Font.DemiBold
                    }
                }
            }

            RowLayout {
                x: 104
                width: 1920 - 208
                y: 1080 - 88 - height
                spacing: 24

                Rectangle {
                    visible: !!root.d.nextLine
                    Layout.preferredHeight: 64
                    Layout.preferredWidth: nextRow.implicitWidth + 56
                    radius: 32
                    color: root.a(root.accentDeep, 0.18)
                    border.width: 1
                    border.color: root.a(root.accent, 0.6)

                    Row {
                        id: nextRow
                        anchors.centerIn: parent
                        spacing: 14

                        C.Icon {
                            anchors.verticalCenter: parent.verticalCenter
                            iconName: "calendar"
                            size: 26
                            color: root.brandText
                        }

                        T {
                            anchors.verticalCenter: parent.verticalCenter
                            text: root.d.nextLine || ""
                            font.pixelSize: 26
                        }
                    }
                }

                Rectangle {
                    visible: !!root.d.channelLine
                    Layout.preferredHeight: 64
                    Layout.preferredWidth: followText.implicitWidth + 56
                    radius: 32
                    color: Qt.rgba(1, 1, 1, 0.06)
                    border.width: 1
                    border.color: Qt.rgba(1, 1, 1, 0.14)

                    T {
                        id: followText
                        anchors.centerIn: parent
                        text: qsTr("Follow %1").arg(root.d.channelLine || "")
                        font.pixelSize: 26
                    }
                }

                Item { Layout.fillWidth: true }

                T {
                    visible: root.d.joinMode === "web"
                    text: qsTr("Play together: %1").arg(root.d.joinShown || "")
                    color: root.dim
                    font.pixelSize: 22
                    font.weight: Font.DemiBold
                }
            }
        }
    }

    // ------------------------------------------------------------ the scenes standing upright

    /** The look's ground, and its picture where uprightScene() puts it: below the words, or above and behind them. */
    component UprightGround: Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop { position: 0; color: Qt.darker(root.groundDeep, 1.35) }
            GradientStop { position: 0.4; color: root.ground }
            GradientStop { position: 0.46; color: root.ground }
            GradientStop { position: 1; color: root.groundDeep }
        }

        // The app's own look has no picture: its two glows
        Canvas {
            id: uprightGlows
            anchors.fill: parent
            visible: root.backdrop.length === 0
            readonly property color ca: root.a(root.accent, 0.42)
            readonly property color cb: root.a(root.accent2, 0.30)
            onCaChanged: requestPaint()
            onCbChanged: requestPaint()
            onPaint: {
                const ctx = getContext("2d");
                ctx.clearRect(0, 0, width, height);
                const glow = (x, y, r, c) => {
                    const g = ctx.createRadialGradient(x, y, 0, x, y, r);
                    g.addColorStop(0, c);
                    g.addColorStop(0.75, "rgba(0,0,0,0)");
                    ctx.fillStyle = g;
                    ctx.fillRect(0, 0, width, height);
                };
                glow(width * 0.1, height * 0.98, 1150, ca);
                glow(width * 1.0, height * 0.72, 900, cb);
            }
        }

        Image {
            readonly property var at: root.standing.picture
            visible: root.backdrop.length > 0
            x: at.x
            y: at.y
            width: at.w
            height: at.h
            source: root.backdrop
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            cache: true
        }

        // The picture comes out of the ground where it begins, and goes into it where it ends before the frame does
        Rectangle {
            visible: root.backdrop.length > 0 && !root.standing.top
            y: root.standing.picture.y
            width: parent.width
            height: 380
            gradient: Gradient {
                GradientStop { position: 0; color: root.ground }
                GradientStop { position: 0.35; color: root.a(root.ground, 0.82) }
                GradientStop { position: 1; color: root.a(root.ground, 0) }
            }
        }

        Rectangle {
            visible: root.backdrop.length > 0 && root.standing.top
            y: root.standing.picture.h - 520
            width: parent.width
            height: parent.height - y
            gradient: Gradient {
                GradientStop { position: 0; color: root.a(root.groundDeep, 0) }
                GradientStop { position: 0.55; color: root.groundDeep }
                GradientStop { position: 1; color: root.groundDeep }
            }
        }
    }

    /** What a scene says, in the free part, in the middle of it. */
    component UprightBody: ColumnLayout {
        x: root.box.x
        width: root.box.w
        // A little above the middle: the picture has its own room below
        y: root.box.y + Math.max(0, (root.box.h - (root.standing.top ? 0 : 90) - implicitHeight) / 2)
        spacing: 26
    }

    component UprightTitle: Grad {
        id: uprightTitle
        Layout.alignment: Qt.AlignHCenter
        Layout.maximumWidth: root.box.w
        // Two lines of about the same length instead of one word alone in the second
        wrapWidth: text.length > 16 && text.length <= 30 ? root.box.w * 0.8 : root.box.w
        horizontalAlignment: Text.AlignHCenter
        /** Smaller for a long one of the streamer's own, so that it never takes more than about three lines. */
        font.pixelSize: (text.length > 30 ? 84 : text.length > 18 ? 108 : 128) * root.faceSize
    }

    component UprightLine: T {
        visible: text.length > 0
        Layout.fillWidth: true
        Layout.leftMargin: 50
        Layout.rightMargin: 50
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
        maximumLineCount: 3
        color: root.body
        font.pixelSize: 42
        font.weight: Font.Bold
    }

    Component {
        id: startingUpright

        Item {
            UprightGround {}

            UprightBody {
                T {
                    Layout.alignment: Qt.AlignHCenter
                    text: qsTr("Live in")
                    color: root.label
                    font.pixelSize: 36
                    font.letterSpacing: 7
                    font.capitalization: Font.AllUppercase
                }

                T {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.preferredHeight: 230
                    verticalAlignment: Text.AlignVCenter
                    text: root.d.countdown || ""
                    font.pixelSize: 250
                    font.weight: Font.ExtraBold
                    font.letterSpacing: -9
                    font.features: { "tnum": 1 }
                }

                UprightTitle {
                    text: root.heading(root.texts.starting_title)
                }

                UprightLine {
                    text: root.texts.starting_line || ""
                }

                Stack {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.topMargin: 20
                    visible: root.players.length > 0
                    size: 124
                    max: 6
                    edge: root.ground
                }

                T {
                    Layout.alignment: Qt.AlignHCenter
                    visible: root.players.length > 0
                    text: root.players.length === 1 ? qsTr("1 in the room") : qsTr("%1 in the room").arg(root.players.length)
                    color: root.soft
                    font.pixelSize: 32
                }
            }
        }
    }

    Component {
        id: lobbyUpright

        Item {
            UprightGround {}

            // The lobby as everywhere, in the free part: one big and the others below it
            SceneLobby {
                x: root.box.x
                y: root.box.y
                width: root.box.w
                height: root.box.h
                scene: root
                upright: true
            }
        }
    }

    Component {
        id: brbUpright

        Item {
            UprightGround {}

            UprightBody {
                Pill {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.bottomMargin: 20
                    tone: "wait"
                    scale: 1.45
                    text: qsTr("Back in about %1 min").arg(root.d.breakMinutes || 1)
                }

                UprightTitle {
                    text: root.heading(root.texts.brb_title)
                }

                UprightLine {
                    text: root.texts.brb_line || ""
                }

                Stack {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.topMargin: 30
                    visible: root.players.length > 0
                    size: 132
                    max: 6
                    edge: root.ground
                }

                T {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.maximumWidth: root.box.w
                    visible: root.players.length > 0
                    text: root.names(root.players.map((p) => p.name))
                    color: root.soft
                    font.pixelSize: 32
                }
            }
        }
    }

    Component {
        id: playUpright

        Item {
            UprightGround {}

            UprightBody {
                id: playBody
                readonly property var queue: root.d.queue || ({})
                readonly property bool address: (root.d.joinShown || "").length > 0 && root.d.joinMode !== "invite"
                spacing: 24

                UprightTitle {
                    text: root.heading(playBody.queue.title || root.texts.play_title)
                }

                // Who watches on a phone cannot scan what the phone shows: the address comes first
                Card {
                    Layout.fillWidth: true
                    Layout.topMargin: 14
                    Layout.preferredHeight: addressColumn.implicitHeight + 68
                    brand: true
                    radius: 40

                    ColumnLayout {
                        id: addressColumn
                        x: 36
                        y: 34
                        width: parent.width - 72
                        spacing: 10

                        T {
                            Layout.alignment: Qt.AlignHCenter
                            text: !playBody.address ? qsTr("Want in?") : root.d.joinMode === "app" ? qsTr("Get the app") : qsTr("Open in your browser")
                            color: root.body
                            font.pixelSize: 34
                        }

                        T {
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            text: playBody.address ? root.d.joinShown : qsTr("Ask in the chat for an invite")
                            color: "#ffffff"
                            font.pixelSize: 60
                            font.weight: Font.ExtraBold
                            fontSizeMode: Text.HorizontalFit
                            minimumPixelSize: 30
                        }

                        T {
                            Layout.fillWidth: true
                            visible: text.length > 0
                            horizontalAlignment: Text.AlignHCenter
                            wrapMode: Text.WordWrap
                            text: playBody.queue.title ? qsTr("Get in line with your name")
                                : playBody.address && root.d.roomTitle ? qsTr("Public rooms → “%1”").arg(root.d.roomTitle) : ""
                            color: root.lilac
                            font.pixelSize: 34
                        }
                    }
                }

                Row {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.topMargin: 6
                    visible: (root.d.qrRows || []).length > 0
                    spacing: 26

                    QrCode {
                        width: 150
                        height: 150
                        rows: root.d.qrRows || []
                        ink: root.panel
                    }

                    Column {
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 4

                        T {
                            text: qsTr("Or scan it")
                            font.pixelSize: 36
                        }

                        T {
                            text: qsTr("from another screen")
                            color: root.soft
                            font.pixelSize: 30
                        }
                    }
                }

                UprightLine {
                    visible: text.length > 0 && !(playBody.queue.playing || []).length
                    text: root.texts.play_line || ""
                    font.pixelSize: 34
                    maximumLineCount: 2
                    color: root.soft
                }

                UprightLine {
                    visible: (playBody.queue.playing || []).length > 0
                    text: qsTr("Playing: %1").arg((playBody.queue.playing || []).join(", "))
                    font.pixelSize: 34
                    maximumLineCount: 1
                }

                UprightLine {
                    visible: (playBody.queue.next || []).length > 0
                    text: qsTr("Next: %1").arg((playBody.queue.next || []).join(", ")) + (playBody.queue.more ? " +" + playBody.queue.more : "")
                    font.pixelSize: 34
                    maximumLineCount: 1
                    color: root.soft
                }
            }
        }
    }

    Component {
        id: difficultiesUpright

        Item {
            UprightGround {}

            UprightBody {
                C.Icon {
                    Layout.alignment: Qt.AlignHCenter
                    iconName: "wifi"
                    size: 132
                    color: root.wait
                }

                UprightTitle {
                    text: root.heading(root.texts.difficulties_title)
                }

                UprightLine {
                    text: root.texts.difficulties_line || ""
                }

                Card {
                    Layout.fillWidth: true
                    Layout.leftMargin: 60
                    Layout.rightMargin: 60
                    Layout.topMargin: 14
                    Layout.preferredHeight: uprightRows.implicitHeight + 24

                    Column {
                        id: uprightRows
                        x: 40
                        y: 12
                        width: parent.width - 80

                        Repeater {
                            model: root.d.connection || []

                            RowLayout {
                                required property var modelData
                                width: uprightRows.width
                                height: 88
                                spacing: 22

                                Rectangle {
                                    Layout.preferredWidth: 18
                                    Layout.preferredHeight: 18
                                    radius: 9
                                    color: modelData.tone === "good" ? root.good : modelData.tone === "wait" ? root.wait
                                         : modelData.tone === "bad" ? root.bad : root.dim
                                }

                                T {
                                    Layout.fillWidth: true
                                    text: modelData.what
                                    font.pixelSize: 34
                                }

                                T {
                                    text: modelData.state
                                    font.pixelSize: 32
                                    color: modelData.tone === "good" ? "#c6f6e2" : modelData.tone === "wait" ? "#fde4a8"
                                         : modelData.tone === "bad" ? "#ffc2d1" : root.soft
                                }
                            }
                        }
                    }
                }

                UprightLine {
                    text: root.texts.difficulties_footer || ""
                    color: root.soft
                    font.pixelSize: 32
                }
            }
        }
    }

    Component {
        id: endingUpright

        Item {
            UprightGround {}

            UprightBody {
                UprightTitle {
                    text: root.heading(root.texts.ending_title)
                }

                UprightLine {
                    visible: text.length > 0
                    text: root.d.game ? qsTr("We played %1").arg(root.d.game) : ""
                }

                RowLayout {
                    Layout.fillWidth: true
                    Layout.topMargin: 16
                    spacing: 24

                    Repeater {
                        model: [{ label: qsTr("Together for"), value: root.d.togetherText || "" },
                                { label: qsTr("Players"), value: String(root.d.seenCount || 0) }]

                        Card {
                            required property var modelData
                            Layout.fillWidth: true
                            Layout.preferredWidth: 100
                            Layout.preferredHeight: 176
                            radius: 34

                            Column {
                                anchors.centerIn: parent
                                width: parent.width - 48
                                spacing: 6

                                T {
                                    width: parent.width
                                    horizontalAlignment: Text.AlignHCenter
                                    text: modelData.label
                                    color: root.label
                                    font.pixelSize: 30
                                }

                                T {
                                    width: parent.width
                                    horizontalAlignment: Text.AlignHCenter
                                    text: modelData.value
                                    font.pixelSize: 58
                                    font.weight: Font.ExtraBold
                                }
                            }
                        }
                    }
                }

                Stack {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.topMargin: 20
                    visible: root.players.length > 0
                    size: 132
                    max: 6
                    edge: root.ground
                }

                UprightLine {
                    text: (root.d.seenNames || []).length > 0 ? qsTr("Played by %1").arg(root.names(root.d.seenNames || [])) : ""
                    font.pixelSize: 34
                    maximumLineCount: 2
                }

                UprightLine {
                    text: root.d.nextLine || ""
                    color: root.lilac
                    font.pixelSize: 36
                }
            }
        }
    }
}
