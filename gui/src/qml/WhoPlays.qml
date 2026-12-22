import QtQuick
import QtQuick.Layouts
import QtQuick.Controls

import org.streetpea.chiaking

import "controls" as C

// Who plays when one plays at a time (Play Together, "One at a time"), in the stream menu's
// panel. The host chooses: whoever picks up, the host decides (and whether that player may
// hand it on), or taking turns on a clock (its length, the order, pausing, skipping, more
// time, the host in the rotation or not, and skipping who is away). Guests see whose turn it
// is and hand control on or end their turn where the host lets them. The host also decides
// here whether the guests' PS and Share buttons reach the console.
ColumnLayout {
    id: who

    required property var session
    required property bool hosting
    required property var players

    readonly property var control: session ? (session.coplayControl || ({})) : ({})
    readonly property int mode: session ? session.coplayMixMode : 0
    readonly property bool oneAtATime: mode === 1
    readonly property int policy: control.has ? control.policy : 0
    readonly property int you: hosting ? 0 : (control.you || 0)
    readonly property bool youHold: oneAtATime && policy !== 0 && control.holder === you
    readonly property bool clockRuns: oneAtATime && policy === 2 && control.turnMs > 0 && !control.paused
    /** Now, ticking while a turn's clock runs: what is left counts down from it. */
    property real nowMs: Date.now()
    readonly property real leftMs: !control.has || control.turnMs <= 0 ? 0
                                   : control.paused ? control.leftMs
                                   : Math.max(0, control.leftMs - (nowMs - control.at))

    visible: hosting ? mode !== 2 : (oneAtATime && policy !== 0) || !!control.noSystemButtons
    spacing: 8

    Timer {
        interval: 250
        repeat: true
        running: who.clockRuns && who.visible
        onTriggered: who.nowMs = Date.now()
    }
    onControlChanged: nowMs = Date.now()

    function nameOf(slot) {
        if (slot === you)
            return qsTr("You");
        const p = players.find((q) => q.slot === slot);
        return p ? (p.name || qsTr("Player %1").arg(slot + 1)) : qsTr("Player %1").arg(slot + 1);
    }

    function possessive(slot) {
        return slot === you ? qsTr("Your turn") : qsTr("%1's turn").arg(nameOf(slot));
    }

    function clock(ms) {
        const total = Math.ceil(ms / 1000);
        const h = Math.floor(total / 3600);
        const m = Math.floor((total % 3600) / 60);
        const s = total % 60;
        const ss = (s < 10 ? "0" : "") + s;
        return h > 0 ? h + ":" + (m < 10 ? "0" : "") + m + ":" + ss : m + ":" + ss;
    }

    /** The host's choice, for this session and the next ones. */
    function choose(key, value) {
        let saved = Object.assign({}, Chiaki.settings.coplayControl || {});
        saved[key] = value;
        Chiaki.settings.coplayControl = saved;
        let one = {};
        one[key] = value;
        session.coplaySetControl(one);
    }

    readonly property var lengths: [5, 10, 15, 30, 0]
    readonly property int lengthIndex: lengths.indexOf(Math.round((control.turnMs || 0) / 60000))
    /** Who may get control: the host, and every guest who may play. */
    readonly property var playable: players.filter((p) => !!p.host || !!p.canControl)

    component Label: C.SectionLabel {
        font.pixelSize: 11
        font.letterSpacing: 1.3
    }

    component Hint: Text {
        textFormat: Text.PlainText
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        font.pixelSize: 12
        color: C.Theme.textDim
    }

    /** A player to pick: purple while they play. */
    component PlayerChip: AbstractButton {
        id: chip
        required property var modelData
        readonly property bool plays: who.control.holder === modelData.slot
        hoverEnabled: true
        focusPolicy: Qt.StrongFocus
        implicitHeight: 36
        implicitWidth: chipRow.implicitWidth + 22
        Accessible.role: Accessible.RadioButton
        Accessible.checked: plays
        Accessible.name: modelData.name || ""

        background: Rectangle {
            radius: 18
            color: chip.plays ? Qt.rgba(140 / 255, 82 / 255, 1, chip.hovered ? 0.3 : 0.22) : Qt.rgba(1, 1, 1, chip.hovered ? 0.08 : 0.04)
            border.width: chip.visualFocus ? 2 : 1
            border.color: chip.visualFocus ? C.Theme.focus : chip.plays ? C.Theme.brandFrom : C.Theme.lineStrong
        }

        contentItem: Item {
            implicitWidth: chipRow.implicitWidth
            implicitHeight: chipRow.implicitHeight

            Row {
                id: chipRow
                anchors.centerIn: parent
                spacing: 7

                C.Avatar {
                    anchors.verticalCenter: parent.verticalCenter
                    width: 22
                    height: 22
                    source: chip.modelData.avatarUrl || ""
                    name: chip.modelData.name || ""
                }

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    textFormat: Text.PlainText
                    text: chip.modelData.you ? qsTr("You") : (chip.modelData.name || "")
                    font.pixelSize: 13
                    font.weight: chip.plays ? Font.ExtraBold : Font.Bold
                    color: chip.plays ? "#ffffff" : C.Theme.textSoft
                }

                C.Icon {
                    visible: chip.plays
                    anchors.verticalCenter: parent.verticalCenter
                    iconName: "gamepad"
                    size: 14
                    color: C.Theme.focus
                }
            }
        }
    }

    // ---------------------------------------------------------------- the host: how one plays at a time
    ColumnLayout {
        Layout.fillWidth: true
        visible: who.hosting && who.oneAtATime
        spacing: 8

        Label {
            text: qsTr("Who plays")
        }

        C.Segmented {
            Layout.fillWidth: true
            implicitHeight: 38
            model: [qsTr("Whoever picks up"), qsTr("You decide"), qsTr("Taking turns")]
            Accessible.name: qsTr("Who plays")
            currentIndex: who.policy
            onActivated: (index) => who.choose("policy", index)
        }

        Hint {
            text: [qsTr("Whoever moves takes over; the others rest."),
                   qsTr("Only the player you pick plays. Pick somebody below, yourself too."),
                   qsTr("Everybody plays in turn, on a clock or until they pass it on.")][who.policy] || ""
        }

        // You decide: everybody who may play, the one who plays lit
        Flow {
            Layout.fillWidth: true
            visible: who.policy === 1
            spacing: 6

            Repeater {
                model: who.playable

                PlayerChip {
                    onClicked: who.session.coplayGiveControl(modelData.slot)
                }
            }
        }

        C.ToggleRow {
            visible: who.policy === 1
            iconName: "hand-on"
            title: qsTr("They may pass it on")
            subtitle: qsTr("The player can hand the controller to somebody else, or back to you")
            checked: !!who.control.mayPass
            onToggled: who.choose("mayPass", checked)
        }

        // Taking turns: whose turn it is, the clock, and what the host can do about it
        Rectangle {
            Layout.fillWidth: true
            visible: who.policy === 2
            implicitHeight: turnColumn.implicitHeight + 24
            radius: 14
            color: Qt.rgba(140 / 255, 82 / 255, 1, 0.10)
            border.width: 1
            border.color: Qt.rgba(140 / 255, 82 / 255, 1, 0.45)

            ColumnLayout {
                id: turnColumn
                anchors.fill: parent
                anchors.margins: 12
                spacing: 8

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    Text {
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        font.pixelSize: 16
                        font.weight: Font.ExtraBold
                        color: C.Theme.text
                        textFormat: Text.PlainText
                        text: who.control.holder >= 0 ? who.possessive(who.control.holder) : ""
                    }

                    Text {
                        font.pixelSize: 20
                        font.weight: Font.ExtraBold
                        font.family: "Menlo"
                        color: who.control.paused ? C.Theme.wait : (who.leftMs <= 30000 && who.control.turnMs > 0 ? C.Theme.bad : C.Theme.focus)
                        textFormat: Text.PlainText
                        text: who.control.turnMs > 0 ? who.clock(who.leftMs) : qsTr("No clock")
                    }
                }

                Text {
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    font.pixelSize: 12
                    color: C.Theme.textSoft
                    textFormat: Text.PlainText
                    text: who.control.paused ? qsTr("Paused: the clock stands still.")
                          : who.control.next >= 0 ? qsTr("Next: %1").arg(who.nameOf(who.control.next))
                          : qsTr("Nobody else can play right now.")
                }

                Flow {
                    Layout.fillWidth: true
                    spacing: 6

                    C.PillButton {
                        small: true
                        visible: who.control.turnMs > 0
                        iconName: who.control.paused ? "play" : "pause"
                        text: who.control.paused ? qsTr("Go on") : qsTr("Pause")
                        onClicked: who.session.coplayPauseTurns(!who.control.paused)
                    }

                    C.PillButton {
                        small: true
                        iconName: "skip"
                        enabled: who.control.next >= 0
                        text: qsTr("Next player")
                        onClicked: who.session.coplayEndTurn()
                    }

                    C.PillButton {
                        small: true
                        visible: who.control.turnMs > 0
                        iconName: "plus"
                        text: qsTr("5 minutes")
                        onClicked: who.session.coplayExtendTurn(5)
                    }
                }
            }
        }

        Label {
            visible: who.policy === 2
            text: qsTr("Turn length")
        }

        C.Segmented {
            Layout.fillWidth: true
            visible: who.policy === 2
            implicitHeight: 36
            model: [qsTr("5 min"), qsTr("10 min"), qsTr("15 min"), qsTr("30 min"), qsTr("No clock")]
            Accessible.name: qsTr("Turn length")
            currentIndex: who.lengthIndex
            onActivated: (index) => who.choose("turnMinutes", who.lengths[index])
        }

        Hint {
            visible: who.policy === 2
            text: who.control.turnMs > 0 ? qsTr("Everybody sees the clock. The next player hears 30 seconds before.")
                                         : qsTr("A turn lasts until the player passes it on, or you go to the next one.")
        }

        Label {
            visible: who.policy === 2
            text: qsTr("Order")
        }

        // The order: earlier or later, or their turn now
        Repeater {
            model: who.policy === 2 ? (who.control.order || []) : []

            RowLayout {
                id: orderRow
                required property var modelData
                required property int index
                Layout.fillWidth: true
                spacing: 6

                Text {
                    Layout.preferredWidth: 18
                    horizontalAlignment: Text.AlignRight
                    font.pixelSize: 13
                    font.weight: Font.ExtraBold
                    color: C.Theme.textDim
                    textFormat: Text.PlainText
                    text: (orderRow.index + 1) + "."
                }

                Text {
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                    font.pixelSize: 13
                    font.weight: who.control.holder === orderRow.modelData ? Font.ExtraBold : Font.Bold
                    color: who.control.holder === orderRow.modelData ? C.Theme.focus : C.Theme.text
                    textFormat: Text.PlainText
                    text: who.nameOf(orderRow.modelData)
                }

                C.IconButton {
                    small: true
                    iconName: "chevron-down"
                    rotation: 180
                    enabled: orderRow.index > 0
                    tip: qsTr("Earlier")
                    onClicked: who.session.coplayMoveInTurns(orderRow.modelData, -1)
                }

                C.IconButton {
                    small: true
                    iconName: "chevron-down"
                    enabled: orderRow.index < (who.control.order || []).length - 1
                    tip: qsTr("Later")
                    onClicked: who.session.coplayMoveInTurns(orderRow.modelData, 1)
                }

                C.PillButton {
                    small: true
                    enabled: who.control.holder !== orderRow.modelData
                    text: qsTr("Now")
                    Accessible.name: qsTr("%1 now").arg(who.possessive(orderRow.modelData))
                    onClicked: who.session.coplayGiveControl(orderRow.modelData)
                }
            }
        }

        C.ToggleRow {
            visible: who.policy === 2
            iconName: "gamepad"
            title: qsTr("You take turns too")
            subtitle: qsTr("Off: only your friends take turns, you watch")
            checked: who.control.hostTakesTurns !== false
            onToggled: who.choose("hostTakesTurns", checked)
        }

        C.ToggleRow {
            visible: who.policy === 2
            iconName: "clock"
            title: qsTr("Skip who is away")
            subtitle: qsTr("A turn passes on if its player presses nothing for a minute")
            checked: !!who.control.skipAbsent
            onToggled: who.choose("skipAbsent", checked)
        }
    }

    // The host: PS and Share, in every way of playing in which guests press buttons at all
    C.ToggleRow {
        visible: who.hosting && who.mode !== 2
        iconName: "lock"
        title: qsTr("PS and Share for guests")
        subtitle: qsTr("Off: only you open the console's menu or capture")
        checked: !who.control.noSystemButtons
        onToggled: who.choose("guestSystemButtons", checked)
    }

    // The host of a SteamOS game computer: friends switch it between Game Mode and Desktop Mode too
    // (the stream menu's Desktop Mode / Game Mode); the host always may
    C.ToggleRow {
        visible: who.hosting && !!who.session && who.session.gameComputer && who.session.gameComputerMode > 0
        iconName: "monitor"
        title: qsTr("Mode switch for guests")
        subtitle: qsTr("Off: only you switch %1 between Game Mode and Desktop Mode, and only you use Steam's own menus there").arg(
                      !!who.session && who.session.gameComputerName ? who.session.gameComputerName : qsTr("the game computer"))
        checked: !!who.session && who.session.coplayGuestsSwitchModes
        onToggled: {
            Chiaki.settings.coplayGuestsSwitchModes = checked;
            if (who.session)
                who.session.coplayGuestsSwitchModes = checked;
        }
    }

    // ---------------------------------------------------------------- a guest: whose turn, and handing on
    ColumnLayout {
        Layout.fillWidth: true
        visible: !who.hosting && who.oneAtATime && who.policy !== 0
        spacing: 8

        Label {
            text: qsTr("Who plays")
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            Text {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                font.pixelSize: 15
                font.weight: Font.ExtraBold
                color: who.youHold ? C.Theme.focus : C.Theme.text
                textFormat: Text.PlainText
                text: who.control.holder < 0 ? ""
                      : who.policy === 2 ? who.possessive(who.control.holder)
                      : who.youHold ? qsTr("You play") : qsTr("%1 plays").arg(who.nameOf(who.control.holder))
            }

            Text {
                visible: who.policy === 2 && who.control.turnMs > 0
                font.pixelSize: 18
                font.weight: Font.ExtraBold
                font.family: "Menlo"
                color: who.control.paused ? C.Theme.wait : (who.leftMs <= 30000 ? C.Theme.bad : C.Theme.focus)
                textFormat: Text.PlainText
                text: who.clock(who.leftMs)
            }
        }

        Hint {
            text: who.policy === 2
                  ? (who.control.paused ? qsTr("Paused: the clock stands still.")
                     : who.control.next === who.you && who.control.turnMs > 0 && who.leftMs <= 30000 ? qsTr("You are next: get ready!")
                     : who.control.next === who.you ? qsTr("You are next.")
                     : who.control.next >= 0 ? qsTr("Next: %1").arg(who.nameOf(who.control.next)) : "")
                  : who.youHold ? (who.control.mayPass ? qsTr("Hand the controller to:") : qsTr("The host decides who plays."))
                  : qsTr("The host decides who plays.")
        }

        // Your turn: end it early
        C.PillButton {
            visible: who.youHold && who.policy === 2 && who.control.next >= 0
            small: true
            iconName: "skip"
            text: qsTr("End my turn")
            onClicked: who.session.coplayEndTurn()
        }

        // You play, and may hand it on: to whom, or back to the host
        Flow {
            Layout.fillWidth: true
            visible: who.youHold && who.policy === 1 && !!who.control.mayPass
            spacing: 6

            Repeater {
                model: who.playable.filter((p) => !p.you)

                PlayerChip {
                    onClicked: who.session.coplayGiveControl(modelData.slot)
                }
            }
        }
    }

    Hint {
        visible: !who.hosting && !!who.control.noSystemButtons
        text: qsTr("The host keeps PS and Share to themselves.")
    }
}
