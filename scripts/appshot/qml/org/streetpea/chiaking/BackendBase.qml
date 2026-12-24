// Written by scripts/appshot/stand-in.py from gui/include/qmlbackend.h (class QmlBackend): do not edit.
// Every property with an empty value of its type; Chiaki.qml sets the demonstration data.
import QtQuick
QtObject {
    property var window: null
    property var settings: null
    property string automationProblem: ""
    property var hud: null
    property var overlayLayout: null
    property var live: null
    property var scenes: null
    property var skins: null
    property var emotes: null
    property var plateArt: null
    property var entrances: null
    property var owned: ({})
    property var gameNight: null
    property var clips: null
    property var twitch: null
    property var alerts: null
    property var sources: null
    property var twitchElements: null
    property var streamChat: null
    property var companion: null
    property var companionPictures: null
    property var viewerActions: null
    property var deviceCheck: null
    property var permissions: null
    property var thisComputer: null
    property var openApps: []
    property var keyMouse: null
    property var updater: null
    property var introSound: null
    property var friends: null
    property var tray: null
    property bool hudInline: false
    property string updateVersion: ""
    property var session: null
    property var controllers: []
    property bool discoveryEnabled: false
    property bool localNetworkBlocked: false
    property var hosts: []
    property var hiddenHosts: []
    property bool autoConnect: false
    property bool coplayJoining: false
    property bool coplayJoinWaiting: false
    property var coplayQueue: ({})
    property bool reconnecting: false
    property string reconnectStatus: ""
    property string chiakiVersion: ""
    property string overlayUrl: ""
    property string overlayError: ""
    property int connectState: 0
    property var currentControllerMapping: []
    property string currentControllerType: ""
    property bool controllerMappingDefaultMapping: false
    property bool controllerMappingInProgress: false
    property bool controllerMappingAltered: false
    property bool enableAnalogStickMapping: false
    function deleteHost() { return undefined; }
    function wakeUpHost() { return undefined; }
    function addManualHost() { return undefined; }
    function hideHost() { return undefined; }
    function unhideHost() { return undefined; }
    function registerHost() { return false; }
    function connectToHost() { return undefined; }
    function hostConsole() { return undefined; }
    function pairGameComputer() { return undefined; }
    function submitGameComputerPin() { return undefined; }
    function forgetGameComputer() { return undefined; }
    function requestGameComputerTargets() { return undefined; }
    function setGameComputerTarget() { return undefined; }
    function updateGameComputer() { return undefined; }
    function pcTargets() { return []; }
    function cardDevices() { return []; }
    function pcUnsupported() { return ""; }
    function pcPadsProblem() { return ""; }
    function pcCanSetUpControllers() { return false; }
    function pcSetUpControllers() { return undefined; }
    function pcFixCommand() { return ""; }
    function qrRows() { return []; }
    function pcCopyFixCommand() { return undefined; }
    function pcPermission() { return ""; }
    function pcAskPermission() { return undefined; }
    function pcNote() { return ""; }
    function pcWindowNote() { return ""; }
    function pcKeyMouseProblem() { return ""; }
    function pcAskKeyMouse() { return undefined; }
    function pcLastTarget() { return ({}); }
    function pcGameIn() { return ""; }
    function pcPicture() { return ({}); }
    function pcSoundPrograms() { return []; }
    function pcSoundUnsupported() { return ""; }
    function gameComputerPicture() { return ({}); }
    function hostThisComputer() { return undefined; }
    function hostTalk() { return undefined; }
    function switchSource() { return undefined; }
    function canSwitchSource() { return false; }
    function restartConsoleStream() { return undefined; }
    function stopSession() { return undefined; }
    function coplayCancelJoin() { return undefined; }
    function copyOverlayUrl() { return undefined; }
    function friendsSaveBackup() { return ""; }
    function friendsRestoreBackup() { return ""; }
    function checkForUpdate() { return undefined; }
    function openUpdatePage() { return undefined; }
    function openLocalNetworkSettings() { return undefined; }
    function skipUpdate() { return undefined; }
    function joinCoPlay() { return undefined; }
    function coplayQueueLeave() { return undefined; }
    function coplayNewInvite() { return undefined; }
    function coplayQueueNewCode() { return undefined; }
    function playTurnSound() { return undefined; }
    function cancelReconnect() { return undefined; }
    function sessionGoHome() { return undefined; }
    function enterPin() { return undefined; }
    function psnLoginUrl() { return ""; }
    function checkPsnRedirectURL() { return false; }
    function handlePsnLoginRedirect() { return false; }
    function stopAutoConnect() { return undefined; }
    function setConsolePin() { return undefined; }
    function setConsolePinForMac() { return undefined; }
    function openPsnLink() { return ""; }
    function openPlaceboOptionsLink() { return ""; }
    function initPsnAuth() { return undefined; }
    function psnCancel() { return undefined; }
    function refreshPsnToken() { return undefined; }
    function beginControllerMapping() { return undefined; }
    function creatingControllerMapping() { return undefined; }
    function updateButton() { return undefined; }
    function controllerMappingSelectButton() { return undefined; }
    function controllerMappingReset() { return undefined; }
    function controllerMappingQuit() { return undefined; }
    function controllerMappingButtonQuit() { return undefined; }
    function controllerMappingApply() { return undefined; }
    function autoRegister() { return undefined; }
    function registerByPsn() { return undefined; }
    function createSteamShortcut() { return undefined; }
    function setWebEngineHints() { return undefined; }
    function clearCookies() { return undefined; }
    function webSourcesProfile() { return null; }
    signal sessionEnded()
    signal psnConnect(var a0, var a1, var a2)
    signal showPsnView()
    signal controllerMappingButtonSelected(var a0)
    signal controllerMappingSteamControllerSelected()
    signal psnTokenChanged()
    signal psnCredsExpired()
    signal wakeupStartInitiated()
    signal wakeupStartFailed()
    signal windowTypeUpdated(var a0)
    signal error(var a0, var a1)
    signal sessionError(var a0, var a1, var a2)
    signal sessionStartFailed(var a0, var a1, var a2)
    signal pcControllersSetUp(var a0, var a1)
    signal overlayStateChanged()
    signal updateChanged()
    signal updateFound(var a0)
    signal coplayJoinFinished(var a0, var a1)
    signal coplaySessionOver(var a0, var a1, var a2)
    signal sessionPinDialogRequested()
    signal sessionStopDialogRequested()
    signal registDialogRequested(var a0, var a1, var a2)
    signal gameComputerPinShown(var a0, var a1, var a2, var a3)
    signal gameComputerPaired(var a0, var a1)
    signal gameComputerPairFailed(var a0, var a1)
    signal gameComputerTargets(var a0, var a1, var a2)
    signal gameComputerUpdateAnswer(var a0, var a1, var a2, var a3)
    signal psnLoginAccountIdDone(var a0)
    signal psnLoginAccountIdError(var a0)
}
