// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// ControlTogether for iPhone and iPad: join a friend's session (their link, room code, or a public
// room) and play with them, with a controller or on the glass.

import Combine
import CTCore
import SwiftUI
import UIKit

@main
struct ControlTogetherApp: App {
    @StateObject private var model = AppModel()
    // Friends' news while the app is closed (FriendsNotify): iOS's looks in the background, taps on their notifications
    @UIApplicationDelegateAdaptor(FriendsAppDelegate.self) private var friendsNotify

    var body: some Scene {
        WindowGroup {
            RootView()
                .environmentObject(model)
                .preferredColorScheme(.dark)
                .onOpenURL { url in model.open(url.absoluteString) }
                // Shortcuts, Siri and the icon's quick actions: the desktop's command line and automation (Automation.swift)
                .modifier(AutomationHook(model: model))
                .onReceive(FriendsNotify.shared.$opened.compactMap { $0 }) { chat in
                    FriendsNotify.shared.opened = nil
                    model.friendsOpen = true
                    model.friends.show(chat: chat)
                }
        }
    }
}

final class AppModel: ObservableObject {
    @Published var session: Session?
    @Published var link = ""
    @Published var name: String {
        didSet {
            UserDefaults.standard.set(name, forKey: "name")
            friends.setProfile(name: name, avatar: avatar)
        }
    }
    let pads = Pads()
    /// Our picture as the others get it (JPEG, at most 48 KB), kept in the app's documents.
    @Published var avatar: Data?
    /// The picture we start with: 0 the host decides, 1 the original, 2 the smaller one.
    @Published var picture: Int { didSet { UserDefaults.standard.set(picture, forKey: "picture") } }
    @Published var recent: [Recent] = []
    /// Friends: the page's panel in a web view that lives as long as the app (FriendsWeb).
    let friends = FriendsWeb()
    @Published var friendsOpen = false {
        didSet { syncAway() }
    }
    /// Settings (over the start or the session), kept in UserDefaults.
    @Published var settingsOpen = false {
        didSet {
            if !settingsOpen { sendPad() }
            syncAway()
        }
    }
    let settings = AppSettings()
    /// The intro film over everything: at the first start of a new installation, and from How it works.
    @Published var introOpen = false

    /// The film closed (Skip, or one of its doors: the start page has both what can be shared and the invite).
    func introDone(_ door: String) {
        introOpen = false
        UserDefaults.standard.set("seen", forKey: "intro")
    }
    // Your PS5 or PS4: the consoles registered here, the ones the network shows, a session with one
    let consoleStore = ConsoleStore()
    @Published var myConsoles: [MyConsole] = []
    @Published var finder: ConsoleFinder?
    @Published var consoleSession: ConsoleSession?
    @Published var registering: FoundConsole?
    private var finderWatch: AnyCancellable?
    // The keyboard and the mouse: a controller (the desktop's converter), or the host's own computer's
    private let keypad = ct_keypad_new()
    private var keyPad = PadState()
    private var rawKeys: [UInt8] = []
    private var rawButtons = 0
    private var rawMoveX = 0
    private var rawMoveY = 0
    private var rawWheel = 0
    private var keyTimer: Timer?

    /// The host lets this player use mouse and keyboard on its computer, and a computer's game is shown.
    private var rawKeyMouse: Bool {
        guard let r = session?.room, let me = r.players.first(where: { $0.slot == r.you }) else { return false }
        return me.keyMouse && r.source != 0
    }

    private var keysTaken: Bool { (session != nil || consoleSession != nil) && !settingsOpen && looks == nil && !friendsOpen }
    private func keyNow() -> UInt64 { UInt64(ProcessInfo.processInfo.systemUptime * 1000) }

    func onKey(_ usage: Int, _ down: Bool) {
        guard keysTaken, usage > 0, usage < 256 else { return }
        if rawKeyMouse {
            if down { if !rawKeys.contains(UInt8(usage)) { rawKeys.append(UInt8(usage)) } } else { rawKeys.removeAll { $0 == UInt8(usage) } }
            sendRawKeyMouse()
            return
        }
        if ct_keypad_press(keypad, UInt32(usage), down ? 1 : 0) != 0 { refreshKeyPad() }
    }

    func onMouseMove(_ dx: Double, _ dy: Double) {
        guard keysTaken else { return }
        if rawKeyMouse { rawMoveX += Int(dx); rawMoveY += Int(dy); sendRawKeyMouse(); return }
        ct_keypad_move(keypad, dx, dy, keyNow())
        refreshKeyPad()
    }

    func onMouseButton(_ n: Int, _ down: Bool) {
        guard keysTaken else { return }
        if rawKeyMouse {
            let bit = n == 1 ? 1 : n == 2 ? 2 : 4
            rawButtons = down ? rawButtons | bit : rawButtons & ~bit
            sendRawKeyMouse()
            return
        }
        ct_keypad_press(keypad, UInt32(CT_KEYPAD_MOUSE) + UInt32(n), down ? 1 : 0)
        refreshKeyPad()
    }

    func onWheel(_ notches: Int) {
        guard keysTaken else { return }
        if rawKeyMouse { rawWheel += notches * 120; sendRawKeyMouse(); return }
        ct_keypad_wheel(keypad, Int32(notches), keyNow())
        refreshKeyPad()
    }

    private func refreshKeyPad() {
        keyTimer?.invalidate()
        var p = ct_pad()
        let busy = ct_keypad_state(keypad, keyNow(), &p) != 0
        let now = PadState(buttons: p.buttons, l2: p.l2, r2: p.r2, lx: p.left_x, ly: p.left_y, rx: p.right_x, ry: p.right_y)
        if now != keyPad {
            keyPad = now
            sendPad()
        }
        if busy { keyTimer = Timer.scheduledTimer(withTimeInterval: 0.008, repeats: false) { [weak self] _ in self?.refreshKeyPad() } }
    }

    private func sendRawKeyMouse() {
        session?.keyMouse(buttons: rawButtons, moveX: rawMoveX, moveY: rawMoveY, wheelY: rawWheel, keys: rawKeys, absolute: false, x: 0, y: 0)
    }

    /// Nothing stays held when a game ends or a menu comes in front.
    private func letGoKeyMouse() {
        ct_keypad_release_all(keypad)
        keyPad = PadState()
        rawKeys = []
        rawButtons = 0
    }

    /// Sharing one's own console or game computer with friends from this device.
    @Published var hostShare: HostShare?
    /// Sharing this device's own screen (the broadcast extension).
    lazy var deviceShare: DeviceShare = {
        let d = DeviceShare()
        d.voiceVolume = { [weak self] in Float(self?.settings.voiceVolume ?? 100) / 100 }
        return d
    }()

    func startSharing(_ choice: ShareChoice) {
        guard let s = consoleSession, hostShare == nil else { return }
        let h = HostShare(name: name.isEmpty ? "Player" : name, avatar: avatar, choice: choice, settings: settings, audio: s.audio)
        hostShare = h
        // The music: one's own and a friend's played to the room (OwnMusic), at the Music volume
        s.audio.setVolumes(game: Float(settings.gameVolume) / 100, voices: Float(settings.voiceVolume) / 100,
                           music: Float(settings.musicVolume) / 100)
        // The sound runs from now on, so iOS keeps the app, and the sharing, going in the background
        s.audio.keepRunning()
        h.start(s)
        // The room stays while the console sleeps, where the host wants it; friends ask to wake it
        h.onWake = { [weak self] _ in self?.wakeRoomConsole() }
        h.wakeOwn = { [weak self] in self?.wakeRoomConsole() }
        h.onSlept = { [weak self] who in self?.say("\(who) left and put the console to sleep.") }
        watchConsole(s)
    }

    /// The console sleeps and the room stays (Room stays while it sleeps), and while it is being woken.
    @Published var roomAsleep = false
    @Published var roomWaking = false {
        didSet { hostShare?.waking = roomWaking } // the panel's line says it too
    }
    private var consoleWatch: AnyCancellable?
    private var wakeWatch: AnyCancellable?
    private var wakeFinder: ConsoleFinder?

    /// A short notice on the start page or over the game, gone after a few seconds.
    private func say(_ text: String) {
        notice = text
        DispatchQueue.main.asyncAfter(deadline: .now() + 5) { [weak self] in if self?.notice == text { self?.notice = nil } }
    }

    /**
     * While shared: one's own console's session ends (put to rest, lost) and the room stays, where the
     * host wants it; once a woken console plays again, it is shared in that room.
     */
    private func watchConsole(_ s: ConsoleSession) {
        consoleWatch = s.$state.sink { [weak self, weak s] st in
            guard let self, let s, let h = self.hostShare else { return }
            switch st {
            case .playing:
                guard self.roomAsleep else { return }
                // $state says it before the session has it: shared a moment later
                DispatchQueue.main.async {
                    h.shareAgain(s)
                    self.roomAsleep = false
                    self.roomWaking = false
                }
            case .ended:
                if self.roomAsleep {
                    self.roomWaking = false // it did not wake: the room stays as it was
                } else if self.settings.hostKeepRoomAsleep && !s.away && !s.isComputer {
                    h.setAsleep(true)
                    self.roomAsleep = true
                }
            default:
                break
            }
        }
    }

    /// Wakes the console of the room that stayed (the host, or a friend who asks), then plays it again once it answers.
    func wakeRoomConsole() {
        guard roomAsleep, !roomWaking, hostShare != nil, let old = consoleSession, case .console(let c) = old.target else { return }
        roomWaking = true
        DispatchQueue.global().async { [weak self] in
            if ct_console_wake(c.host, c.ps5 ? 1 : 0, c.key) == 0 {
                DispatchQueue.main.async { self?.say("The console could not be woken from this device.") }
            }
        }
        let f = ConsoleFinder(address: c.host)
        wakeFinder = f
        wakeWatch = f.$found.sink { [weak self] map in
            let ready = map.values.contains { (!c.consoleId.isEmpty && $0.consoleId == c.consoleId || $0.host == c.host) && $0.state == "ready" }
            guard ready else { return }
            DispatchQueue.main.async { self?.resumeRoomConsole(c) }
        }
        DispatchQueue.main.asyncAfter(deadline: .now() + 60) { [weak self, weak f] in
            guard let self, let f, self.wakeFinder === f else { return }
            self.stopWakeWatch()
            self.roomWaking = false
            self.say("The console did not wake up. You and your friends can try again.")
        }
    }

    private func stopWakeWatch() {
        wakeWatch = nil
        wakeFinder?.close()
        wakeFinder = nil
    }

    /// The woken console: a session of its own again, with the same sound (friends' voices and the music go on).
    private func resumeRoomConsole(_ c: MyConsole) {
        guard wakeFinder != nil else { return }
        stopWakeWatch()
        guard roomAsleep, hostShare != nil else { return }
        let old = consoleSession
        let s = ConsoleSession(target: .console(c), height: consoleStore.height, fps: consoleStore.fps, audio: old?.audio)
        s.volume = Float(settings.gameVolume) / 100
        s.audio.setVolumes(game: Float(settings.gameVolume) / 100, voices: Float(settings.voiceVolume) / 100,
                           music: Float(settings.musicVolume) / 100)
        s.onEffect = { [weak self] o in self?.pads.effect(o) }
        s.onRumble = { [weak self] l, r in self?.rumble(l, r) }
        consoleSession = s
        s.begin()
        watchConsole(s)
        old?.close(keepSound: true)
    }

    /// This device's screen for friends: what the broadcast extension is to do, then iOS's window that starts it.
    func shareDevice(_ choice: ShareChoice) {
        let relay = settings.relaySetup
        deviceShare.ask([
            "name": name.isEmpty ? "Player" : name,
            "avatar": avatar?.base64EncodedString() ?? "",
            "policy": choice.policy,
            "web": settings.hostWeb,
            "relay": Int(relay.mode),
            "relayKey": relay.key,
            "room": choice.room,
            "supporter": settings.validSupporterKey,
            "meet": settings.meet,
            "stun": settings.stun,
            // The room controls' and the Network page's (HostShare.roomSetup, in the extension)
            "preview": choice.preview,
            "port": settings.hostPort,
            "webPort": settings.hostWebPort,
            "address": settings.hostAddress,
            "upnp": settings.hostUpnp,
            // One's own servers, and Settings › This device's picture (SettingsPages.swift)
            "meetServer": AppOptions.meetServer,
            "roomsServer": AppOptions.roomsServer,
            "pageServer": AppOptions.pageServer,
            "height": DevicePicture.of(height: AppOptions.deviceHeight, fps: AppOptions.deviceFps, kbps: AppOptions.deviceKbps).height,
            "fps": AppOptions.deviceFps,
            "kbps": DevicePicture.of(height: AppOptions.deviceHeight, fps: AppOptions.deviceFps, kbps: AppOptions.deviceKbps).kbps,
            // Streamer mode: no picture of the screen for the list of public rooms
            "streamer": Streamer.shared.on,
        ])
    }

    func stopSharing() {
        hostShare?.close()
        hostShare = nil
    }

    // Your game computer
    let gcStore = GameComputerStore()
    @Published var myComputers: [MyGameComputer] = []
    @Published var gcFinder: GameComputerFinder?
    @Published var pairingComputer: FoundGameComputer?
    private var gcFinderWatch: AnyCancellable?
    var appName: String { "ControlTogether on \(UIDevice.current.name)" }

    func playComputer(_ g: MyGameComputer) {
        stopFinder()
        touch = PadState()
        sentKind = -1
        playInput.reset()
        ownConsole = nil
        let s = ConsoleSession(target: .gameComputer(g, appId: gcStore.appId, appName: appName), height: consoleStore.height, fps: consoleStore.fps)
        s.volume = Float(settings.gameVolume) / 100
        s.onEffect = { [weak self] o in self?.pads.effect(o) }
        s.onRumble = { [weak self] l, r in self?.rumble(l, r) }
        consoleSession = s
        s.begin()
        UIApplication.shared.isIdleTimerDisabled = true
    }

    func forgetComputer(_ g: MyGameComputer) { myComputers = gcStore.forget(g) }

    func keepComputer(_ g: MyGameComputer) {
        myComputers = gcStore.keep(g)
        pairingComputer = nil
    }

    /// Looking for consoles (and at an address typed); iOS asks first whether the app may.
    func startFinder(address: String) {
        stopFinder()
        let gf = GameComputerFinder(address: address)
        gcFinder = gf
        gcFinderWatch = gf.$found.sink { [weak self] map in
            for g in map.values { self?.gcStore.moved(id: g.id, address: g.address) }
        }
        let f = ConsoleFinder(address: address)
        guard f.works else { return }
        finder = f
        finderWatch = f.$found.sink { [weak self] map in
            guard let self else { return }
            for c in map.values where !c.consoleId.isEmpty { self.consoleStore.moved(id: c.consoleId, host: c.host) }
            let list = self.consoleStore.list
            if list != self.myConsoles { self.myConsoles = list }
        }
    }

    func stopFinder() {
        finderWatch = nil
        finder?.close()
        finder = nil
        gcFinderWatch = nil
        gcFinder?.close()
        gcFinder = nil
    }

    /// What one's own console said it plays when it was last seen on the network (for a shared room).
    var playingSeen: FoundConsole?

    /// Plays one's own console: on the network or at its address, or away from home through PSN (PsnAway).
    func playConsole(_ c: MyConsole, away: Bool = false) {
        guard let target = away ? PsnAway.shared.target(for: c) : ConsoleSession.Target.console(c) else { return }
        playingSeen = finder?.found.values.first { (!$0.consoleId.isEmpty && $0.consoleId == c.consoleId) || $0.host == c.host }
        stopFinder()
        touch = PadState()
        sentKind = -1
        playInput.reset()
        // Reconnect by itself: on the network, not through PSN
        if case .console = target { ownConsole = c } else { ownConsole = nil }
        let s = ConsoleSession(target: target, height: consoleStore.height, fps: consoleStore.fps)
        s.volume = Float(settings.gameVolume) / 100
        s.onEffect = { [weak self] o in self?.pads.effect(o) }
        s.onRumble = { [weak self] l, r in self?.rumble(l, r) }
        consoleSession = s
        s.begin()
        watchOwn(s)
        UIApplication.shared.isIdleTimerDisabled = true
    }

    func leaveConsole() {
        stopReconnect()
        stopAsk = nil
        ownConsole = nil
        ownWatch = nil
        consoleWatch = nil
        stopWakeWatch()
        roomAsleep = false
        roomWaking = false
        stopSharing()
        letGoKeyMouse()
        pads.clearEffects()
        consoleSession?.close()
        consoleSession = nil
        UIApplication.shared.isIdleTimerDisabled = false
    }

    func wakeConsole(_ c: MyConsole) {
        notice = "Waking \(c.name.isEmpty ? "the console" : c.name)…"
        DispatchQueue.global().async { _ = ct_console_wake(c.host, c.ps5 ? 1 : 0, c.key) }
        DispatchQueue.main.asyncAfter(deadline: .now() + 3) { [weak self] in self?.notice = nil }
    }

    func forgetConsole(_ c: MyConsole) { myConsoles = consoleStore.forget(c) }

    func keepConsole(_ c: MyConsole) {
        myConsoles = consoleStore.keep(c)
        registering = nil
    }

    /// Controller skins (web/looks.html), over the start, the settings or the session.
    @Published var looks: LooksWeb?
    /// The display on the game picture (web/hud.html), while in a session.
    @Published var hud: HudWeb?
    /// The session's menu or chat is in front of the game.
    var front = false {
        didSet { syncAway() }
    }
    private var hudWatch: [AnyCancellable] = []

    func openLooks() {
        if looks == nil {
            let l = LooksWeb(settings: settings)
            l.onClose = { [weak self] in self?.closeLooks() }
            looks = l
        }
        syncAway()
    }

    func closeLooks() {
        looks?.close()
        looks = nil
        sendPad()
        syncAway()
    }

    private func startHud(_ s: Session) {
        stopHud()
        let h = HudWeb()
        h.onWant = { [weak s] on in s?.wantInputs(on) }
        h.start()
        hud = h
        s.attach(h)
        var seen = 0
        hudWatch = [
            s.$speaking.sink { [weak h] in h?.talking($0) },
            s.$chat.sink { [weak h] list in
                for line in list where line.seq > seen && !line.own && !line.history { h?.chat(slot: line.slot, name: line.name, text: line.text) }
                seen = max(seen, list.last?.seq ?? 0)
            },
        ]
        syncAway()
    }

    private func stopHud() {
        hudWatch.removeAll()
        session?.attach(nil)
        hud?.close()
        hud = nil
    }

    /// The display steps back while something of the app's is in front of the game.
    func syncAway() {
        hud?.away(front || settingsOpen || friendsOpen || looks != nil)
    }

    /// The Controller shape chosen in Controller skins, while a controller is held; else the one held.
    private func shownKind() -> Int32 {
        let held = pads.kind
        if held == Int32(CT_CONTROLLER_NONE) { return held }
        switch settings.shape {
        case "ds": return Int32(CT_CONTROLLER_DUALSENSE)
        case "ds4": return Int32(CT_CONTROLLER_DUALSHOCK4)
        case "xb": return Int32(CT_CONTROLLER_XBOX)
        default: return held
        }
    }
    @Published var friendsNews = 0
    @Published var notice: String?
    private var friendLink = ""
    private var watch: AnyCancellable?
    private static var avatarURL: URL {
        FileManager.default.urls(for: .documentDirectory, in: .userDomainMask)[0].appendingPathComponent("avatar.jpg")
    }
    private var touch = PadState()
    private var sentKind: Int32 = -1
    private(set) var lastInvite = ""

    /// Random and the same for this installation: the host gives us our place back after a drop.
    let playerId: UInt64 = {
        let stored = UInt64(UserDefaults.standard.string(forKey: "player_id") ?? "") ?? 0
        if stored != 0 { return stored }
        let made = UInt64.random(in: 1...UInt64.max)
        UserDefaults.standard.set(String(made), forKey: "player_id")
        return made
    }()

    init() {
        // The log and the newer settings (SettingsPages.swift)
        AppOptions.registerDefaults()
        PlaySettings.registerDefaults() // the desktop's session settings (SessionSettings.swift)
        AppLog.start()
        // The intro film by itself once, at the first start of a new installation (one from before the film has seen it)
        let firstStart = UserDefaults.standard.string(forKey: "name") == nil && UserDefaults.standard.data(forKey: "recent") == nil
        if UserDefaults.standard.string(forKey: "intro") == nil {
            UserDefaults.standard.set(firstStart ? "pending" : "seen", forKey: "intro")
        }
        name = UserDefaults.standard.string(forKey: "name") ?? UIDevice.current.name
        picture = UserDefaults.standard.integer(forKey: "picture")
        avatar = try? Data(contentsOf: Self.avatarURL)
        recent = Recent.load()
        myConsoles = consoleStore.list
        myComputers = gcStore.list
        pads.onKey = { [weak self] in self?.onKey($0, $1) }
        pads.onMouseMove = { [weak self] in self?.onMouseMove($0, $1) }
        pads.onMouseButton = { [weak self] in self?.onMouseButton($0, $1) }
        pads.onWheel = { [weak self] in self?.onWheel($0) }
        pads.onChange = { [weak self] state in
            guard let self else { return }
            self.sendPad()
            self.looks?.pad(state, kind: self.pads.kind)
        }
        friends.onJoin = { [weak self] invite in
            guard let self else { return }
            self.friendsOpen = false
            if self.session != nil { self.leave() }
            self.join(invite)
        }
        friends.onCount = { [weak self] news in self?.friendsNews = news }
        friends.onClose = { [weak self] in self?.friendsOpen = false }
        friends.onEvent = { [weak self] line in
            guard let self, !self.friendsOpen else { return }
            self.notice = line
            DispatchQueue.main.asyncAfter(deadline: .now() + 5) { if self.notice == line { self.notice = nil } }
        }
        friends.onReady = { [weak self] in
            guard let self else { return }
            self.friends.setProfile(name: self.name, avatar: self.avatar)
            self.friends.setPlaying(self.session != nil ? "" : nil)
            if !self.friendLink.isEmpty { self.friendsOpen = true; self.friends.showLink(self.friendLink); self.friendLink = "" }
        }
        // Friends start with the app, so that their news and messages come while it is open
        DispatchQueue.main.async { [weak self] in
            self?.friends.start()
            // Once a day: whether a newer version is out (Settings › Updates says where)
            ReleaseCheck.shared.checkDaily { [weak self] line in
                self?.notice = line
                DispatchQueue.main.asyncAfter(deadline: .now() + 8) { if self?.notice == line { self?.notice = nil } }
            }
            if CommandLine.arguments.contains("--friends") { self?.openFriends() }
            if CommandLine.arguments.contains("--settings") { self?.settingsOpen = true } // the tests' way in
            if CommandLine.arguments.contains("--looks") {
                self?.openLooks()
                if CommandLine.arguments.contains("--looks-skins") { self?.looks?.showAtReady = "Controller skins" }
            }
        }
        // The film by itself at the first start (the tests open their own page instead)
        let testing = CommandLine.arguments.contains { $0.hasPrefix("--") }
        introOpen = !testing && UserDefaults.standard.string(forKey: "intro") == "pending"
        startSessionSettings()
    }

    private var webcam: Webcam?

    /// Our webcam for the others (iOS asks for the camera the first time).
    func camera(_ on: Bool) {
        guard let s = session else { return }
        s.setCamera(on)
        if on {
            if webcam == nil { webcam = Webcam() }
            webcam?.onFrame = { [weak s] jpeg in s?.sendCam(jpeg) }
            webcam?.start()
        } else {
            webcam?.stop()
        }
    }

    func openFriends() {
        friendsOpen = true
        friends.show()
    }

    func open(_ text: String) {
        if text.contains("#f=") { // a friend link: Friends open at it
            if friends.ready { friendsOpen = true; friends.showLink(text) } else { friendLink = text }
            return
        }
        guard Rooms.isInvite(text) else { return }
        if session == nil { join(text) } else { link = Rooms.shown(text) }
    }

    func join(_ invite: String) {
        stopFinder()
        session?.close()
        lastInvite = invite
        link = ""
        touch = PadState()
        sentKind = -1
        playInput.reset()
        let s = Session(invite: invite, name: name.isEmpty ? "Player" : name, playerId: playerId, controller: shownKind(),
                        avatar: avatar, picture: Int32(picture), meet: settings.meet, stun: settings.stun, look: settings.ownLook())
        s.controllerOnly = AppOptions.controllerOnly
        session = s
        applyVolumes()
        startHud(s)
        s.onRumble = { [weak self] l, r in self?.rumble(l, r) }
        s.onEffect = { [weak self] o in self?.pads.effect(o) }
        s.begin()
        friends.setPlaying("")
        // In: the session goes into Recent sessions with its host's name
        watch = s.$room.compactMap { $0?.hostName }.filter { !$0.isEmpty }.first().sink { [weak self] host in
            self?.recent = Recent.remember(invite: invite, host: host)
        }
        watchGuest(s)
        UIApplication.shared.isIdleTimerDisabled = true
    }

    /// `resting`: and the host's console to rest, where the host lets us (General › Closing the stream).
    func leave(resting: Bool = false) {
        stopReconnect()
        stopAsk = nil
        guestWatch = nil
        letGoKeyMouse()
        pads.clearEffects()
        webcam?.stop()
        stopHud()
        session?.close(resting: resting)
        session = nil
        friends.setPlaying(nil)
        UIApplication.shared.isIdleTimerDisabled = false
    }

    func again() {
        let invite = lastInvite
        leave()
        join(invite)
    }

    /// A picture from the photo library: square from its middle, 256 points, JPEG of at most 48 KB.
    func setAvatar(_ data: Data) {
        guard let image = UIImage(data: data) else { return }
        let side = min(image.size.width, image.size.height)
        var size: CGFloat = 256
        var quality: CGFloat = 0.88
        var out = Data()
        while true {
            let renderer = UIGraphicsImageRenderer(size: CGSize(width: size, height: size), format: {
                let f = UIGraphicsImageRendererFormat(); f.scale = 1; return f }())
            let square = renderer.image { _ in
                let scale = size / side
                image.draw(in: CGRect(x: -(image.size.width - side) / 2 * scale, y: -(image.size.height - side) / 2 * scale,
                                      width: image.size.width * scale, height: image.size.height * scale))
            }
            out = square.jpegData(compressionQuality: quality) ?? Data()
            if out.count <= 48 * 1024 || size <= 96 { break }
            if quality > 0.6 { quality -= 0.1 } else { size -= 32 }
        }
        try? out.write(to: Self.avatarURL)
        avatar = out
        friends.setProfile(name: name, avatar: out)
    }

    func clearAvatar() {
        try? FileManager.default.removeItem(at: Self.avatarURL)
        avatar = nil
    }

    /// The settings' volumes into the session, at once while it plays.
    func applyVolumes() {
        session?.setVolumes(game: Float(settings.gameVolume) / 100, voices: Float(settings.voiceVolume) / 100,
                            music: Float(settings.musicVolume) / 100)
    }

    /// The console's rumble at the strength chosen in the settings.
    func rumble(_ left: Int, _ right: Int) {
        let level = settings.rumbleLevel
        pads.rumble(AppSettings.rumble(level, left), AppSettings.rumble(level, right))
    }

    func tryRumble() {
        rumble(160, 160)
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.45) { [weak self] in self?.rumble(0, 0) }
    }

    func setTouch(_ p: PadState) {
        touch = p
        sendPad()
    }

    private func sendPad() {
        let c = consoleSession
        let s = session
        guard c != nil || s != nil, !settingsOpen, looks == nil else { return }
        let kind = shownKind()
        if kind != sentKind {
            sentKind = kind
            if let c { c.setController(kind) } else { s?.setController(kind) }
        }
        // The stream menu's buttons, the D-pad as a finger on the touchpad, nothing while another app is in front
        // (SessionSettings.swift); the menu open, the controller moves around it and the game gets nothing
        let held = pads.state.merged(touch).merged(keyPad)
        let menuOpen = menuFront || stopAsk != nil
        focusInput(held, open: menuOpen)
        let pad = playInput.process(held, now: UInt64(ProcessInfo.processInfo.systemUptime * 1000), inFront: inFront, toGame: !menuOpen)
        if let c { c.setPadFull(pad) } else { s?.setPadFull(pad) }
        if playInput.busy && padTimer == nil {
            padTimer = Timer.scheduledTimer(withTimeInterval: 0.01, repeats: false) { [weak self] _ in
                guard let self else { return }
                self.padTimer = nil
                if self.playInput.busy { self.sendPad() }
            }
        }
    }

    // ---- The desktop's session settings (SessionSettings.swift, SettingsSession.swift, SessionViews.swift): the
    // controller on its way, the stream menu's buttons, Closing the stream, Reconnect by itself, When this
    // device sleeps

    private let playInput = PlayInput()
    /// The app is the one in front (Controllers › Also when another window is in front).
    private var inFront = true
    /// The stream menu is open over the game: the controller moves around it.
    var menuFront = false {
        didSet { if menuFront != oldValue { sendPad() } }
    }
    private var padTimer: Timer?
    /// Closing the stream: the question while it is asked.
    @Published var stopAsk: StopAsk? {
        didSet { if (stopAsk == nil) != (oldValue == nil) { sendPad() } }
    }
    /// Reconnect by itself: what it waits for (nil: nothing), and whether as a guest.
    @Published private(set) var reconnectNote: String?
    @Published private(set) var reconnectGuest = false
    private var reconnectTask: Task<Void, Never>?
    /// One's own console played on the network (Reconnect by itself gets it back).
    private var ownConsole: MyConsole?
    private var guestWatch: AnyCancellable?
    private var ownWatch: AnyCancellable?
    private var sessionSettingsWatch: [AnyCancellable] = []

    private func startSessionSettings() {
        let center = NotificationCenter.default
        sessionSettingsWatch = [
            center.publisher(for: UIApplication.didBecomeActiveNotification).sink { [weak self] _ in self?.frontChanged(true) },
            center.publisher(for: UIApplication.willResignActiveNotification).sink { [weak self] _ in self?.frontChanged(false) },
            // When this device sleeps: it locks while one's own console plays
            center.publisher(for: UIApplication.protectedDataWillBecomeUnavailableNotification).sink { [weak self] _ in self?.deviceLocks() },
            // A taught Mic button: as a guest, the voice chat's mute while talking
            StreamMenu.shared.$mic.dropFirst().sink { [weak self] _ in
                guard let s = self?.session, s.talking else { return }
                s.mute(!s.muted)
            },
        ]
    }

    private func frontChanged(_ on: Bool) {
        guard inFront != on else { return }
        inFront = on
        if session != nil || consoleSession != nil { sendPad() }
    }

    // The controller in the open menu (PadFocus): D-pad or left stick move, Cross presses, Circle goes back
    private var focusSeen: UInt32 = 0
    private var focusStick = (x: 0, y: 0)
    private var focusOpen = false

    private func focusInput(_ p: PadState, open: Bool) {
        let fresh = p.buttons & ~focusSeen
        let sx = p.lx > 20000 ? 1 : p.lx < -20000 ? -1 : 0
        let sy = p.ly > 20000 ? 1 : p.ly < -20000 ? -1 : 0
        let stickBefore = focusStick
        let wasOpen = focusOpen
        focusSeen = p.buttons
        focusStick = (sx, sy)
        focusOpen = open
        // Only presses after it opened count (not the buttons that opened it)
        guard open, wasOpen else { return }
        let f = PadFocus.shared
        func hit(_ b: Int) -> Bool { fresh & UInt32(b) != 0 }
        if hit(Int(CT_BUTTON_DPAD_UP)) || (sy == -1 && stickBefore.y != -1) { f.move(0, -1) }
        if hit(Int(CT_BUTTON_DPAD_DOWN)) || (sy == 1 && stickBefore.y != 1) { f.move(0, 1) }
        if hit(Int(CT_BUTTON_DPAD_LEFT)) || (sx == -1 && stickBefore.x != -1) { f.move(-1, 0) }
        if hit(Int(CT_BUTTON_DPAD_RIGHT)) || (sx == 1 && stickBefore.x != 1) { f.move(1, 0) }
        if hit(Int(CT_BUTTON_CROSS)) { f.press() }
        if hit(Int(CT_BUTTON_CIRCLE)) { f.back() }
    }

    /// Leaving a friend's session: Closing the stream asks first, where the host lets us put its console to rest.
    func askLeave() {
        guard let s = session, let r = s.room else { return leave() }
        // As the desktop: a guest is asked (Ask me or Rest mode), never sent to rest without it
        guard reconnectNote == nil, s.phase == .playing, r.me?.maySleep == true, PlaySettings.closing != PlaySettings.closeLeaveOn else {
            return leave()
        }
        stopAsk = StopAsk(guest: true, alone: r.players.filter { !$0.host }.count <= 1, hostName: r.hostName, consoleName: "")
    }

    /// Leaving one's own console: Closing the stream (Ask me, Rest mode, Leave it on); a game computer just ends.
    func askLeaveConsole() {
        guard let c = consoleSession, reconnectNote == nil, c.console, !roomAsleep, c.state == .playing else { return leaveConsole() }
        switch PlaySettings.closing {
        case PlaySettings.closeAsk:
            var name = "your \(c.label)"
            switch c.target {
            case .console(let m), .away(let m, _, _, _): if !m.name.isEmpty { name = m.name }
            default: break
            }
            stopAsk = StopAsk(guest: false, alone: true, hostName: "", consoleName: name)
        case PlaySettings.closeRest:
            restThenLeave(c)
        default:
            leaveConsole()
        }
    }

    /// The stop question answered: Rest mode or not; the session ends either way.
    func stopAnswered(rest: Bool) {
        guard let a = stopAsk else { return }
        stopAsk = nil
        if a.guest {
            leave(resting: rest)
        } else if rest, let c = consoleSession {
            restThenLeave(c)
        } else {
            leaveConsole()
        }
    }

    /// Rest mode, then the session ends: once the console said so, or after three seconds.
    private func restThenLeave(_ c: ConsoleSession) {
        c.sleep()
        var done = false
        var watch: AnyCancellable?
        let finish = { [weak self] in
            guard !done else { return }
            done = true
            watch?.cancel()
            if self?.consoleSession === c { self?.leaveConsole() }
        }
        watch = c.$state.sink { st in
            if case .ended = st { DispatchQueue.main.async { finish() } }
        }
        DispatchQueue.main.asyncAfter(deadline: .now() + 3) { finish() }
    }

    /// When this device sleeps: Rest mode puts one's own console to rest and ends the session (not while friends play on it).
    private func deviceLocks() {
        guard PlaySettings.whenLocked == PlaySettings.closeRest, let c = consoleSession, c.console, hostShare == nil, c.state == .playing else { return }
        AppLog.info("The device locked: the console to rest (When this device sleeps)")
        // iOS lets the app finish this in the background
        var task = UIBackgroundTaskIdentifier.invalid
        task = UIApplication.shared.beginBackgroundTask { UIApplication.shared.endBackgroundTask(task) }
        restThenLeave(c)
        DispatchQueue.main.asyncAfter(deadline: .now() + 4) { UIApplication.shared.endBackgroundTask(task) }
    }

    private func stopReconnect() {
        reconnectTask?.cancel()
        reconnectTask = nil
        reconnectNote = nil
    }

    /// As a guest: the connection lost (or the host getting its console back), and Reconnect by itself joins again.
    private func watchGuest(_ s: Session) {
        guestWatch = s.$phase.sink { [weak self, weak s] p in
            guard let self, let s, case .ended(let reason) = p else { return }
            DispatchQueue.main.async {
                guard self.session === s, PlaySettings.reconnect, self.reconnectTask == nil else { return }
                guard reason == Int32(CT_END_LOST) || reason == Int32(CT_END_HOST_RECONNECTING) else { return }
                self.rejoin(hostReconnecting: reason == Int32(CT_END_HOST_RECONNECTING))
            }
        }
    }

    /// As the desktop: every two seconds for a minute and a half (first a moment's wait while the host gets its console back).
    private func rejoin(hostReconnecting: Bool) {
        let invite = lastInvite
        reconnectGuest = true
        reconnectNote = hostReconnecting ? "The host lost its console — waiting for it to come back…" : "Connection to the host lost — reconnecting…"
        AppLog.info("Joining again by itself" + (hostReconnecting ? " (the host gets its console back)" : ""))
        reconnectTask = Task { @MainActor [weak self] in
            let until = Date().addingTimeInterval(90)
            if hostReconnecting { try? await Task.sleep(nanoseconds: 1_500_000_000) }
            while !Task.isCancelled && Date() < until {
                guard let self else { return }
                self.join(invite)
                guard let s = self.session else { break }
                var result = Phase.connecting
                for await p in s.$phase.values where p != .connecting {
                    result = p
                    break
                }
                if Task.isCancelled { return }
                if result == .playing || result == .waiting {
                    self.reconnectNote = nil
                    self.reconnectTask = nil
                    return
                }
                if case .ended(let r) = result, r == Int32(CT_END_HOST_ENDED) || r == Int32(CT_END_REMOVED) { break }
                try? await Task.sleep(nanoseconds: 2_000_000_000)
            }
            // Given up: the last try's screen says why
            if !Task.isCancelled {
                self?.reconnectNote = nil
                self?.reconnectTask = nil
            }
        }
    }

    /// One's own console: Reconnect by itself after a loss (on the network, not through PSN, not while shared).
    private func watchOwn(_ c: ConsoleSession) {
        ownWatch = c.$state.sink { [weak self, weak c] st in
            guard let self, let c, case .ended = st else { return }
            DispatchQueue.main.async {
                guard self.consoleSession === c, c.lost, PlaySettings.reconnect, self.reconnectTask == nil, let mc = self.ownConsole,
                      c.console, !c.away, self.hostShare == nil else { return }
                self.reconnectConsole(mc)
            }
        }
    }

    /// As the desktop: tries after 1.5, 2.5, 4, 6, then every 8 seconds, for a minute.
    private func reconnectConsole(_ mc: MyConsole) {
        reconnectGuest = false
        reconnectNote = "Connection lost — reconnecting…"
        AppLog.info("Connecting to the console again by itself")
        reconnectTask = Task { @MainActor [weak self] in
            let until = Date().addingTimeInterval(60)
            let waits: [UInt64] = [1500, 2500, 4000, 6000, 8000]
            var i = 0
            while !Task.isCancelled {
                try? await Task.sleep(nanoseconds: waits[min(i, waits.count - 1)] * 1_000_000)
                i += 1
                guard let self, !Task.isCancelled, Date() < until, self.ownConsole != nil else { break }
                let old = self.consoleSession
                let s = ConsoleSession(target: .console(mc), height: self.consoleStore.height, fps: self.consoleStore.fps)
                s.volume = Float(self.settings.gameVolume) / 100
                s.onEffect = { [weak self] o in self?.pads.effect(o) }
                s.onRumble = { [weak self] l, r in self?.rumble(l, r) }
                self.playInput.reset()
                self.sentKind = -1
                old?.close()
                self.consoleSession = s
                s.begin()
                var result = ConsoleSession.State.connecting
                for await st in s.$state.values where st != .connecting {
                    result = st
                    break
                }
                if Task.isCancelled { return }
                if case .ended = result { continue }
                self.reconnectNote = nil
                self.reconnectTask = nil
                self.watchOwn(s)
                return
            }
            if !Task.isCancelled {
                self?.reconnectNote = nil
                self?.reconnectTask = nil
            }
        }
    }
}

struct RootView: View {
    @EnvironmentObject var model: AppModel

    var body: some View {
        ZStack {
            if let console = model.consoleSession {
                // A console woken in the room that stayed is a session of its own: its picture anew
                ConsolePlayView(session: console, pads: model.pads).id(ObjectIdentifier(console))
            } else if let session = model.session {
                PlayView(session: session, pads: model.pads)
            } else {
                HomeView()
            }
            if let r = model.registering {
                RegisterView(console: r)
            }
            if let p = model.pairingComputer {
                PairView(computer: p)
            }
            if let hud = model.hud {
                HudLayer(web: hud)
            }
            if model.settingsOpen {
                SettingsView()
            }
            // Closing the stream's question, Reconnect by itself's note, the teach dialog (SessionViews.swift)
            SessionOverlays()
            if let looks = model.looks {
                LooksView(web: looks)
                    .ignoresSafeArea(edges: .bottom)
                    .background(Ct.ground.ignoresSafeArea())
            }
            if model.friendsOpen {
                GeometryReader { geo in
                    let side = model.session != nil && geo.size.width >= 720
                    ZStack(alignment: .trailing) {
                        if side { Color.black.opacity(0.35).ignoresSafeArea().onTapGesture { model.friendsOpen = false } }
                        FriendsView(web: model.friends)
                            .frame(width: side ? 480 : geo.size.width)
                            .ignoresSafeArea(edges: .bottom)
                    }
                    .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .trailing)
                }
            }
            if model.introOpen {
                IntroView()
            }
            if let notice = model.notice {
                Text(notice).font(Ct.font(14)).foregroundColor(Ct.text).lineLimit(2)
                    .padding(.horizontal, 14).padding(.vertical, 8)
                    .background(RoundedRectangle(cornerRadius: 12).fill(Ct.popup))
                    .overlay(RoundedRectangle(cornerRadius: 12).stroke(Ct.lineStrong, lineWidth: 1))
                    .frame(maxHeight: .infinity, alignment: .top).padding(.top, 14)
                    .onTapGesture { model.openFriends(); model.notice = nil }
            }
        }
    }
}

/// A session we were in, for Recent sessions on the start screen.
struct Recent: Codable, Identifiable, Equatable {
    var id: String { invite }
    let invite: String
    let host: String
    let time: Date

    static func load() -> [Recent] {
        guard let data = UserDefaults.standard.data(forKey: "recent") else { return [] }
        return (try? JSONDecoder().decode([Recent].self, from: data)) ?? []
    }

    /// The newest first, eight at most, one entry per host.
    static func remember(invite: String, host: String) -> [Recent] {
        let list = Array(([Recent(invite: invite, host: host, time: Date())]
            + load().filter { $0.invite != invite && $0.host != host }).prefix(8))
        UserDefaults.standard.set(try? JSONEncoder().encode(list), forKey: "recent")
        return list
    }
}

/// The display over the game picture: touches go through it, unless it is being arranged.
struct HudLayer: View {
    @ObservedObject var web: HudWeb
    var body: some View {
        HudView(web: web)
            .ignoresSafeArea()
            .allowsHitTesting(web.touching)
    }
}
