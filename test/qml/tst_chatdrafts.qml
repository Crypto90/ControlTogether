// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The friends panel (gui/src/qml/FriendsPanel.qml): what is being written belongs to its chat. It waits there while
// another chat is open, never goes to somebody else, is the same beside a game as over the start page, and is gone
// once it is sent. As the page's (test/web/friends-drafts.test.mjs). With the stand-ins of scripts/appshot.
//
//   QT_QPA_PLATFORM=offscreen qmltestrunner -import scripts/appshot/qml -input test/qml/tst_chatdrafts.qml

import QtQuick
import QtTest

import org.streetpea.chiaking
import "../../gui/src/qml" as App

Item {
    id: stage
    width: 1000
    height: 800

    // Over the start page, and the one beside a game
    App.FriendsPanel {
        id: panel
    }
    App.FriendsPanel {
        id: beside
        modal: false
    }

    TestCase {
        name: "ChatDrafts"
        when: windowShown

        function field(of) {
            const composer = findChild(of.contentItem, "composer");
            verify(composer);
            return composer;
        }

        function type(of, text) {
            field(of).focusInput();
            for (const c of text)
                keyClick(c);
            compare(field(of).text, text);
        }

        function init() {
            Chiaki.friends.sent = [];
            Chiaki.friends.said = { "fp-nova": [{ id: "m1", from: "fp-nova", name: "Nova", text: "Tonight?", at: Date.now() }] };
            panel.show("fp-nova");
            tryVerify(() => panel.opened);
        }

        function cleanup() {
            panel.close();
            beside.close();
            Chiaki.friends.enabled = false;
            Chiaki.friends.changed();
            Chiaki.friends.enabled = true;
        }

        function test_another_chat_is_empty() {
            type(panel, "secret for nova");
            panel.show("fp-ravi");
            compare(field(panel).text, "");
            keyClick(Qt.Key_Return);
            compare(Chiaki.friends.sent.length, 0, "nothing went to Ravi");
            type(panel, "hi ravi");
            // Over the lists back to the first
            panel.chat = "";
            compare(field(panel).text, "");
            panel.chat = "fp-nova";
            compare(field(panel).text, "secret for nova");
            field(panel).submit();
            compare(Chiaki.friends.sent, [["fp-nova", "secret for nova", ""]]);
            panel.show("fp-ravi");
            compare(field(panel).text, "hi ravi");
            panel.show("fp-nova");
            compare(field(panel).text, "", "gone once sent");
        }

        function test_the_answer_stays_with_its_chat() {
            panel.replyTo = { id: "m1", name: "Nova", text: "Tonight?" };
            type(panel, "yes");
            panel.show("fp-ravi");
            compare(panel.replyTo, null);
            panel.show("fp-nova");
            compare(panel.replyTo.id, "m1");
            field(panel).submit();
            compare(Chiaki.friends.sent, [["fp-nova", "yes", "m1"]]);
            compare(panel.replyTo, null);
            // What it answers has gone meanwhile
            panel.replyTo = { id: "m1", name: "Nova", text: "Tonight?" };
            panel.show("fp-ravi");
            Chiaki.friends.said = {};
            panel.show("fp-nova");
            compare(panel.replyTo, null);
        }

        function test_beside_the_game() {
            type(panel, "half a sen");
            panel.close();
            beside.show("fp-nova");
            tryVerify(() => beside.opened);
            compare(field(beside).text, "half a sen");
            field(beside).submit();
            beside.close();
            tryVerify(() => !beside.visible && !panel.visible);
            panel.show("fp-nova");
            compare(field(panel).text, "", "sent there, gone here");
        }

        function test_switched_off() {
            type(panel, "mine");
            Chiaki.friends.enabled = false;
            Chiaki.friends.changed();
            Chiaki.friends.enabled = true;
            compare(field(panel).text, "");
            panel.show("fp-ravi");
            panel.show("fp-nova");
            compare(field(panel).text, "");
        }

        function test_a_question_is_about_the_chat_it_was_asked_in() {
            let answer = null;
            panel.confirm = (title, text, callback) => answer = callback;
            panel.show("g-friday");
            panel.askRemoveMember("Remove?", "", "fp-leo", false, {});
            verify(answer);
            panel.show("fp-nova");
            answer();
            compare(Chiaki.friends.removed, ["g-friday", "fp-leo", false]);
        }
    }
}
