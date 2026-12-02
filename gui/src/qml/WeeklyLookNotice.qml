import QtQuick
import QtQuick.Effects

import org.streetpea.chiaking

import "controls" as C
import "controls/padshapes.js" as Shapes

// This week's look, once per look (Chiaki.scenes.weeklyNotice, docs/stream-scenes.md): its
// picture, its name and a line, in the main window and never during a session (Main.qml says
// when), in the look's own light, with the look's own controller skin standing in front of the
// picture (out on the same day as its look, so never shown before it). See it opens Settings ›
// Stream scenes at the looks; a supporter installs it from here, or it is ready to use when it
// came by itself. Return answers, Escape is Not now.
C.ModalDialog {
    id: notice
    /** As LiveScenes gives it: id, name, previewUrl, accent, and the next look's hint and weekday. */
    property var look: ({})
    /** The look as the project's list has it now (installed, busy): Install becomes Ready to use. */
    readonly property var store: (Chiaki.scenes ? Chiaki.scenes.storeLooks : []).find(l => l.id === notice.look.id) || ({})
    readonly property bool supporter: !!(Chiaki.settings.supporterStatus || {}).valid
    readonly property color accent: notice.look.accent || notice.store.accent || C.Theme.focus
    readonly property bool here: !!notice.store.installed
    readonly property bool install: notice.supporter && !notice.here
    /** The look's own controller skin (the skins' list: family "look", look = its id), or null. */
    readonly property var skin: (Chiaki.skins ? Chiaki.skins.skins : []).find(s => s.family === "look" && s.look === notice.look.id) || null
    readonly property bool hasSkin: !!notice.skin && (notice.skin.store || "").length > 0
    /** The controller it stands on: the shape chosen under Controller skins, else the one held (a DualSense
        first), else the PS5's, as the skins page draws it. */
    readonly property string padShape: {
        const chosen = Chiaki.skins ? (Chiaki.skins.shape || "") : "";
        if (chosen.length > 0)
            return chosen;
        const kinds = (Chiaki.controllers || []).map((c) => c.kind || 3);
        const held = kinds.indexOf(1) >= 0 ? 1 : (kinds.length ? kinds[0] : 0);
        return held ? Shapes.shapeOfKind(held) : "ds";
    }
    /** The skin plays by itself, as Demo does on the skins page. */
    property var pad: null
    /** Opens the looks: Main.qml does it. */
    signal seeIt()

    kind: "app"
    kicker: qsTr("New look this week")
    title: notice.look.name || ""
    size: "medium"
    bodyBesideBadge: false
    glowColour: Qt.rgba(notice.accent.r, notice.accent.g, notice.accent.b, 0.30)
    kickerColour: Qt.tint(notice.accent, Qt.rgba(1, 1, 1, 0.25))
    // See it; for a supporter Install, or Ready to use once it is here
    primaryText: notice.store.busy ? qsTr("Installing…") : notice.install ? qsTr("Install") : notice.supporter ? qsTr("Ready to use") : qsTr("See it")
    primaryEnabled: !notice.store.busy
    primaryCloses: false
    secondaryText: qsTr("Not now")
    onPrimaryChosen: {
        if (notice.install)
            Chiaki.scenes.addStoreLook(notice.look.id);
        else
            notice.seeIt();
    }

    Timer {
        interval: 33
        repeat: true
        running: notice.visible && skinPad.visible
        onTriggered: notice.pad = Shapes.demoPad(Date.now() / 1000)
    }

    // Its picture, as the list shows it, with round corners, and its controller skin in front of it,
    // standing on the picture's lower edge
    Item {
        readonly property bool skinShown: skinPad.visible
        width: parent ? parent.width : 452
        height: picture.height + (skinShown ? Math.round(skinPad.height * 0.38) : 0)

        Rectangle {
            id: picture
            width: parent.width
            height: Math.round(width * 0.5)
            color: notice.accent
            layer.enabled: true
            layer.effect: MultiEffect {
                maskEnabled: true
                maskSource: thumbMask
                maskThresholdMin: 0.5
                maskSpreadAtMin: 1.0
            }

            Image {
                anchors.fill: parent
                visible: status === Image.Ready
                source: notice.look.previewUrl || ""
                fillMode: Image.PreserveAspectCrop
                asynchronous: true
            }

            Rectangle {
                id: thumbMask
                anchors.fill: parent
                radius: 14
                visible: false
                layer.enabled: true
            }
        }

        C.SkinPad {
            id: skinPad
            visible: notice.hasSkin && ready
            anchors.right: parent.right
            anchors.rightMargin: 16
            anchors.bottom: parent.bottom
            store: notice.hasSkin ? notice.skin.store : ""
            shape: notice.padShape
            pad: notice.pad
            factor: 0.25
            layer.enabled: true
            layer.effect: MultiEffect {
                shadowEnabled: true
                shadowColor: Qt.rgba(0.02, 0.01, 0.08, 0.85)
                shadowBlur: 0.9
                shadowVerticalOffset: 8
            }
        }
    }

    C.ModalText {
        text: (notice.supporter
               ? (notice.hasSkin ? qsTr("Included for you as a supporter, with its controller skin “%1”.").arg(notice.skin.name)
                                 : qsTr("Included for you as a supporter."))
               : (notice.hasSkin ? qsTr("Scenes, alerts and music of its own for your stream, and a controller skin of its own: “%1”.").arg(notice.skin.name)
                                 : qsTr("Scenes, alerts and music of its own for your stream.")))
              + ((notice.look.hint || "").length > 0 ? " " + qsTr("Next %1: “%2”").arg(notice.look.weekday || "").arg(notice.look.hint) : "")
    }
}
