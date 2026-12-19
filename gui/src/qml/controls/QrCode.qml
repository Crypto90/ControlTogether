import QtQuick

// A QR code on a light card, from its rows of modules ("0101…", Chiaki.qrRows()). With the
// quiet zone phones need around it.
Rectangle {
    id: code
    property var rows: []
    implicitWidth: 190
    implicitHeight: 190
    radius: 14
    color: "#ffffff"

    Canvas {
        id: modules
        anchors.centerIn: parent
        readonly property int count: (code.rows || []).length
        /** Whole pixels for each module: no seams, and even edges. */
        readonly property int cell: count > 0 ? Math.max(1, Math.floor((Math.min(code.width, code.height) - 20) / count)) : 0
        width: Math.max(1, cell * count)
        height: width
        visible: count > 0
        onCellChanged: requestPaint()
        onCountChanged: requestPaint()
        Connections {
            target: code
            function onRowsChanged() {
                modules.requestPaint();
            }
        }
        onPaint: {
            const ctx = getContext("2d");
            ctx.clearRect(0, 0, width, height);
            ctx.fillStyle = "#15122b";
            const rows = code.rows || [];
            for (let y = 0; y < rows.length; ++y)
                for (let x = 0; x < rows[y].length; ++x)
                    if (rows[y][x] === "1")
                        ctx.fillRect(x * cell, y * cell, cell, cell);
        }
    }

    Spinner {
        anchors.centerIn: parent
        visible: modules.count === 0
        size: 34
        lineWidth: 4
    }
}
