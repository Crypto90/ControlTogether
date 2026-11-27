import QtQuick

import "controls" as C

// "Delete for everybody?" over the window the chat is in: during a game the chats are windows
// of their own over the picture, where the app's own boxes would not show. ask(then) opens it;
// then() runs once it has closed with Delete.
C.ModalDialog {
    id: dialog

    property var then: null

    function ask(action) {
        then = action;
        open();
    }

    kind: "danger"
    iconName: "chat"
    kicker: qsTr("Chat")
    size: "small"
    title: qsTr("Delete for everybody?")
    text: qsTr("The message goes away for everybody in this chat. Whoever has read it already has seen it.")
    primaryText: qsTr("Delete")
    secondaryText: qsTr("Cancel")
    onPrimaryChosen: {
        const action = dialog.then;
        dialog.then = null;
        if (action)
            Qt.callLater(action);
    }
}
