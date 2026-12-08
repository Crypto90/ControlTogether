// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// This computer's Sound, on the Host page and in the room panel while playing (PlayTogetherBar's
// Sharing): with what is shared (a window: its program alone; a screen: everything but this app),
// everything on this computer, one program (those that can be heard alone, as the room's music
// lists them), or none. Settings keeps it (coplayPcSound); a program is found again by its file.

import QtQuick
import QtQuick.Layouts

import org.streetpea.chiaking

import "controls" as C

ColumnLayout {
    id: choice

    /** The choice as Settings keeps it: {} with what is shared, {kind: "screen"}, a program, {kind: "none"}. */
    property var from: ({})
    /** A window is shared: "with what is shared" is its program alone. */
    property bool window: false
    /** Why no program can be heard alone here (an old Windows, no PipeWire): then only the three others. */
    readonly property string unsupported: Chiaki.pcSoundUnsupported()
    property var programs: []

    signal chosen(var from)

    spacing: 6

    function refresh() {
        programs = unsupported.length > 0 ? [] : Chiaki.pcSoundPrograms();
    }

    function nameOf(p) {
        const n = p.kind === "program" ? (p.title || "") : (p.app || "").replace(/\.exe$/i, "");
        return n.length > 0 ? n : (p.title || "");
    }

    function sameProgram(a, b) {
        return !!a && !!b && !!a.app && !!b.app && a.app.toLowerCase() === b.app.toLowerCase();
    }

    readonly property bool programChosen: !!from && (from.kind === "window" || from.kind === "program")
    readonly property var entries: {
        const list = [
            { label: window ? qsTr("The window's own program") : qsTr("With what you share"), from: {} },
            { label: qsTr("Everything on this computer"), from: { kind: "screen" } }
        ];
        const seen = {};
        for (const p of programs) {
            const key = (p.app || p.title || "").toLowerCase();
            if (seen[key])
                continue;
            seen[key] = true;
            list.push({ label: nameOf(p), from: p });
        }
        // A program chosen before that does not run now stays in the list
        if (programChosen && !programs.some((p) => sameProgram(p, from)))
            list.push({ label: qsTr("%1 (not running now)").arg(nameOf(from)), from: from });
        list.push({ label: qsTr("No sound"), from: { kind: "none" } });
        return list;
    }

    function indexOfFrom() {
        const k = (from && from.kind) || "";
        for (let i = 0; i < entries.length; i++) {
            const f = entries[i].from;
            const fk = f.kind || "";
            if (fk === k && (k === "" || k === "screen" || k === "none"))
                return i;
            if ((fk === "window" || fk === "program") && programChosen && sameProgram(f, from))
                return i;
        }
        return 0;
    }

    Component.onCompleted: refresh()
    onVisibleChanged: if (visible) refresh()

    RowLayout {
        Layout.fillWidth: true
        spacing: 8

        C.Dropdown {
            Layout.fillWidth: true
            Accessible.name: qsTr("Sound")
            model: choice.entries.map((e) => e.label)
            currentIndex: choice.indexOfFrom()
            onActivated: (index) => choice.chosen(choice.entries[index].from)
        }

        // The programs that play sound come and go
        C.PillButton {
            visible: choice.unsupported.length === 0
            kind: "ghost"
            text: qsTr("Refresh")
            onClicked: choice.refresh()
        }
    }

    Text {
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        font.pixelSize: 12
        color: C.Theme.textDim
        readonly property string k: (choice.from && choice.from.kind) || ""
        text: (k === "none" ? qsTr("Your friends hear no sound of this computer, only the voice chat.")
               : k === "screen" ? qsTr("Everything this computer plays, except this app's own sounds and voices.")
               : choice.programChosen ? qsTr("Only this program's sound, whatever window or screen is shared.")
               : choice.window ? qsTr("Only the sound of the window's program. Choose another if the game plays its sound from a launcher or another program.")
               : qsTr("A window: its program's sound alone. A screen: everything except this app's own sounds."))
    }
}
