// Written by scripts/appshot/stand-in.py from gui/include/friends.h (class FriendsClient): do not edit.
// Every property with an empty value of its type; Chiaki.qml sets the demonstration data.
import QtQuick
QtObject {
    property bool enabled: false
    property bool online: false
    property string problem: ""
    property string server: ""
    property string defaultServer: ""
    property string link: ""
    property string webLink: ""
    property string friendCode: ""
    property string linkState: ""
    property string linkCode: ""
    property string linkText: ""
    property var devices: []
    property string fingerprint: ""
    property var friends: []
    property var bring: ({})
    property var invite: ({})
    property var requests: []
    property var blocked: []
    property var chats: []
    property int unread: 0
    property string myState: ""
    property string myFree: ""
    property string showStatus: ""
    property bool showGame: false
    property string friendsJoin: ""
    property bool readReceipts: false
    property bool shareOwned: false
    function played() { return undefined; }
    function vouched() { return undefined; }
    function removeDevice() { return undefined; }
    function enable() { return undefined; }
    function disable() { return undefined; }
    function refresh() { return undefined; }
    function lookUp() { return undefined; }
    function isFriendLink() { return false; }
    function sendRequest() { return undefined; }
    function resendRequest() { return undefined; }
    function accept() { return undefined; }
    function decline() { return undefined; }
    function unfriend() { return undefined; }
    function block() { return undefined; }
    function unblock() { return undefined; }
    function setChecked() { return undefined; }
    function newLink() { return undefined; }
    function messages() { return []; }
    function send() { return undefined; }
    function deleteMessage() { return undefined; }
    function mute() { return undefined; }
    function mutedUntil() { return 0; }
    function mentionable() { return []; }
    function sendJoin() { return undefined; }
    function sendGift() { return false; }
    function sendGiftOpened() { return undefined; }
    function giftCatalogue() { return []; }
    function giftCode() { return ({}); }
    function giftKofiUrl() { return ""; }
    function giftWhatOf() { return ""; }
    function peekGift() { return undefined; }
    function markRead() { return undefined; }
    function createGroup() { return ""; }
    function group() { return ({}); }
    function isGroup() { return false; }
    function addToGroup() { return undefined; }
    function removeFromGroup() { return undefined; }
    function setGroupAdmin() { return undefined; }
    function renameGroup() { return undefined; }
    function setGroupAdd() { return undefined; }
    function leaveGroup() { return undefined; }
    function sendPlan() { return undefined; }
    function vote() { return undefined; }
    function react() { return undefined; }
    function readers() { return []; }
    function report() { return undefined; }
    function startLinking() { return undefined; }
    function confirmLinking() { return undefined; }
    function cancelLinking() { return undefined; }
    function joinLink() { return undefined; }
    function saveBackup() { return false; }
    function restoreBackup() { return false; }
    signal vouchDue(var a0, var a1)
    signal changed()
    signal linkLooked(var a0, var a1, var a2, var a3, var a4, var a5)
    signal requestArrived(var a0, var a1)
    signal giftPeeked(var a0, var a1)
    signal messageArrived(var a0, var a1, var a2, var a3)
    signal friendHosting(var a0, var a1, var a2)
}
