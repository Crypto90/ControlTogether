import QtQuick

import org.streetpea.chiaking

import "livepaste.js" as Copied

// Pasting a live stream's address or key from the clipboard, for the settings (LivePlace.qml) and the stream menu
// (LivePanel.qml): both take only what looks like one, and say what is wrong otherwise.
TextInput {
    id: paste

    // A text item is the one thing in QML that reaches the clipboard. Never seen, emptied again at once
    visible: false
    echoMode: TextInput.Password

    function take() {
        text = "";
        paste.paste();
        const got = text.trim();
        text = "";
        return got;
    }

    /** The copied stream key becomes this place's (while live it connects with it). Says what went wrong, "" if nothing. */
    function key(id) {
        const got = take();
        if (got.length === 0)
            return qsTr("Nothing is copied yet.");
        if (/^rtmps?:\/\//i.test(got))
            return qsTr("That is a stream URL. The key is the other one.");
        // One word and no address: anything else on the clipboard is no key
        if (Copied.copied(got).key !== got)
            return qsTr("What you copied does not look like a stream key.");
        return Chiaki.live.saveKey(id, got);
    }

    /** Whichever of the two was copied, or both at once, goes where it belongs (TikTokSetup.qml). As key(). */
    function either(id) {
        const got = take();
        if (got.length === 0)
            return qsTr("Nothing is copied yet.");
        const found = Copied.copied(got);
        if (!found.url && !found.key)
            return qsTr("What you copied is neither the server URL nor the stream key.");
        if (found.url)
            Chiaki.live.setPlace(id, "server", found.url);
        return found.key ? Chiaki.live.saveKey(id, found.key) : "";
    }

    /** The copied address becomes this place's. As key(). */
    function url(id) {
        const got = take();
        if (got.length === 0)
            return qsTr("Nothing is copied yet.");
        if (!/^rtmps?:\/\/\S+$/i.test(got))
            return qsTr("What you copied does not start with rtmp:// or rtmps://.");
        Chiaki.live.setPlace(id, "server", got);
        return "";
    }
}
