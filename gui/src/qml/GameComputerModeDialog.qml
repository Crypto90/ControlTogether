import QtQuick
import org.streetpea.chiaking
import "controls" as C

// Switching a SteamOS game computer between Game Mode and Desktop Mode from the stream menu
// (StreamView.askGameComputerMode()), over the game as the question for ending a session is: the
// mouse is the box's while it is up, also where mouse aiming has it otherwise.
C.ModalDialog {
    id: dialog

    /** Set when it opens: to the desktop (from Game Mode), else to Game Mode. */
    property bool toDesktop: true
    property string there: qsTr("the game computer")
    /** The answer, read when it closes: switch. */
    property bool chosen: false

    kind: "question"
    iconName: toDesktop ? "monitor" : "gamepad"
    kicker: there
    title: toDesktop ? qsTr("Switch %1 to Desktop Mode?").arg(there) : qsTr("Switch %1 to Game Mode?").arg(there)
    text: toDesktop
          ? qsTr("Steam closes on %1, and with it the game that runs there. You stay connected: the desktop comes in a few seconds.\n\nThe first time, somebody at %1 chooses on its screen what to share; it remembers it after that.").arg(there)
          : qsTr("The desktop closes on %1, with the programs open there, and Steam starts in Game Mode. You stay connected: the game screen comes in a few seconds.").arg(there)
    primaryText: toDesktop ? qsTr("Switch to Desktop Mode") : qsTr("Switch to Game Mode")
    secondaryText: qsTr("Cancel")

    onAboutToShow: chosen = false
    onPrimaryChosen: chosen = true
}
