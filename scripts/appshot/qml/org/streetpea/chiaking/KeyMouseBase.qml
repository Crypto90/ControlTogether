// Written by scripts/appshot/stand-in.py from gui/include/keymouse.h (class KeyMouse): do not edit.
// Every property with an empty value of its type; Chiaki.qml sets the demonstration data.
import QtQuick
QtObject {
    property var bindings: ({})
    property int maxInputs: 0
    property string listening: ""
    property int listeningSlot: 0
    property bool aim: false
    property bool rightStick: false
    property real sensX: 0
    property real sensY: 0
    property var curve: []
    property string curveName: ""
    property real deadZone: 0
    property int smoothing: 0
    property real aimFactor: 0
    property string aimButton: ""
    property bool invertY: false
    property real walk: 0
    property bool trying: false
    property bool caught: false
    property var pad: ({})
    property string catchKey: ""
    function listen() { return undefined; }
    function stopListening() { return undefined; }
    function clear() { return undefined; }
    function applyLayout() { return undefined; }
    function namedCurve() { return []; }
    function listenIn() { return undefined; }
    signal optionsChanged()
    signal stateChanged()
}
