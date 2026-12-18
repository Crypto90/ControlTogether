import QtQuick
import QtQuick.Shapes
import QtQuick.Controls as QQC

import org.streetpea.chiaking

import "controls" as C
import "controls/padshapes.js" as Shapes
import "controls/emotemotion.js" as EmoteMotion
import "controls/entrancemotion.js" as EntranceMotion
import "controls/pieces.js" as Pieces

// This week's look, once per look (Chiaki.scenes.weeklyNotice, docs/stream-scenes.md), and from the
// start page's "New this week" (WeekBanner.qml) at any time: a showcase of its set, all of it at once,
// as one picture over the card's whole width. The look's own picture behind, its name at the top left
// as on a poster; its controller skin large in front, in the look's light, playing by itself; its
// emotes floating round it, one after another coming alive; you with its nameplate; its entrance as a
// small screen of your arrival. Each piece only where the look has it (its skin is out on the same day
// as its look, so never shown before it), with a small word naming it. Under it a line and the
// answers. A preview shows; it never grants: nothing here is worn or sent, and a look not here is only
// the server's public picture of it. See it opens Settings › Stream scenes at the looks; a supporter
// installs it from here, or it is ready to use when it came by itself. Return answers, Escape is Not now.
C.ModalDialog {
    id: notice
    /** As LiveScenes gives it: id, name, previewUrl, accent, and the next look's hint and weekday. */
    property var look: ({})
    /** The look as the project's list has it now (installed, busy): Install becomes Ready to use. */
    readonly property var store: (Chiaki.scenes ? Chiaki.scenes.storeLooks : []).find(l => l.id === notice.look.id) || ({})
    readonly property bool supporter: !!(Chiaki.settings.supporterStatus || {}).valid
    readonly property color accent: notice.look.accent || notice.store.accent || C.Theme.focus
    readonly property color accentLight: Qt.tint(notice.accent, Qt.rgba(1, 1, 1, 0.3))
    readonly property bool here: !!notice.store.installed
    readonly property bool install: notice.supporter && !notice.here
    readonly property string lookId: notice.look ? (notice.look.id || "") : ""
    readonly property string picture: notice.look.previewUrl || notice.store.previewUrl || ""

    // ---- the look's own pieces, where it has them (as LookSetStage.qml finds them)
    // its own skin, or the one it was made for (the list's "skin": a skin out before it, a matching one)
    readonly property var skin: notice.lookId ? (Chiaki.skins ? Chiaki.skins.skins : []).find((s) => (s.family === "look" && s.look === notice.lookId)
                                                                                               || (!!notice.store.skin && s.id === notice.store.skin)) || null : null
    readonly property bool hasSkin: !!notice.skin && (notice.skin.store || "").length > 0
    readonly property string plateId: {
        if (!notice.lookId)
            return "";
        const served = Chiaki.skins ? (Chiaki.skins.servedPlates || []) : [];
        const p = served.find((x) => x.look === notice.lookId);
        // The looks server's list names it (its numbers; its pictures come as a file, Nameplate.qml)
        const own = served.find((x) => x.id === notice.lookId);
        return p ? p.id : own ? own.id : "";
    }
    // Its emote pack and entrance come as signed files (the app knows only the free pack and Pop in),
    // asked for as the window opens, shown once they are here (as LookSetStage.qml)
    readonly property var emotePack: {
        if (!notice.lookId)
            return null;
        const known = Pieces.packs(Chiaki.emotes);
        return known.find((p) => p.id !== "free" && (p.look === notice.lookId || p.id === notice.lookId)) || null;
    }
    readonly property var entrance: {
        if (!notice.lookId)
            return null;
        const known = Pieces.entrances(Chiaki.entrances);
        return known.find((e) => e.id !== "hello" && (e.look === notice.lookId || e.id === notice.lookId)) || null;
    }
    /** The controller the skin stands on: the shape chosen under Controller skins, else the one held, else the PS5's. */
    readonly property string padShape: {
        const chosen = Chiaki.skins ? (Chiaki.skins.shape || "") : "";
        if (chosen.length > 0)
            return chosen;
        const kinds = (Chiaki.controllers || []).map((c) => c.kind || 3);
        const held = kinds.indexOf(1) >= 0 ? 1 : (kinds.length ? kinds[0] : 0);
        return held ? Shapes.shapeOfKind(held) : "ds";
    }

    /** Seconds since the window opened: everything in it moves by this. */
    property real t: 0
    property var pad: null
    /**
     * Its pieces with their sounds (the speaker, off at first, never by itself): the entrance as it arrives, each
     * emote as it plays (one waiting while the entrance sounds), the emote sounds' switch kept (Your style).
     */
    property bool sound: false
    property int heardArrival: -1
    property int heardEmote: -1
    readonly property bool soundsOn: !!Chiaki.alerts && !!Chiaki.alerts.hearEmote && Chiaki.settings.coplayEmoteSounds
    onSoundChanged: {
        if (sound) {
            // from the start: the entrance arrives now, with its sound
            notice.t = 0;
            notice.heardArrival = -1;
            notice.heardEmote = -1;
        } else if (Chiaki.alerts && Chiaki.alerts.stopHearing) {
            Chiaki.alerts.stopHearing();
        }
    }
    onClosed: notice.sound = false
    onOpened: {
        notice.t = 0;
        // Its nameplate comes with the looks server's list (LiveSkins.servedPlates): asked for as the window opens,
        // which is often right at the start, before anything else asked
        if (notice.lookId && notice.plateId.length === 0 && Chiaki.skins && Chiaki.skins.refresh)
            Chiaki.skins.refresh();
        if (notice.lookId && Chiaki.emotes)
            Chiaki.emotes.want(notice.lookId);
        if (notice.lookId && Chiaki.entrances)
            Chiaki.entrances.want(notice.lookId);
    }

    /** Opens the looks: Main.qml does it. */
    signal seeIt()

    kind: "app"
    kicker: qsTr("New look this week")
    title: notice.look.name || ""
    size: "showcase"
    headShown: false
    closeButton: false
    bodyBesideBadge: false
    glowColour: Qt.rgba(notice.accent.r, notice.accent.g, notice.accent.b, 0.30)
    kickerColour: Qt.tint(notice.accent, Qt.rgba(1, 1, 1, 0.25))
    // See it; for a supporter Install, or Ready to use once it is here
    primaryText: notice.store.busy ? qsTr("Installing…") : notice.install ? qsTr("Install") : notice.supporter ? qsTr("Ready to use") : qsTr("See it")
    primaryEnabled: !notice.store.busy
    // Beside the answers, on the picture: a supporter's line, and next week's hint
    footNote: (notice.supporter ? qsTr("Included for you as a supporter.") + " " : "")
              + ((notice.look.hint || "").length > 0 ? qsTr("Next %1: “%2”").arg(notice.look.weekday || "").arg(notice.look.hint) : "")
    primaryCloses: false
    secondaryText: qsTr("Not now")
    onPrimaryChosen: {
        if (notice.install)
            Chiaki.scenes.addStoreLook(notice.look.id);
        else
            notice.seeIt();
    }

    // The clock, a frame at a time, only while the window is open (it moves all the time anyway)
    FrameAnimation {
        running: notice.visible
        onTriggered: {
            notice.t += frameTime;
            notice.pad = notice.hasSkin ? Shapes.demoPad(notice.t + 3) : null;
            if (!notice.sound || !notice.soundsOn)
                return;
            // the entrance as each of its rounds begins (the hero's arrival, every 6.4 s)
            const round = Math.floor(notice.t / 6.4);
            if (notice.entrance && round !== notice.heardArrival) {
                notice.heardArrival = round;
                Chiaki.alerts.hearEntrance(notice.entrance.id, false);
            }
            // each emote as it plays (one every 1.1 s, round the skin)
            const n = notice.emotePack ? notice.emotePack.emotes.length : 0;
            const alive = n ? Math.floor(notice.t / 1.1) % n : -1;
            if (alive !== notice.heardEmote) {
                notice.heardEmote = alive;
                if (alive >= 0)
                    Chiaki.alerts.hearEmote(notice.emotePack.id, notice.emotePack.emotes[alive].id, true);
            }
        }
        onRunningChanged: if (!running) notice.pad = null
    }

    /** A small word naming a piece, in the look's light. */
    component Callout: Text {
        textFormat: Text.PlainText
        font.pixelSize: 10
        font.weight: Font.ExtraBold
        font.letterSpacing: 1.5
        font.capitalization: Font.AllUppercase
        color: notice.accentLight
        style: Text.Raised
        styleColor: Qt.rgba(0, 0, 0, 0.5)
    }

    hero: Item {
        id: heroItem
        readonly property real w: width
        readonly property real h: height
        /** The whole card's height: the picture goes on under the line and the answers, one card. */
        readonly property real full: Math.max(heroItem.h, notice.height)
        width: notice.cardWidth
        height: Math.round(notice.cardWidth * 0.62)

        // ---- the backdrop: the look's picture over the whole card, drawn into its round corners (only
        // pictures and shapes in this hidden source: the pieces stand over it)
        Item {
            id: backdrop
            width: heroItem.w
            height: heroItem.full
            visible: false

            Rectangle {
                anchors.fill: parent
                color: Qt.darker(notice.accent, 5)
            }

            // The server's public picture of the look (never its pack), a little larger, slowly breathing
            Image {
                width: heroItem.w * 1.12
                height: Math.max(heroItem.full * 1.06, width * 9 / 16)
                x: heroItem.w - width
                y: (heroItem.full - height) / 2
                source: notice.picture
                fillMode: Image.PreserveAspectCrop
                asynchronous: true
                smooth: true
                transformOrigin: Item.Right
                scale: 1.0 + 0.03 * Math.sin(notice.t * 0.25)
            }

            // Dark from the left, where you and your arrival are, and deep dark at the top left: every
            // look's picture has its Starting soon's words there, and the showcase's own stand there
            Shape {
                anchors.fill: parent
                ShapePath {
                    strokeWidth: 0
                    strokeColor: "transparent"
                    fillGradient: LinearGradient {
                        x1: 0
                        y1: 0
                        x2: heroItem.w
                        y2: 0
                        GradientStop { position: 0; color: Qt.rgba(6 / 255, 5 / 255, 14 / 255, 0.92) }
                        GradientStop { position: 0.42; color: Qt.rgba(6 / 255, 5 / 255, 14 / 255, 0.72) }
                        GradientStop { position: 0.75; color: Qt.rgba(6 / 255, 5 / 255, 14 / 255, 0.35) }
                        GradientStop { position: 1; color: Qt.rgba(6 / 255, 5 / 255, 14 / 255, 0.2) }
                    }
                    PathRectangle { width: heroItem.w; height: heroItem.full }
                }
            }

            Shape {
                anchors.fill: parent
                ShapePath {
                    strokeWidth: 0
                    strokeColor: "transparent"
                    fillGradient: RadialGradient {
                        centerX: heroItem.w * 0.24
                        centerY: heroItem.h * 0.2
                        focalX: heroItem.w * 0.24
                        focalY: heroItem.h * 0.2
                        centerRadius: heroItem.w * 0.6
                        GradientStop { position: 0; color: Qt.rgba(6 / 255, 5 / 255, 14 / 255, 0.98) }
                        GradientStop { position: 0.75; color: Qt.rgba(6 / 255, 5 / 255, 14 / 255, 0.95) }
                        GradientStop { position: 1; color: "transparent" }
                    }
                    PathRectangle { width: heroItem.w; height: heroItem.h }
                }
            }

            // The look's light where its skin stands
            Shape {
                anchors.fill: parent
                ShapePath {
                    strokeWidth: 0
                    strokeColor: "transparent"
                    fillGradient: RadialGradient {
                        centerX: skinSpot.x
                        centerY: skinSpot.y
                        focalX: skinSpot.x
                        focalY: skinSpot.y - heroItem.h * 0.12
                        centerRadius: heroItem.w * 0.36
                        GradientStop { position: 0; color: Qt.rgba(notice.accent.r, notice.accent.g, notice.accent.b, 0.4) }
                        GradientStop { position: 0.55; color: Qt.rgba(notice.accent.r, notice.accent.g, notice.accent.b, 0.1) }
                        GradientStop { position: 1; color: "transparent" }
                    }
                    PathRectangle { width: heroItem.w; height: heroItem.h }
                }
            }

            // Dark toward the card's end, under the line and the answers
            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: heroItem.full - heroItem.h * 0.66
                gradient: Gradient {
                    GradientStop { position: 0; color: "transparent" }
                    GradientStop { position: Math.min(0.9, heroItem.h * 0.34 / Math.max(1, heroItem.full - heroItem.h * 0.66)); color: Qt.rgba(6 / 255, 5 / 255, 14 / 255, 0.6) }
                    GradientStop { position: 1; color: Qt.rgba(6 / 255, 5 / 255, 14 / 255, 0.9) }
                }
            }
        }

        ShaderEffectSource {
            id: backdropTexture
            sourceItem: backdrop
            hideSource: true
            live: true
            visible: false
        }

        Shape {
            anchors.fill: parent
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                strokeWidth: 0
                strokeColor: "transparent"
                fillItem: backdropTexture
                PathRectangle {
                    width: heroItem.w
                    height: heroItem.full
                    radius: 22
                }
            }
        }

        // The card's thin edge, over the picture
        Rectangle {
            width: heroItem.w
            height: heroItem.full
            radius: 22
            color: "transparent"
            border.width: 1
            border.color: Qt.rgba(1, 1, 1, 0.11)
        }

        // ---- its entrance: your arrival on the left, over the look's picture (and under the pieces),
        // played, held a while, gone, and again
        C.EntranceView {
            id: arrival
            anchors.fill: parent
            visible: !!notice.entrance
            readonly property real p: notice.t % 6.4
            entrance: notice.entrance ? notice.entrance.id : "hello"
            elapsed: p < 2.2 ? p : p < 5.4 ? 2.2 : Math.min(3.8, 2.2 + (p - 5.4) * 1.6)
            name: Chiaki.settings.coplayName || qsTr("You")
            picture: Chiaki.settings.coplayAvatarUrl
            accent: notice.accent
            atX: 0.245
            atY: 0.5
            unit: heroItem.h * 0.085
            art: (e, piece) => Chiaki.entrances ? Chiaki.entrances.picture(e, piece) : ""
        }

        Callout {
            visible: !!notice.entrance
            x: 24
            y: heroItem.h * 0.5 - heroItem.h * 0.085 * 1.05 - implicitHeight - 6
            text: notice.entrance ? qsTr("Entrance · %1").arg(notice.entrance.name) : ""
        }

        // ---- the words, at the top left as on a poster
        Column {
            x: 24
            y: 28
            width: heroItem.w * 0.48
            spacing: 2

            Text {
                textFormat: Text.PlainText
                font.pixelSize: 11
                font.weight: Font.ExtraBold
                font.letterSpacing: 1.6
                color: notice.accentLight
                text: notice.store.day ? qsTr("NEW THIS WEEK · %1").arg(String(notice.store.day).toUpperCase()) : qsTr("NEW THIS WEEK")
            }

            C.GradientText {
                text: notice.look.name || ""
                font.pixelSize: Math.round(heroItem.h * 0.13)
                font.weight: Font.ExtraBold
                from: "#ffffff"
                to: notice.accentLight
            }

            Text {
                width: parent.width
                wrapMode: Text.WordWrap
                textFormat: Text.PlainText
                font.pixelSize: 14
                color: Qt.rgba(1, 1, 1, 0.78)
                text: qsTr("Scenes, alerts and music, with a set to match")
            }
        }

        // ---- its controller skin, large in front, in the look's light
        Item {
            id: skinSpot
            // Where the skin's middle stands: right of the middle, a little low
            x: heroItem.w * 0.66
            y: heroItem.h * 0.56
        }

        C.SkinPad {
            id: heroSkin
            visible: notice.hasSkin
            store: notice.hasSkin ? notice.skin.store : ""
            shape: notice.padShape
            pad: notice.pad
            factor: heroItem.w * 0.4 / 807
            x: skinSpot.x - width / 2
            y: skinSpot.y - height / 2 + 4 * Math.sin(notice.t * 1.1)
            rotation: -5 + 1.5 * Math.sin(notice.t * 0.7)
        }

        Callout {
            visible: notice.hasSkin
            x: skinSpot.x - implicitWidth / 2
            y: skinSpot.y + heroSkin.height / 2 + 14
            text: notice.skin ? qsTr("Controller skin · %1").arg(notice.skin.name) : ""
        }

        // ---- its emotes, all of them, round the skin like stickers on a ring from its top left to its
        // lower right (the left is your arrival's), each a little turned, bobbing, one after another
        // playing

        Repeater {
            model: notice.emotePack ? notice.emotePack.emotes : []

            C.EmoteView {
                required property var modelData
                required property int index
                readonly property int count: notice.emotePack ? notice.emotePack.emotes.length : 1
                readonly property real angle: (222 + 173 * index / Math.max(1, count - 1)) * Math.PI / 180
                readonly property bool alive: Math.floor(notice.t / 1.1) % count === index
                size: Math.round(heroItem.w * 0.07 * (index % 2 ? 0.88 : 1.0))
                pack: notice.emotePack ? notice.emotePack.id : ""
                emote: modelData.id
                seed: index
                rotation: (index % 3 - 1) * 8
                x: skinSpot.x + heroItem.w * 0.27 * Math.cos(angle) - size / 2
                y: skinSpot.y + heroItem.h * 0.4 * Math.sin(angle) - size / 2 + 4 * Math.sin(notice.t * 1.4 + index * 1.7)
                elapsed: alive ? (notice.t % 1.1) : -1
            }
        }

        Callout {
            visible: !!notice.emotePack
            x: skinSpot.x - implicitWidth / 2
            y: skinSpot.y - heroItem.h * 0.4 - heroItem.w * 0.07 * 0.5 - implicitHeight - 6
            text: notice.emotePack ? qsTr("%1 emotes").arg(notice.emotePack.emotes.length) : ""
        }

        // ---- you, with its nameplate: your picture large in its ring, your name in its colours
        Column {
            visible: notice.plateId.length > 0
            x: 24
            y: heroItem.h - height - 22
            spacing: 8

            Callout {
                text: qsTr("Nameplate")
            }

            Row {
                spacing: 16

                Item {
                    width: Math.round(heroItem.h * 0.15)
                    height: width
                    anchors.verticalCenter: parent.verticalCenter

                    C.Avatar {
                        id: youPicture
                        anchors.fill: parent
                        source: Chiaki.settings.coplayAvatarUrl
                        name: Chiaki.settings.coplayName || "?"
                    }

                    C.Nameplate {
                        anchors.centerIn: youPicture
                        radius: youPicture.width / 2
                        plateId: notice.plateId
                        running: notice.visible
                    }
                }

                C.NameText {
                    anchors.verticalCenter: parent.verticalCenter
                    text: Chiaki.settings.coplayName || qsTr("You")
                    plateId: notice.plateId
                    pixelSize: Math.round(heroItem.h * 0.06)
                    weight: Font.ExtraBold
                    maxWidth: heroItem.w * 0.25
                }
            }
        }

        // Its sound, off at first: on, the entrance and the emotes play with theirs (beside the ×)
        QQC.AbstractButton {
            id: heroSound
            visible: !!notice.entrance || !!notice.emotePack
            x: heroClose.x - width - 8
            y: 14
            width: 34
            height: 34
            hoverEnabled: true
            enabled: notice.soundsOn
            checkable: true
            checked: notice.sound
            Accessible.role: Accessible.CheckBox
            Accessible.name: qsTr("Sound of the entrance and the emotes")
            QQC.ToolTip.visible: hovered
            QQC.ToolTip.delay: 400
            QQC.ToolTip.text: !notice.soundsOn ? qsTr("Emote sounds are off: Settings › Your style")
                              : notice.sound ? qsTr("Sound off") : qsTr("Hear the entrance and the emotes")
            onToggled: notice.sound = checked

            background: Rectangle {
                radius: 17
                color: notice.sound ? Qt.rgba(notice.accent.r, notice.accent.g, notice.accent.b, heroSound.hovered ? 0.7 : 0.55)
                                    : Qt.rgba(0, 0, 0, heroSound.hovered ? 0.55 : 0.38)
                border.width: 1
                border.color: Qt.rgba(1, 1, 1, 0.18)
            }

            contentItem: C.Icon {
                iconName: notice.sound ? "speaker" : "speaker-off"
                size: 15
                color: "#ffffff"
                opacity: heroSound.enabled ? 1 : 0.5
            }
        }

        // Its own ×, over the picture
        QQC.AbstractButton {
            id: heroClose
            x: parent.width - width - 16
            y: 14
            width: 34
            height: 34
            hoverEnabled: true
            Accessible.name: qsTr("Close")
            onClicked: notice.choose("close")

            background: Rectangle {
                radius: 17
                color: Qt.rgba(0, 0, 0, heroClose.hovered ? 0.55 : 0.38)
                border.width: 1
                border.color: Qt.rgba(1, 1, 1, 0.18)
            }

            contentItem: C.Icon {
                iconName: "close"
                size: 14
                color: "#ffffff"
            }
        }
    }
}
