import QtQuick

import org.streetpea.chiaking

// One browser source as it runs (Chiaki.sources, gui/include/websources.h): the web page at its own size, with
// whatever draws web pages on this system. Shown through `texture`, on as many pictures as it likes; the page itself
// never shows. The one of the session (`real`) says how it goes and brings its sound; those of the settings page only show.
Item {
    id: page

    required property string sourceId
    required property string address
    property int pageWidth: 1920
    property int pageHeight: 1080
    property bool real: true
    readonly property alias texture: texture
    property int tries: 0
    property bool leaving: false
    /** What draws it: WebPageEngine.qml, or on Windows WebPageView2.qml. */
    property Item web: null

    width: pageWidth
    height: pageHeight
    enabled: false

    function tell(state, note) {
        if (leaving)
            return;
        if (state === "ready")
            tries = 0;
        else if (state === "failed")
            later.restart();
        if (real)
            Chiaki.sources.tell(sourceId, state, note);
    }

    function titled(title) {
        if (real)
            Chiaki.sources.titled(sourceId, title);
    }

    function heard(message) {
        if (real && !leaving)
            Chiaki.sources.heard(sourceId, message);
    }

    /** Before it goes: WebSources::drop() says why the web view is deleted at once. */
    function leave() {
        leaving = true;
        later.stop();
        if (web)
            Chiaki.sources.drop(web);
    }

    Component.onCompleted: {
        const file = Chiaki.sources.engine === "webview2" ? "WebPageView2.qml" : Chiaki.sources.engine === "webengine" ? "WebPageEngine.qml" : "";
        if (file.length === 0)
            return;
        const made = Qt.createComponent(file);
        if (made.status === Component.Ready)
            web = made.createObject(page, { page: page });
        else
            page.tell("failed", made.errorString());
    }

    onAddressChanged: {
        tries = 0;
        if (web)
            web.open();
    }

    Connections {
        target: Chiaki.sources
        function onReloadRequested(id) {
            if (id === page.sourceId && web && !page.leaving)
                web.again();
        }
    }

    // The network was away, or its server not up yet: again after 3, 6, 12, 24, then every 30 seconds
    Timer {
        id: later
        interval: Math.min(30000, 3000 * Math.pow(2, page.tries))
        onTriggered: {
            page.tries++;
            if (web)
                web.open();
        }
    }

    ShaderEffectSource {
        id: texture
        sourceItem: web
        hideSource: true
        live: true
        smooth: true
        mipmap: true
        width: 1
        height: 1
        visible: false
    }
}
