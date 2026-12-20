// Written by scripts/appshot/stand-in.py from gui/include/clips.h (class Clips): do not edit.
// Every property with an empty value of its type; Chiaki.qml sets the demonstration data.
import QtQuick
QtObject {
    property bool wanted: false
    property int seconds: 0
    property var lengths: []
    property var kept: []
    property string game: ""
    property bool saving: false
    property int scene: 0
    function words() { return ""; }
    function save() { return 0; }
    function remove() { return undefined; }
    function open() { return null; }
    function showFolder() { return undefined; }
    signal saved(var a0)
    signal saveFailed(var a0)
    signal artChanged()
}
