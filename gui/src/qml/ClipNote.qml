import QtQuick
import QtQuick.Layouts
import QtQuick.Controls

import org.streetpea.chiaking

import "controls" as C

// The note that a clip was kept (docs/clips.md): on the game picture right after Save clip, and at the foot
// of the start page when the session is over and clips wait to become a video. Open, or it goes by itself.
Rectangle {
    id: note

    /** The clip it shows ({id, thumb, seconds}), and how many wait (after a session). */
    property var clip: null
    property int waiting: 0
    /**
     * On the game picture, in a window of its own (StreamView.qml), which puts it in its place. Otherwise at the
     * foot of the start page, above `above`.
     */
    property bool playing: false
    /** The clip's page can show now: not over a stream drawn by OpenGL, where the app's own pages are behind it. */
    property bool canOpen: true
    /** How wide it may be. */
    property int room: parent ? parent.width : 600
    property Item above: null

    signal open(string id)

    function show(kept, count) {
        note.clip = kept;
        note.waiting = count || 0;
        note.visible = true;
        hideLater.restart();
    }
    function hide() {
        note.visible = false;
        hideLater.stop();
    }

    visible: false
    z: 31
    x: playing || !parent ? 0 : Math.round((parent.width - width) / 2)
    y: playing || !parent ? 0 : parent.height - height - 22 - (above && above.visible ? above.height + 12 : 0)
    width: Math.min(playing ? 520 : 560, room - 32)
    height: content.implicitHeight + 20
    radius: 18
    border.width: 1
    border.color: Qt.rgba(140 / 255, 82 / 255, 1, 0.4)
    gradient: Gradient {
        orientation: Gradient.Horizontal
        GradientStop { position: 0.0; color: "#2b1f55" }
        GradientStop { position: 0.6; color: C.Theme.cardHigh }
    }

    Timer {
        id: hideLater
        interval: note.playing ? 8000 : 60000
        onTriggered: note.hide()
    }

    RowLayout {
        id: content
        anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter; leftMargin: 10; rightMargin: 10 }
        spacing: 14

        Rectangle {
            Layout.preferredWidth: 100
            Layout.preferredHeight: 56
            radius: 10
            color: "#08061a"
            clip: true
            Image {
                anchors.fill: parent
                source: note.clip ? note.clip.thumb || "" : ""
                fillMode: Image.PreserveAspectCrop
            }
            C.Icon {
                anchors.centerIn: parent
                iconName: "play"
                size: 20
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2

            Label {
                Layout.fillWidth: true
                text: note.waiting > 1 ? qsTr("%1 clips of this evening are waiting").arg(note.waiting)
                    : note.waiting === 1 ? qsTr("Your clip of this evening is waiting")
                    : note.clip ? qsTr("The last %1 are saved").arg(Chiaki.clips.words(note.clip.seconds)) : ""
                textFormat: Text.PlainText
                elide: Text.ElideRight
                font.pixelSize: 14
                font.bold: true
                color: C.Theme.text
            }

            Label {
                Layout.fillWidth: true
                text: note.waiting > 0 ? qsTr("Cut it and make a video of it, wide or upright")
                    : note.canOpen ? qsTr("Make a video of them now, or after the game")
                                   : qsTr("They wait for you on the start page, after the game")
                textFormat: Text.PlainText
                elide: Text.ElideRight
                font.pixelSize: 12
                color: C.Theme.textSoft
            }
        }

        C.PillButton {
            visible: note.canOpen
            kind: "primary"
            small: true
            text: qsTr("Open")
            onClicked: {
                note.hide();
                note.open(note.clip.id);
            }
        }

        C.IconButton {
            iconName: "close"
            small: true
            tip: qsTr("Close")
            onClicked: note.hide()
        }
    }
}
