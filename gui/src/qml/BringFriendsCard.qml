import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import org.streetpea.chiaking

import "controls" as C

// Bring your friends (docs/friends.md), at the top of the friends list as the page's panel shows it
// (web/js/friends/panel.js buildBring): the Kindred set, one piece of every premium kind, for three
// friends new to ControlTogether who each play 20 minutes with one; who came, how long they played;
// one's friend link to share. Shown while the looks server gave an invite code and the set is not
// one's yet (FriendsClient.invite).
Rectangle {
    id: card

    /** FriendsClient. */
    required property QtObject fr
    /** Copies one's friend link: (text, what). */
    signal copyLink(string text)

    readonly property var brought: fr && fr.bring ? fr.bring.brought || [] : []
    readonly property int done: brought.filter((f) => f.done).length
    readonly property var playing: brought.find((f) => !f.done) || null
    readonly property int minutes: 20
    property bool howOpen: false

    visible: !!fr && fr.enabled && !!fr.invite && !!fr.invite.r && !fr.invite.rewarded
    implicitHeight: column.implicitHeight + 30
    radius: 18
    clip: true
    border.width: 1
    border.color: Qt.rgba(1, 184 / 255, 77 / 255, 0.35)
    color: "#1a1535"
    Accessible.role: Accessible.Grouping
    Accessible.name: qsTr("Bring your friends")

    // The two warm lights of the page's card, top right and bottom left
    Rectangle {
        anchors.fill: parent
        radius: parent.radius
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: Qt.rgba(240 / 255, 70 / 255, 155 / 255, 0.16) }
            GradientStop { position: 0.55; color: "transparent" }
            GradientStop { position: 1.0; color: Qt.rgba(1, 184 / 255, 77 / 255, 0.2) }
        }
    }

    ColumnLayout {
        id: column
        anchors {
            left: parent.left
            right: parent.right
            top: parent.top
            margins: 16
        }
        spacing: 6

        // The prize, all of it: the Kindred set as the shop shows a whole set (its skin, its emotes, you in its
        // nameplate, on its look), moving while it is pointed at
        GiftPicture {
            id: prize
            Layout.fillWidth: true
            // only once its pieces are here: never an empty band (the looks server not reached, its list on its way)
            visible: prize.here
            Layout.preferredHeight: visible ? Math.round(width * 0.46) : 0
            Layout.bottomMargin: visible ? 6 : 0
            what: "set:kindred"
            design: "ginger"
            radius: 12
            held: true
            animate: card.visible && prizeHover.hovered
            name: Chiaki.settings.coplayName || qsTr("You")
            picture: Chiaki.settings.coplayAvatarUrl || ""

            HoverHandler {
                id: prizeHover
            }
        }

        Label {
            textFormat: Text.PlainText
            font.pixelSize: 11
            font.weight: Font.ExtraBold
            font.letterSpacing: 1.5
            color: "#ffd59a"
            text: qsTr("BRING YOUR FRIENDS")
        }

        Label {
            textFormat: Text.PlainText
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            font.pixelSize: 17
            font.bold: true
            color: C.Theme.text
            text: qsTr("The Kindred set, never sold")
        }

        Label {
            textFormat: Text.PlainText
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            font.pixelSize: 13
            lineHeight: 1.15
            color: C.Theme.textSoft
            text: qsTr("Invite three friends who are new to ControlTogether. Once each has played with you for %1 minutes, the whole set is yours.").arg(card.minutes)
        }

        Flow {
            Layout.fillWidth: true
            Layout.topMargin: 4
            spacing: 6

            Repeater {
                model: [qsTr("Skin"), qsTr("Nameplate"), qsTr("Emotes"), qsTr("Entrance"), qsTr("Look")]

                Rectangle {
                    required property string modelData
                    width: chip.implicitWidth + 16
                    height: 22
                    radius: 11
                    color: Qt.rgba(1, 184 / 255, 77 / 255, 0.12)
                    border.width: 1
                    border.color: Qt.rgba(1, 184 / 255, 77 / 255, 0.3)

                    Label {
                        id: chip
                        anchors.centerIn: parent
                        textFormat: Text.PlainText
                        font.pixelSize: 11
                        font.bold: true
                        color: "#ffd59a"
                        text: parent.modelData
                    }
                }
            }
        }

        // Who came: three places, a green ring for 20 minutes played, a gold one on the way
        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 6
            spacing: 10
            Accessible.role: Accessible.StaticText
            Accessible.name: progress.text

            Repeater {
                model: 3

                Item {
                    required property int index
                    readonly property var who: card.brought[index] || null
                    Layout.preferredWidth: 40
                    Layout.preferredHeight: 40

                    C.Avatar {
                        anchors.fill: parent
                        visible: !!parent.who
                        source: parent.who ? parent.who.avatar || "" : ""
                        name: parent.who ? parent.who.name || "?" : "?"
                        ringWidth: 2
                        ringColor: parent.who && parent.who.done ? C.Theme.good : "#f5b942"
                    }

                    Rectangle {
                        anchors.fill: parent
                        visible: !parent.who
                        radius: width / 2
                        color: "transparent"
                        border.width: 2
                        border.color: Qt.rgba(1, 1, 1, 0.25)

                        Label {
                            anchors.centerIn: parent
                            textFormat: Text.PlainText
                            font.pixelSize: 13
                            font.bold: true
                            color: C.Theme.textDim
                            text: String(parent.parent.index + 1)
                        }
                    }
                }
            }

            Label {
                id: progress
                textFormat: Text.PlainText
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                font.pixelSize: 12
                color: C.Theme.textSoft
                text: card.playing
                      ? qsTr("%1 of 3 · %2: %3 of %4 min").arg(Math.min(card.done, 3)).arg(card.playing.name || qsTr("A friend"))
                            .arg(card.playing.minutes).arg(card.minutes)
                      : qsTr("%1 of 3").arg(Math.min(card.done, 3))
            }
        }

        RowLayout {
            Layout.topMargin: 6
            spacing: 8

            C.PillButton {
                id: share
                small: true
                kind: "brand"
                text: qsTr("Share your friend link")
                onClicked: shareMenu.popup(share, 0, share.height + 4)

                C.Menu {
                    id: shareMenu

                    C.MenuEntry {
                        iconName: "gamepad"
                        text: qsTr("For the app")
                        onTriggered: card.copyLink(card.fr.link)
                    }
                    C.MenuEntry {
                        iconName: "browser"
                        text: qsTr("For a web browser")
                        onTriggered: card.copyLink(card.fr.webLink)
                    }
                }
            }

            C.PillButton {
                small: true
                text: qsTr("How it works")
                Accessible.description: card.howOpen ? qsTr("Open") : qsTr("Closed")
                onClicked: card.howOpen = !card.howOpen
            }
        }

        Label {
            textFormat: Text.PlainText
            Layout.fillWidth: true
            Layout.topMargin: 4
            visible: card.howOpen
            wrapMode: Text.WordWrap
            font.pixelSize: 13
            color: C.Theme.textSoft
            text: qsTr("Give a friend your friend link. When they are new to ControlTogether and add you with it, they count once they have played with you for %1 minutes, in your session or theirs. Three friends, from more than one home and on more than one day, bring you the set: a controller skin, a nameplate, emotes, an entrance and a stream look, made for it and never sold, not even to supporters.").arg(card.minutes)
        }
    }
}
