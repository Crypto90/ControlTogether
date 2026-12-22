// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// What lies over the running game in the app's window (gui/src/qml/Main.qml, StreamView.qml) has mouse, keys and
// controller while it is open and gives them back once, however it goes: the Host page to share something else, a
// question that a click in the tray brought. With the stand-ins of scripts/appshot for the app's own objects, whose
// window counts the holds as QmlMainWindow does.
//
//   QT_QPA_PLATFORM=offscreen qmltestrunner -import scripts/appshot/qml -input test/qml/tst_overgame.qml

import QtQuick
import QtQuick.Controls
import QtTest

import org.streetpea.chiaking

Item {
    id: stage
    width: 1280
    height: 800

    Loader {
        id: app
        anchors.fill: parent
        active: false
        source: "../../gui/src/qml/Main.qml"
    }

    TestCase {
        name: "OverGame"
        when: windowShown

        readonly property var main: app.item
        readonly property var win: Chiaki.window
        readonly property var stack: find(main, (o) => o.depth !== undefined && o.currentItem !== undefined)
        property int sessions: 0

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

        /** Another session, or none, as the app has it: the window forgets every hold, unless a lost one is replaced. */
        function session(on) {
            let next = null;
            if (on) {
                const c = Qt.createComponent("../../scripts/appshot/qml/org/streetpea/chiaking/SessionBase.qml");
                verify(c.status === Component.Ready, c.errorString());
                next = c.createObject(stage, { coplayHosting: true, coplayActive: true, nickname: "PS5 " + ++sessions });
            }
            if (!next || !Chiaki.reconnecting)
                win.held = 0;
            Chiaki.session = next;
            win.hasVideo = !!next;
            win.loadingTransitionComplete = !!next;
        }

        function current(name) {
            tryVerify(() => !!stack.currentItem && !stack.busy, 3000);
            return name === "host" ? stack.currentItem.hostPage === true : stack.currentItem.objectName === name;
        }

        function init() {
            app.active = true;
            tryVerify(() => !!main && !!stack);
            session(true);
            tryVerify(() => current("streamView"));
            compare(win.held, 0);
        }

        function cleanup() {
            Chiaki.reconnecting = false;
            app.active = false;
            session(false);
        }

        /** The stream menu's Change…. */
        function openHost() {
            win.menuRequested();
            tryCompare(win, "held", 1);
            wait(250);
            const menu = find(stack.currentItem, (o) => o.sourceRequested !== undefined && o.initialFocusItem !== undefined);
            verify(menu);
            menu.sourceRequested();
            tryVerify(() => current("host"));
            compare(win.held, 1, "the page holds what the menu gave back");
        }

        function test_host_page_data() {
            return [{ tag: "Escape" }, { tag: "Back" }, { tag: "Share it instead" }];
        }
        function test_host_page(data) {
            openHost();
            const page = stack.currentItem;
            // The menu under it stays closed, and takes nothing
            win.menuRequested();
            wait(300);
            win.menuRequested();
            compare(win.held, 1);
            if (data.tag === "Escape")
                keyClick(Qt.Key_Escape);
            else if (data.tag === "Back")
                page.back();
            else {
                page.picked = "talk";
                page.accepted();
            }
            tryVerify(() => current("streamView"));
            compare(win.held, 0, "given back");
            wait(300);
            win.menuRequested();
            compare(win.held, 1, "and the stream menu is there again");
        }

        function test_session_over_with_the_host_page_open() {
            openHost();
            session(false);
            tryVerify(() => current("mainView"));
            compare(win.held, 0);
            compare(main.holdingInput, false);
        }

        function test_session_failed_with_the_host_page_open() {
            openHost();
            Chiaki.sessionError("The stream ended", "It was lost.", "");
            session(false);
            tryVerify(() => current("streamView"));
            compare(stack.depth, 1, "the stream view says why");
            // The next session has it all to itself
            session(true);
            tryVerify(() => current("streamView"));
            compare(win.held, 0);
        }

        function test_another_session_takes_the_page_along() {
            openHost();
            session(true);
            tryVerify(() => current("streamView"));
            compare(win.held, 0);
            compare(stack.depth, 1);
        }

        function test_reconnect_keeps_page_and_menu() {
            // What is open while a lost session is replaced in place stays open, and in charge
            openHost();
            Chiaki.reconnecting = true;
            session(true);
            compare(win.held, 1);
            verify(current("host"));
            Chiaki.reconnecting = false;
            keyClick(Qt.Key_Escape);
            tryVerify(() => current("streamView"));
            compare(win.held, 0);
            wait(300);
            win.menuRequested();
            compare(win.held, 1);
            Chiaki.reconnecting = true;
            session(true);
            compare(win.held, 1, "the menu too");
            Chiaki.reconnecting = false;
            wait(300);
            win.menuRequested();
            compare(win.held, 0);
        }

        function test_question_from_the_tray() {
            main.joinFriendRoom({ invite: "psrpt://-/x", title: "Friday racing" });
            compare(win.held, 1);
            wait(300);
            keyClick(Qt.Key_Escape);
            tryCompare(win, "held", 0);
            // A notification's chat, then the friends' settings in its place: held once all along
            main.showFriends("");
            compare(win.held, 1);
            let panel = null;
            for (let i = 0; i < main.data.length; ++i) {
                if (main.data[i] && main.data[i].openSettings !== undefined)
                    panel = main.data[i];
            }
            verify(panel);
            wait(300);
            panel.openSettings();
            tryVerify(() => !panel.visible && !stack.busy);
            compare(win.held, 1);
            keyClick(Qt.Key_Escape);
            tryVerify(() => current("streamView"));
            compare(win.held, 0);
        }

        function test_menu_with_a_page_over_it() {
            win.menuRequested();
            tryCompare(win, "held", 1);
            main.showSettingsDialog("friends");
            compare(win.held, 2);
            tryVerify(() => !stack.busy);
            main.closeDialog();
            tryVerify(() => current("streamView"));
            compare(win.held, 1, "the menu's own");
            wait(300);
            win.menuRequested();
            compare(win.held, 0);
        }

        function test_menu_sliding_out_takes_nothing() {
            win.menuRequested();
            tryCompare(win, "held", 1);
            wait(300);
            win.menuRequested();
            compare(win.held, 0);
            // A page came and went over it before it had slid out: it shows again, closed already
            stack.currentItem.visible = false;
            stack.currentItem.visible = true;
            compare(win.held, 0);
        }

        function test_without_a_game_nothing_is_held() {
            session(false);
            tryVerify(() => current("mainView"));
            main.showHostDialog();
            compare(win.held, 0);
            // A session that starts under a question: answered, not stuck
            main.showConfirmDialog("Question?", "", () => {});
            session(true);
            compare(win.held, 1);
            wait(300);
            keyClick(Qt.Key_Escape);
            tryCompare(win, "held", 0);
        }
    }
}
