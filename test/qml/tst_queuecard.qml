// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Waiting in a streamer's viewer queue (the card in gui/src/qml/JoinDialog.qml): the code to type while the place has no
// name from the chat, that name once it has one, and "Not you? Get a new code" only where the queue can give one. With
// the stand-ins of scripts/appshot for the app's own objects.
//
//   QT_QPA_PLATFORM=offscreen qmltestrunner -import scripts/appshot/qml -input test/qml/tst_queuecard.qml

import QtQuick
import QtTest

import org.streetpea.chiaking

Item {
    id: stage
    width: 1280
    height: 1000

    Loader {
        id: app
        anchors.fill: parent
        active: true
        source: "../../gui/src/qml/Main.qml"
    }

    TestCase {
        name: "QueueCard"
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

        function said(words) {
            return all(main, (o) => o.visible && typeof o.text === "string" && o.text.indexOf(words) >= 0);
        }

        function waiting(more) {
            Chiaki.coplayQueue = Object.assign({ state: "wait", code: "K7P2", place: 2, name: "Tobi", twitch: false, newCode: false,
                q_host: "Nova", chat: true, seats: 1, count: 3, playing: ["Luna"], next: ["Tobi"], rights: "--h" }, more);
        }

        function test_card() {
            tryVerify(() => !!main);
            const stack = all(main, (o) => o.depth !== undefined && o.currentItem !== undefined)[0];
            waiting({});
            main.showJoinDialog(0);
            tryVerify(() => !stack.busy && said("!join K7P2").length === 1);
            compare(said("Not you?").length, 0);
            // A name from the chat; an app or a queue server of before cannot give a new code
            waiting({ twitch: true, name: "somebody" });
            compare(said("!join K7P2").length, 0);
            compare(said("In line as somebody, proven in the chat.").length, 1);
            compare(said("Not you?").length, 0);
            // From 1.4.7: a new code, asked for with one press
            waiting({ twitch: true, name: "somebody", newCode: true });
            const button = all(main, (o) => o.visible && o.text === "Not you? Get a new code" && o.clicked !== undefined)[0];
            verify(!!button);
            const before = Chiaki.newCodesAsked;
            button.clicked();
            compare(Chiaki.newCodesAsked, before + 1);
            // Over: neither
            waiting({ state: "done", twitch: true, newCode: true });
            compare(said("Not you?").length, 0);
            Chiaki.coplayQueue = ({});
        }
    }
}
