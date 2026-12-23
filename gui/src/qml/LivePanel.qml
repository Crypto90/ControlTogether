import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as QQC

import org.streetpea.chiaking

import "controls" as C
import "settings" as S

// Going live from the stream menu, under its button: every place of Settings → Live streaming with what it does right
// now, on and off one by one (also while live: the others go on), a new key pasted where one stopped working, and the
// preview windows (LivePreviewWindow.qml). Everything lives in Chiaki.live (livecontroller.h).
Rectangle {
    id: panel

    signal settingsRequested()
    /** Escape, or what it was opened for is done. */
    signal closeRequested()
    /** Where the keys and the controller start. */
    readonly property Item firstItem: goButton

    readonly property var live: Chiaki.live
    readonly property var places: live.places
    readonly property var on: places.filter((p) => p.on)
    readonly property int onAir: on.filter((p) => (live.placeStates[p.id] || {}).state === "live").length

    function time(seconds) {
        const h = Math.floor(seconds / 3600), m = Math.floor(seconds / 60) % 60;
        return h > 0 ? qsTr("%1 h %2 min").arg(h).arg(m) : m + ":" + String(Math.floor(seconds) % 60).padStart(2, "0");
    }

    implicitWidth: 440
    implicitHeight: Math.min(column.implicitHeight + 36, maximumHeight)
    property real maximumHeight: 600
    radius: 22
    color: Qt.rgba(14 / 255, 11 / 255, 30 / 255, 0.97)
    border.width: 1
    border.color: C.Theme.lineStrong

    // Nothing behind it is clicked through it
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        hoverEnabled: true
        onWheel: (wheel) => wheel.accepted = true
    }

    Keys.onPressed: (event) => {
        if (event.key === Qt.Key_Escape) {
            event.accepted = true;
            panel.closeRequested();
        }
    }

    S.LiveKeyPaste {
        id: pasted
    }

    Flickable {
        id: flick
        x: 18
        y: 18
        width: parent.width - 36
        height: parent.height - 36
        contentWidth: width
        contentHeight: column.implicitHeight
        clip: contentHeight > height
        boundsBehavior: Flickable.StopAtBounds

        ColumnLayout {
            id: column
            width: flick.width
            spacing: 10

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Text {
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                    textFormat: Text.PlainText
                    color: C.Theme.text
                    font.pixelSize: 18
                    font.weight: Font.ExtraBold
                    text: !panel.live.live ? qsTr("Go live")
                        : panel.onAir === 0 ? (panel.live.state === "reconnecting" ? qsTr("Connecting again…") : qsTr("Going live…"))
                        : panel.on.length > 1 ? (panel.onAir === panel.on.length ? qsTr("Live in %1 places").arg(panel.onAir)
                                                                                : qsTr("Live in %1 of %2 places").arg(panel.onAir).arg(panel.on.length))
                        : qsTr("Live on %1").arg(panel.live.where)
                }

                Text {
                    visible: panel.live.live && panel.onAir > 0
                    color: C.Theme.textDim
                    font.pixelSize: 13
                    textFormat: Text.PlainText
                    text: panel.time(panel.live.stats.seconds || 0)
                }
            }

            Text {
                visible: panel.places.length === 0
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: C.Theme.textSoft
                font.pixelSize: 14
                text: qsTr("Say once where your stream goes: Twitch, YouTube, TikTok or another service, one or several at the same time.")
            }

            Repeater {
                model: panel.places.length

                Rectangle {
                    id: row
                    required property int index
                    readonly property var place: panel.places[index] || ({ id: "", name: "", shape: "wide", service: "other", on: false, keySaved: false, missing: "" })
                    readonly property var now: panel.live.live && place.on ? panel.live.placeStates[place.id] || null : null
                    readonly property string state: now ? now.state : ""
                    readonly property bool dead: state === "failed" || state === "missing"
                    /** A key is what it needs: it can be pasted right here. */
                    readonly property bool needsKey: (dead && place.service !== "other") || (!panel.live.live && place.on && place.service !== "other" && (!place.keySaved || (tiktok && place.missing.length > 0)))
                    property string note: ""
                    readonly property bool tiktok: place.service === "tiktok"
                    /** TikTok may want a new key for every stream: one from another day is said, and its page is a click away. */
                    readonly property bool oldKey: tiktok && !panel.live.live && place.on && place.keySaved && place.keyAt > 0 && Date.now() - place.keyAt > 12 * 3600 * 1000
                    readonly property bool amber: dead || (place.on && place.missing.length > 0)

                    Layout.fillWidth: true
                    implicitHeight: Math.max(60, words.implicitHeight + 22)
                    radius: 16
                    color: amber ? Qt.rgba(245 / 255, 185 / 255, 66 / 255, 0.08) : Qt.rgba(1, 1, 1, 0.04)
                    border.width: 1
                    border.color: amber ? Qt.rgba(245 / 255, 185 / 255, 66 / 255, 0.6) : C.Theme.line

                    // The picture's shape
                    Rectangle {
                        x: 14 + (28 - width) / 2
                        anchors.verticalCenter: parent.verticalCenter
                        width: row.place.shape === "upright" ? 16 : 28
                        height: row.place.shape === "upright" ? 28 : 16
                        radius: 4
                        color: row.place.on ? Qt.rgba(140 / 255, 82 / 255, 1, 0.35) : "transparent"
                        border.width: 2
                        border.color: row.place.on ? C.Theme.nameFrom : C.Theme.textDim
                    }

                    Column {
                        id: words
                        x: 56
                        anchors.verticalCenter: parent.verticalCenter
                        width: actions.x - x - 10
                        spacing: 2

                        Text {
                            width: parent.width
                            elide: Text.ElideRight
                            textFormat: Text.PlainText
                            text: row.place.name
                            color: C.Theme.text
                            font.pixelSize: 15
                            font.weight: Font.ExtraBold
                        }

                        Text {
                            width: parent.width
                            wrapMode: Text.WordWrap
                            maximumLineCount: 4
                            elide: Text.ElideRight
                            textFormat: Text.PlainText
                            font.pixelSize: 13
                            color: row.state === "live" ? C.Theme.good : row.amber || row.note.length > 0 ? C.Theme.wait : C.Theme.textDim
                            text: row.note.length > 0 ? row.note
                                : row.state === "live" ? qsTr("Live · %1 kbit/s").arg(row.now.kbps || 0) + (row.now.dropped > 0 ? " · " + qsTr("%1 left out").arg(row.now.dropped) : "")
                                : row.state === "connecting" ? qsTr("Connecting…")
                                : row.state === "reconnecting" ? qsTr("Connecting again…")
                                : row.dead ? (panel.onAir > 0 ? (row.now.error || qsTr("Did not work")).replace(/\.$/, "") + ". " + qsTr("The others stay live.") : row.now.error || qsTr("Did not work"))
                                : row.place.on && row.place.missing.length > 0 ? row.place.missing
                                : row.oldKey ? qsTr("Its key is from another day. TikTok may want a new one for every stream.")
                                : row.place.on ? (row.place.shape === "upright" ? qsTr("Upright · ready") : qsTr("Wide · ready"))
                                : qsTr("Off")
                        }

                        C.TextLink {
                            visible: row.tiktok && (row.needsKey || row.oldKey)
                            text: qsTr("Get it on TikTok")
                            iconName: "external"
                            onClicked: Qt.openUrlExternally("https://livecenter.tiktok.com/producer")
                        }
                    }

                    Row {
                        id: actions
                        x: parent.width - width - 12
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 8

                        C.PillButton {
                            visible: row.needsKey || row.oldKey
                            small: true
                            kind: row.needsKey ? "primary" : "ghost"
                            // TikTok gives a URL and a key: whichever was copied
                            text: row.tiktok ? qsTr("Paste") : row.place.keySaved ? qsTr("Paste new key") : qsTr("Paste key")
                            Accessible.description: qsTr("The stream key you copied, for %1").arg(row.place.name)
                            onClicked: {
                                row.note = row.tiktok ? pasted.either(row.place.id) : pasted.key(row.place.id);
                                noteTimer.restart();
                            }
                        }

                        C.PillButton {
                            visible: panel.live.live && !row.needsKey
                            small: true
                            text: row.dead ? qsTr("Try again") : row.place.on ? qsTr("Stop") : qsTr("Start")
                            Accessible.name: text + " " + row.place.name
                            onClicked: {
                                if (row.dead)
                                    panel.live.retry(row.place.id);
                                else
                                    panel.live.setPlace(row.place.id, "on", !row.place.on);
                            }
                        }

                        C.Toggle {
                            visible: !panel.live.live
                            anchors.verticalCenter: parent.verticalCenter
                            Accessible.name: qsTr("Stream to %1").arg(row.place.name)
                            checked: !!row.place.on
                            onToggled: panel.live.setPlace(row.place.id, "on", checked)
                        }
                    }

                    Timer {
                        id: noteTimer
                        interval: 8000
                        onTriggered: row.note = ""
                    }
                }
            }

            // What goes out, in windows of their own
            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 2
                visible: panel.places.length > 0
                spacing: 8

                Column {
                    Layout.fillWidth: true
                    spacing: 1

                    Text {
                        width: parent.width
                        elide: Text.ElideRight
                        text: qsTr("Preview")
                        color: C.Theme.text
                        font.pixelSize: 14
                        font.weight: Font.ExtraBold
                    }

                    Text {
                        width: parent.width
                        wrapMode: Text.WordWrap
                        text: qsTr("What viewers get, in a window for your other monitor")
                        color: C.Theme.textDim
                        font.pixelSize: 12
                    }
                }

                C.PillButton {
                    small: true
                    visible: panel.places.some((p) => p.shape !== "upright")
                    kind: panel.live.previewWide ? "light" : "ghost"
                    text: qsTr("Wide")
                    Accessible.name: qsTr("Preview of the wide stream")
                    onClicked: panel.live.previewWide = !panel.live.previewWide
                }

                C.PillButton {
                    small: true
                    visible: panel.places.some((p) => p.shape === "upright")
                    kind: panel.live.previewUpright ? "light" : "ghost"
                    text: qsTr("Upright")
                    Accessible.name: qsTr("Preview of the upright stream")
                    onClicked: panel.live.previewUpright = !panel.live.previewUpright
                }
            }

            // The viewers' chat, in a window as well
            RowLayout {
                Layout.fillWidth: true
                visible: panel.places.length > 0
                spacing: 8

                Column {
                    Layout.fillWidth: true
                    spacing: 1

                    Text {
                        width: parent.width
                        elide: Text.ElideRight
                        text: qsTr("Chat")
                        color: C.Theme.text
                        font.pixelSize: 14
                        font.weight: Font.ExtraBold
                    }

                    Text {
                        width: parent.width
                        wrapMode: Text.WordWrap
                        text: qsTr("What your viewers write, in one chat")
                        color: C.Theme.textDim
                        font.pixelSize: 12
                    }
                }

                C.PillButton {
                    small: true
                    iconName: "chat"
                    kind: Chiaki.streamChat.window ? "light" : "ghost"
                    text: Chiaki.streamChat.window ? qsTr("Close") : qsTr("Open")
                    Accessible.name: Chiaki.streamChat.window ? qsTr("Close the chat's window") : qsTr("Open the chat's window")
                    onClicked: Chiaki.streamChat.window = !Chiaki.streamChat.window
                }
            }

            Text {
                id: problem
                textFormat: Text.PlainText
                visible: text.length > 0
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                font.pixelSize: 13
                font.weight: Font.Bold
                color: "#ffc2d1"

                Timer {
                    running: problem.text.length > 0
                    interval: 8000
                    onTriggered: problem.text = ""
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 2
                spacing: 8

                C.PillButton {
                    text: qsTr("Settings")
                    kind: panel.places.length === 0 ? "primary" : "ghost"
                    onClicked: panel.settingsRequested()
                }

                Item {
                    Layout.fillWidth: true
                }

                C.PillButton {
                    id: goButton
                    visible: panel.places.length > 0
                    iconName: "broadcast"
                    kind: panel.live.live ? "danger" : "primary"
                    enabled: panel.live.live || panel.on.length > 0
                    text: panel.live.live ? (panel.on.length > 1 ? qsTr("Stop all") : qsTr("Stop live")) : qsTr("Go live")
                    Accessible.description: panel.live.live ? "" : qsTr("Streams what you see and hear to %1").arg(panel.live.where)
                    onClicked: {
                        if (panel.live.live)
                            panel.live.stop();
                        else
                            problem.text = panel.live.start();
                    }
                }
            }
        }
    }
}
