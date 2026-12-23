import QtQuick
import QtQuick.Controls

// A line of a menu, of the app's own look (the stream menu's first): an icon, the text, a softer line
// under it saying what the choice does, a tick for the one of a group that is on, red for one that
// removes or throws away; a rounded light under the pointer or the keys. Every menu's lines are these
// (C.Menu): Qt's own looked of another app.
MenuItem {
    id: entry
    property string iconName
    /** Removes somebody or throws something away: red. */
    property bool danger: false
    /** Shows a tick: the one of a group that is on now. */
    property bool chosen: false
    /** A softer line under the text, saying what the choice does. */
    property string detail

    height: visible ? implicitHeight : 0
    implicitHeight: detail.length > 0 ? 52 : 38
    leftPadding: 10
    rightPadding: 16
    topPadding: 0
    bottomPadding: 0
    font.pixelSize: 14
    font.weight: danger || chosen ? Font.Bold : Font.DemiBold
    opacity: enabled ? 1 : 0.45
    indicator: Item {}
    arrow: Item {}

    contentItem: Item {
        // Measured at once, not by a Row: the menu takes its width before it opens
        readonly property int iconSpace: entry.iconName.length > 0 ? 27 : 0
        readonly property bool hasDetail: entry.detail.length > 0
        /** A button's picture at the end (icon.source): the controller's button that does the same. */
        readonly property int hintSpace: entry.icon.source.toString().length > 0 ? 30 : 0
        implicitWidth: iconSpace + Math.max(entryText.implicitWidth + (entry.chosen ? 25 : 0),
            hasDetail ? detailText.implicitWidth : 0) + hintSpace
        implicitHeight: hasDetail ? 36 : 20

        Icon {
            anchors.verticalCenter: parent.verticalCenter
            visible: entry.iconName.length > 0
            iconName: entry.iconName
            size: 17
            color: entry.danger ? "#ff8fa8" : entry.chosen ? "#cdb6ff" : Theme.textSoft
        }

        Text {
            id: entryText
            x: parent.iconSpace
            y: Math.round((parent.height - implicitHeight - (parent.hasDetail ? detailText.implicitHeight + 1 : 0)) / 2)
            textFormat: Text.PlainText
            text: entry.text
            font: entry.font
            color: entry.danger ? "#ffb3c4" : Theme.text
        }

        Text {
            id: detailText
            visible: parent.hasDetail
            x: parent.iconSpace
            y: entryText.y + entryText.implicitHeight + 1
            textFormat: Text.PlainText
            text: entry.detail
            font.pixelSize: 12
            font.weight: Font.Normal
            color: Theme.textSoft
        }

        Image {
            visible: parent.hintSpace > 0
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            width: 20
            height: 20
            sourceSize.width: 40
            sourceSize.height: 40
            fillMode: Image.PreserveAspectFit
            source: entry.icon.source
        }

        Icon {
            y: entryText.y + Math.round((entryText.implicitHeight - height) / 2)
            x: entryText.x + entryText.implicitWidth + 10
            visible: entry.chosen
            iconName: "check"
            size: 15
            color: "#cdb6ff"
        }
    }

    background: Rectangle {
        implicitHeight: entry.implicitHeight
        radius: 10
        color: entry.highlighted ? Qt.rgba(140 / 255, 82 / 255, 1, 0.20)
             : entry.chosen ? Qt.rgba(1, 1, 1, 0.05) : "transparent"
    }
}
