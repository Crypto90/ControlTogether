// Written by scripts/appshot/stand-in.py from gui/include/liveskins.h (class LiveSkins): do not edit.
// Every property with an empty value of its type; Chiaki.qml sets the demonstration data.
import QtQuick
QtObject {
    property var skins: []
    property string mine: ""
    property string shape: ""
    property string plate: ""
    property var plates: []
    property var servedPlates: []
    property int platesRevision: 0
    property string entrance: ""
    property var entrances: []
    property var shown: ({})
    /** One's controller as friends see it (LiveSkins.ownPad). */
    property var ownPad: ({})
    property bool supporter: false
    property var credits: []
    property var colours: []
    property string colourDs4: ""
    property string colourXb: ""
    property string colourDs: ""
    property bool demo: false
    property bool busy: false
    property string problem: ""
    property string note: ""
    property var nextSkin: ({})
    function setEntrance() { return undefined; }
    function entranceOwned() { return false; }
    function refresh() { return undefined; }
    function choose() { return undefined; }
    function describe() { return ({}); }
    function emotePackOwned() { return false; }
    signal changed()
    signal proofsChanged()
}
