import QtQuick
import org.streetpea.chiaking
import "controls" as C

// Sleep, restart or shut down the host's game computer from the stream menu (session.gameComputerPower()),
// asked first as switching its mode is: the session ends with it, for everybody in the room.
C.ModalDialog {
    id: dialog

    /** Set when it opens: 1 sleep, 2 restart, 3 shut down (coplay::GcPowerAction). */
    property int action: 1
    property string there: qsTr("the game computer")
    /** It wakes over the network (the app woke it before, or it says it can): sleeping is no goodbye. */
    property bool wakes: false
    /** Friends are in the room: they leave with the session. */
    property bool friends: false
    /** The answer, read when it closes: do it. */
    property bool chosen: false

    readonly property string friendsLine: friends ? "\n\n" + qsTr("Your friends leave the room with the session.") : ""

    kind: action === 1 ? "question" : "warning"
    iconName: action === 1 ? "moon" : action === 2 ? "refresh" : "power"
    kicker: there
    title: action === 1 ? qsTr("Put %1 to sleep?").arg(there)
         : action === 2 ? qsTr("Restart %1?").arg(there)
         : qsTr("Shut down %1?").arg(there)
    text: (action === 1
           ? (wakes ? qsTr("The session ends, and %1 sleeps. Play on it again and the app wakes it.").arg(there)
                    : qsTr("The session ends, and %1 sleeps. Wake it there to play again: it was not set up to wake over the network (controltogether-host wake).").arg(there))
           : action === 2
           ? qsTr("The session ends, and %1 restarts. Programs open there are closed, so what is not saved there is lost. Play on it again in a minute or two.").arg(there)
           : qsTr("The session ends, and %1 shuts down. Programs open there are closed, so what is not saved there is lost. Somebody there switches it on again.").arg(there))
          + friendsLine
    primaryText: action === 1 ? qsTr("Sleep") : action === 2 ? qsTr("Restart") : qsTr("Shut down")
    secondaryText: qsTr("Cancel")
    danger: action === 3

    onAboutToShow: chosen = false
    onPrimaryChosen: chosen = true
}
