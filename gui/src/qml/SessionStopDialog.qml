import QtQuick
import org.streetpea.chiaking
import "controls" as C

// Ending a session with a console (QmlBackend::closeRequested): rest mode or left on, in the
// look of every other box. The session ends either way; the ×, Escape and Circle keep playing.
// A guest is only asked where the host lets it decide: from 0.8.1 the last one out (the page's
// setparts.js restQuestion() says the same). An older host lets everybody, and then rest mode
// ends it for the others still there.
C.ModalDialog {
    id: dialog

    /** 0: keep playing, 1: rest mode, 2: leave it on (StreamView stops the session when it closes). */
    property int closeAction: 0

    readonly property var session: Chiaki.session
    readonly property bool guest: !!session && session.coplayGuest
    readonly property string hostName: {
        if (!guest)
            return "";
        const host = (session.coplayPlayers || []).find((p) => p.host);
        return host && host.name ? host.name : "";
    }
    /** No other guest in the room: what a 0.8.1 host asks for before it lets a guest decide. */
    readonly property bool alone: guest && (session.coplayPlayers || []).filter((p) => !p.host).length <= 1
    readonly property string consoleName: !session ? qsTr("the console")
        : session.nickname ? session.nickname
        : session.ps5 ? qsTr("your PS5") : qsTr("your PS4")

    kind: guest && !alone ? "warning" : "question"
    iconName: "moon"
    kicker: guest ? (hostName ? qsTr("Leaving %1’s room").arg(hostName) : qsTr("Leaving the room"))
                  : qsTr("Ending the session")
    title: guest ? (hostName ? qsTr("Put %1’s console into rest mode?").arg(hostName) : qsTr("Put the host’s console into rest mode?"))
                 : qsTr("Put %1 into rest mode?").arg(consoleName)
    text: !guest ? qsTr("The session ends either way. In rest mode the console uses little power, and this app wakes it the next time you play.")
        : alone ? qsTr("You’re the last one here. Rest mode ends the session for %1 too.").arg(hostName || qsTr("the host"))
        : qsTr("That ends the session for everybody in the room. Just leave, and the others play on without you.")
    primaryText: qsTr("Rest mode")
    secondaryText: guest && !alone ? qsTr("Just leave") : qsTr("Leave it on")
    danger: guest && !alone
    // Escape, Circle and the × keep playing: Circle is no answer here, so the secondary shows none
    cancelWith: "close"
    closeWith: "close"
    secondaryGlyph: ""

    onAboutToShow: closeAction = 0
    onPrimaryChosen: closeAction = 1
    onSecondaryChosen: closeAction = 2
}
