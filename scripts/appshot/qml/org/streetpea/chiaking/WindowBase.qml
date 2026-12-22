// Written by scripts/appshot/stand-in.py from gui/include/qmlmainwindow.h (class QmlMainWindow): do not edit.
// Every property with an empty value of its type; Chiaki.qml sets the demonstration data.
import QtQuick
QtObject {
    property bool hasVideo: false
    property int droppedFrames: 0
    property bool keepVideo: false
    property bool loadingTransitionComplete: false
    property int videoMode: 0
    property int videoPreset: 0
    property bool directStream: false
    property int runtimeRendererBackend: 0
    property var quickWindow: null
    property bool systemKeys: false
    property bool clipKeyRefused: false
    property real queueDepthAverage: 0
    property real pendingFrameAge: 0
    function toggleFullscreen() { return undefined; }
    function grabInput() { return undefined; }
    function releaseInput() { return undefined; }
    function requestOverlayUpdate() { return undefined; }
    function setOverlayInteractionActive() { return undefined; }
    function setSceneInput() { return undefined; }
    function setStatsOverlayActive() { return undefined; }
    function noteLoadingTransitionComplete() { return undefined; }
    function presentStartupWarmupFrame() { return undefined; }
    function setLiveOverlay() { return undefined; }
    function setLiveScene() { return undefined; }
    function setUprightGame() { return undefined; }
    signal frameRatesChanged()
    signal zoomFactorChanged()
    signal menuRequested()
    signal chatRequested()
    signal inputHoldsDropped()
    signal statsOverlayActiveChanged()
}
