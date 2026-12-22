import QtQuick
import QtQuick.Effects

import org.streetpea.chiaking

import "UprightLayout.js" as Layout

// The upright picture of the live stream as the settings page shows it: a phone with four people of the app's own
// in it, laid out as chosen (UprightStage.qml), over a game cut as the app cuts it (uprightpicture.cpp). Shaded is
// about where TikTok and YouTube lay their own things over it. The game can be dragged to the part that shows.
Item {
    id: phone

    /** One layout whatever is chosen, small, without the shading ("" for the chosen one). */
    property string onlyLayout: ""
    readonly property bool small: onlyLayout.length > 0
    readonly property var cfg: Chiaki.live.values
    readonly property bool draggable: !small && !stage.lay.whole
    property real radius: width * 0.055
    /** The part of the game that shows, of 100. */
    signal moved(int x, int y)

    height: Math.round(width * 16 / 9)

    readonly property var people: [["Nova", "nova", "PS5 (galactic purple)"], ["Mika", "mika", "PS5 (starlight blue)"],
                                   ["Leo", "leo", "PS5 (chroma teal)"], ["Ava", "ava", "PS5 (nova pink)"]]
        .map((p, i) => ({ slot: i, name: p[0], camera: true, camUrl: Qt.resolvedUrl("preview/" + p[1] + ".jpg"), controller: 1,
                          look: "colour", lookColour: p[2] }))

    /** What of a 16 x 9 picture shows in a place w x h, as uprightpicture.cpp's Cut(): {x, y, w, h} in its units. */
    function cut(w, h, zoom, fx, fy) {
        const shape = w / Math.max(1, h);
        const cw = Math.min(16, 9 * shape) / Math.max(1, zoom);
        const ch = cw / shape;
        return { x: Math.max(0, Math.min(16 - cw, fx * 16 - cw / 2)), y: Math.max(0, Math.min(9 - ch, fy * 9 - ch / 2)), w: cw, h: ch };
    }

    Item {
        id: inside
        anchors.fill: parent
        layer.enabled: true
        layer.smooth: true
        layer.effect: MultiEffect {
            maskEnabled: true
            maskSource: corners
            maskThresholdMin: 0.5
            maskSpreadAtMin: 1.0
        }

        Item {
            id: canvas
            width: Layout.UPRIGHT_W
            height: Layout.UPRIGHT_H
            scale: phone.width / width
            transformOrigin: Item.TopLeft

            Rectangle {
                anchors.fill: parent
                color: "#000000"
            }

            Image {
                id: around
                anchors.fill: parent
                visible: false
                source: "preview/game.jpg"
                sourceSize.height: 270
                fillMode: Image.PreserveAspectCrop
            }

            MultiEffect {
                anchors.fill: parent
                visible: stage.lay.blurred
                source: around
                blurEnabled: true
                blur: 1
                blurMax: 64
                opacity: 0.45
            }

            Item {
                id: place
                readonly property var part: phone.cut(width, height, phone.small ? 1 : (phone.cfg.upright_zoom || 100) / 100,
                                                      phone.small || phone.cfg.upright_x === undefined ? 0.5 : phone.cfg.upright_x / 100,
                                                      phone.small || phone.cfg.upright_y === undefined ? 0.5 : phone.cfg.upright_y / 100)
                readonly property real unit: width / part.w
                x: stage.lay.game.x
                y: stage.lay.game.y
                width: stage.lay.game.w
                height: stage.lay.game.h
                clip: true

                Image {
                    source: "preview/game.jpg"
                    x: -place.part.x * place.unit
                    y: -place.part.y * place.unit
                    width: 16 * place.unit
                    height: 9 * place.unit
                }
            }

            UprightStage {
                id: stage
                preview: true
                previewPeople: phone.people
                onlyLayout: phone.onlyLayout
            }

            // About what the apps lay over it
            Canvas {
                anchors.fill: parent
                visible: !phone.small
                opacity: phone.cfg.upright_clear === false ? 0.5 : 1
                onPaint: {
                    const ctx = getContext("2d");
                    ctx.clearRect(0, 0, width, height);
                    for (const r of [[0, 0, width, Layout.UPRIGHT_TOP], [0, Layout.UPRIGHT_CHAT, Layout.UPRIGHT_CHAT_RIGHT, Layout.UPRIGHT_FOOT - Layout.UPRIGHT_CHAT],
                                     [0, Layout.UPRIGHT_FOOT, width, height - Layout.UPRIGHT_FOOT]]) {
                        ctx.save();
                        ctx.beginPath();
                        ctx.rect(r[0], r[1], r[2], r[3]);
                        ctx.clip();
                        ctx.fillStyle = "rgba(8, 6, 20, 0.30)";
                        ctx.fillRect(r[0], r[1], r[2], r[3]);
                        ctx.strokeStyle = "rgba(255, 255, 255, 0.17)";
                        ctx.lineWidth = 16;
                        for (let x = r[0] - r[3]; x < r[0] + r[2] + r[3]; x += 56) {
                            ctx.beginPath();
                            ctx.moveTo(x, r[1] + r[3]);
                            ctx.lineTo(x + r[3], r[1]);
                            ctx.stroke();
                        }
                        ctx.restore();
                    }
                }
            }

            MouseArea {
                property real atX
                property real atY
                property var from: null
                x: place.x
                y: place.y
                width: place.width
                height: place.height
                enabled: phone.draggable
                preventStealing: true
                cursorShape: enabled ? (pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor) : Qt.ArrowCursor
                onPressed: (mouse) => {
                    atX = mouse.x;
                    atY = mouse.y;
                    from = place.part;
                }
                onPositionChanged: (mouse) => {
                    if (!from)
                        return;
                    // The middle of the part that shows, against the pointer: the game comes along with it
                    const mx = from.x + from.w / 2 - (mouse.x - atX) / place.unit, my = from.y + from.h / 2 - (mouse.y - atY) / place.unit;
                    phone.moved(Math.round(Math.max(from.w / 2, Math.min(16 - from.w / 2, mx)) / 16 * 100),
                                Math.round(Math.max(from.h / 2, Math.min(9 - from.h / 2, my)) / 9 * 100));
                }
                onReleased: from = null
                onCanceled: from = null
            }
        }
    }

    Rectangle {
        id: corners
        anchors.fill: parent
        radius: phone.radius
        visible: false
        layer.enabled: true
        layer.smooth: true
    }

    Rectangle {
        anchors.fill: parent
        radius: phone.radius
        color: "transparent"
        border.width: 1
        border.color: Qt.rgba(1, 1, 1, 0.16)
    }
}
