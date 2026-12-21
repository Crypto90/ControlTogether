import QtQuick

// A QR code from its rows of "0" and "1" (Chiaki.scenes.data.qrRows), dark on a light card.
Rectangle {
    id: qr

    property var rows: []
    property color ink: "#15122b"

    radius: Math.round(width * 0.1)
    color: "#f3f1ff"

    Canvas {
        anchors.fill: parent
        anchors.margins: Math.round(parent.width * 0.06)
        readonly property var rows: qr.rows
        readonly property color ink: qr.ink
        onRowsChanged: requestPaint()
        onInkChanged: requestPaint()
        onWidthChanged: requestPaint()
        onPaint: {
            const ctx = getContext("2d");
            ctx.clearRect(0, 0, width, height);
            const n = rows.length;
            if (!n)
                return;
            const cell = width / n;
            ctx.fillStyle = ink;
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
