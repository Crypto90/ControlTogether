// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The new private invite the app makes by itself after a session, said once, on the start page (gui/src/qml/Main.qml).
// With the stand-ins of scripts/appshot.
//
//   QT_QPA_PLATFORM=offscreen qmltestrunner -import scripts/appshot/qml -input test/qml/tst_newinvite.qml

import QtQuick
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
        name: "NewInvite"
        when: windowShown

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

        function cleanup() {
            Chiaki.session = null;
            app.active = false;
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
