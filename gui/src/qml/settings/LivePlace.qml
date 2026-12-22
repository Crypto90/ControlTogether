import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as QQC

import org.streetpea.chiaking

import "../controls" as C

// One place the live stream goes to (StreamingPage.qml): its name, wide or upright, whether it is on, and, opened,
// its address and key. The key is pasted in and never shown again; it goes to the system's password store.
Rectangle {
    id: card

    /** One of Chiaki.live.places. */
    required property var place
    /** Its state while live (Chiaki.live.placeStates), or null. */
    readonly property var now: Chiaki.live.live ? Chiaki.live.placeStates[place.id] || null : null
    property bool open: false
    signal openRequested(bool open)

    // For the settings' search: found by its name, and opened
    readonly property bool isSettingRow: true
    readonly property string title: place.name
    readonly property string subtitle: ""
    readonly property string keywords: qsTr("live stream url key rtmp rtmps server ingest wide upright vertical twitch youtube tiktok kick")

    readonly property bool twitch: place.service === "twitch"
    readonly property bool upright: place.shape === "upright"
    readonly property string problem: now && now.state === "failed" ? (now.error || qsTr("Did not work")) : place.missing
    readonly property string appName: twitch ? "Twitch" : place.service === "youtube" ? "YouTube" : place.service === "tiktok" ? "TikTok" : qsTr("your service")

    Layout.fillWidth: true
    implicitHeight: column.implicitHeight
    radius: 18
    color: C.Theme.card
    border.width: 1
    border.color: open ? Qt.rgba(167 / 255, 123 / 255, 1, 0.55) : C.Theme.line

    function ago(ms) {
        const minutes = Math.floor((Date.now() - ms) / 60000);
        if (!ms || minutes < 1)
            return ms ? qsTr("Pasted just now.") : "";
        if (minutes < 60)
            return minutes === 1 ? qsTr("Pasted a minute ago.") : qsTr("Pasted %1 minutes ago.").arg(minutes);
        const hours = Math.floor(minutes / 60);
        if (hours < 48)
            return hours === 1 ? qsTr("Pasted an hour ago.") : qsTr("Pasted %1 hours ago.").arg(hours);
        return qsTr("Pasted %1 days ago.").arg(Math.floor(hours / 24));
    }

    LiveKeyPaste {
        id: pasted
    }

    ColumnLayout {
        id: column
        width: parent.width
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            Layout.rightMargin: 18
            spacing: 14

            QQC.AbstractButton {
                id: head
                Layout.fillWidth: true
                implicitHeight: 68
                hoverEnabled: true
                focusPolicy: Qt.StrongFocus
                Accessible.name: card.place.name
                Accessible.description: line.text
                onClicked: card.openRequested(!card.open)
                Keys.onPressed: (event) => C.FocusChain.handle(head, event)

                background: Rectangle {
                    radius: card.radius
                    color: head.hovered ? Qt.rgba(1, 1, 1, 0.03) : "transparent"
                    border.width: head.visualFocus ? 2 : 0
                    border.color: C.Theme.focus
                }

                contentItem: Item {
                    // The picture's shape
                    Rectangle {
                        id: shape
                        x: 18 + (32 - width) / 2
                        anchors.verticalCenter: parent.verticalCenter
                        width: card.upright ? 18 : 32
                        height: card.upright ? 32 : 18
                        radius: 4
                        color: card.place.on ? Qt.rgba(140 / 255, 82 / 255, 1, 0.35) : "transparent"
                        border.width: 2
                        border.color: card.place.on ? C.Theme.nameFrom : C.Theme.textDim
                    }

                    Column {
                        x: 66
                        anchors.verticalCenter: parent.verticalCenter
                        width: parent.width - x - 30
                        spacing: 2

                        Text {
                            width: parent.width
                            elide: Text.ElideRight
                            textFormat: Text.PlainText
                            text: card.place.name
                            color: C.Theme.text
                            font.pixelSize: 15
                            font.weight: Font.ExtraBold
                        }

                        Text {
                            id: line
                            width: parent.width
                            elide: Text.ElideRight
                            textFormat: Text.PlainText
                            readonly property bool bad: card.problem.length > 0 && (card.place.on || !!card.now)
                            text: (card.upright ? qsTr("Upright") : qsTr("Wide")) + " · "
                                + (card.now && card.now.state === "live" ? qsTr("live, %1 kbit/s").arg(card.now.kbps || 0)
                                 : card.now && card.now.state === "connecting" ? qsTr("connecting…")
                                 : card.now && card.now.state === "reconnecting" ? qsTr("connecting again…")
                                 : card.problem.length > 0 ? card.problem
                                 : card.place.keySaved ? qsTr("key saved") : qsTr("ready"))
                            color: card.now && card.now.state === "live" ? C.Theme.good : bad ? C.Theme.wait : C.Theme.textDim
                            font.pixelSize: 13
                        }
                    }

                    C.Icon {
                        anchors.verticalCenter: parent.verticalCenter
                        x: parent.width - 24
                        iconName: "chevron-down"
                        size: 16
                        color: C.Theme.textDim
                        rotation: card.open ? 180 : 0
                    }
                }
            }

            C.Toggle {
                Accessible.name: qsTr("Stream to %1").arg(card.place.name)
                checked: !!card.place.on
                onToggled: Chiaki.live.setPlace(card.place.id, "on", checked)
            }
        }

        // ------------------------------------------------ opened

        ColumnLayout {
            Layout.fillWidth: true
            visible: card.open
            spacing: 0

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 1
                color: Qt.rgba(1, 1, 1, 0.06)
            }

            // How to get there; the two fields below stay for whoever has them already
            Loader {
                active: card.open && card.place.service === "tiktok"
                visible: active
                Layout.fillWidth: true
                Layout.margins: 14
                Layout.preferredHeight: item ? item.implicitHeight : 0
                sourceComponent: TikTokSetup {
                    place: card.place
                }
            }

            C.SettingsRow {
                title: qsTr("Name")
                subtitle: qsTr("Only for you.")
                textMinimum: 120

                C.Field {
                    Layout.preferredWidth: 220
                    Accessible.name: qsTr("Name")
                    text: card.place.name
                    onEditingFinished: Chiaki.live.setPlace(card.place.id, "name", text)
                }
            }

            C.SettingsRow {
                title: qsTr("Picture")
                subtitle: card.upright ? qsTr("A layout of its own, for phones. Set it below.") : qsTr("As you see it, for computers and TVs.")
                textMinimum: 180

                C.Segmented {
                    model: [qsTr("Wide"), qsTr("Upright")]
                    currentIndex: card.upright ? 1 : 0
                    onActivated: (index) => Chiaki.live.setPlace(card.place.id, "shape", index === 1 ? "upright" : "wide")
                }
            }

            C.SettingsRow {
                visible: !card.twitch
                title: qsTr("Stream URL")
                subtitle: card.place.service === "youtube" ? qsTr("YouTube's own is filled in. Change it only if YouTube shows you another.")
                                                           : qsTr("As %1 shows it, starting with rtmp:// or rtmps://.").arg(card.appName)
                textMinimum: 180

                C.Field {
                    id: urlField
                    Layout.preferredWidth: 260
                    Layout.fillWidth: true
                    Accessible.name: qsTr("Stream URL")
                    // Streamer mode: hidden unless it is being typed (some services put the key in it)
                    echoMode: Chiaki.settings.streamerMode && !activeFocus ? TextInput.Password : TextInput.Normal
                    hint: "rtmps://"
                    text: card.place.server || ""
                    onEditingFinished: Chiaki.live.setPlace(card.place.id, "server", text.trim())
                }

                C.PillButton {
                    // TikTok's steps above have one Paste for both
                    visible: card.place.service !== "tiktok"
                    small: true
                    iconName: "copy"
                    text: qsTr("Paste")
                    onClicked: urlNote.text = pasted.url(card.place.id)
                }
            }

            Text {
                id: urlNote
                textFormat: Text.PlainText
                visible: text.length > 0 && !card.twitch
                Layout.fillWidth: true
                Layout.leftMargin: 18
                Layout.rightMargin: 18
                Layout.bottomMargin: 10
                wrapMode: Text.WordWrap
                font.pixelSize: 12
                color: C.Theme.wait
                Timer {
                    running: urlNote.text.length > 0
                    interval: 8000
                    onTriggered: urlNote.text = ""
                }
            }

            C.SettingsRow {
                id: keyRow
                property string note: ""
                title: qsTr("Stream key")
                subtitle: {
                    const kept = Chiaki.live.keyStore ? qsTr("Kept in %1, never in the settings file.").arg(Chiaki.live.keyStore)
                                                      : qsTr("This computer has no password store the app can use: the key is kept until the app quits.");
                    const find = card.twitch ? qsTr("On Twitch: Creator Dashboard → Settings → Stream.")
                               : card.place.service === "youtube" ? qsTr("In YouTube Studio: Create → Go live → Stream.")
                               : card.place.service === "tiktok" ? "" : qsTr("If your service gives you one; else leave it empty.");
                    return [find, kept, card.place.keySaved ? card.ago(card.place.keyAt) : ""].filter((x) => x).join(" ");
                }
                textMinimum: 180

                ColumnLayout {
                    spacing: 6

                    RowLayout {
                        spacing: 8

                        C.Field {
                            id: keyField
                            Layout.preferredWidth: 200
                            Accessible.name: qsTr("Stream key")
                            // Never shown, not even while typing
                            echoMode: TextInput.Password
                            hint: card.place.keySaved ? "••••••••••••" : qsTr("Paste your stream key")
                            onAccepted: card.keep(text)
                            onEditingFinished: if (text.trim().length > 0) card.keep(text)
                        }

                        C.PillButton {
                            visible: card.place.service !== "tiktok"
                            small: true
                            kind: card.place.keySaved ? "ghost" : "primary"
                            iconName: "copy"
                            text: qsTr("Paste")
                            onClicked: keyRow.note = pasted.key(card.place.id)
                        }
                    }

                    RowLayout {
                        spacing: 12
                        visible: card.place.keySaved || card.twitch || card.place.service === "youtube"

                        C.TextLink {
                            visible: card.place.keySaved
                            text: qsTr("Remove key")
                            onClicked: {
                                Chiaki.live.clearKey(card.place.id);
                                keyRow.note = "";
                            }
                        }

                        C.TextLink {
                            visible: card.twitch || card.place.service === "youtube"
                            text: card.twitch ? qsTr("Open Twitch") : qsTr("Open YouTube Studio")
                            onClicked: Qt.openUrlExternally(card.twitch ? "https://dashboard.twitch.tv/settings/stream" : "https://studio.youtube.com/")
                        }
                    }

                    Text {
                        visible: text.length > 0
                        Layout.maximumWidth: 300
                        wrapMode: Text.WordWrap
                        font.pixelSize: 12
                        color: C.Theme.wait
                        textFormat: Text.PlainText
                        text: keyRow.note
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 18
                Layout.rightMargin: 18
                Layout.topMargin: 6
                Layout.bottomMargin: 16
                spacing: 16

                Text {
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    color: C.Theme.textDim
                    font.pixelSize: 12
                    text: card.place.service === "youtube" ? qsTr("For a wide and an upright stream on YouTube at once, add YouTube twice, each with a key of its own.") : ""
                }

                C.PillButton {
                    small: true
                    kind: "danger"
                    text: qsTr("Remove place")
                    onClicked: Chiaki.live.removePlace(card.place.id)
                }
            }
        }
    }

    function keep(key) {
        if (key.trim().length === 0)
            return;
        // While live this place connects with it; the others stay
        keyRow.note = Chiaki.live.saveKey(place.id, key);
        keyField.text = "";
    }
}
