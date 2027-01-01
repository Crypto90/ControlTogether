// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// One visit to a friend's session through the shared core (mobile/core/include/ctmobile.h): it
// joins on a thread of its own, hands the picture to the display layer and the sound to the
// speaker, takes the controller, and publishes what happens for the views.

import CTCore
import CoreGraphics
import Foundation

struct Player: Identifiable, Equatable {
    var id: Int { slot }
    let slot: Int
    let name: String
    let host: Bool
    let inControl: Bool
    let canControl: Bool
    let controller: Int
    let web: Bool
    let supporter: Bool
    let mayWake: Bool
    let battery: Int
    /// MediaFlags: 1 voice chat open, 2 muted, 4 webcam on.
    let media: Int
    /// The hash of their picture (Session.blobs), or empty.
    let avatar: String
    /// The host lets them play a game on its computer with mouse and keyboard.
    var keyMouse = false
    /// Leaving, they may put the host's console to rest (the last one out).
    var maySleep = false
    /// They stream the room (Go live).
    var live = false
    /// Muted by the host.
    var silenced = false
    /// Left out of the others' streams.
    var noStreams = false
    /// Their controller in their look on the shape they hold (PadLook.ofPlayer), and a skin's file's hash.
    var pad: PadLook? = nil
    var skinHash = ""
    /// Their nameplate as the host checked it (docs/controller-skins.md "Nameplates"), "" for none.
    var plate = ""
    /// They run the host's viewer queue for their stream (docs/viewer-queue.md, "A guest runs the queue"): the QUEUE tag.
    var runsQueue = false
}

/// One at a time: who plays, who is next, how long is left.
struct Control: Equatable {
    let policy: String
    let holder: Int
    let next: Int
    let turnMs: Int
    let leftMs: Int
    let mayPass: Bool
    let paused: Bool
}

/**
 What the host lets us use right now (the state's "rights", coplay's SessionState::rights): our webcam passed on,
 writing in the chat; `queue`: we came from a streamer's viewer queue (docs/viewer-queue.md).
 */
struct GuestRights: Equatable {
    var camera = true
    var chat = true
    var queue = false
}

/// Which picture we get: the choice (0 Auto, 1 Original, 2 Smaller) and the sizes.
struct PictureNow: Equatable {
    let choice: Int
    let step: Int
    let originalHeight: Int
    let smallerHeight: Int
}

struct RoomState: Equatable {
    let you: Int
    let mode: String
    let width: Int
    let height: Int
    let codec: Int
    let source: Int
    let asleep: Bool
    let gcModeForGuests: Int
    /// The host lets us control its computer (remote desktop).
    var desktop = false
    let control: Control?
    let picture: PictureNow?
    let players: [Player]
    /// Just talk: no game is shared.
    var talkOnly = false
    /// When it came (systemUptime): the turn's time left counts from here.
    var receivedAt: TimeInterval = 0
    /// What the host lets us use: the webcam off and the chat closed where it does not.
    var rights = GuestRights()
    /// The slot of the guest the host lets run its viewer queue for their stream (from 1.4.2 hosts), 0 the host itself.
    var queueManager = 0
    /// While that is us: the host's queue as its screen shows it (ctroom.h ct_session_queue_*), with "remote" and "hostName".
    var queue = HostQueue()
    /// What we know of who the host is, in words (ctmobile.h).
    var hostCheck = ""

    var me: Player? { players.first { $0.slot == you } }
    var hostName: String { players.first { $0.host }?.name ?? "" }
    /// The host lets us run its viewer queue: its screen, its card on our stream (docs/viewer-queue.md, "A guest runs the queue").
    var runsQueue: Bool { queueManager != 0 && queueManager == you }

    static func parse(_ json: String) -> RoomState? {
        guard let data = json.data(using: .utf8),
              let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any] else { return nil }
        return parse(o)
    }

    static func parse(_ o: [String: Any]) -> RoomState {
        let list = o["players"] as? [[String: Any]] ?? []
        return RoomState(
            you: o["you"] as? Int ?? 0,
            mode: o["mode"] as? String ?? "",
            width: o["width"] as? Int ?? 0,
            height: o["height"] as? Int ?? 0,
            codec: o["codec"] as? Int ?? 0,
            source: o["source"] as? Int ?? 0,
            asleep: o["asleep"] as? Bool ?? false,
            gcModeForGuests: o["gcModeForGuests"] as? Int ?? 0,
            desktop: o["desktop"] as? Bool ?? false,
            control: (o["control"] as? [String: Any]).map { c in
                Control(policy: c["policy"] as? String ?? "", holder: c["holder"] as? Int ?? -1, next: c["next"] as? Int ?? -1,
                        turnMs: c["turnMs"] as? Int ?? 0, leftMs: c["leftMs"] as? Int ?? 0,
                        mayPass: c["mayPass"] as? Bool ?? false, paused: c["paused"] as? Bool ?? false)
            },
            picture: (o["picture"] as? [String: Any]).map { p in
                PictureNow(choice: p["choice"] as? Int ?? 0, step: p["step"] as? Int ?? 0,
                           originalHeight: (p["original"] as? [String: Any])?["height"] as? Int ?? 0,
                           smallerHeight: (p["smaller"] as? [String: Any])?["height"] as? Int ?? 0)
            },
            players: list.map { p in
                Player(
                    slot: p["slot"] as? Int ?? 0, name: p["name"] as? String ?? "",
                    host: p["host"] as? Bool ?? false, inControl: p["inControl"] as? Bool ?? false,
                    canControl: p["canControl"] as? Bool ?? false, controller: p["controller"] as? Int ?? 0,
                    web: p["web"] as? Bool ?? false, supporter: p["supporter"] as? Bool ?? false,
                    mayWake: p["mayWake"] as? Bool ?? false, battery: p["battery"] as? Int ?? 255,
                    media: p["media"] as? Int ?? 0, avatar: p["avatar"] as? String ?? "", keyMouse: p["keyMouse"] as? Bool ?? false,
                    maySleep: p["maySleep"] as? Bool ?? false, live: p["live"] as? Bool ?? false,
                    silenced: p["silenced"] as? Bool ?? false, noStreams: p["noStreams"] as? Bool ?? false,
                    pad: PadLook.ofPlayer(p["look"], controller: p["controller"] as? Int ?? 0),
                    skinHash: (p["look"] as? [String: Any])?["skin"] as? String ?? "",
                    plate: p["plate"] as? String ?? "", runsQueue: p["runsQueue"] as? Bool ?? false)
            },
            talkOnly: o["talkOnly"] as? Bool ?? false,
            receivedAt: ProcessInfo.processInfo.systemUptime,
            rights: (o["rights"] as? [String: Any]).map { r in
                GuestRights(camera: r["camera"] as? Bool ?? true, chat: r["chat"] as? Bool ?? true, queue: r["queue"] as? Bool ?? false)
            } ?? GuestRights(),
            queueManager: o["queueManager"] as? Int ?? 0,
            queue: (o["queue"] as? [String: Any]).map { HostQueue($0) } ?? HostQueue(),
            hostCheck: o["hostCheck"] as? String ?? "")
    }
}

/// A link's preview in a message: its picture by hash (Session.blobs).
struct Embed: Equatable {
    let url: String
    let site: String
    let title: String
    let description: String
    let image: String
}

struct ChatLine: Identifiable, Equatable {
    var id: String { "\(seq)-\(up)" }
    let seq: Int
    let up: Int
    let slot: Int
    let name: String
    let text: String
    let own: Bool
    let history: Bool
    var reply: Int = 0
    var embed: Embed? = nil
    /// When the host got it, milliseconds since 1970 by its clock (0: not said).
    var time: Int = 0
}

/// A song of the host's list.
struct Song: Equatable {
    let title: String
    let artist: String
    let durationMs: Int
}

/// The room's music: what plays (0 none, 1 a program, 2 files), its cover by hash, the host's list.
struct Music: Equatable {
    let kind: Int
    let playing: Bool
    let track: Int
    let positionMs: Int
    let durationMs: Int
    let title: String
    let artist: String
    let cover: String
    let guestsControl: Bool
    let dj: Int
    let list: [Song]
    /// The host lets guests play music of their own to the room.
    var guestsPlay = false
    /// The host's Spotify Jam, or "".
    var jam = ""
}

/// Who read how far, the reactions (message -> emoji -> slots), and what was deleted.
struct Marks: Equatable {
    var read: [Int: Int] = [:]
    var reactions: [Int: [String: [Int]]] = [:]
    var deleted: Set<Int> = []
}

struct Stats: Equatable {
    let rtt: Int
    let fps: Double
    let kbps: Double
    let lost: Int
    var recovered: Int = 0
    /// Lost on the way before repairs, in per cent (-1 not known yet).
    var loss: Double = -1
    /// Pictures shown a second here, and dropped here since the last (-1 not known).
    var shown: Double = -1
    var dropped: Int = -1
    /// A picture's time in the decoder here, in ms (-1 not known).
    var decodeMs: Double = -1
    /// "Weak connection" shows: the core's rule, the desktop's and the page's (coplay/weaknote.h).
    var weak = false
}

enum Phase: Equatable {
    /// stillLooking: somebody else answered with the invite, and the host is still looked for.
    case connecting, stillLooking, waiting, playing
    case failed(String)
    case ended(Int32)
}

struct PadState: Equatable {
    var buttons: UInt32 = 0
    var l2: UInt8 = 0
    var r2: UInt8 = 0
    var lx: Int16 = 0
    var ly: Int16 = 0
    var rx: Int16 = 0
    var ry: Int16 = 0

    /// Two sources together (a controller and the touch controls): both count.
    func merged(_ o: PadState) -> PadState {
        func bigger(_ a: Int16, _ b: Int16) -> Int16 { abs(Int(a)) >= abs(Int(b)) ? a : b }
        return PadState(buttons: buttons | o.buttons, l2: max(l2, o.l2), r2: max(r2, o.r2),
                        lx: bigger(lx, o.lx), ly: bigger(ly, o.ly), rx: bigger(rx, o.rx), ry: bigger(ry, o.ry))
    }
}

/// How our controller looks to everybody, and what proves it ours: set before the session connects.
struct OwnLook {
    var kind = Int32(CT_LOOK_NONE)
    var colour = ""
    var colourDs4 = ""
    var colourXb = ""
    /// A skin's signed file, for CT_LOOK_SKIN.
    var skin: Data?
    /// The looks server's proof that this installation bought the skin.
    var proof = ""
    /// A supporter (the key valid now): the host shows a heart for the supporter's proof of `proofs`.
    /// Never the key itself: it opens the project's relay, room links and looks, and a host is just another player.
    var supporter = false
    /// The looks server's proofs this installation keeps (one per line), and its key, which signs the Hello for them.
    var proofs = ""
    var seed: Data?
    /// Our nameplate while it is ours (Settings.ownPlate()), "" for none: its proof is picked from `proofs`.
    var plate = ""
    /// The entrance we arrive in while it is ours (Settings.ownEntrance()), "" for Pop in: its proof as the nameplate's.
    var entrance = ""
}

/**
 A guest's choices from the settings, set before the session connects; each can change while it
 runs too (Session's setters).
 */
struct GuestChoices: Equatable {
    /// Off: "With my controller only".
    var pictureAndSound = true
    /// Take part in the voice chat: the others' voices come.
    var voice = true
    var musicOn = true
    var musicDuck = true
    /// Show the other players' webcams.
    var cams = true
    var noStreams = false
    /// Reconnect by itself.
    var rejoin = true
}

/// What the display on the game picture (HudWeb) gets from the session, on the session's threads.
protocol DisplayFeed: AnyObject {
    func state(_ json: String)
    func inputs(_ json: String)
    func blob(_ hash: String, _ data: Data, skin: Bool)
    func cam(_ slot: Int, _ jpeg: Data)
    /// Somebody's emote, ours too, or the controller's emote wheel (JSON, ct_callbacks.emote).
    func emote(_ json: String)
}

extension DisplayFeed {
    func emote(_ json: String) {}
}

final class Session: ObservableObject {
    /// "With my controller only" (set before begin): no picture, sound, voices, music or webcams; the controller plays.
    var controllerOnly = false
    @Published private(set) var phase: Phase = .connecting
    @Published private(set) var room: RoomState?
    @Published private(set) var chat: [ChatLine] = []
    @Published private(set) var stats: Stats?
    @Published private(set) var blobs: [String: Data] = [:]
    /// The players' webcams: the newest picture of each (JPEG), by slot; ours too.
    @Published private(set) var cams: [Int: Data] = [:]
    @Published private(set) var ownCam: Data?
    @Published private(set) var camera = false
    @Published private(set) var music: Music?
    @Published private(set) var marks = Marks()
    /// Who is talking now (their voice was heard in the last half second), by slot.
    @Published private(set) var speaking: Set<Int> = []
    /// Players muted just for us: the core drops their voice, nor lets it lower the music.
    @Published private(set) var mutedForMe: Set<Int> = []
    // ---- a guest's choices (ctguest.h): all before connecting too
    /// Picture and sound here; off is "With my controller only".
    @Published private(set) var pictureAndSound: Bool
    /// Taking part in the voice chat (the others' voices come); the microphone is `talking`.
    @Published private(set) var voice: Bool
    @Published private(set) var voicesHeard = true
    @Published private(set) var musicOn: Bool
    /// Disconnect controller: the game gets nothing from us.
    @Published private(set) var controllerOff = false
    /// Joining again by itself: "lost" (the connection), "host" (the host's console); "" not.
    @Published private(set) var rejoin = ""
    /// It ended because the host came back with other video settings: join again for its picture.
    @Published private(set) var codecChanged = false
    /// The same choices for the core, who is muted just for us, voices on, the controller off (with lock).
    private var choices: GuestChoices
    private var mutedNow: Set<Int> = []
    private var voicesHeardNow = true
    private var controllerOffNow = false
    /// Pictures that arrived here but were not shown, since joining (the joining thread's).
    private var droppedTotal = 0
    private var heardAt: [Int: Date] = [:]
    private let avatarData: Data?
    private let pictureChoice: Int32
    @Published private(set) var talking = false
    @Published private(set) var muted = false
    /// Our own music to the room (ct_music_*), once in: where the host lets guests play theirs.
    @Published private(set) var ownMusic: OwnMusic?
    /// The same, for freeing it before the session (with lock).
    private var ownMusicCore: OwnMusic?
    /// Our messages on their way (their preview, then the host): shown dimmed until they come back.
    @Published private(set) var pending: [PendingChat] = []
    private var pendingId = 0

    let video = VideoLayer()
    /// The console's rumble for the controller in hand (0..255 each), on the main thread.
    var onRumble: ((Int, Int) -> Void)?
    /// The host's console's light bar, player lights, adaptive triggers and strengths (JSON events), on the main thread.
    var onEffect: (([String: Any]) -> Void)?
    /// What the core tells us once (the host lets us run its viewer queue, or no longer), on the main thread.
    var onNotice: ((String) -> Void)?
    /// The host made a new invite and handed it to us: the one we joined with leads in no more. On the main thread.
    var onInvite: ((String) -> Void)?
    private let audio = AudioOut()
    private let invite: String
    private let name: String
    private let playerId: UInt64
    private var controller: Int32
    private let lock = NSLock()
    private var handle: OpaquePointer?
    private var started = false
    private var connecting = false
    private var closed = false

    /// Network & invites: the meeting point, and the STUN server ("" the default, "off", or one's own).
    private let meet: Bool
    private let stun: String
    /// Our controller's look, supporter key and proof.
    private let look: OwnLook
    /// The one-time ticket a streamer's viewer queue gave us for our turn ("" none): past "Ask to join" with it.
    private let ticket: String
    /// The display on the game picture, while there is one.
    weak var display: DisplayFeed? { didSet { let on = display != nil; publish { $0.displayOn = on } } }
    /// The display on the game picture is there: it shows the webcams then (WebcamTiles only without it).
    @Published private(set) var displayOn = false
    private var wantInputsOn = false
    private var nightInputsOn = false
    /// The skins' files that arrived and the newest state, for a display that comes later (with lock).
    private var skinFiles: [String: Data] = [:]
    /// A player's skin's file by its hash (Player.skinHash), checked; nil while it has not come.
    func skinFile(_ hash: String) -> Data? {
        guard !hash.isEmpty else { return nil }
        lock.lock()
        defer { lock.unlock() }
        return skinFiles[hash]
    }
    private var lastStateJson = ""
    /// The room as the core said it last, whole, for the companion (AppCompanion.swift).
    private(set) var stateNow: StateNow?
    /// The state's "queue" object as it came, while we run the host's viewer queue (with lock): for the stream's scenes.
    private var queueObject: [String: Any] = [:]
    /// The host's queue as the stream's scenes read it (web/js/live/scenes.js room.queue), while we run it; empty otherwise.
    var queueState: [String: Any] {
        lock.lock()
        defer { lock.unlock() }
        return queueObject
    }

    /// Hands the display what came before it: the state, the pictures and skins.
    func attach(_ feed: DisplayFeed?) {
        display = feed
        guard let feed else { return }
        lock.lock()
        let skins = skinFiles
        let state = lastStateJson
        lock.unlock()
        for (hash, data) in blobs { feed.blob(hash, data, skin: false) }
        for (hash, data) in skins { feed.blob(hash, data, skin: true) }
        if !state.isEmpty { feed.state(state) }
        for (slot, jpeg) in cams { feed.cam(slot, jpeg) }
    }

    /// Everybody's inputs, while the display draws controllers.
    func wantInputs(_ on: Bool) {
        lock.lock()
        wantInputsOn = on
        let h = closed ? nil : handle
        lock.unlock()
        if let h { ct_session_want_inputs(h, on ? 1 : 0) }
    }

    /// Everybody's inputs while your game night runs (GameNight.swift), from the start: it counts their presses.
    func nightInputs(_ on: Bool) {
        lock.lock()
        nightInputsOn = on
        let h = closed ? nil : handle
        lock.unlock()
        if let h { ct_session_night_inputs(h, on ? 1 : 0) }
    }

    init(invite: String, name: String, playerId: UInt64, controller: Int32, avatar: Data? = nil, picture: Int32 = 0,
         meet: Bool = true, stun: String = "", look: OwnLook = OwnLook(), choices: GuestChoices = GuestChoices(), ticket: String = "") {
        self.choices = choices
        self.ticket = ticket
        pictureAndSound = choices.pictureAndSound
        voice = choices.voice
        musicOn = choices.musicOn
        self.meet = meet
        self.stun = stun
        self.look = look
        self.avatarData = avatar
        self.pictureChoice = picture
        self.invite = invite
        self.name = name
        self.playerId = playerId
        self.controller = controller
        video.onNeedKeyframe = { [weak self] in self?.requestKeyframe() }
        audio.onMic = { [weak self] pcm, frames, rate in
            self?.withHandle { ct_session_mic($0, pcm, frames, Int32(rate)) }
        }
    }

    /// Mouse and keyboard to the host's computer, or with `absolute` the pointer at x, y (0...65535) over its picture.
    func keyMouse(buttons: Int, moveX: Int, moveY: Int, wheelY: Int, keys: [UInt8], absolute: Bool, x: Int, y: Int) {
        withHandle { h in
            keys.withUnsafeBufferPointer { k in
                ct_session_key_mouse(h, Int32(buttons), Int32(moveX), Int32(moveY), Int32(wheelY), 0, k.baseAddress, k.count,
                                     absolute ? 1 : 0, Int32(x), Int32(y))
            }
        }
    }

    /// Each sound's volume (0...1), at once.
    func setVolumes(game: Float, voices: Float, music: Float) {
        audio.setVolumes(game: game, voices: voices, music: music)
    }

    /// The voice chat: our microphone on or off (iOS asks for it the first time).
    func talk(_ on: Bool) {
        withHandle { ct_session_set_mic($0, on ? 1 : 0, muted ? 1 : 0) }
        talking = on
        audio.microphone(on)
    }

    func mute(_ on: Bool) {
        muted = on
        withHandle { ct_session_set_mic($0, talking ? 1 : 0, on ? 1 : 0) }
    }

    func begin() {
        Thread.detachNewThread { [self] in
            var cb = ct_callbacks()
            cb.user = Unmanaged.passUnretained(self).toOpaque()
            cb.http_post = { user, answer, url, body, timeout in
                guard let url = url.flatMap({ URL(string: String(cString: $0)) }) else { return 0 }
                var request = URLRequest(url: url, timeoutInterval: TimeInterval(timeout) / 1000)
                request.httpMethod = "POST"
                request.setValue("application/x-www-form-urlencoded", forHTTPHeaderField: "Content-Type")
                request.httpBody = body.map { Data(String(cString: $0).utf8) }
                let done = DispatchSemaphore(value: 0)
                var status: Int32 = -1
                var payload = Data()
                URLSession.shared.dataTask(with: request) { data, response, _ in
                    if let r = response as? HTTPURLResponse {
                        status = Int32(r.statusCode)
                        payload = (data ?? Data()).prefix(64 * 1024)
                    }
                    done.signal()
                }.resume()
                done.wait()
                if status < 0 { return 0 }
                payload.withUnsafeBytes { raw in
                    ct_http_answer(answer, status, raw.bindMemory(to: CChar.self).baseAddress, payload.count)
                }
                return 1
            }
            cb.waiting = { user in Session.of(user).publish { $0.phase = .waiting } }
            cb.looking = { user in Session.of(user).publish { $0.phase = .stillLooking } }
            cb.state = { user, json in
                guard let json else { return }
                let text = String(cString: json)
                let s = Session.of(user)
                let o = text.data(using: .utf8).flatMap { try? JSONSerialization.jsonObject(with: $0) as? [String: Any] }
                s.lock.lock()
                s.lastStateJson = text
                // The host's queue while we run it (the stream's card reads it as it is)
                s.queueObject = o?["queue"] as? [String: Any] ?? [:]
                s.lock.unlock()
                s.display?.state(text)
                guard let o else { return }
                let state = RoomState.parse(o)
                s.publish { $0.room = state; $0.stateNow = StateNow(state: o) }
            }
            cb.inputs = { user, json in
                guard let json else { return }
                Session.of(user).display?.inputs(String(cString: json))
            }
            cb.video_config = { user, codec, _, _, data, size in
                guard let data else { return }
                Session.of(user).video.configure(codec: codec, data: Data(bytes: data, count: size))
            }
            cb.video_frame = { user, data, size, key, _ in
                guard let data else { return }
                Session.of(user).video.frame(Data(bytes: data, count: size), key: key != 0)
            }
            cb.audio = { user, stream, pcm, frames, channels, rate in
                guard let pcm else { return }
                let s = Session.of(user)
                if stream >= 16 {
                    let slot = Int(stream) - 16
                    var peak: Int32 = 0
                    for i in 0..<Int(frames) { peak = max(peak, abs(Int32(pcm[i]))) }
                    if peak > 1500 { s.heard(slot) }
                }
                s.audio.play(stream: stream, pcm, frames: Int(frames), channels: Int(channels), rate: Double(rate))
            }
            cb.blob = { user, hash, data, size in
                guard let hash, let data else { return }
                let key = String(cString: hash)
                let bytes = Data(bytes: data, count: size)
                let s = Session.of(user)
                // A player's controller skin: drawn only when it is the project's (checked here)
                if bytes.count > 4, bytes.prefix(4) == Data("PSKN".utf8) {
                    if ct_skin_check(data, size) != 0 {
                        s.lock.lock()
                        s.skinFiles[key] = bytes
                        s.lock.unlock()
                        s.display?.blob(key, bytes, skin: true)
                    }
                    return
                }
                s.display?.blob(key, bytes, skin: false)
                s.publish { $0.blobs[key] = bytes }
            }
            cb.cam = { user, slot, jpeg, size in
                guard let jpeg else { return }
                let data = Data(bytes: jpeg, count: size)
                Session.of(user).display?.cam(Int(slot), data)
                Session.of(user).publish { $0.cams[Int(slot)] = data }
            }
            cb.music = { user, json in
                guard let json, let data = String(cString: json).data(using: .utf8),
                      let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any] else { return }
                let list = (o["list"] as? [[String: Any]] ?? []).map {
                    Song(title: $0["title"] as? String ?? "", artist: $0["artist"] as? String ?? "", durationMs: $0["durationMs"] as? Int ?? 0)
                }
                let m = Music(kind: o["kind"] as? Int ?? 0, playing: o["playing"] as? Bool ?? false, track: o["track"] as? Int ?? 0,
                              positionMs: o["positionMs"] as? Int ?? 0, durationMs: o["durationMs"] as? Int ?? 0,
                              title: o["title"] as? String ?? "", artist: o["artist"] as? String ?? "", cover: o["cover"] as? String ?? "",
                              guestsControl: o["guestsControl"] as? Bool ?? false, dj: o["dj"] as? Int ?? 0, list: list,
                              guestsPlay: o["guestsPlay"] as? Bool ?? false, jam: o["jam"] as? String ?? "")
                Session.of(user).publish { $0.music = m }
            }
            cb.marks = { user, json in
                guard let json, let m = Session.parseMarks(String(cString: json)) else { return }
                Session.of(user).publish { $0.marks = m }
            }
            cb.chat = { user, json in
                guard let json else { return }
                Session.of(user).addChat(String(cString: json))
            }
            // Everybody's emotes, ours too, and the controller's wheel: to the display
            cb.emote = { user, json in
                guard let json else { return }
                let text = String(cString: json)
                let s = Session.of(user)
                // Create held and the right stick pressed: the player's own Save clip (Clips.swift)
                if text == "{\"keep\":true}" { return DispatchQueue.main.async { Clips.shared.onSave?() } }
                DispatchQueue.main.async { s.display?.emote(text) }
            }
            cb.ended = { user, reason in
                AppLog.info("The session ended (reason \(reason))")
                Session.of(user).publish { $0.rejoin = ""; $0.phase = .ended(reason) }
            }
            cb.rumble = { user, left, right in Session.of(user).publish { $0.onRumble?(Int(left), Int(right)) } }
            // The DualSense's haptics and effects of the host's console, as one's own console's
            cb.haptics = { _, pcm, frames, rate in
                guard let pcm else { return }
                PadHaptics.shared.play(pcm, frames: Int(frames), rate: Int(rate))
            }
            cb.console = { user, json in
                guard let json, let data = String(cString: json).data(using: .utf8),
                      let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any] else { return }
                let s = Session.of(user)
                // Joining again by itself after a drop (ct_session_set_rejoin): said over the game
                if o["event"] as? String == "rejoin" {
                    switch o["state"] as? String ?? "" {
                    case "lost": s.publish { $0.rejoin = "lost" }
                    case "host": s.publish { $0.rejoin = "host" }
                    case "back":
                        s.publish { $0.rejoin = "" }
                        // The decoder starts at the host's next key frame (asked off the core's thread)
                        DispatchQueue.global().async { s.requestKeyframe() }
                    case "codec": s.publish { $0.rejoin = ""; $0.codecChanged = true }
                    default: break
                    }
                    return
                }
                // The host lets us run its viewer queue, or no longer (the desktop's words, from the core)
                if o["event"] as? String == "notice" {
                    let text = o["text"] as? String ?? ""
                    if !text.isEmpty { s.publish { $0.onNotice?(text) } }
                    return
                }
                // The host made a new invite: what joins this session from now on (joining again by itself uses it already)
                if o["event"] as? String == "invite" {
                    let text = o["invite"] as? String ?? ""
                    if !text.isEmpty { s.publish { $0.onInvite?(text) } }
                    return
                }
                s.publish { $0.onEffect?(o) }
            }

            // What helps where the routers could not connect has several lines (coplay/reachhelp.h)
            var error = [CChar](repeating: 0, count: 1024)
            let h = ct_session_new(invite, name, playerId, controller, &cb, &error, error.count)
            guard let h else {
                let why = String(cString: error)
                publish { $0.phase = .failed(why.isEmpty ? "This is not an invite." : why) }
                return
            }
            lock.lock()
            if closed { lock.unlock(); ct_session_free(h); return }
            handle = h
            connecting = true
            applyChoices(h)
            lock.unlock()
            if let a = avatarData {
                a.withUnsafeBytes { ct_session_set_avatar(h, $0.bindMemory(to: UInt8.self).baseAddress, a.count) }
            }
            _ = ct_session_set_network(h, meet ? 1 : 0, stun)
            // Our turn from a streamer's viewer queue: its one-time ticket goes with the Hello
            if !ticket.isEmpty { ct_session_set_ticket(h, ticket) }
            if controllerOnly { ct_session_set_controller_only(h, 1) }
            AppLog.info("Joining \(invite) as \(name)" + (controllerOnly ? ", with the controller only" : "") + (meet ? "" : ", without the meeting point"))
            if look.kind != Int32(CT_LOOK_NONE) {
                let skin = look.skin ?? Data()
                _ = skin.withUnsafeBytes { raw in
                    ct_session_set_look(h, look.kind, look.colour, look.colourDs4, look.colourXb,
                                        skin.isEmpty ? nil : raw.bindMemory(to: UInt8.self).baseAddress, skin.count)
                }
            }
            // Supporters: the looks server's proof, bound to this installation and signed for the Hello, for the heart
            if look.supporter, let seed = look.seed, seed.count == 32 {
                let found = seed.withUnsafeBytes { ct_session_set_supporter_proof(h, look.proofs, $0.bindMemory(to: UInt8.self).baseAddress) }
                if found == 0 { AppLog.info("No supporter's proof from the looks server yet: no heart next to our name this time") }
            }
            if !look.proof.isEmpty, let seed = look.seed, seed.count == 32 {
                seed.withUnsafeBytes { ct_session_set_ownership(h, look.proof, $0.bindMemory(to: UInt8.self).baseAddress) }
            }
            // Emotes: the packs bought (their proofs, signed for the session), and the controller's wheel
            if let seed = look.seed, seed.count == 32 {
                seed.withUnsafeBytes { ct_session_set_emote_proofs(h, look.proofs, $0.bindMemory(to: UInt8.self).baseAddress) }
            }
            ct_session_set_emotes(h, emotePacks.joined(separator: ","), emotePack, emoteWheel ? 1 : 0)
            // Our nameplate: everybody sees it once the host has checked its proof (a supporter's needs none)
            if !look.plate.isEmpty, let seed = look.seed, seed.count == 32 {
                _ = seed.withUnsafeBytes { ct_session_set_plate(h, look.plate, look.proofs, $0.bindMemory(to: UInt8.self).baseAddress) }
            }
            // Our entrance: everybody already there sees us arrive in it, once the host has checked it
            if !look.entrance.isEmpty, let seed = look.seed, seed.count == 32 {
                _ = seed.withUnsafeBytes { ct_session_set_entrance(h, look.entrance, look.proofs, $0.bindMemory(to: UInt8.self).baseAddress) }
            }
            lock.lock()
            let wantNow = wantInputsOn
            let nightNow = nightInputsOn
            lock.unlock()
            if wantNow { ct_session_want_inputs(h, 1) }
            if nightNow { ct_session_night_inputs(h, 1) }

            let ok = ct_session_connect(h, &error, error.count) != 0
            lock.lock()
            connecting = false
            if closed { lock.unlock(); ct_session_free(h); audio.stop(); return }
            if !ok {
                lock.unlock()
                let why = String(cString: error)
                AppLog.warn("Joining did not work: \(why)")
                publish { $0.phase = .failed(why.isEmpty ? "The host could not be reached." : why) }
                return
            }
            ct_session_start(h)
            if pictureChoice != 0 { ct_session_set_picture(h, pictureChoice) }
            started = true
            // Our own music to the room, where the host lets guests: heard here at the Music volume
            let own = OwnMusic.guest(h) { [audio] pcm, frames in
                audio.play(stream: OwnMusic.stream, pcm, frames: frames, channels: 2, rate: 48000)
            }
            ownMusicCore = own
            lock.unlock()
            publish { $0.phase = .playing; $0.ownMusic = own }
            AppLog.info("In the session")

            // The numbers for the statistics, once a second
            var buf = [CChar](repeating: 0, count: 512)
            while true {
                Thread.sleep(forTimeInterval: 1)
                // What this device did with the picture: shown a second, dropped (since the last)
                let shown = video.takeCounts()
                droppedTotal += shown.dropped
                lock.lock()
                guard !closed, let h = handle else { lock.unlock(); return }
                ct_session_stats_json(h, &buf, buf.count)
                // The same numbers for the host's statistics of its guests (dropped: since joining; the decoder's time
                // only where this device decodes itself, -1 on the layer's way)
                ct_session_set_shown_stats(h, Double(shown.shown), video.takeDecodeMs(), Int64(droppedTotal))
                lock.unlock()
                if let data = String(cString: buf).data(using: .utf8),
                   let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any] {
                    let s = Stats(rtt: o["rtt"] as? Int ?? 0, fps: (o["fps"] as? NSNumber)?.doubleValue ?? 0,
                                  kbps: (o["kbps"] as? NSNumber)?.doubleValue ?? 0, lost: o["lost"] as? Int ?? 0,
                                  recovered: o["recovered"] as? Int ?? 0, loss: (o["loss"] as? NSNumber)?.doubleValue ?? -1,
                                  shown: Double(shown.shown), dropped: shown.dropped, weak: (o["weak"] as? NSNumber)?.boolValue ?? false)
                    publish { $0.stats = s }
                }
            }
        }
    }

    private static func of(_ user: UnsafeMutableRawPointer?) -> Session {
        Unmanaged<Session>.fromOpaque(user!).takeUnretainedValue()
    }

    private func publish(_ change: @escaping (Session) -> Void) {
        DispatchQueue.main.async { change(self) }
    }

    /// Writes in the chat as the desktop's: with the preview of the first link (made here, once, where
    /// the settings let it), the :shortcodes: as emoji, answering `reply` (0: nothing).
    func say(_ text: String, reply: Int = 0, previews: Bool) {
        let t = text.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !t.isEmpty else { return }
        pendingId += 1
        let id = pendingId
        pending.append(PendingChat(id: id, text: LinkPreview.emoji(t), reply: reply))
        let go: (LinkPreviewResult?) -> Void = { [weak self] preview in self?.sendNow(id, t, reply, preview) }
        if previews { LinkPreview.make(for: t, done: go) } else { go(nil) }
    }

    private func sendNow(_ id: Int, _ text: String, _ reply: Int, _ p: LinkPreviewResult?) {
        var up: UInt32 = 0
        let jpeg = p?.jpeg ?? Data()
        withHandle { h in
            jpeg.withUnsafeBytes { raw in
                up = ct_session_chat_embed(h, text, UInt32(max(0, reply)), p?.url ?? "", p?.site ?? "", p?.title ?? "",
                                           p?.description ?? "", jpeg.isEmpty ? nil : raw.bindMemory(to: UInt8.self).baseAddress, jpeg.count)
            }
        }
        if up == 0 {
            pending.removeAll { $0.id == id }
        } else if let i = pending.firstIndex(where: { $0.id == id }) {
            // Back already (it can be quicker than this): gone; else it waits for its "up"
            if chat.contains(where: { $0.own && $0.up == Int(up) }) { pending.remove(at: i) } else { pending[i].up = Int(up) }
        }
    }

    private func addChat(_ json: String) {
        guard let data = json.data(using: .utf8),
              let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any] else { return }
        var line = ChatLine(seq: o["seq"] as? Int ?? 0, up: o["up"] as? Int ?? 0, slot: o["slot"] as? Int ?? 0,
                            name: o["name"] as? String ?? "", text: o["text"] as? String ?? "",
                            own: o["own"] as? Bool ?? false, history: o["history"] as? Bool ?? false)
        line.reply = o["reply"] as? Int ?? 0
        line.time = (o["time"] as? NSNumber)?.intValue ?? 0
        if let e = o["embed"] as? [String: Any] {
            line.embed = Embed(url: e["url"] as? String ?? "", site: e["site"] as? String ?? "", title: e["title"] as? String ?? "",
                               description: e["description"] as? String ?? "", image: e["image"] as? String ?? "")
        }
        publish { s in
            var list = s.chat.filter { !($0.seq == line.seq && line.seq != 0) }
            list.append(line)
            s.chat = Array(list.sorted { $0.seq < $1.seq }.suffix(200))
            if line.own && line.up != 0 { s.pending.removeAll { $0.up == line.up } }
        }
    }

    private func withHandle(_ body: (OpaquePointer) -> Void) {
        lock.lock()
        defer { lock.unlock() }
        if started, !closed, let h = handle { body(h) }
    }

    /// Going live (LiveStream): the session for its flags (LIVE, left out of streams) and its Twitch login.
    func withLiveHandle(_ body: (OpaquePointer) -> Void) { withHandle(body) }

    /// Your game night (GameNight.swift): this session's half second, as ct_night_step_session says it (0 while it does not run).
    func nightStep(_ night: OpaquePointer) -> (id: UInt32, lead: UInt32) {
        var out: (UInt32, UInt32) = (0, 0)
        withHandle { h in
            var lead: UInt32 = 0
            out = (ct_night_step_session(night, h, &lead), lead)
        }
        return out
    }

    /**
     * A picture of the game for your game night: the picture is decoded by the screen's own layer, so the next key
     * frame is decoded on its own for it, asked for now (GameNight asks only at the evening's moments).
     */
    func still(_ done: @escaping (CGImage?) -> Void) {
        video.nextStill(done)
        withHandle { ct_session_request_keyframe($0) }
    }

    func setPad(_ p: PadState) {
        withHandle { h in
            var pad = ct_pad(buttons: p.buttons, l2: p.l2, r2: p.r2, left_x: p.lx, left_y: p.ly, right_x: p.rx, right_y: p.ry)
            ct_session_set_pad(h, &pad)
        }
    }

    func setController(_ kind: Int32) {
        controller = kind
        withHandle { ct_session_set_controller($0, kind) }
    }

    func send(_ text: String) {
        let t = text.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !t.isEmpty else { return }
        withHandle { _ = ct_session_chat($0, t) }
    }

    func read(_ seq: Int) { withHandle { ct_session_chat_read($0, UInt32(seq)) } }
    func setPicture(_ choice: Int) { withHandle { ct_session_set_picture($0, Int32(choice)) } }
    func music(_ action: Int, track: Int = 0, position: Int = 0) {
        withHandle { ct_session_music($0, Int32(action), UInt32(max(0, track)), UInt32(max(0, position))) }
    }

    /// Our webcam on or off, as the others see it; while on, sendCam() its pictures.
    func setCamera(_ on: Bool) {
        camera = on
        withHandle { ct_session_set_camera($0, on ? 1 : 0) }
    }

    func sendCam(_ jpeg: Data) {
        withHandle { h in jpeg.withUnsafeBytes { ct_session_cam(h, $0.bindMemory(to: UInt8.self).baseAddress, jpeg.count) } }
        publish { $0.ownCam = jpeg }
        // Ours on the display on the game picture too, as the others see it
        publish { s in if let you = s.room?.you { s.display?.cam(you, jpeg) } }
    }
    func passControl(_ slot: Int) { withHandle { ct_session_pass_control($0, Int32(slot)) } }
    func endTurn() { withHandle { ct_session_end_turn($0) } }
    func switchMode(_ mode: Int) { withHandle { ct_session_switch_mode($0, Int32(mode)) } }
    func deleteMessage(_ seq: Int) { withHandle { ct_session_chat_delete($0, UInt32(seq)) } }
    func reply(_ text: String, to seq: Int) {
        let t = text.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !t.isEmpty else { return }
        withHandle { _ = ct_session_chat_reply($0, t, UInt32(seq)) }
    }
    func react(_ seq: Int, _ emoji: String, _ on: Bool) { withHandle { ct_session_react($0, UInt32(seq), emoji, on ? 1 : 0) } }

    /// Emotes: the packs we may send, the one the wheel and the picker send from, the wheel on or off (settings).
    lazy var emotePacks: [String] = Emotes.packs(proofs: look.proofs, seed: look.seed)
    var emotePack = "free"
    var emoteWheel = true

    func setEmotePack(_ pack: String) {
        emotePack = pack
        let packs = emotePacks.joined(separator: ",")
        let wheel: Int32 = emoteWheel ? 1 : 0
        withHandle { ct_session_set_emotes($0, packs, pack, wheel) }
    }

    /// Our emote: to everybody, and back on the display at once. False sooner than a second after the last.
    @discardableResult func emote(_ pack: String, _ index: Int) -> Bool {
        guard emotePacks.contains(pack) else { return false }
        var sent = false
        withHandle { sent = ct_session_emote($0, pack, Int32(index)) != 0 }
        return sent
    }

    /// We saved a clip of the last seconds: everybody in the session reads it.
    func tellClip(_ seconds: Int) { withHandle { ct_session_tell_clip($0, Int32(seconds)) } }

    /// Mute a player just for us, or hear them again (the core drops their voice, nor lets it lower the music).
    func muteForMe(_ slot: Int, _ on: Bool) {
        if on { mutedForMe.insert(slot) } else { mutedForMe.remove(slot) }
        let all = mutedForMe
        choose({ _ in mutedNow = all }) { ct_session_mute_player($0, Int32(slot), on ? 1 : 0) }
    }

    // ---- a guest's choices: kept for the core under the lock, and handed to it while there is one

    /// A choice changed: kept (for a session still joining) and to the core at once.
    private func choose(_ change: (inout GuestChoices) -> Void, _ apply: (OpaquePointer) -> Void) {
        lock.lock()
        defer { lock.unlock() }
        change(&choices)
        if !closed, let h = handle { apply(h) }
    }

    /// All choices into a new session, before it connects (under the lock).
    private func applyChoices(_ h: OpaquePointer) {
        let c = choices
        ct_session_set_picture_and_sound(h, c.pictureAndSound ? 1 : 0)
        ct_session_set_voice(h, c.voice ? 1 : 0)
        ct_session_set_voices_heard(h, voicesHeardNow ? 1 : 0)
        ct_session_set_music_on(h, c.musicOn ? 1 : 0)
        ct_session_set_music_duck(h, c.musicDuck ? 1 : 0)
        ct_session_set_cams(h, c.cams ? 1 : 0)
        ct_session_set_no_streams(h, c.noStreams ? 1 : 0)
        ct_session_set_rejoin(h, c.rejoin ? 1 : 0)
        if controllerOffNow { ct_session_set_controller_off(h, 1) }
        for slot in mutedNow { ct_session_mute_player(h, Int32(slot), 1) }
    }

    func setPictureAndSound(_ on: Bool) {
        pictureAndSound = on
        choose({ $0.pictureAndSound = on }) { ct_session_set_picture_and_sound($0, on ? 1 : 0) }
    }

    func setVoice(_ on: Bool) {
        voice = on
        choose({ $0.voice = on }) { ct_session_set_voice($0, on ? 1 : 0) }
    }

    func setVoicesHeard(_ on: Bool) {
        voicesHeard = on
        choose({ _ in voicesHeardNow = on }) { ct_session_set_voices_heard($0, on ? 1 : 0) }
    }

    func setMusicOn(_ on: Bool) {
        musicOn = on
        choose({ $0.musicOn = on }) { ct_session_set_music_on($0, on ? 1 : 0) }
    }

    func setMusicDuck(_ on: Bool) { choose({ $0.musicDuck = on }) { ct_session_set_music_duck($0, on ? 1 : 0) } }
    func setCams(_ on: Bool) { choose({ $0.cams = on }) { ct_session_set_cams($0, on ? 1 : 0) } }
    func setNoStreams(_ on: Bool) { choose({ $0.noStreams = on }) { ct_session_set_no_streams($0, on ? 1 : 0) } }
    func setRejoin(_ on: Bool) { choose({ $0.rejoin = on }) { ct_session_set_rejoin($0, on ? 1 : 0) } }

    /// Disconnect controller (true): the game gets nothing from us and nobody sees our controller, until connected again.
    func setControllerOff(_ off: Bool) {
        controllerOff = off
        choose({ _ in controllerOffNow = off }) { ct_session_set_controller_off($0, off ? 1 : 0) }
    }

    /// The fingers on the controller's touchpad (two places; id -1 for none).
    func setTouches(_ t: [ct_touch]) {
        guard t.count >= 2 else { return }
        withHandle { h in t.withUnsafeBufferPointer { ct_session_set_touches(h, $0.baseAddress) } }
    }

    /// The controller's motion, or nil (it lies still).
    func setMotion(_ m: ct_motion?) {
        withHandle { h in
            if var m { ct_session_set_motion(h, &m) } else { ct_session_set_motion(h, nil) }
        }
    }

    fileprivate func heard(_ slot: Int) {
        let now = Date()
        publish { s in
            s.heardAt[slot] = now
            s.speaking = Set(s.heardAt.filter { now.timeIntervalSince($0.value) < 0.5 }.keys)
        }
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.6) { [weak self] in
            guard let self else { return }
            let later = Date()
            self.speaking = Set(self.heardAt.filter { later.timeIntervalSince($0.value) < 0.5 }.keys)
        }
    }

    static func parseMarks(_ json: String) -> Marks? {
        guard let data = json.data(using: .utf8), let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any] else { return nil }
        var m = Marks()
        for (k, v) in o["read"] as? [String: Any] ?? [:] { if let slot = Int(k), let seq = v as? Int { m.read[slot] = seq } }
        for (k, v) in o["reactions"] as? [String: Any] ?? [:] {
            guard let seq = Int(k), let e = v as? [String: Any] else { continue }
            var byEmoji: [String: [Int]] = [:]
            for (emoji, slots) in e { byEmoji[emoji] = slots as? [Int] ?? [] }
            m.reactions[seq] = byEmoji
        }
        m.deleted = Set(o["deleted"] as? [Int] ?? [])
        return m
    }
    func wake() { withHandle { ct_session_wake($0) } }
    func requestKeyframe() { withHandle { ct_session_request_keyframe($0) } }

    /**
     Leaves: says goodbye to the host off the main thread; with `rest` the host's console goes to
     rest as we go, where the host lets us (our player's maySleep: the last one out).
     */
    func close(rest: Bool = false) {
        lock.lock()
        if closed { lock.unlock(); return }
        closed = true
        let h = handle
        handle = nil
        if let h { ct_session_cancel(h) }
        let joining = connecting
        let own = ownMusicCore
        ownMusicCore = nil
        lock.unlock()
        if joining { return } // the joining thread frees it once connect has returned
        DispatchQueue.global().async { [audio] in
            own?.close() // before the session it plays to
            if let h {
                if rest { ct_session_set_leave_rest(h, 1) }
                ct_session_free(h)
            }
            audio.stop()
        }
    }
}

// MARK: - the host lets us run its viewer queue (docs/viewer-queue.md, "A guest runs the queue")

extension Session: QueueRunner {
    /// The host's queue as the state says it (its screen, ViewerQueue.swift), while we run it.
    var queue: HostQueue { room?.queue ?? HostQueue() }
    var runsQueueRemotely: Bool { true }
    /// The host lets us run it now.
    var runsQueue: Bool { room?.runsQueue ?? false }

    // Each goes to the host, which does it with its own queue (the state says it a moment later); nothing while we do not run it
    func queueOn(_ on: Bool) { withHandle { ct_session_queue_on($0, on ? 1 : 0) } }
    func queueSet(_ change: [String: Any]) {
        let json = ViewerQueues.json(change)
        withHandle { ct_session_queue_set($0, json) }
    }
    func queueRoundOver() { withHandle { ct_session_queue_round_over($0) } }
    func queueKeepRound() { withHandle { ct_session_queue_keep_round($0) } }
    func queueRemove(_ entry: String) { withHandle { ct_session_queue_remove($0, entry) } }
    func queueOwn(_ entry: String, _ which: Int, _ on: Bool) { withHandle { ct_session_queue_own($0, entry, Int32(which), on ? 1 : 0) } }
    /// Only the host takes it back.
    func queueTakeBack() {}
}
