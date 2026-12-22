// Written by scripts/appshot/stand-in.py from gui/include/twitch.h (class TwitchClient): do not edit.
// Every property with an empty value of its type; Chiaki.qml sets the demonstration data.
import QtQuick
QtObject {
    property string state: ""
    property string login: ""
    property string userCode: ""
    property string verifyUrl: ""
    property string events: ""
    property string error: ""
    property var subscriptions: []
    property bool channelLive: false
    property bool canWrite: false
    property bool showInRooms: false
    function logIn() { return undefined; }
    function cancelLogIn() { return undefined; }
    function logOut() { return undefined; }
    function openVerify() { return undefined; }
    function copyCode() { return undefined; }
    signal changed()
}
