import QtQuick

// The app's own item (gui/include/livepreview.h) shows the live stream's picture; here it stays empty
Item {
    property bool upright: false
    property size streamSize: Qt.size(0, 0)
    readonly property bool showing: true
}
