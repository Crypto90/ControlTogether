// Written by scripts/appshot/stand-in.py from gui/include/livecontroller.h (class LiveController): do not edit.
// Every property with an empty value of its type; Chiaki.qml sets the demonstration data.
import QtQuick
QtObject {
    property var values: null
    property var places: []
    property var placeStates: ({})
    property bool wide: false
    property bool upright: false
    property bool knowsUpright: false
    property int upload: 0
    property string keyStore: ""
    property string state: ""
    property bool live: false
    property var stats: ({})
    property string where: ""
    property size streamSize: Qt.size(0, 0)
    property size uprightSize: Qt.size(0, 0)
    property int defaultKbps: 0
    property int uprightDefaultKbps: 0
    property bool previewWide: false
    property bool previewUpright: false
    function set() { return undefined; }
    function addPlace() { return ""; }
    function setPlace() { return undefined; }
    function removePlace() { return undefined; }
    function saveKey() { return ""; }
    function clearKey() { return undefined; }
    function retry() { return undefined; }
    function start() { return ""; }
    function stop() { return undefined; }
    signal previewChanged()
}
