import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as QQC

import org.streetpea.chiaking

import "../controls" as C

// One browser source (BrowserSourcesPage.qml): its name, how it goes and whether it is on; opened, all about it.
Rectangle {
    id: card

    // The list's roles (Chiaki.sources, gui/include/websources.h)
    required property string sourceId
    required property string kind
    required property string overlay
    required property string name
    required property string address
    required property bool on
    required property string where
    required property bool screen
    required property int pageWidth
    required property int pageHeight
    required property rect wide
    required property rect upright
    required property bool sound
    required property int volume
    required property bool scenes
    required property string status
    required property string note
    required property bool deaf
    required property int index

    property bool open: false
    /** What TikNova says about its overlay. */
    property string about: ""
    signal openRequested(bool open)
    signal tried()

    readonly property bool isSettingRow: true
    readonly property string title: name
    readonly property string subtitle: ""
    readonly property string keywords: qsTr("browser source web page overlay obs widget tiktok streamelements alert goal chat game")

    readonly property bool tiknova: kind === "tiknova"
    readonly property var places: ["wide", "upright", "both", "screen"]
    readonly property bool roomy: width > 660
    readonly property bool trouble: on && (status === "failed" || status === "waiting" || deaf)

    function set(key, value) {
        return Chiaki.sources.set(sourceId, key, value);
    }

    Layout.fillWidth: true
    implicitHeight: column.implicitHeight
    radius: 18
    color: C.Theme.card
    border.width: 1
    border.color: open ? Qt.rgba(167 / 255, 123 / 255, 1, 0.55) : C.Theme.line

    SourcePaste {
        id: copied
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
                // As wide as there is room, however long the line under its name
                implicitWidth: 120
                implicitHeight: 64
                hoverEnabled: true
                focusPolicy: Qt.StrongFocus
                Accessible.name: card.name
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
                    Column {
                        x: 18
                        anchors.verticalCenter: parent.verticalCenter
                        width: parent.width - x - 34
                        spacing: 2

                        Text {
                            width: parent.width
                            elide: Text.ElideRight
                            textFormat: Text.PlainText
                            text: card.name
                            color: C.Theme.text
                            font.pixelSize: 15
                            font.weight: Font.ExtraBold
                        }

                        Text {
                            id: line
                            width: parent.width
                            elide: Text.ElideRight
                            textFormat: Text.PlainText
                            text: !card.on ? (card.about.length > 0 ? card.about : qsTr("Off"))
                                : card.status === "waiting" ? qsTr("Waits for TikNova: start it on this computer")
                                : card.status === "failed" ? (card.note.length > 0 ? qsTr("Does not load (%1). It tries again by itself").arg(card.note)
                                                                                   : qsTr("Does not load. It tries again by itself"))
                                : card.status === "loading" ? qsTr("Loading…")
                                : card.where === "screen" ? qsTr("Only on your own screen")
                                : (card.where === "both" ? qsTr("Shows on both pictures") : card.where === "upright" ? qsTr("Shows on the upright picture")
                                                                                         : qsTr("Shows on the wide picture"))
                                  + (card.screen ? qsTr(", and on your own screen") : "")
                            color: !card.on || card.status === "loading" ? C.Theme.textDim : card.trouble && card.status !== "" && card.status !== "ready" ? C.Theme.wait : C.Theme.good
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

            C.Segmented {
                visible: card.on && card.roomy && !card.open
                Accessible.name: qsTr("Where %1 shows").arg(card.name)
                model: [qsTr("Wide"), qsTr("Upright"), qsTr("Both"), qsTr("Only me")]
                currentIndex: card.places.indexOf(card.where)
                onActivated: (index) => card.set("where", card.places[index])
            }

            C.Toggle {
                Accessible.name: qsTr("%1 in your stream").arg(card.name)
                checked: card.on
                onToggled: card.set("on", checked)
            }
        }

        // ------------------------------------------------ opened

        Loader {
            Layout.fillWidth: true
            active: card.open
            visible: active
            sourceComponent: ColumnLayout {
                spacing: 0

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 1
                    color: Qt.rgba(1, 1, 1, 0.06)
                }

                C.SettingsRow {
                    visible: !card.tiknova
                    title: qsTr("Address")
                    subtitle: addressNote.length > 0 ? addressNote : qsTr("Some hold a secret of yours: hidden in streamer mode.")
                    textMinimum: 200
                    property string addressNote: ""
                    id: addressRow

                    C.Field {
                        id: addressField
                        Layout.preferredWidth: 300
                        Accessible.name: qsTr("Address")
                        echoMode: Chiaki.settings.streamerMode && !activeFocus ? TextInput.Password : TextInput.Normal
                        hint: "https://"
                        text: card.tiknova ? "" : card.address
                        onEditingFinished: {
                            addressRow.addressNote = card.set("address", text) ? "" : qsTr("That is not the address of a web page.");
                            text = Qt.binding(() => card.tiknova ? "" : card.address);
                        }
                    }

                    C.PillButton {
                        small: true
                        iconName: "copy"
                        text: qsTr("Paste")
                        onClicked: addressRow.addressNote = card.set("address", copied.take()) ? "" : qsTr("What you copied is not the address of a web page.")
                    }
                }

                C.SettingsRow {
                    // TikNova's have theirs
                    visible: !card.tiknova
                    title: qsTr("Name")
                    subtitle: qsTr("Only for you.")
                    textMinimum: 120

                    C.Field {
                        Layout.preferredWidth: 220
                        Accessible.name: qsTr("Name")
                        text: card.name
                        onEditingFinished: card.set("name", text)
                    }
                }

                C.SettingsRow {
                    title: qsTr("Shows on")
                    subtitle: card.where === "screen" ? qsTr("Over the game on your own screen, for a chat you want to read, say. Your viewers neither see nor hear it.")
                            : card.where === "upright" ? qsTr("The upright picture goes to phones, as on TikTok.")
                            : card.where === "both" ? qsTr("With a place of its own on each.") : qsTr("The wide picture goes to Twitch and YouTube.")
                    textMinimum: 200

                    C.Segmented {
                        Accessible.name: qsTr("Shows on")
                        model: [qsTr("Wide"), qsTr("Upright"), qsTr("Both"), qsTr("Only me")]
                        currentIndex: card.places.indexOf(card.where)
                        onActivated: (index) => card.set("where", card.places[index])
                    }
                }

                SourcePlace {
                    visible: card.where !== "upright" || card.screen
                    title: card.where === "screen" || card.where === "upright" ? qsTr("Place on your screen") : qsTr("Place on the wide picture")
                    sourceId: card.sourceId
                    picture: "wide"
                    at: card.wide
                }

                SourcePlace {
                    visible: card.where === "upright" || card.where === "both"
                    title: qsTr("Place on the upright picture")
                    sourceId: card.sourceId
                    picture: "upright"
                    at: card.upright
                }

                C.SettingsRow {
                    title: qsTr("Its sound")
                    subtitle: card.deaf ? qsTr("Some of it cannot be taken into the stream: the site it comes from does not allow that.")
                            : card.where === "screen" ? qsTr("Here on this computer.")
                            : card.screen ? qsTr("In the stream where it shows, and here.") : qsTr("In the stream where it shows.")
                    textMinimum: 200

                    C.ValueSlider {
                        Layout.preferredWidth: 190
                        enabled: card.sound
                        valueWidth: 52
                        Accessible.name: qsTr("How loud %1 is").arg(card.name)
                        from: 0
                        to: 200
                        stepSize: 5
                        value: card.volume
                        valueText: qsTr("%1 %").arg(card.volume)
                        onMoved: card.set("volume", Math.round(value))
                    }

                    C.Toggle {
                        Accessible.name: qsTr("Its sound")
                        checked: card.sound
                        onToggled: card.set("sound", checked)
                    }
                }

                C.SettingsRow {
                    visible: card.where !== "screen"
                    title: qsTr("On my screen too")
                    subtitle: qsTr("Over the game while you play, with its sound.")
                    textMinimum: 200
                    switchItem: onScreen

                    C.Toggle {
                        id: onScreen
                        Accessible.name: qsTr("On my screen too")
                        checked: card.screen
                        onToggled: card.set("screen", checked)
                    }
                }

                C.SettingsRow {
                    visible: card.where !== "screen"
                    title: qsTr("Stays during stream scenes")
                    subtitle: qsTr("Over Starting soon, Be right back and the others too. Off, it is only there with the game.")
                    textMinimum: 200
                    switchItem: stays

                    C.Toggle {
                        id: stays
                        Accessible.name: qsTr("Stays during stream scenes")
                        checked: card.scenes
                        onToggled: card.set("scenes", checked)
                    }
                }

                // ------------------------------------------------ what TikNova lets one choose
                Repeater {
                    model: card.tiknova && Chiaki.sources.tiknova.found ? Chiaki.sources.overlayOptions(card.sourceId) : []

                    C.SettingsRow {
                        id: option
                        required property var modelData
                        property var now: modelData.value
                        title: modelData.label || ""
                        textMinimum: 200

                        function put(value) {
                            now = value;
                            Chiaki.sources.setOption(card.sourceId, modelData.key, value);
                        }

                        C.Dropdown {
                            visible: option.modelData.type === "select"
                            Layout.preferredWidth: 240
                            Accessible.name: option.title
                            model: (option.modelData.choices || []).map((c) => c.label)
                            currentIndex: (option.modelData.choices || []).findIndex((c) => String(c.value) === String(option.now))
                            onActivated: (index) => option.put(option.modelData.choices[index].value)
                        }

                        C.Toggle {
                            visible: option.modelData.type === "checkbox"
                            Accessible.name: option.title
                            checked: !!option.now
                            onToggled: option.put(checked)
                        }

                        C.Field {
                            visible: option.modelData.type === "number" || option.modelData.type === "text"
                            Layout.preferredWidth: option.modelData.type === "number" ? 100 : 240
                            Accessible.name: option.title
                            text: option.now === undefined ? "" : String(option.now)
                            onEditingFinished: {
                                if (option.modelData.type === "text")
                                    return option.put(text);
                                const low = option.modelData.min === undefined ? -1e9 : option.modelData.min;
                                const high = option.modelData.max === undefined ? 1e9 : option.modelData.max;
                                const value = parseFloat(text);
                                if (!isNaN(value))
                                    option.put(Math.max(low, Math.min(high, value)));
                                text = Qt.binding(() => String(option.now));
                            }
                        }
                    }
                }

                C.SettingsRow {
                    id: tests
                    readonly property var names: card.tiknova && Chiaki.sources.tiknova.found ? Chiaki.sources.overlayTests(card.sourceId) : []
                    visible: names.length > 0
                    title: qsTr("Try it")
                    subtitle: Chiaki.live.live ? qsTr("You are live: your viewers see it too.") : qsTr("TikNova shows it as if it had just happened.")
                    textMinimum: 200

                    C.Dropdown {
                        id: which
                        visible: tests.names.length > 1
                        Layout.preferredWidth: 170
                        Accessible.name: qsTr("What to try")
                        model: tests.names
                    }

                    C.PillButton {
                        small: true
                        iconName: "play"
                        text: tests.names.length === 1 ? tests.names[0] : qsTr("Show")
                        onClicked: {
                            card.tried();
                            Chiaki.sources.test(card.sourceId, Math.max(0, which.currentIndex));
                        }
                    }
                }

                C.SettingsRow {
                    title: qsTr("Size of the page")
                    subtitle: card.tiknova ? qsTr("As TikNova recommends it. How large it shows, you set above.")
                                           : qsTr("In pixels, as its maker recommends it for OBS. How large it shows, you set above.")
                    textMinimum: 200

                    Repeater {
                        model: ["width", "height"]

                        C.Field {
                            required property string modelData
                            Layout.preferredWidth: 78
                            Accessible.name: modelData === "width" ? qsTr("Width of the page") : qsTr("Height of the page")
                            inputMethodHints: Qt.ImhDigitsOnly
                            validator: IntValidator {
                                bottom: 1
                                top: 9999
                            }
                            text: modelData === "width" ? card.pageWidth : card.pageHeight
                            onEditingFinished: {
                                card.set(modelData, parseInt(text) || 0);
                                text = Qt.binding(() => modelData === "width" ? card.pageWidth : card.pageHeight);
                            }
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    Layout.margins: 16
                    spacing: 18

                    C.TextLink {
                        text: qsTr("Load again")
                        onClicked: {
                            card.tried();
                            Chiaki.sources.reload(card.sourceId);
                        }
                    }

                    // Which one lies over which, once there are two
                    C.TextLink {
                        visible: card.index < Chiaki.sources.count - 1
                        text: qsTr("Further to the front")
                        onClicked: Chiaki.sources.move(card.sourceId, 1)
                    }

                    C.TextLink {
                        visible: card.index > 0
                        text: qsTr("Further back")
                        onClicked: Chiaki.sources.move(card.sourceId, -1)
                    }

                    Item {
                        Layout.fillWidth: true
                    }

                    C.PillButton {
                        small: true
                        kind: "danger"
                        text: card.tiknova ? qsTr("Remove") : qsTr("Remove page")
                        onClicked: Chiaki.sources.remove(card.sourceId)
                    }
                }
            }
        }
    }
}
