import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

ComboBox {
    id: control
    // Its own: in a popup or a window of its own nothing hands the page's dark theme down (dark text on dark)
    Material.theme: Material.Dark
    property bool firstInFocusChain: false
    property bool lastInFocusChain: false
    implicitContentWidthPolicy: ComboBox.WidestText
    // The opened list is never cut off: as wide as its longest entry, and kept inside the window
    popup.width: Math.max(width, implicitContentWidth + leftPadding + rightPadding + 24)
    popup.margins: 8

    // The opened list, of the app's own look (every dropdown's: Qt's own looked of another app): the chosen one
    // bold, a rounded light under the pointer or the keys, below the field
    delegate: ItemDelegate {
        id: entry
        required property int index
        required property var model
        readonly property bool chosen: index === control.currentIndex

        width: ListView.view ? ListView.view.width : implicitWidth
        implicitHeight: 38
        leftPadding: 12
        rightPadding: 12
        hoverEnabled: true
        highlighted: control.highlightedIndex === index
        text: {
            const data = model.modelData;
            if (!control.textRole)
                return data !== undefined ? data : "";
            if (data !== undefined && data !== null && typeof data === "object")
                return data[control.textRole];
            return model[control.textRole];
        }

        contentItem: Text {
            textFormat: Text.PlainText
            text: entry.text
            elide: Text.ElideRight
            verticalAlignment: Text.AlignVCenter
            font.pixelSize: 14
            font.weight: entry.chosen ? Font.ExtraBold : Font.DemiBold
            color: entry.chosen ? Theme.text : "#d9d5f2"
        }

        background: Rectangle {
            radius: 8
            color: entry.highlighted || entry.hovered ? Qt.rgba(140 / 255, 82 / 255, 1, 0.22) : "transparent"
        }
    }

    popup.y: control.height + 4
    popup.padding: 4
    popup.background: Rectangle {
        radius: 12
        color: Theme.popup
        border.width: 1
        border.color: Theme.lineStrong
    }

    Keys.onPressed: (event) => {
        switch (event.key) {
        case Qt.Key_Up:
            if (!popup.visible) {
                let item = nextItemInFocusChain(false);
                if (!firstInFocusChain && item)
                    item.forceActiveFocus(Qt.TabFocusReason);
                event.accepted = true;
            }
            break;
        case Qt.Key_Down:
            if (!popup.visible) {
                let item = nextItemInFocusChain();
                if (!lastInFocusChain && item)
                    item.forceActiveFocus(Qt.TabFocusReason);
                event.accepted = true;
            }
            break;
        case Qt.Key_Return:
            if (popup.visible) {
                activated(highlightedIndex);
                popup.close();
            } else {
                popup.open();
            }
            event.accepted = true;
            break;
        }
    }

    Keys.onReleased: (event) => {
        if (event.key == Qt.Key_Return)
            event.accepted = true;
    }
}
