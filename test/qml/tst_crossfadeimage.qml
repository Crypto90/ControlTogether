// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The look sliders' picture (gui/src/qml/controls/CrossFadeImage.qml): never a frame without a whole picture,
// the going one whole underneath until the coming one covers it (they flickered between their scenes until
// 1.3.5), the last one asked for shown when asked again while fading, nothing for no picture.
//
//   QT_QPA_PLATFORM=offscreen qmltestrunner -input test/qml/tst_crossfadeimage.qml

import QtQuick
import QtTest
import "../../gui/src/qml/controls" as C

Item {
    width: 320
    height: 180

    function picture(colour) {
        return "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' width='64' height='36'><rect width='64' height='36' fill='"
            + colour + "'/></svg>";
    }

    C.CrossFadeImage {
        id: fade
        anchors.fill: parent
        sourceWidth: 320
        duration: 300
    }

    TestCase {
        name: "CrossFadeImage"
        when: windowShown

        // One of the two layers whole, with its picture: what shows is never the ground behind
        function covered() {
            for (let i = 0; i < 2; ++i) {
                const layer = fade.children[i];
                if (layer.status === Image.Ready && layer.opacity >= 0.999 && layer.want !== "")
                    return true;
            }
            return false;
        }
        function settle(colour) {
            fade.source = picture(colour);
            tryVerify(function() { return fade.ready && !fade.fading && fade.shown.want === picture(colour); }, 3000);
        }

        function test_each_change_fades_without_a_gap() {
            settle("red");
            let frames = 0, gaps = 0;
            for (const colour of ["green", "blue", "red", "green"]) {
                fade.source = picture(colour);
                const until = Date.now() + 700;
                while (Date.now() < until) {
                    wait(16);
                    frames++;
                    if (!covered())
                        gaps++;
                }
                compare(fade.shown.want, picture(colour));
            }
            verify(frames > 100);
            compare(gaps, 0, "frames without a whole picture");
        }

        function test_asked_again_while_fading() {
            settle("red");
            fade.source = picture("blue");
            wait(50);
            fade.source = picture("red");
            wait(50);
            fade.source = picture("green");
            let gaps = 0;
            const until = Date.now() + 1500;
            while (Date.now() < until) {
                wait(16);
                if (!covered())
                    gaps++;
            }
            compare(fade.shown.want, picture("green"));
            compare(gaps, 0);
        }

        function test_no_picture() {
            settle("blue");
            fade.source = "";
            wait(50);
            compare(fade.ready, false);
            settle("red");
        }
    }
}
