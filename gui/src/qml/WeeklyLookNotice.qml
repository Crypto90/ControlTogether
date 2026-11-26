import QtQuick
import QtQuick.Effects

import org.streetpea.chiaking

import "controls" as C

// This week's look, once per look (Chiaki.scenes.weeklyNotice, docs/stream-scenes.md): its
// picture, its name and a line, in the main window and never during a session (Main.qml says
// when), in the look's own light. See it opens Settings › Stream scenes at the looks; a
// supporter installs it from here, or it is ready to use when it came by itself. Return
// answers, Escape is Not now.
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

    // Its picture, as the list shows it, with round corners
    Rectangle {
        width: parent ? parent.width : 452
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

    C.ModalText {
        text: (notice.supporter ? qsTr("Included for you as a supporter.") : qsTr("Scenes, alerts and music of its own for your stream."))
              + ((notice.look.hint || "").length > 0 ? " " + qsTr("Next %1: “%2”").arg(notice.look.weekday || "").arg(notice.look.hint) : "")
    }
}
