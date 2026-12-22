import QtQuick

import org.streetpea.chiaking

// A web page drawn by Microsoft Edge WebView2 (Windows), for WebPage.qml: see-through where the page is, silent itself,
// asking nobody anything (gui/include/webpageview.h). Loaded only where Chiaki.sources.engine says so.
WebPageView {
    id: web

    /** The WebPage. */
    required property Item page
    readonly property real density: Math.max(1, Screen.devicePixelRatio)

    // One of the page's pixels is one of the picture's, on a screen with a scale too
    pageWidth: page.pageWidth
    pageHeight: page.pageHeight
    width: page.pageWidth / density
    height: page.pageHeight / density
    script: Chiaki.sources.script

    // `open` and `again` are asked for by WebPage.qml
    Component.onCompleted: web.open(page.address)
    onStarted: page.tell("loading", "")
    onFinished: page.tell("ready", "")
    onFailed: (why) => page.tell("failed", why)
    onTitleChanged: page.titled(web.title)
    onMessage: (text) => page.heard(text)
}
