import QtQuick

import "controls" as C

// Help with a game computer (docs/game-computer.md), from Main.qml: how one older than this app
// is updated where it does not update itself (showGameComputerUpdateHelp), and how a Steam Deck
// or PC becomes one (showGameComputerHowTo): facts, a sentence, steps, and the one command for
// Linux and SteamOS in a box to copy. Return or Cross copies the command (then Done), Escape or
// Circle is Done.
C.ModalDialog {
    id: dialog
    /** Chips over the sentence: "It has 0.8.0", "This app is 0.8.1". */
    property var facts: []
    /** Numbered steps under the sentence. */
    property var steps: []
    /** The small heading over the command ("No app there? SteamOS and Linux"); "" for none. */
    property string commandHeading: ""
    /** A command to run there; "" for none. */
    property string command: ""
    /** A small line under the command. */
    property string note: ""
    property bool copied: false

    kind: "neutral"
    iconName: "monitor"
    kicker: qsTr("Game computer")
    size: "wide"
    primaryText: command !== "" ? (copied ? qsTr("Copied") : qsTr("Copy the command")) : qsTr("Done")
    secondaryText: command !== "" ? qsTr("Done") : ""
    primaryCloses: command === "" || copied
    cancelWith: "close"

    onAboutToShow: copied = false
    onPrimaryChosen: {
        if (command !== "" && !copied) {
            commandBox.copyNow();
            copied = true;
        }
    }

    C.ModalFacts {
        visible: dialog.facts.length > 0
        items: dialog.facts
        arrows: true
    }

    C.ModalSteps {
        visible: dialog.steps.length > 0
        items: dialog.steps
    }

    Text {
        visible: dialog.command !== "" && dialog.commandHeading !== ""
        width: parent ? parent.width : 400
        topPadding: 6
        text: dialog.commandHeading.toUpperCase()
        textFormat: Text.PlainText
        wrapMode: Text.WordWrap
        font.pixelSize: 12
        font.weight: Font.ExtraBold
        font.letterSpacing: 1.1
        color: C.Theme.textDim
    }

    C.CommandBox {
        id: commandBox
        visible: dialog.command !== ""
        command: dialog.command
    }

    C.ModalText {
        visible: dialog.note !== ""
        tone: "note"
        text: dialog.note
    }
}
