// Written by scripts/appshot/stand-in.py from gui/include/livescenes.h (class LiveScenes): do not edit.
// Every property with an empty value of its type; Chiaki.qml sets the demonstration data.
import QtQuick
QtObject {
    property string current: ""
    property string shown: ""
    property var scenes: []
    property var values: null
    property var data: ({})
    property var musicNotes: ({})
    property var looks: []
    property var storeLooks: []
    property string storeProblem: ""
    property var nextLook: ({})
    property string listening: ""
    property bool listeningBusy: false
    property string listeningShow: ""
    property var weeklyNotice: ({})
    property string look: ""
    property var lockedLook: ({})
    property var theme: ({})
    property string lobbyLayout: ""
    property int lobbyFocus: 0
    function show() { return undefined; }
    function set() { return undefined; }
    function restartCountdown() { return undefined; }
    function fill() { return ""; }
    function obsUrls() { return ({}); }
    function setLobbyLayout() { return undefined; }
    function focusLobby() { return undefined; }
    function copy() { return undefined; }
    function exportObs() { return ""; }
    function chooseMusicFiles() { return undefined; }
    function removeMusicFile() { return undefined; }
    function setLook() { return undefined; }
    function installLook() { return ""; }
    function installLookFile() { return ""; }
    function removeLook() { return undefined; }
    function refreshStore() { return undefined; }
    function installStoreLook() { return undefined; }
    function addStoreLook() { return undefined; }
    function listen() { return undefined; }
    function stopListening() { return undefined; }
    function weeklyNoticeShown() { return undefined; }
    signal sceneChanged()
    signal storeChanged()
    signal looksReleased()
    signal lobbyChanged()
}
