// Written by scripts/appshot/stand-in.py from gui/include/livecontroller.h (class LiveController): do not edit.
// Every property with an empty value of its type; Chiaki.qml sets the demonstration data.
import QtQuick
QtObject {
    property var values: null
    property bool keySaved: false
    property string keyStore: ""
    property string state: ""
    property bool live: false
    property var stats: ({})
    property string server: ""
    property int streamSize: 0
    property int defaultKbps: 0
    function set() { return undefined; }
    function saveKey() { return ""; }
    function clearKey() { return undefined; }
    function start() { return ""; }
    function stop() { return undefined; }
    signal keyChanged()
}
