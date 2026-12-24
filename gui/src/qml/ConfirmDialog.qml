import QtQuick
import QtQuick.Controls
import "controls" as C

// A question over the window (Main.qml's showConfirmDialog): its answers say what they do
// ("Delete", "Cancel"), red where it can't be undone. Return or Cross gives the primary
// answer, Escape or Circle the other.
C.ModalDialog {
    id: dialog
    property var callback
    property var rejectCallback
    /** One choice that goes with the primary answer, under the text: its words, what it does, and whether it is on. */
    property string choice: ""
    property string choiceNote: ""
    property bool choiceOn: false

    /**
     * options: kind ("question", "danger", "warning", …), kicker (the small line above the title),
     * icon, yes and no (the answers' words), danger, size, xCancels (false: the × only closes, for a
     * "no" that does more than cancel, such as skipping a version), choice ({ text, note, on }: a check
     * box under the text; the callback gets whether it is on).
     */
    function ask(title, text, callback, rejectCallback, options) {
        const o = options || {};
        dialog.title = title;
        dialog.text = text;
        dialog.callback = callback;
        dialog.rejectCallback = rejectCallback;
        dialog.kind = o.kind || (o.danger ? "danger" : "question");
        dialog.kicker = o.kicker || "";
        dialog.iconName = o.icon || "";
        dialog.size = o.size || (text.length > 260 ? "wide" : text.length > 0 ? "medium" : "small");
        dialog.primaryText = o.yes || qsTr("Continue");
        dialog.secondaryText = o.no || qsTr("Cancel");
        dialog.danger = !!o.danger || dialog.kind === "danger";
        dialog.closeWith = o.xCancels === false ? "close" : "secondary";
        dialog.choice = o.choice ? o.choice.text : "";
        dialog.choiceNote = o.choice ? o.choice.note || "" : "";
        dialog.choiceOn = !!o.choice && !!o.choice.on;
        dialog.open();
    }

    // After the box has gone: an answer may ask the next question in this same box
    onPrimaryChosen: {
        const then = callback;
        const on = choiceOn;
        if (then && choice.length > 0)
            Qt.callLater(() => then(on));
        else if (then)
            Qt.callLater(then);
    }
    onSecondaryChosen: {
        const then = rejectCallback;
        if (then)
            Qt.callLater(then);
    }

    // The choice is in the ring too: Up from the answers, then Return or Cross
    picks: choice.length > 0 ? 1 : 0
    onPicked: choiceOn = !choiceOn

    AbstractButton {
        id: choiceRow
        visible: dialog.choice.length > 0
        width: parent ? parent.width : implicitWidth
        padding: 12
        hoverEnabled: true
        // The box has the keys
        focusPolicy: Qt.NoFocus
        Accessible.role: Accessible.CheckBox
        Accessible.checkable: true
        Accessible.checked: dialog.choiceOn
        Accessible.name: dialog.choice
        Accessible.description: dialog.choiceNote
        onClicked: dialog.choiceOn = !dialog.choiceOn

        background: Rectangle {
            readonly property bool ringed: dialog.ringShown && dialog.pick === 0
            radius: 14
            color: Qt.rgba(1, 1, 1, choiceRow.down ? 0.09 : choiceRow.hovered ? 0.07 : 0.04)
            border.width: ringed ? 2 : 1
            border.color: ringed ? C.Theme.focus : C.Theme.line
        }

        contentItem: Item {
            implicitHeight: words.height

            Rectangle {
                id: mark
                width: 20
                height: 20
                radius: 6
                color: dialog.choiceOn ? C.Theme.brandFrom : "transparent"
                border.width: dialog.choiceOn ? 0 : 2
                border.color: C.Theme.textDim

                C.Icon {
                    anchors.centerIn: parent
                    visible: dialog.choiceOn
                    size: 13
                    iconName: "check"
                    color: "#ffffff"
                }
            }

            Column {
                id: words
                x: 32
                width: parent.width - 32
                spacing: 3

                Text {
                    width: parent.width
                    text: dialog.choice
                    textFormat: Text.PlainText
                    wrapMode: Text.WordWrap
                    font.pixelSize: 15
                    font.weight: Font.DemiBold
                    color: C.Theme.text
                }

                Text {
                    width: parent.width
                    visible: dialog.choiceNote.length > 0
                    text: dialog.choiceNote
                    textFormat: Text.PlainText
                    wrapMode: Text.WordWrap
                    lineHeight: 1.2
                    font.pixelSize: 13
                    color: C.Theme.textSoft
                }
            }
        }
    }
}
