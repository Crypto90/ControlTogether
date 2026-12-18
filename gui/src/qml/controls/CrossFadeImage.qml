import QtQuick

// A picture that changes without a flicker: the new one loads behind, unseen, and fades in over the one
// showing, which keeps its picture until it is covered. A layer never changes its picture while it shows
// (the look sliders did, between their scenes, until 1.3.5). A picture asked for again while one fades in
// comes right after it. `next`, the picture to come (a look's next scene), loads ahead, so it is there
// when it is asked for. Fills its size.
Item {
    id: root

    property string source: ""
    /** The picture to come, loaded ahead (unseen). */
    property string next: ""
    property int fillMode: Image.PreserveAspectCrop
    /** The width the pictures are decoded at (0: their own). */
    property int sourceWidth: 0
    property int duration: 600
    /** What shows has its picture. */
    readonly property bool ready: shown.want !== "" && shown.status === Image.Ready

    property Image shown: one
    property bool fading: false
    property bool busy: false

    onSourceChanged: show()
    Component.onCompleted: show()

    /** One layer's picture, the address kept as asked (an Image's url may be written differently). */
    function put(layer, address) {
        layer.want = address;
        layer.source = address;
    }

    function show() {
        // Once at a time: a picture from the cache can be there at once, from within put()
        if (busy || fading || shown.want === root.source)
            return;
        busy = true;
        const under = shown === one ? two : one;
        if (root.source === "") {
            fadeIn.stop();
            put(under, "");
            put(shown, "");
        } else {
            if (under.want !== root.source)
                put(under, root.source);
            if (under.status === Image.Ready) {
                if (shown.status !== Image.Ready) {
                    // Nothing to cover: at once
                    under.opacity = 1;
                    under.z = 1;
                    shown.opacity = 0;
                    shown.z = 0;
                    put(shown, "");
                    shown = under;
                } else {
                    fading = true;
                    under.z = 2;
                    shown.z = 1;
                    under.opacity = 0;
                    fadeIn.target = under;
                    fadeIn.start();
                }
            }
            // else still on its way: its onStatusChanged asks again once it is there
        }
        busy = false;
    }

    Image {
        id: one
        property string want: ""
        anchors.fill: parent
        fillMode: root.fillMode
        asynchronous: true
        smooth: true
        sourceSize.width: root.sourceWidth
        opacity: 0
        onStatusChanged: if (status === Image.Ready) Qt.callLater(root.show)
    }
    Image {
        id: two
        property string want: ""
        anchors.fill: parent
        fillMode: root.fillMode
        asynchronous: true
        smooth: true
        sourceSize.width: root.sourceWidth
        opacity: 0
        onStatusChanged: if (status === Image.Ready) Qt.callLater(root.show)
    }
    // The next picture into the cache, decoded as the two above decode it
    Image {
        visible: false
        asynchronous: true
        sourceSize.width: root.sourceWidth
        source: root.next !== root.source ? root.next : ""
    }

    NumberAnimation {
        id: fadeIn
        property: "opacity"
        to: 1
        duration: root.duration
        easing.type: Easing.InOutQuad
        onFinished: {
            const old = root.shown;
            root.shown = fadeIn.target;
            root.shown.z = 1;
            old.opacity = 0;
            old.z = 0;
            root.put(old, "");
            root.fading = false;
            root.show();
        }
    }
}
