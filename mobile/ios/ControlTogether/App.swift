// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// ControlTogether for iPhone and iPad: join a friend's session (their link, room code, or a public
// room) and play with them, with a controller or on the glass.

import AVFoundation
import Combine
import CTCore
import GameController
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
    /// An invite from outside the app, while the player is asked about it (OutsideInvite.swift).
    @Published var outside: OutsideInvite?
    /// This session or place in a line was joined from outside with the microphone and the webcam off: also once more after a drop.
    private var joinedQuiet = false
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
            if !settingsOpen {
                teachOpen = false
                teachReset = false
                applyGuestSettings()
                playAsks.settings += 1
                sendPad()
            }
            syncAway()
        }
    }
    /// Settings open at a part of it (its ids: "voice", "controllers"), once.
    @Published var settingsAt: String?
    let settings = AppSettings()
    /// What the session's screen is asked from here: the shortcuts, the controller's menu buttons, the lobby's tap.
    let playAsks = PlayAsks()
    /// Teaching a controller its buttons (the Teach page, over Settings).
    @Published var teachOpen = false {
        didSet { syncAway() }
    }
    /// Reset…: the desktop's way, a press on the controller that should get back the buttons it came with.
    @Published var teachReset = false {
        didSet { syncAway() }
    }
    /// Keyboard & mouse (web/keys.html), over the settings or the session.
    @Published var keysWeb: KeysWeb?
    /// Your clip (web/clip.html, Clips.swift): one of the kept clips, over the start page or the session.
    @Published var clipsWeb: ClipsWeb?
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
    private var lookWatch: AnyCancellable?
    private var emotesWatch: AnyCancellable?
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

    private var keysTaken: Bool {
        (session != nil || consoleSession != nil) && !settingsOpen && looks == nil && !friendsOpen && keysWeb == nil && clipsWeb == nil && !liveSettings
    }
    /// Going live's settings are over the game: an address typed there is not the game's.
    private var liveSettings: Bool { LiveStream.shared.settingsPage != nil && !LiveStream.shared.settingsEmbedded }
    private func keyNow() -> UInt64 { UInt64(ProcessInfo.processInfo.systemUptime * 1000) }

    /// Settings › Keyboard & mouse: the keyboard plays as a controller (off: its keys do nothing in a game, nor aims the mouse).
    private var keyboardOn = true
    /// The keys page's "Mouse as the touchpad": where the mouse does not aim, a drag swipes on the touchpad.
    private var mouseTouch = true
    /// The keys page's own choice whether the mouse aims at all.
    private var mouseAimsAtAll = true
    /// The mouse let go with the catch key (F8, as on the desktop), until it catches it again.
    private var mouseLetGo = false
    /// The mouse moves the stick (the desktop's caught mouse).
    private var aiming: Bool { keyboardOn && mouseAimsAtAll && !mouseLetGo }
    /// The mouse's finger on the touchpad while its left button is held (id -1 none), where it is (0...1919, 0...1079).
    private var mouseFinger = ct_touch(id: -1, x: 0, y: 0)
    private var mouseAt = (x: 960.0, y: 540.0)
    private var mouseFingerId: Int32 = 64
    /// Another mouse button held: it presses the touchpad.
    private var mouseTouchPress = false
    /// ⌘, ⌥, ⌃ and ⇧ held on the keyboard, and the shortcuts' keys while held (none of them reaches the game).
    private var modifiers = Set<Int>()
    private var shortcutKeys = Set<Int>()

    /// The mouse plays the touchpad now: it does not aim, and a game of ours or a friend's runs.
    private var mouseTouches: Bool { mouseTouch && !aiming && !rawKeyMouse }

    func onKey(_ usage: Int, _ down: Bool) {
        if (0xE0...0xE7).contains(usage) { if down { modifiers.insert(usage) } else { modifiers.remove(usage) } }
        // Settings waits for the clips' key
        if let choosing = Clips.shared.choosing {
            if down { choosing(usage, modifiers) }
            return
        }
        guard keysTaken, usage > 0, usage < 256 else { return }
        if shortcut(usage, down) { return }
        if rawKeyMouse {
            if down { if !rawKeys.contains(UInt8(usage)) { rawKeys.append(UInt8(usage)) } } else { rawKeys.removeAll { $0 == UInt8(usage) } }
            sendRawKeyMouse()
            return
        }
        // 1 to 8 (HID 0x1E to 0x25) in a session, a key the keyboard does not play with: an emote of the chosen pack,
        // as the desktop's keys and the page's
        let digit = (0x1E...0x25).contains(usage) && modifiers.isEmpty
        guard keyboardOn else {
            if digit && down { emoteKey(usage - 0x1E) }
            return
        }
        let r = ct_keypad_press(keypad, UInt32(usage), down ? 1 : 0)
        if r == 0 && digit && down { emoteKey(usage - 0x1E) }
        if r == Int32(CT_KEYPAD_CATCH) {
            // The catch key lets the mouse go (it may play the touchpad then), and catches it again
            mouseLetGo.toggle()
            syncAim()
            liftMouseFinger()
        }
        if r != 0 { refreshKeyPad() }
    }

    private func emoteKey(_ index: Int) {
        if let s = session { s.emote(s.emotePack, index) } else if let h = hostShare { h.emote(settings.emotePack, index) }
    }

    /// ⌘O the menu, ⌘T the chat, ⌘⇧S the statistics, the clips' own key: true when the key was one of them.
    private func shortcut(_ usage: Int, _ down: Bool) -> Bool {
        if !down { return shortcutKeys.remove(usage) != nil }
        if shortcutKeys.contains(usage) { return true }
        if Clips.shared.key != 0 && HidShortcut.of(usage, held: modifiers) == Clips.shared.key {
            saveClip()
            shortcutKeys.insert(usage)
            return true
        }
        guard modifiers.contains(0xE3) || modifiers.contains(0xE7) else { return false }
        let shift = modifiers.contains(0xE1) || modifiers.contains(0xE5)
        switch usage {
        case 0x12 where !shift: playAsks.menuToggle += 1 // O
        case 0x17 where !shift && session != nil: playAsks.chat += 1 // T
        case 0x16 where shift && session != nil: playAsks.stats += 1 // S
        default: return false
        }
        shortcutKeys.insert(usage)
        return true
    }

    func onMouseMove(_ dx: Double, _ dy: Double) {
        guard keysTaken else { return }
        if rawKeyMouse { rawMoveX += Int(dx); rawMoveY += Int(dy); sendRawKeyMouse(); return }
        if mouseFinger.id >= 0 {
            // A drag on the touchpad: the finger goes as the mouse, about the screen's width across it
            mouseAt = (min(1919, max(0, mouseAt.x + dx * 2)), min(1079, max(0, mouseAt.y + dy * 2)))
            mouseFinger.x = Int32(mouseAt.x)
            mouseFinger.y = Int32(mouseAt.y)
            sendExtras()
            return
        }
        guard aiming else { return }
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
        // The mouse as the touchpad, as the page's: the left button held swipes on it (from its middle), another presses it
        if n == 1 && !down && mouseFinger.id >= 0 { return liftMouseFinger() }
        if mouseTouches {
            if n == 1 {
                if down {
                    mouseAt = (960, 540)
                    mouseFinger = ct_touch(id: mouseFingerId, x: 960, y: 540)
                    mouseFingerId = (mouseFingerId + 1) & 0x7f
                    sendExtras()
                }
            } else if mouseTouchPress != down {
                mouseTouchPress = down
                sendPad()
            }
            return
        }
        if !down && mouseTouchPress {
            mouseTouchPress = false
            sendPad()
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

    private func liftMouseFinger() {
        let had = mouseFinger.id >= 0 || mouseTouchPress
        mouseFinger.id = -1
        mouseTouchPress = false
        if had { sendExtras(); sendPad() }
    }

    private func syncAim() { ct_keypad_aim(keypad, aiming ? 1 : 0) }

    /// Mouse aims in the stream menu's dock (the keys page lets the mouse aim, a mouse is there): whether it does now; nil without.
    var mouseAimsShown: Bool? { keyboardOn && mouseAimsAtAll && GCMouse.current != nil ? !mouseLetGo : nil }

    /// Mouse aims on or off from the dock, as the catch key does.
    func setMouseAims(_ on: Bool) {
        objectWillChange.send()
        mouseLetGo = !on
        syncAim()
    }

    /**
     What the keys page set (its {type:'keys'} message, kept as keys_json): each function's keys and
     mouse buttons, how the mouse aims, and its two switches. Nothing set: the core's own layout, as
     the app plays before anything is set.
     */
    func applyKeys(_ json: String) {
        guard let data = json.data(using: .utf8), let m = try? JSONSerialization.jsonObject(with: data) as? [String: Any] else { return }
        keyboardOn = m["keyboard"] as? Bool ?? true
        mouseTouch = m["mouseTouch"] as? Bool ?? true
        defer { syncAim() }
        guard let hid = m["hid"] as? [Any] else { return }
        ct_keypad_unbind_all(keypad)
        for case let pair as [Any] in hid where pair.count >= 2 {
            let function = (pair[0] as? NSNumber)?.int32Value ?? -1
            let input = (pair[1] as? NSNumber)?.uint32Value ?? 0
            if function >= 0 && input > 0 { ct_keypad_bind(keypad, function, input) }
        }
        guard let o = m["options"] as? [String: Any] else { return }
        func number(_ key: String, _ fallback: Double) -> Double { (o[key] as? NSNumber)?.doubleValue ?? fallback }
        let c = (o["curve"] as? [Any] ?? []).compactMap { ($0 as? NSNumber)?.doubleValue }
        let curve = c.count == 4 ? c : [0.2, 0.4, 0.6, 0.8]
        let aimButton: Int32 = (o["aimButton"] as? String ?? "l2") == "l2" ? 0 : (o["aimButton"] as? String) == "l1" ? 1 : 2
        ct_keypad_options(keypad, (o["rightStick"] as? Bool ?? true) ? 1 : 0, number("sensX", 1), number("sensY", 1), curve,
                          number("deadZone", 0.12), Int32(number("smoothingMs", 24)), number("aimFactor", 0.6), aimButton,
                          (o["invertY"] as? Bool ?? false) ? 1 : 0, number("walk", 0.5))
        mouseAimsAtAll = o["aim"] as? Bool ?? true
    }

    /// "PS5", "PS4" or "Xbox": the controller Keyboard & mouse's "Try it" shows.
    private func keysSkin() -> String {
        switch shownKind() {
        case Int32(CT_CONTROLLER_DUALSHOCK4): return "PS4"
        case Int32(CT_CONTROLLER_XBOX), Int32(CT_CONTROLLER_OTHER): return "Xbox"
        default: return "PS5"
        }
    }

    func openKeys() {
        letGoKeyMouse()
        if keysWeb == nil {
            let k = KeysWeb(settings: settings, skin: keysSkin())
            k.onKeys = { [weak self] json in self?.applyKeys(json) }
            k.onClose = { [weak self] in self?.closeKeys() }
            keysWeb = k
        }
        syncAway()
    }

    func closeKeys() {
        keysWeb?.close()
        keysWeb = nil
        sendPad()
        syncAway()
    }

    /// Settings, at a part of it.
    func openSettings(at part: String) {
        settingsAt = part
        settingsOpen = true
    }

    // ---- a guest's extras between the controller and the game: the stream menu's buttons and the D-pad
    // as the touchpad (padfx), the touchpad's fingers and the motion

    private let padFx = ct_padfx_new()
    /// The D-pad's finger on the touchpad while it swipes (id -1 none).
    private var dpadFinger = ct_touch(id: -1, x: 0, y: 0)
    private var sentTouches: [ct_touch] = []
    /// A swipe goes on by itself: the next look in about 10 ms.
    private var padAgain: Timer?

    /// The stream menu's buttons (0 when it is off), as padfx has them.
    private var menuBits: UInt32 = 0

    /// The stream menu's buttons and the D-pad as the touchpad, from the settings (SessionSettings.swift).
    private func applyPadFx() {
        menuBits = PlaySettings.menuCombo ? PadButtons.bits(PlaySettings.menuButtons) : 0
        ct_padfx_set_menu_buttons(padFx, menuBits)
        ct_padfx_set_dpad_touch(padFx, PlaySettings.dpadTouch ? Int32(PlaySettings.dpadStep) : 0, PadButtons.bits(PlaySettings.dpadButtons))
    }

    /// What the settings changed, at once: the controller's extras, and in a session what comes to us and the webcam.
    func applyGuestSettings() {
        applyPadFx()
        guard let s = session else { return }
        s.setMusicDuck(settings.musicDuck)
        s.setCams(settings.showCams)
        s.setNoStreams(settings.noStreams)
        s.setRejoin(PlaySettings.reconnect)
        // The webcam with the camera and the size chosen now
        if s.camera && webcam != nil && webcamSetup != "\(settings.camFacing)/\(settings.camSize)" { camera(true) }
    }

    /// The touchpad's fingers (the controller's, the D-pad's while it swipes, the mouse's) and the motion, to the game;
    /// none while the session's menu has the controller, or another app is in front and the controller may not play then.
    private func sendExtras() {
        guard session != nil || consoleSession != nil else { return }
        let quiet = menuHasPad || chatHasPad || (!inFront && !PlaySettings.background)
        let held: [ct_touch] = quiet ? [] : pads.touches
        var t: [ct_touch] = Array(held.prefix(2))
        while t.count < 2 { t.append(ct_touch(id: -1, x: 0, y: 0)) }
        for extra in [dpadFinger, mouseFinger] where extra.id >= 0 && !quiet {
            t[t[0].id < 0 ? 0 : 1] = extra
        }
        if !Self.same(t, sentTouches) {
            sentTouches = t
            session?.setTouches(t)
            consoleSession?.setTouches(t)
        }
        let m = quiet ? nil : pads.motion
        session?.setMotion(m)
        consoleSession?.setMotion(m)
    }

    private static func same(_ a: [ct_touch], _ b: [ct_touch]) -> Bool {
        guard a.count == b.count else { return false }
        for i in a.indices where a[i].id != b[i].id || a[i].x != b[i].x || a[i].y != b[i].y { return false }
        return true
    }

    /// A game starts or ends: the controller's motion only while playing; the fingers start empty.
    private func extrasFor(playing: Bool) {
        if playing { pads.startSensors() } else { pads.stopSensors() }
        padAgain?.invalidate()
        padAgain = nil
        dpadFinger = ct_touch(id: -1, x: 0, y: 0)
        mouseFinger.id = -1
        mouseTouchPress = false
        sentTouches = []
        // Each game starts with the mouse aiming, as the app always has (F8 lets it go)
        mouseLetGo = false
        syncAim()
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
        shortcutKeys = []
        liftMouseFinger()
    }

    /// Sharing one's own console or game computer with friends from this device.
    @Published var hostShare: HostShare?
    /// Over the game while it is shared: whether the card for the first friend may be there now, and where (FirstFriend.swift).
    @Published var friendCard: FirstFriendPlace?
    /// Host… on the start page chose one's console or game computer: its sharing page opens by itself once it plays (ConsolePlayView).
    var shareWhenPlaying = false
    /// Sharing this device's own screen (the broadcast extension).
    lazy var deviceShare: DeviceShare = {
        let d = DeviceShare()
        d.voiceVolume = { [weak self] in Float(self?.settings.voiceVolume ?? 100) / 100 }
        d.onNotice = { [weak self] line in self?.hostNotice(line) }
        d.onCard = { [weak self] card in self?.friends.setHosting(card) }
        // The card after a good session (SupportNotice.swift): how long and with whom, while it is shared
        SupportNotice.shared.watch(device: d)
        return d
    }()

    /// What the host is told while sharing (a friend switching its game computer's modes, its own turn).
    func hostNotice(_ line: String) {
        notice = line
        DispatchQueue.main.asyncAfter(deadline: .now() + 5) { [weak self] in if self?.notice == line { self?.notice = nil } }
    }

    func startSharing(_ choice: ShareChoice) {
        guard let s = consoleSession, hostShare == nil else { return }
        let h = HostShare(name: name.isEmpty ? "Player" : name, avatar: avatar, choice: choice, settings: settings, audio: s.audio)
        hostShare = h
        // The card after a good session (SupportNotice.swift): how long and with whom, from now until stopSharing
        SupportNotice.shared.watch(host: h)
        h.sourceName = s.name
        h.onNotice = { [weak self] line in self?.hostNotice(line) }
        // Friends see the session in our status and join from there, as from the desktop app
        h.onCard = { [weak self] card in self?.friends.setHosting(card) }
        // The music: one's own and a friend's played to the room (OwnMusic), at the Music volume
        s.audio.setVolumes(game: Float(settings.gameVolume) / 100, voices: Float(settings.voiceVolume) / 100,
                           music: Float(settings.musicVolume) / 100)
        // The sound runs from now on, so iOS keeps the app, and the sharing, going in the background
        s.audio.keepRunning()
        h.start(s)
        startHostHud(h)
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
        // Already awake: its quality, microphone and link as one's own console's (Own.swift), no second wake
        let q = own.quality(ps5: c.ps5, home: true)
        let s = ConsoleSession(target: .console(c), height: q.height, fps: q.fps, audio: old?.audio, quality: q,
                               micAtStart: own.micAtStart, savedPin: own.consolePin(c),
                               lossReported: own.lossReported, freshPicture: own.freshPicture)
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
        // One's controller in front of the cover in the list (HostShare's own does the same): a bought skin with its
        // proof and this installation's key, which signs it for the room in the extension
        let look = settings.ownLook()
        let pad = settings.ownPad(look)
        let signs = pad?.isSkin == true && !look.proof.isEmpty && look.seed?.count == 32
        deviceShare.ask([
            "pad": pad?.json ?? [:],
            "padProof": signs ? look.proof : "",
            "padSeed": signs ? (look.seed?.base64EncodedString() ?? "") : "",
            "name": name.isEmpty ? "Player" : name,
            "avatar": avatar?.base64EncodedString() ?? "",
            "policy": choice.policy,
            // Room size, as the Host page chose it
            "maxGuests": choice.maxGuests,
            "web": settings.hostWeb,
            "relay": Int(relay.mode),
            "relayKey": relay.key,
            "room": choice.room,
            "supporter": settings.validSupporterKey,
            "meet": settings.meet,
            "stun": settings.stun,
            "roomLink": settings.roomLinkName,
            "roomLinkSpelling": settings.roomLinkSpelling,
            "guestItems": settings.guestItems,
            // The viewer queue's settings as kept (ct_host_queue_set once sharing runs, ViewerQueue.swift)
            "queue": settings.queueJson,
            // The room controls' and the Network page's (HostShare.roomSetup and wayIn, in the extension)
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
            // The room panel's Sound: what the apps play, or none
            "sound": AppOptions.deviceSound,
        ])
    }

    func stopSharing() {
        switchAsk = false
        switchingTo = nil
        switchWatch = nil
        switchingFrom?.close()
        switchingFrom = nil
        let was = hostShare != nil
        if was && session == nil { stopHud() }
        if was { friends.setHosting(nil) }
        // The card after a good session (SupportNotice.swift): half an hour or more with somebody, it waits for the start page
        if was { SupportNotice.shared.hostLeft() }
        hostShare?.close()
        hostShare = nil
        talkAudio?.stop()
        talkAudio = nil
        if was { ownActivityToFriends() }
    }

    /// Just talk's sound (the voices, the music): it runs, so iOS keeps the session going in the background.
    private var talkAudio: AudioOut?

    // ---- Another source in the same room (the room panel's Change…, as the desktop's)

    /// The Host page in its switching way is open: what can be shared instead.
    @Published var switchAsk = false
    /// The console or game computer that takes the room's place once it plays, and the one it takes it from
    /// (shared until then: the room still has it, so it is closed only once the new one is shared).
    private var switchingTo: ConsoleSession?
    private var switchingFrom: ConsoleSession?
    private var switchWatch: AnyCancellable?

    /// One's own console or game computer instead (the Host page's card): played here, shared once it plays.
    func switchToOwn(console: MyConsole?, computer: MyGameComputer?, away: Bool = false) {
        guard let h = hostShare, !h.device else { return }
        switchAsk = false
        let before = consoleSession
        let audio = before?.audio ?? talkAudio
        let s: ConsoleSession
        if let c = console {
            guard let target = away ? PsnAway.shared.target(for: c) : ConsoleSession.Target.console(c) else { return }
            let seen = finder?.found.values.first { (!$0.consoleId.isEmpty && $0.consoleId == c.consoleId) || $0.host == c.host }
            let q = own.quality(ps5: c.ps5, home: !away)
            s = ConsoleSession(target: target, height: q.height, fps: q.fps, audio: audio, quality: q,
                               wakeFirst: !away && seen?.state == "standby", micAtStart: own.micAtStart,
                               savedPin: own.consolePin(c), lossReported: own.lossReported, freshPicture: own.freshPicture)
            if case .console = target { ownConsole = c } else { ownConsole = nil }
            playingComputer = nil
        } else if let g = computer {
            let wake = gcFinder?.found[g.id] == nil ? own.gcWake(g.id) : ""
            s = ConsoleSession(target: .gameComputer(g, appId: gcStore.appId, appName: appName), height: own.gcHeight, fps: own.gcFps, audio: audio,
                               own: own, gcWake: wake, players: max(1, PadPlayers.connected), micAtStart: own.micAtStart)
            playingComputer = g
            ownConsole = nil
        } else { return }
        s.volume = Float(settings.gameVolume) / 100
        s.onEffect = { [weak self] o in self?.pads.effect(o) }
        s.onRumble = { [weak self] l, r in self?.rumble(l, r) }
        consoleWatch = nil
        switchingFrom?.close()
        switchingFrom = before
        switchingTo = s
        touch = PadState()
        sentKind = -1
        consoleSession = s
        extrasFor(playing: true)
        s.begin()
        UIApplication.shared.isIdleTimerDisabled = true
        switchWatch = s.$state.receive(on: DispatchQueue.main).sink { [weak self, weak s] st in
            guard let self, let s, self.switchingTo === s else { return }
            if st == .playing {
                // It plays: the friends get it now, the one before goes
                self.switchingTo = nil
                self.switchWatch = nil
                self.hostShare?.sharing(s)
                self.switchingFrom?.close()
                self.switchingFrom = nil
                self.watchConsole(s)
            } else if case .ended = st {
                // It did not come: the room goes on with what it shared before
                self.switchingTo = nil
                self.switchWatch = nil
                self.say("\(s.name.isEmpty ? "It" : s.name) did not answer: your friends still get what you shared before.")
                self.consoleSession = self.switchingFrom
                if let back = self.switchingFrom { self.watchConsole(back) }
                self.switchingFrom = nil
            }
        }
    }

    /// Nothing shared: the room stays for talking (Just talk); one's console or game computer goes.
    func switchToTalk() {
        guard let h = hostShare, !h.device else { return }
        switchAsk = false
        h.switchToTalk()
        if talkAudio == nil, let audio = consoleSession?.audio { talkAudio = audio } // the room's voices go on with it
        switchingTo?.close()
        switchingTo = nil
        switchingFrom?.close()
        switchingFrom = nil
        switchWatch = nil
        consoleWatch = nil
        ownConsole = nil
        playingComputer = nil
        padPlayers.reset()
        extrasFor(playing: false)
        consoleSession?.close()
        consoleSession = nil
    }

    /// Just talk (the Host page): a session without a game; the voice chat on where Settings start it.
    func startTalk(_ choice: ShareChoice) {
        guard hostShare == nil, consoleSession == nil, session == nil else { return }
        let audio = AudioOut()
        audio.setVolumes(game: Float(settings.gameVolume) / 100, voices: Float(settings.voiceVolume) / 100, music: Float(settings.musicVolume) / 100)
        audio.keepRunning()
        talkAudio = audio
        let h = HostShare(name: name.isEmpty ? "Player" : name, avatar: avatar, choice: choice, settings: settings, audio: audio)
        hostShare = h
        SupportNotice.shared.watch(host: h) // the card after a good session (SupportNotice.swift)
        h.onNotice = { [weak self] line in self?.hostNotice(line) }
        // Friends see the session in our status and join from there, as from the desktop app
        h.onCard = { [weak self] card in self?.friends.setHosting(card) }
        h.start(nil)
        if settings.voiceOn { h.talk(true) }
    }

    /// The Host page started one's console or game computer: shared with the page's settings once it plays (no second page).
    private var pendingShareWatch: AnyCancellable?

    func startSharingWhenPlaying(_ choice: ShareChoice) {
        guard let s = consoleSession else { return }
        pendingShareWatch = s.$state.receive(on: DispatchQueue.main).sink { [weak self, weak s] st in
            guard let self, let s, self.consoleSession === s else { return }
            if st == .playing {
                self.pendingShareWatch = nil
                if self.hostShare == nil { self.startSharing(choice) }
            } else if case .ended = st {
                self.pendingShareWatch = nil
            }
        }
    }

    /// Joined from the Join page: it stays while the host is looked for and lets us in (as the desktop's); why it did not work.
    @Published var joinFromPage = false
    @Published var joinWait: JoinWait?
    @Published var joinProblem = ""
    private var pageWatch: AnyCancellable?

    /// Cancel on the Join page while joining.
    func cancelJoin() { leave() }

    // ---- a streamer's viewer queue (docs/viewer-queue.md, ViewerQueue.swift)

    /// Waiting in a streamer's line: its page over the start page until our turn (and asked on while we play).
    @Published var queueWait: QueueWait?
    /// The queue our session came from (its id and the room link it came through): "Get in line again" after the turn.
    private(set) var queueFrom: (id: String, link: String)?
    /// Our turn's invite and ticket: Try again and Join again with them until the turn is over.
    private var queueTurn: (invite: String, ticket: String)?
    private var queueReady: AnyCancellable?

    /// Gets in line in a streamer's queue (`link`: the room link it came through, "" for a link with "#q=") and shows
    /// the page that waits; the same queue again keeps the place. `quiet`: the room then too, as join().
    func openQueue(_ id: String, link: String, quiet: Bool = false) {
        // Another session ends; our turn from this queue goes on
        if session != nil, queueFrom?.id != id || queueWait?.now.over != false { leave() }
        joinedQuiet = quiet
        if let q = queueWait, q.queue == id, !q.now.over { return }
        queueWait?.leave()
        let q = QueueWait(queue: id, name: name.isEmpty ? "Player" : name, link: link)
        q.onSound = { kind in CtSound.turn(kind) }
        q.onCalled = { [weak self] invite, ticket in self?.queueCalled(invite, ticket) ?? true }
        queueWait = q
        // A controller is there: the streamer sees "Controller ready"
        queueReady = pads.$connected.sink { [weak q] on in q?.setReady(on) }
        q.start(ready: pads.connected)
        // The page stays lit while we wait: the turn's sound comes and it joins by itself
        UIApplication.shared.isIdleTimerDisabled = true
    }

    /// Leave the line, or OK once the waiting is over.
    func leaveQueue() {
        queueWait?.leave()
        queueWait = nil
        queueReady = nil
        UIApplication.shared.isIdleTimerDisabled = session != nil
    }

    /// Our turn: into the room with the invite and the ticket, at once (as the desktop's and the page's). False while a
    /// session is on: the turn begins once that one is over, for as long as the queue calls us.
    private func queueCalled(_ invite: String, _ ticket: String) -> Bool {
        guard let q = queueWait, session == nil, consoleSession == nil else { return false }
        guard Rooms.isInvite(invite) else {
            q.say("The queue sent an invite this app does not know. The streamer's app may be newer than this one.")
            return true
        }
        queueFrom = (id: q.queue, link: q.link)
        queueTurn = (invite: invite, ticket: ticket)
        // Join again goes by the room link (which leads to the queue while it is on); Recent sessions keep only that
        join(invite, remembered: q.link.isEmpty ? invite : q.link, ticket: ticket, recentAs: q.link, quiet: joinedQuiet)
        return true
    }

    /// The turn is over: back into the same queue (a new place at its end).
    func queueAgain() {
        guard let from = queueFrom else { return }
        let quiet = joinedQuiet && session?.talking != true
        leave()
        openQueue(from.id, link: from.link, quiet: quiet)
    }

    // Your game computer
    let gcStore = GameComputerStore()
    @Published var myComputers: [MyGameComputer] = []
    @Published var gcFinder: GameComputerFinder?
    @Published var pairingComputer: FoundGameComputer?
    private var gcFinderWatch: AnyCancellable?
    var appName: String { "ControlTogether on \(UIDevice.current.name)" }

    func playComputer(_ g: MyGameComputer) {
        // Not found, and it said which adapters wake it: asleep, woken first (Wake up & play)
        let wake = gcFinder?.found[g.id] == nil ? own.gcWake(g.id) : ""
        stopFinder()
        touch = PadState()
        sentKind = -1
        padPlayers.reset()
        ownConsole = nil
        let s = ConsoleSession(target: .gameComputer(g, appId: gcStore.appId, appName: appName), height: own.gcHeight, fps: own.gcFps,
                               own: own, gcWake: wake, players: max(1, PadPlayers.connected), micAtStart: own.micAtStart)
        s.volume = Float(settings.gameVolume) / 100
        s.onEffect = { [weak self] o in self?.pads.effect(o) }
        s.onRumble = { [weak self] l, r in self?.rumble(l, r) }
        playingComputer = g
        consoleSession = s
        extrasFor(playing: true)
        s.begin()
        UIApplication.shared.isIdleTimerDisabled = true
        ownActivityToFriends()
    }

    // One's own console and game computer: their settings (Own.swift), the controllers in hand each their own player there
    let own = OwnSettings()
    let padPlayers = PadPlayers()
    /// Consoles hidden from the start page (Settings › Your consoles).
    @Published var hidden: [OwnSettings.Hidden] = []
    /// What a game computer shares, being chosen (its card's What it shares…).
    @Published var sharesFor: MyGameComputer?
    /// The game computer that plays now.
    private(set) var playingComputer: MyGameComputer?

    func hideConsole(_ c: FoundConsole) { hidden = own.hide(c) }
    func showConsole(_ id: String) { hidden = own.unhide(id) }

    /// A notice that stays until OK, as the desktop's info box (a game computer's answer to Update): kicker, title, text.
    @Published var ownInfo: (kicker: String, title: String, text: String)?

    /// A paired game computer asked to update (its card's Update), and what it answered, in the desktop's words and box.
    func updateComputer(_ g: MyGameComputer) {
        let appId = gcStore.appId
        let seen = gcFinder?.found[g.id]
        DispatchQueue.global().async {
            var text = [CChar](repeating: 0, count: 512)
            let answer = ct_gc_update(g.address, appId, g.pairing, &text, text.count)
            let words = String(cString: text)
            let name = !g.name.isEmpty ? g.name : seen?.name ?? "The game computer"
            let system = seen?.system ?? ""
            let version = seen?.version ?? ""
            let title: String
            let line: String
            switch answer {
            case 1:
                title = "Updating \(name)"
                line = system == "linux" || system.isEmpty
                    ? "\(name) looks for the newest version now and puts it in place once nobody plays on it. Then it starts anew, which takes a moment: its card shows the new version."
                    : "\(name) looks for the newest version of the app now and puts it in place once nobody plays on it, as the app's own Update does there. Then it starts anew, which takes a moment: its card shows the new version."
            case 2:
                title = "Update \(name)"
                line = "It has \(version.isEmpty ? "?" : version) · This app is \(String(cString: ct_version()))\n\n" + (system == "linux"
                    ? "Its game computer came with the app there. Open ControlTogether on \(name) (on a Steam Deck or Steam Machine: in Desktop Mode) and update it under Settings › Updates & logs. From 0.9.8 on, Update here does that from afar."
                    : "Its game computer came with the app there. Open ControlTogether on \(name) and update it under Settings › Updates & logs. From 0.9.8 on, Update here does that from afar.")
            case -1:
                title = "Update \(name)"
                line = "\(name) does not know this app any more: pair again, then Update."
            case 0:
                title = "Update \(name)"
                line = "\(name) does not answer. Is controltogether-host running there?"
            default:
                title = "Update \(name)"
                line = words.isEmpty ? "\(name) cannot update itself right now." : words
            }
            DispatchQueue.main.async { self.ownInfo = ("Game computer", title, line) }
        }
    }

    /// "Start right away" (Settings › Your consoles): tried once, while the app opens.
    private var startedRightAway = false
    private let openedAt = Date()

    /// Plays the console chosen to start right away as soon as it shows up on the network, once after the app opened (as the desktop's).
    private func startRightAway(_ map: [String: FoundConsole]) {
        guard !startedRightAway, session == nil, consoleSession == nil, outside == nil, queueWait == nil,
              Date().timeIntervalSince(openedAt) < 60 else { return }
        let key = own.startRightAway
        guard !key.isEmpty, let c = myConsoles.first(where: { OwnSettings.consoleKey($0) == key }),
              map.values.contains(where: { (!$0.consoleId.isEmpty && $0.consoleId == c.consoleId) || $0.host == c.host }) else { return }
        startedRightAway = true
        DispatchQueue.main.async { self.playConsole(c) }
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
            for g in map.values {
                self?.gcStore.moved(id: g.id, address: g.address)
                self?.own.setGcWake(g.id, g.wake) // kept: Wake up & play once it sleeps
            }
        }
        let f = ConsoleFinder(address: address)
        guard f.works else { return }
        finder = f
        finderWatch = f.$found.sink { [weak self] map in
            guard let self else { return }
            for c in map.values where !c.consoleId.isEmpty { self.consoleStore.moved(id: c.consoleId, host: c.host) }
            let list = self.consoleStore.list
            if list != self.myConsoles { self.myConsoles = list }
            self.startRightAway(map)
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

    /**
     * What friends see us do with our own console or game computer while not sharing it, in the
     * desktop's words (updateFriendsActivity): "Playing Astro Bot on PS5", "Playing on Deck"; "" for nothing.
     */
    func ownActivity() -> String {
        guard let s = consoleSession else { return "" }
        let game = s.isComputer ? "" : (playingSeen?.running ?? "")
        let console: String
        switch s.target {
        case .console(let c), .away(let c, _, _, _): console = c.ps5 ? "PS5" : "PS4"
        case .gameComputer: console = s.name
        }
        return game.isEmpty ? "Playing on \(console)" : "Playing \(game) on \(console)"
    }

    /// The status while no friend's session or our own sharing says more.
    func ownActivityToFriends() {
        if session == nil && hostShare == nil && deviceShare.host == nil { friends.setActivity(ownActivity()) }
    }

    /// Plays one's own console: on the network or at its address, or away from home through PSN (PsnAway).
    func playConsole(_ c: MyConsole, away: Bool = false) {
        guard let target = away ? PsnAway.shared.target(for: c) : ConsoleSession.Target.console(c) else { return }
        playingSeen = finder?.found.values.first { (!$0.consoleId.isEmpty && $0.consoleId == c.consoleId) || $0.host == c.host }
        stopFinder()
        touch = PadState()
        sentKind = -1
        // Reconnect by itself: on the network, not through PSN
        if case .console = target { ownConsole = c } else { ownConsole = nil }
        // Settings › Stream quality for at home or away; resting on this network: Wake up & play
        let q = own.quality(ps5: c.ps5, home: !away)
        let s = ConsoleSession(target: target, height: q.height, fps: q.fps, quality: q,
                               wakeFirst: !away && playingSeen?.state == "standby", micAtStart: own.micAtStart,
                               savedPin: own.consolePin(c), lossReported: own.lossReported, freshPicture: own.freshPicture)
        s.volume = Float(settings.gameVolume) / 100
        s.onEffect = { [weak self] o in self?.pads.effect(o) }
        s.onRumble = { [weak self] l, r in self?.rumble(l, r) }
        consoleSession = s
        extrasFor(playing: true)
        s.begin()
        watchOwn(s)
        UIApplication.shared.isIdleTimerDisabled = true
        ownActivityToFriends()
    }

    func leaveConsole() {
        shareWhenPlaying = false
        stopReconnect()
        stopAsk = nil
        ownConsole = nil
        ownWatch = nil
        consoleWatch = nil
        stopWakeWatch()
        roomAsleep = false
        roomWaking = false
        stopSharing()
        playingComputer = nil
        padPlayers.reset()
        letGoKeyMouse()
        extrasFor(playing: false)
        pads.clearEffects()
        consoleSession?.close()
        consoleSession = nil
        if session == nil { friends.setActivity("") }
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
    /// Where the controller on the screen leaves the picture free (points from the left, top, right and bottom
    /// edges; nil: not shown): the display on the game picture keeps inside it, so that nothing sits on a button.
    var touchInsets: [CGFloat]? {
        didSet { hud?.insets(touchInsets) }
    }
    /// The session's menu or chat is in front of the game.
    var front = false {
        didSet {
            syncAway()
            if LiveStream.shared.chatWaits != front { LiveStream.shared.chatWaits = front }
        }
    }
    private var hudWatch: [AnyCancellable] = []

    /// Settings › Controller skins, a page of Settings (its own copy of looks.html): the controller goes to it too.
    private var settingsLooks: LooksWeb?

    /// Settings' pages that are web pages (SettingsWeb.swift), as the desktop's pages: made as each shows, let go
    /// as it is left. Friends & chats is the Friends panel itself, at its settings (one friends page: two would
    /// both talk to the friends server).
    func settingsWeb(_ key: String) -> SettingsWeb? {
        switch key {
        case "keyboard":
            let k = KeysWeb(settings: settings, skin: keysSkin(), inSettings: true)
            k.onKeys = { [weak self] json in self?.applyKeys(json) }
            return SettingsWeb(view: k.view) { k.close() }
        case "skins", "style":
            let l = LooksWeb(settings: settings, inSettings: true, part: key)
            settingsLooks = l
            return SettingsWeb(view: l.view) { [weak self] in
                if self?.settingsLooks === l { self?.settingsLooks = nil }
                l.close()
                self?.sendPad()
            }
        case "friends":
            let f = friends
            f.settings(true)
            return SettingsWeb(view: f.view) { [weak self] in
                f.settings(false)
                f.view.backgroundColor = UIColor(red: 0x0C / 255, green: 0x0A / 255, blue: 0x1D / 255, alpha: 1)
                f.view.scrollView.backgroundColor = f.view.backgroundColor
                if self?.friendsOpen != true { f.view.removeFromSuperview() }
                f.rest()
            }
        case "companion":
            let c = CompanionWeb()
            return SettingsWeb(view: c.view) { c.close() }
        case "overlays":
            let o = OverlayOptionsWeb()
            return SettingsWeb(view: o.view) { [weak self] in
                o.close()
                self?.hud?.reload()
            }
        default:
            guard let hash = liveSettingsPages[key] else { return nil }
            let page = LiveStream.shared.embeddedSettings(hash: hash)
            return SettingsWeb(view: page.view) {
                if LiveStream.shared.settingsPage === page { LiveStream.shared.closeSettings() }
            }
        }
    }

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
        // Opened from a gift in a chat: back to the chat; a gift still being opened is not (the page went first)
        if let id = giftPending { friends.giftOpened(id: id, ok: false, note: "") }
        giftPending = nil
        if giftBack {
            giftBack = false
            friendsOpen = true
        }
        syncAway()
    }

    /// The Controller skins page was opened from a gift in the friends' chat: closing it goes back there.
    private var giftBack = false
    /// The gift (its message id) whose code the Controller skins page is redeeming.
    private var giftPending: String?

    private func startHud(_ s: Session) {
        stopHud()
        let h = HudWeb()
        h.onWant = { [weak s] on in s?.wantInputs(on) }
        // Just talk: a tap on the lobby's room opens the menu; the lobby or the plain view, as kept
        h.onMenu = { [weak self] in self?.playAsks.menuOpen += 1 }
        // Emotes: one chosen in the display's picker, the pack chosen there or on the controller's wheel
        h.onEmote = { [weak s] pack, index in s?.emote(pack, index) }
        Emotes.bringFriends = { [weak self] in DispatchQueue.main.async { self?.openFriends() } }
        h.onEmotePack = { [weak self, weak s] pack in
            self?.settings.emotePack = pack
            s?.setEmotePack(pack)
        }
        h.lobby(settings.lobby, note: lobbyNote)
        h.pressSounds(settings.pressSounds, volume: settings.pressVolume)
        h.start()
        hud = h
        h.insets(touchInsets)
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

    /// The display on the game picture while one's own console or game computer is shared: the host's room, as a guest's has it.
    private func startHostHud(_ host: HostShare) {
        stopHud()
        let h = HudWeb()
        h.onMenu = { [weak self] in self?.playAsks.menuToggle += 1 }
        h.onEmote = { [weak host] pack, index in host?.emote(pack, index) }
        h.onEmotePack = { [weak host] pack in host?.setEmotePack(pack) }
        h.pressSounds(settings.pressSounds, volume: settings.pressVolume)
        h.start()
        hud = h
        h.insets(touchInsets)
        host.display = h
        var seen = host.chat.last?.seq ?? 0
        hudWatch = [
            host.$speaking.sink { [weak h] in h?.talking($0) },
            host.$chat.sink { [weak h] list in
                for line in list where line.seq > seen && !line.own { h?.chat(slot: line.slot, name: line.name, text: line.text) }
                seen = max(seen, list.last?.seq ?? 0)
            },
        ]
        syncAway()
    }

    /// The stream menu's React (the menu goes first): the picker on the display, with the packs we may send.
    func react() {
        guard let h = hud else { return }
        let owned: [String]
        let pack: String
        if let s = session {
            owned = s.emotePacks
            pack = s.emotePack
        } else if let host = hostShare {
            owned = host.emotePacks
            pack = settings.emotePack
        } else { return }
        let json = Emotes.reactJson(owned: owned, pack: pack, controller: !GCController.controllers().isEmpty)
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.2) { h.react(json) }
    }

    private func stopHud() {
        hostShare?.display = nil
        hudWatch.removeAll()
        session?.attach(nil)
        hud?.close()
        hud = nil
    }

    /// The display steps back while something of the app's is in front of the game.
    func syncAway() {
        let covered = front || settingsOpen || friendsOpen || looks != nil || keysWeb != nil || clipsWeb != nil || teachOpen || teachReset
        hud?.away(covered)
        LiveWebPages.shared.away(covered)
    }

    /// The Controller shape chosen in Controller skins, while a controller is held; else the one held.
    func shownKind() -> Int32 {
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
    private var startWatch: AnyCancellable?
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
        // "Weak connection" over the picture: the core decides with Settings' share (the stats' "weak")
        ct_set_weak_warning(Int32(AppOptions.weakWifi))
        PlaySettings.registerDefaults() // the desktop's session settings, the older keys moved once (SessionSettings.swift)
        AppLog.start()
        // The looks' emote packs (their data) known before a session asks which packs we may send (Emotes.swift)
        Emotes.prime()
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
        // The controllers' touchpad and motion, and the controller's extras of the settings
        pads.onExtras = { [weak self] in self?.sendExtras() }
        // A taught "Mic button", as the desktop's: the microphone one's own console or game computer hears,
        // on or off; a guest's voice chat it leaves alone
        pads.onMicButton = { [weak self] in
            guard let c = self?.consoleSession else { return }
            c.setMic(!c.mic)
        }
        applyPadFx()
        // The keys and the mouse as Settings › Keyboard & mouse set them
        applyKeys(settings.keysJson)
        // Clips: saving one (the menu, the controller) and opening one (Clips.swift)
        Clips.shared.onSave = { [weak self] in self?.saveClip() }
        Clips.shared.open = { [weak self] id in self?.openClip(id) }
        pads.onChange = { [weak self] state in
            guard let self else { return }
            self.sendPad()
            self.looks?.pad(state, kind: self.pads.kind)
            self.clipsWeb?.pad(state)
            self.settingsLooks?.pad(state, kind: self.pads.kind)
        }
        // A game computer: each controller in hand its own player (Own.swift)
        pads.onEach = { [weak self] controller, state in
            guard let self, self.consoleSession?.isComputer == true else { return }
            self.padPlayers.update(controller, state)
        }
        padPlayers.onSeated = { [weak self] name, player in
            guard let self else { return }
            let line = "\(name) plays as player \(player) on \(self.consoleSession?.name ?? "the game computer")."
            self.notice = line
            DispatchQueue.main.asyncAfter(deadline: .now() + 5) { if self.notice == line { self.notice = nil } }
        }
        padPlayers.onFull = { [weak self] name in
            guard let self else { return }
            let line = "All four players on \(self.consoleSession?.name ?? "the game computer") are taken: \(name) plays along as player 1."
            self.notice = line
            DispatchQueue.main.asyncAfter(deadline: .now() + 5) { if self.notice == line { self.notice = nil } }
        }
        hidden = own.hidden
        friends.onJoin = { [weak self] invite in
            guard let self else { return }
            self.friendsOpen = false
            if self.session != nil { self.leave() }
            self.join(invite)
        }
        friends.onCount = { [weak self] news in self?.friendsNews = news }
        friends.onClose = { [weak self] in self?.friendsOpen = false }
        // A friend's gift: redeemed on the Controller skins page, which then shows what it brought
        friends.onGift = { [weak self] code, id in
            guard let self else { return }
            self.friendsOpen = false
            self.giftBack = true
            self.openLooks()
            self.giftPending = id
            self.looks?.onRedeemed = { [weak self] ok, note in
                self?.giftPending = nil
                self?.friends.giftOpened(id: id, ok: ok, note: note)
            }
            self.looks?.redeem(code)
        }
        friends.ownerToken = { [weak self] in self?.settings.ownerToken ?? "" }
        friends.installationSeed = { [weak self] in self?.settings.installationSeed }
        // Bring your friends counts the time played together with friends
        SupportNotice.shared.onPlayed = { [weak self] names, ms in self?.friends.played(names, ms: ms) }
        // One's controller chosen anew on Controller skins: friends see it next to the name
        // and You play as on the start page (OwnStyle), from the start
        OwnStyle.shared.refresh(settings)
        lookWatch = NotificationCenter.default.publisher(for: .ctLookChanged).sink { [weak self] _ in
            guard let self else { return }
            OwnStyle.shared.refresh(self.settings)
            self.friends.setPad(self.settings.ownPad())
            self.friends.setPlate(self.settings.ownPlate())
        }
        // Your style's emote pack or the wheel switched: a session running takes them at once, as the picker's choice
        emotesWatch = NotificationCenter.default.publisher(for: .ctEmotesChanged).sink { [weak self] _ in
            guard let self else { return }
            if let s = self.session {
                s.emoteWheel = self.settings.emoteWheel
                s.setEmotePack(self.settings.emotePack)
            }
            self.hostShare?.setEmotePack(self.settings.emotePack)
        }
        friends.onGiftUse = { [weak self] in
            guard let self else { return }
            self.friendsOpen = false
            self.giftBack = true
            self.openLooks()
        }
        friends.onEvent = { [weak self] line in
            guard let self, !self.friendsOpen else { return }
            self.notice = line
            DispatchQueue.main.asyncAfter(deadline: .now() + 5) { if self.notice == line { self.notice = nil } }
        }
        friends.onReady = { [weak self] in
            guard let self else { return }
            self.friends.setProfile(name: self.name, avatar: self.avatar)
            // The controller friends see next to the name, from the start (and when chosen anew: .ctLookChanged)
            self.friends.setPad(self.settings.ownPad())
            self.friends.setPlate(self.settings.ownPlate())
            self.friends.setPlaying(self.session != nil ? "" : nil)
            if let card = self.hostShare?.friendsCard() ?? self.deviceShare.host?.friendsCard() { self.friends.setHosting(card) }
            self.ownActivityToFriends()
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
            // The tests' way into the pages over the start page and its questions (mobile.yml), with a console made up for them
            if let i = CommandLine.arguments.firstIndex(of: "--page"), i + 1 < CommandLine.arguments.count {
                switch CommandLine.arguments[i + 1] {
                // The console's steps; signed in and the number typed; with the account knowing the console (RegisterTest)
                case "register", "register-ready", "register-known":
                    self?.registering = FoundConsole(host: "192.168.1.20", name: "PS5 Living Room", ps5: true, target: 1000100,
                                                     state: "ready", consoleId: "", running: "")
                case "pair": self?.pairingComputer = FoundGameComputer(id: "test", address: "192.0.2.1", name: "Steam Deck", game: "", busy: false, kind: "steamdeck")
                case "shares": self?.sharesFor = MyGameComputer(id: "test", address: "192.0.2.1", name: "Steam Deck", kind: "steamdeck", pairing: "")
                case "intro": self?.introOpen = true
                case "support": SupportNotice.shared.showTest() // the card after a good session, once the start page is free
                case "golive": LiveStream.shared.showTest() // going live's panel (LivePanel.swift), with places made up for it
                case "gamenight": GameNight.shared.showTest() // your game night's sheet, with a made-up evening
                case "clip": self?.openClip("") // the newest kept clip on its trim page
                case "clip-save": // the same, its video made at once and left in the temporary folder (scripts/clips-check.sh)
                    self?.openClip("")
                    self?.clipsWeb?.testing = true
                case "clip-note": Clips.shared.waiting = Array(Clips.shared.kept.prefix(1))
                case let page: GridTest.page = page
                }
            }
            if let i = CommandLine.arguments.firstIndex(of: "--sources"), i + 1 < CommandLine.arguments.count { // a web page in the stream's pictures
                LiveSourcesTest.run(CommandLine.arguments[i + 1])
            }
            if CommandLine.arguments.contains("--looks") {
                self?.openLooks()
                if CommandLine.arguments.contains("--looks-skins") { self?.looks?.showAtReady = "Controller skins" }
            }
        }
        // The film by itself at the first start (the tests open their own page instead)
        let testing = CommandLine.arguments.contains { $0.hasPrefix("--") }
        introOpen = !testing && UserDefaults.standard.string(forKey: "intro") == "pending"
        startSessionSettings()
        // Supporters: the looks server's proof for the heart next to our name in others' sessions, at the
        // start and whenever the app comes back (LiveLooks asks at most every 6 hours for the same key)
        LiveLooks.refreshSupporterProof()
        NotificationCenter.default.addObserver(forName: UIApplication.didBecomeActiveNotification, object: nil, queue: .main) { _ in
            LiveLooks.refreshSupporterProof()
        }
    }

    private var webcam: Webcam?
    /// The camera and picture size the webcam runs with ("front/1").
    private var webcamSetup = ""

    /// Our webcam for the others (iOS asks for the camera the first time), with Settings › Webcam's camera and picture size.
    func camera(_ on: Bool) {
        guard let s = session else { return }
        // The host does not pass our webcam on (a viewer queue's turn, or its player menu): it stays off
        if on && s.room?.rights.camera == false { return }
        s.setCamera(on)
        if on {
            // Made anew: the camera or the size may have changed
            webcam?.stop()
            webcamSetup = "\(settings.camFacing)/\(settings.camSize)"
            let w = Webcam(facing: settings.camFacing, size: settings.camSize)
            w.onFrame = { [weak s] jpeg in s?.sendCam(jpeg) }
            w.onDenied = { [weak s] in DispatchQueue.main.async { s?.setCamera(false) } }
            webcam = w
            w.start()
        } else {
            webcam?.stop()
        }
    }

    /// Our microphone in the voice chat (iOS asks for it the first time).
    func talk(_ on: Bool, then: (() -> Void)? = nil) {
        guard let s = session else { return }
        let audio = AVAudioSession.sharedInstance()
        guard on, audio.recordPermission == .undetermined else {
            s.talk(on)
            then?()
            return
        }
        audio.requestRecordPermission { granted in
            DispatchQueue.main.async { [weak self] in
                guard let self, self.session === s else { return }
                if granted { s.talk(true) }
                then?()
            }
        }
    }

    /// In: the voice chat (the microphone, muted where Settings say so) and the webcam, as Settings start them;
    /// one question of iOS's at a time, the camera's after the microphone's.
    private func startVoiceAndCam(_ s: Session) {
        guard session === s else { return }
        let camToo = settings.camOnStart && Webcam.available
        guard settings.voiceOn else {
            if camToo { camera(true) }
            return
        }
        if settings.voiceStartMuted { s.mute(true) }
        talk(true) { [weak self] in if camToo { self?.camera(true) } }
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
        let room = Rooms.isInvite(text) ? "" : RoomLinks.nameIn(text)
        if !ViewerQueues.idIn(text).isEmpty { // a streamer's viewer queue without a room link ("…#q=<16 hex>")
            outside = OutsideInvite(text: text, queue: true)
        } else if !room.isEmpty { // a supporter's room link: join() looks up where it leads (to its streamer's queue too)
            outside = OutsideInvite(text: text, room: room)
        } else if Rooms.isInvite(text) {
            outside = OutsideInvite.of(Rooms.shown(text), recent: recent)
        }
        // Back to the line we are in, or to our turn from it: nothing to ask, the place stays
        if let q = queueWait, !q.now.over, consoleSession == nil, session == nil || queueFrom != nil,
           outside?.leads(to: q.queue, by: RoomLinks.nameIn(q.link)) == true { outside = nil }
    }

    /// The answer to an invite from outside: in, with what is played here over first. Where a room link leads is looked
    /// up before anything ends: join() does it then.
    func joinOutside(quiet: Bool) {
        guard let invite = outside else { return }
        outside = nil
        startedRightAway = true // one's own console does not start in between
        if invite.room.isEmpty {
            // To a line: openQueue() keeps the place where it is the one we are in
            if !invite.queue {
                if session != nil { leave() }
                if queueWait != nil { leaveQueue() }
            }
            if consoleSession != nil { leaveConsole() }
        }
        join(invite.text, quiet: quiet)
    }

    /// `remembered`: what Join again keeps (a room link, which leads to whatever its owner hosts then). Recent sessions
    /// keep the invite itself, as the desktop's, so that Open now can look for its host; `recentAs` instead (a turn from a
    /// streamer's viewer queue: its room link, or "" for nothing). `ticket`: our turn's one-time ticket from the queue.
    /// `quiet`: with the microphone and the webcam off, whatever Settings start (an invite from outside the app).
    func join(_ invite: String, remembered: String? = nil, fromPage: Bool = false, ticket: String = "", recentAs: String? = nil,
              quiet: Bool = false) {
        // A streamer's viewer queue without a room link ("…#q=<16 hex>"): in line first
        let queue = ViewerQueues.idIn(invite)
        if !queue.isEmpty {
            openQueue(queue, link: "", quiet: quiet)
            return
        }
        // A supporter's room link: where it leads right now, joined as that invite (as the desktop's Join), or in line
        // in its streamer's viewer queue while that is on
        let roomLink = RoomLinks.nameIn(invite)
        if !roomLink.isEmpty && !Rooms.isInvite(invite) {
            let text = invite.trimmingCharacters(in: .whitespacesAndNewlines)
            Task { @MainActor in
                do {
                    let target = try await RoomLinks.lookup(name: roomLink)
                    if consoleSession != nil { leaveConsole() }
                    switch target {
                    case .invite(let resolved):
                        // Into the room, out of any session and line
                        if session != nil { leave() }
                        if queueWait != nil { leaveQueue() }
                        join(resolved, remembered: text, fromPage: fromPage, quiet: quiet)
                    case .queue(let id): openQueue(id, link: text, quiet: quiet)
                    }
                } catch {
                    hostNotice(error.localizedDescription)
                }
            }
            return
        }
        // Another session after a turn from a viewer queue: that queue is behind us
        if ticket.isEmpty && queueFrom != nil {
            queueFrom = nil
            queueTurn = nil
            leaveQueue()
        }
        stopFinder()
        // Another session instead of the one still open: that one is over (the card after a good session)
        if session != nil { SupportNotice.shared.guestLeft() }
        session?.close()
        lastInvite = remembered ?? invite
        joinedQuiet = quiet
        touch = PadState()
        sentKind = -1
        // What comes to us, as Settings and the join card's "With my controller only" say
        let choices = GuestChoices(pictureAndSound: !settings.controllerOnly, voice: settings.voiceOn, musicOn: !settings.musicMuted,
                                   musicDuck: settings.musicDuck, cams: settings.showCams, noStreams: settings.noStreams, rejoin: PlaySettings.reconnect)
        let s = Session(invite: invite, name: name.isEmpty ? "Player" : name, playerId: playerId, controller: shownKind(),
                        avatar: avatar, picture: Int32(picture), meet: settings.meet, stun: settings.stun, look: settings.ownLook(),
                        choices: choices, ticket: ticket)
        s.controllerOnly = AppOptions.controllerOnly
        // Emotes: the pack the wheel sends from, the wheel on or off, as kept
        s.emotePack = settings.emotePack
        s.emoteWheel = settings.emoteWheel
        session = s
        // The card after a good session (SupportNotice.swift): how long from when it plays, and with whom
        SupportNotice.shared.watch(guest: s)
        extrasFor(playing: true)
        applyVolumes()
        // From the Join page: the page stays while the host is looked for and lets us in (as the desktop's);
        // the game's screen and its overlay once we are in; why it did not work, said on the page
        joinFromPage = fromPage
        joinProblem = ""
        joinWait = fromPage ? JoinWait(invite: lastInvite, waiting: false) : nil
        pageWatch = nil
        if fromPage {
            pageWatch = s.$phase.receive(on: DispatchQueue.main).sink { [weak self, weak s] p in
                guard let self, let s, self.session === s else { return }
                switch p {
                case .connecting: self.joinWait = JoinWait(invite: self.lastInvite, waiting: false)
                case .stillLooking: self.joinWait = JoinWait(invite: self.lastInvite, waiting: false, still: true)
                case .waiting: self.joinWait = JoinWait(invite: self.lastInvite, waiting: true)
                case .playing:
                    self.pageWatch = nil
                    self.joinWait = nil
                    self.joinFromPage = false
                    self.startHud(s)
                case .failed(let why):
                    self.pageWatch = nil
                    self.joinWait = nil
                    self.joinProblem = why
                    self.leave()
                case .ended:
                    self.pageWatch = nil
                    self.joinWait = nil
                    self.joinFromPage = false
                }
            }
        } else {
            startHud(s)
        }
        s.onRumble = { [weak self] l, r in self?.rumble(l, r) }
        s.onEffect = { [weak self] o in self?.pads.effect(o) }
        // What the core tells us once: the host lets us run its viewer queue, or no longer
        s.onNotice = { [weak self] line in self?.say(line) }
        // In: the session goes into Recent sessions with its host's name (a turn from a viewer queue: its room link, if any)
        var kept = recentAs ?? invite
        // The host may make a new invite while we are in and hand it to us: Join again and Recent sessions go by it then
        s.onInvite = { [weak self, weak s] text in
            guard let self else { return }
            // Not a room link, which leads to it by itself
            if self.session === s && self.lastInvite == kept { self.lastInvite = text }
            self.recent = Recent.renew(before: kept, invite: text)
            kept = text
        }
        s.begin()
        friends.setPlaying("")
        watch = s.$room.compactMap { $0?.hostName }.filter { !$0.isEmpty }.first().sink { [weak self] host in
            if !kept.isEmpty { self?.recent = Recent.remember(invite: kept, host: host) }
        }
        // In: the voice chat and the webcam as Settings start them
        startWatch = s.$phase.first { p in
            switch p {
            case .playing, .failed, .ended: return true
            default: return false
            }
        }.sink { [weak self, weak s] p in
            guard let self, let s, p == .playing, !quiet else { return }
            self.startVoiceAndCam(s)
        }
        UIApplication.shared.isIdleTimerDisabled = true
    }

    /// Leaves the session; with `rest` the host's console goes to rest as we go (where our player may). `rejoining`: Join
    /// again follows at once (the same time together for the card after a good session).
    func leave(rest: Bool = false, rejoining: Bool = false) {
        // The card after a good session (SupportNotice.swift): half an hour or more with somebody, it waits for the start page
        SupportNotice.shared.guestLeft(rejoining: rejoining)
        stopAsk = nil
        letGoKeyMouse()
        extrasFor(playing: false)
        pads.clearEffects()
        webcam?.stop()
        webcam = nil
        startWatch = nil
        stopHud()
        session?.close(rest: rest)
        session = nil
        pageWatch = nil
        joinWait = nil
        joinFromPage = false
        friends.setPlaying(nil)
        // Left a turn from a streamer's viewer queue (Back, Leave): out of its line too (a turn that is over has left it)
        if !rejoining && queueFrom != nil {
            queueFrom = nil
            queueTurn = nil
            leaveQueue()
        }
        UIApplication.shared.isIdleTimerDisabled = queueWait != nil
    }

    func again() {
        // Joined from outside with the microphone off: off again, unless it was switched on meanwhile
        let quiet = joinedQuiet && session?.talking != true
        // Our turn from a viewer queue that could not join, or lost its connection: once more with its ticket, for as
        // long as the queue still calls us or the turn goes on
        if let t = queueTurn, let q = queueWait, q.now.state == "called" || q.now.state == "playing" {
            let back = lastInvite
            let recentAs = queueFrom?.link
            leave(rejoining: true)
            join(t.invite, remembered: back, ticket: t.ticket, recentAs: recentAs, quiet: quiet)
            return
        }
        let invite = lastInvite
        leave(rejoining: true)
        join(invite, quiet: quiet)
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
        hud?.pressSounds(settings.pressSounds, volume: settings.pressVolume)
        session?.setVolumes(game: Float(settings.gameVolume) / 100, voices: Float(settings.voiceVolume) / 100,
                            music: Float(settings.musicVolume) / 100)
        // One's own console or game computer, and the friends' voices and the music while it is shared
        consoleSession?.volume = Float(settings.gameVolume) / 100
        if hostShare != nil {
            consoleSession?.audio.setVolumes(game: Float(settings.gameVolume) / 100, voices: Float(settings.voiceVolume) / 100,
                                             music: Float(settings.musicVolume) / 100)
        }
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

    /// The controller to the session; a viewer action of the live stream (LiveStream.viewer) held on top
    /// while the game has the controller.
    func sendPad() {
        padAgain?.invalidate()
        padAgain = nil
        guard session != nil || consoleSession != nil, !settingsOpen, looks == nil, clipsWeb == nil, !liveSettings else { return }
        // A game computer with several controllers in hand (each its own player): the extras go with player 1's
        let several = consoleSession?.isComputer == true && padPlayers.count > 1
        var held = (several ? padPlayers.states.first?.0 ?? PadState() : pads.state).merged(touch).merged(keyPad)
        if mouseTouchPress { held.buttons |= UInt32(CT_BUTTON_TOUCHPAD) }
        // Controllers › Also when another window is in front off: nothing is pressed while another app is in front
        let away = !inFront && !PlaySettings.background
        if away { held = PadState() }
        // The session's menu or the stop question open: the controller moves around it (PadFocus) and the game gets
        // an idle controller; only the stream menu's buttons still count, to close the menu again
        let menu = menuHasPad
        focusInput(held, open: menu)
        let quiet = menu || away || chatHasPad
        let out = padExtras(menu ? PadState(buttons: held.buttons & menuBits) : held).merged(quiet ? PadState() : LiveStream.shared.viewer)
        let toGame = quiet ? PadState() : out
        let kind = shownKind()
        if let c = consoleSession {
            if kind != sentKind {
                sentKind = kind
                c.setController(kind)
            }
            // A game computer with several controllers in hand: each its own player, player 1 with the touch
            // controls, the keyboard and the settings' extras
            if c.isComputer && padPlayers.count > 1 {
                c.setPads(padPlayers.states.enumerated().map { i, p in (quiet ? PadState() : i == 0 ? out : p.0, p.1) })
                return
            }
            c.setPad(toGame)
            return
        }
        guard let s = session else { return }
        if kind != sentKind {
            sentKind = kind
            s.setController(kind)
        }
        s.setPad(toGame)
    }

    /// The settings' extras between the controller and the game: the stream menu's buttons, the D-pad swiping on the touchpad.
    private func padExtras(_ held: PadState) -> PadState {
        var pad = ct_pad()
        pad.buttons = held.buttons
        pad.l2 = held.l2
        pad.r2 = held.r2
        pad.left_x = held.lx
        pad.left_y = held.ly
        pad.right_x = held.rx
        pad.right_y = held.ry
        var out = ct_pad()
        var finger = ct_touch(id: -1, x: 0, y: 0)
        let r = ct_padfx_apply(padFx, &pad, keyNow(), &out, &finger)
        if finger.id != dpadFinger.id || finger.x != dpadFinger.x || finger.y != dpadFinger.y {
            dpadFinger = finger
            sendExtras()
        }
        if r & Int32(CT_PADFX_MENU) != 0 && !settingsOpen && looks == nil && keysWeb == nil && clipsWeb == nil && stopAsk == nil { playAsks.menuToggle += 1 }
        // A swipe goes on by itself
        if r & Int32(CT_PADFX_AGAIN) != 0 {
            padAgain = Timer.scheduledTimer(withTimeInterval: 0.01, repeats: false) { [weak self] _ in self?.sendPad() }
        }
        return PadState(buttons: out.buttons, l2: out.l2, r2: out.r2, lx: out.left_x, ly: out.left_y, rx: out.right_x, ry: out.right_y)
    }

    // ---- The desktop's session settings (SessionSettings.swift, SettingsSession.swift, SessionViews.swift): the
    // controller in the session's menu, Also when another window is in front, Closing the stream, one's own
    // console's Reconnect by itself, When this device sleeps

    /// The app is the one in front (Controllers › Also when another window is in front).
    private var inFront = true
    /// The session's menu is open over the game: the controller moves around it.
    var menuFront = false {
        didSet { if menuFront != oldValue { sendPad(); sendExtras() } }
    }
    /// Closing the stream: the question while it is asked.
    @Published var stopAsk: StopAsk? {
        didSet { if (stopAsk == nil) != (oldValue == nil) { sendPad(); sendExtras() } }
    }
    /// The menu or the stop question has the controller.
    private var menuHasPad: Bool { menuFront || stopAsk != nil }
    /// Something is written in the viewers' chat beside the game (LiveStream): the game gets nothing meanwhile.
    private var chatHasPad = false
    func chatTyping(_ on: Bool) {
        chatHasPad = on
        sendPad()
        sendExtras()
    }
    /// One's own console's Reconnect by itself: what it waits for (nil: nothing).
    @Published private(set) var reconnectNote: String?
    private var reconnectTask: Task<Void, Never>?
    /// One's own console played on the network (Reconnect by itself gets it back).
    private var ownConsole: MyConsole?
    private var ownWatch: AnyCancellable?
    private var sessionSettingsWatch: [AnyCancellable] = []

    private func startSessionSettings() {
        let center = NotificationCenter.default
        sessionSettingsWatch = [
            center.publisher(for: UIApplication.didBecomeActiveNotification).sink { [weak self] _ in self?.frontChanged(true) },
            center.publisher(for: UIApplication.willResignActiveNotification).sink { [weak self] _ in self?.frontChanged(false) },
            // When this device sleeps: it locks while one's own console plays
            center.publisher(for: UIApplication.protectedDataWillBecomeUnavailableNotification).sink { [weak self] _ in self?.deviceLocks() },
            // A session setting changed (in Settings or the share sheet): the controller's extras and joining again at once
            PlaySettings.shared.$version.dropFirst().sink { [weak self] _ in
                guard let self else { return }
                self.applyPadFx()
                self.session?.setRejoin(PlaySettings.reconnect)
            },
        ]
    }

    private func frontChanged(_ on: Bool) {
        guard inFront != on else { return }
        inFront = on
        if session != nil || consoleSession != nil {
            sendPad()
            sendExtras()
        }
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
        func hit(_ b: UInt32) -> Bool { fresh & b != 0 }
        if hit(UInt32(CT_BUTTON_DPAD_UP)) || (sy == -1 && stickBefore.y != -1) { f.move(0, -1) }
        if hit(UInt32(CT_BUTTON_DPAD_DOWN)) || (sy == 1 && stickBefore.y != 1) { f.move(0, 1) }
        if hit(UInt32(CT_BUTTON_DPAD_LEFT)) || (sx == -1 && stickBefore.x != -1) { f.move(-1, 0) }
        if hit(UInt32(CT_BUTTON_DPAD_RIGHT)) || (sx == 1 && stickBefore.x != 1) { f.move(1, 0) }
        if hit(UInt32(CT_BUTTON_CROSS)) { f.press() }
        if hit(UInt32(CT_BUTTON_CIRCLE)) { f.back() }
    }

    /**
     Leave in a friend's session, as the desktop's: where the host lets us put its console to rest (our player's
     maySleep, the last one out) and Closing the stream is not Leave it on, the stop question asks first; a guest
     never sends it to rest without being asked. While it joins again by itself there is nothing to ask about.
     */
    func askLeave() {
        guard let s = session, let r = s.room, s.phase == .playing, s.rejoin.isEmpty, r.me?.maySleep == true,
              PlaySettings.closing != PlaySettings.closeLeaveOn else { return leave() }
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
            leave(rest: rest)
        } else if rest, let c = consoleSession {
            restThenLeave(c)
        } else {
            leaveConsole()
        }
    }

    /// Rest mode, then the session ends: once the console said so, or after three seconds.
    func restThenLeave(_ c: ConsoleSession) {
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
                let own = self.own
                let q = own.quality(ps5: mc.ps5, home: true)
                let s = ConsoleSession(target: .console(mc), height: q.height, fps: q.fps, quality: q, micAtStart: own.micAtStart,
                                       savedPin: own.consolePin(mc), lossReported: own.lossReported,
                                       freshPicture: own.freshPicture)
                s.volume = Float(self.settings.gameVolume) / 100
                s.onEffect = { [weak self] o in self?.pads.effect(o) }
                s.onRumble = { [weak self] l, r in self?.rumble(l, r) }
                self.sentKind = -1
                old?.close()
                self.consoleSession = s
                self.extrasFor(playing: true)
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
            // Going live: the stream's page, behind the game (LiveUI.swift)
            LiveLayer()
            if let console = model.consoleSession {
                // A console woken in the room that stayed is a session of its own: its picture anew
                ConsolePlayView(session: console, pads: model.pads).id(ObjectIdentifier(console)).besideLiveChat()
            } else if let session = model.session, !model.joinFromPage {
                // Each session its own screen: joining again starts with nothing of the last one's (menu, turn notes);
                // joined from the Join page, the page stays until we are in (HomeView)
                PlayView(session: session, pads: model.pads, asks: model.playAsks).id(ObjectIdentifier(session)).besideLiveChat()
            } else {
                HomeView()
            }
            // Waiting in a streamer's viewer queue: its page over the start page, until our turn (ViewerQueue.swift)
            if let q = model.queueWait, model.session == nil, model.consoleSession == nil {
                QueueWaitPage(wait: q).id(ObjectIdentifier(q))
            }
            if let r = model.registering {
                RegisterView(console: r)
            }
            if let p = model.pairingComputer {
                PairView(computer: p)
            }
            if let g = model.sharesFor {
                GcShareView(computer: g) // What it shares… (Own views)
            }
            // A game computer's answer to Update, in the desktop's box
            Color.clear.frame(width: 0, height: 0)
                .ctDialog(item: model.ownInfo.map { OwnInfo(kicker: $0.kicker, title: $0.title, text: $0.text) }) { info in
                    .ownInfo(info) { model.ownInfo = nil }
                }
            // An invite from a link or Shortcuts: whose it is, and whether to join (another one meanwhile: a box of its own)
            Color.clear.frame(width: 0, height: 0)
                .ctDialog(item: model.outside) { invite in
                    .outside(invite, microphone: model.settings.voiceOn && !model.settings.voiceStartMuted,
                             webcam: model.settings.camOnStart && Webcam.available,
                             playing: model.consoleSession != nil, session: model.session != nil,
                             onJoin: { model.joinOutside(quiet: $0) }, onClose: { model.outside = nil })
                }
                .id(model.outside?.text ?? "")
            if let hud = model.hud {
                HudLayer(web: hud).besideLiveChat()
            }
            // Browser sources on the player's own screen, over the display (LiveWebPages.swift)
            LiveHostedView(view: LiveWebPages.shared.screen)
                .ignoresSafeArea()
                .besideLiveChat()
                .allowsHitTesting(false)
            // Hosting, over the game: the link to send while nobody is here yet, what helps when a friend could not get in
            if let place = model.friendCard, let h = model.hostShare {
                FirstFriendLayer(host: h, place: place, hud: model.hud) { model.playAsks.menuToggle += 1 }
            }
            // The room panel's Change… while hosting: the Host page in its switching way (as the desktop's)
            if model.switchAsk, model.hostShare != nil {
                HostPage(switching: true, start: { source, _ in
                    switch source {
                    case .console(let c, let away): model.switchToOwn(console: c, computer: nil, away: away)
                    case .computer(let g): model.switchToOwn(console: nil, computer: g)
                    case .talk: model.switchToTalk()
                    default: model.switchAsk = false
                    }
                }, close: { model.switchAsk = false })
                .background(Ct.ground.ignoresSafeArea())
            }
            if model.settingsOpen {
                SettingsView()
            }
            if model.teachOpen && model.settingsOpen {
                TeachView(pads: model.pads) { model.teachOpen = false }
                    .background(Ct.ground.ignoresSafeArea())
            }
            if model.teachReset && model.settingsOpen {
                ResetTeachView(pads: model.pads) { model.teachReset = false }
            }
            // Closing the stream's question, one's own console's Reconnect by itself (SessionViews.swift)
            SessionOverlays()
            if let looks = model.looks {
                LooksView(web: looks)
                    .ignoresSafeArea(edges: .bottom)
                    .background(Ct.ground.ignoresSafeArea())
            }
            if let keys = model.keysWeb {
                KeysView(web: keys)
                    .ignoresSafeArea(edges: .bottom)
                    .background(Ct.ground.ignoresSafeArea())
            }
            if model.friendsOpen {
                // As the desktop's panel: 460 at the right over whatever is open from 720 wide, else the whole screen
                FriendsPanelLayer(web: model.friends) { model.friendsOpen = false }
            }
            // Going live: "Viewers see: …" and the live settings over everything
            LiveTopLayer()
            // The stream menu's lists (its dock's, a player's, the chat's reactions), beside what opened them (StreamMenu.swift)
            SmPopupHost()
            // ---- the stream scenes' looks: this week's look notice (LooksNotice.swift)
            LooksNoticeLayer(allowed: { [model] in
                model.session == nil && model.consoleSession == nil && model.hostShare == nil && model.queueWait == nil && !model.settingsOpen
                    && model.looks == nil && !model.introOpen && !model.friendsOpen && model.registering == nil
                    && model.pairingComputer == nil && LiveStream.shared.settingsPage == nil
                    && !SupportNotice.shared.up
            })
            .onAppear { LooksNotice.connect(model) }
            // ---- end of the stream scenes' looks
            if model.introOpen {
                IntroView()
            }
            // The tests' picture (mobile.yml's --render-test): the renderer on colour bars, without a session
            if RenderTestView.which != nil {
                RenderTestView().ignoresSafeArea()
            }
            // The tests' pictures of the card for the first friend (--page friend-…), over a made-up game
            if FirstFriendTestView.wanted { FirstFriendTestView() }
            if let notice = model.notice {
                Text(notice).font(Ct.font(14)).foregroundColor(Ct.text).lineLimit(2)
                    .padding(.horizontal, 14).padding(.vertical, 8)
                    .background(RoundedRectangle(cornerRadius: 12).fill(Ct.popup))
                    .overlay(RoundedRectangle(cornerRadius: 12).stroke(Ct.lineStrong, lineWidth: 1))
                    .frame(maxHeight: .infinity, alignment: .top).padding(.top, 14)
                    .onTapGesture { model.openFriends(); model.notice = nil }
            }
            // The card after a good session (SupportNotice.swift): on the start page once nothing is over it (not the
            // session's end screen, a page, another question or the looks notice), and the app is in front
            SupportNoticeLayer(allowed: { [model] in model.startPageFree })
            // Your game night (GameNight.swift): its note on the start page once nothing is over it, and its sheet
            GameNightLayer(allowed: { [model] in model.startPageFree })
            // Clips (Clips.swift): the note that one was kept, and the page to cut it and make its video
            ClipsLayer(allowed: { [model] in model.startPageFree })
            // The app's questions and notes over everything, in the desktop's box (Dialogs.swift)
            DialogHost()
        }
        // The screen's size in the desktop's steps (Screen.swift), for every page's layout
        .providingCtScreen()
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

    /// The host of a session we are in made a new invite and handed it to us: its entry has that one now.
    static func renew(before: String, invite: String) -> [Recent] {
        let list = load().filter { $0.invite != invite }
            .map { $0.invite == before ? Recent(invite: invite, host: $0.host, time: $0.time) : $0 }
        UserDefaults.standard.set(try? JSONEncoder().encode(list), forKey: "recent")
        return list
    }
}

/// The display over the game picture: touches go through it, unless it is being arranged or shows the Just talk lobby
/// (not while something of the app's is in front of it).
struct HudLayer: View {
    @ObservedObject var web: HudWeb
    var body: some View {
        HudView(web: web)
            .ignoresSafeArea()
            .allowsHitTesting(web.touching && !web.stepped)
    }
}
