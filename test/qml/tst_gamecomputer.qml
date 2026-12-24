// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Pairing a game computer, on both sides: its own Settings › Game computer (gui/src/qml/settings/GameComputerPage.qml)
// shows a PIN at one press and says what came of it, and the other computer's dialog (GameComputerPairDialog.qml)
// says why there is none. With the stand-ins of scripts/appshot for the app's own objects.
//
//   QT_QPA_PLATFORM=offscreen qmltestrunner -import scripts/appshot/qml -input test/qml/tst_gamecomputer.qml

import QtQuick
import QtTest

import org.streetpea.chiaking

Item {
    id: stage
    width: 1280
    height: 1600

    // The dialog's surroundings in the app (Main.qml)
    property int pops: 0
    readonly property var stack: ({ pop: () => stage.pops++ })

    QtObject {
        id: computer
        property bool available: true
        property bool busy: false
        property bool known: true
        property bool enabled: true
        property bool answering: false
        property bool answerSearches: false
        property string message: ""
        property string system: "linux"
        property string installCommand: "curl"
        property var status: ({ runs: true, installed: true, name: "Living room", apps: [] })
        property string pinText: ""
        property bool pinUp: false
        property int asked: 0
        function refresh() { }
        function showPin() { asked++; pinText = "PIN for pairing:  1234 5678"; pinUp = true; }
    }

    Loader {
        id: page
        width: 900
        height: stage.height
        active: false
        source: "../../gui/src/qml/settings/GameComputerPage.qml"
    }

    Loader {
        id: dialog
        anchors.fill: parent
        active: false
        Component.onCompleted: setSource("../../gui/src/qml/GameComputerPairDialog.qml", { gcId: "a1", gcName: "Living room" })
    }

    TestCase {
        name: "GameComputer"
        when: windowShown

        function all(from, wanted, found = []) {
            if (from && wanted(from))
                found.push(from);
            const kids = from ? from.children || [] : [];
            for (let i = 0; i < kids.length; ++i)
                all(kids[i], wanted, found);
            return found;
        }

        function says(from, words) {
            return all(from, (o) => o.visible && typeof o.text === "string" && o.text.indexOf(words) >= 0).length > 0;
        }

        function button(from, text) {
            return all(from, (o) => o.visible && o.text === text && typeof o.clicked === "function")[0];
        }

        function test_a_pin_at_this_computer() {
            Chiaki.thisComputer = computer;
            page.active = true;
            tryVerify(() => page.item !== null);
            const show = button(page.item, "Show a PIN");
            verify(show && show.enabled);
            verify(!says(page.item, "1234 5678"));
            show.forceActiveFocus(Qt.TabFocusReason);
            keyClick(Qt.Key_Return);
            compare(computer.asked, 1);
            verify(says(page.item, "1234 5678"));
            // One is up: the button does nothing more, and keeps the focus for the way on with the keys or a controller
            verify(show.activeFocus);
            keyClick(Qt.Key_Return);
            compare(computer.asked, 1);
            // Used: it says by whom, and there can be another one
            computer.pinText = "Paired with \"MacBook\".";
            computer.pinUp = false;
            verify(says(page.item, "Paired with \"MacBook\"."));
            keyClick(Qt.Key_Return);
            compare(computer.asked, 2);
            // No game computer (any more): nothing to pair with
            computer.enabled = false;
            verify(!show.visible);
            page.active = false;
        }

        function test_the_dialog_says_why_there_is_no_pin() {
            dialog.active = true;
            tryVerify(() => dialog.item !== null);
            const wait = "Too many tries to pair with Living room went wrong. It shows a new PIN in 5 minutes.";
            Chiaki.gameComputerPairFailed("b2", wait);
            verify(!says(dialog.item, wait));
            Chiaki.gameComputerPairFailed("a1", wait);
            verify(says(dialog.item, wait));
            // A PIN is up again (asked for at the computer itself): the note goes
            Chiaki.gameComputerPinShown("a1", "Living room", true, 300);
            verify(!says(dialog.item, wait));
            Chiaki.gameComputerPaired("a1", "Living room");
            compare(stage.pops, 1);
            dialog.active = false;
        }
    }
}
