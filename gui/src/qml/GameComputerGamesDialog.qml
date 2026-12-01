import QtQuick
import QtQuick.Controls as QQC
import org.streetpea.chiaking
import "controls" as C

// Starting a game on the host's game computer from the stream menu: Steam's games installed there
// (session.gameComputerGames, asked for when it opens), all of them in a list that scrolls with
// the box, a field to find one, and Big Picture as the box's own answer.
C.ModalDialog {
    id: dialog

    property var session: null
    property string there: qsTr("the game computer")
    /** The game chosen (its Steam app id), read when it closes; -1 none, 0 Big Picture. */
    property int chosen: -1
    property string filter: ""

    readonly property var games: session ? session.gameComputerGames : []
    readonly property bool loading: !!session && session.gameComputerGamesLoading
    readonly property var shown: {
        const f = filter.trim().toLowerCase();
        return f.length === 0 ? games : games.filter((g) => g.name.toLowerCase().indexOf(f) >= 0);
    }

    kind: "question"
    iconName: "play"
    kicker: there
    title: qsTr("Start a game on %1").arg(there)
    text: loading ? qsTr("Asking Steam there for its games…")
        : session && session.gameComputerGamesProblem ? session.gameComputerGamesProblem
        : qsTr("Steam starts the game there; it comes up in your picture in a moment.")
    primaryText: qsTr("Big Picture")
    secondaryText: qsTr("Cancel")
    size: "wide"
    bodyBesideBadge: false

    onAboutToShow: {
        chosen = -1;
        filter = "";
        if (session)
            session.gameComputerListGames();
    }
    onPrimaryChosen: chosen = 0

    C.Field {
        width: parent ? parent.width : 400
        visible: dialog.games.length > 8
        iconName: "search"
        hint: qsTr("Find a game")
        text: dialog.filter
        onTextEdited: dialog.filter = text
    }

    Column {
        width: parent ? parent.width : 400
        spacing: 2

        Repeater {
            model: dialog.shown

            delegate: QQC.AbstractButton {
                id: row
                required property var modelData
                width: parent.width
                height: 40
                hoverEnabled: true
                focusPolicy: Qt.NoFocus
                onClicked: {
                    dialog.chosen = modelData.appid;
                    dialog.close();
                }

                background: Rectangle {
                    radius: 8
                    color: row.hovered ? "#241d3d" : "transparent"
                }

                contentItem: Row {
                    spacing: 10
                    leftPadding: 10

                    C.Icon {
                        anchors.verticalCenter: parent.verticalCenter
                        iconName: "play"
                        size: 15
                        color: row.hovered ? "#cdb6ff" : C.Theme.textSoft
                    }

                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        width: row.width - 50
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                        text: row.modelData.name
                        font.pixelSize: 14
                        font.weight: Font.DemiBold
                        color: C.Theme.text
                    }
                }
            }
        }

        Text {
            visible: !dialog.loading && dialog.games.length > 0 && dialog.shown.length === 0
            text: qsTr("No game there is called like that.")
            font.pixelSize: 13
            color: C.Theme.textSoft
        }
    }
}
