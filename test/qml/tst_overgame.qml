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
        /** The window forgets the holds before the pages hear of a new session, not after. */
        property bool windowFirst: false
        /** The sessions are Just talk ones, whose lobby takes the keys. */
        property bool talk: false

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

        /**
         * Another session, or none, as the app has it: the window forgets every hold, unless a lost one is replaced.
         * It does so in a C++ slot of its own, which Qt runs after what the pages have for the change (bindings and
         * onSessionChanged); what is held must not go by that.
         */
        function session(on) {
            let next = null;
            if (on) {
                const c = Qt.createComponent("../../scripts/appshot/qml/org/streetpea/chiaking/SessionBase.qml");
                verify(c.status === Component.Ready, c.errorString());
                next = c.createObject(stage, { coplayHosting: true, coplayActive: true, coplayTalkOnly: talk, nickname: "PS5 " + ++sessions });
            }
            const forgets = !next || !Chiaki.reconnecting;
            if (forgets && windowFirst)
                win.dropHolds();
            Chiaki.session = next;
            if (forgets && !windowFirst)
                win.dropHolds();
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
            windowFirst = false;
            talk = false;
            Chiaki.scenes.current = "game";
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

        function test_a_game_starts_under_it_data() {
            const rows = [];
            for (const what of ["question", "chat", "clip"])
                rows.push({ tag: what + ", no game before", what: what, game: false }, { tag: what + ", another game before", what: what, game: true });
            // Display from the stream menu: only over a game
            rows.push({ tag: "renderer card", what: "card", game: true });
            for (const row of rows.filter((r) => r.what === "question" || r.what === "card"))
                rows.push(Object.assign({}, row, { tag: row.tag + ", the window first", windowFirst: true }),
                          Object.assign({}, row, { tag: row.tag + ", Just talk", talk: true }));
            return rows;
        }
        function test_a_game_starts_under_it(data) {
            if (!data.game) {
                session(false);
                tryVerify(() => current("mainView"));
            }
            if (data.what === "question")
                main.showConfirmDialog("Question?", "", () => {});
            else if (data.what === "chat")
                main.showFriends("");
            else if (data.what === "card")
                main.openDisplaySettings();
            else {
                // The stand-in has no clip to open: the page without one
                Chiaki.clips.kept = [{ id: "clip" }];
                main.showClip("clip");
                main.clipDialog.open();
            }
            compare(win.held, data.game ? 1 : 0);
            wait(300);
            windowFirst = !!data.windowFirst;
            talk = !!data.talk;
            if (talk)
                Chiaki.scenes.current = "lobby";
            session(true);
            compare(win.held, 1, "in charge over the new game");
            tryVerify(() => current("streamView"));
            wait(300);
            compare(win.held, 1);
            keyClick(Qt.Key_Escape);
            tryCompare(win, "held", 0);
            // The lobby's keys are its own from then on
            if (talk)
                tryVerify(() => (stage.Window.activeFocusItem || ({})).scene === "lobby");
            wait(300);
            win.menuRequested();
            compare(win.held, 1, "the stream menu is there again");
        }

        function test_a_view_that_goes_takes_only_its_own_data() {
            return [{ tag: "stream view" }, { tag: "PSN view" }];
        }
        function test_a_view_that_goes_takes_only_its_own(data) {
            // It holds the input, and is gone a moment after the next session has come
            if (data.tag === "stream view")
                Chiaki.session.cantDisplay = true;
            else {
                session(false);
                tryVerify(() => current("mainView"));
                main.showPsnView();
                Chiaki.sessionError("It did not work", "Why.", "");
            }
            tryCompare(win, "held", 1);
            main.showFriends("");
            wait(300);
            session(true);
            compare(win.held, 1, "the chat's");
            tryVerify(() => current("streamView"));
            wait(600);
            compare(win.held, 1, "still");
            keyClick(Qt.Key_Escape);
            tryCompare(win, "held", 0);
        }

        function test_a_lobby_after_another_session() {
            // Just talk in the place of a game, say: the view of that game goes a moment after the lobby is there
            talk = true;
            Chiaki.scenes.current = "lobby";
            session(true);
            tryVerify(() => current("streamView"));
            wait(600);
            verify(win.scenePointer && win.sceneKeys, "the lobby has the pointer and the keys");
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

        function test_game_ends_under_a_question_data() {
            return [{ tag: "question" }, { tag: "chat" }, { tag: "the session is over" }, { tag: "question over the menu" },
                    { tag: "it failed" }, { tag: "no way through PSN" }];
        }
        function test_game_ends_under_a_question(data) {
            // The start page comes up under it and leaves it the keys until it is closed
            const open = () => Array.from(main.data).filter((o) => o && o.opened !== undefined && o.visible).length;
            const psn = data.tag === "no way through PSN", failed = psn || data.tag === "it failed";
            if (psn) {
                session(false);
                tryVerify(() => current("mainView"));
                main.showPsnView();
            } else if (data.tag === "question over the menu")
                win.menuRequested();
            if (data.tag.startsWith("question") || failed)
                main.showConfirmDialog("Question?", "", () => {});
            else if (data.tag === "chat")
                main.showFriends("");
            else
                Chiaki.coplaySessionOver("The session is over", "The host has stopped sharing.", "");
            wait(300);
            if (failed)
                Chiaki.sessionError("The stream ended", "It was lost.", "");
            session(false);
            const view = stack.currentItem;
            tryVerify(() => failed ? stack.currentItem === view && !stack.busy : current("mainView"));
            wait(300);
            compare(open(), 1);
            keyClick(Qt.Key_Escape);
            tryVerify(() => open() === 0);
            if (failed) {
                // The view says why, and Escape goes back from it
                verify(stack.currentItem === view);
                wait(100);
                keyClick(Qt.Key_Escape);
                tryVerify(() => current("mainView"));
            }
            tryVerify(() => stage.Window.activeFocusItem === stack.currentItem, 1000, "then the page has them");
        }

        function test_protected_picture_note_data() {
            return [{ tag: "note first" }, { tag: "chat first" }];
        }

        function test_protected_picture_note(data) {
            // The note's button has the keys only while the note shows and nothing of the window lies over it
            const open = () => Array.from(main.data).filter((o) => o && o.opened !== undefined && o.visible).length;
            Chiaki.wentHome = 0;
            if (data.tag === "chat first")
                main.showFriends("");
            Chiaki.session.cantDisplay = true;
            wait(400);
            if (data.tag === "note first") {
                keyClick(Qt.Key_Return);
                compare(Chiaki.wentHome, 1, "the note has them");
                main.showFriends("");
                wait(300);
            }
            Chiaki.session.cantDisplay = false;
            wait(400);
            Chiaki.wentHome = 0;
            keyClick(Qt.Key_Escape);
            keyClick(Qt.Key_Escape);
            tryVerify(() => open() === 0, 1000, "the chat had the keys");
            tryCompare(win, "held", 0);
            keyClick(Qt.Key_Return);
            keyClick(Qt.Key_Escape);
            compare(Chiaki.wentHome, 0, "nothing presses a button that is gone");
        }

        function test_a_view_on_its_way_out_keeps_no_hold() {
            // The menu's keys within the change from one session to the next
            session(true);
            wait(100);
            win.menuRequested();
            tryVerify(() => !stack.busy);
            wait(300);
            for (let i = 0; i < 3 && win.held > 0; i++) {
                keyClick(Qt.Key_Escape);
                wait(300);
            }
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
