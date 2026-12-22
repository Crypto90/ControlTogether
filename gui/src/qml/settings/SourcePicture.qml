import QtQuick

import org.streetpea.chiaking

import "../controls" as C
import "../scenes" as Scenes

// One of the stream's two pictures on the page Browser sources: the web pages lie on it as in the stream, each in a
// frame that is dragged to its place and pulled at a corner to its size. While live it is the stream's own picture,
// so that what is changed here is seen as the viewers see it; otherwise one of the app's own, with the pages running in it.
Item {
    id: pic

    /** "wide" (1920 x 1080) or "upright" (1080 x 1920). */
    required property string picture
    /** The page that is chosen, by its id. */
    property string chosen: ""
    /** The stream draws this picture now: shown instead of the made-up one. */
    property bool real: false
    /** The settings page's own WebPages, for the made-up one. */
    property Item pages: null
    signal picked(string id)

    readonly property bool up: picture === "upright"
    readonly property real fullW: up ? 1080 : 1920
    readonly property real fullH: up ? 1920 : 1080
    readonly property real unit: width / fullW
    property real guideX: -1
    property real guideY: -1

    implicitHeight: Math.round(width * fullH / fullW)

    /** Only on the streamer's own screen, whose places are those of the wide picture. */
    function mine(box) {
        return !pic.up && (box.where === "screen" || (box.screen && box.where === "upright"));
    }

    /** Whether a page has its place on this picture. */
    function shows(box) {
        return !!box && box.on && (box.where === "both" || box.where === pic.picture || mine(box));
    }

    /** The frames under a point of the picture, the smallest first: one that covers all does not hide the others. */
    function under(x, y) {
        const found = [];
        for (let i = 0; i < boxes.count; i++) {
            const box = boxes.itemAt(i);
            if (shows(box) && x >= box.at.x && x <= box.at.x + box.at.width && y >= box.at.y && y <= box.at.y + box.at.height)
                found.push(box);
        }
        return found.sort((a, b) => a.at.width * a.at.height - b.at.width * b.at.height);
    }

    function boxOf(id) {
        for (let i = 0; i < boxes.count; i++) {
            const box = boxes.itemAt(i);
            if (box && box.sourceId === id)
                return box;
        }
        return null;
    }

    Item {
        anchors.fill: parent
        clip: true

        Loader {
            anchors.fill: parent
            active: pic.real
            sourceComponent: LivePreviewView {
                upright: pic.up
                streamSize: pic.up ? Chiaki.live.uprightSize : Chiaki.live.streamSize
            }
        }

        Image {
            anchors.fill: parent
            visible: !pic.real && !pic.up
            source: "../scenes/preview/game.jpg"
            fillMode: Image.PreserveAspectCrop
            smooth: true
        }

        Loader {
            active: !pic.real && pic.up
            sourceComponent: Scenes.UprightPreview {
                width: pic.width
                // Its game is dragged on the page Live streaming
                enabled: false
            }
        }

        Loader {
            active: !pic.real && !!pic.pages
            sourceComponent: Scenes.WebLayer {
                picture: pic.picture
                mine: !pic.up
                pages: pic.pages
                scale: pic.unit
                transformOrigin: Item.TopLeft
            }
        }
    }

    Rectangle {
        anchors.fill: parent
        radius: pic.up ? pic.width * 0.055 : 0
        color: "transparent"
        border.width: pic.activeFocus ? 2 : 1
        border.color: pic.activeFocus ? C.Theme.focus : Qt.rgba(1, 1, 1, 0.16)
    }

    // Where it snaps to
    Rectangle {
        visible: pic.guideX >= 0
        x: Math.round(pic.guideX * pic.unit)
        width: 1
        height: parent.height
        color: "#5ff0ff"
    }
    Rectangle {
        visible: pic.guideY >= 0
        y: Math.round(pic.guideY * pic.unit)
        width: parent.width
        height: 1
        color: "#5ff0ff"
    }

    Item {
        anchors.fill: parent
        clip: true

        Repeater {
            id: boxes
            model: Chiaki.sources

            Item {
                id: box
                required property string sourceId
                required property string name
                required property bool on
                required property string where
                required property bool screen
                required property rect wide
                required property rect upright
                required property int pageWidth
                required property int pageHeight
                readonly property rect at: pic.up ? upright : wide
                readonly property bool isChosen: sourceId === pic.chosen

                visible: pic.shows(box)
                z: isChosen ? 1 : 0
                x: at.x * pic.unit
                y: at.y * pic.unit
                width: at.width * pic.unit
                height: at.height * pic.unit

                Rectangle {
                    anchors.fill: parent
                    color: "transparent"
                    border.width: box.isChosen ? 2 : 1
                    border.color: box.isChosen ? "#a77bff" : pic.mine(box) ? Qt.rgba(95 / 255, 240 / 255, 1, 0.7) : Qt.rgba(1, 1, 1, 0.55)
                }

                Repeater {
                    model: box.isChosen ? 4 : 0

                    Rectangle {
                        required property int index
                        width: 11
                        height: 11
                        radius: 3
                        color: "#ffffff"
                        border.width: 2
                        border.color: "#8c52ff"
                        // Inside where the page goes to the picture's edge, so that it can always be taken
                        x: Math.max(-box.x, Math.min(pic.width - width - box.x, (index % 2 ? box.width : 0) - width / 2))
                        y: Math.max(-box.y, Math.min(pic.height - height - box.y, (index > 1 ? box.height : 0) - height / 2))
                    }
                }

                Rectangle {
                    // Whose it is says so without being chosen too: nobody else sees it there
                    visible: box.isChosen || pic.mine(box)
                    x: Math.max(4 - box.x, Math.min(pic.width - width - 4 - box.x, (box.width - width) / 2))
                    y: box.y >= 26 ? -26 : Math.max(6, 6 - box.y)
                    width: Math.min(label.implicitWidth + 18, pic.width - 8)
                    height: 21
                    radius: 10.5
                    color: box.isChosen ? "#8c52ff" : "#0f5c68"

                    Text {
                        id: label
                        anchors.fill: parent
                        anchors.leftMargin: 9
                        anchors.rightMargin: 9
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                        text: pic.mine(box) ? qsTr("%1 · only for you").arg(box.name) : box.name
                        color: "#ffffff"
                        font.pixelSize: 11
                        font.weight: Font.ExtraBold
                    }
                }
            }
        }
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        preventStealing: true
        /** What is held: the page, the corner (0 to 3) or -1 for all of it, and where it was. */
        property var held: null
        property bool moved: false

        function corner(x, y) {
            const box = pic.boxOf(pic.chosen);
            if (!pic.shows(box))
                return -1;
            for (let i = 0; i < 4; i++) {
                const cx = Math.max(5, Math.min(pic.width - 5, box.x + (i % 2 ? box.width : 0)));
                const cy = Math.max(5, Math.min(pic.height - 5, box.y + (i > 1 ? box.height : 0)));
                if (Math.abs(x - cx) <= 9 && Math.abs(y - cy) <= 9)
                    return i;
            }
            return -1;
        }

        cursorShape: {
            if (held)
                return held.corner < 0 ? Qt.ClosedHandCursor : held.corner === 0 || held.corner === 3 ? Qt.SizeFDiagCursor : Qt.SizeBDiagCursor;
            const c = containsMouse ? corner(mouseX, mouseY) : -1;
            if (c >= 0)
                return c === 0 || c === 3 ? Qt.SizeFDiagCursor : Qt.SizeBDiagCursor;
            return containsMouse && pic.under(mouseX / pic.unit, mouseY / pic.unit).length > 0 ? Qt.OpenHandCursor : Qt.ArrowCursor;
        }

        onPressed: (event) => {
            pic.forceActiveFocus(Qt.MouseFocusReason);
            moved = false;
            const at = corner(event.x, event.y);
            const list = pic.under(event.x / pic.unit, event.y / pic.unit);
            // The chosen one stays in hand where it lies under others; a click alone takes the next
            const box = at >= 0 ? pic.boxOf(pic.chosen) : list.find((b) => b.sourceId === pic.chosen) || list[0] || null;
            if (!box) {
                held = null;
                return;
            }
            const was = box.sourceId === pic.chosen;
            held = { id: box.sourceId, corner: at, x: event.x, y: event.y, rect: Qt.rect(box.at.x, box.at.y, box.at.width, box.at.height),
                     shape: box.pageWidth / box.pageHeight, was: was };
            if (!was)
                pic.picked(box.sourceId);
        }

        onPositionChanged: (event) => {
            if (!held)
                return;
            const dx = (event.x - held.x) / pic.unit, dy = (event.y - held.y) / pic.unit;
            if (!moved && Math.abs(event.x - held.x) + Math.abs(event.y - held.y) < 4)
                return;
            moved = true;
            const r = held.rect;
            const near = 7 / pic.unit;
            pic.guideX = pic.guideY = -1;
            if (held.corner >= 0) {
                // The opposite corner stays where it is
                const right = held.corner % 2 === 1, low = held.corner > 1;
                const byX = r.width + (right ? dx : -dx), byY = (r.height + (low ? dy : -dy)) * held.shape;
                let w = Math.max(40, Math.abs(byX - r.width) > Math.abs(byY - r.width) ? byX : byY);
                // To the picture's edge, if it is almost there
                const edge = right ? pic.fullW - r.x : r.x + r.width;
                if (Math.abs(w - edge) < near) {
                    w = edge;
                    pic.guideX = right ? pic.fullW - 1 : 0;
                }
                const h = w / held.shape;
                Chiaki.sources.place(held.id, pic.picture, right ? r.x : r.x + r.width - w, low ? r.y : r.y + r.height - h, w);
                return;
            }
            let x = r.x + dx, y = r.y + dy;
            for (const [to, line] of [[0, 0], [(pic.fullW - r.width) / 2, pic.fullW / 2], [pic.fullW - r.width, pic.fullW - 1]]) {
                if (Math.abs(x - to) < near) {
                    x = to;
                    pic.guideX = line;
                    break;
                }
            }
            for (const [to, line] of [[0, 0], [(pic.fullH - r.height) / 2, pic.fullH / 2], [pic.fullH - r.height, pic.fullH - 1]]) {
                if (Math.abs(y - to) < near) {
                    y = to;
                    pic.guideY = line;
                    break;
                }
            }
            Chiaki.sources.place(held.id, pic.picture, x, y, r.width);
        }

        onReleased: (event) => {
            const h = held;
            held = null;
            pic.guideX = pic.guideY = -1;
            if (!h || moved || !h.was)
                return;
            // Clicked once more: the one behind it
            const list = pic.under(event.x / pic.unit, event.y / pic.unit);
            const at = list.findIndex((b) => b.sourceId === h.id);
            if (list.length > 1 && at >= 0)
                pic.picked(list[(at + 1) % list.length].sourceId);
        }
        onCanceled: {
            held = null;
            pic.guideX = pic.guideY = -1;
        }
    }

    // After a click the arrow keys move it, with Shift by a single unit; not a stop for Tab or the controller, for
    // whom each page has "Place" and "Size" (SourceCard.qml)
    Keys.onPressed: (event) => {
        const box = boxOf(chosen);
        const step = event.modifiers & Qt.ShiftModifier ? 1 : 10;
        const by = ({ [Qt.Key_Left]: [-1, 0], [Qt.Key_Right]: [1, 0], [Qt.Key_Up]: [0, -1], [Qt.Key_Down]: [0, 1] })[event.key];
        if (!by || !shows(box))
            return;
        Chiaki.sources.place(chosen, picture, box.at.x + by[0] * step, box.at.y + by[1] * step, box.at.width);
        event.accepted = true;
    }
}
