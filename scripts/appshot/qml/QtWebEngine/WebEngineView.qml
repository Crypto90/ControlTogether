import QtQuick

// Stands in for Qt WebEngine's web view on the pictures of the app (Browser sources, scenes/WebPageEngine.qml): shows a
// drawing instead of a web page, data/pages/<the last part of its address>.qml, at the size the page has.
Item {
    id: view

    enum LoadStatus { LoadStartedStatus, LoadStoppedStatus, LoadSucceededStatus, LoadFailedStatus }

    property url url
    property string title: ""
    property real zoomFactor: 1
    property color backgroundColor: "white"
    property bool audioMuted: false
    property var profile: null
    component Settings: QtObject {
        property bool playbackRequiresUserGesture
        property bool showScrollBars
        property bool focusOnNavigationEnabled
        property bool javascriptCanOpenWindows
        property bool javascriptCanAccessClipboard
        property bool pdfViewerEnabled
        property bool pluginsEnabled
        property bool screenCaptureEnabled
        property bool errorPageEnabled
    }
    readonly property Settings settings: Settings {}
    readonly property QtObject userScripts: QtObject {
        property var collection: []
    }

    signal loadingChanged(var info)
    signal javaScriptConsoleMessage(int level, string message, int line, string source)
    signal renderProcessTerminated(int status, int code)
    signal permissionRequested(var permission)
    signal certificateError(var error)
    signal contextMenuRequested(var request)
    signal javaScriptDialogRequested(var request)
    signal authenticationDialogRequested(var request)
    signal fileDialogRequested(var request)
    signal colorDialogRequested(var request)
    signal navigationRequested(var request)

    function stop() {}
    function reloadAndBypassCache() {}

    onUrlChanged: loadingChanged({ status: WebEngineView.LoadStartedStatus, errorString: "" })

    Loader {
        id: drawing
        readonly property string file: String(view.url).replace(/[?#].*$/, "").replace(/^.*\//, "")
        source: file ? Qt.resolvedUrl("../../data/pages/" + file + ".qml") : ""
        width: view.width / view.zoomFactor
        height: view.height / view.zoomFactor
        scale: view.zoomFactor
        transformOrigin: Item.TopLeft
        onLoaded: {
            view.title = item.title || "";
            view.loadingChanged({ status: WebEngineView.LoadSucceededStatus, errorString: "" });
        }
        onStatusChanged: if (status === Loader.Error) view.loadingChanged({ status: WebEngineView.LoadFailedStatus, errorString: "ERR_NAME_NOT_RESOLVED" })
    }
}
