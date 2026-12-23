import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as QQC

import org.streetpea.chiaking

import "../controls" as C

// Live streaming: going live to Twitch, YouTube, TikTok or any RTMP server straight from the app, several of
// them at once, with what this player sees and hears: wide as on screen, and upright for phones. Set up here;
// "Go live" and "Stop live" are in the stream menu. Everything lives in Chiaki.live (livecontroller.h); the
// stream keys go to the system's password store, never into the settings file.
C.SettingsPage {
    id: page
    title: qsTr("Live streaming")
    description: qsTr("Stream what you see and hear, straight from this computer and without OBS, to one place or several at once. Host and guests each go live on their own; everybody in the session sees who is live.")

    readonly property var live: Chiaki.live
    readonly property var values: live ? live.values : ({})
    readonly property var places: live ? live.places : []
    readonly property bool anyWide: places.some((p) => p.shape !== "upright")
    readonly property bool anyUpright: places.some((p) => p.shape === "upright")
    readonly property var qualities: ["720p30", "720p60", "1080p30", "1080p60"]
    readonly property var qualityNames: [qsTr("720p, 30 frames a second"), qsTr("720p, 60 frames a second"),
        qsTr("1080p, 30 frames a second"), qsTr("1080p, 60 frames a second")]
    readonly property var uprightQualities: ["720p30", "1080p30", "1080p60"]
    readonly property var uprightQualityNames: [qsTr("720 × 1280, 30 frames a second"), qsTr("1080 × 1920, 30 frames a second"),
        qsTr("1080 × 1920, 60 frames a second")]
    /** With OpenGL the display cannot be drawn into the stream (see StreamView's live overlay). */
    readonly property bool overlaysPossible: Chiaki.window.runtimeRendererBackend !== 1
    /** The place whose settings are open, "" for none. */
    property string openPlace: ""

    function set(key, value) {
        live.set(key, value);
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

    /** "6", "4.5": kbit/s as Mbit/s, for reading. */
    function mbits(kbps) {
        return Number(kbps / 1000).toLocaleString(Qt.locale(), "f", kbps % 1000 ? 1 : 0);
    }

    // ------------------------------------------------ where it goes

    C.SettingsGroup {
        title: qsTr("Where to")
        note: qsTr("Go live streams to every place that is on, at the same time.")
        card: false

        Repeater {
            // By number: a change in the list then changes a card instead of making all of them anew under one's fingers
            model: page.places.length

            LivePlace {
                required property int index
                place: page.places[index] || ({ id: "", service: "other", name: "", shape: "wide", server: "", on: false, keySaved: false, keyAt: 0, missing: "" })
                open: page.openPlace === place.id && place.id.length > 0
                onOpenRequested: (open) => page.openPlace = open ? place.id : ""
            }
        }

        C.PillButton {
            id: addButton
            iconName: "plus"
            text: qsTr("Add a place")
            onClicked: addMenu.popup(addButton, 0, addButton.height + 6)

            C.Menu {
                id: addMenu

                Repeater {
                    model: [{ service: "twitch", name: "Twitch", detail: qsTr("Wide") }, { service: "youtube", name: "YouTube", detail: qsTr("Wide or upright") },
                            { service: "tiktok", name: "TikTok", detail: qsTr("Upright") }, { service: "other", name: qsTr("Another service"), detail: qsTr("Kick, your own server") }]

                    C.MenuEntry {
                        required property var modelData
                        iconName: "broadcast"
                        text: modelData.name
                        detail: modelData.detail
                        onTriggered: page.openPlace = page.live.addPlace(modelData.service)
                    }
                }
            }
        }

        // What all of it asks of the connection
        Rectangle {
            Layout.fillWidth: true
            visible: page.live.upload > 0
            implicitHeight: uploadColumn.implicitHeight + 28
            radius: 16
            color: Qt.rgba(52 / 255, 211 / 255, 153 / 255, 0.08)
            border.width: 1
            border.color: Qt.rgba(52 / 255, 211 / 255, 153 / 255, 0.35)

            Column {
                id: uploadColumn
                x: 18
                y: 14
                width: parent.width - 36
                spacing: 3

                Text {
                    width: parent.width
                    wrapMode: Text.WordWrap
                    color: C.Theme.text
                    font.pixelSize: 14
                    font.weight: Font.ExtraBold
                    textFormat: Text.PlainText
                    text: page.places.filter((p) => p.on).length > 1 ? qsTr("Together about %1 Mbit/s of upload").arg(page.mbits(Math.round(page.live.upload / 100) * 100))
                                                                      : qsTr("About %1 Mbit/s of upload").arg(page.mbits(Math.round(page.live.upload / 100) * 100))
                }

                Text {
                    width: parent.width
                    wrapMode: Text.WordWrap
                    color: C.Theme.textDim
                    font.pixelSize: 13
                    text: (page.places.filter((p) => p.on).length > 1 ? qsTr("Every place gets a stream of its own from this computer.") + " " : "")
                        + qsTr("The friends in your room need some too.")
                }
            }
        }
    }

    // ------------------------------------------------ quality

    C.SettingsGroup {
        title: qsTr("Quality")
        note: qsTr("Changes here apply the next time you go live.")

        C.SettingsRow {
            visible: page.anyWide || !page.anyUpright
            title: page.anyUpright ? qsTr("Wide picture") : qsTr("Picture")
            subtitle: qsTr("720p at 30 frames a second suits most uploads; 1080p and 60 frames need more.")
            keywords: qsTr("resolution fps frame rate 720 1080 60")
            textMinimum: 200

            C.Dropdown {
                Accessible.name: qsTr("Picture")
                model: page.qualityNames
                currentIndex: Math.max(0, page.qualities.indexOf(page.values.quality || "720p30"))
                onActivated: (choice) => page.set("quality", page.qualities[choice])
            }
        }

        C.SettingsRow {
            visible: page.anyWide || !page.anyUpright
            sub: page.anyUpright
            title: qsTr("Bit rate")
            subtitle: (page.values.video_kbps || 0) > 0
                      ? qsTr("Your own choice. What Twitch recommends for this picture: %1 kbit/s.").arg(page.live.defaultKbps)
                      : qsTr("What Twitch recommends for this picture. Keep it well below your upload speed.")
            keywords: qsTr("bitrate upload kbps mbps bandwidth")
            textMinimum: 200

            RowLayout {
                spacing: 10

                C.ValueSlider {
                    Layout.preferredWidth: 190
                    valueWidth: 86
                    Accessible.name: qsTr("Bit rate")
                    from: 1000
                    to: 9000
                    stepSize: 250
                    snapMode: QQC.Slider.SnapAlways
                    value: (page.values.video_kbps || 0) > 0 ? page.values.video_kbps : page.live.defaultKbps
                    valueText: qsTr("%1 kbit/s").arg(Math.round(value))
                    onMoved: page.set("video_kbps", Math.round(value))
                }

                C.TextLink {
                    visible: (page.values.video_kbps || 0) > 0
                    text: qsTr("Default")
                    onClicked: page.set("video_kbps", 0)
                }
            }
        }

        C.SettingsRow {
            visible: page.anyUpright
            title: qsTr("Upright picture")
            subtitle: qsTr("Phones show 30 frames a second well; 60 need a strong computer beside a game.")
            keywords: qsTr("vertical portrait resolution fps frame rate tiktok shorts")
            textMinimum: 200

            C.Dropdown {
                Accessible.name: qsTr("Upright picture")
                model: page.uprightQualityNames
                currentIndex: Math.max(0, page.uprightQualities.indexOf(page.values.upright_quality || "1080p30"))
                onActivated: (choice) => page.set("upright_quality", page.uprightQualities[choice])
            }
        }

        C.SettingsRow {
            visible: page.anyUpright
            sub: true
            title: qsTr("Bit rate, upright")
            subtitle: (page.values.upright_kbps || 0) > 0
                      ? qsTr("Your own choice. What suits this picture: %1 kbit/s.").arg(page.live.uprightDefaultKbps)
                      : qsTr("What suits this picture.")
            keywords: qsTr("bitrate upload kbps mbps bandwidth vertical")
            textMinimum: 200

            RowLayout {
                spacing: 10

                C.ValueSlider {
                    Layout.preferredWidth: 190
                    valueWidth: 86
                    Accessible.name: qsTr("Bit rate, upright")
                    from: 1000
                    to: 9000
                    stepSize: 250
                    snapMode: QQC.Slider.SnapAlways
                    value: (page.values.upright_kbps || 0) > 0 ? page.values.upright_kbps : page.live.uprightDefaultKbps
                    valueText: qsTr("%1 kbit/s").arg(Math.round(value))
                    onMoved: page.set("upright_kbps", Math.round(value))
                }

                C.TextLink {
                    visible: (page.values.upright_kbps || 0) > 0
                    text: qsTr("Default")
                    onClicked: page.set("upright_kbps", 0)
                }
            }
        }
    }

    // ------------------------------------------------ the upright picture

    C.SettingsGroup {
        visible: page.anyUpright
        title: qsTr("The upright picture")
        note: qsTr("What people see on TikTok and other phone streams. The wide stream stays as it is, and both show your stream scenes at the same moment.")
        card: false

        UprightPicture {
            Layout.fillWidth: true
        }
    }

    // ------------------------------------------------ what goes in

    C.SettingsGroup {
        title: qsTr("In the stream")
        note: qsTr("The stream never shows the stream menu, the chat or invites. Players who asked to be left out of streams are not heard, and appear without name, picture or webcam.")

        C.SettingsRow {
            visible: page.anyWide || !page.anyUpright
            title: page.anyUpright ? qsTr("The display on the wide picture") : qsTr("The display on the game picture")
            subtitle: page.overlaysPossible
                      ? qsTr("Players, webcams and controllers, as arranged under Overlays & OBS.")
                      : qsTr("Needs the Vulkan renderer (Picture → Rendering). With OpenGL the stream shows the game alone.")
            keywords: qsTr("overlay hud players webcams controllers")
            textMinimum: 200
            switchItem: overlaysToggle

            C.Toggle {
                id: overlaysToggle
                enabled: page.overlaysPossible
                Accessible.name: qsTr("The display on the game picture")
                checked: !!page.values.overlays && page.overlaysPossible
                onToggled: page.set("overlays", checked)
            }
        }

        C.SettingsRow {
            title: qsTr("Game sound")
            subtitle: qsTr("Whatever the volume on this computer.")
            keywords: qsTr("audio volume console game")
            textMinimum: 160

            C.ValueSlider {
                Layout.preferredWidth: 190
                valueWidth: 48
                Accessible.name: qsTr("Game sound")
                from: 0
                to: 200
                stepSize: 5
                snapMode: QQC.Slider.SnapAlways
                value: page.values.game_level === undefined ? 100 : page.values.game_level
                valueText: qsTr("%1 %").arg(Math.round(value))
                onMoved: page.set("game_level", Math.round(value))
            }
        }

        C.SettingsRow {
            title: qsTr("The others' voices")
            subtitle: qsTr("As you hear them in the voice chat.")
            keywords: qsTr("voice chat players friends audio")
            textMinimum: 160
            switchItem: voicesToggle

            C.Toggle {
                id: voicesToggle
                Accessible.name: qsTr("The others' voices")
                checked: !!page.values.voices
                onToggled: page.set("voices", checked)
            }
        }

        C.SettingsRow {
            sub: true
            enabled: voicesToggle.checked
            title: qsTr("Their volume in the stream")
            keywords: qsTr("voice loudness")
            textMinimum: 160

            C.ValueSlider {
                Layout.preferredWidth: 190
                valueWidth: 48
                Accessible.name: qsTr("Their volume in the stream")
                from: 0
                to: 200
                stepSize: 5
                snapMode: QQC.Slider.SnapAlways
                value: page.values.voices_level === undefined ? 100 : page.values.voices_level
                valueText: qsTr("%1 %").arg(Math.round(value))
                onMoved: page.set("voices_level", Math.round(value))
            }
        }

        C.SettingsRow {
            title: qsTr("My microphone")
            subtitle: qsTr("What the others hear of you. Muted is muted in the stream too.")
            keywords: qsTr("mic own voice microphone")
            textMinimum: 160
            switchItem: micToggle

            C.Toggle {
                id: micToggle
                Accessible.name: qsTr("My microphone")
                checked: !!page.values.own_mic
                onToggled: page.set("own_mic", checked)
            }
        }

        C.SettingsRow {
            sub: true
            enabled: micToggle.checked
            title: qsTr("My volume in the stream")
            keywords: qsTr("mic loudness")
            textMinimum: 160

            C.ValueSlider {
                Layout.preferredWidth: 190
                valueWidth: 48
                Accessible.name: qsTr("My volume in the stream")
                from: 0
                to: 200
                stepSize: 5
                snapMode: QQC.Slider.SnapAlways
                value: page.values.mic_level === undefined ? 100 : page.values.mic_level
                valueText: qsTr("%1 %").arg(Math.round(value))
                onMoved: page.set("mic_level", Math.round(value))
            }
        }
    }

    // ------------------------------------------------ while live

    C.SettingsGroup {
        visible: page.live.live || page.live.state === "failed"
        title: qsTr("Right now")

        C.SettingsRow {
            readonly property var stats: page.live.stats
            title: page.live.state === "live" ? qsTr("Live on %1").arg(page.live.where)
                 : page.live.state === "failed" ? qsTr("Not live") : qsTr("Going live…")
            subtitle: {
                if (page.live.state === "failed")
                    return stats.error || "";
                let parts = [];
                if (stats.encoder)
                    parts.push(qsTr("Encoder: %1").arg(stats.encoder));
                parts.push(qsTr("%1 kbit/s out").arg(stats.kbps || 0));
                parts.push(qsTr("%1 pictures left out").arg(stats.dropped || 0));
                if (stats.reconnects > 0)
                    parts.push(stats.reconnects === 1 ? qsTr("connected again once") : qsTr("connected again %1 times").arg(stats.reconnects));
                return parts.join(" · ");
            }
            textMinimum: 200

            C.PillButton {
                small: true
                kind: "danger"
                visible: page.live.live
                text: page.places.filter((p) => p.on).length > 1 ? qsTr("Stop all") : qsTr("Stop live")
                onClicked: page.live.stop()
            }
        }
    }
}
