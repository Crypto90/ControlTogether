import QtQuick

import "controls" as C

// The picture at the top of a membership's card in the shop (Shop.qml's "Everything, every week"; the page and the
// phone apps draw the same with web/js/memberart.js): what each one unlocks, shown rather than told.
//   supporter: the newest looks fanned out, drifting, a heart beating
//   streamer:  one look in a gold frame, stars twinkling (a look made just for you)
//   venue:     four controllers lighting up one after another (up to 4 consoles)
//   year:      twelve months filling a ring round "52 looks" (a year of Fridays)
// It moves only while `running` (the card is on the screen and the shop open).
Item {
    id: art

    /** supporter, streamer, venue or year. */
    property string key: ""
    /** The newest looks' pictures (their preview addresses), newest first. */
    property var pictures: []
    property bool running: false
    /** Without the card's own light behind it (the shop's stage has one). */
    property bool bare: false

    implicitHeight: 96
    clip: true

    // A soft light from the top, as the page's
    Rectangle {
        visible: !art.bare
        anchors.fill: parent
        radius: 12
        gradient: Gradient {
            GradientStop { position: 0; color: Qt.rgba(140 / 255, 82 / 255, 1, 0.18) }
            GradientStop { position: 1; color: "transparent" }
        }
    }

    // ---- the clock everything moves by: seconds since it began
    property real t: 0
    FrameAnimation {
        running: art.running && art.visible
        onTriggered: art.t += frameTime
    }

    component LookPicture: Rectangle {
        id: lp
        property string source: ""
        radius: 8
        color: Qt.rgba(1, 1, 1, 0.06)
        clip: true
        Image {
            anchors.fill: parent
            source: lp.source
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            opacity: status === Image.Ready ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: 500 } }
        }
    }

    // ---- Supporter: the newest looks fanned out, a heart beating
    Item {
        anchors.fill: parent
        visible: art.key === "supporter"
        Repeater {
            model: Math.min(3, art.pictures.length)
            delegate: LookPicture {
                required property int index
                readonly property real side: index === 0 ? 0 : index === 1 ? -1 : 1
                width: art.width * 0.46
                height: 64
                x: art.width * 0.27 + side * width * 0.46 + side * 2 * Math.sin(art.t * 1.05 + index)
                y: 18 + (index === 0 ? -4 * Math.sin(art.t * 1.25) : 2 * Math.sin(art.t * 1.0 + index))
                z: index === 0 ? 3 : 3 - index
                rotation: side * (9 + 2 * Math.sin(art.t * 1.0 + index))
                scale: index === 0 ? 1 : 0.9
                opacity: index === 0 ? 1 : 0.85
                source: art.pictures[index] || ""
            }
        }
        Rectangle {
            x: art.width - width - 12
            y: art.height - height - 8
            z: 4
            width: 30
            height: 30
            radius: 15
            // a heartbeat: two beats, then rest
            readonly property real beat: {
                const p = (art.t % 1.6) / 1.6;
                return p < 0.12 ? p / 0.12 * 0.14 : p < 0.24 ? 0.14 * (1 - (p - 0.12) / 0.12) : p < 0.36 ? (p - 0.24) / 0.12 * 0.08 : p < 0.48 ? 0.08 * (1 - (p - 0.36) / 0.12) : 0;
            }
            scale: 1 + beat
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: C.Theme.brandFrom }
                GradientStop { position: 1; color: C.Theme.brandTo }
            }
            C.Icon {
                anchors.centerIn: parent
                iconName: "heart"
                size: 16
                color: "white"
            }
        }
    }

    // ---- Streamer: one look in a gold frame, stars twinkling
    Item {
        anchors.fill: parent
        visible: art.key === "streamer"
        Rectangle {
            id: gold
            x: art.width * 0.23 - 2
            y: 11
            width: art.width * 0.54 + 4
            height: 74
            radius: 10
            color: "#f2c46a"
            // its glow, breathing
            Rectangle {
                anchors.centerIn: parent
                width: parent.width + 8 + 6 * (0.5 + 0.5 * Math.sin(art.t * 1.96))
                height: parent.height + 8 + 6 * (0.5 + 0.5 * Math.sin(art.t * 1.96))
                radius: 14
                z: -1
                color: Qt.rgba(242 / 255, 196 / 255, 106 / 255, 0.12 + 0.12 * (0.5 + 0.5 * Math.sin(art.t * 1.96)))
            }
            LookPicture {
                anchors.fill: parent
                anchors.margins: 2
                source: art.pictures[0] || ""
            }
        }
        Repeater {
            model: [{ x: 0.14, y: 18, size: 14, at: 0 }, { x: 0.82, y: 10, size: 18, at: 0.8 }, { x: 0.77, y: 70, size: 11, at: 1.6 }]
            delegate: Text {
                required property var modelData
                readonly property real p: 0.5 + 0.5 * Math.sin((art.t - modelData.at) / 2.4 * Math.PI * 2)
                x: art.width * modelData.x
                y: modelData.y
                text: "★"
                color: "#f2c46a"
                font.pixelSize: modelData.size
                opacity: 0.2 + 0.8 * p
                scale: 0.8 + 0.35 * p
            }
        }
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            y: art.height - height - 6
            z: 3
            width: yoursText.implicitWidth + 16
            height: 18
            radius: 9
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: "#f7d58a" }
                GradientStop { position: 1; color: "#e8a93a" }
            }
            Text {
                id: yoursText
                anchors.centerIn: parent
                text: qsTr("Yours")
                color: "#2a1e05"
                font.pixelSize: 11
                font.weight: Font.ExtraBold
            }
        }
    }

    // ---- Venue: four controllers lighting up one after another
    Row {
        anchors.centerIn: parent
        visible: art.key === "venue"
        spacing: 10
        Repeater {
            model: 4
            delegate: Rectangle {
                required property int index
                // lit for a moment, each a second after the one before, every four seconds
                readonly property real lit: {
                    const p = ((art.t - index) % 4 + 4) % 4 / 4;
                    return p < 0.12 ? p / 0.12 : p < 0.3 ? 1 : p < 0.42 ? 1 - (p - 0.3) / 0.12 : 0;
                }
                width: 40
                height: 40
                radius: 12
                color: Qt.rgba(52 / 255 * lit + (1 - lit), 211 / 255 * lit + (1 - lit), 153 / 255 * lit + (1 - lit), 0.05 + 0.13 * lit)
                border.width: 1
                border.color: Qt.rgba(52 / 255, 211 / 255, 153 / 255, 0.08 + 0.52 * lit)
                C.Icon {
                    anchors.centerIn: parent
                    iconName: "gamepad"
                    size: 22
                    color: Qt.rgba(1, 1, 1, 0.35 + 0.65 * parent.lit)
                }
            }
        }
    }

    // ---- A year: twelve months filling a ring round "52 looks"
    Item {
        anchors.fill: parent
        visible: art.key === "year"
        Canvas {
            id: ring
            anchors.horizontalCenter: parent.horizontalCenter
            y: 6
            width: 84
            height: 84
            // the month lit last: one every half second, round in six seconds
            readonly property int at: Math.floor((art.t % 6) / 0.5)
            onAtChanged: requestPaint()
            Component.onCompleted: requestPaint()
            onPaint: {
                const ctx = getContext("2d");
                ctx.reset();
                const r = width * 0.4;
                ctx.lineWidth = width * 0.07;
                ctx.lineCap = "round";
                for (let i = 0; i < 12; i++) {
                    const a0 = i / 12 * Math.PI * 2 - Math.PI / 2 + 0.06;
                    const a1 = (i + 1) / 12 * Math.PI * 2 - Math.PI / 2 - 0.06;
                    // lit from the first month to the one now, the rest waiting (all lit while still)
                    const on = !art.running || i <= ring.at;
                    ctx.strokeStyle = on ? "#f0469b" : "rgba(255, 255, 255, 0.12)";
                    ctx.beginPath();
                    ctx.arc(width / 2, height / 2, r, a0, a1);
                    ctx.stroke();
                }
            }
            Connections {
                target: art
                function onRunningChanged() { ring.requestPaint(); }
            }
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            y: 26
            text: "52"
            color: C.Theme.text
            font.pixelSize: 24
            font.weight: Font.Black
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            y: 54
            text: qsTr("looks")
            color: C.Theme.textDim
            font.pixelSize: 10
            font.weight: Font.ExtraBold
            font.letterSpacing: 0.4
        }
    }
}
