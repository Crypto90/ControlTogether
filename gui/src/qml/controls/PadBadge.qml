import QtQuick

import org.streetpea.chiaking

// A player's controller in their look, small (docs/friends.md "Their controller"): next to a friend's
// name, in front of a public room's cover, with the people on the card after a good session, as the
// page's web/js/friends/padbadge.js draws it. Drawn by PlayerPad as on the game picture: a skin from
// the app's own copy of the released ones (Settings › Controller skins keeps every one), or a free
// colour on its shape. Its height follows its width.
Item {
    id: badge

    /** {kind: "skin", id, shape} or {kind: "colour", colour, own, shape} (FriendsClient's PadField), or null. */
    property var pad: null
    /** A skin the caller has already (a player's in a session): its store id, drawn in place of the listed one. */
    property string store: ""

    /** The looks server's entry of the skin ({id, name, store, kofi, ...}), or null. */
    readonly property var listed: {
        if (!pad || pad.kind !== "skin")
            return null;
        const list = Chiaki.skins ? Chiaki.skins.skins || [] : [];
        for (let i = 0; i < list.length; i++) {
            if (list[i].id === pad.id)
                return list[i];
        }
        return null;
    }
    /** What it is called: the skin's name, or the colour's as people say it ("Cosmic Red"). */
    readonly property string name: {
        if (!pad)
            return "";
        if (pad.kind === "skin")
            return listed ? listed.name || "" : "";
        const m = /\(([^)]+)\)/.exec(pad.own || pad.colour || "");
        return (m ? m[1] : "white").replace(/\b[a-z]/g, (c) => c.toUpperCase());
    }
    /** Something to show: a colour, or a skin whose file is here. */
    readonly property bool ready: !!pad && (pad.kind === "colour" || drawn.skinned)

    implicitWidth: 52
    implicitHeight: Math.round(width * 672 / 868)

    PlayerPad {
        id: drawn
        anchors.centerIn: parent
        visible: badge.ready
        shapeOverride: badge.pad && badge.pad.shape ? badge.pad.shape : "ds"
        colours: (Chiaki.settings.overlaySkins || []).filter((s) => String(s).startsWith("PS5"))
        factor: badge.width / 807
        player: {
            const p = badge.pad;
            if (!p)
                return null;
            if (p.kind === "colour")
                return { look: "colour", lookColour: p.colour, lookColourDs4: p.shape === "ds4" ? p.own || "" : "",
                         lookColourXb: p.shape === "xb" ? p.own || "" : "", controller: 0 };
            const store = badge.store !== "" ? badge.store : badge.listed ? badge.listed.store || "" : "";
            return { look: "skin", skin: store, controller: 0 };
        }
    }
}
