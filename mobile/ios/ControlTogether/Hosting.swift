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
    /// Our messages while their preview is made.
    @Published private(set) var pendingChat: [PendingChat] = []
    private var pendingId = 0
    private var settings: AppSettings?
    /// This device's screen, shared by the broadcast extension.
    let device: Bool
    /// A game computer is shared; the room on the list (remote desktop only in a private one).
    private(set) var gameComputer = false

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
            DispatchQueue.main.async { h.cams[Int(slot)] = data }
        }
        // Players' pictures, for the list of public rooms; the chat's link previews' pictures
        cb.blob = { user, hash, data, size in
            guard let user, let hash, let data else { return }
            let h = Unmanaged<HostShare>.fromOpaque(user).takeUnretainedValue()
            let key = String(cString: hash)
            let bytes = Data(bytes: data, count: size)
            h.faces.blob(key, bytes)
            DispatchQueue.main.async {
                h.pictures[key] = bytes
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
        // Seven friends at most, fifteen with a relay (the core keeps to it)
        let made = a.withUnsafeBytes {
            ct_host_new(name, a.isEmpty ? nil : $0.bindMemory(to: UInt8.self).baseAddress, a.count, relaySetup.mode != 0 ? 15 : 7,
                        Int32(choice.policy), &cb, &error, error.count)
        }
        handle = made
        guard let h = made else { return }
        _ = ct_host_set_network(h, settings.meet ? 1 : 0, settings.stun)
        // One's own meeting point, list of rooms and page (Settings › Network & invites)
        AppOptions.hostServers(h)
        _ = ct_host_set_web(h, settings.hostWeb ? 1 : 0)
        if relaySetup.mode != 0 {
            var why = [CChar](repeating: 0, count: 256)
            if ct_host_set_relay(h, relaySetup.mode, relaySetup.key, &why, why.count) == 0 {
                relayProblem = HostShare.plain(String(cString: why))
                _ = ct_host_set_relay(h, 0, nil, nil, 0)
            }
        }
        ct_host_set_room(h, choice.room)
        let key = settings.validSupporterKey
        if !key.isEmpty { ct_host_set_supporter(h, key) }
        HostShare.roomSetup(h, settings: settings, preview: choice.preview, gameComputer: choice.gameComputer, device: false)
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

    /// Starts sharing what `session` plays; the invite comes into `invite`.
    func start(_ session: ConsoleSession) {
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
                    withHandle { session.shareWith($0) }
                    // Our own music, and a friend's played to the room: heard here at the Music volume
                    let audio = self.audio
                    withHandle { h in
                        self.ownMusic = OwnMusic.host(h) { pcm, frames in
                            audio?.play(stream: OwnMusic.stream, pcm, frames: frames, channels: 2, rate: 48000)
                        }
                    }
                    ownMusic?.setGuests(control: guestsControlMusic, play: guestsPlayMusic)
                    applyTurnChoices()
                    self.snapshot = { [weak session] done in
                        if let session { session.still(done) } else { done(nil) }
                    }
                } else {
                    problem = reason.isEmpty ? "Sharing could not start here." : HostShare.plain(reason)
                }
            }
        }
    }

    private func withHandle(_ body: (OpaquePointer) -> Void) {
        gate.lock()
        defer { gate.unlock() }
        if let h = handle, !starting { body(h) }
    }

    private func voice(_ stream: Int32, _ pcm: UnsafePointer<Int16>, _ frames: Int, _ channels: Int, _ rate: Double) {
        if isMutedHere(Int(stream) - Int(CT_STREAM_VOICE)) { return } // Mute %1 for me
        voiceGate.lock()
        defer { voiceGate.unlock() }
        if voicesOn { audio?.play(stream: stream, pcm, frames: frames, channels: channels, rate: rate) }
    }

    /// Going live (LiveStream): the host for its flags (LIVE, left out of streams) and its Twitch login.
    func withLiveHandle(_ body: (OpaquePointer) -> Void) { if !device { withHandle(body) } }

    /// The room's state as the core has it (ct_host_new's state JSON), on the main thread.
    func apply(_ o: [String: Any]) {
        LiveStream.shared.hostState(self, o)
        players = (o["players"] as? [[String: Any]] ?? []).map { p in
            Player(slot: p["slot"] as? Int ?? 0, name: p["name"] as? String ?? "", host: p["host"] as? Bool ?? false,
                   inControl: p["inControl"] as? Bool ?? false, canControl: p["canControl"] as? Bool ?? false,
                   controller: p["controller"] as? Int ?? 0, web: p["web"] as? Bool ?? false, supporter: p["supporter"] as? Bool ?? false,
                   mayWake: false, battery: p["battery"] as? Int ?? 255, media: p["media"] as? Int ?? 0, avatar: p["avatar"] as? String ?? "")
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

    /// Before sharing starts: the Network page's ports, address and UPnP, and the room's choices kept from the last time.
    static func roomSetup(_ h: OpaquePointer, settings: AppSettings, preview: Bool, gameComputer: Bool, device: Bool) {
        if ct_host_set_ports(h, Int32(settings.hostPort), Int32(settings.hostWebPort)) == 0 { _ = ct_host_set_ports(h, 0, 0) }
        ct_host_set_public_address(h, settings.hostAddress)
        ct_host_set_upnp(h, settings.hostUpnp ? 1 : 0)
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
        case "knock": knocked = Knock(id: o["id"] as? String ?? "", name: name, web: o["web"] as? Bool ?? false)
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

    /// Mouse and keyboard for a friend, and for everybody who comes (a game computer).
    func setKeyMouse(_ slot: Int, _ on: Bool) { withHandle { ct_host_set_key_mouse($0, Int32(slot), on ? 1 : 0) } }

    func setKeyMouseNewcomers(_ on: Bool) {
        settings?.hostKeyMouse = on
        withHandle { ct_host_set_key_mouse_newcomers($0, on ? 1 : 0) }
    }

    /// Let them control the game computer (remote desktop), or take it back.
    func letControl(_ slot: Int, _ on: Bool) { withHandle { ct_host_set_desktop($0, Int32(slot), on ? 1 : 0) } }

    /// The console sleeps and the room stays (the session with it may end), or not any more.
    func setAsleep(_ on: Bool) { withHandle { ct_host_set_console_asleep($0, on ? 1 : 0) } }

    /// One's own console awake again: shared from now on, in the room that stayed.
    func shareAgain(_ session: ConsoleSession) {
        withHandle { session.shareWith($0) }
        snapshot = { [weak session] done in
            if let session { session.still(done) } else { done(nil) }
        }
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

/// The sharing panel: the invite to send, the room code, the link for browsers, the voice chat, who
/// is here, who knocks, how everybody plays, the chat.
struct HostPanel: View {
    @ObservedObject var host: HostShare
    /// On the start page (This device): a card in the page, not over it.
    var embedded = false
    let stop: () -> Void
    /// Back to the game (one's console or game computer).
    var close: (() -> Void)?
    @State private var text = ""
    /// New invite…: what it does, and the way back, open.
    @State private var newInviteOpen = false
    /// Settings › Chat: Preview links I post.
    @AppStorage("chat_previews") private var previews = true
    /// Each guest's statistics, every second while the panel shows; whose every number is open.
    @State private var stats: [Int: GuestStat] = [:]
    @State private var statsSlot: Int?
    /// The whole chat, as a guest's.
    @State private var chatOpen = false
    private let statsTick = Timer.publish(every: 1, on: .main, in: .common).autoconnect()

    var body: some View {
        panel
            .onReceive(statsTick) { _ in
                // Settings › Stream statistics › Your guests too, as the desktop's
                guard host.settingsGuestStats else {
                    if !stats.isEmpty { stats = [:] }
                    return
                }
                var next: [Int: GuestStat] = [:]
                for s in host.guestStats() { next[s.slot] = s }
                if next != stats { stats = next }
            }
            .sheet(isPresented: Binding(get: { statsSlot != nil }, set: { if !$0 { statsSlot = nil } })) {
                if let slot = statsSlot, let s = stats[slot] { GuestStatsCard(stat: s) { statsSlot = nil } }
            }
            .sheet(isPresented: $chatOpen) {
                ChatView(session: host)
                    .onAppear { if let last = host.chat.last { host.read(last.seq) } }
                    .onChange(of: host.chat.count) { _ in if let last = host.chat.last { host.read(last.seq) } }
                    .presentationDetents([.medium, .large])
            }
    }

    @ViewBuilder private var panel: some View {
        if embedded {
            content
                .padding(18)
                .frame(maxWidth: .infinity, alignment: .leading)
                .background(RoundedRectangle(cornerRadius: 18).fill(Ct.card))
                .overlay(RoundedRectangle(cornerRadius: 18).stroke(Ct.line, lineWidth: 1))
        } else {
            ScrollView { content.padding(20) }
                .frame(maxWidth: 520, maxHeight: 640)
                .background(RoundedRectangle(cornerRadius: 22).fill(Ct.card))
                .padding(16)
        }
    }

    private var content: some View {
        VStack(alignment: .leading, spacing: 10) {
            Text(host.device ? "Sharing this device" : "Sharing with friends").font(Ct.font(22, .bold)).foregroundColor(Ct.text)
            if !host.problem.isEmpty {
                Text(host.problem).font(Ct.font(14)).foregroundColor(Ct.bad)
            } else if host.invite.isEmpty {
                Text("Getting the invite ready…").font(Ct.font(14)).foregroundColor(Ct.textSoft)
            } else {
                Text("Send them an invite: they join with the app, here or on a computer, or in a web browser.")
                    .font(Ct.font(14)).foregroundColor(Ct.textSoft).fixedSize(horizontal: false, vertical: true)
                inviteCard
            }
            if !host.code.isEmpty {
                heading("Room code")
                HStack(spacing: 12) {
                    Text(Streamer.hideCode(host.code)).font(Ct.font(24, .heavy)).foregroundColor(Ct.text).lineLimit(1).minimumScaleFactor(0.7)
                    Spacer(minLength: 0)
                    Button("Copy") { UIPasteboard.general.string = host.code }.buttonStyle(CtButtonStyle(primary: false))
                }
                Text("Friends type it under Join, in the app or on play.controltogether.com.")
                    .font(Ct.font(12)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true)
            }
            // Supporters: the room link, under the room code as on the desktop
            RoomLinkInPanel(host: host)
            if host.isPublic {
                if host.listed {
                    Text("In Public rooms").font(Ct.font(13, .semibold)).foregroundColor(Ct.good)
                } else if !host.listProblem.isEmpty {
                    Text(host.listProblem).font(Ct.font(13)).foregroundColor(Ct.wait).fixedSize(horizontal: false, vertical: true)
                }
            }
            if let line = relayLine {
                Text(line.0).font(Ct.font(13)).foregroundColor(line.1).fixedSize(horizontal: false, vertical: true)
            }
            if let upnp = host.upnpText {
                Text(upnp).font(Ct.font(13)).foregroundColor(Ct.headingSoft).fixedSize(horizontal: false, vertical: true)
            }
            roomSection

            heading("Voice chat")
            if host.device {
                talkButtons
                Text("Your friends' voices play here as in a call, also while you are in the game; with Talk they hear you, the echo taken out.")
                    .font(Ct.font(12)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true)
            } else {
                talkButtons
            }

            HowEverybodyPlays(host: host)

            heading("Who is here")
            ForEach(host.players) { p in
                HStack {
                    VStack(alignment: .leading, spacing: 2) {
                        HStack(spacing: 6) {
                            Text(p.name + (p.host ? " (you)" : "")).font(Ct.font(15, .semibold)).foregroundColor(Ct.text).lineLimit(1)
                            if p.supporter { Text("♥").foregroundColor(Ct.brandTo) }
                        }
                        Text(status(p)).font(Ct.font(12)).foregroundColor(Ct.textDim)
                        if !p.host { GuestStatsLine(stat: stats[p.slot]) { statsSlot = p.slot } }
                    }
                    Spacer()
                    if !p.host { playerMenu(p) }
                }
            }

            if !host.device, let music = host.ownMusic {
                HostMusicSection(host: host, music: music)
            }

            // As the desktop's panel: Chat, with Open big for the whole chat
            HStack {
                heading("Chat")
                Spacer()
                Button { chatOpen = true } label: { Label("Open big", systemImage: "bubble.left.and.bubble.right") }
                    .buttonStyle(CtButtonStyle(primary: false))
                    .accessibilityLabel("Open the chat")
            }
                // The panel shows it: read, as everybody sees
                .onAppear { if let last = host.chat.last { host.read(last.seq) } }
                .onChange(of: host.chat.count) { _ in if let last = host.chat.last { host.read(last.seq) } }
            ForEach(host.chat.filter { !host.marks.deleted.contains($0.seq) }.suffix(6)) { m in
                VStack(alignment: .leading, spacing: 4) {
                    if m.reply != 0, let q = host.chat.first(where: { $0.seq == m.reply }) {
                        Text("↪ \(q.name): \(q.text)").font(Ct.font(12)).foregroundColor(Ct.textDim).lineLimit(1)
                    }
                    Text("\(m.name): \(m.text)").font(Ct.font(13)).foregroundColor(Ct.textSoft)
                    if let e = m.embed { EmbedCard(embed: e, pictures: host.pictures, compact: true) }
                    if let r = host.marks.reactions[m.seq], !r.isEmpty {
                        Text(r.keys.sorted().map { "\($0) \(r[$0]?.count ?? 0)" }.joined(separator: "   ")).font(Ct.font(12)).foregroundColor(Ct.text)
                    }
                }
            }
            ForEach(host.pendingChat) { p in
                Text("\(p.text) · Sending…").font(Ct.font(13)).foregroundColor(Ct.textDim).opacity(0.7)
            }
            ChatComposer(text: $text, prompt: "Say something", compact: true) {
                host.say(text, previews: previews)
                text = ""
            }
            Flow(spacing: 8) {
                Button("Stop sharing") { stop() }.buttonStyle(CtButtonStyle(primary: false))
                if let close {
                    Button("Back to the game") { close() }.buttonStyle(CtButtonStyle())
                }
            }
            .padding(.top, 8)
        }
    }

    // ---- room controls: the invites one by one, the room's choices, what can be done with one player

    /// The invites as the desktop's invite card has them, each to share or copy; and a new invite, or a new start.
    private var inviteCard: some View {
        let inv = host.invites
        let internet = inv.internet.isEmpty ? host.invite : inv.internet
        let oneForAll = !inv.lan.isEmpty && inv.lan == internet
        let web = inv.web.isEmpty ? host.web : inv.web
        return VStack(alignment: .leading, spacing: 8) {
            if !inv.lan.isEmpty && !oneForAll { inviteItem("For a friend in the same network", inv.lan) }
            inviteItem(oneForAll ? "For a friend, at home or elsewhere" : "For a friend over the internet", internet)
            if !inv.ipv6.isEmpty { inviteItem("For a friend over the internet, IPv6", inv.ipv6) }
            if !web.isEmpty { inviteItem("For a friend without the app: a link for the web browser", web) }
            if newInviteOpen {
                VStack(alignment: .leading, spacing: 8) {
                    Text("The invites and links you handed out stop working. Who is in stays; whose connection breaks needs the new one to come back.")
                        .font(Ct.font(13)).foregroundColor(Ct.textSoft).fixedSize(horizontal: false, vertical: true)
                    Button("Make a new invite") { host.newInvite(); newInviteOpen = false }.buttonStyle(CtButtonStyle())
                    Text("Or start over for the next group: everybody leaves, the chat starts empty, the game goes on.")
                        .font(Ct.font(13)).foregroundColor(Ct.textSoft).fixedSize(horizontal: false, vertical: true).padding(.top, 4)
                    Button("End for everyone, new invite") { host.startOver(); newInviteOpen = false }.buttonStyle(CtButtonStyle())
                    Button("Keep the invite") { newInviteOpen = false }.buttonStyle(CtButtonStyle(primary: false)).padding(.top, 4)
                }
                .padding(12)
                .background(RoundedRectangle(cornerRadius: 14).fill(Ct.field))
            } else {
                Button("New invite…") { newInviteOpen = true }.buttonStyle(CtButtonStyle(primary: false))
            }
        }
    }

    private func inviteItem(_ label: String, _ link: String) -> some View {
        VStack(alignment: .leading, spacing: 6) {
            Text(label).font(Ct.font(14, .semibold)).foregroundColor(Ct.text).padding(.top, 4)
            linkBox(link)
            shareButtons(link)
        }
    }

    /**
     * The room as the desktop's panel has it: the console asleep (and waking it), Open to newcomers, Room
     * size, Who gets in, who knocks, and PS and Share for guests (on the desktop under Who plays).
     */
    private var roomSection: some View {
        let here = host.players.count
        let places = host.maxGuests
        return VStack(alignment: .leading, spacing: 10) {
            if host.asleep {
                HStack(spacing: 10) {
                    Image(systemName: "moon.fill").font(.system(size: 20)).foregroundColor(Color(red: 0.77, green: 0.71, blue: 0.99))
                    Text(host.waking ? "Waking the console…" : "The console is asleep. Wake it to play on.")
                        .font(Ct.font(13)).foregroundColor(Ct.textSoft).fixedSize(horizontal: false, vertical: true)
                    Spacer(minLength: 4)
                    if !host.waking { Button("Wake the console") { host.wakeOwn?() }.buttonStyle(CtButtonStyle()) }
                }
                .padding(12)
                .background(RoundedRectangle(cornerRadius: 14).fill(Ct.field))
            }
            toggle("Open to newcomers", host.locked ? "Closed: nobody new gets in" : "Switch off to keep the room as it is",
                   Binding(get: { !host.locked }, set: { host.lock(!$0) }))
            // How many may be in, changed while playing; fewer than are in removes nobody
            HStack(spacing: 10) {
                VStack(alignment: .leading, spacing: 2) {
                    Text("Room size").font(Ct.font(15, .semibold)).foregroundColor(Ct.text)
                    Text((places == 1 ? "You and 1 friend" : "You and up to \(places) friends") + " · "
                         + (here > places + 1 ? "\(here) here: nobody new gets in" : "\(here) here"))
                        .font(Ct.font(12)).foregroundColor(here > places + 1 ? Ct.wait : Ct.textDim).fixedSize(horizontal: false, vertical: true)
                }
                Spacer(minLength: 8)
                // As the desktop's stepper: the room's people, the host too
                Button("−") { host.roomSize(places - 1) }.buttonStyle(CtButtonStyle(primary: false)).disabled(places <= 1)
                Text("\(places + 1)").font(Ct.font(17, .bold)).foregroundColor(Ct.text).frame(minWidth: 28)
                Button("+") { host.roomSize(places + 1) }.buttonStyle(CtButtonStyle(primary: false)).disabled(places >= host.maxGuestsLimit)
            }
            // Open to newcomers: how they get in (the words of the room list)
            if !host.locked {
                heading("Who gets in")
                Flow(spacing: 6) {
                    ForEach(host.device ? [(2, "Ask to join"), (1, "Join as viewers")] : [(2, "Ask to join"), (1, "Join as viewers"), (0, "Join and play")],
                            id: \.0) { p in
                        Button(p.1) { host.setPolicy(p.0) }.buttonStyle(CtButtonStyle(primary: host.policy == p.0))
                    }
                }
            }
            ForEach(host.pending) { k in knockRow(k) }
            if !host.device {
                toggle("PS and Share for guests", "Off: only you open the console's menu or capture",
                       Binding(get: { host.systemButtons }, set: { host.setSystemButtons($0) }))
            }
        }
    }

    /// Somebody knocks: "%1 wants to join", from a web browser, Let in or No.
    private func knockRow(_ k: Knock) -> some View {
        HStack(spacing: 8) {
            VStack(alignment: .leading, spacing: 2) {
                Text("\(k.name.isEmpty ? "?" : k.name) wants to join").font(Ct.font(15, .semibold)).foregroundColor(Ct.text)
                if k.web { Text("From a web browser").font(Ct.font(12)).foregroundColor(Ct.textDim) }
            }
            Spacer(minLength: 4)
            Button("Let in") { host.admit(k, true) }.buttonStyle(CtButtonStyle())
            Button("No") { host.admit(k, false) }.buttonStyle(CtButtonStyle(primary: false))
        }
        .padding(.horizontal, 12).padding(.vertical, 8)
        .background(RoundedRectangle(cornerRadius: 14).fill(Ct.field))
    }

    private func toggle(_ title: String, _ line: String, _ on: Binding<Bool>) -> some View {
        HStack(alignment: .top, spacing: 12) {
            VStack(alignment: .leading, spacing: 2) {
                Text(title).font(Ct.font(15, .semibold)).foregroundColor(Ct.text)
                Text(line).font(Ct.font(12)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true)
            }
            Spacer(minLength: 8)
            Toggle("", isOn: on).labelsHidden().tint(Ct.buttonFrom)
        }
    }

    /// How a player is here: plays or watches, in a web browser, muted for everybody, mouse and keyboard, the computer.
    private func status(_ p: Player) -> String {
        var parts: [String] = [p.inControl ? "Plays now" : p.canControl && !host.device ? "Plays" : "Watches"]
        if p.web { parts.append("in a web browser") }
        if host.silenced.contains(p.slot) { parts.append("muted for everybody") }
        if host.keyMouse.contains(p.slot) { parts.append("mouse and keyboard") }
        if host.gameComputer && host.controlling.contains(p.slot) { parts.append("controls the game computer") }
        return parts.joined(separator: " · ")
    }

    /// What can be done with one friend, as the desktop's player menu.
    private func playerMenu(_ p: Player) -> some View {
        let control = host.controlling.contains(p.slot)
        let allowed = host.keyMouse.contains(p.slot)
        let silenced = host.silenced.contains(p.slot)
        return Menu {
            if host.gameComputer && host.keyMouseNewcomers {
                Button(allowed ? "No mouse and keyboard" : "Allow mouse and keyboard") { host.setKeyMouse(p.slot, !allowed) }
            }
            // Remote desktop: in a private room only, as the desktop's
            if host.gameComputer && !host.isPublic {
                Button(control ? "Take back the game computer" : "Let them control the game computer") { host.letControl(p.slot, !control) }
            }
            // While only the host controls, letting somebody play would change nothing yet
            if !host.device {
                Button(p.canControl ? "Only let them watch" : "Let them play") { host.letPlay(p.slot, !p.canControl) }
                    .disabled(host.mode == "host")
            }
            let name = p.name.isEmpty ? "Player \(p.slot + 1)" : p.name
            Button(host.mutedHere.contains(p.slot) ? "Hear \(name) again" : "Mute \(name) for me") {
                host.muteHere(p.slot, !host.mutedHere.contains(p.slot))
            }
            Button(silenced ? "Let everybody hear them again" : "Mute for everybody") { host.silence(p.slot, !silenced) }
            Divider()
            Button("Remove from the session", role: .destructive) { host.kick(p.slot) }
            Button("Remove and block", role: .destructive) { host.block(p.slot) }
        } label: {
            Text("More").font(Ct.font(14, .semibold)).foregroundColor(Ct.text)
                .padding(.horizontal, 14).padding(.vertical, 8)
                .background(Capsule().fill(Ct.cardHigh))
                .overlay(Capsule().stroke(Ct.lineStrong, lineWidth: 1))
        }
    }

    private var talkButtons: some View {
        Flow(spacing: 8) {
            Button(host.talking ? "Stop talking" : "Talk") { host.talk(!host.talking) }.buttonStyle(CtButtonStyle(primary: !host.talking))
            if host.talking {
                Button(host.muted ? "Unmute" : "Mute") { host.mute(!host.muted) }.buttonStyle(CtButtonStyle(primary: false))
            }
            if Webcam.available {
                Button(host.camera ? "Camera off" : "Camera") { host.setCamera(!host.camera) }.buttonStyle(CtButtonStyle(primary: false))
            }
        }
    }

    /// The relay's line, and its colour.
    private var relayLine: (String, Color)? {
        switch host.relay {
        case 1: return ("Connecting to the relay…", Ct.textSoft)
        case 2: return ("Friends join through the relay.", Ct.good)
        case 3:
            return host.relayFallback ? ("The relay did not take your key: friends join this device directly.", Ct.wait)
                : ("The relay: " + host.relayError, Ct.bad)
        default:
            return host.relayProblem.isEmpty ? nil : ("The relay: " + host.relayProblem, Ct.bad)
        }
    }

    private func heading(_ title: String) -> some View {
        Text(title.uppercased()).font(Ct.font(12, .bold)).foregroundColor(Ct.heading).padding(.top, 8)
    }

    private func linkBox(_ link: String) -> some View {
        // Streamer mode (Settings › General): Share and Copy still give the whole of it
        Text(Streamer.hide(link)).font(Ct.font(12)).foregroundColor(Ct.text).lineLimit(2)
            .padding(10).frame(maxWidth: .infinity, alignment: .leading).background(RoundedRectangle(cornerRadius: 10).fill(Ct.field))
    }

    private func shareButtons(_ link: String) -> some View {
        Flow(spacing: 8) {
            ShareLink(item: link) { Text("Share") }.buttonStyle(CtButtonStyle())
            Button("Copy") { UIPasteboard.general.string = link }.buttonStyle(CtButtonStyle(primary: false))
        }
    }
}

/// The sharing panel's Music, as the desktop's Music… menu: one's own music, whether friends play theirs
/// and control ours, stopping it; a friend's that plays now.
private struct HostMusicSection: View {
    @ObservedObject var host: HostShare
    @ObservedObject var music: OwnMusic
    @State private var open = false

    var body: some View {
        VStack(alignment: .leading, spacing: 10) {
            Text("MUSIC").font(Ct.font(12, .bold)).foregroundColor(Ct.heading).padding(.top, 8)
            let s = music.state
            if s.dj != 0 {
                HStack(spacing: 10) {
                    CoverArt(image: music.friendCovers[s.djNow.cover].flatMap { UIImage(data: $0) }, size: 44, radius: 9)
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

/// Share with friends: who gets in and whether the room is in Public rooms, before sharing starts.
/// The last choices are kept.
struct ShareSetupView: View {
    @EnvironmentObject var model: AppModel
    let kind: ShareKind
    let start: (ShareChoice) -> Void
    let cancel: () -> Void
    /// What one's console says it plays, and its title id (for the game's picture in the list).
    var playing = ""
    var titleId = ""
    @State private var policy = 2
    @State private var listed = false
    @State private var title = ""
    @State private var game = ""
    @State private var lang = ""
    @State private var preview = true
    // The desktop's Host page: Mouse and keyboard (a computer's game), Last one out may rest it, Room stays while it sleeps
    @State private var keyMouse = false
    @State private var maySleep = false
    @State private var keepAsleep = false
    /// I play on the TV: Settings › While streaming › On this device, both off (SessionSettings.swift).
    @State private var onTv = PlaySettings.noPicture

    /// The languages a room can say it speaks (web/js/rooms.js, gui/src/coplayrooms.cpp): code, its own name.
    static let languages: [(String, String)] = [
        ("en", "English"), ("de", "Deutsch"), ("fr", "Français"), ("es", "Español"), ("it", "Italiano"),
        ("pt", "Português"), ("nl", "Nederlands"), ("pl", "Polski"), ("tr", "Türkçe"), ("ru", "Русский"),
        ("uk", "Українська"), ("cs", "Čeština"), ("sv", "Svenska"), ("da", "Dansk"), ("no", "Norsk"),
        ("fi", "Suomi"), ("hu", "Magyar"), ("ro", "Română"), ("el", "Ελληνικά"), ("ar", "العربية"),
        ("hi", "हिन्दी"), ("ja", "日本語"), ("ko", "한국어"), ("zh", "中文"),
    ]

    var body: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 10) {
                Text("Share with friends").font(Ct.font(22, .bold)).foregroundColor(Ct.text)

                heading("Who gets in")
                choice(2, "Ask to join", "You let each friend in.")
                choice(1, "Join as viewers", kind == .device ? "Everyone with the invite gets in and watches." : "Friends watch until you let them play.")
                if kind != .device {
                    choice(0, "Join and play", "Everyone with the invite gets in and plays.")
                }

                heading("Public room")
                HStack(alignment: .top, spacing: 12) {
                    VStack(alignment: .leading, spacing: 2) {
                        Text("List it in Public rooms").font(Ct.font(15, .semibold)).foregroundColor(Ct.text)
                        Text("Anyone can find it in the app and on play.controltogether.com.")
                            .font(Ct.font(12)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true)
                    }
                    Spacer(minLength: 0)
                    Toggle("", isOn: $listed).labelsHidden().tint(Ct.buttonFrom)
                }
                if listed {
                    field("Title", text: $title, prompt: "\(model.name.isEmpty ? "Player" : model.name)'s room")
                    field("Game", text: $game, prompt: "")
                    HStack {
                        Text("Language").font(Ct.font(13, .semibold)).foregroundColor(Ct.textSoft)
                        Spacer()
                        Picker("Language", selection: $lang) {
                            Text("Any").tag("")
                            ForEach(Self.languages, id: \.0) { l in Text(l.1).tag(l.0) }
                        }
                        .pickerStyle(.menu)
                        .tint(Ct.focus)
                    }
                    HStack(alignment: .top, spacing: 12) {
                        VStack(alignment: .leading, spacing: 2) {
                            Text("Live picture in the list").font(Ct.font(15, .semibold)).foregroundColor(Ct.text)
                            Text("A small picture of your game now and then, so that people see what you play.")
                                .font(Ct.font(12)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true)
                        }
                        Spacer(minLength: 0)
                        Toggle("", isOn: $preview).labelsHidden().tint(Ct.buttonFrom)
                    }
                }
                if kind == .gameComputer {
                    option("Mouse and keyboard", keyMouse ? "Friends you allow use theirs in the game: the mouse one at a time, keys together."
                           : "Off: friends play with controllers only", $keyMouse)
                }
                if kind != .device {
                    option("Last one out may rest it", "For lending it while you're out", $maySleep)
                    // Only one's own console sleeps and wakes from here
                    if kind != .gameComputer { option("Room stays while it sleeps", "Friends can wake the console", $keepAsleep) }
                    option("I play on the TV", "No picture or sound here", $onTv)
                }

                Flow(spacing: 8) {
                    Button("Start sharing") { go() }.buttonStyle(CtButtonStyle())
                    Button("Cancel") { cancel() }.buttonStyle(CtButtonStyle(primary: false))
                }
                .padding(.top, 8)
            }
            .padding(20)
        }
        .frame(maxWidth: 520, maxHeight: 640)
        .background(RoundedRectangle(cornerRadius: 22).fill(Ct.card))
        .padding(16)
        .onAppear {
            let s = model.settings
            policy = kind == .device ? s.shareDevicePolicy : s.sharePolicy
            if kind == .device && policy == 0 { policy = 2 }
            listed = s.sharePublic
            title = s.shareTitle
            game = playing.isEmpty ? s.shareGame : playing
            lang = s.shareLang
            preview = s.sharePreview
            keyMouse = s.hostKeyMouse
            maySleep = s.hostMaySleep
            keepAsleep = s.hostKeepRoomAsleep
        }
    }

    /// An option that is on or off: its title, the line that explains it, the switch.
    private func option(_ title: String, _ line: String, _ on: Binding<Bool>) -> some View {
        HStack(alignment: .top, spacing: 12) {
            VStack(alignment: .leading, spacing: 2) {
                Text(title).font(Ct.font(15, .semibold)).foregroundColor(Ct.text)
                Text(line).font(Ct.font(12)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true)
            }
            Spacer(minLength: 0)
            Toggle("", isOn: on).labelsHidden().tint(Ct.buttonFrom)
        }
        .padding(.top, 6)
    }

    private func go() {
        let s = model.settings
        if kind == .device { s.shareDevicePolicy = policy } else { s.sharePolicy = policy }
        s.sharePublic = listed
        s.shareTitle = title
        s.shareGame = game
        s.shareLang = lang
        s.sharePreview = preview
        s.hostKeyMouse = keyMouse
        s.hostMaySleep = maySleep
        s.hostKeepRoomAsleep = keepAsleep
        if kind != .device {
            PlaySettings.noPicture = onTv
            PlaySettings.noSound = onTv
        }
        let id = game.trimmingCharacters(in: .whitespaces) == playing.trimmingCharacters(in: .whitespaces) ? titleId : ""
        start(ShareChoice(policy: policy, isPublic: listed, room: Self.room(kind: kind, listed: listed, title: title, game: game, lang: lang, titleId: id),
                          preview: preview, gameComputer: kind == .gameComputer))
    }

    /// The room as ct_host_set_room takes it.
    static func room(kind: ShareKind, listed: Bool, title: String, game: String, lang: String, titleId: String = "") -> String {
        var o: [String: Any] = [
            "public": listed,
            "title": title.trimmingCharacters(in: .whitespacesAndNewlines),
            "game": game.trimmingCharacters(in: .whitespacesAndNewlines),
            "lang": lang,
            "titleId": titleId,
        ]
        switch kind {
        case .console(let ps5):
            o["console"] = ps5 ? "ps5" : "ps4"
            o["gc"] = false
        case .gameComputer:
            o["console"] = "pc"
            o["gc"] = true
        case .device:
            o["console"] = ""
            o["gc"] = false
        }
        guard let data = try? JSONSerialization.data(withJSONObject: o) else { return "{}" }
        return String(decoding: data, as: UTF8.self)
    }

    private func heading(_ title: String) -> some View {
        Text(title.uppercased()).font(Ct.font(12, .bold)).foregroundColor(Ct.heading).padding(.top, 8)
    }

    /// One choice of who gets in: its title and the line that explains it.
    private func choice(_ value: Int, _ title: String, _ line: String) -> some View {
        Button { policy = value } label: {
            HStack(alignment: .top, spacing: 12) {
                Image(systemName: policy == value ? "largecircle.fill.circle" : "circle")
                    .font(.system(size: 18)).foregroundColor(policy == value ? Ct.focus : Ct.textDim)
                VStack(alignment: .leading, spacing: 2) {
                    Text(title).font(Ct.font(15, .semibold)).foregroundColor(Ct.text)
                    Text(line).font(Ct.font(12)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true)
                }
                Spacer(minLength: 0)
            }
            .padding(12)
            .background(RoundedRectangle(cornerRadius: 12).fill(policy == value ? Ct.raised : Ct.field))
            .overlay(RoundedRectangle(cornerRadius: 12).stroke(policy == value ? Ct.focus.opacity(0.6) : Ct.line, lineWidth: 1))
            .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
    }

    private func field(_ label: String, text: Binding<String>, prompt: String) -> some View {
        VStack(alignment: .leading, spacing: 4) {
            Text(label).font(Ct.font(13, .semibold)).foregroundColor(Ct.textSoft)
            TextField("", text: text, prompt: Text(prompt).foregroundColor(Ct.textDim))
                .font(Ct.font(15)).foregroundColor(Ct.text)
                .padding(.horizontal, 12).padding(.vertical, 10)
                .background(RoundedRectangle(cornerRadius: 10).fill(Ct.field))
                .overlay(RoundedRectangle(cornerRadius: 10).stroke(Ct.lineStrong, lineWidth: 1))
                .onChange(of: text.wrappedValue) { v in if v.count > 80 { text.wrappedValue = String(v.prefix(80)) } }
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
            "players": max(1, players.count), "max": maxGuests + 1, "locked": locked,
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
