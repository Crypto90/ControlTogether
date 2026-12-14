import QtQuick

import org.streetpea.chiaking

import "nameplates.mjs" as Plates

// A player's nameplate frame around their picture (docs/controller-skins.md "Nameplates"): drawn by
// the page's own drawing (web/js/nameplates.js, here as nameplates.mjs, the same file word for word:
// test/web/nameplates.test.mjs), on a Canvas centred over the picture with room for what decorates
// it, moving while `running` and shown. No plate: nothing.
Canvas {
    id: frame

    /** The nameplate's id (Plates.NAMEPLATES), "" for none. */
    property string plateId: ""
    /** The picture's radius; the frame sits round it. */
    property real radius: 20
    /** Moving (in lists only where the pointer is, in a session always). */
    property bool running: false
    property real t: 0.6

    /** The looks' own nameplates the looks server lists (LiveSkins.servedPlates), known before drawing. */
    property var served: Chiaki.skins ? Chiaki.skins.servedPlates : []
    readonly property var plate: {
        Plates.addPlates(served || []);
        return Plates.nameplateOf(plateId);
    }

    visible: !!plate
    width: Math.ceil(radius * 4.2)
    height: width
    renderStrategy: Canvas.Cooperative

    onPaint: {
        const ctx = getContext("2d");
        ctx.reset();
        if (frame.plate)
            Plates.drawFrame(ctx, frame.plate, width / 2, height / 2, frame.radius, frame.t);
    }
    onPlateChanged: requestPaint()
    onTChanged: requestPaint()
    onRadiusChanged: requestPaint()

    Timer {
        running: frame.running && frame.visible && !!frame.plate
        interval: 40
        repeat: true
        onTriggered: frame.t += 0.04
    }
}
