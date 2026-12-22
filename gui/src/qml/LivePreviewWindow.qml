import QtQuick
import QtQuick.Window

import org.streetpea.chiaking

// The live stream's wide or upright picture in a window of its own, for another monitor: exactly what the app hands to
// the encoder, game, display, scenes and alerts, before anybody is live too (LivePreviewView, gui/include/livepreview.h).
// Opened from the stream menu's Go live; where it was and how large is kept. A double click fills the monitor.
Window {
    id: win

    /** The stream view: gives the window the game is in. */
    required property Item view
    property bool upright: false

    readonly property size picture: upright ? Chiaki.live.uprightSize : Chiaki.live.streamSize
    readonly property real shape: picture.width / Math.max(1, picture.height)
    readonly property string placeKey: upright ? "preview_upright_at" : "preview_wide_at"
    /** On the game's own monitor it has to stay in front of the game to be seen at all. */
    property bool inFront: false
    readonly property var where: Chiaki.live.places.filter((p) => p.on && (p.shape === "upright") === upright).map((p) => p.name)

    function closeIt() {
        if (upright)
            Chiaki.live.previewUpright = false;
        else
            Chiaki.live.previewWide = false;
    }

    function keep() {
        if (visibility === Window.Windowed && visible && width > 0)
            Chiaki.live.set(placeKey, [x, y, width, height].join(","));
    }

    title: (upright ? qsTr("Upright stream") : qsTr("Wide stream")) + " – "
        + (Chiaki.live.state === "live" && where.length > 0 ? qsTr("live on %1").arg(where.join(", ")) : qsTr("not live yet"))
    color: "#000000"
    flags: inFront ? Qt.Tool : Qt.Window
    transientParent: inFront ? view.streamWindow : null
    minimumWidth: upright ? 180 : 320
    minimumHeight: upright ? 320 : 180
    visible: false

    Component.onCompleted: {
        const screens = Qt.application.screens;
        // The monitor the game is on, by its place: the app's own window does not tell its screen here
        const on = (midX, midY) => screens.findIndex((s) => midX >= s.virtualX && midX < s.virtualX + s.width && midY >= s.virtualY && midY < s.virtualY + s.height);
        const at = Math.max(0, on(view.streamGlobalX + view.width / 2, view.streamGlobalY + view.height / 2));
        const own = screens[at];
        const other = screens.find((s, i) => i !== at) || null;
        inFront = !other;
        const kept = String(Chiaki.live.values[placeKey] || "").split(",").map(Number);
        // Where it was, if that is still on a monitor
        const there = kept.length === 4 && kept.every((n) => isFinite(n)) && kept[2] > 0
            && screens.some((s) => kept[0] + 60 < s.virtualX + s.width && kept[0] + kept[2] - 60 > s.virtualX && kept[1] >= s.virtualY - 1 && kept[1] + 60 < s.virtualY + s.height);
        if (there) {
            x = kept[0];
            y = kept[1];
            width = kept[2];
            height = kept[3];
            // Put onto the game's monitor beside another one, it has to be in front there as well
            inFront = inFront || on(x + width / 2, y + height / 2) === at;
        } else {
            const s = other || own;
            // Beside the game it has room. In front of it both lie small on the left, the wide one above the upright
            // one: right of them is the stream menu, with the buttons that opened them
            const most = inFront ? Math.max(minimumWidth, s.width - 960) : s.width * 0.8;
            const h = Math.round(Math.min(s.height * (inFront ? 0.4 : upright ? 0.8 : 0.5), most / shape));
            height = h;
            width = Math.round(h * shape);
            x = s.virtualX + (upright && !inFront ? s.width - width - 40 : 40);
            y = s.virtualY + (inFront ? (upright ? Math.round(s.height * 0.4) + 110 : 80) : 60);
        }
        visible = true;
        // The keys stay with the game, or with the stream menu where that is a window of its own: it covers the game,
        // so the picture has to go in front of it first
        Qt.callLater(() => {
            win.raise();
            const keys = view.menuWindow || view.streamWindow;
            if (keys)
                keys.requestActivate();
            if (inFront)
                win.raise();
        });
    }

    onXChanged: keepTimer.restart()
    onYChanged: keepTimer.restart()
    onWidthChanged: keepTimer.restart()
    onHeightChanged: keepTimer.restart()
    onClosing: closeIt()

    Timer {
        id: keepTimer
        interval: 600
        onTriggered: win.keep()
    }

    Text {
        anchors.centerIn: parent
        visible: !preview.showing
        width: parent.width - 40
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
        color: "#8f8aad"
        font.pixelSize: 14
        text: qsTr("The picture comes with the game.")
    }

    LivePreviewView {
        id: preview
        anchors.centerIn: parent
        width: Math.min(parent.width, parent.height * win.shape)
        height: width / win.shape
        upright: win.upright
        streamSize: win.picture
    }

    MouseArea {
        anchors.fill: parent
        onDoubleClicked: win.visibility = win.visibility === Window.FullScreen ? Window.Windowed : Window.FullScreen
    }

    Shortcut {
        sequence: "Escape"
        enabled: win.visibility === Window.FullScreen
        onActivated: win.visibility = Window.Windowed
    }
}
