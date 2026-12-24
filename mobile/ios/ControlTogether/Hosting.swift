// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Sharing with friends from this iPhone or iPad (ct_host_*): one's own console or game computer
// (the host runs here, and goes on in the background while the console's sound plays), or this
// device's own screen (the host runs in the broadcast extension, DeviceShare.swift). The desktop
// app's Host page in short: Share with friends first (who gets in, a public room), then the panel
// with the invite, the room code, the link for web browsers, the relay, the voice chat, who is
// here, who knocks and the chat.

import CTCore
import SwiftUI
import UIKit

/// What is shared.
enum ShareKind: Equatable {
    case console(ps5: Bool)
    case gameComputer
    case device
}

/// What Share with friends chose: who gets in (ct_host_new's policy), and the room as ct_host_set_room takes it.
struct ShareChoice {
    let policy: Int
    let isPublic: Bool
    let room: String
    /// Live picture in the list.
    var preview = true
    /// A game computer is shared (mouse and keyboard, the desktop for friends).
    var gameComputer = false
    /// Room size, as the Host page chose it: friends besides the host (1 to 7, 15 with a relay).
    var maxGuests = 7
    /// Who controls, as the Host page chose it: 0 Together, 1 One at a time, 2 Only me, 3 Each their own.
    var mode = 0
    /// Just talk: no game at all, the players talk, write and see each other (ct_host_share_talk).
    var talk = false
}

/// The invites one by one, as the desktop's invite card has them ("" where there is none).
struct Invites: Equatable {
    var internet = ""
    var lan = ""
    var ipv6 = ""
    var web = ""
}

extension ConsoleSession {
    var shareKind: ShareKind {
        switch target {
        case .console(let c), .away(let c, _, _, _): return .console(ps5: c.ps5)
        case .gameComputer: return .gameComputer
        }
    }
}

struct Knock: Identifiable, Equatable {
    let id: String
    let name: String
    var web = false
    /// For a notice: how many more came with them.
    var more = 0

    /// "Ann wants to join", "Ann and 3 more want to join", as the desktop's note says it.
    func words(_ nameless: String) -> String {
        let who = name.isEmpty ? nameless : name
        return more > 0 ? "\(who) and \(more) more want to join" : "\(who) wants to join"
    }
}

/// A room shared from here: what the panel shows, and what it can do. The host is the core on this
/// device (one's console or game computer), or the broadcast extension (This device, `remote`).
final class HostShare: ObservableObject {
    @Published private(set) var invite = ""
    /// The link for friends in a web browser ("" without).
    @Published private(set) var web = ""
    /// The room code, "1234 5678 9012", while the list keeps it.
    @Published private(set) var code = ""
    @Published private(set) var isPublic: Bool
    @Published private(set) var listed = false
    @Published private(set) var listProblem = ""
    /// The relay: 0 off, 1 connecting, 2 connected, 3 failed.
    @Published private(set) var relay = 0
    @Published private(set) var relayError = ""
    @Published private(set) var relayFallback = false
    /// The meeting point, through which friends find this device: 0 off, 1 asking, 2 it answers, 3 it cannot be reached.
    @Published private(set) var meet = 0
    /// Another host holds this invite's room there, so friends do not find this one: a new invite helps.
    @Published private(set) var meetTaken = false
    /// What the router does with each new connection (2: another port every time), and whether no STUN server answers, so that
    /// there is no address to tell friends: some may not get in then.
    @Published private(set) var mapping = 0
    @Published private(set) var stunSilent = false
    /// How often a friend found this session at the meeting point and could not get in through the two routers; what helps
    /// then, the easiest first, and the message to send them (the core's words, coplay/reachhelp.h).
    @Published private(set) var unreached = 0
    @Published private(set) var helpSteps: [HelpStep] = []
    @Published private(set) var helpMessage = ""
    /// Somebody was in this room (they may have left again).
    @Published private(set) var hadFriend = false
    /// The card for the first friend (FirstFriend.swift) closed by hand: the link not again in this room; a friend who could
    /// not get in, until the next one.
    @Published private var linkClosed = false
    @Published private var unreachedClosed = 0
    /// Friends here as the state said last: whoever gets in makes "a friend could not get in" old news.
    private var friendsHere = 0
    /// What the relay's setting said at the start: shared without the relay then.
    @Published private(set) var relayProblem = ""
    @Published private(set) var problem = ""
    @Published private(set) var mode = "together"
    @Published private(set) var locked = false
    @Published private(set) var players: [Player] = []
    @Published private(set) var pending: [Knock] = []
    @Published private(set) var chat: [ChatLine] = []
    @Published private(set) var talking = false
    @Published private(set) var muted = false
    /// This device: the broadcast hears the microphone (switched on in iOS's window).
    @Published private(set) var micSeen = false
    /// Friends' webcams, the newest picture of each (JPEG) by slot; ours on or off, and its newest picture.
    @Published private(set) var cams: [Int: Data] = [:]
    @Published private(set) var camera = false
    @Published private(set) var ownCam: Data?
    private var webcam: Webcam?
    /// One's own music to the room, and a friend's heard here (ct_music_*): once sharing runs (not This device).
    @Published private(set) var ownMusic: OwnMusic?
    /// The desktop's Music… switches: friends play their own music to the room, friends control ours.
    @Published private(set) var guestsPlayMusic = false
    @Published private(set) var guestsControlMusic = false
    /// The chat's pictures (link previews) by hash.
    @Published private(set) var pictures: [String: Data] = [:]
    /// Guests' skins' files, by hash (Player.skinHash), checked; on the main thread.
    private(set) var skinFiles: [String: Data] = [:]
    func skinFile(_ hash: String) -> Data? { hash.isEmpty ? nil : skinFiles[hash] }
    /// Our messages while their preview is made.
    @Published private(set) var pendingChat: [PendingChat] = []
    private var pendingId = 0
    private var settings: AppSettings?
    /// This device's screen, shared by the broadcast extension.
    let device: Bool
    /// A game computer is shared; the room on the list (remote desktop only in a private one).
    private(set) var gameComputer = false
    /// Just talk: nothing is shared, the players talk, write and see each other.
    private(set) var talk = false

    // Room controls (ct_host_* "room controls"), as the state says them
    @Published private(set) var silenced: Set<Int> = []
    @Published private(set) var keyMouse: Set<Int> = []
    /// Who controls the game computer (remote desktop).
    @Published private(set) var controlling: Set<Int> = []
    @Published private(set) var maxGuests = 7
    @Published private(set) var maxGuestsLimit = 7
    @Published private(set) var systemButtons = true
    @Published private(set) var mayWake = false
    @Published private(set) var maySleep = false
    /// The console sleeps and the room stays.
    @Published private(set) var asleep = false
    /// The room's switch for mouse and keyboard (a game computer): with it on, friends one by one (keyMouse).
    @Published private(set) var keyMouseNewcomers = false
    @Published private(set) var invites = Invites()
    /// The router's answer to UPnP: 0 off, 1 asking, 2 answered; its problem; each port and what became of it.
    @Published private(set) var upnpState = 0
    @Published private(set) var upnpProblem = 0
    @Published private(set) var upnpPorts: [(port: Int, outcome: Int)] = []
    @Published private(set) var port = 0
    /// Who gets in now: 0 Join and play, 1 Join as viewers, 2 Ask to join.
    @Published private(set) var policy = 2
    /// Friends whose voice this device does not play (Mute %1 for me); the others still hear them.
    @Published private(set) var mutedHere: Set<Int> = []
    /// Who talks now (a voice louder than a murmur marks its friend for half a second), as a guest's session has it.
    @Published private(set) var speaking: Set<Int> = []
    private var heardAt: [Int: TimeInterval] = [:]
    private var heardSent: Set<Int> = []
    /// Voices on or off for us (the stream menu's Voices on): off, no friend's voice plays here.
    @Published private(set) var voicesHeard = true
    private var voicesHeardNow = true
    /// The display on the game picture (HudWeb) while one's own console is shared: the same as a guest's gets.
    var display: DisplayFeed? {
        didSet {
            guard let d = display else { return }
            for (hash, data) in pictures { d.blob(hash, data, skin: false) }
            for (hash, data) in skinFiles { d.blob(hash, data, skin: true) }
            if !displayState.isEmpty { d.state(displayState) }
            for (slot, jpeg) in cams { d.cam(slot, jpeg) }
        }
    }

    /// To the display on screen and, while live, the stream's pages.
    private func shown(_ what: (DisplayFeed) -> Void) {
        if let d = display { what(d) }
        if let d = LiveStream.shared.hostFeed(self) { what(d) }
    }

    /// A page of the stream just started (LiveStream): the pictures, skins and webcams there are.
    func catchUp(_ d: DisplayFeed) {
        for (hash, data) in pictures { d.blob(hash, data, skin: false) }
        for (hash, data) in skinFiles { d.blob(hash, data, skin: true) }
        for (slot, jpeg) in cams { d.cam(slot, jpeg) }
    }
    private var displayState = ""
    /// The room as the core said it last, whole, for the companion (AppCompanion.swift).
    private(set) var stateNow: StateNow?

    /// The room's title and game as Share with friends chose them, for the panel's heading.
    var roomTitle: String { roomField("title") }
    var roomGame: String { roomField("game") }
    private func roomField(_ key: String) -> String {
        guard let r = shareChoice?.room, let d = r.data(using: .utf8),
              let o = try? JSONSerialization.jsonObject(with: d) as? [String: Any] else { return "" }
        return (o[key] as? String ?? "").trimmingCharacters(in: .whitespacesAndNewlines)
    }
    private let mutedLock = NSLock()
    private var mutedSlots: Set<Int> = []
    /// The console of the room that stayed is being woken; the host wakes it from the panel.
    @Published var waking = false
    var wakeOwn: (() -> Void)?
    /// After a new invite, the new one is copied, as the desktop does.
    private var copyNext = false
    /// Who knocked last, for the note over the game picture.
    @Published var knocked: Knock?
    /// A friend asks to wake the sleeping console; the last one out put it to rest (their name).
    var onWake: ((String) -> Void)?
    var onSlept: ((String) -> Void)?

    private let gate = NSLock()
    private var handle: OpaquePointer?
    private var starting = false
    /// Friends' voices go to the console's sound while this is on (with `voiceGate`).
    private let voiceGate = NSLock()
    private var voicesOn = true
    private let audio: AudioOut?
    private weak var remote: DeviceShare?
    /// A public room's pictures in the list (RoomPictures): how often it takes one of the game, the players'.
    private var previewMs = 0
    private var nextPicture = Date.distantPast
    private var pictureTimer: Timer?
    private let faces = RoomFaces()
    /// What the game shows now (the console's next key frame), for the list's picture of the room.
    private var snapshot: ((@escaping (CGImage?) -> Void) -> Void)?

    // ---- turns, each their own, chat (the extension at the end of this file, HostTurns.swift)
    /// Who read how far, the reactions, the deleted messages: the host's own as everybody's.
    @Published var marks = Marks()
    /// One at a time: who plays, the turns, the clock; who may get control (0 the host).
    @Published var control = HostControl()
    @Published var playable: [Int] = [0]
    /// Each their own controller can be offered (a game computer takes several), and each friend's player number.
    @Published var eachOwn = false
    @Published var playerNumbers: [Int: Int] = [:]
    /// A game computer's modes and Steam's menus; nil for another source.
    @Published var gc: HostGc?
    /// The supporter's room link while it leads here, or why it does not.
    @Published var roomLink = ""
    @Published var roomLinkProblem = ""
    /// This device: each guest's statistics as the extension wrote them last.
    @Published var remoteStats: [GuestStat] = []
    /// The streamer's viewer queue (docs/viewer-queue.md, ViewerQueue.swift) as the state says it, and the state's object
    /// itself for the stream's scenes (web/js/live/scenes.js reads the session's room.queue).
    @Published var queue = HostQueue()
    var queueState: [String: Any] = [:]
    /// Whose webcam and whose writing the host passes on to nobody (the player menu), and who came from the queue.
    @Published private(set) var camBlocked: Set<Int> = []
    @Published private(set) var chatBlocked: Set<Int> = []
    @Published private(set) var fromQueue: Set<Int> = []
    /// What the host is told (a friend switching modes, its own turn), and the session's card for friends.
    var onNotice: ((String) -> Void)?
    var onCard: (([String: Any]?) -> Void)?
    /// The game computer's or console's name, for what the host is told ("Ava switches Deck to Desktop Mode.").
    var sourceName = ""
    private var noticeSeen = 0
    private var cardSent = ""
    private var turnTimer: Timer?
    private var noticedAfter = -2
    /// For the card: the host's name, what Share with friends chose, the game's picture once found.
    private var hostName = ""
    private var shareChoice: ShareChoice?
    private var coverUrl = ""

    /// Sharing one's own console or game computer: the host here, set up as the settings say.
    init(name: String, avatar: Data?, choice: ShareChoice, settings: AppSettings, audio: AudioOut) {
        device = false
        isPublic = choice.isPublic
        gameComputer = choice.gameComputer
        self.audio = audio
        self.settings = settings
        hostName = name
        shareChoice = choice
        guestsPlayMusic = settings.guestsPlayMusic
        guestsControlMusic = settings.guestsControlMusic
        var cb = ct_callbacks()
        cb.user = Unmanaged.passUnretained(self).toOpaque()
        cb.http_post = HostNet.post
        cb.state = { user, json in
            guard let user, let json, let data = String(cString: json).data(using: .utf8),
                  let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any] else { return }
            let h = Unmanaged<HostShare>.fromOpaque(user).takeUnretainedValue()
            DispatchQueue.main.async { h.apply(o) }
        }
        // Everybody's emotes, ours too, and the controller's wheel: to the display
        cb.emote = { user, json in
            guard let user, let json else { return }
            let text = String(cString: json)
            let h = Unmanaged<HostShare>.fromOpaque(user).takeUnretainedValue()
            // Create held and the right stick pressed: the player's own Save clip (Clips.swift)
            if text == "{\"keep\":true}" { return DispatchQueue.main.async { Clips.shared.onSave?() } }
            DispatchQueue.main.async { h.shown { $0.emote(text) } }
        }
        cb.chat = { user, json in
            guard let user, let json, let data = String(cString: json).data(using: .utf8),
                  let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any] else { return }
            let h = Unmanaged<HostShare>.fromOpaque(user).takeUnretainedValue()
            let line = HostShare.chatLine(o)
            DispatchQueue.main.async { h.chat = Array((h.chat.filter { $0.seq != line.seq } + [line]).suffix(200)) }
        }
        cb.audio = { user, stream, pcm, frames, channels, rate in
            guard let user, let pcm, stream >= Int32(CT_STREAM_VOICE) else { return }
            Unmanaged<HostShare>.fromOpaque(user).takeUnretainedValue().voice(stream, pcm, Int(frames), Int(channels), Double(rate))
        }
        // Who read how far, reactions, deleted messages
        cb.marks = { user, json in
            guard let user, let json, let m = Session.parseMarks(String(cString: json)) else { return }
            let h = Unmanaged<HostShare>.fromOpaque(user).takeUnretainedValue()
            DispatchQueue.main.async { h.marks = m }
        }
        // Friends' webcams
        cb.cam = { user, slot, jpeg, size in
            guard let user, let jpeg, size > 0 else { return }
            let h = Unmanaged<HostShare>.fromOpaque(user).takeUnretainedValue()
            let data = Data(bytes: jpeg, count: size)
            DispatchQueue.main.async {
                h.cams[Int(slot)] = data
                h.shown { $0.cam(Int(slot), data) }
            }
        }
        // Players' pictures, for the list of public rooms; the chat's link previews' pictures
        cb.blob = { user, hash, data, size in
            guard let user, let hash, let data else { return }
            let h = Unmanaged<HostShare>.fromOpaque(user).takeUnretainedValue()
            let key = String(cString: hash)
            let bytes = Data(bytes: data, count: size)
            // A guest's controller skin (the core sends them with the pictures): drawn only when it is the project's
            if bytes.count > 4, bytes.prefix(4) == Data("PSKN".utf8) {
                guard ct_skin_check(data, size) != 0 else { return }
                DispatchQueue.main.async {
                    h.skinFiles[key] = bytes
                    h.shown { $0.blob(key, bytes, skin: true) }
                }
                return
            }
            h.faces.blob(key, bytes)
            DispatchQueue.main.async {
                h.pictures[key] = bytes
                h.shown { $0.blob(key, bytes, skin: false) }
                if h.isPublic, let f = h.faces.again() { h.withAnyHandle { RoomPictures.sendFaces($0, f) } }
            }
        }
        // Somebody knocks, a friend asks to wake the console, the last one out put it to rest
        cb.host_event = { user, json in
            guard let user, let json, let data = String(cString: json).data(using: .utf8),
                  let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any] else { return }
            let h = Unmanaged<HostShare>.fromOpaque(user).takeUnretainedValue()
            DispatchQueue.main.async { h.event(o) }
        }
        let relaySetup = settings.relaySetup
        var error = [CChar](repeating: 0, count: 256)
        let a = avatar ?? Data()
        // Seven friends at most, fifteen with a relay (the core keeps to it); as many as the Host page chose
        talk = choice.talk
        let guests = Int32(min(relaySetup.mode != 0 ? 15 : 7, max(1, choice.maxGuests)))
        let made = a.withUnsafeBytes {
            ct_host_new(name, a.isEmpty ? nil : $0.bindMemory(to: UInt8.self).baseAddress, a.count, guests,
                        Int32(choice.policy), &cb, &error, error.count)
        }
        handle = made
        guard let h = made else { return }
        relayProblem = HostShare.wayIn(h, settings: settings)
        _ = ct_host_set_web(h, settings.hostWeb ? 1 : 0)
        ct_host_set_room(h, choice.room)
        let key = settings.validSupporterKey
        if !key.isEmpty { ct_host_set_supporter(h, key) }
        // One's nameplate and entrance, which the app checked one owns: everybody sees them
        ct_host_set_plate(h, settings.ownPlate())
        ct_host_set_entrance(h, settings.ownEntrance())
        // One's controller in front of the cover in the list: a bought skin with its proof, which this
        // installation's key signs for the room (a supporter's skin needs none)
        let look = settings.ownLook()
        if let pad = settings.ownPad(look) {
            if pad.isSkin, !look.proof.isEmpty, let seed = look.seed, seed.count == 32 {
                seed.withUnsafeBytes { ct_host_set_pad(h, 2, pad.id, "", pad.shape, look.proof, $0.bindMemory(to: UInt8.self).baseAddress) }
            } else if pad.isSkin {
                ct_host_set_pad(h, 2, pad.id, "", pad.shape, "", nil)
            } else {
                ct_host_set_pad(h, 1, pad.colour, pad.own, pad.shape, "", nil)
            }
        }
        HostShare.roomSetup(h, settings: settings, preview: choice.preview, gameComputer: choice.gameComputer, device: choice.talk)
        // A game computer's modes for friends, and the supporter's room link kept pointing here
        ct_host_set_guests_switch_modes(h, settings.guestsSwitchModes ? 1 : 0)
        if !key.isEmpty && !settings.roomLinkName.isEmpty { ct_host_set_room_link(h, settings.roomLinkName, settings.roomLinkSpelling) }
        // A public room shows the game's picture from Sony's catalog, and one of the game now and then
        let (pub, titleId) = RoomPictures.publicTitle(choice.room)
        if pub && !titleId.isEmpty {
            let room = choice.room
            RoomPictures.cover(titleId: titleId) { [weak self] cover in
                guard !cover.isEmpty else { return }
                DispatchQueue.main.async { self?.coverUrl = cover }
                self?.withAnyHandle { ct_host_set_room($0, RoomPictures.room(room, cover: cover)) }
            }
        }
        if pub {
            pictureTimer = Timer.scheduledTimer(withTimeInterval: 1, repeats: true) { [weak self] _ in self?.roomPicture() }
        }
    }

    /// Every second: a picture of the game as often as the list of public rooms takes one.
    private func roomPicture() {
        // No picture of the screen for the list while streamer mode is on, as the desktop's
        guard previewMs > 0, !Streamer.shared.on, Date() >= nextPicture, let take = snapshot else { return }
        nextPicture = Date().addingTimeInterval(Double(max(previewMs, 15000)) / 1000)
        take { [weak self] image in
            guard let image, let jpeg = RoomPictures.jpeg(image, width: 640, height: 360, most: 48 * 1024) else { return }
            self?.withAnyHandle { RoomPictures.sendPicture($0, jpeg) }
        }
    }

    /// Your game night (GameNight.swift): sharing's half second, as ct_night_step_host says it (0 once it is over).
    func nightStep(_ night: OpaquePointer) -> (id: UInt32, lead: UInt32) {
        var out: (UInt32, UInt32) = (0, 0)
        withHandle { h in
            var lead: UInt32 = 0
            out = (ct_night_step_host(night, h, &lead), lead)
        }
        return out
    }

    /// We saved a clip of the last seconds: everybody in the session reads it.
    func tellClip(_ seconds: Int) { withHandle { ct_host_tell_clip($0, Int32(seconds)) } }

    /// A picture of what is shared now, for your game night (as for the list's picture of the room); nil without one.
    func still(_ done: @escaping (CGImage?) -> Void) {
        guard let take = snapshot else { return done(nil) }
        take(done)
    }

    /// The game and its console as the room says them (ct_host_set_room's JSON), for your game night's cards.
    var nightGame: (game: String, console: String) {
        guard let d = shareChoice?.room.data(using: .utf8), let o = try? JSONSerialization.jsonObject(with: d) as? [String: Any]
        else { return ("", "") }
        let console = o["console"] as? String ?? ""
        return (o["game"] as? String ?? "", ["ps5": "PS5", "ps4": "PS4", "pc": "PC", "xbox": "Xbox"][console] ?? "")
    }

    /// The host while it is there, starting or not (what is safe at any time: the room, its pictures).
    private func withAnyHandle(_ body: (OpaquePointer) -> Void) {
        gate.lock()
        defer { gate.unlock() }
        if let h = handle { body(h) }
    }

    /// This device: the broadcast extension is the host; this shows what it writes and sends it commands.
    init(remote: DeviceShare) {
        device = true
        isPublic = false
        audio = nil
        self.remote = remote
    }

    /// The tests' room (FirstFriendTestView): what a made-up state says, no host and no network.
    init(test state: [String: Any]) {
        device = false
        isPublic = false
        audio = nil
        apply(state)
    }

    /// Starts sharing what `session` plays (none: Just talk, no game at all); the invite comes into `invite`.
    func start(_ session: ConsoleSession?) {
        gate.lock()
        guard let h = handle, !starting else {
            gate.unlock()
            problem = "Sharing could not start here."
            return
        }
        starting = true
        gate.unlock()
        let address = HostNet.localAddress()
        DispatchQueue.global().async { [self] in
            var link = [CChar](repeating: 0, count: 2048)
            var why = [CChar](repeating: 0, count: 256)
            var ok = ct_host_start(h, address, &link, link.count, &why, why.count) != 0
            // The UDP port of Settings › Hosting is taken here (another app has it): any free one then
            if !ok && (settings?.hostPort ?? 0) != 0 && ct_host_set_ports(h, 0, 0) != 0 {
                ok = ct_host_start(h, address, &link, link.count, &why, why.count) != 0
            }
            let text = String(cString: link)
            let reason = String(cString: why)
            gate.lock()
            starting = false
            let gone = handle == nil
            gate.unlock()
            if gone {
                // Closed while it started
                ct_host_free(h)
                return
            }
            DispatchQueue.main.async { [self] in
                if ok {
                    if self.invite.isEmpty { self.invite = Rooms.shown(text) }
                    if let session { withHandle { session.shareWith($0) } } else { withHandle { ct_host_share_talk($0) } }
                    // Who controls, as the Host page chose it (each their own once the game computer is shared)
                    if let m = shareChoice?.mode, m != 0, session != nil { withHandle { ct_host_set_mode($0, Int32(m)) } }
                    // Our own music, and a friend's played to the room: heard here at the Music volume
                    let audio = self.audio
                    withHandle { h in
                        self.ownMusic = OwnMusic.host(h) { pcm, frames in
                            audio?.play(stream: OwnMusic.stream, pcm, frames: frames, channels: 2, rate: 48000)
                        }
                    }
                    ownMusic?.setGuests(control: guestsControlMusic, play: guestsPlayMusic)
                    applyTurnChoices()
                    applyQueueChoices()
                    self.snapshot = { [weak session] done in
                        if let session { session.still(done) } else { done(nil) }
                    }
                } else {
                    problem = reason.isEmpty ? "Sharing could not start here." : HostShare.plain(reason)
                }
            }
        }
    }

    /// Emotes: the packs we may send (our proofs; a supporter every one).
    lazy var emotePacks: [String] = settings.map { Emotes.packs(proofs: $0.proofs, seed: $0.installationSeed) } ?? ["free"]

    func setEmotePack(_ pack: String) {
        settings?.emotePack = pack
        let packs = emotePacks.joined(separator: ",")
        let wheel: Int32 = (settings?.emoteWheel ?? true) ? 1 : 0
        withHandle { ct_host_set_emotes($0, packs, pack, wheel) }
    }

    /// Our emote: to everybody, and back on the display at once. False sooner than a second after the last.
    @discardableResult func emote(_ pack: String, _ index: Int) -> Bool {
        guard emotePacks.contains(pack) else { return false }
        var sent = false
        withHandle { sent = ct_host_emote($0, pack, Int32(index)) != 0 }
        return sent
    }

    private func withHandle(_ body: (OpaquePointer) -> Void) {
        gate.lock()
        defer { gate.unlock() }
        if let h = handle, !starting { body(h) }
    }

    private func voice(_ stream: Int32, _ pcm: UnsafePointer<Int16>, _ frames: Int, _ channels: Int, _ rate: Double) {
        let slot = Int(stream) - Int(CT_STREAM_VOICE)
        if isMutedHere(slot) { return } // Mute %1 for me
        noteVoice(slot, pcm, frames * max(1, channels))
        voiceGate.lock()
        defer { voiceGate.unlock() }
        if voicesOn && voicesHeardNow { audio?.play(stream: stream, pcm, frames: frames, channels: channels, rate: rate) }
    }

    /// Who talks: a voice louder than a murmur marks its friend for half a second.
    private func noteVoice(_ slot: Int, _ pcm: UnsafePointer<Int16>, _ count: Int) {
        var peak: Int32 = 0
        for i in 0..<count { peak = max(peak, abs(Int32(pcm[i]))) }
        let now = ProcessInfo.processInfo.systemUptime
        mutedLock.lock()
        if peak > 1500 { heardAt[slot] = now }
        let talking = Set(heardAt.filter { now - $0.value < 0.5 }.keys)
        let changed = talking != heardSent
        if changed { heardSent = talking }
        mutedLock.unlock()
        if changed { DispatchQueue.main.async { [weak self] in self?.speaking = talking } }
    }

    /// Voices on or off for us, at once.
    func setVoicesHeard(_ on: Bool) {
        voicesHeard = on
        voiceGate.lock()
        voicesHeardNow = on
        voiceGate.unlock()
    }

    /// Going live (LiveStream): the host for its flags (LIVE, left out of streams) and its Twitch login.
    func withLiveHandle(_ body: (OpaquePointer) -> Void) { if !device { withHandle(body) } }

    /// This device while shared (the room panel's Sharing, kept as Settings › This device keeps them): the bit rate
    /// (kbit/s, 0 Auto by the picture) and the sound ("" what the apps play, "none"), taken by the extension at once.
    func setDeviceBitrate(_ kbps: Int) {
        AppOptions.deviceKbps = kbps
        let p = DevicePicture.of(height: AppOptions.deviceHeight, fps: AppOptions.deviceFps, kbps: kbps)
        remote?.send(["do": "bitrate", "kbps": p.kbps])
        objectWillChange.send()
    }

    func setDeviceSound(_ from: String) {
        AppOptions.deviceSound = from
        remote?.send(["do": "sound", "from": from])
        objectWillChange.send()
    }

    /// The room's state as the core has it (ct_host_new's state JSON), on the main thread.
    func apply(_ o: [String: Any]) {
        stateNow = StateNow(state: o)
        LiveStream.shared.hostState(self, o)
        // The display on the game picture: the host is "you" there
        if !device {
            var state = o
            if state["you"] == nil, let me = (o["players"] as? [[String: Any]])?.first(where: { $0["host"] as? Bool ?? false }) {
                state["you"] = me["slot"] as? Int ?? 0
            }
            if let data = try? JSONSerialization.data(withJSONObject: state), let json = String(data: data, encoding: .utf8) {
                displayState = json
                display?.state(json)
            }
        }
        players = (o["players"] as? [[String: Any]] ?? []).map { p in
            Player(slot: p["slot"] as? Int ?? 0, name: p["name"] as? String ?? "", host: p["host"] as? Bool ?? false,
                   inControl: p["inControl"] as? Bool ?? false, canControl: p["canControl"] as? Bool ?? false,
                   controller: p["controller"] as? Int ?? 0, web: p["web"] as? Bool ?? false, supporter: p["supporter"] as? Bool ?? false,
                   mayWake: false, battery: p["battery"] as? Int ?? 255, media: p["media"] as? Int ?? 0, avatar: p["avatar"] as? String ?? "",
                   pad: PadLook.ofPlayer(p["look"], controller: p["controller"] as? Int ?? 0),
                   skinHash: (p["look"] as? [String: Any])?["skin"] as? String ?? "",
                   plate: p["plate"] as? String ?? "", runsQueue: p["runsQueue"] as? Bool ?? false)
        }
        pending = (o["pending"] as? [[String: Any]] ?? []).map {
            Knock(id: $0["id"] as? String ?? "", name: $0["name"] as? String ?? "", web: $0["web"] as? Bool ?? false)
        }
        mode = o["mode"] as? String ?? "together"
        locked = o["locked"] as? Bool ?? false
        if let i = o["invite"] as? String, !i.isEmpty {
            let now = Rooms.shown(i)
            // After a new invite, the new one to send, as the desktop copies it
            if copyNext && now != invite {
                copyNext = false
                UIPasteboard.general.string = now
            }
            invite = now
        }
        web = o["web"] as? String ?? ""
        code = o["code"] as? String ?? ""
        listed = o["listed"] as? Bool ?? false
        listProblem = HostShare.plain(o["listProblem"] as? String ?? "")
        relay = o["relay"] as? Int ?? 0
        relayError = HostShare.plain(o["relayError"] as? String ?? "")
        relayFallback = o["relayFallback"] as? Bool ?? false
        meet = o["meet"] as? Int ?? 0
        meetTaken = o["meetTaken"] as? Bool ?? false
        // The project's relay is gone, and the room is private since: it does not go back on the list by itself
        if isPublic && (o["madePrivate"] as? Bool ?? false) { isPublic = false }
        mapping = o["mapping"] as? Int ?? 0
        stunSilent = o["stunSilent"] as? Bool ?? false
        unreached = o["unreached"] as? Int ?? 0
        hadFriend = o["hadFriend"] as? Bool ?? false
        let steps = HelpStep.list(o["helpSteps"])
        if steps != helpSteps { helpSteps = steps }
        helpMessage = HostShare.plain(o["helpMessage"] as? String ?? "")
        // Somebody got in since: whoever could not before, or another
        let friends = players.filter { !$0.host }.count
        if friends != friendsHere {
            friendsHere = friends
            if friends > 0 { unreachedClosed = unreached }
        }
        let ms = o["previewMs"] as? Int ?? 0
        if ms > 0 && previewMs <= 0 { nextPicture = Date().addingTimeInterval(1.5) }
        previewMs = ms
        applyRoom(o)
        if isPublic && !device, let f = faces.players(players.map { $0.avatar }) {
            withAnyHandle { RoomPictures.sendFaces($0, f) }
        }
        applyExtras(o)
    }

    // ---- room controls: the desktop's player menu, room panel and Network page

    /**
     Before sharing starts: the way friends come in, as the settings say it: the meeting point and the STUN server, one's own
     servers, the relay, the Network page's ports, address and UPnP. Why the relay is left out, or "".
     */
    static func wayIn(_ h: OpaquePointer, settings: AppSettings) -> String {
        _ = ct_host_set_network(h, settings.meet ? 1 : 0, settings.stun)
        // One's own meeting point, list of rooms and page (Settings › Network & invites)
        AppOptions.hostServers(h)
        var problem = ""
        let relay = settings.relaySetup
        if relay.mode != 0 {
            var why = [CChar](repeating: 0, count: 256)
            if ct_host_set_relay(h, relay.mode, relay.key, &why, why.count) == 0 {
                problem = plain(String(cString: why))
                _ = ct_host_set_relay(h, 0, nil, nil, 0)
            }
        }
        if ct_host_set_ports(h, Int32(settings.hostPort), Int32(settings.hostWebPort)) == 0 { _ = ct_host_set_ports(h, 0, 0) }
        ct_host_set_public_address(h, settings.hostAddress)
        ct_host_set_upnp(h, settings.hostUpnp ? 1 : 0)
        return problem
    }

    /// Before sharing starts: the room's choices kept from the last time.
    static func roomSetup(_ h: OpaquePointer, settings: AppSettings, preview: Bool, gameComputer: Bool, device: Bool) {
        // Emotes: the packs we may send, the one chosen last, the controller's wheel while shared
        let packs = Emotes.packs(proofs: settings.proofs, seed: settings.installationSeed).joined(separator: ",")
        ct_host_set_emotes(h, packs, settings.emotePack, settings.emoteWheel ? 1 : 0)
        ct_host_set_room_preview(h, preview ? 1 : 0)
        guard !device else { return }
        ct_host_set_system_buttons(h, settings.hostSystemButtons ? 1 : 0)
        ct_host_set_guests_may_sleep(h, settings.hostMaySleep ? 1 : 0)
        // Only one's own console sleeps and wakes from here (not a game computer)
        ct_host_set_guests_may_wake(h, settings.hostKeepRoomAsleep && !gameComputer ? 1 : 0)
        if gameComputer { ct_host_set_key_mouse_newcomers(h, settings.hostKeyMouse ? 1 : 0) }
    }

    /// The room controls' part of the state.
    private func applyRoom(_ o: [String: Any]) {
        let list = o["players"] as? [[String: Any]] ?? []
        func slots(_ key: String) -> Set<Int> { Set(list.filter { $0[key] as? Bool ?? false }.map { $0["slot"] as? Int ?? 0 }) }
        silenced = slots("silenced")
        keyMouse = slots("keyMouse")
        controlling = slots("desktop")
        camBlocked = slots("camBlocked")
        chatBlocked = slots("chatBlocked")
        fromQueue = slots("fromQueue")
        maxGuests = o["maxGuests"] as? Int ?? 7
        maxGuestsLimit = o["maxGuestsLimit"] as? Int ?? 7
        systemButtons = o["systemButtons"] as? Bool ?? true
        mayWake = o["guestsMayWake"] as? Bool ?? false
        maySleep = o["guestsMaySleep"] as? Bool ?? false
        asleep = o["asleep"] as? Bool ?? false
        keyMouseNewcomers = o["keyMouseNewcomers"] as? Bool ?? false
        port = o["port"] as? Int ?? 0
        policy = o["policy"] as? Int ?? policy
        if let i = o["invites"] as? [String: Any] {
            func shown(_ key: String) -> String { (i[key] as? String).map { $0.isEmpty ? "" : Rooms.shown($0) } ?? "" }
            let now = Invites(internet: shown("internet"), lan: shown("lan"), ipv6: shown("ipv6"), web: i["web"] as? String ?? "")
            if now != invites { invites = now }
        }
        let u = o["upnp"] as? [String: Any] ?? [:]
        upnpState = u["state"] as? Int ?? 0
        upnpProblem = u["problem"] as? Int ?? 0
        upnpPorts = (u["ports"] as? [[String: Any]] ?? []).map { (port: $0["port"] as? Int ?? 0, outcome: $0["outcome"] as? Int ?? 0) }
    }

    /// Somebody knocks, a friend asks to wake the console, the last one out put it to rest.
    func event(_ o: [String: Any]) {
        let name = o["name"] as? String ?? ""
        switch o["event"] as? String ?? "" {
        case "knock": knocked = Knock(id: o["id"] as? String ?? "", name: name, web: o["web"] as? Bool ?? false, more: o["more"] as? Int ?? 0)
        case "wake": onWake?(name)
        case "sleep": onSlept?(name)
        default: break
        }
    }

    /// Let them play, or Only let them watch.
    func letPlay(_ slot: Int, _ on: Bool) { withHandle { ct_host_set_can_control($0, Int32(slot), on ? 1 : 0) } }

    /// Mute for everybody, or Let everybody hear them again.
    func silence(_ slot: Int, _ on: Bool) {
        if device { remote?.send(["do": "silence", "slot": slot, "on": on]) } else { withHandle { ct_host_set_silenced($0, Int32(slot), on ? 1 : 0) } }
    }

    /// Remove and block.
    func block(_ slot: Int) {
        if device { remote?.send(["do": "block", "slot": slot]) } else { withHandle { ct_host_block($0, Int32(slot)) } }
    }

    /// Room size: friends besides the host.
    func roomSize(_ n: Int) {
        if device { remote?.send(["do": "maxGuests", "n": n]) } else { withHandle { _ = ct_host_set_max_guests($0, Int32(n)) } }
    }

    /// Make a new invite: the ones handed out stop working, who is in stays; the new one is copied, as on the desktop.
    func newInvite() {
        copyNext = true
        if device { remote?.send(["do": "newInvite"]) } else { withHandle { ct_host_new_invite($0) } }
    }

    /// End for everyone, new invite: everybody leaves, the chat starts empty, the game goes on.
    func startOver() {
        copyNext = true
        if device { remote?.send(["do": "startOver"]) } else { withHandle { ct_host_start_over($0) } }
        chat = []
    }

    /// Who gets in from now on (kept for the next sharing too): 0 Join and play, 1 Join as viewers, 2 Ask to join.
    func setPolicy(_ p: Int) {
        policy = p
        if device {
            settings?.shareDevicePolicy = p
            remote?.send(["do": "policy", "policy": p])
        } else {
            settings?.sharePolicy = p
            withHandle { ct_host_set_join_policy($0, Int32(p)) }
        }
    }

    /// Mute %1 for me, or Hear %1 again: this device plays their voice or not.
    func muteHere(_ slot: Int, _ on: Bool) {
        if on { mutedHere.insert(slot) } else { mutedHere.remove(slot) }
        mutedLock.lock()
        mutedSlots = mutedHere
        mutedLock.unlock()
    }

    /// Any thread: whether this device leaves out a friend's voice.
    func isMutedHere(_ slot: Int) -> Bool {
        mutedLock.lock()
        defer { mutedLock.unlock() }
        return mutedSlots.contains(slot)
    }

    func setSystemButtons(_ on: Bool) {
        settings?.hostSystemButtons = on
        withHandle { ct_host_set_system_buttons($0, on ? 1 : 0) }
    }

    func setMaySleep(_ on: Bool) {
        settings?.hostMaySleep = on
        withHandle { ct_host_set_guests_may_sleep($0, on ? 1 : 0) }
    }

    /// Room stays while it sleeps: friends can wake the console.
    func setKeepRoomAsleep(_ on: Bool) {
        settings?.hostKeepRoomAsleep = on
        withHandle { ct_host_set_guests_may_wake($0, on ? 1 : 0) }
    }

    /// Mouse and keyboard (a game computer): for one friend, and the room's switch for it at all; nobody has them by coming in.
    func setKeyMouse(_ slot: Int, _ on: Bool) { withHandle { ct_host_set_key_mouse($0, Int32(slot), on ? 1 : 0) } }

    func setKeyMouseNewcomers(_ on: Bool) {
        settings?.hostKeyMouse = on
        withHandle { ct_host_set_key_mouse_newcomers($0, on ? 1 : 0) }
    }

    /// Let them control the game computer (remote desktop), or take it back.
    func letControl(_ slot: Int, _ on: Bool) { withHandle { ct_host_set_desktop($0, Int32(slot), on ? 1 : 0) } }

    /// The console sleeps and the room stays (the session with it may end), or not any more.
    func setAsleep(_ on: Bool) { withHandle { ct_host_set_console_asleep($0, on ? 1 : 0) } }

    /// Another console or game computer of one's own, in the same room (the room panel's Change…): shared from now on.
    func sharing(_ session: ConsoleSession) {
        shareAgain(session)
        sourceName = session.name
        talk = false
        objectWillChange.send()
    }

    /// Nothing shared any more, the room staying for talking (Just talk), as the desktop's switch to it.
    func switchToTalk() {
        withHandle { ct_host_share_talk($0) }
        snapshot = nil
        talk = true
        objectWillChange.send()
    }

    /// One's own console awake again: shared from now on, in the room that stayed.
    func shareAgain(_ session: ConsoleSession) {
        withHandle { session.shareWith($0) }
        snapshot = { [weak session] done in
            if let session { session.still(done) } else { done(nil) }
        }
    }

    /// The link everybody can open: the page for web browsers, which opens the app for one who has it; "" without.
    var webLink: String { invites.web.isEmpty ? web : invites.web }
    /// The app's own invite for friends anywhere.
    var appInvite: String { invites.internet.isEmpty ? invite : invites.internet }
    /// What to send a friend: that link, or the app's invite where there is none.
    var friendLink: String { webLink.isEmpty ? appInvite : webLink }

    /// What the card for the first friend says now (FirstFriend.swift); nil: nothing, or not yet.
    var firstFriend: FirstFriendNews? {
        if friendLink.isEmpty { return nil }
        if unreached > unreachedClosed { return .failed }
        return linkClosed || hadFriend ? nil : .waiting
    }

    /// Its ×.
    func closeFirstFriend(_ news: FirstFriendNews) {
        if news == .failed { unreachedClosed = unreached } else { linkClosed = true }
    }

    /// The router forwards every port to this device: friends get in whatever the routers are like.
    private var routerOpen: Bool {
        upnpState == 2 && upnpProblem == 0 && !upnpPorts.isEmpty && upnpPorts.allSatisfy { $0.outcome == 1 || $0.outcome == 2 }
    }

    /// Whether friends over the internet get in, as far as the app can tell (the desktop's coplayReachGood); nil while nothing is known.
    var reachGood: Bool? {
        if meetTaken { return false }
        if relay != 0 && !relayFallback { return relay == 1 ? nil : relay == 2 }
        if routerOpen && meet != 3 { return true }
        // Without the meeting point only the router's answer counts
        if meet == 0 { return upnpState == 2 && !upnpPorts.isEmpty ? false : nil }
        if unreached > 0 { return false }
        switch meet {
        // A router that gives every connection a new port, or no address to tell friends
        case 2: return mapping != 2 && !stunSilent
        case 3: return false
        default: return nil
        }
    }

    /// Why some friends over the internet may not get in (reachGood), in the desktop's words; nil while there is nothing to
    /// say. What the router answered (upnpText) and what helps a friend who could not (helpSteps) are said on their own.
    var internetText: String? {
        if meetTaken {
            return "Another session already uses this invite, so friends over the internet do not find yours. Make a new invite and send that one."
        }
        guard relay == 0 || relayFallback else { return nil }
        // No address of one's own on the internet: a forwarded port cannot help
        let noPublic = upnpState == 2 && upnpProblem == 2
        if meet == 2 && !routerOpen && unreached == 0 {
            if mapping == 2 {
                return "Your router gives every connection a new port (symmetric NAT). Friends with an ordinary router may still get in"
                    + (noPublic ? "." : "; if not, forward UDP port \(port).")
            }
            if stunSilent {
                return "No STUN server answers, so friends cannot be told this device's address on the internet. Over IPv6 it may still work"
                    + (noPublic ? "." : "; otherwise forward UDP port \(port).")
            }
        }
        guard meet == 3 else { return nil }
        if routerOpen {
            return "The meeting point cannot be reached, so friends in a web browser cannot find you. Your router forwards UDP port \(port) to this device, so friends with the app get in with the Internet invite."
        }
        if noPublic { return "The meeting point cannot be reached, so friends over the internet cannot find you." }
        return "The meeting point cannot be reached: friends over the internet need UDP port \(port) forwarded to this device."
    }

    /// What the router said about the ports (UPnP), in the desktop's words; nil while there is nothing to say.
    var upnpText: String? {
        guard upnpState == 2 else { return nil }
        func words(_ ports: [Int]) -> String {
            let p = ports.sorted()
            return p.count <= 1 ? "UDP port \(p.first ?? port)" : "UDP ports \(p.dropLast().map(String.init).joined(separator: ", ")) and \(p.last!)"
        }
        let asked = upnpPorts.map(\.port)
        if upnpProblem == 1 {
            return "Your router did not answer when asked to open the ports (UPnP is off there, or it has none). If a friend cannot connect, forward \(words(asked)) to this device yourself."
        }
        if upnpProblem == 2 {
            return "Your router has no internet address of its own: it is behind your provider's network or another router, so forwarding ports cannot help on this connection. Where a friend cannot get in, a relay helps (Settings › Hosting)."
        }
        let opened = upnpPorts.filter { $0.outcome == 1 }.map(\.port)
        let forwarded = upnpPorts.filter { $0.outcome == 2 }.map(\.port)
        let taken = upnpPorts.filter { $0.outcome == 3 }.map(\.port)
        let refused = upnpPorts.filter { $0.outcome == 4 }.map(\.port)
        var out: [String] = []
        if !opened.isEmpty || !forwarded.isEmpty {
            let what = words(opened + forwarded)
            let all = taken.isEmpty && refused.isEmpty && opened.count + forwarded.count == asked.count
            let tail = all ? ", so friends get in whatever their own router is like." : "."
            out.append(forwarded.isEmpty ? "The app opened \(what) on your router for this session" + tail : "Your router forwards \(what) to this device" + tail)
        }
        if !taken.isEmpty {
            out.append("Your router already forwards \(words(taken)) to another device, so the app left it alone. If a friend cannot connect, change that in the router, or choose another port under Settings › Hosting.")
        }
        if !refused.isEmpty { out.append("Your router did not open \(words(refused)). If a friend cannot connect, forward it to this device yourself.") }
        return out.isEmpty ? nil : out.joined(separator: " ")
    }

    /// This device: what the extension wrote (its state with the room's, and the chat).
    func applyRemote(_ o: [String: Any], chat lines: [[String: Any]]) {
        if let h = o["host"] as? [String: Any] { apply(h) }
        isPublic = o["public"] as? Bool ?? false
        problem = HostShare.plain(o["problem"] as? String ?? "")
        relayProblem = HostShare.plain(o["relayProblem"] as? String ?? "")
        micSeen = o["micSeen"] as? Bool ?? false
        talking = o["talking"] as? Bool ?? false
        muted = o["muted"] as? Bool ?? false
        let list = lines.map(HostShare.chatLine)
        if list != chat { chat = list }
        applyRemoteExtras(o)
    }

    /// The core's words with the links' names people know (it still writes the old "psrpt…" in places).
    static func plain(_ text: String) -> String {
        text.replacingOccurrences(of: "psrpt-relay://", with: "controltogether-relay://")
            .replacingOccurrences(of: "psrpt://", with: "controltogether://")
    }

    static func chatLine(_ o: [String: Any]) -> ChatLine {
        var line = ChatLine(seq: o["seq"] as? Int ?? 0, up: o["up"] as? Int ?? 0, slot: o["slot"] as? Int ?? 0, name: o["name"] as? String ?? "",
                            text: o["text"] as? String ?? "", own: o["own"] as? Bool ?? false, history: false)
        line.reply = o["reply"] as? Int ?? 0
        line.time = (o["time"] as? NSNumber)?.intValue ?? 0
        if let e = o["embed"] as? [String: Any] {
            line.embed = Embed(url: e["url"] as? String ?? "", site: e["site"] as? String ?? "", title: e["title"] as? String ?? "",
                               description: e["description"] as? String ?? "", image: e["image"] as? String ?? "")
        }
        return line
    }

    // ---- what the panel does

    func setMode(_ m: Int32) { if !device { withHandle { ct_host_set_mode($0, m) } } }

    func admit(_ k: Knock, _ allow: Bool) {
        if device { remote?.send(["do": "admit", "id": k.id, "allow": allow]) } else { withHandle { ct_host_admit($0, k.id, allow ? 1 : 0) } }
    }

    func kick(_ slot: Int) {
        if device { remote?.send(["do": "kick", "slot": slot]) } else { withHandle { ct_host_kick($0, Int32(slot)) } }
    }

    func lock(_ on: Bool) {
        if device { remote?.send(["do": "lock", "on": on]) } else { withHandle { ct_host_lock($0, on ? 1 : 0) } }
    }

    /// Writes in the chat as the desktop's host: with the preview of the first link (made here, where the
    /// settings let it), the :shortcodes: as emoji.
    func say(_ text: String, reply: Int = 0, previews: Bool) {
        let t = text.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !t.isEmpty else { return }
        pendingId += 1
        let id = pendingId
        pendingChat.append(PendingChat(id: id, text: LinkPreview.emoji(t)))
        let go: (LinkPreviewResult?) -> Void = { [weak self] p in
            guard let self else { return }
            self.pendingChat.removeAll { $0.id == id }
            if self.device {
                var c: [String: Any] = ["do": "chat", "text": t, "reply": reply]
                if let p {
                    c["url"] = p.url
                    c["site"] = p.site
                    c["title"] = p.title
                    c["description"] = p.description
                    if let jpeg = p.jpeg { c["jpeg"] = jpeg.base64EncodedString() }
                }
                self.remote?.send(c)
                return
            }
            let jpeg = p?.jpeg ?? Data()
            self.withHandle { h in
                jpeg.withUnsafeBytes { raw in
                    _ = ct_host_chat_embed(h, t, UInt32(max(0, reply)), p?.url ?? "", p?.site ?? "", p?.title ?? "", p?.description ?? "",
                                           jpeg.isEmpty ? nil : raw.bindMemory(to: UInt8.self).baseAddress, jpeg.count)
                }
            }
        }
        if previews { LinkPreview.make(for: t, done: go) } else { go(nil) }
    }

    /// Our Spotify Jam for the room ("" none): friends get Join the Jam. False when it is no Jam's link.
    @Published private(set) var jam = ""
    func setJam(_ link: String) -> Bool {
        let t = link.trimmingCharacters(in: .whitespacesAndNewlines)
        var ok = false
        withHandle { ok = ct_host_set_jam($0, t) != 0 }
        if ok { jam = t }
        return ok
    }

    /// The desktop's Music… switches, kept for the next sharing.
    func setGuestsMusic(play: Bool, control: Bool) {
        guestsPlayMusic = play
        guestsControlMusic = control
        settings?.guestsPlayMusic = play
        settings?.guestsControlMusic = control
        ownMusic?.setGuests(control: control, play: play)
    }

    /// The voice chat: the host's microphone open or closed (iOS asks for it the first time).
    func talk(_ on: Bool) {
        talking = on
        if device {
            remote?.send(["do": "mic", "open": on, "muted": muted])
            remote?.microphone(on && !muted)
            return
        }
        guard let audio else { return }
        if on {
            audio.onMic = { [weak self] pcm, frames, rate in self?.withHandle { ct_host_mic($0, pcm, frames, Int32(rate)) } }
        }
        withHandle { ct_host_set_mic($0, on ? 1 : 0, muted ? 1 : 0) }
        audio.microphone(on)
        if !on { audio.onMic = nil }
    }

    func mute(_ on: Bool) {
        muted = on
        if device {
            remote?.send(["do": "mic", "open": talking, "muted": on])
            remote?.microphone(talking && !on)
        } else { withHandle { ct_host_set_mic($0, talking ? 1 : 0, on ? 1 : 0) } }
    }

    /// This device: the broadcast ends.
    func stopRemote() { remote?.send(["do": "stop"]) }

    /// Our webcam on or off, as everybody sees it (iOS asks for the camera the first time). This device:
    /// its pictures go to the extension, while the app is in front (iOS lets no app use the camera behind another).
    func setCamera(_ on: Bool) {
        camera = on
        if !on {
            ownCam = nil
            webcam?.stop()
        }
        if device { remote?.send(["do": "camera", "on": on]) } else { withAnyHandle { ct_host_set_camera($0, on ? 1 : 0) } }
        guard on else { return }
        let w = webcam ?? Webcam()
        webcam = w
        w.onFrame = { [weak self] jpeg in
            guard let self else { return }
            DispatchQueue.main.async { if self.camera { self.ownCam = jpeg } }
            if self.device {
                self.remote?.sendOwnCam(jpeg)
            } else {
                self.withAnyHandle { h in jpeg.withUnsafeBytes { ct_host_cam(h, $0.bindMemory(to: UInt8.self).baseAddress, jpeg.count) } }
            }
        }
        w.start()
    }

    /// This device: a friend's webcam picture, from the extension.
    func camCame(_ slot: Int, _ jpeg: Data) { cams[slot] = jpeg }

    /// Stops sharing one's console or game computer (it goes on by itself).
    func close() {
        webcam?.stop()
        webcam = nil
        closeExtras()
        guard !device else { return }
        pictureTimer?.invalidate()
        pictureTimer = nil
        snapshot = nil
        voiceGate.lock()
        voicesOn = false
        voiceGate.unlock()
        if talking {
            audio?.microphone(false)
            audio?.onMic = nil
            talking = false
        }
        gate.lock()
        let h = handle
        handle = nil
        let later = starting // freed where it starts, once it has
        gate.unlock()
        let own = ownMusic
        ownMusic = nil
        guard let h, !later else { return }
        // This stays alive until the core is gone: its callbacks point at it
        DispatchQueue.global().async {
            own?.close() // before the host it plays to
            ct_host_free(h)
            withExtendedLifetime(self) {}
        }
    }
}

/**
 The room while this device is shared: a card of its own (the device's screen is what friends see),
 in the design of the stream menu's room panel (HostRoomPanel, HostRoom.swift): the connection and
 going live along the top, then the room, the players, the voice chat and the chat; the chat big in
 the card's place while open.
 */
struct HostPanel: View {
    @ObservedObject var host: HostShare
    /// On the start page (This device): a card in the page, not over it.
    var embedded = false
    let stop: () -> Void
    /// Back to the game (one's console or game computer).
    var close: (() -> Void)?
    /// The whole chat, in the card's place.
    @State private var chatOpen = false

    var body: some View {
        if chatOpen {
            RoomChatView(source: host) { chatOpen = false }
                .frame(height: 560)
                .background(RoundedRectangle(cornerRadius: 22).fill(Ct.card))
                .overlay(RoundedRectangle(cornerRadius: 22).stroke(Sm.brand.opacity(0.45), lineWidth: 1))
                .clipShape(RoundedRectangle(cornerRadius: 22))
        } else if embedded {
            card
        } else {
            ScrollView { card }.frame(maxWidth: 560).padding(16)
        }
    }

    private var card: some View {
        VStack(alignment: .leading, spacing: 10) {
            ConnectionPill(info: ConnectionInfo(text: host.invite.isEmpty ? "Getting ready…" : host.talk ? "Just talking" : "Sharing this device",
                                               waiting: host.invite.isEmpty), fill: true)
            Flow(spacing: 8) {
                if let close { TopPill(text: "Back to the game", icon: "back", id: "share.back", action: close) }
                GoLivePill()
                ClipPill()
                LiveDockMenus()
            }
            LivePanel()
            HostRoomPanel(host: host, openChat: { chatOpen = true }, stop: stop)
        }
        .padding(16)
        .frame(maxWidth: .infinity, alignment: .leading)
        .background(RoundedRectangle(cornerRadius: 22).fill(Sm.panel))
        .overlay(RoundedRectangle(cornerRadius: 22).stroke(Sm.edge, lineWidth: 1))
    }
}

/// The sharing panel's Music, as the desktop's Music… menu: one's own music, whether friends play theirs
/// and control ours, stopping it; a friend's that plays now.
struct HostMusicSection: View {
    @ObservedObject var host: HostShare
    @ObservedObject var music: OwnMusic
    @State private var open = false

    var body: some View {
        VStack(alignment: .leading, spacing: 10) {
            Text("MUSIC").font(Ct.font(12, .bold)).foregroundColor(Ct.heading).padding(.top, 8)
            let s = music.state
            if s.dj != 0 {
                HStack(spacing: 10) {
                    CoverArt(image: music.friendCovers[s.djNow.cover].flatMap { UIImage(others: $0) }, size: 44, radius: 9)
                    VStack(alignment: .leading, spacing: 1) {
                        Text("Now playing · \(s.djName)").font(Ct.font(11, .heavy)).foregroundColor(Ct.headingSoft)
                        Text(s.djNow.title.isEmpty ? "Music" : s.djNow.title).font(Ct.font(14, .semibold)).foregroundColor(Ct.text).lineLimit(1)
                        if !s.djNow.artist.isEmpty { Text(s.djNow.artist).font(Ct.font(12)).foregroundColor(Ct.textSoft).lineLimit(1) }
                    }
                    Spacer(minLength: 0)
                    MusicBars(playing: s.djNow.playing)
                }
                .padding(10)
                .background(RoundedRectangle(cornerRadius: 12).fill(Ct.raised))
            } else if s.on, s.current >= 0, s.current < s.list.count {
                let song = s.list[s.current]
                HStack(spacing: 10) {
                    CoverArt(image: music.covers[song.uri], size: 44, radius: 9)
                    VStack(alignment: .leading, spacing: 1) {
                        Text("Now playing").font(Ct.font(11, .heavy)).foregroundColor(Ct.headingSoft)
                        Text(song.title).font(Ct.font(14, .semibold)).foregroundColor(Ct.text).lineLimit(1)
                        if !song.artist.isEmpty { Text(song.artist).font(Ct.font(12)).foregroundColor(Ct.textSoft).lineLimit(1) }
                    }
                    Spacer(minLength: 0)
                    MusicBars(playing: s.sounding)
                }
                .padding(10)
                .background(RoundedRectangle(cornerRadius: 12).fill(Ct.raised))
            }
            Flow(spacing: 8) {
                Button("Your own music…") { open = true }.buttonStyle(CtButtonStyle(primary: !s.on))
                if s.on { Button("Stop the music") { music.stop() }.buttonStyle(CtButtonStyle(primary: false)) }
            }
            choice("Guests play music to the room",
                   host.guestsPlayMusic ? "On: friends play their own music to everybody, the last who starts" : "Off: only you play music to the room",
                   Binding(get: { host.guestsPlayMusic }, set: { host.setGuestsMusic(play: $0, control: host.guestsControlMusic) }))
            choice("Guests control the music",
                   host.guestsControlMusic ? "On: friends play, pause and skip your music too" : "Off: only you play, pause and skip it",
                   Binding(get: { host.guestsControlMusic }, set: { host.setGuestsMusic(play: host.guestsPlayMusic, control: $0) }))
            // Share your Spotify Jam…, and why no other app's sound can be the music here (RoomMusicMore.swift)
            HostJamView(host: host)
        }
        .sheet(isPresented: $open) { OwnMusicSheet(music: music).presentationDetents([.large]) }
    }

    private func choice(_ title: String, _ line: String, _ on: Binding<Bool>) -> some View {
        HStack(alignment: .top, spacing: 12) {
            VStack(alignment: .leading, spacing: 2) {
                Text(title).font(Ct.font(15, .semibold)).foregroundColor(Ct.text)
                Text(line).font(Ct.font(12)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true)
            }
            Spacer(minLength: 8)
            Toggle("", isOn: on).labelsHidden().tint(Ct.buttonFrom)
        }
    }
}

/// Friends' webcams while sharing, and ours mirrored, as the tiles over the game show them.
struct HostCams: View {
    @ObservedObject var host: HostShare

    var body: some View {
        let shown = host.players.filter { !$0.host && $0.media & 4 != 0 && host.cams[$0.slot] != nil }
        VStack(spacing: 6) {
            ForEach(shown) { p in CamTile(jpeg: host.cams[p.slot]!, name: p.name, mirror: false) }
            if host.camera, let own = host.ownCam { CamTile(jpeg: own, name: "You", mirror: true) }
        }
    }
}

// MARK: - turns, each their own, chat
//
// As the desktop's Who plays and its host (HostTurns.swift shows them): one at a time, each their
// own controller, a game computer's modes for friends, the chat's marks, each guest's statistics,
// the session's card for friends, the host's own notices.

extension HostShare {
    /// Once sharing runs: who plays when one plays at a time, as the host chose it last time.
    fileprivate func applyTurnChoices() {
        guard let s = settings else { return }
        withHandle { h in
            ct_host_set_may_pass(h, s.turnMayPass ? 1 : 0)
            ct_host_set_turn_minutes(h, Int32(s.turnMinutes))
            ct_host_set_host_takes_turns(h, s.turnHostTakes ? 1 : 0)
            ct_host_set_skip_absent(h, s.turnSkipAbsent ? 1 : 0)
            ct_host_set_turn_policy(h, Int32(s.turnPolicy))
        }
    }

    func setTurnPolicy(_ policy: Int) {
        settings?.turnPolicy = policy
        withHandle { ct_host_set_turn_policy($0, Int32(policy)) }
    }

    func giveControl(_ slot: Int) { withHandle { ct_host_give_control($0, Int32(slot)) } }

    func setMayPass(_ on: Bool) {
        settings?.turnMayPass = on
        withHandle { ct_host_set_may_pass($0, on ? 1 : 0) }
    }

    func setTurnMinutes(_ minutes: Int) {
        settings?.turnMinutes = minutes
        withHandle { ct_host_set_turn_minutes($0, Int32(minutes)) }
    }

    func setHostTakesTurns(_ on: Bool) {
        settings?.turnHostTakes = on
        withHandle { ct_host_set_host_takes_turns($0, on ? 1 : 0) }
    }

    func setSkipAbsent(_ on: Bool) {
        settings?.turnSkipAbsent = on
        withHandle { ct_host_set_skip_absent($0, on ? 1 : 0) }
    }

    func pauseTurns(_ on: Bool) { withHandle { ct_host_pause_turns($0, on ? 1 : 0) } }
    func nextTurn() { withHandle { ct_host_next_turn($0) } }
    func extendTurn(_ minutes: Int) { withHandle { ct_host_extend_turn($0, Int32(minutes)) } }
    func moveInTurns(_ slot: Int, _ delta: Int) { withHandle { ct_host_move_in_turns($0, Int32(slot), Int32(delta)) } }
    /// Each their own controller: a friend becomes player `number` (2 to 4); whoever was it gets theirs.
    func setPlayerNumber(_ slot: Int, _ number: Int) { withHandle { ct_host_set_player_number($0, Int32(slot), Int32(number)) } }

    /// Mode switch for guests (a SteamOS game computer), kept for the next sharing.
    func setGuestsSwitchModes(_ on: Bool) {
        settings?.guestsSwitchModes = on
        withAnyHandle { ct_host_set_guests_switch_modes($0, on ? 1 : 0) }
    }

    // The chat as the guests have it
    func react(_ seq: Int, _ emoji: String, _ on: Bool) {
        if device {
            remote?.send(["do": "react", "seq": seq, "emoji": emoji, "on": on])
        } else {
            withHandle { ct_host_react($0, UInt32(seq), emoji, on ? 1 : 0) }
        }
    }

    func deleteMessage(_ seq: Int) {
        if device { remote?.send(["do": "delete", "seq": seq]) } else { withHandle { ct_host_chat_delete($0, UInt32(seq)) } }
    }

    func read(_ seq: Int) {
        guard seq > 0, seq > (marks.read[0] ?? 0) else { return }
        if device { remote?.send(["do": "read", "seq": seq]) } else { withHandle { ct_host_chat_read($0, UInt32(seq)) } }
    }

    /// Each guest's connection now (cheap enough every second), their line as Settings chooses it.
    func guestStats() -> [GuestStat] {
        if device { return remoteStats }
        var text = ""
        let items = UInt32(settings?.guestItems ?? Int(CT_GUEST_DEFAULT))
        withHandle { h in
            let need = ct_host_guest_stats_json(h, items, nil, 0)
            var out = [CChar](repeating: 0, count: max(need, 2))
            _ = ct_host_guest_stats_json(h, items, &out, out.count)
            text = String(cString: out)
        }
        return GuestStat.parseAll(text)
    }

    /// What the state says of the turns, each their own, a game computer's modes, the room link, and what to tell.
    fileprivate func applyExtras(_ o: [String: Any]) {
        control = HostControl(o["control"] as? [String: Any])
        let can = o["playable"] as? [Int] ?? []
        playable = can.isEmpty ? [0] : can
        eachOwn = o["eachOwn"] as? Bool ?? false
        var numbers: [Int: Int] = [:]
        for (k, v) in o["playerNumbers"] as? [String: Any] ?? [:] {
            if let slot = Int(k), let n = v as? Int { numbers[slot] = n }
        }
        playerNumbers = numbers
        if let g = o["gc"] as? [String: Any] {
            gc = HostGc(mode: g["mode"] as? Int ?? 0, switching: g["switching"] as? Int ?? 0, steamMenu: g["steamMenu"] as? Bool ?? false,
                        guestsSwitchModes: g["guestsSwitchModes"] as? Bool ?? false)
        } else {
            gc = nil
        }
        roomLink = o["roomLink"] as? String ?? ""
        // The streamer's viewer queue (ViewerQueue.swift)
        applyQueue(o["queue"] as? [String: Any])
        let problem = HostShare.plain(o["roomLinkProblem"] as? String ?? "")
        // The room link does not lead here: said once, as the desktop's notice
        if !problem.isEmpty && problem != roomLinkProblem { onNotice?("Your room link does not lead here: " + problem) }
        roomLinkProblem = problem
        // A friend switching the game computer's modes, and the like (the desktop says the game computer's name)
        let seq = o["noticeSeq"] as? Int ?? 0
        if seq != noticeSeen {
            noticeSeen = seq
            if var text = o["notice"] as? String, !text.isEmpty {
                if !sourceName.isEmpty {
                    text = text.replacingOccurrences(of: "switches the game computer to", with: "switches \(sourceName) to")
                        .replacingOccurrences(of: "The game computer did not switch modes.", with: "\(sourceName) did not switch modes.")
                }
                onNotice?(text)
            }
        }
        armTurnNotice()
        if let card = friendsCard() {
            let text = (try? JSONSerialization.data(withJSONObject: card, options: [.sortedKeys])).map { String(decoding: $0, as: UTF8.self) } ?? ""
            if text != cardSent {
                cardSent = text
                onCard?(card)
            }
        } else if !cardSent.isEmpty {
            cardSent = ""
            onCard?(nil)
        }
    }

    /// This device: the marks and each guest's statistics the extension wrote.
    fileprivate func applyRemoteExtras(_ o: [String: Any]) {
        if let m = o["marks"] as? String, let parsed = Session.parseMarks(m), parsed != marks { marks = parsed }
        if let s = o["stats"] as? String { remoteStats = GuestStat.parseAll(s) }
    }

    /// "Your turn in half a minute": once per turn of somebody else, while the host is next on a clock.
    private func armTurnNotice() {
        turnTimer?.invalidate()
        turnTimer = nil
        let c = control
        let next = mode == "turns" && c.policy == "turns" && c.next == 0 && c.holder != 0 && c.turnMs > 0 && !c.paused
        guard next, noticedAfter != c.holder else { return }
        let left = c.leftNow()
        guard left > 0 else { return }
        let holder = c.holder
        turnTimer = Timer.scheduledTimer(withTimeInterval: Double(max(0, left - 30000)) / 1000, repeats: false) { [weak self] _ in
            self?.noticedAfter = holder
            self?.onNotice?("Your turn in half a minute: get ready.")
        }
    }

    /**
     * The session's card as friends see it (the desktop's GetCoPlayInviteCard): in their list with Join
     * while there is room and it is not closed, and in a chat with Invite. Nil before the invite.
     */
    func friendsCard() -> [String: Any]? {
        guard !invite.isEmpty else { return nil }
        var room: [String: Any] = [:]
        if let c = shareChoice, let data = c.room.data(using: .utf8), let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any] {
            room = o
        }
        let title = (room["title"] as? String ?? "").trimmingCharacters(in: .whitespaces)
        let name = device ? (players.first { $0.host }?.name ?? "") : hostName
        let who = name.isEmpty ? "A friend" : name
        return [
            "invite": invite, "web": web,
            "title": title.isEmpty ? who + "'s session" : title,
            "host": name, "game": room["game"] as? String ?? "", "cover": coverUrl, "console": room["console"] as? String ?? "",
            "policy": policy == 2 ? "ask" : policy == 1 ? "watch" : "open",
            "control": mode == "turns" ? "turns" : mode == "host" ? "host" : mode == "each" ? "each" : "all",
            "players": max(1, players.count), "max": maxGuests + 1, "locked": locked, "talk": talk,
        ]
    }

    /// This device: what Share with friends chose (for the card).
    func remember(choice: ShareChoice) { shareChoice = choice }

    /// Settings › Stream statistics › Your guests too.
    var settingsGuestStats: Bool { (settings ?? AppSettings()).guestStatsOn }

    fileprivate func closeExtras() {
        turnTimer?.invalidate()
        turnTimer = nil
        if !cardSent.isEmpty {
            cardSent = ""
            onCard?(nil)
        }
    }
}

// MARK: - the streamer's viewer queue (docs/viewer-queue.md)
//
// As the desktop's ViewerQueueWindow and its player menu: the queue on and off, how it works, the rounds, each viewer's
// rights, and in every room a player's webcam and chat passed on or not. ViewerQueue.swift shows them; This device's
// broadcast extension does them there.

extension HostShare {
    /// The queue on, with the settings kept from last time (the core takes them first), or off (every turn ends).
    func queueOn(_ on: Bool) {
        let json = (settings ?? AppSettings()).queueJson
        if device {
            remote?.send(["do": "queueOn", "on": on, "settings": json])
            return
        }
        withHandle { h in
            if on { ct_host_queue_set(h, json) }
            ct_host_queue_on(h, on ? 1 : 0)
        }
    }

    /// How the queue works, changed on its screen (any of ct_host_queue_set's keys): kept for the next time too.
    func queueSet(_ change: [String: Any]) {
        (settings ?? AppSettings()).keepQueue(change)
        let json = ViewerQueues.json(change)
        if device { remote?.send(["do": "queueSet", "json": json]) } else { withHandle { ct_host_queue_set($0, json) } }
    }

    /// Round over: everybody from the queue leaves ("Your turn is over"), the next ones are called.
    func queueRoundOver() {
        if device { remote?.send(["do": "queueRoundOver"]) } else { withHandle { ct_host_queue_round_over($0) } }
    }

    /// Keep them a round: the round starts again with the same players.
    func queueKeepRound() {
        if device { remote?.send(["do": "queueKeepRound"]) } else { withHandle { ct_host_queue_keep_round($0) } }
    }

    /// Takes a viewer out of the line, or ends their turn.
    func queueRemove(_ entry: String) {
        if device { remote?.send(["do": "queueRemove", "entry": entry]) } else { withHandle { ct_host_queue_remove($0, entry) } }
    }

    /// What one viewer may use: `which` 0 microphone, 1 webcam, 2 chat.
    func queueOwn(_ entry: String, _ which: Int, _ on: Bool) {
        if device {
            remote?.send(["do": "queueOwn", "entry": entry, "which": which, "on": on])
        } else {
            withHandle { ct_host_queue_own($0, entry, Int32(which), on ? 1 : 0) }
        }
    }

    /// Webcam off for everybody, or Let everybody see their webcam (the player menu, in every room).
    func setCamBlocked(_ slot: Int, _ blocked: Bool) {
        if device {
            remote?.send(["do": "camBlocked", "slot": slot, "on": blocked])
        } else {
            withHandle { ct_host_set_cam_blocked($0, Int32(slot), blocked ? 1 : 0) }
        }
    }

    /// Chat off for them, or Let them write in the chat.
    func setChatBlocked(_ slot: Int, _ blocked: Bool) {
        if device {
            remote?.send(["do": "chatBlocked", "slot": slot, "on": blocked])
        } else {
            withHandle { ct_host_set_chat_blocked($0, Int32(slot), blocked ? 1 : 0) }
        }
    }

    /**
     A guest runs the viewer queue for their stream (docs/viewer-queue.md, "A guest runs the queue"): the player menu's "Let
     <name> run the viewer queue" (`slot`), "Take the viewer queue back" and the queue's Take it back (0). That guest's app
     shows the queue and puts its card on their stream; this one keeps letting viewers in, through the relay.
     */
    func queueManager(_ slot: Int) {
        if device { remote?.send(["do": "queueManager", "slot": slot]) } else { withHandle { ct_host_queue_manager($0, Int32(slot)) } }
    }

    /// What the guest that runs the queue chose for how it works (the state's), kept for the next time as the host's own.
    func keepManagersChoices(_ q: HostQueue) {
        let s = settings ?? AppSettings()
        guard q.seats != s.queueSeats || q.turnMinutes != s.queueTurnMinutes || q.skipAbsent != s.queueSkipAbsent
            || q.subscribersFirst != s.queueSubscribersFirst || q.twitchOnly != s.queueTwitchOnly
            || q.mic != s.queueMic || q.camera != s.queueCamera || q.chat != s.queueChat else { return }
        s.keepQueue(["seats": q.seats, "turnMinutes": q.turnMinutes, "skipAbsent": q.skipAbsent, "mic": q.mic, "camera": q.camera, "chat": q.chat,
                     "subscribersFirst": q.subscribersFirst, "twitchOnly": q.twitchOnly])
    }

    /// Once sharing runs: how the queue works, as kept, so that its screen shows it before it is on (This device: in
    /// the extension, from the setup).
    fileprivate func applyQueueChoices() {
        let json = (settings ?? AppSettings()).queueJson
        withHandle { ct_host_queue_set($0, json) }
    }
}
