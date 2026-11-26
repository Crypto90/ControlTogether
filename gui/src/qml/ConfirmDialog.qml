import QtQuick
import "controls" as C

// A question over the window (Main.qml's showConfirmDialog): its answers say what they do
// ("Delete", "Cancel"), red where it can't be undone. Return or Cross gives the primary
// answer, Escape or Circle the other.
C.ModalDialog {
    id: dialog
    property var callback
    property var rejectCallback

    /**
     * options: kind ("question", "danger", "warning", …), kicker (the small line above the title),
     * icon, yes and no (the answers' words), danger, size, xCancels (false: the × only closes, for a
     * "no" that does more than cancel, such as skipping a version).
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
        dialog.open();
    }

    // After the box has gone: an answer may ask the next question in this same box
    onPrimaryChosen: {
        const then = callback;
        if (then)
            Qt.callLater(then);
    }
    onSecondaryChosen: {
        const then = rejectCallback;
        if (then)
            Qt.callLater(then);
    }
}
