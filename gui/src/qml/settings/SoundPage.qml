import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as QQC

import org.streetpea.chiaking

import "../controls" as C

// Sound & Wi-Fi: speakers and microphone (also the voice chat's), the game sound, the
// console microphone's speech processing, and what the app does on a weak connection.
C.SettingsPage {
    id: page
    title: qsTr("Sound & Wi-Fi")
    description: qsTr("Your speakers and microphone, the game sound, and how the app copes with a weak connection.")

    /** Side by side where there is room for two groups next to each other. */
    readonly property bool twoColumns: width >= 760
    readonly property bool hasSpeechProcessing: typeof Chiaki.settings.speechProcessing !== "undefined"

    // The devices are looked up again each time the page is shown: a headset may have come
    // or gone since. All pages are made when the window opens, the page shown is the enabled one.
    onEnabledChanged: if (enabled) Chiaki.settings.refreshAudioDevices()
    Component.onCompleted: if (enabled) Chiaki.settings.refreshAudioDevices()

    GridLayout {
        id: columns
        Layout.fillWidth: true
        columns: page.twoColumns ? 2 : 1
        columnSpacing: 20
        rowSpacing: 18

        // ------------------------------------------------ left: devices, game sound
        ColumnLayout {
            Layout.alignment: Qt.AlignTop
            Layout.fillWidth: true
            Layout.preferredWidth: page.twoColumns ? (columns.width - columns.columnSpacing) / 2 : columns.width
            spacing: 18

            C.SettingsGroup {
                title: qsTr("Devices")
                note: qsTr("also for the voice chat")

                C.SettingsRow {
                    id: speakersRow
                    title: qsTr("Speakers")
                    keywords: qsTr("audio output device headphones headset auto default")
                    textMinimum: 90

                    C.Dropdown {
                        id: speakers
                        // Chiaki.settings.audioOutDevice: a name from the list, "" for the system's default
                        readonly property var devices: Chiaki.settings.availableAudioOutDevices
                        // Both as wide as the longer one, but never wider than the row
                        Layout.preferredWidth: Math.max(speakers.implicitWidth, microphone.implicitWidth)
                        Layout.maximumWidth: speakersRow.width - speakersRow.leftPad - speakersRow.rightPad
                        Accessible.name: qsTr("Speakers")
                        model: [qsTr("System default")].concat(devices)
                        currentIndex: devices.indexOf(Chiaki.settings.audioOutDevice) + 1
                        onActivated: (index) => Chiaki.settings.audioOutDevice = index > 0 ? devices[index - 1] : ""
                    }
                }

                C.SettingsRow {
                    id: microphoneRow
                    title: qsTr("Microphone")
                    keywords: qsTr("audio input device headset mic auto default")
                    textMinimum: 90

                    C.Dropdown {
                        id: microphone
                        // Chiaki.settings.audioInDevice: a name from the list, "" for the system's default
                        readonly property var devices: Chiaki.settings.availableAudioInDevices
                        Layout.preferredWidth: Math.max(speakers.implicitWidth, microphone.implicitWidth)
                        Layout.maximumWidth: microphoneRow.width - microphoneRow.leftPad - microphoneRow.rightPad
                        Accessible.name: qsTr("Microphone")
                        model: [qsTr("System default")].concat(devices)
                        currentIndex: devices.indexOf(Chiaki.settings.audioInDevice) + 1
                        onActivated: (index) => Chiaki.settings.audioInDevice = index > 0 ? devices[index - 1] : ""
                    }
                }
            }

            C.SettingsGroup {
                title: qsTr("Game sound")

                C.SettingsRow {
                    title: qsTr("Volume")
                    keywords: qsTr("audio loudness game sound")
                    textMinimum: 90

                    C.ValueSlider {
                        // Chiaki.settings.audioVolume: 0 to 128 (SDL's full volume); shown in
                        // percent, in steps of 5 so that the keys and a controller get there quickly
                        Layout.preferredWidth: 190
                        valueWidth: 48
                        Accessible.name: qsTr("Volume")
                        from: 0
                        to: 100
                        stepSize: 5
                        snapMode: QQC.Slider.SnapAlways
                        value: Math.round(Chiaki.settings.audioVolume / 128 * 100)
                        valueText: qsTr("%1 %").arg(Math.round(value))
                        onMoved: Chiaki.settings.audioVolume = Math.round(value * 128 / 100)
                    }
                }

                C.SettingsRow {
                    title: qsTr("Sound buffer")
                    subtitle: qsTr("Larger is smoother on a weak line, smaller has less delay.")
                    keywords: qsTr("audio buffer size latency delay crackling")
                    textMinimum: 180

                    C.ValueSlider {
                        // Chiaki.settings.audioBufferSize: in steps of 1920 (10 ms); 0 is the default, 50 ms
                        Layout.preferredWidth: 190
                        valueWidth: 48
                        Accessible.name: qsTr("Sound buffer")
                        from: 1
                        to: 10
                        stepSize: 1
                        snapMode: QQC.Slider.SnapAlways
                        value: Chiaki.settings.audioBufferSize / 1920 || 5
                        valueText: qsTr("%1 ms").arg(Math.round(value * 10))
                        onMoved: Chiaki.settings.audioBufferSize = Math.round(value) * 1920
                    }
                }

                C.SettingsRow {
                    title: qsTr("Console microphone on at the start")
                    subtitle: qsTr("The microphone the console or a game computer hears, not the voice chat.")
                    keywords: qsTr("mic unmuted muted start")
                    textMinimum: 180
                    switchItem: startMic

                    C.Toggle {
                        id: startMic
                        Accessible.name: qsTr("Console microphone on at the start")
                        checked: Chiaki.settings.startMicUnmuted
                        onToggled: Chiaki.settings.startMicUnmuted = checked
                    }
                }

                // Where the console microphone goes on a game computer (docs/game-computer.md)
                C.SettingsRow {
                    sub: true
                    title: qsTr("On a game computer")
                    subtitle: qsTr("The microphone button of the stream sends it there, as “ControlTogether microphone” for its games, Steam and Discord. On Linux and SteamOS; Windows and macOS have no such microphone without a driver for it.")
                    keywords: qsTr("microphone mic voice game computer steam discord")
                    textMinimum: 180
                }
            }

            // The others' button presses, while a session shows everybody's controller (presssounds.h)
            C.SettingsGroup {
                title: qsTr("Friends' controllers")

                C.SettingsRow {
                    title: qsTr("Hear their button presses")
                    subtitle: qsTr("While a session shows everybody's controller: each friend's presses, from where their controller is drawn, as if they sat next to you. Yours stay silent. Also in your live stream and the OBS overlay.")
                    keywords: qsTr("controller sounds clicks buttons presses friends")
                    textMinimum: 180
                    switchItem: pressSounds

                    C.Toggle {
                        id: pressSounds
                        Accessible.name: qsTr("Hear their button presses")
                        checked: Chiaki.settings.coplayPressSounds
                        onToggled: Chiaki.settings.coplayPressSounds = checked
                    }
                }

                C.SettingsRow {
                    sub: true
                    enabled: pressSounds.checked
                    title: qsTr("Volume")
                    keywords: qsTr("controller sounds clicks loudness")
                    textMinimum: 90

                    C.ValueSlider {
                        Layout.preferredWidth: 190
                        valueWidth: 48
                        Accessible.name: qsTr("Volume of their button presses")
                        from: 0
                        to: 100
                        stepSize: 5
                        snapMode: QQC.Slider.SnapAlways
                        value: Chiaki.settings.coplayPressVolume
                        valueText: qsTr("%1 %").arg(Math.round(value))
                        onMoved: Chiaki.settings.coplayPressVolume = Math.round(value)
                    }
                }
            }
        }

        // ------------------------------------------------ right: speech, connection
        ColumnLayout {
            Layout.alignment: Qt.AlignTop
            Layout.fillWidth: true
            Layout.preferredWidth: page.twoColumns ? (columns.width - columns.columnSpacing) / 2 : columns.width
            spacing: 18

            // Only in builds with Speex
            C.SettingsGroup {
                visible: page.hasSpeechProcessing
                title: qsTr("Cleaner voice")

                C.SettingsRow {
                    title: qsTr("Remove noise and echo")
                    subtitle: qsTr("Noise suppression and echo cancellation for the microphone the console hears.")
                    keywords: qsTr("speech processing speex microphone")
                    textMinimum: 180
                    switchItem: speech

                    C.Toggle {
                        id: speech
                        Accessible.name: qsTr("Remove noise and echo")
                        checked: page.hasSpeechProcessing && Chiaki.settings.speechProcessing
                        onToggled: Chiaki.settings.speechProcessing = checked
                    }
                }

                C.SettingsRow {
                    sub: true
                    enabled: speech.checked
                    title: qsTr("Noise")
                    keywords: qsTr("noise to suppress suppression dB")
                    textMinimum: 90

                    C.ValueSlider {
                        Layout.preferredWidth: 190
                        valueWidth: 48
                        Accessible.name: qsTr("Noise to remove")
                        from: 0
                        to: 60
                        stepSize: 1
                        snapMode: QQC.Slider.SnapAlways
                        value: page.hasSpeechProcessing ? Chiaki.settings.noiseSuppressLevel : 0
                        valueText: qsTr("%1 dB").arg(Math.round(value))
                        onMoved: Chiaki.settings.noiseSuppressLevel = Math.round(value)
                    }
                }

                C.SettingsRow {
                    sub: true
                    enabled: speech.checked
                    title: qsTr("Echo")
                    keywords: qsTr("echo to suppress cancellation dB")
                    textMinimum: 90

                    C.ValueSlider {
                        Layout.preferredWidth: 190
                        valueWidth: 48
                        Accessible.name: qsTr("Echo to remove")
                        from: 0
                        to: 60
                        stepSize: 1
                        snapMode: QQC.Slider.SnapAlways
                        value: page.hasSpeechProcessing ? Chiaki.settings.echoSuppressLevel : 0
                        valueText: qsTr("%1 dB").arg(Math.round(value))
                        onMoved: Chiaki.settings.echoSuppressLevel = Math.round(value)
                    }
                }
            }

            C.SettingsGroup {
                title: qsTr("Weak connection")

                C.SettingsRow {
                    title: qsTr("Warn about weak Wi-Fi")
                    subtitle: qsTr("When more than this share of packets gets lost and the picture suffers from it.")
                    keywords: qsTr("wifi wlan warning notification packet loss dropped")
                    textMinimum: 180

                    C.ValueSlider {
                        // Chiaki.settings.wifiDroppedNotif: percent
                        Layout.preferredWidth: 190
                        valueWidth: 48
                        Accessible.name: qsTr("Warn about weak Wi-Fi")
                        from: 0
                        to: 100
                        stepSize: 1
                        snapMode: QQC.Slider.SnapAlways
                        value: Chiaki.settings.wifiDroppedNotif
                        valueText: qsTr("%1 %").arg(Math.round(value))
                        onMoved: Chiaki.settings.wifiDroppedNotif = Math.round(value)
                    }
                }

                C.SettingsRow {
                    title: qsTr("Loss told to the console")
                    subtitle: qsTr("At most this, so the console keeps the quality up.")
                    keywords: qsTr("packet loss reported maximum quality bitrate")
                    textMinimum: 180

                    C.ValueSlider {
                        // Chiaki.settings.packetLossReportedMax: percent
                        Layout.preferredWidth: 190
                        valueWidth: 48
                        Accessible.name: qsTr("Loss told to the console")
                        from: 0
                        to: 100
                        stepSize: 1
                        snapMode: QQC.Slider.SnapAlways
                        value: Chiaki.settings.packetLossReportedMax
                        valueText: qsTr("%1 %").arg(Math.round(value))
                        onMoved: Chiaki.settings.packetLossReportedMax = Math.round(value)
                    }
                }

                C.SettingsRow {
                    title: qsTr("Fresh picture after a failed repair")
                    subtitle: qsTr("When error correction cannot fix the picture, asks the console for a key frame.")
                    keywords: qsTr("idr fec keyframe full picture artifacts")
                    textMinimum: 180
                    switchItem: freshPicture

                    C.Toggle {
                        id: freshPicture
                        Accessible.name: qsTr("Fresh picture after a failed repair")
                        checked: Chiaki.settings.iDROnFECFailureEnabled
                        onToggled: Chiaki.settings.iDROnFECFailureEnabled = checked
                    }
                }

                C.SettingsRow {
                    title: qsTr("Stream statistics while playing")
                    subtitle: Chiaki.settings.streamStatsLevel === 1 ? qsTr("One small line of what you choose below.")
                              : Chiaki.settings.streamStatsLevel === 2 ? qsTr("Every number on a card.")
                              : qsTr("The stats button in the stream menu steps through these too.")
                    keywords: qsTr("stats bitrate latency fps packet loss numbers compact detailed")
                    textMinimum: 180

                    C.Segmented {
                        // Chiaki.settings.streamStatsLevel: 0 off, 1 compact, 2 detailed
                        model: [qsTr("Off"), qsTr("Compact"), qsTr("Detailed")]
                        currentIndex: Chiaki.settings.streamStatsLevel
                        onActivated: (index) => Chiaki.settings.streamStatsLevel = index
                    }
                }

                C.SettingsRow {
                    title: qsTr("Key to show or hide them")
                    subtitle: statsKey.waiting ? (statsKey.hint || qsTr("Press it now. Escape keeps the one you have, Delete leaves none."))
                              : Chiaki.settings.streamStatsKey
                                ? qsTr("While playing. Sharing this computer, also with the game in front (Windows and Mac).")
                                : qsTr("None: the stats button in the stream menu only.")
                    keywords: qsTr("stats hotkey shortcut key show hide overlay toggle")
                    textMinimum: 180

                    // Click it, then press the key: Ctrl, Alt or ⌘ with a letter or a digit, or F1 to F12
                    C.PillButton {
                        id: statsKey
                        property bool waiting: false
                        property string hint: ""
                        small: true
                        text: waiting ? qsTr("Press the key…") : (Chiaki.settings.streamStatsKeyText || qsTr("None"))
                        Accessible.name: qsTr("Key to show or hide the statistics: %1").arg(Chiaki.settings.streamStatsKeyText || qsTr("none"))
                        Accessible.description: qsTr("Press to choose another key.")
                        onClicked: {
                            waiting = !waiting;
                            hint = "";
                            if (waiting)
                                forceActiveFocus();
                        }
                        onActiveFocusChanged: if (!activeFocus) waiting = false
                        Keys.onPressed: (event) => {
                            if (!waiting) {
                                C.FocusChain.handle(statsKey, event);
                                return;
                            }
                            event.accepted = true;
                            if (event.key === Qt.Key_Escape) {
                                waiting = false;
                                return;
                            }
                            if (event.key === Qt.Key_Delete || event.key === Qt.Key_Backspace) {
                                Chiaki.settings.streamStatsKey = "";
                                waiting = false;
                                return;
                            }
                            // A modifier alone: wait for the rest
                            if (event.key === Qt.Key_Control || event.key === Qt.Key_Shift || event.key === Qt.Key_Alt
                                    || event.key === Qt.Key_Meta)
                                return;
                            const key = Chiaki.settings.statsKeyFor(event.key, event.modifiers);
                            if (!key) {
                                hint = qsTr("That one cannot be it: Ctrl, Alt or ⌘ with a letter or a digit, or F1 to F12.");
                                return;
                            }
                            Chiaki.settings.streamStatsKey = key;
                            waiting = false;
                        }
                    }
                }

                C.SettingsRow {
                    title: qsTr("Where they stand")
                    subtitle: qsTr("The corner of the picture for the line or the card.")
                    keywords: qsTr("stats corner position top bottom left right")
                    textMinimum: 180
                    sub: true
                    visible: Chiaki.settings.streamStatsLevel > 0

                    C.Segmented {
                        // Chiaki.settings.streamStatsCorner: 0 top left, 1 top right, 2 bottom left, 3 bottom right
                        model: [qsTr("Top left"), qsTr("Top right"), qsTr("Bottom left"), qsTr("Bottom right")]
                        currentIndex: Chiaki.settings.streamStatsCorner
                        onActivated: (index) => Chiaki.settings.streamStatsCorner = index
                    }
                }

                // What the compact line shows: one switch each (StreamStats::Item bits)
                Repeater {
                    model: [
                        { bit: 1, title: qsTr("Shown frame rate"), text: qsTr("Pictures your screen shows a second.") },
                        { bit: 2, title: qsTr("Arriving frame rate"), text: qsTr("Pictures that arrive a second, before they are shown.") },
                        { bit: 4, title: qsTr("Round trip"), text: qsTr("There and back to the console, the host or the game computer.") },
                        { bit: 8, title: qsTr("Bit rate"), text: qsTr("How much of the picture and sound arrives a second.") },
                        { bit: 16, title: qsTr("Loss"), text: qsTr("What gets lost on the way, before it is repaired.") },
                        { bit: 32, title: qsTr("Lost and dropped frames"), text: qsTr("Pictures lost on the way, and the ones dropped here.") },
                        { bit: 64, title: qsTr("Decode time"), text: qsTr("A picture's time in this computer's decoder.") },
                        { bit: 128, title: qsTr("Encoder"), text: qsTr("A game computer's time to encode a picture.") }
                    ]

                    delegate: C.SettingsRow {
                        required property var modelData
                        title: modelData.title
                        subtitle: modelData.text
                        keywords: qsTr("stats compact line")
                        textMinimum: 180
                        sub: true
                        visible: Chiaki.settings.streamStatsLevel === 1
                        switchItem: itemToggle

                        C.Toggle {
                            id: itemToggle
                            Accessible.name: modelData.title
                            checked: (Chiaki.settings.streamStatsItems & modelData.bit) !== 0
                            onToggled: Chiaki.settings.streamStatsItems = checked ? (Chiaki.settings.streamStatsItems | modelData.bit)
                                                                                  : (Chiaki.settings.streamStatsItems & ~modelData.bit)
                        }
                    }
                }

                C.SettingsRow {
                    title: qsTr("Your guests too")
                    subtitle: qsTr("While you host: a line for each guest, or in Detailed a card with every number and their frame times.")
                    keywords: qsTr("stats guests friends ping round trip jitter frame time graph relay direct browser host")
                    textMinimum: 180
                    sub: true
                    visible: Chiaki.settings.streamStatsLevel > 0
                    switchItem: guestsToggle

                    C.Toggle {
                        id: guestsToggle
                        Accessible.name: qsTr("Your guests too")
                        checked: Chiaki.settings.streamStatsGuests
                        onToggled: Chiaki.settings.streamStatsGuests = checked
                    }
                }

                // Each guest's line while hosting (StreamStats::GuestItem bits), after its name
                C.SettingsRow {
                    title: qsTr("Each guest's line")
                    subtitle: qsTr("What it shows after the guest's name. A dot in front says how they do: green, amber or red.")
                    keywords: qsTr("stats guests line compact")
                    textMinimum: 180
                    visible: Chiaki.settings.streamStatsLevel === 1 && Chiaki.settings.streamStatsGuests
                }

                Repeater {
                    model: [
                        { bit: 1, title: qsTr("Route"), text: qsTr("Direct, through the relay, or in a web browser.") },
                        { bit: 2, title: qsTr("Round trip"), text: qsTr("There and back between you and them.") },
                        { bit: 4, title: qsTr("Jitter"), text: qsTr("How unevenly the pictures reach them.") },
                        { bit: 8, title: qsTr("Arriving frame rate"), text: qsTr("Pictures that reach them a second.") },
                        { bit: 16, title: qsTr("Shown frame rate"), text: qsTr("Pictures their screen shows a second.") },
                        { bit: 32, title: qsTr("Frame time"), text: qsTr("The time from one picture to the next, and the longest lately.") },
                        { bit: 64, title: qsTr("Bit rate"), text: qsTr("How much reaches them a second.") },
                        { bit: 128, title: qsTr("Loss"), text: qsTr("What gets lost on the way to them, before it is repaired.") },
                        { bit: 256, title: qsTr("Lost and dropped frames"), text: qsTr("Pictures lost on the way, and the ones they dropped.") },
                        { bit: 512, title: qsTr("Decode time"), text: qsTr("A picture's time in their decoder.") }
                    ]

                    delegate: C.SettingsRow {
                        required property var modelData
                        title: modelData.title
                        subtitle: modelData.text
                        keywords: qsTr("stats guests line")
                        textMinimum: 180
                        sub: true
                        visible: Chiaki.settings.streamStatsLevel === 1 && Chiaki.settings.streamStatsGuests
                        switchItem: guestItemToggle

                        C.Toggle {
                            id: guestItemToggle
                            Accessible.name: qsTr("Each guest's line: %1").arg(modelData.title)
                            checked: (Chiaki.settings.streamStatsGuestItems & modelData.bit) !== 0
                            onToggled: Chiaki.settings.streamStatsGuestItems = checked ? (Chiaki.settings.streamStatsGuestItems | modelData.bit)
                                                                                       : (Chiaki.settings.streamStatsGuestItems & ~modelData.bit)
                        }
                    }
                }
            }
        }
    }
}
