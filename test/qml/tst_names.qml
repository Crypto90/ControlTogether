// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Words of other people (a player's name, a console's, a window's title) are drawn letter by letter, never read as
// markup: in the app's own controls, over the game picture, in the viewer queue's window.
// scripts/qmlcheck/plaintext.py finds a Text that does not say so; this looks at what is really drawn, also by
// Qt's own controls. The app's module is the README pictures' stand-in.
//
//   QT_QPA_PLATFORM=offscreen qmltestrunner -import scripts/appshot/qml -input test/qml/tst_names.qml

import QtQuick
import QtTest
import org.streetpea.chiaking
import "../../gui/src/qml" as App
import "../../gui/src/qml/controls" as C
import "../../gui/src/qml/ControlTogetherStyle" as Style

Item {
    id: root
    width: 1280
    height: 720

    readonly property string name: "<b>Nova</b> &amp; Leo"

    Column {
        id: controls
        C.PillButton { text: root.name }
        C.MenuEntry { text: root.name; detail: root.name }
        C.RadioButton { text: root.name }
        C.ChipToggle { text: root.name }
        C.Badge { text: root.name }
        C.Avatar { name: root.name }
        C.NameText { text: root.name }
        C.GradientText { text: root.name }
        C.SectionLabel { text: root.name }
        C.TextLink { text: root.name }
        C.SettingRow { width: 900; title: root.name; description: root.name; hint: root.name }
        C.Dropdown { model: [root.name]; Component.onCompleted: popup.open() }
        Item {
            id: tipped
            width: 10
            height: 10
            Style.ToolTip { text: root.name; visible: true }
        }
    }

    C.Toast { Component.onCompleted: show(root.name, root.name) }

    Item {
        id: view
        anchors.fill: parent
        readonly property rect videoRect: Qt.rect(0, 0, width, height)
    }

    App.StreamHud {
        id: hud
        anchors.fill: parent
        view: view
    }
    App.ViewerQueueWindow {
        id: queue
        view: view
    }

    TestCase {
        name: "Names"
        when: windowShown

        /** Every text drawn in the window that holds the name, each with how it is read. */
        function texts(item, found) {
            if (item.text !== undefined && item.textFormat !== undefined && String(item.text).indexOf("<b>") >= 0)
                found.push(item);
            for (let i = 0; i < item.children.length; ++i)
                texts(item.children[i], found);
            return found;
        }
        function windowOf(item) {
            while (item.parent)
                item = item.parent;
            return item;
        }

        function check(item, least) {
            tryVerify(function() { return texts(item, []).length >= least; }, 2000, least + " texts with the name");
            for (const text of texts(item, []))
                compare(text.textFormat, Text.PlainText, String(text) + " in " + String(text.parent && text.parent.parent));
        }

        function test_controls() {
            check(windowOf(controls), 18);
        }

        // Before anybody is let in: somebody who asks to join, somebody who gets in line
        function test_strangers() {
            Chiaki.session = Chiaki.demoSession;
            Chiaki.session.coplayKnock(root.name, 0);
            Chiaki.session.coplayKnock(root.name, 3);
            check(hud, 2);
            verify(texts(hud, []).some((t) => String(t.text).startsWith(root.name + " and 3 more want to join")));
            Chiaki.session.coplayQueue = { on: true, line: [{ id: "a", name: root.name }], playing: [{ id: "b", name: root.name }] };
            check(queue.contentItem, 2);
        }

        function test_players() {
            Chiaki.session = Chiaki.demoSession;
            Chiaki.session.coplayPlayers = Chiaki.players.map((p) => Object.assign({}, p, { name: root.name }));
            check(hud, Chiaki.players.length + 1);
        }
    }
}
