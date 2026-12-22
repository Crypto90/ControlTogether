import QtQuick
import QtQuick.Layouts

import org.streetpea.chiaking

import "../controls" as C

// Where a web page lies on one of the stream's pictures, and how large: for the keys and the controller, and for those
// who want it exactly in a corner. By hand it is done on the picture itself (SourcePicture.qml).
C.SettingsRow {
    id: row

    required property string sourceId
    /** "wide" or "upright". */
    required property string picture
    required property rect at

    readonly property bool up: picture === "upright"
    readonly property real fullW: up ? 1080 : 1920
    readonly property real fullH: up ? 1920 : 1080
    // The upright picture's top and lower part have the app's own things over them (UprightLayout.js)
    readonly property real upper: up ? 150 : 40
    readonly property real lower: up ? 1160 : 1040
    readonly property real side: up ? 24 : 40
    readonly property var spots: [[0, 0], [1, 0], [2, 0], [0, 1], [1, 1], [2, 1], [0, 2], [1, 2], [2, 2]]

    function spot(col, line, w, h) {
        return Qt.point(col === 0 ? side : col === 1 ? (fullW - w) / 2 : fullW - side - w,
                        line === 0 ? upper : line === 1 ? (upper + lower - h) / 2 : lower - h);
    }

    function put(x, y, w) {
        Chiaki.sources.place(sourceId, picture, x, y, w);
    }

    /** Which of the choices it is on, 0 for none of them. */
    readonly property int current: {
        if (Math.abs(at.width - fullW) < 2 && Math.abs(at.x) < 2 && Math.abs(at.y - (fullH - at.height) / 2) < 2)
            return 1;
        const found = spots.findIndex((s) => {
            const p = spot(s[0], s[1], at.width, at.height);
            return Math.abs(p.x - at.x) < 2 && Math.abs(p.y - at.y) < 2;
        });
        return found < 0 ? 0 : found + 2;
    }

    subtitle: qsTr("Or drag it on the picture above.")
    textMinimum: 200

    C.Dropdown {
        Layout.preferredWidth: 170
        Accessible.name: row.title
        model: [qsTr("Where you put it"), qsTr("Whole picture"), qsTr("Top left"), qsTr("Top"), qsTr("Top right"), qsTr("Left"), qsTr("Middle"),
                qsTr("Right"), qsTr("Bottom left"), qsTr("Bottom"), qsTr("Bottom right")]
        currentIndex: row.current
        onActivated: (index) => {
            if (index === 1) {
                row.put(0, (row.fullH - row.fullW * row.at.height / row.at.width) / 2, row.fullW);
            } else if (index > 1) {
                // A page as large as the picture has no corners to go to: smaller first
                const w = row.at.width > row.fullW * 0.8 ? row.fullW * 0.4 : row.at.width;
                const p = row.spot(row.spots[index - 2][0], row.spots[index - 2][1], w, w * row.at.height / row.at.width);
                row.put(p.x, p.y, w);
            }
        }
    }

    C.ValueSlider {
        Layout.preferredWidth: 170
        valueWidth: 52
        Accessible.name: qsTr("%1: size").arg(row.title)
        from: 5
        to: Math.max(100, Math.ceil(value))
        stepSize: 1
        value: row.at.width / row.fullW * 100
        valueText: qsTr("%1 %").arg(Math.round(row.at.width / row.fullW * 100))
        onMoved: {
            // Its middle stays where it is
            const w = value / 100 * row.fullW, h = w * row.at.height / row.at.width;
            row.put(row.at.x + (row.at.width - w) / 2, row.at.y + (row.at.height - h) / 2, w);
        }
    }
}
