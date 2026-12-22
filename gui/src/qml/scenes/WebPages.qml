import QtQuick

import org.streetpea.chiaking

// The browser sources that run now, one web page each, however many pictures it shows on (WebLayer.qml shows them).
// Never seen itself. A page runs only while a picture it is on is drawn.
//
// The pages are made and let go here by hand and not by the Repeater, which only says which are wanted: a web view has to
// go at once, before QML lets go of what is around it (WebSources::drop()).
Item {
    id: pages

    /** Which pictures are drawn now. */
    property bool wide: false
    property bool upright: false
    property bool screen: false
    /** The session's own, as opposed to the settings page's: heard in the stream. */
    property bool real: true
    /** The settings page's are silent, except while something is tried out: then they are heard on this computer. */
    property bool aloud: false
    /** By their ids: what ShaderEffect takes as its source. */
    property var textures: ({})
    property var running: []

    function wants(on, where, onScreen) {
        return on && ((wide && (where === "wide" || where === "both")) || (upright && (where === "upright" || where === "both"))
            || (screen && (onScreen || where === "screen")));
    }

    function start(one) {
        const page = made.createObject(pages, { sourceId: one.sourceId, address: one.address, pageWidth: one.pageWidth,
                                                pageHeight: one.pageHeight, real: pages.real,
                                                aloud: Qt.binding(() => pages.aloud) });
        running.push(page);
        const all = Object.assign({}, textures);
        all[one.sourceId] = page.texture;
        textures = all;
        return page;
    }

    function end(page) {
        const id = page.sourceId;
        running = running.filter((p) => p !== page);
        const all = Object.assign({}, textures);
        delete all[id];
        textures = all;
        page.leave();
        page.destroy();
        if (real)
            Chiaki.sources.tell(id, "", "");
    }

    width: 1
    height: 1

    Component.onDestruction: {
        for (const page of running)
            page.leave();
    }

    Component {
        id: made
        WebPage {}
    }

    Repeater {
        model: Chiaki.sources

        Item {
            id: one
            required property string sourceId
            required property string address
            required property bool on
            required property string where
            required property bool screen
            required property int pageWidth
            required property int pageHeight
            readonly property bool wanted: pages.wants(on, where, screen) && address.length > 0
            property WebPage page: null

            function look() {
                if (wanted && !page) {
                    page = pages.start(one);
                } else if (!wanted && page) {
                    const gone = page;
                    page = null;
                    pages.end(gone);
                }
            }

            onWantedChanged: look()
            onAddressChanged: if (page && address.length > 0) page.address = address
            onPageWidthChanged: if (page) page.pageWidth = pageWidth
            onPageHeightChanged: if (page) page.pageHeight = pageHeight
            Component.onCompleted: look()
            Component.onDestruction: {
                if (page)
                    pages.end(page);
            }
        }
    }
}
