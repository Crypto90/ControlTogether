import QtQuick

import org.streetpea.chiaking

import "nameplates.mjs" as Plates

// A player's nameplate frame around their picture (docs/controller-skins.md "Nameplates"): the ring
// drawn by the page's own drawing (web/js/nameplates.js, here as nameplates.mjs, the same file word for
// word: test/web/nameplates.test.mjs), what decorates it from the project's pictures (LivePlateArt,
// image://plateart/), on a Canvas centred over the picture with room for the decoration, moving while
// `running` and shown. No plate: nothing.
Canvas {
    id: frame

    /** The nameplate's id (of the looks server's list, LiveSkins.servedPlates), "" for none. */
    property string plateId: ""
    /** The picture's radius; the frame sits round it. */
    property real radius: 20
    /** Moving (in lists only where the pointer is, in a session always). */
    property bool running: false
    property real t: Plates.STILL

    /**
     * The nameplates the looks server lists (LiveSkins.servedPlates), known before drawing: read again only when
     * they change (platesRevision), not by every nameplate drawn.
     */
    readonly property var plate: {
        if (Chiaki.skins)
            Plates.addPlatesOf(Chiaki.skins.platesRevision, () => Chiaki.skins.servedPlates || []);
        return Plates.nameplateOf(plateId);
    }
    /** Its decoration's pictures, as far as they are here (the large sheet only drawn big and moving). */
    readonly property real scale: Screen.devicePixelRatio || 1
    readonly property var art: {
        if (!plate || !plate.art || !Chiaki.plateArt)
            return null;
        const r = Chiaki.plateArt.revision;
        return Chiaki.plateArt.art(plateId, plate.art, running && radius * scale > 43);
    }

    visible: !!plate
    width: Math.ceil(radius * Plates.ROOM)
    height: width
    // Drawn on a thread of its own: a long list's nameplates moving together kept the app's own thread busy (the
    // shop's Nameplates shelf ran at a few frames a second with Cooperative)
    renderStrategy: Canvas.Threaded

    /** The pictures of `art` the Canvas has loaded, for drawFrame(); those still loading are left out. */
    function loaded() {
        if (!art)
            return null;
        const take = (p) => p && p.img && isImageLoaded(p.img) ? p : null;
        const still = take(art.still);
        const small = take(art.small);
        if (!still || !small)
            return null;
        return { still: still, small: small, large: take(art.large) };
    }

    onArtChanged: {
        if (!art)
            return;
        for (const p of [art.still, art.small, art.large]) {
            if (p && p.img && !isImageLoaded(p.img) && !isImageLoading(p.img))
                loadImage(p.img);
        }
        requestPaint();
    }
    onImageLoaded: requestPaint()
    onPaint: {
        const ctx = getContext("2d");
        ctx.reset();
        if (frame.plate)
            Plates.drawFrame(ctx, frame.plate, width / 2, height / 2, frame.radius, frame.t, loaded(), frame.scale);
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
