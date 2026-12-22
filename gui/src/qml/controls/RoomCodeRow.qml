import QtQuick
import QtQuick.Layouts
import QtQuick.Controls

// The room code among the invites (docs/room-codes.md): twelve digits to say or type instead
// of an invite, with what friends do with them and a button that copies them.
Rectangle {
    id: row
    property string title: qsTr("Room code")
    property string note
    /** "1234 5678 9012" */
    property string code
    /** Hide the figures (streamer mode): the code can still be copied. */
    property bool secret: false

    Layout.fillWidth: true
    implicitHeight: content.implicitHeight + 24
    radius: 14
    color: Qt.rgba(1, 1, 1, 0.03)
    border.width: 1
    border.color: Theme.line

    // Up and Down go on from Copy, as everywhere else on the page
    Keys.onPressed: (event) => {
        if (event.key !== Qt.Key_Up && event.key !== Qt.Key_Down)
            return;
        const window = row.Window.window;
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

    /** A Copy pill, as the host page's Copy next to each invite. */
    component CopyPill: Button {
        id: pill
        enabled: row.code.length > 0
        text: copied.running ? qsTr("Copied") : qsTr("Copy")
        Accessible.name: qsTr("Copy the room code")
        Keys.onReturnPressed: clicked()
        implicitHeight: 34
        topInset: 0
        bottomInset: 0
        leftInset: 0
        rightInset: 0
        topPadding: 0
        bottomPadding: 0
        leftPadding: 14
        rightPadding: 14
        font.pixelSize: 13
        font.weight: Font.ExtraBold
        onClicked: {
            clipboard.text = row.code;
            clipboard.selectAll();
            clipboard.copy();
            clipboard.text = "";
            copied.restart();
            tiles.flash();
        }
        background: Rectangle {
            implicitWidth: 64
            implicitHeight: 34
            radius: height / 2
            opacity: pill.enabled ? 1 : 0.45
            color: Qt.rgba(1, 1, 1, pill.down ? 0.16 : pill.hovered ? 0.12 : 0.08)
            border.width: pill.visualFocus ? 2 : 1
            border.color: pill.visualFocus ? Theme.focus : Qt.rgba(1, 1, 1, 0.12)
        }
        contentItem: Text {
            textFormat: Text.PlainText
            text: pill.text
            font: pill.font
            color: Theme.text
            opacity: pill.enabled ? 1 : 0.7
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
    }

    Timer {
        id: copied
        interval: 1500
    }

    RowLayout {
        id: content
        anchors {
            left: parent.left
            right: parent.right
            verticalCenter: parent.verticalCenter
            leftMargin: 16
            rightMargin: 12
        }
        spacing: 14
        // Narrow: the tiles on a line of their own, under the title
        readonly property bool narrow: row.width < 520

        Rectangle {
            Layout.alignment: Qt.AlignTop
            width: 30
            height: 30
            radius: 9
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0.0; color: Qt.rgba(140 / 255, 82 / 255, 1, 0.55) }
                GradientStop { position: 1.0; color: Qt.rgba(0, 242 / 255, 1, 0.38) }
            }

            Icon {
                anchors.centerIn: parent
                iconName: "hash"
                size: 16
                color: "white"
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 6

            RowLayout {
                Layout.fillWidth: true
                spacing: 14

                Label {
                    textFormat: Text.PlainText
                    text: row.title
                    font.pixelSize: 16
                    font.bold: true
                }

                RoomCodeDigits {
                    id: tilesWide
                    visible: !content.narrow
                    code: row.code
                    secret: row.secret
                    size: 16
                }

                Item {
                    Layout.fillWidth: true
                }

                // Narrow: Copy next to the title, the tiles get the line below to themselves
                CopyPill {
                    visible: content.narrow
                }
            }

            RoomCodeDigits {
                id: tilesNarrow
                visible: content.narrow
                code: row.code
                secret: row.secret
                size: 16
            }

            Label {
                Layout.fillWidth: true
                visible: text.length > 0
                wrapMode: Text.WordWrap
                opacity: 0.62
                font.pixelSize: 13
                textFormat: Text.PlainText
                text: row.note
            }
        }

        CopyPill {
            visible: !content.narrow
            Layout.alignment: Qt.AlignVCenter
        }
    }

    /** Both rows of tiles light up together; only one is shown. */
    QtObject {
        id: tiles
        function flash() {
            tilesWide.flash();
            tilesNarrow.flash();
        }
    }
}
