// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The Twitch page of the settings says which events are missing for the moment, and which this channel does not get
// (gui/src/qml/settings/TwitchPage.qml, TwitchClient::subscriptions). With the stand-in of scripts/appshot for the
// app's own objects.
//
//   QT_QPA_PLATFORM=offscreen qmltestrunner -import scripts/appshot/qml -input test/qml/tst_twitchpage.qml

import QtQuick
import QtTest

import org.streetpea.chiaking
import "../../gui/src/qml/settings" as Settings

Item {
    id: stage
    width: 900
    height: 1600

    Settings.TwitchPage { id: page; anchors.fill: parent }

    TestCase {
        name: "TwitchPage"
        when: windowShown

        /** Every text that shows, in its order. */
        function texts(item, list) {
            if (item.visible && typeof item.text === "string" && item.text)
                list.push(item.text);
            for (const child of item.children)
                texts(child, list);
            return list;
        }

        function test_missing() {
            const twitch = Chiaki.twitch;
            twitch.state = "logged_in";
            twitch.login = "nova";
            twitch.events = "on";
            twitch.subscriptions = [{ type: "channel.follow", ok: false, problem: "Twitch has a problem right now (503).", again: true },
                { type: "channel.cheer", ok: true, problem: "", again: false },
                { type: "channel.raid", ok: false, problem: "Twitch cannot be reached right now.", again: true },
                { type: "channel.poll.begin", ok: false, problem: "not for this channel", again: false }];
            wait(0);
            let shown = texts(page, []);
            verify(shown.includes("Some events are missing, trying again"), shown.join(" | "));
            verify(shown.includes("Missing right now: Follows, Raids."), shown.join(" | "));
            verify(shown.includes("Trying again") && shown.includes("Not available"), shown.join(" | "));

            twitch.subscriptions = twitch.subscriptions.map((s) => s.again ? { type: s.type, ok: true, problem: "", again: false } : s);
            wait(0);
            shown = texts(page, []);
            verify(shown.includes("Receiving events") && !shown.includes("Trying again"), shown.join(" | "));
            verify(shown.includes("Not available"), shown.join(" | "));
        }
    }
}
