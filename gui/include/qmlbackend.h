#pragma once

#include "automation.h"
#include "sessionautomation.h"
#include "streamsession.h"
#include "pcsource.h"
#include "discoverymanager.h"
#include "qmlmainwindow.h"
#include "qmlcontroller.h"
#include "qmlsettings.h"

#include <QObject>
#include <QMutex>
#include <QThread>
#include <QJSValue>
#include <QSet>
#include <QUrl>
#include <QFutureWatcher>
#include <QFuture>
#include <QAtomicInteger>
#ifdef CHIAKI_HAVE_WEBENGINE
#include <QQuickWebEngineProfile>
#include <QWebEngineUrlRequestInterceptor>
#endif

class SystemdInhibit;
class PcPortal;
#ifdef Q_OS_MACOS
    class MacWakeSleep;
#elif defined(Q_OS_WINDOWS)
    class WindowsWakeSleep;
#endif

class QmlRegist : public QObject
{
    Q_OBJECT

public:
    QmlRegist(const ChiakiRegistInfo &regist_info, uint32_t log_mask, QObject *parent = nullptr);

signals:
    void log(ChiakiLogLevel level, const QString &msg);
    void failed();
    void success(const RegisteredHost& host);

private:
    static void log_cb(ChiakiLogLevel level, const char *msg, void *user);
    static void regist_cb(ChiakiRegistEvent *event, void *user);

    ChiakiLog chiaki_log;
    ChiakiRegist chiaki_regist;
};

class PsnConnectionWorker : public QObject
{
    Q_OBJECT

public:
    void ConnectPsnConnection(StreamSession *session, const QString &duid, const bool &ps5);

signals:
    void resultReady(const ChiakiErrorCode &err);
};

#ifdef CHIAKI_HAVE_WEBENGINE
class SecUaRequestInterceptor : public QWebEngineUrlRequestInterceptor {
    Q_OBJECT

public:
    SecUaRequestInterceptor(QString version, QObject *p = Q_NULLPTR) : QWebEngineUrlRequestInterceptor(p) { chrome_version = version; };
    void interceptRequest(QWebEngineUrlRequestInfo &info) override {
#ifdef Q_OS_WINDOWS
        info.setHttpHeader("Sec-Ch-Ua", QString("\"Not(A:Brand\";v=\"99\", \"Microsoft Edge\";v=\"%1\", \"Chromium\";v=\"%1\"").arg(chrome_version).toUtf8());
#else
        info.setHttpHeader("Sec-Ch-Ua", QString("\"Not(A:Brand\";v=\"99\", \"Google Chrome\";v=\"%1\", \"Chromium\";v=\"%1\"").arg(chrome_version).toUtf8());
#endif
    }
private:
    QString chrome_version;
};
#endif
class QmlBackend : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QmlMainWindow* window READ qmlWindow CONSTANT)
    Q_PROPERTY(QmlSettings* settings READ qmlSettings CONSTANT)
    /** The local automation interface: why it does not run although it is switched on, else empty. */
    Q_PROPERTY(QString automationProblem READ automationProblem NOTIFY automationProblemChanged)
    // What is drawn on top of the game picture, and the OBS overlay: live values and presets
    Q_PROPERTY(QObject* hud READ hudSettings CONSTANT)
    Q_PROPERTY(QObject* overlayLayout READ overlayLayoutSettings CONSTANT)
    // Going live to Twitch or another RTMP(S) server: settings, key, Go live / Stop, numbers
    Q_PROPERTY(QObject* live READ liveController CONSTANT)
    // Stream scenes (Starting soon, Be right back, ...) for the live stream and for OBS
    Q_PROPERTY(QObject* scenes READ liveScenes CONSTANT)
    // Controller skins: the released ones, which are one's own, one's own look (docs/controller-skins.md)
    Q_PROPERTY(QObject* skins READ liveSkins CONSTANT)
    // The premium emote packs' pictures and sounds (docs/emotes.md)
    Q_PROPERTY(QObject* emotes READ liveEmotes CONSTANT)
    // What decorates nameplates' rings: the project's pictures, fetched and kept (docs/controller-skins.md "Nameplates")
    Q_PROPERTY(QObject* plateArt READ livePlateArt CONSTANT)
    // The premium entrances' drawings and sounds (docs/entrances.md)
    Q_PROPERTY(QObject* entrances READ liveEntrances CONSTANT)
    /** What this computer owns: {items: ["look:<id>", "skin:<id>", ...], all} (the shop's "Yours"; friends are told it). */
    Q_PROPERTY(QVariantMap owned READ owned NOTIFY ownedChanged)
    /** Your game night (gamenight.h): the evening's moments and pictures, across reconnects. */
    Q_PROPERTY(QObject* gameNight READ gameNightObject CONSTANT)
    /** Clips (clips.h): the last 30 seconds kept, and the ones waiting to become a video. */
    Q_PROPERTY(QObject* clips READ clipsObject CONSTANT)
    // The player's Twitch account and its events, and the alerts made of them
    Q_PROPERTY(QObject* twitch READ twitchClient CONSTANT)
    Q_PROPERTY(QObject* alerts READ liveAlerts CONSTANT)
    /** Web pages in the live stream, as OBS' browser sources (websources.h). */
    Q_PROPERTY(QObject* sources READ sourcesObject CONSTANT)
    // What the Twitch channel shows on the game picture: latest follower, goals, poll, chat, ...
    Q_PROPERTY(QObject* twitchElements READ twitchElementsObject CONSTANT)
    /** The viewers' chat of every platform (StreamChat). */
    Q_PROPERTY(QObject* streamChat READ streamChatObject CONSTANT)
    /** Phones, tablets and other windows that show and work this app (companionhost.h). */
    Q_PROPERTY(QObject* companion READ companionObject CONSTANT)
    /** What they see of it, for the scenes' small pictures (appcompanion.h). */
    Q_PROPERTY(QObject* companionPictures READ companionPicturesObject CONSTANT)
    Q_PROPERTY(QObject* viewerActions READ viewerActionsObject CONSTANT)
    // Trying the microphone, the speakers and the webcam on the settings page, outside a session
    Q_PROPERTY(QObject* deviceCheck READ deviceCheckObject CONSTANT)
    // What macOS has to allow (Settings → Permissions); nothing elsewhere
    Q_PROPERTY(QObject* permissions READ permissionsObject CONSTANT)
    /** This computer as a game computer: Settings › Game computer, the start page's card (gamecomputersetup.h). */
    Q_PROPERTY(QObject* thisComputer READ thisComputerObject CONSTANT)
    /** Computers where the app is open but which are no game computers (0.8.1): name, kind, system, address. */
    Q_PROPERTY(QVariantList openApps READ openApps NOTIFY hostsChanged)
    // Mouse and keyboard as a controller: the bindings, how the mouse aims, and trying it (Settings → Keyboard & mouse)
    Q_PROPERTY(QObject* keyMouse READ keyMouseObject CONSTANT)
    // The app updating itself, and the changelog for showing (Settings → Updates & logs)
    Q_PROPERTY(QObject* updater READ updaterObject CONSTANT)
    // The sound of the intro film, kept in step with it by the film itself
    Q_PROPERTY(QObject* introSound READ introSoundObject CONSTANT)
    /** Friends, chats and status (friends.h) */
    Q_PROPERTY(QObject* friends READ friendsObject CONSTANT)
    /** The tray icon, starting in it, notifications (tray.h) */
    Q_PROPERTY(QObject* tray READ trayObject CONSTANT)
    // Whether the display over the game is drawn into the stream scene (true) or sits in a window of its own
    Q_PROPERTY(bool hudInline READ hudInline CONSTANT)
    // A release newer than this build, found by the check at start; empty if there is none
    Q_PROPERTY(QString updateVersion READ updateVersion NOTIFY updateChanged)
    Q_PROPERTY(StreamSession* session READ qmlSession NOTIFY sessionChanged)
    Q_PROPERTY(QList<QmlController*> controllers READ qmlControllers NOTIFY controllersChanged)
    Q_PROPERTY(bool discoveryEnabled READ discoveryEnabled WRITE setDiscoveryEnabled NOTIFY discoveryEnabledChanged)
    /** macOS: the system (Local Network privacy) or a firewall keeps the app from the consoles in its network. */
    Q_PROPERTY(bool localNetworkBlocked READ localNetworkBlocked NOTIFY localNetworkBlockedChanged)
    Q_PROPERTY(QVariantList hosts READ hosts NOTIFY hostsChanged)
    Q_PROPERTY(QVariantList hiddenHosts READ hiddenHosts NOTIFY hiddenHostsChanged)
    Q_PROPERTY(bool autoConnect READ autoConnect NOTIFY autoConnectChanged)
    Q_PROPERTY(bool coplayJoining READ coplayJoining NOTIFY coplayJoiningChanged)
    /** Joining a public room whose host lets each newcomer in: the host has to answer. */
    Q_PROPERTY(bool coplayJoinWaiting READ coplayJoinWaiting NOTIFY coplayJoiningChanged)
    /** Somebody answered who did not show that they made the invite: the host is still looked for. */
    Q_PROPERTY(bool coplayJoinLooking READ coplayJoinLooking NOTIFY coplayJoiningChanged)
    /** In a streamer's viewer queue (docs/viewer-queue.md): ViewerQueueGuest::State() and "link"; empty when not. */
    Q_PROPERTY(QVariantMap coplayQueue READ coplayQueue NOTIFY coplayQueueChanged)
    Q_PROPERTY(bool reconnecting READ reconnecting NOTIFY reconnectingChanged)
    Q_PROPERTY(QString reconnectStatus READ reconnectStatus NOTIFY reconnectingChanged)
    Q_PROPERTY(QString chiakiVersion READ chiakiVersion CONSTANT)
    Q_PROPERTY(QString overlayUrl READ overlayUrl NOTIFY overlayStateChanged)
    Q_PROPERTY(QString overlayError READ overlayError NOTIFY overlayStateChanged)
    Q_PROPERTY(PsnConnectState connectState READ connectState WRITE setConnectState NOTIFY connectStateChanged)
    Q_PROPERTY(QVariantList currentControllerMapping READ currentControllerMapping NOTIFY currentControllerMappingChanged)
    Q_PROPERTY(QString currentControllerType READ currentControllerType NOTIFY currentControllerTypeChanged)
    Q_PROPERTY(bool controllerMappingDefaultMapping READ controllerMappingDefaultMapping NOTIFY controllerMappingDefaultMappingChanged)
    Q_PROPERTY(bool controllerMappingInProgress READ controllerMappingInProgress NOTIFY controllerMappingInProgressChanged)
    Q_PROPERTY(bool controllerMappingAltered READ controllerMappingAltered NOTIFY controllerMappingAlteredChanged)
    Q_PROPERTY(bool enableAnalogStickMapping READ enableAnalogStickMapping WRITE setEnableAnalogStickMapping NOTIFY enableAnalogStickMappingChanged)

public:

    enum class PsnConnectState
    {
        NotStarted,
        WaitingForInternet,
        InitiatingConnection,
        LinkingConsole,
        RegisteringConsole,
        RegistrationFinished,
        DataConnectionStart,
        DataConnectionFinished,
        ConnectFailed,
        ConnectFailedStart,
        ConnectFailedConsoleUnreachable,
    };
    Q_ENUM(PsnConnectState);
    QmlBackend(Settings *settings, QmlMainWindow *window);
    ~QmlBackend();

    QmlMainWindow *qmlWindow() const;
    QmlSettings *qmlSettings() const;
    StreamSession *qmlSession() const;
    QList<QmlController*> qmlControllers() const;

    bool discoveryEnabled() const;
    bool localNetworkBlocked() const { return discovery_manager.GetLocalNetworkBlocked(); }
    void setDiscoveryEnabled(bool enabled);
    void refreshAuth();

    PsnConnectState connectState() const;
    void setConnectState(PsnConnectState connect_state);
    QVariantList hosts() const;

    QVariantList hiddenHosts() const;

    QVariantList currentControllerMapping() const;

    QString currentControllerType() const { return controller_mapping_controller_type; }

    void controllerMappingChangeButton(QString button);

    void controllerMappingUpdate(Controller *controller);

    bool controllerMappingDefaultMapping() const { return controller_mapping_default_mapping; }
    void setControllerMappingDefaultMapping(bool is_default_mapping);

    bool controllerMappingAltered() const { return controller_mapping_altered; }
    void setControllerMappingAltered(bool altered);

    bool controllerMappingInProgress() const  {return controller_mapping_in_progress; }
    void setControllerMappingInProgress(bool is_in_progress);

    bool enableAnalogStickMapping() const { return enable_analog_stick_mapping; }
    void setEnableAnalogStickMapping(bool enabled);

    void finishAutoRegister(const ChiakiRegisteredHost &host);

    bool autoConnect() const;

    void psnConnector();

    void createSession(const StreamSessionConnectInfo &connect_info);

    void psnSessionStart();
    void startSession(bool emit_session_changed = true);

    void checkPsnConnection(const ChiakiErrorCode &err);

    void checkNickname(QString nickname);

    bool closeRequested();

    void setAllowJoystickBackgroundEvents();

    void setIsAppActive();

    void profileChanged();
    bool prepareFrameForPresentation(ChiakiFfmpegFrame &frame, bool use_opengl_renderer);
    void prepareStartupPresentation(bool present_warmup);
    void applyStartupWindowSizing();

    void goToSleep();

    bool zeroCopy()        { return !disable_zero_copy; };
    void disableZeroCopy() { disable_zero_copy = true; };
    void enableZeroCopy()  { disable_zero_copy = false; };

    Q_INVOKABLE void deleteHost(int index);
    Q_INVOKABLE void wakeUpHost(int index, QString nickname = QString());
    Q_INVOKABLE void addManualHost(int index, const QString &address);
    Q_INVOKABLE void hideHost(const QString &mac_string, const QString &host_nickname);
    Q_INVOKABLE void unhideHost(const QString &mac_string);
    Q_INVOKABLE bool registerHost(const QString &host, const QString &psn_id, const QString &pin, const QString &cpin, bool broadcast, int target, const QJSValue &callback);
    /** Play: a session of this computer's own, nobody joins. */
    Q_INVOKABLE void connectToHost(int index, QString nickname = QString());
    /** Host: a session friends join, as set up on the Host page. */
    Q_INVOKABLE void hostConsole(int index, QString nickname = QString());
    // Game computers (docs/game-computer.md, qmlbackend_gc.cpp): among the consoles in hosts,
    // with gameComputer, gcId, kind, paired; played on with connectToHost and hostConsole
    /** Asks it to show a PIN; then gameComputerPinShown, or gameComputerPairFailed. */
    Q_INVOKABLE void pairGameComputer(const QString &id);
    /** Pairs with the PIN it shows; then gameComputerPaired, or gameComputerPairFailed. */
    Q_INVOKABLE void submitGameComputerPin(const QString &id, const QString &pin);
    /** Takes it out of the list, pairing and all; it shows up again while it runs on this network. */
    Q_INVOKABLE void forgetGameComputer(const QString &id);
    /** Asks what it can share; then gameComputerTargets. */
    Q_INVOKABLE void requestGameComputerTargets(const QString &id);
    /** What it shares from now on: one of its windows or screens, or an empty map for its whole screen. */
    Q_INVOKABLE void setGameComputerTarget(const QString &id, const QVariantMap &target);
    /**
     * One that is older than this app (its entry's outdated) and updates itself (updates): asks
     * it to update once nobody plays on it; then gameComputerUpdateAnswer.
     */
    Q_INVOKABLE void updateGameComputer(const QString &id);
    // This computer as the game source (pcsource.h)
    /** The windows and screens that can be shared, as PcSource::Target::ToMap(). */
    Q_INVOKABLE QVariantList pcTargets() const;
    /** The capture devices alone, for a console's picture from a capture card (Host page). */
    Q_INVOKABLE QVariantList cardDevices() const;
    /** Why this computer cannot share a game; empty if it can. */
    Q_INVOKABLE QString pcUnsupported() const;
    /** Why friends cannot play a game on this computer (no controller driver); empty if they can. */
    Q_INVOKABLE QString pcPadsProblem() const;
    /** Whether "Set up controllers" can do it at one click here (VirtualPads::CanSetUp()). */
    Q_INVOKABLE bool pcCanSetUpControllers() const;
    /** Sets up what friends' controllers need, with the system's permission (VirtualPads::SetUp()):
     *  pcControllersSetUp says how it went. */
    Q_INVOKABLE void pcSetUpControllers();
    /** Linux: the command that lets the app add controllers; empty elsewhere. */
    Q_INVOKABLE QString pcFixCommand() const;
    /** The QR code of an address as rows of modules ("0101..."), drawn by a Canvas as the stream scenes draw theirs (LiveScenes::QrRows). */
    Q_INVOKABLE QVariantList qrRows(const QString &url) const;
    Q_INVOKABLE void pcCopyFixCommand() const;
    /** A permission the system wants first (macOS: Screen Recording); empty if none. */
    Q_INVOKABLE QString pcPermission() const;
    Q_INVOKABLE void pcAskPermission() const;
    /** What the Host page says about sharing on this system. */
    Q_INVOKABLE QString pcNote() const;
    /** What the Host page says when a single window is chosen (Windows 10: its yellow border); empty if nothing. */
    Q_INVOKABLE QString pcWindowNote() const;
    /** Why friends' mouse and keyboard cannot reach a game here (macOS: Accessibility); empty if they can. */
    Q_INVOKABLE QString pcKeyMouseProblem() const;
    Q_INVOKABLE void pcAskKeyMouse() const;
    /** What was shared last time, to choose it again. */
    Q_INVOKABLE QVariantMap pcLastTarget() const;
    /** The game in a window or on a screen, for the Host page; empty if none was found. */
    Q_INVOKABLE QString pcGameIn(const QVariantMap &target) const;
    /** The picture a window or screen would give at a height: {width, height, mbps} (each friend's upload). */
    /** This computer's picture: width, height, fps, auto (no Bit rate chosen) and mbps for each friend.
     *  `kbps` is the Host page's Bit rate (0 Auto); without it, the setting's. */
    Q_INVOKABLE QVariantMap pcPicture(const QVariantMap &target, int height, int kbps = -1) const;
    /** This computer's Sound (the Host page, the room panel): the programs that can be heard alone, and why none can (empty: they can). */
    Q_INVOKABLE QVariantList pcSoundPrograms() const;
    Q_INVOKABLE QString pcSoundUnsupported() const;
    /**
     * What a game computer sends at these settings (Settings, Stream quality): "width" (16:9, the
     * shape there may differ), "height", "fps", "auto" (kbps 0), "startMbps" and "maxMbps" (Auto starts
     * there and grows at most to there), "mbps" (a chosen rate), "friendsMbps" (the most while friends are there).
     */
    Q_INVOKABLE QVariantMap gameComputerPicture(int height, int fps, int kbps) const;
    /** Host: share a window or a screen of this computer, as set up on the Host page. */
    Q_INVOKABLE void hostThisComputer(const QVariantMap &target);
    /** A session without a game: the players only talk, see each other and write ("Just talk"). */
    Q_INVOKABLE void hostTalk();
    /**
     * While hosting: another source takes the current one's place and the room stays (the Host page in
     * its "Share something else" way): {kind: "console", index, nickname} (a game computer among them too),
     * {kind: "pc", target}, {kind: "talk"}. The guests wait a moment and come back by themselves, to the
     * room as it was (StreamSession::CoPlayHandOver).
     */
    Q_INVOKABLE void switchSource(const QVariantMap &choice);
    /** A session hosts now, so that another source could take its place (switchSource). */
    Q_INVOKABLE bool canSwitchSource() const;
    /**
     * While hosting one's console: its stream starts anew with another bit rate (kbit/s; 0 Settings' Stream
     * quality), the room staying. A few seconds without a picture; the friends wait and come back by themselves.
     */
    Q_INVOKABLE void restartConsoleStream(int kbps);
    Q_INVOKABLE void stopSession(bool sleep);
    /** Version of the chiaki-ng this app is built on; the app's own is the application version. */
    QString chiakiVersion() const { return QStringLiteral(CHIAKI_VERSION); }
    // Play Together, see qmlbackend_coplay.cpp
    bool coplayJoining() const { return coplay_joining; }
    bool coplayJoinWaiting() const { return coplay_join_waiting; }
    bool coplayJoinLooking() const { return coplay_join_looking && !coplay_join_waiting; }
    /** Stops joining: no more waiting for the host. */
    Q_INVOKABLE void coplayCancelJoin();
    /** Address of the stream overlay for OBS; empty while it is switched off. */
    QString overlayUrl() const;
    QString overlayError() const;
    Q_INVOKABLE void copyOverlayUrl();
    void initOverlay();
    void initDisplays();
    QObject *hudSettings() const;
    QObject *liveController() const;
    QObject *liveScenes() const;
    QObject *liveSkins() const;
    QObject *liveEmotes() const;
    QObject *livePlateArt() const;
    QObject *liveEntrances() const;
    QVariantMap owned() const;
    QObject *gameNightObject() const;
    QObject *clipsObject() const;
    class LiveSkins *LiveSkinsBackend() const { return live_skins; }
    QObject *twitchClient() const;
    QObject *liveAlerts() const;
    QObject *sourcesObject() const;
    QObject *twitchElementsObject() const;
    QObject *streamChatObject() const;
    QObject *companionObject() const;
    QObject *companionPicturesObject() const;
    QObject *viewerActionsObject() const;
    QObject *deviceCheckObject() const;
    QObject *permissionsObject() const;
    QObject *thisComputerObject() const;
    QVariantList openApps() const;
    QObject *keyMouseObject() const;
    QObject *updaterObject() const;
    class KeyMouse *keyMouse() const { return key_mouse; }
    QObject *introSoundObject() const;
    QObject *friendsObject() const;
    QObject *trayObject() const { return tray; }
    /**
     * The friends' backup file: asks where to save it (or which one to open), then saves or
     * restores it. Empty when done, "cancel" when no file was chosen, else what went wrong.
     */
    Q_INVOKABLE QString friendsSaveBackup(const QString &passphrase);
    Q_INVOKABLE QString friendsRestoreBackup(const QString &passphrase);
    QObject *overlayLayoutSettings() const;
    bool hudInline() const;
    QString updateVersion() const { return update_version; }
    /** Asks GitHub for the latest release; see qmlbackend_update.cpp. */
    Q_INVOKABLE void checkForUpdate();
    Q_INVOKABLE void openUpdatePage();
    /** macOS: System Settings at Privacy & Security › Local Network. */
    Q_INVOKABLE void openLocalNetworkSettings();
    /** "Later": the start does not ask about this version again. */
    Q_INVOKABLE void skipUpdate();
    /**
     * Joins a session somebody else shares. Answers with coplayJoinFinished. `known_room` is what
     * the app knows of the room before (title, game, cover), for the stream view's connecting screen.
     */
    Q_INVOKABLE void joinCoPlay(const QString &invite, const QString &name, bool controller_only, const QVariantMap &known_room = QVariantMap());
    QVariantMap coplayQueue() const;
    /** Leaves a streamer's viewer queue (or forgets that the turn is over). */
    Q_INVOKABLE void coplayQueueLeave();
    /**
     * A new private invite, at once also in a private session that runs, or that waits for its console. With `fp` and
     * `name`: of a friend who was just removed or blocked, and who leaves that session first, if they are in.
     */
    Q_INVOKABLE void coplayNewInvite(const QString &fp = QString(), const QString &name = QString());
    /** The name from the chat on our place there is not ours: a new code to type, and the place stays. */
    Q_INVOKABLE void coplayQueueNewCode();
    /** The turn's sounds of the page and the phones: when we are next, and when it is our turn. */
    Q_INVOKABLE void playTurnSound(bool now);
    /**
     * The connection (to the console, or as a guest to the host of a shared session) was
     * lost and the app is getting it back by itself. The stream view stays on screen.
     */
    bool reconnecting() const;
    /** A short text for the user while that goes on. */
    QString reconnectStatus() const;
    /** Gives up on getting the connection back: the session ends. */
    Q_INVOKABLE void cancelReconnect();
    Q_INVOKABLE void sessionGoHome();
    Q_INVOKABLE void enterPin(const QString &pin);
    Q_INVOKABLE QUrl psnLoginUrl() const;
    Q_INVOKABLE bool checkPsnRedirectURL(const QUrl &url) const;
    Q_INVOKABLE bool handlePsnLoginRedirect(const QUrl &url);
    Q_INVOKABLE void stopAutoConnect();
    /** As stopAutoConnect(), and the console is not looked for over PSN either. */
    void cancelAutoConnect();
    Q_INVOKABLE void setConsolePin(int index, QString console_pin);
    /** The same for a registered console by its ID, whether it is on this network or not. */
    Q_INVOKABLE void setConsolePinForMac(const QString &mac, QString console_pin);
    Q_INVOKABLE QString openPsnLink();
    Q_INVOKABLE QString openPlaceboOptionsLink();
    Q_INVOKABLE void initPsnAuth(const QUrl &url, const QJSValue &callback);
    Q_INVOKABLE void psnCancel(bool stop_thread);
    Q_INVOKABLE void refreshPsnToken();
    Q_INVOKABLE void beginControllerMapping(bool reset_mapping);
    Q_INVOKABLE void creatingControllerMapping(bool creating_controller_mapping);
    Q_INVOKABLE void updateButton(int chiaki_button, QString physical_button, int new_index);
    Q_INVOKABLE void controllerMappingSelectButton();
    Q_INVOKABLE void controllerMappingReset();
    Q_INVOKABLE void controllerMappingQuit();
    Q_INVOKABLE void controllerMappingButtonQuit();
    Q_INVOKABLE void controllerMappingApply();
    Q_INVOKABLE void autoRegister();
    /** Registers the console at this place in hosts by the PSN account signed in here (its duid is known). */
    Q_INVOKABLE void registerByPsn(int index);
#if CHIAKI_GUI_ENABLE_STEAM_SHORTCUT
    Q_INVOKABLE void createSteamShortcut(QString shortcutName, QString launchOptions, const QJSValue &callback, QString steamDir);
#endif
#ifdef CHIAKI_HAVE_WEBENGINE
    Q_INVOKABLE void setWebEngineHints(QQuickWebEngineProfile *profile);
    Q_INVOKABLE void clearCookies(QQuickWebEngineProfile *profile);
    /** What the browser sources' pages keep (cookies, their own notes), apart from the PSN login's; made when first used. */
    Q_INVOKABLE QQuickWebEngineProfile *webSourcesProfile();
#endif

signals:
    void ownedChanged();
    void sessionChanged(StreamSession *session);
    void automationProblemChanged();
    /** A session that was running is over for good, as opposed to lost and being reconnected. */
    void sessionEnded();
    void reconnectingChanged();
    void psnConnect(StreamSession *session, const QString &duid, const bool &ps5);
    void showPsnView();
    void connectStateChanged();
    void controllersChanged();
    void currentControllerMappingChanged();
    void currentControllerTypeChanged();
    void controllerMappingInProgressChanged();
    void controllerMappingDefaultMappingChanged();
    void controllerMappingButtonSelected(QString button);
    void controllerMappingAlteredChanged();
    void controllerMappingSteamControllerSelected();
    void enableAnalogStickMappingChanged();
    void discoveryEnabledChanged();
    void localNetworkBlockedChanged();
    void hostsChanged();
    void hiddenHostsChanged();
    void psnTokenChanged();
    void psnCredsExpired();
    void autoConnectChanged();
    void wakeupStartInitiated();
    void wakeupStartFailed();
    void windowTypeUpdated(WindowType type);

    void error(const QString &title, const QString &text);
    /** A session ended by mistake: a plain title, one explaining line, and the technical reason
     *  for whoever helps (empty when the line already is it). */
    void sessionError(const QString &title, const QString &text, const QString &detail);
    /** A session ended by mistake while it was still starting, before its stream view was on the
     *  screen to say so (sharing this computer, a game computer): said on a card instead. */
    void sessionStartFailed(const QString &title, const QString &text, const QString &detail);
    /** pcSetUpControllers() is done: result 0 done, 1 restart the computer first, 2 cancelled,
     *  3 failed; `why` says what went wrong. */
    void pcControllersSetUp(int result, const QString &why);
    void coplayJoiningChanged();
    void coplayQueueChanged();
    void overlayStateChanged();
    void updateChanged();
    /** A newer release exists, and the user has not said "later" to it yet. */
    void updateFound(const QString &version);
    void coplayJoinFinished(bool ok, const QString &message);
    /** A guest's session is over (the host ended it, or removed us): what to say, and the invite to join again with. */
    void coplaySessionOver(const QString &title, const QString &text, const QString &invite);
    void sessionPinDialogRequested();
    void sessionStopDialogRequested();
    void registDialogRequested(const QString &host, bool ps5, const QString &duid);
    /** A game computer shows a PIN now (on its screen when `on_screen`), for `seconds`. */
    void gameComputerPinShown(const QString &id, const QString &name, bool on_screen, int seconds);
    void gameComputerPaired(const QString &id, const QString &name);
    void gameComputerPairFailed(const QString &id, const QString &message);
    /** What it can share (as PcSource::Target::ToMap()), or why there is no list. */
    void gameComputerTargets(const QString &id, const QVariantList &targets, const QString &error);
    /**
     * Its answer to updateGameComputer: 1 it updates once nobody plays, 2 it comes with the app
     * there, 3 it cannot (`text` says why), 0 no answer, -1 it does not know this app any more.
     */
    void gameComputerUpdateAnswer(const QString &id, const QString &name, int answer, const QString &text);
    void psnLoginAccountIdDone(const QString &accountId);
    void psnLoginAccountIdError(const QString &error);

private:
    /** Starts a session with this console; shared if the last start was Host (coplay/host_enabled). */
    void startConsole(int index, QString nickname = QString());
    // Game computers (qmlbackend_gc.cpp)
    QVariantList gameComputerHosts() const;
    /** The game computer at this place of hosts(): its id, else empty (a console). */
    QString gameComputerAt(int index) const;
    QVariantMap gameComputerEntry(const QString &id) const;
    /** Whether a game computer answered from this address (a "console" added by address is one). */
    bool isGameComputerAddress(const QString &address) const;
    QString gameComputerAppName() const;
    void startGameComputer(const QString &id);
    void gameComputerNotPaired(const QString &id);
    /**
     * Control the game computer, switched in a session in a mode: kept for that game computer and that
     * mode (its entry's "desktop" or "desktop_game", a GcDesktop::Choice; gcdesktop.h).
     */
    void rememberGameComputerDesktop(const QString &id, int mode, int choice);
    /** Host: shares what was found (and, on Linux, what the system's screen sharing gave). */
    void startThisComputer(const PcSource::Target &target, std::shared_ptr<PcPortal> portal, int portal_fd, quint32 portal_node);
    /** Linux: the system is asking which window or screen. */
    std::shared_ptr<PcPortal> pc_portal_asking;
    /** switchSource() asked: the next createSession() takes the running one's room over instead of refusing. */
    bool switch_pending = false;
    /** restartConsoleStream(): the console's stream starts anew on purpose (the reconnect's words say so). */
    bool console_restarting = false;
    struct DisplayServer {
        bool valid = false;

        DiscoveryHost discovery_host;
        ManualHost manual_host;
        bool discovered = false;

        PsnHost psn_host;
        QString duid;
        RegisteredHost registered_host;
        bool registered = false;

        QString GetHostAddr() const { return discovered ? discovery_host.host_addr : manual_host.GetHost(); }
        bool IsPS5() const { return discovered ? discovery_host.ps5 :
            (registered ? chiaki_target_is_ps5(registered_host.GetTarget()) : true); }
    };

    DisplayServer displayServerAt(int index) const;
    bool sendWakeup(const DisplayServer &server);
    bool sendWakeup(const QString &host, const QByteArray &regist_key, bool ps5);
    void updateControllers();
    void updateControllerMappings();
    void updateDiscoveryHosts();
    void updatePsnHosts();
    void updatePsnHostsThread();
    void updateAudioVolume();
    void updateRoomMusic();
    void resumeFromSleep();
    uint32_t getStreamShortcut() const;
    void updateStreamShortcut();
    QString getExecutable();
    void teardownSession();
    void dropUnannouncedSession();
    /** The last sessionChanged told of a session. */
    bool session_announced = false;
    void finishSession();
    // Getting a lost console session back, see qmlbackend.cpp
    bool scheduleConsoleReconnect();
    // The room of a console that sleeps (docs/later.md: guests wake the console)
    /** Whether this session's room may stay while its console sleeps (Host page, a console on this network). */
    bool keepRoomAsleepPossible() const;
    /** Ends the console session for a session without a console that keeps the room; false if none could be made. */
    bool enterAsleepRoom();
    /** Wakes the console of the room and hosts it again; who asked, empty for the host. */
    void wakeAsleepConsole(const QString &who);
    /** The console ends with "sleep" while sharing: the room stays (keepRoomAsleepPossible()). */
    bool asleep_room_pending = false;
    /** The console of the room that waits for it, while it sleeps or wakes. */
    std::unique_ptr<StreamSessionConnectInfo> asleep_console;
    void consoleReconnectAttempt();
    void stopConsoleReconnect();

    Settings *settings = {};
    QmlSettings *settings_qml = {};
    /** The local automation interface (docs/automation.md), and the session it answers for. */
    AutomationServer *automation = {};
    std::unique_ptr<SessionAutomation> automation_target;
    QString automation_problem;
    void applyAutomation();
    QString automationProblem() const { return automation_problem; }
    QmlMainWindow *window = {};
    StreamSession *session = {};
    QThread *frame_thread = {};
    QTimer *psn_reconnect_timer = {};
    QTimer *psn_auto_connect_timer = {};
    QTimer *wakeup_start_timer = {};
    QTimer *wakeup_resend_timer = {};
    int psn_reconnect_tries = 0;
    QThread psn_connection_thread;
    PsnConnectState psn_connect_state;
    DiscoveryManager discovery_manager;
    QList<QString> waking_sleeping_nicknames;
    QHash<int, QmlController*> controllers;
    DisplayServer regist_dialog_server;
    StreamSessionConnectInfo session_info = {};
    SystemdInhibit *sleep_inhibit = {};
#ifdef Q_OS_MACOS
    MacWakeSleep *mac_wake_sleep = {};
#elif defined(Q_OS_WINDOWS)
    WindowsWakeSleep *windows_wake_sleep = {};
#endif
    bool controller_mapping_default_mapping = false;
    bool controller_mapping_altered = false;
    bool updating_psn_hosts = false;
    QFutureWatcher<void> psn_hosts_watcher;
    QFuture<void> psn_hosts_future;
    bool disable_zero_copy = false;
    QMutex hw_transfer_state_mutex;
    QSet<int> logged_hw_transfer_formats;
    QSet<int> logged_hw_transfer_failures;
    QAtomicInteger<int> pending_recovered_frame = 0;
    Controller *controller_mapping_controller = {};
    QMap<QString, QStringList> controller_guids_to_update = {};
    int controller_mapping_id = -1;
    QString controller_mapping_controller_guid = "";
    QString controller_mapping_controller_vid_pid = "";
    QString controller_mapping_controller_type = "";
    QMap<QString, QStringList> controller_mapping_controller_mappings = {};
    QMap<QString, QStringList> controller_mapping_applied_controller_mappings = {};
    QMap<QString, QString> controller_mapping_physical_button_mappings = {};
    QMap<QString, QString> controller_mapping_original_controller_mappings = {};
    bool controller_mapping_reset_requested = false;
    bool controller_mapping_in_progress = false;
    bool enable_analog_stick_mapping = false;
    bool resume_session = false;
    // The console session was lost and is being replaced by a new one. In between attempts
    // `session` is the lost one: it stays until its successor takes its place, so that the
    // stream view never sees a time without a session.
    bool console_reconnecting = false;
    // StreamSession::Start() runs (startSession): a session that ends in it ends before its stream
    // view shows, so what went wrong is kept here and said once Start() is back
    bool session_starting = false;
    QString start_error_title, start_error_text, start_error_detail;
    bool console_reconnect_waiting = false;
    int console_reconnect_attempt = 0;
    QElapsedTimer console_reconnect_clock;
    QElapsedTimer console_reconnect_stable;
    QTimer *console_reconnect_timer = {};
    bool coplay_joining = false;
    bool coplay_join_waiting = false;
    bool coplay_join_looking = false;
    std::weak_ptr<coplay::Client> coplay_join_client;
    /** Names this player to a host for as long as the app runs, see coplay::ClientConfig. */
    quint64 coplay_player_id = 0;
    /** What the session was joined with, a room link as it was given: for "Join again". */
    QString coplay_join_text;
    /** A room link is being joined as the invite it leads to: the link is what to join again with. */
    QString coplay_room_link_text;
    /** A streamer's viewer queue we wait in, and what we join with when called (docs/viewer-queue.md). */
    void coplayQueueJoin(const QString &queue, const QString &name, bool controller_only);
    class ViewerQueueGuest *coplay_queue = nullptr;
    QString coplay_queue_link;
    QString coplay_queue_name;
    bool coplay_queue_controller_only = false;
    QString coplay_join_ticket;
    /** Resolves supporters' room links when one is joined (made when first needed). */
    class RoomLinks *room_links = nullptr;
    class OverlayServer *overlay = {};
    /** The update check against this "latest release" address (checkForUpdate). */
    void checkForUpdateAt(const QString &address);
    QString update_version;
    QString update_url;
    /** Update checks under way (one may lead to another: the project's old name). */
    int update_checks_running = 0;
    /**
     * This computer's game computer service asks the app to update itself (appupdatesocket.h): asked
     * on another computer, with this app's Update on the game computer's card there. Nobody needs
     * to be at this one.
     */
    void ListenForUpdateRequests();
    void UpdateUnattended(bool quit_if_nothing);
    /** The check is over: the newest version is put in place, or not, as an update by hand would. */
    void RunUnattendedUpdate();
    class QLocalServer *update_server = nullptr;
    bool unattended_update = false;
    /** The app was started only for it (in the tray): it ends again when there is nothing to put in place. */
    bool unattended_quit = false;
    class PresetSettings *hud_settings = {};
    class LiveController *live_controller = {};
    class LiveScenes *live_scenes = {};
    class LiveSkins *live_skins = {};
    class LiveEmotes *live_emotes = {};
    class LivePlateArt *live_plate_art = {};
    class LiveEntrances *live_entrances = {};
    class GameNight *game_night = {};
    class Clips *clip_shelf = {};
    class TwitchClient *twitch = {};
    class LiveAlerts *live_alerts = {};
    class WebSources *web_sources = {};
    class PageSounds *page_sounds = {};
    class TwitchElements *twitch_elements = {};
    class StreamChat *stream_chat = {};
    class AppCompanion *app_companion = {};
    class CompanionHost *companion_host = {};
    class ViewerActions *viewer_actions = {};
    class DeviceCheck *device_check = {};
    class GameComputerSetup *this_computer = {};
    class MacPermissions *permissions = {};
    class KeyMouse *key_mouse = {};
    class AppUpdater *app_updater = {};
    class IntroSound *intro_sound = {};
    class FriendsClient *friends_client = {};
    QObject *tray = {};
    /** The name and a small picture of the profile, for the friends' card. */
    void updateFriendsProfile();
    void updateFriendsPad();
    /** What this computer owns, told to the friends (docs/friends-protocol.md "Owned"). */
    void updateFriendsOwned();
    QVariantMap owned_last;
    /** Whether friends were on at the last change (updateFriendsOwned once they come on). */
    bool friends_owned_on = false;
    /** Bring your friends: our invite code and how far it is, from the looks server, onto the friend card. */
    void bringRefresh();
    class ShopCodes *bring_shop = {};
    bool bring_asked = false;
    /** What this computer does, for the friends' status: the game, the session to join. */
    void updateFriendsActivity();
    class PresetSettings *overlay_settings = {};
    bool settings_allocd = false;
    HostMAC auto_connect_mac = {};
    QString auto_connect_nickname = "";
    QString wakeup_nickname = "";
    bool wakeup_start = false;
    QMap<QString, PsnHost> psn_hosts = {};
    QMap<QString, PsnHost> psn_nickname_hosts = {};
#ifdef CHIAKI_HAVE_WEBENGINE
    SecUaRequestInterceptor * request_interceptor = {};
    QQuickWebEngineProfile *web_sources_profile = {};
#endif
};
