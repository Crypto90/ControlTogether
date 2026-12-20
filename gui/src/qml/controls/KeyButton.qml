import QtQuick

import org.streetpea.chiaking

// A key of the app's own that the player chooses (the statistics', the clips'): click it, then press the key.
// Ctrl, Alt or ⌘ with a letter or a digit, or F1 to F24; Escape keeps the one there is, Delete leaves none.
PillButton {
    id: box

    /** The key now: QKeySequence's portable text, empty for none. */
    property string key
    /** Whose key it is ("stats", "clip"), for what else has it (QmlSettings::shortcutUse). */
    property string own
    /** What it is for, for a screen reader. */
    property string what
    readonly property string shown: Chiaki.settings.shortcutText(key)
    /** It waits for the key; `hint` says what to do then. */
    property bool waiting: false
    property string hint: ""
    signal chosen(string key)

    readonly property string ask: qsTr("Press it now, on the keyboard or a Stream Deck. Escape keeps the one you have, Delete leaves none.")

    small: true
    text: waiting ? qsTr("Press the key…") : (shown || qsTr("None"))
    Accessible.name: qsTr("%1: %2").arg(what).arg(shown || qsTr("none"))
    Accessible.description: qsTr("Press to choose another key.")
    onClicked: {
        waiting = !waiting;
        hint = ask;
        if (waiting)
            forceActiveFocus();
    }
    onActiveFocusChanged: if (!activeFocus) waiting = false
    Keys.onPressed: (event) => {
        if (!waiting) {
            FocusChain.handle(box, event);
            return;
        }
        event.accepted = true;
        if (event.key === Qt.Key_Escape) {
            waiting = false;
            return;
        }
        if (event.key === Qt.Key_Delete || event.key === Qt.Key_Backspace) {
            waiting = false;
            chosen("");
            return;
        }
        // A modifier alone: wait for the rest
        if (event.key === Qt.Key_Control || event.key === Qt.Key_Shift || event.key === Qt.Key_Alt || event.key === Qt.Key_Meta)
            return;
        const pressed = Chiaki.settings.shortcutFor(event.key, event.modifiers);
        if (!pressed) {
            hint = qsTr("That one cannot be it: Ctrl, Alt or ⌘ with a letter or a digit, or F1 to F24.");
            return;
        }
        const use = Chiaki.settings.shortcutUse(pressed, own);
        if (use) {
            hint = qsTr("%1 is for %2 already. Press another one.").arg(Chiaki.settings.shortcutText(pressed)).arg(use);
            return;
        }
        waiting = false;
        chosen(pressed);
    }
}
