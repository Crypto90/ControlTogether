// Written by scripts/appshot/stand-in.py from gui/include/vieweractions.h (class ViewerActions): do not edit.
// Every property with an empty value of its type; Chiaki.qml sets the demonstration data.
import QtQuick
QtObject {
    property bool enabled: false
    property int perMinute: 0
    property var actions: []
    property string status: ""
    property string last: ""
    property int waiting: 0
    function addAction() { return undefined; }
    function setAction() { return undefined; }
    function removeAction() { return undefined; }
    function syncRewards() { return undefined; }
    function stopAll() { return undefined; }
    function tryAction() { return undefined; }
    signal changed()
}
