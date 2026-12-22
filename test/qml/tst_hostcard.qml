// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The Host page (gui/src/qml/HostDialog.qml) and capture cards: a card that is not plugged in is named and stays the
// one chosen, and no other device, the webcam for one, is ever shared in its place or because it is the first. With
// the stand-ins of scripts/appshot for the app's own objects.
//
//   QT_QPA_PLATFORM=offscreen qmltestrunner -import scripts/appshot/qml -input test/qml/tst_hostcard.qml

import QtQuick
import QtTest

import org.streetpea.chiaking

Item {
    id: stage
    width: 1280
    height: 1000

    readonly property var webcam: ({ kind: "device", handle: "7", token: "aa", title: "Integrated Camera", width: 1280, height: 720 })
    readonly property var card: ({ kind: "device", handle: "8", token: "bb", title: "Cam Link 4K", width: 3840, height: 2160 })
    /** The same card in another port. */
    readonly property var cardMoved: ({ kind: "device", handle: "9", token: "cc", title: "Cam Link 4K", width: 3840, height: 2160 })
    readonly property var screen: ({ kind: "screen", handle: "1", title: "Main screen", width: 2560, height: 1440 })

    Loader {
        id: app
        anchors.fill: parent
        active: false
        source: "../../gui/src/qml/Main.qml"
    }

    TestCase {
        name: "HostCard"
        when: windowShown

        readonly property var main: app.item

        function all(from, wanted, found = []) {
            if (from && wanted(from))
                found.push(from);
            const kids = from ? from.children || [] : [];
            for (let i = 0; i < kids.length; ++i)
                all(kids[i], wanted, found);
            return found;
        }

        /** The Host page with these devices plugged in. */
        function host(devices) {
            Chiaki.cards = devices;
            const stack = all(main, (o) => o.depth !== undefined && o.currentItem !== undefined)[0];
            main.showHostDialog();
            tryVerify(() => !stack.busy && stack.currentItem.hostPage === true);
            return stack.currentItem;
        }

        function said(page, words) {
            return all(page, (o) => o.visible && typeof o.text === "string" && o.text.indexOf(words) >= 0).length > 0;
        }

        function dropdown(page) {
            return all(page, (o) => o.displayText !== undefined && o.model !== undefined && o.visible && o.Accessible.name === "Capture card")[0];
        }

        function init() {
            app.active = true;
            tryVerify(() => !!main);
            Chiaki.settings.coplayCard = true;
            Chiaki.settings.coplayCardTarget = stage.card;
            Chiaki.lastTarget = null;
        }

        function cleanup() {
            app.active = false;
        }

        function test_card_there() {
            const page = host([stage.webcam, stage.card]);
            compare(page.chosen.gc, false, "a console");
            compare(dropdown(page).displayText, "Cam Link 4K");
            verify(!said(page, "not plugged in"));
            page.accepted();
            compare(Chiaki.settings.coplayCardTarget.token, "bb");
        }

        function test_card_in_another_port() {
            const page = host([stage.webcam, stage.cardMoved]);
            compare(dropdown(page).displayText, "Cam Link 4K");
            page.accepted();
            compare(Chiaki.settings.coplayCardTarget.token, "cc");
        }

        function test_card_not_there() {
            const page = host([stage.webcam]);
            compare(dropdown(page).currentIndex, -1);
            compare(dropdown(page).displayText, "Choose a capture card");
            verify(said(page, "“Cam Link 4K” is not plugged in"));
            page.accepted();
            compare(Chiaki.settings.coplayCardTarget.token, "bb", "it stays the one chosen");
            // Another one only when the player says so
            dropdown(page).activated(0);
            compare(dropdown(page).displayText, "Integrated Camera");
            verify(!said(page, "not plugged in"));
            page.accepted();
            compare(Chiaki.settings.coplayCardTarget.token, "aa");
        }

        function test_no_device_at_all() {
            const page = host([]);
            verify(said(page, "“Cam Link 4K” is not plugged in"));
            page.accepted();
            compare(Chiaki.settings.coplayCardTarget.token, "bb");
        }

        function test_none_chosen_yet() {
            Chiaki.settings.coplayCardTarget = ({});
            const page = host([stage.webcam]);
            compare(dropdown(page).displayText, "Choose a capture card");
            verify(said(page, "Choose your capture card."));
            page.accepted();
            compare(Object.keys(Chiaki.settings.coplayCardTarget).length, 0);
        }

        function test_this_computer() {
            // Shared last time through This computer: the same, wherever it is plugged in
            Chiaki.lastTarget = stage.card;
            const page = host([stage.screen, stage.webcam, stage.cardMoved]);
            page.picked = "pc";
            compare(page.pcTarget.token, "cc");
            // Gone: named, nothing in its place, and Start waits for a choice
            Chiaki.cards = [stage.screen, stage.webcam];
            page.refreshPc();
            compare(page.pcTarget, null);
            compare(page.buttonEnabled, false);
            verify(said(page, "“Cam Link 4K” is not plugged in"));
            page.refreshPc();
            compare(page.pcTarget, null, "also when looked at again");
            page.pcTarget = stage.screen;
            compare(page.buttonEnabled, true);
            verify(!said(page, "not plugged in"));
        }

        function test_this_computer_never_the_first_device() {
            Chiaki.lastTarget = ({});
            const page = host([stage.webcam]);
            page.picked = "pc";
            compare(page.pcTarget, null);
            Chiaki.cards = [stage.webcam, stage.screen];
            page.refreshPc();
            compare(page.pcTarget.kind, "screen");
        }
    }
}
