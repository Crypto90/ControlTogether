import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as QQC

import org.streetpea.chiaking

import "../controls" as C
import "../scenes" as Scenes

// Browser sources: web pages in the live stream, as in OBS (Chiaki.sources, gui/include/websources.h,
// docs/live-streaming.md). Where they lie on the wide and the upright picture, TikNova's overlays from a list, and
// any other page by its address. In a session too, from the stream menu: what is changed there, viewers see at once.
C.SettingsPage {
    id: page
    title: qsTr("Browser sources")
    description: qsTr("Put web pages into your stream, as in OBS but without it: alerts, goals, chat, games. On the wide picture, the upright one or both, with their sound.")

    /** While a game is running (StreamSettingsWindow). */
    property bool inSession: false
    /** The page whose card is open and whose frame is chosen, by its id. */
    property string chosen: ""
    property bool allOverlays: false
    property bool adding: false
    property string addNote: ""

    readonly property var sources: Chiaki.sources
    readonly property var nova: sources.tiknova
    /** With OpenGL nothing can be drawn into the stream (StreamView's live overlay). */
    readonly property bool openGl: Chiaki.window.runtimeRendererBackend === 1
    readonly property bool realWide: inSession && !openGl && ((Chiaki.live.live && Chiaki.live.wide) || Chiaki.live.previewWide)
    readonly property bool realUpright: inSession && !openGl && ((Chiaki.live.live && Chiaki.live.upright) || Chiaki.live.previewUpright)
    readonly property var favourites: ["alerts", "goals", "chat", "titan"]
    /** TikNova's overlays that are not in the list yet: the usual ones, or all. */
    readonly property var offered: {
        const free = (nova.overlays || []).filter((o) => o.source === "");
        if (!allOverlays)
            return free.filter((o) => favourites.indexOf(o.id) >= 0);
        // Its groups one after the other, in the order TikNova has them
        const groups = [];
        for (const o of nova.overlays) {
            if (groups.indexOf(o.group) < 0)
                groups.push(o.group);
        }
        return groups.reduce((all, g) => all.concat(free.filter((o) => o.group === g)), []);
    }

    function aboutOverlay(id) {
        const o = (nova.overlays || []).find((x) => x.id === id);
        return o ? o.line : "";
    }

    function choose(id, open) {
        chosen = open ? id : "";
    }

    function addPage(address) {
        const id = sources.add(address);
        if (id.length === 0) {
            addNote = qsTr("That is not the address of a web page.");
            return;
        }
        addNote = "";
        adding = false;
        chosen = id;
    }

    function openPage(key, rowTitle, byKeys) {
        for (let p = page.parent; p; p = p.parent) {
            if (typeof p.openPage === "function") {
                p.openPage(key, rowTitle, byKeys);
                return;
            }
        }
    }

    // The settings hold all their pages at once: TikNova is looked for while this one is seen
    Binding {
        target: Chiaki.sources
        property: "looking"
        value: true
        when: page.visible
    }

    // The pages run here too while the stream does not show them: silent, except for a while after something is tried
    Scenes.WebPages {
        id: own
        parent: page
        real: false
        wide: page.visible && !page.realWide
        upright: page.visible && !page.realUpright
        screen: page.visible && !page.realWide
        aloud: aloudTimer.running
    }

    Timer {
        id: aloudTimer
        interval: 20000
    }

    C.SettingsGroup {
        visible: page.openGl || page.sources.engine.length === 0

        C.SettingsRow {
            title: page.openGl ? qsTr("Not with OpenGL") : qsTr("Not in this version of the app")
            subtitle: page.openGl ? qsTr("Web pages in the stream need the Vulkan renderer (Picture → Rendering).")
                                  : qsTr("This build of ControlTogether has nothing that can draw web pages.")
            textMinimum: 200

            C.PillButton {
                visible: page.openGl && !page.inSession
                small: true
                text: qsTr("Picture")
                onClicked: page.openPage("picture", qsTr("Renderer"), false)
            }
        }
    }

    C.SettingsGroup {
        visible: page.sources.engineFixesUntil.length > 0

        C.SettingsRow {
            title: qsTr("Only pages you trust")
            subtitle: qsTr("This version of the app draws web pages with an engine that has security fixes up to about %1. Add only pages you know.").arg(page.sources.engineFixesUntil)
            textMinimum: 200
        }
    }

    // ------------------------------------------------ where they are

    ColumnLayout {
        Layout.fillWidth: true
        spacing: 10

        // Both equally high, 16:9 and 9:16 side by side
        Item {
            id: pictures
            Layout.fillWidth: true
            implicitHeight: 24 + high
            readonly property int gap: 22
            readonly property real high: Math.round(Math.min(420, Math.max(120, (width - gap) / (16 / 9 + 9 / 16))))

            Repeater {
                model: ["wide", "upright"]

                Item {
                    id: half
                    required property string modelData
                    readonly property bool up: modelData === "upright"
                    readonly property bool real: up ? page.realUpright : page.realWide
                    readonly property bool onAir: real && Chiaki.live.live
                    x: up ? Math.floor(pictures.high * 16 / 9) + pictures.gap : 0
                    width: Math.floor(pictures.high * (up ? 9 / 16 : 16 / 9))
                    height: pictures.implicitHeight

                    Text {
                        text: half.onAir ? (half.up ? qsTr("Upright · live") : qsTr("Wide · live")) : half.up ? qsTr("Upright") : qsTr("Wide")
                        color: half.onAir ? C.Theme.good : C.Theme.text
                        font.pixelSize: 14
                        font.weight: Font.ExtraBold
                    }

                    SourcePicture {
                        y: 24
                        width: parent.width
                        height: implicitHeight
                        picture: half.modelData
                        real: half.real
                        pages: own
                        chosen: page.chosen
                        onPicked: (id) => page.choose(id, true)
                    }
                }
            }
        }

        Text {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            color: C.Theme.textDim
            font.pixelSize: 13
            text: page.sources.count === 0 ? qsTr("Nothing on them yet. Add a page below, then drag it to its place.")
                : Chiaki.live.live ? qsTr("Drag a page to its place, pull a corner to size it. You are live: your viewers see it at once.")
                                   : qsTr("Drag a page to its place, pull a corner to size it. A page on both pictures has a place on each.")
        }
    }

    // ------------------------------------------------ TikNova

    C.SettingsGroup {
        title: qsTr("TikNova")
        note: page.nova.found ? qsTr("Runs on this computer. Tick what you want in your stream: nothing to copy.")
                              : qsTr("Alerts, goals, chat and games for TikTok LIVE.")
        card: false

        Repeater {
            model: page.sources

            SourceCard {
                visible: kind === "tiknova"
                about: page.aboutOverlay(overlay)
                open: visible && page.chosen === sourceId
                onOpenRequested: (open) => page.choose(sourceId, open)
                onTried: aloudTimer.restart()
            }
        }

        Repeater {
            model: page.nova.found ? page.offered : []

            Rectangle {
                id: offer
                required property var modelData
                required property int index
                readonly property bool isSettingRow: true
                readonly property string title: modelData.name
                readonly property string subtitle: modelData.line
                readonly property string keywords: "tiknova tiktok"
                readonly property bool firstOfGroup: page.allOverlays && (index === 0 || page.offered[index - 1].group !== modelData.group)

                Layout.fillWidth: true
                Layout.topMargin: firstOfGroup ? 22 : 0
                implicitHeight: 64
                radius: 18
                color: C.Theme.card
                border.width: 1
                border.color: C.Theme.line

                Text {
                    visible: offer.firstOfGroup
                    x: 2
                    y: -22
                    text: offer.modelData.group
                    textFormat: Text.PlainText
                    color: C.Theme.textDim
                    font.pixelSize: 12
                    font.weight: Font.Bold
                }

                Column {
                    x: 18
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - 36 - tickIt.width - 14
                    spacing: 2

                    Text {
                        width: parent.width
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                        text: offer.modelData.name
                        color: C.Theme.text
                        font.pixelSize: 15
                        font.weight: Font.ExtraBold
                    }

                    Text {
                        width: parent.width
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                        text: offer.modelData.line
                        color: C.Theme.textDim
                        font.pixelSize: 13
                    }
                }

                C.Toggle {
                    id: tickIt
                    anchors.right: parent.right
                    anchors.rightMargin: 18
                    anchors.verticalCenter: parent.verticalCenter
                    Accessible.name: qsTr("%1 in your stream").arg(offer.modelData.name)
                    checked: false
                    onToggled: page.sources.tick(offer.modelData.id, true)
                }
            }
        }

        Text {
            visible: !page.nova.found
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            color: C.Theme.textSoft
            font.pixelSize: 14
            text: qsTr("A free program of its own, from the makers of ControlTogether. Start it on this computer and its overlays are listed here by themselves.")
        }

        RowLayout {
            spacing: 14

            C.PillButton {
                visible: page.nova.found && (page.nova.overlays || []).length > page.favourites.length
                text: page.allOverlays ? qsTr("Fewer") : qsTr("All %1 overlays").arg((page.nova.overlays || []).length)
                iconName: page.allOverlays ? "minus" : "plus"
                onClicked: page.allOverlays = !page.allOverlays
            }

            C.TextLink {
                text: page.nova.found ? qsTr("Open TikNova") : qsTr("Get TikNova")
                iconName: "external"
                onClicked: page.sources.openTiknova()
            }
        }
    }

    // ------------------------------------------------ any page

    C.SettingsGroup {
        title: qsTr("Your pages")
        note: qsTr("Any overlay with an address of its own, such as those of StreamElements.")
        card: false

        Repeater {
            model: page.sources

            SourceCard {
                visible: kind === "page"
                open: visible && page.chosen === sourceId
                onOpenRequested: (open) => page.choose(sourceId, open)
                onTried: aloudTimer.restart()
            }
        }

        Rectangle {
            visible: page.adding
            Layout.fillWidth: true
            implicitHeight: addRow.implicitHeight
            radius: 18
            color: C.Theme.card
            border.width: 1
            border.color: Qt.rgba(167 / 255, 123 / 255, 1, 0.55)

            C.SettingsRow {
                id: addRow
                width: parent.width
                title: qsTr("Address of the page")
                subtitle: page.addNote.length > 0 ? page.addNote : qsTr("As you would give it to OBS as a browser source.")
                textMinimum: 200

                C.Field {
                    id: newAddress
                    Layout.preferredWidth: 300
                    Accessible.name: qsTr("Address of the page")
                    echoMode: Chiaki.settings.streamerMode && !activeFocus ? TextInput.Password : TextInput.Normal
                    hint: "https://"
                    onAccepted: {
                        page.addPage(text);
                        if (!page.adding)
                            text = "";
                    }
                }

                C.PillButton {
                    small: true
                    iconName: "copy"
                    text: qsTr("Paste")
                    onClicked: page.addPage(copied.take())
                }

                C.PillButton {
                    small: true
                    kind: "primary"
                    enabled: newAddress.text.trim().length > 0
                    text: qsTr("Add")
                    onClicked: {
                        page.addPage(newAddress.text);
                        if (!page.adding)
                            newAddress.text = "";
                    }
                }
            }
        }

        C.PillButton {
            iconName: page.adding ? "close" : "plus"
            text: page.adding ? qsTr("Cancel") : qsTr("Add a page")
            onClicked: {
                page.adding = !page.adding;
                page.addNote = "";
                newAddress.text = "";
                if (page.adding)
                    newAddress.forceActiveFocus(Qt.TabFocusReason);
            }
        }
    }

    SourcePaste {
        id: copied
    }
}
