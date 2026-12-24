// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// A new private invite: the choice in the questions before a friend is removed or blocked (gui/src/qml/FriendsPanel.qml,
// ConfirmDialog.qml), on for a friend, off for whoever only asked to be one, with the mouse and with the keys; and the
// one the app makes by itself after a session, said once, on the start page (Main.qml). With the stand-ins of
// scripts/appshot.
//
//   QT_QPA_PLATFORM=offscreen qmltestrunner -import scripts/appshot/qml -input test/qml/tst_newinvite.qml

import QtQuick
import QtQuick.Controls
import QtTest

import org.streetpea.chiaking
import "../../gui/src/qml" as App

Item {
    id: stage
    width: 1280
    height: 800

    App.FriendsPanel {
        id: panel
        confirm: function(title, text, callback, options) { question.ask(title, text, callback, null, options); }
    }

    App.ConfirmDialog {
        id: question
    }

    Loader {
        id: app
        anchors.fill: parent
        active: false
        source: "../../gui/src/qml/Main.qml"
    }

    TestCase {
        name: "NewInvite"
        when: windowShown

        readonly property var nova: ({ fp: "fp-nova", name: "Nova" })

        function find(from, wanted) {
            if (!from)
                return null;
            if (wanted(from))
                return from;
            const kids = from.children || [];
            for (let i = 0; i < kids.length; ++i) {
                const found = find(kids[i], wanted);
                if (found)
                    return found;
            }
            return null;
        }

        function asked() {
            tryVerify(() => question.opened);
        }

        function init() {
            Chiaki.friends.gone = [];
            Chiaki.newInvites = [];
        }

        function cleanup() {
            question.close();
            tryVerify(() => !question.visible);
            Chiaki.session = null;
            app.active = false;
        }

        function test_on_for_a_friend_data() {
            return [{ tag: "removed" }, { tag: "blocked" }];
        }
        function test_on_for_a_friend(data) {
            if (data.tag === "removed")
                panel.askUnfriend(nova);
            else
                panel.askBlock(nova.fp, nova.name);
            asked();
            verify(question.choice.length > 0 && question.choiceOn);
            keyClick(Qt.Key_Return);
            tryCompare(Chiaki, "newInvites", [["fp-nova", "Nova"]]);
            compare(Chiaki.friends.gone, [[data.tag, "fp-nova"]]);
        }

        function test_off_keeps_the_invite_data() {
            return [{ tag: "a click on it" }, { tag: "up, then Return" }];
        }
        function test_off_keeps_the_invite(data) {
            panel.askUnfriend(nova);
            asked();
            const row = find(question.contentItem, (o) => o.text !== undefined && o.checkable !== undefined && o.visible && o.Accessible.name === question.choice);
            verify(row);
            if (data.tag === "a click on it") {
                mouseClick(row);
            } else {
                keyClick(Qt.Key_Up);
                compare(question.pick, 0);
                keyClick(Qt.Key_Return);
                keyClick(Qt.Key_Down);
            }
            verify(question.opened && !question.choiceOn);
            keyClick(Qt.Key_Return);
            tryCompare(Chiaki.friends, "gone", [["removed", "fp-nova"]]);
            wait(50);
            compare(Chiaki.newInvites, []);
        }

        function test_cancelled() {
            panel.askBlock(nova.fp, nova.name);
            asked();
            keyClick(Qt.Key_Escape);
            tryVerify(() => !question.visible);
            wait(50);
            compare(Chiaki.friends.gone, []);
            compare(Chiaki.newInvites, []);
        }

        function test_off_for_somebody_who_only_asked() {
            panel.askBlock("fp-stranger", "Rex");
            asked();
            verify(question.choice.length > 0 && !question.choiceOn);
            keyClick(Qt.Key_Return);
            tryCompare(Chiaki.friends, "gone", [["blocked", "fp-stranger"]]);
            wait(50);
            compare(Chiaki.newInvites, []);
        }

        function test_another_question_has_no_choice() {
            panel.askUnfriend(nova);
            asked();
            keyClick(Qt.Key_Escape);
            tryVerify(() => !question.visible);
            let got = null;
            question.ask("Delete?", "", function() { got = arguments.length; }, null, {});
            asked();
            compare(question.picks, 0);
            keyClick(Qt.Key_Return);
            tryCompare(question, "visible", false);
            tryVerify(() => got !== null);
            compare(got, 0);
        }

        /** What a session left is said on the start page, once; not over a game. */
        function test_said_once() {
            app.active = true;
            tryVerify(() => !!app.item);
            const toast = find(app.item, (o) => o.readMs !== undefined && o.shown !== undefined);
            verify(toast);
            const c = Qt.createComponent("../../scripts/appshot/qml/org/streetpea/chiaking/SessionBase.qml");
            verify(c.status === Component.Ready, c.errorString());
            Chiaki.session = c.createObject(stage, { coplayHosting: true, coplayActive: true });
            Chiaki.settings.coplayNewInviteUnsaid = true;
            wait(1700);
            verify(!toast.shown, "not over the game");
            Chiaki.session = null;
            app.item.showMainView();
            tryVerify(() => toast.shown, 6000);
            verify(toast.title.includes("new private invite"));
            verify(!Chiaki.settings.coplayNewInviteUnsaid);
            toast.hide();
            wait(1700);
            verify(!toast.shown, "once");
        }
    }
}
