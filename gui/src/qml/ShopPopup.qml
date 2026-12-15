import QtQuick
import QtQuick.Controls

import org.streetpea.chiaking
import "controls" as C

// The shop (Shop.qml) over its window: from the friends panel a gift for a friend, from the
// settings for oneself. Escape or a click beside it closes it.
Popup {
    id: popup

    signal sent(string fp)
    signal wear(string what)

    /** Opens it: see Shop.start(). */
    function show(a) {
        open();
        shop.start(a);
    }

    /** Something chosen at once (the friends panel's pictures, test/friends-shot.cpp). */
    function pick(it) {
        shop.openItem(it.what, false);
    }

    parent: Overlay.overlay
    x: 0
    y: 0
    width: parent ? parent.width : 0
    height: parent ? parent.height : 0
    padding: 0
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    background: Rectangle { color: Qt.rgba(5 / 255, 4 / 255, 16 / 255, 0.72) }
    Overlay.modal: Item {}

    contentItem: Item {
        MouseArea {
            anchors.fill: parent
            onClicked: shop.close()
        }
        Shop {
            id: shop
            readonly property bool small: popup.width < 760
            anchors.fill: parent
            anchors.topMargin: small ? 0 : 20
            anchors.bottomMargin: small ? 0 : 20
            anchors.leftMargin: small ? 0 : Math.max(28, (parent.width - 1400) / 2)
            anchors.rightMargin: small ? 0 : Math.max(28, (parent.width - 1400) / 2)
            onClosed: popup.close()
            onSent: (fp) => {
                popup.close();
                popup.sent(fp);
            }
            onWear: (what) => popup.wear(what)
        }
    }
    onClosed: shop.keep()
}
