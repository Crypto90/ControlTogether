import QtQuick
import "controls" as C

import org.streetpea.chiaking

// A question the app asks at the start (PSN, a Steam shortcut): the answer, "Don't ask again"
// or "Remind me later". Return or Cross gives the answer, Escape or Circle never asks again,
// Triangle (and the ×) later.
C.ModalDialog {
    id: dialog
    property var remotePlay
    property var callback
    /** What the answer brings, as rows with a check. */
    property var brings: []
    /** Where to find it later, under the rows. */
    property string later: ""
    property bool answered: false

    // Three answers side by side: Remind me later, Don't ask again and the yes
    size: "wide"
    tertiaryText: qsTr("Remind me later")
    secondaryText: qsTr("Don't ask again")
    closeWith: "close"

    onAboutToShow: answered = false
    onPrimaryChosen: {
        answered = true;
        const then = callback;
        if (then)
            Qt.callLater(then);
    }
    onSecondaryChosen: {
        if (dialog.remotePlay)
            Chiaki.settings.remotePlayAsk = false;
        else
            Chiaki.settings.addSteamShortcutAsk = false;
    }
    onClosed: {
        if (answered)
            return;
        // After the Steam question, the PSN one, unless it is done or not wanted
        if (!remotePlay && Chiaki.settings.remotePlayAsk) {
            if (!Chiaki.settings.psnRefreshToken || !Chiaki.settings.psnAuthToken || !Chiaki.settings.psnAuthTokenExpiry || !Chiaki.settings.psnAccountId)
                Qt.callLater(() => root.showPsnReminder());
            else
                Chiaki.settings.remotePlayAsk = false;
        }
    }

    C.ModalChecks {
        visible: dialog.brings.length > 0
        items: dialog.brings
    }

    C.ModalText {
        visible: dialog.later.length > 0
        tone: "note"
        text: dialog.later
    }
}
