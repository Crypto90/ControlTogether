import QtQuick
import QtQuick.Effects

// A short note at the foot of the window: what went wrong or what happened (QmlBackend's error()),
// in the card of every box (ModalDialog.qml), with an amber badge. It stays long enough to be read
// (longer for longer words), stays while the pointer is on it, and a click or the × closes it.
// The newest note takes the place of the one before.
Item {
    id: toast

    property string title: ""
    property string text: ""
    property bool shown: false
    /** How long it stays: time to read it, between 4 and 10 seconds. */
    readonly property int readMs: Math.max(4000, Math.min(10000, 1600 + 55 * (title.length + text.length)))

    function show(newTitle, newText) {
        title = newTitle || "";
        text = newText || "";
        shown = true;
        timer.restart();
    }

    function hide() {
        shown = false;
    }

    readonly property int maxWidth: Math.max(260, Math.min(560, (parent ? parent.width : 600) - 32))
    // As wide as the words need, up to maxWidth: badge, gaps, the × and the padding around
    readonly property real wordsWidth: Math.max(titleMeasure.implicitWidth, textMeasure.implicitWidth)

    anchors.horizontalCenter: parent ? parent.horizontalCenter : undefined
    anchors.bottom: parent ? parent.bottom : undefined
    anchors.bottomMargin: 28
    width: Math.min(maxWidth, Math.ceil(wordsWidth) + 18 + 36 + 14 + 10 + 28 + 14)
    height: card.height
    z: 1000
    visible: opacity > 0
    opacity: shown ? 1 : 0
    Behavior on opacity {
        NumberAnimation { duration: toast.shown ? 200 : 380; easing.type: Easing.OutCubic }
    }
    transform: Translate {
        y: toast.shown ? 0 : 14
        Behavior on y {
            NumberAnimation { duration: 260; easing.type: Easing.OutCubic }
        }
    }

    Timer {
        id: timer
        interval: toast.readMs
        running: toast.shown && !hover.hovered
        onTriggered: toast.hide()
    }

    // The words at their natural width, for the card's width
    Text {
        id: titleMeasure
        visible: false
        textFormat: Text.PlainText
        text: toast.title
        font: titleText.font
    }
    Text {
        id: textMeasure
        visible: false
        textFormat: Text.PlainText
        text: toast.text
        font: bodyText.font
    }

    Rectangle {
        id: card
        width: parent.width
        height: Math.max(64, words.implicitHeight + 28)
        radius: 18
        gradient: Gradient {
            GradientStop { position: 0; color: "#231d45" }
            GradientStop { position: 1; color: "#17132f" }
        }
        border.width: 1
        border.color: Qt.rgba(1, 1, 1, 0.11)
        layer.enabled: true
        layer.effect: MultiEffect {
            shadowEnabled: true
            shadowColor: Qt.rgba(0, 0, 0, 0.55)
            shadowBlur: 0.7
            shadowVerticalOffset: 6
        }

        // The amber light behind the badge, as a warning box has it
        Rectangle {
            x: 1
            y: 1
            width: 140
            height: parent.height - 2
            radius: 17
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: Qt.rgba(245 / 255, 185 / 255, 66 / 255, 0.13) }
                GradientStop { position: 1; color: Qt.rgba(245 / 255, 185 / 255, 66 / 255, 0) }
            }
        }

        Rectangle {
            id: badge
            x: 18
            y: 14
            width: 36
            height: 36
            radius: 12
            color: Qt.rgba(245 / 255, 185 / 255, 66 / 255, 0.14)
            border.width: 1
            border.color: Qt.rgba(245 / 255, 185 / 255, 66 / 255, 0.38)

            Icon {
                anchors.centerIn: parent
                size: 18
                iconName: "alert"
                color: Theme.wait
            }
        }

        Column {
            id: words
            x: badge.x + badge.width + 14
            y: 14
            width: card.width - x - 14 - 28 - 10
            spacing: 2

            Text {
                id: titleText
                width: parent.width
                visible: text.length > 0
                text: toast.title
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
                color: Theme.text
                font.pixelSize: 15
                font.weight: Font.ExtraBold
            }

            Text {
                id: bodyText
                width: parent.width
                visible: text.length > 0
                text: toast.text
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
                lineHeight: 1.22
                color: Theme.textSoft
                font.pixelSize: 14
            }
        }

        HoverHandler {
            id: hover
        }
        TapHandler {
            onTapped: toast.hide()
        }

        // The ×
        Rectangle {
            anchors.right: parent.right
            anchors.rightMargin: 12
            y: 14
            width: 28
            height: 28
            radius: 14
            color: closeHover.hovered ? Qt.rgba(1, 1, 1, 0.11) : Qt.rgba(1, 1, 1, 0.06)
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Close")

            Icon {
                anchors.centerIn: parent
                size: 12
                iconName: "close"
                color: Theme.textSoft
            }
            HoverHandler {
                id: closeHover
            }
        }
    }
}
