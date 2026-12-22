import QtQuick

// What was copied, for Paste beside a page's address: a text item is the one thing in QML that reaches the clipboard.
// Never seen, emptied again at once.
TextInput {
    id: paste

    visible: false
    echoMode: TextInput.Password

    function take() {
        text = "";
        paste.paste();
        const got = text.trim();
        text = "";
        return got;
    }
}
