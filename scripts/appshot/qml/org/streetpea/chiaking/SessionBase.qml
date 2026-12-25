// Written by scripts/appshot/stand-in.py from gui/include/streamsession.h (class StreamSession): do not edit.
// Every property with an empty value of its type; Chiaki.qml sets the demonstration data.
import QtQuick
QtObject {
    property string host: ""
    property bool ps5: false
    property string nickname: ""
    property bool connected: false
    property real measuredBitrate: 0
    property real averagePacketLoss: 0
    property bool weakConnection: false
    property var coplayBitrate: ({})
    property var coplayPcSound: ({})
    property bool muted: false
    property bool cantDisplay: false
    property int framesLost: 0
    property bool coplayGuest: false
    property bool pcSource: false
    property bool gameComputer: false
    property string gameComputerName: ""
    property int gameComputerSwitching: 0
    property int gameComputerMode: 0
    property bool gameComputerWaking: false
    property bool gameComputerTakesMic: false
    property string gameComputerPicture: ""
    property bool coplayGuestsSwitchModes: false
    property bool gameComputerDesktop: false
    property bool gameComputerCanPower: false
    property bool gameComputerCanLaunch: false
    property bool gameComputerWakes: false
    property var gameComputerGames: []
    property string gameComputerGamesProblem: ""
    property bool gameComputerGamesLoading: false
    property var gameComputerPlayers: []
    property string pcSourceName: ""
    property string pcSourceKind: ""
    property string gameComputerKind: ""
    property int coplayHostSource: 0
    property var coplayJoinedRoom: ({})
    property string pcPadsProblem: ""
    property bool coplayHosting: false
    property bool coplayMaySleep: false
    property bool coplayPublic: false
    property string coplayRoomTitle: ""
    property string coplayRoomGame: ""
    property string coplayRoomProblem: ""
    property int coplayJoinPolicy: 0
    property bool coplayLocked: false
    property var coplayPending: []
    property string coplayInvite: ""
    property string coplayInviteLan: ""
    property string coplayInvitePublic: ""
    property string coplayInviteIPv6: ""
    property string coplayInviteWeb: ""
    property var coplayInviteCard: ({})
    property string coplayReachText: ""
    property bool coplayReachGood: false
    property bool coplayHadFriend: false
    property int coplayUnreached: 0
    property var coplayHelpSteps: []
    property string coplayHelpMessage: ""
    property var coplayPlayers: []
    property int coplayMixMode: 0
    property var coplayControl: ({})
    property string coplayRoomLink: ""
    property var coplayQueue: ({})
    property string coplayRoomCode: ""
    property int coplayMaxGuests: 0
    property int coplayMaxGuestsLimit: 0
    property bool coplayVideoEnabled: false
    property bool coplayControllerOff: false
    property bool coplayKeyMouseAllowed: false
    property bool coplayKeyMouse: false
    property bool coplayConsoleAsleep: false
    property bool coplayMayWake: false
    property bool coplayTalkOnly: false
    property bool coplayWaking: false
    property bool pictureOff: false
    property bool soundOff: false
    property bool coplayActive: false
    property var coplayEmoteWheel: ({})
    property bool coplayVoiceOn: false
    property bool coplayMicMuted: false
    property bool coplayDeafened: false
    property bool coplayMusicShared: false
    property string coplayMusicTitle: ""
    property string coplayMusicUnsupported: ""
    property var coplayMusicNow: ({})
    property var coplayMusicTracks: []
    property int coplayMusicCurrent: 0
    property bool coplayMusicShuffle: false
    property int coplayMusicRepeat: 0
    property bool coplayMusicFiles: false
    property bool coplayDesktopPossible: false
    property var coplayDesktopGuests: []
    property bool coplayDesktopAllowed: false
    property bool coplayDesktopOn: false
    property bool coplayFriendsDesktop: false
    property bool coplayMusicMayPlay: false
    property var coplayMusicUpNext: []
    property bool coplayMusicMayChoose: false
    property string coplayMusicJam: ""
    property bool coplayCameraOn: false
    property bool coplayCameraSupported: false
    property var coplayTalking: ({})
    property int coplayCamSerial: 0
    property bool coplayReconnecting: false
    property var coplayChat: []
    property var coplayChatMarks: ({})
    property int coplayChatUnread: 0
    property bool coplayChatMentioned: false
    property var coplayPicture: ({})
    function gameComputerSwitchMode() { return undefined; }
    function gameComputerPower() { return undefined; }
    function gameComputerListGames() { return undefined; }
    function gameComputerLaunch() { return undefined; }
    function coplayWake() { return undefined; }
    function coplayStreamPlayers() { return []; }
    function setCoPlayPictureChoice() { return undefined; }
    function setCoPlayOfferSmaller() { return undefined; }
    function setCoPlayBitrate() { return undefined; }
    function setCoPlayPcSound() { return undefined; }
    function coplayNewInvite() { return undefined; }
    function coplayLookForFriends() { return undefined; }
    function coplayStartOver() { return undefined; }
    function coplaySendChat() { return undefined; }
    function coplayDeleteChat() { return undefined; }
    function coplayMarkChatRead() { return undefined; }
    function coplayReact() { return undefined; }
    function coplaySendEmote() { return false; }
    function coplayEmotePacks() { return []; }
    function coplayEmoteSupporter() { return false; }
    function coplayKick() { return undefined; }
    function coplaySetPlayerNumber() { return undefined; }
    function coplaySetKeyMouse() { return undefined; }
    function coplaySetDesktop() { return undefined; }
    function coplayStopDesktop() { return undefined; }
    function coplaySetFriendsDesktop() { return undefined; }
    function coplaySetDesktopOn() { return undefined; }
    function coplayBlock() { return undefined; }
    function coplayAdmit() { return undefined; }
    function coplaySetCanControl() { return undefined; }
    function coplaySetControl() { return undefined; }
    function coplayGiveControl() { return undefined; }
    function coplayEndTurn() { return undefined; }
    function coplayPauseTurns() { return undefined; }
    function coplayExtendTurn() { return undefined; }
    function coplayMoveInTurns() { return undefined; }
    function coplaySetTurnOrder() { return undefined; }
    function coplayCopyInvite() { return undefined; }
    function coplayCopyInviteLan() { return undefined; }
    function coplayCopyInvitePublic() { return undefined; }
    function coplayCopyInviteIPv6() { return undefined; }
    function coplayCopyInviteWeb() { return undefined; }
    function coplaySetPlayerMuted() { return undefined; }
    function coplayMusicPrograms() { return []; }
    function coplayShareMusic() { return undefined; }
    function coplayStopMusic() { return undefined; }
    function coplayMusicChooseFiles() { return undefined; }
    function coplayMusicChooseFolder() { return undefined; }
    function coplayMusicAdd() { return undefined; }
    function coplayMusicPlay() { return undefined; }
    function coplayMusicToggle() { return undefined; }
    function coplayMusicNext() { return undefined; }
    function coplayMusicPrevious() { return undefined; }
    function coplayMusicSeek() { return undefined; }
    function coplayMusicRemove() { return undefined; }
    function coplayMusicMove() { return undefined; }
    function coplayMusicClear() { return undefined; }
    function coplayMusicSetShuffle() { return undefined; }
    function coplayMusicSetRepeat() { return undefined; }
    function coplayMusicPress() { return undefined; }
    function coplayMusicChoose() { return undefined; }
    function coplaySetMusicJam() { return false; }
    function coplaySetSilenced() { return undefined; }
    function coplaySetCamBlocked() { return undefined; }
    function coplaySetChatBlocked() { return undefined; }
    function coplayQueueOn() { return undefined; }
    function coplayQueueSet() { return undefined; }
    function coplayQueueRoundOver() { return undefined; }
    function coplayQueueKeepRound() { return undefined; }
    function coplayQueueRemove() { return undefined; }
    function coplayQueueOwn() { return undefined; }
    function coplayQueueManager() { return undefined; }
    function coplayPadStates() { return ({}); }
    function coplayPressLook() { return undefined; }
    function coplayOwnPlayer() { return ({}); }
    function coplaySetWantInputs() { return undefined; }
    signal coplayChatMessage(var a0)
    signal coplayKnock(var a0, var a1)
    signal coplayEmote(var a0)
    signal clipSavedBy(var a0, var a1)
    signal clipComboPressed()
    signal coplayEmotePackWanted(var a0)
}
