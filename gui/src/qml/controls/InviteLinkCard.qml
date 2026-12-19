import QtQuick
import QtQuick.Layouts

// The one link everybody can open: it goes to the page for web browsers, which lets a friend
// without the app join and opens the app for one who has it. First among the invites.
Rectangle {
    id: card
    property string link
    /** Hide the link itself (streamer mode): it can still be copied. */
    property bool secret: false
    property alias copyButton: copyButton

    Layout.fillWidth: true
    implicitHeight: column.implicitHeight + 28
    radius: 14
    color: Qt.rgba(140 / 255, 82 / 255, 1, 0.12)
    border.width: 2
    border.color: Theme.brandFrom

    // Up and Down go on from Copy, as everywhere else on the page
    Keys.onPressed: (event) => {
        if (event.key !== Qt.Key_Up && event.key !== Qt.Key_Down)
            return;
        const window = card.Window.window;
        const item = window ? window.activeFocusItem : null;
        const next = item ? item.nextItemInFocusChain(event.key === Qt.Key_Down) : null;
        if (next)
            next.forceActiveFocus(Qt.TabFocusReason);
        event.accepted = true;
    }

    // Copies any text: a text item is the one thing in QML that reaches the clipboard
    TextEdit {
        id: clipboard
        visible: false
    }

    Timer {
        id: copied
        interval: 1500
    }

    ColumnLayout {
        id: column
        anchors {
            left: parent.left
            right: parent.right
            top: parent.top
            margins: 14
        }
        spacing: 10

        Text {
            text: qsTr("Your link")
            color: Theme.text
            font.pixelSize: 15
            font.weight: Font.ExtraBold
        }

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 38
            radius: 10
            color: Theme.field
            border.width: 1
            border.color: Theme.line

            Text {
                anchors {
                    left: parent.left
                    right: parent.right
                    verticalCenter: parent.verticalCenter
                    leftMargin: 12
                    rightMargin: 12
                }
                elide: Text.ElideRight
                textFormat: Text.PlainText
                color: Theme.textSoft
                font.pixelSize: 13
                // The address up to the key: what follows says who invites
                text: card.secret ? "••••••••••••••••" : card.link.replace(/^https:\/\//, "").replace(/\?.*$/, "")
            }
        }

        PillButton {
            id: copyButton
            Layout.fillWidth: true
            kind: "primary"
            iconName: copied.running ? "check" : "copy"
            text: copied.running ? qsTr("Copied") : qsTr("Copy link")
            enabled: card.link.length > 0
            onClicked: {
                clipboard.text = card.link;
                clipboard.selectAll();
                clipboard.copy();
                clipboard.text = "";
                copied.restart();
            }
        }

        Text {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            lineHeight: 1.15
            color: Theme.textSoft
            font.pixelSize: 13
            text: qsTr("Opens in any browser, on a phone too: nothing to install. Friends with the app can open it there.")
        }
    }
}
