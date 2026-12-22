import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as QQC

import org.streetpea.chiaking

import "../controls" as C

// The viewers' chat of every platform in one (Chiaki.streamChat, docs/live-streaming.md, "One chat for every
// platform"): how each one comes in, what the stream shows of it, and the chat's window (StreamChatWindow.qml).
C.SettingsPage {
    id: page
    title: qsTr("Chat")
    description: qsTr("Everything your viewers write, from all places you stream to, in one chat. Each message carries the sign of its platform.")

    readonly property var chat: Chiaki.streamChat
    readonly property var values: chat.values
    readonly property var twitch: Chiaki.twitch
    readonly property var elements: Chiaki.twitchElements

    function platform(id) {
        return chat.platforms.find((p) => p.id === id) || ({ state: "off", line: "", writes: false });
    }

    /** For a link to another page: the settings window does it (SettingsView.openPage). */
    function openPage(key, rowTitle, byKeys) {
        for (let p = page.parent; p; p = p.parent) {
            if (typeof p.openPage === "function") {
                p.openPage(key, rowTitle, byKeys);
                return;
            }
        }
    }

    component Lamp: RowLayout {
        property string name
        property bool on: false
        spacing: 7
        Rectangle {
            Layout.preferredWidth: 9
            Layout.preferredHeight: 9
            radius: 4.5
            color: parent.on ? C.Theme.good : C.Theme.wait
        }
        Text {
            text: parent.name
            font.pixelSize: 13
            font.weight: Font.ExtraBold
            color: C.Theme.text
        }
    }

    C.SettingsGroup {
        title: qsTr("Your chats")

        C.SettingsRow {
            id: twitchRow
            readonly property var p: page.platform("twitch")
            image: "qrc:/twitch/from-twitch.svg"
            title: "Twitch"
            subtitle: p.state === "off" ? qsTr("Read and write. Uses the Twitch account you log in with.")
                    : p.writes || p.state !== "on" ? qsTr("Read and write, as %1.").arg(p.line)
                    : qsTr("Reads along as %1. To write as well, log in to Twitch once more: the app did not ask for that before.").arg(p.line)
            keywords: qsTr("twitch chat viewers messages write read login")
            textMinimum: 200

            Lamp {
                visible: twitchRow.p.state !== "off"
                on: twitchRow.p.state === "on"
                name: on ? qsTr("Connected") : qsTr("Connecting …")
            }
            C.PillButton {
                visible: twitchRow.p.state === "off" || (twitchRow.p.state === "on" && !twitchRow.p.writes)
                small: true
                text: twitchRow.p.state === "off" ? qsTr("Log in") : qsTr("Log in again")
                onClicked: page.openPage("twitch", "", false)
            }
        }

        C.SettingsRow {
            id: tiktokRow
            readonly property var p: page.platform("tiktok")
            image: "qrc:/twitch/from-tiktok.svg"
            title: "TikTok"
            subtitle: p.state === "on" ? qsTr("Read through TikNova on this computer: chat, gifts and follows. Writing is not possible.")
                    : tiknova.checked ? qsTr("Read through TikNova: start it on this computer, and its chat, gifts and follows come in by themselves. Writing is not possible.")
                    : qsTr("TikNova on this computer is not asked.")
            keywords: qsTr("tiktok tiknova chat viewers gifts follows live")
            textMinimum: 200
            switchItem: tiknova

            Lamp {
                visible: tiknova.checked && tiktokRow.p.state !== "off"
                on: tiktokRow.p.state === "on"
                name: on ? qsTr("Connected") : qsTr("Connecting …")
            }
            C.PillButton {
                visible: tiktokRow.p.state === "off" && tiknova.checked
                small: true
                iconName: "external"
                text: qsTr("Get TikNova")
                onClicked: Chiaki.sources.openTiknova()
            }
            C.Toggle {
                id: tiknova
                Accessible.name: qsTr("Read TikTok's chat through TikNova")
                checked: page.values.tiknova !== false
                onToggled: page.chat.set("tiknova", checked)
            }
        }
    }

    C.SettingsGroup {
        title: qsTr("On the stream")

        C.SettingsRow {
            title: qsTr("Chat on the wide stream")
            subtitle: qsTr("The last messages, over the game. Its place and size: Arrange in the stream menu.")
            keywords: qsTr("chat overlay show messages stream wide obs")
            switchItem: wide
            C.Toggle {
                id: wide
                Accessible.name: qsTr("Chat on the wide stream")
                checked: !!page.elements.values.chat_show
                onToggled: page.elements.set("chat_show", checked)
            }
        }

        C.SettingsRow {
            title: qsTr("Chat on the upright stream")
            subtitle: qsTr("Clear of TikTok's own buttons and its own chat.")
            keywords: qsTr("chat upright vertical tiktok shorts messages")
            switchItem: upright
            C.Toggle {
                id: upright
                Accessible.name: qsTr("Chat on the upright stream")
                checked: Chiaki.live.values.upright_chat !== false
                onToggled: Chiaki.live.set("upright_chat", checked)
            }
        }

        C.SettingsRow {
            title: qsTr("Sign of the platform")
            subtitle: qsTr("A small sign before every name.")
            keywords: qsTr("platform icon sign twitch youtube tiktok")
            switchItem: signs
            C.Toggle {
                id: signs
                Accessible.name: qsTr("Sign of the platform")
                checked: page.values.signs !== false
                onToggled: page.chat.set("signs", checked)
            }
        }

        C.SettingsRow {
            title: qsTr("Gifts, subs and follows in the chat")
            subtitle: qsTr("Marked in colour between the messages.")
            keywords: qsTr("gifts follows subs events colour")
            switchItem: events
            C.Toggle {
                id: events
                Accessible.name: qsTr("Gifts, subs and follows in the chat")
                checked: page.values.events !== false
                onToggled: page.chat.set("events", checked)
            }
        }

        C.SettingsRow {
            title: qsTr("Show links")
            subtitle: qsTr("Off, a link in a message is left out on the stream. In your window you always see it.")
            keywords: qsTr("links url hide spam")
            switchItem: links
            C.Toggle {
                id: links
                Accessible.name: qsTr("Show links on the stream")
                checked: !!page.values.links
                onToggled: page.chat.set("links", checked)
            }
        }

        C.SettingsRow {
            title: qsTr("Hidden words")
            subtitle: qsTr("The same list as for the alerts: a message with one of them stays off the stream.")
            keywords: qsTr("blocked words rude filter hide")
            C.PillButton {
                small: true
                text: qsTr("Alerts")
                onClicked: page.openPage("alerts", qsTr("Hidden words"), false)
            }
        }
    }

    C.SettingsGroup {
        title: qsTr("Read out loud")

        C.SettingsRow {
            title: qsTr("Read messages out loud")
            subtitle: page.values.voice && page.chat.voiceProblem ? page.chat.voiceProblem
                    : qsTr("In this computer's own voice, one after the other. Commands, links and hidden words are left out, and a busy chat is not read to its end.")
            keywords: qsTr("voice speech tts read aloud messages speak")
            switchItem: voice
            C.Toggle {
                id: voice
                Accessible.name: qsTr("Read messages out loud")
                checked: !!page.values.voice
                onToggled: page.chat.set("voice", checked)
            }
        }

        C.SettingsRow {
            sub: true
            visible: voice.checked
            title: qsTr("Your viewers hear it too")
            keywords: qsTr("voice speech tts stream viewers")
            switchItem: voiceStream
            C.Toggle {
                id: voiceStream
                Accessible.name: qsTr("Your viewers hear the voice too")
                checked: page.values.voice_stream !== false
                onToggled: page.chat.set("voice_stream", checked)
            }
        }

        C.SettingsRow {
            sub: true
            visible: voice.checked
            title: qsTr("Only gifts, subs and follows")
            subtitle: qsTr("For a busy chat: what viewers write is left to you to read.")
            keywords: qsTr("voice gifts follows subs only")
            switchItem: voiceEvents
            C.Toggle {
                id: voiceEvents
                Accessible.name: qsTr("Read only gifts, subs and follows")
                checked: !!page.values.voice_events
                onToggled: page.chat.set("voice_events", checked)
            }
        }

        C.SettingsRow {
            sub: true
            visible: voice.checked
            title: qsTr("Volume")
            keywords: qsTr("voice volume loudness")
            textMinimum: 120
            C.ValueSlider {
                Layout.preferredWidth: 230
                valueWidth: 48
                Accessible.name: qsTr("Volume of the voice")
                from: 0
                to: 100
                stepSize: 5
                value: page.values.voice_volume || 0
                valueText: qsTr("%1 %").arg(Math.round(value))
                onMoved: page.chat.set("voice_volume", Math.round(value))
            }
        }
    }

    C.SettingsGroup {
        title: qsTr("With your viewers")

        C.SettingsRow {
            title: qsTr("!join from every chat")
            subtitle: qsTr("Viewers get in line for your viewer queue from TikTok's and YouTube's chat as well. Twitch's always counts.")
            keywords: qsTr("viewer queue join line code chat")
            switchItem: join
            C.Toggle {
                id: join
                Accessible.name: qsTr("!join from every chat")
                checked: page.values.join !== false
                onToggled: page.chat.set("join", checked)
            }
        }

        C.SettingsRow {
            title: qsTr("The chat's window")
            subtitle: qsTr("For your other monitor: read, show a message big on the stream, hide one, and write back.")
            keywords: qsTr("chat window monitor open test messages write")
            textMinimum: 200

            C.PillButton {
                small: true
                text: qsTr("Try it with test messages")
                onClicked: {
                    page.chat.window = true;
                    page.chat.test();
                }
            }
            C.PillButton {
                small: true
                kind: page.chat.window ? "light" : "primary"
                iconName: "chat"
                text: page.chat.window ? qsTr("Close the window") : qsTr("Open the window")
                onClicked: page.chat.window = !page.chat.window
            }
        }
    }
}
