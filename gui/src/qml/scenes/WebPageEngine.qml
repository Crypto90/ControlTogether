import QtQuick
import QtWebEngine

import org.streetpea.chiaking

// A web page drawn by Qt WebEngine (macOS and Linux), for WebPage.qml: see-through where the page is, silent itself,
// asking nobody anything. Loaded only where Chiaki.sources.engine says so.
WebEngineView {
    id: web

    /** The WebPage. */
    required property Item page
    readonly property real density: Math.max(1, Screen.devicePixelRatio)

    // One of the page's pixels is one of the picture's, on a Retina screen too
    width: page.pageWidth / density
    height: page.pageHeight / density
    zoomFactor: 1 / density
    backgroundColor: "transparent"
    audioMuted: true
    profile: Chiaki.webSourcesProfile()

    settings.playbackRequiresUserGesture: false
    settings.showScrollBars: false
    settings.focusOnNavigationEnabled: false
    settings.javascriptCanOpenWindows: false
    settings.javascriptCanAccessClipboard: false
    settings.pdfViewerEnabled: false
    settings.pluginsEnabled: false
    settings.screenCaptureEnabled: false
    settings.errorPageEnabled: false

    function open(address) {
        web.stop();
        web.url = address;
    }

    function again() {
        if (String(web.url).length > 0 && String(web.url) !== "about:blank")
            web.reloadAndBypassCache();
        else
            open(page.address);
    }

    Component.onCompleted: {
        // Before the page's own scripts, in every frame of it
        web.userScripts.collection = [{
            name: "sound",
            sourceCode: Chiaki.sources.script,
            injectionPoint: WebEngineScript.DocumentCreation,
            worldId: WebEngineScript.MainWorld,
            runsOnSubFrames: true
        }];
        open(page.address);
    }

    onLoadingChanged: (info) => {
        if (info.status === WebEngineView.LoadStartedStatus) {
            page.tell("loading", "");
        } else if (info.status === WebEngineView.LoadSucceededStatus) {
            web.zoomFactor = Qt.binding(() => 1 / web.density);
            page.tell("ready", "");
        } else if (info.status === WebEngineView.LoadFailedStatus) {
            page.tell("failed", info.errorString);
        }
    }
    onTitleChanged: page.titled(web.title)
    // Its own messages are its own business: they are not logged either, they can hold anything
    onJavaScriptConsoleMessage: (level, message, line, source) => page.heard(message)
    onRenderProcessTerminated: (status, code) => page.tell("failed", qsTr("The page crashed."))

    // A page in a stream has nobody to ask
    onPermissionRequested: (permission) => permission.deny()
    onCertificateError: (error) => error.rejectCertificate()
    onContextMenuRequested: (request) => request.accepted = true
    onJavaScriptDialogRequested: (request) => {
        request.accepted = true;
        request.dialogReject();
    }
    onAuthenticationDialogRequested: (request) => {
        request.accepted = true;
        request.dialogReject();
    }
    onFileDialogRequested: (request) => {
        request.accepted = true;
        request.dialogReject();
    }
    onColorDialogRequested: (request) => {
        request.accepted = true;
        request.dialogReject();
    }
    onNavigationRequested: (request) => {
        const to = String(request.url);
        if (/^(https?|about|data|blob):/.test(to))
            request.accept();
        else
            request.reject();
    }
}
