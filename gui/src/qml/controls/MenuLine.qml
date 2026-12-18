import QtQuick
import QtQuick.Controls

// A thin line between the groups of a menu (C.MenuEntry), of the app's own look.
MenuSeparator {
    height: visible ? implicitHeight : 0
    topPadding: 4
    bottomPadding: 4
    leftPadding: 6
    rightPadding: 6
    contentItem: Rectangle {
        implicitHeight: 1
        color: Theme.line
    }
}
