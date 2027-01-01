// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Going live, as the desktop's LiveController does it (gui/src/livecontroller.cpp,
// docs/live-streaming.md): the places the stream goes to, one or several at once, Go live and Stop live
// for all and for each, the numbers every half a second, and telling the session: the others see LIVE
// next to this player's name once the stream is on air, and whether this player asks to be left out of
// their streams. One stream for the whole app; it follows whatever plays (a friend's session, one's own
// console or game computer, hosting it) and goes on with a session that takes a lost one's place, as the
// desktop's does.
//
// The core mixes the sound and sends (ctlive.h). LiveGame decodes the game once more for the stream; a
// LivePicture is one of the stream's pictures, the wide one and, where a place takes it, the upright
// one, with its encoder; its page (live.html, LiveWeb.swift) draws the display, the scenes, the alerts
// and the Twitch elements. With both, one page leads and the other draws what it says
// (web/js/live/bridge.js). LiveSound plays the alerts' sounds and the scenes' music into the mix.

import Combine
import CTCore
import UIKit

final class LiveStream: ObservableObject {
    static let shared = LiveStream()

    /// "off", "connecting", "live", "reconnecting" or "failed".
    @Published private(set) var state = "off"
    /// kbps, frames, dropped, seconds, reconnects, encoder, error, server.
    @Published private(set) var stats: [String: Any] = [:]
    /// What is missing for going live, under the buttons for a moment (the desktop's 8 s).
    @Published private(set) var problem = ""
    /// The scene viewers see now and the one chosen ("game": none).
    @Published private(set) var sceneShown = "game"
    @Published private(set) var sceneChosen = "game"
    /// What the menu's Alerts shows (live.html's {type:'alerts'}).
    @Published private(set) var alerts: [String: Any] = [:]
    /// The live settings page is open.
    @Published private(set) var settingsPage: LivePage?
    /// The stream's page, while live: the leading one, which makes things happen.
    @Published private(set) var stage: LivePage?
    /// All of them, that one first: one for each picture.
    @Published private(set) var stages: [LivePage] = [] {
        didSet { toStages.show(stages) }
    }
    /// The pictures they are part of (they lie behind the game, LiveUI.swift).
    @Published private(set) var boards: [LiveBoard] = []
    /// The places the stream goes to (Settings › Live streaming), and those that have their key: since when (ms since 1970, 0: not known).
    @Published private(set) var places: [LivePlace] = []
    @Published private(set) var keys: [String: Double] = [:]
    /// While live: what each place that is on does, by its id.
    @Published private(set) var placesNow: [String: LivePlaceNow] = [:]
    /// A Just talk session (no game shared): "The game" is the plain view.
    @Published private(set) var talkOnly = false

    var live: Bool { state == "connecting" || state == "live" || state == "reconnecting" }

    /// The scenes as the desktop lists them (web/js/live/scenes.js SCENES).
    static let scenes: [(id: String, name: String)] = [
        ("game", "The game"), ("starting", "Starting soon"), ("lobby", "Lobby"), ("brb", "Be right back"),
        ("play", "Play with us"), ("difficulties", "Technical difficulties"), ("ending", "Thanks for watching"),
    ]

    // ---- what plays (main thread)
    weak var model: AppModel?
    private weak var guest: Session?
    private weak var console: ConsoleSession?
    private weak var host: HostShare?
    private var watches: [AnyCancellable] = []
    private var hostWatch: AnyCancellable?
    /// The host's viewer queue as the scenes show it (on, its link, who plays and who waits): told again when it changes.
    private var queueWatch: AnyCancellable?
    private var startedAt = Date()
    private var lastStateJson = ""
    private var hostStateJson = ""
    private var endTimer: Timer?

    // ---- the stream (main thread; the core's threads read these four under the lock)
    private let mediaLock = NSLock()
    private var game: LiveGame?
    private var parts: [LiveShape: Part] = [:]
    private var aacs: [LiveShape: LiveAac] = [:]
    private var noAac = false

    /// One of its pictures with its page.
    private final class Part {
        let picture: LivePicture
        let page: LivePage
        /// What the picture draws: the page, over it the web pages and then the alerts (LiveWebPages.swift).
        let board: LiveBoard
        /// The page wants everybody's inputs.
        var wants = false
        /// When its encoder last died.
        var died: Date?
        init(picture: LivePicture, page: LivePage) {
            self.picture = picture
            self.page = page
            board = LiveBoard(page)
        }
    }
    /// Whose page leads: the wide one's where a wide place was there at the start.
    private var lead = LiveShape.wide
    /// The scene up covers the game, in both pictures.
    private var covers = false
    private var pollTimer: Timer?
    private var stillTimer: Timer?
    private var problemTimer: Timer?
    private var toldLive = false
    /// Stop was asked for: the engine may say "live" a moment longer, which is not told any more.
    private var stopping = false
    private var callbacksSet = false
    private var twitchLogin = ""
    /// One of the stream's chats is read (live.html's {type:'queue-chat'}), and our Twitch channel.
    private var chatRead = false
    private var chatLogin = ""
    /// The viewers' chat beside the game (livechat.html), while it is open.
    @Published private(set) var chatPage: LivePage?
    /// Something is being written there: the controller belongs to it, not to the game.
    private(set) var chatTyping = false { didSet { if chatTyping != oldValue { model?.chatTyping(chatTyping) } } }
    /// The session's menu (or a panel of it) is open: it has the whole screen, and the chat waits.
    @Published var chatWaits = false
    private var hudWants = false
    /// The size of the display on the device's screen (points), for the stream's display.
    var viewSize = CGSize(width: 1280, height: 720) {
        didSet { if oldValue != viewSize { sendView() } }
    }

    /// A viewer action held on top of the player's controller (AppModel.sendPad).
    private(set) var viewer = PadState()
    private var viewerGen = 0

    private let fan = LiveFan()
    /// What the stream's pages get of a session (its threads).
    fileprivate let toStages = PageFeed()
    private var noStreamsTold = UserDefaults.standard.bool(forKey: "no_streams")

    private init() {
        NotificationCenter.default.addObserver(forName: LiveSettings.didChange, object: nil, queue: .main) { [weak self] _ in
            self?.settingsChanged()
        }
        // Leave me out of their streams (Voice & webcam): told again when it changes
        NotificationCenter.default.addObserver(forName: UserDefaults.didChangeNotification, object: nil, queue: .main) { [weak self] _ in
            guard let self else { return }
            let now = UserDefaults.standard.bool(forKey: "no_streams")
            if now != self.noStreamsTold {
                self.noStreamsTold = now
                self.applyFlags()
            }
        }
        // Not in here: the settings tell this object when they make the list the first time
        DispatchQueue.main.async { [weak self] in self?.loadPlaces() }
        LiveWebPages.shared.onOver = { [weak self] in self?.alertsApart($0, $1) }
    }

    // ------------------------------------------------------------------ what plays

    func setGuest(_ s: Session?) {
        guard s !== guest else { return }
        guest = s
        watches.removeAll()
        if let s {
            startedAt = Date()
            lastStateJson = ""
            watches = [
                s.$phase.sink { [weak self] phase in
                    DispatchQueue.main.async {
                        if phase == .playing { self?.applyFlags() }
                        self?.sendSession()
                    }
                },
                s.$speaking.sink { [weak self] slots in
                    self?.stages.forEach { $0.call("talking", "[\(slots.map(String.init).joined(separator: ","))]") }
                },
                s.$chat.sink { [weak self] list in self?.newChat(list) },
                s.$mutedForMe.sink { [weak self] _ in DispatchQueue.main.async { self?.applyMix() } },
                s.$room.sink { [weak self] _ in DispatchQueue.main.async { self?.applyMix(); self?.sendSession() } },
            ]
        }
        sourceChanged()
    }

    func setConsole(_ c: ConsoleSession?) {
        guard c !== console else { return }
        console = c
        if c != nil { startedAt = Date() }
        sourceChanged()
    }

    func setHost(_ h: HostShare?) {
        guard h !== host else { return }
        host = h
        hostStateJson = ""
        hostWatch = h?.$players.sink { [weak self] _ in DispatchQueue.main.async { self?.applyMix(); self?.sendSession() } }
        queueWatch = h?.$queue.map(\.forScenes).removeDuplicates().dropFirst().sink { [weak self] _ in
            DispatchQueue.main.async { self?.sendSession() }
        }
        sourceChanged()
    }

    /// The host's state (HostShare.apply), for the stream's display: the same players a guest sees.
    func hostState(_ h: HostShare, _ o: [String: Any]) {
        guard h === host || host == nil else { return }
        var state = o
        if state["you"] == nil, let me = (o["players"] as? [[String: Any]])?.first(where: { $0["host"] as? Bool ?? false }) {
            state["you"] = me["slot"] ?? 0
        }
        hostStateJson = liveJson(state)
        if guest == nil { toStages.state(hostStateJson) }
    }

    /// Something plays that can go out: one's own console, a friend's session.
    var canGoLive: Bool { hasSource }
    private var hasSource: Bool { guest != nil || console != nil }

    private func sourceChanged() {
        endTimer?.invalidate()
        endTimer = nil
        attachFeed()
        applyFlags()
        applyMix()
        sendSession()
        sendStatus()
        LiveWebPages.shared.play(hasSource)
        // No session: no stream. A moment's grace, for the one that takes a lost one's place ("Join again")
        if !hasSource && live {
            endTimer = Timer.scheduledTimer(withTimeInterval: 2, repeats: false) { [weak self] _ in
                guard let self, !self.hasSource else { return }
                self.stop()
            }
        }
    }

    /// The session's display feed goes to the display on screen and, while live, to the stream's page.
    private func attachFeed() {
        let hud = model?.hud
        if let h = hud {
            h.onWant = { [weak self] on in
                self?.hudWants = on
                self?.applyWants()
            }
            h.live(toldLive)
        }
        guard let s = guest else { return }
        // After the app's own attach (AppModel.join attaches the display right after it publishes the session)
        DispatchQueue.main.async { [weak self, weak s] in
            guard let self, let s, s === self.guest else { return }
            if !self.stages.isEmpty {
                self.fan.hud = self.model?.hud
                self.fan.stream = self
                s.attach(self.fan)
            } else {
                s.attach(self.model?.hud)
            }
        }
    }

    func hudChanged() { attachFeed() }

    /// A page of the stream just started: what it missed. A guest's comes with the display's (attachFeed).
    private func catchUp(_ page: LivePage) {
        if guest != nil { return attachFeed() }
        let feed = PageFeed([page])
        feed.state(host != nil && !hostStateJson.isEmpty ? hostStateJson : ownState())
        host?.catchUp(feed)
    }

    /// What a host gets of its guests, for the stream's pages too while live: pictures, skins, webcams, emotes.
    func hostFeed(_ h: HostShare) -> DisplayFeed? { !stages.isEmpty && h === host && guest == nil ? toStages : nil }

    private func applyWants() {
        guest?.wantInputs(hudWants || parts.values.contains { $0.wants })
    }

    // ------------------------------------------------------------------ what the others see, what goes in

    private func applyFlags() {
        // Settings › Voice & webcam › When others go live (GuestSettings.swift, "no_streams"): for the host too
        let leave = UserDefaults.standard.bool(forKey: "no_streams") ? Int32(1) : 0
        let on = toldLive ? Int32(1) : 0
        guest?.withLiveHandle { ct_session_set_live($0, on, leave) }
        host?.withLiveHandle { ct_host_set_live($0, on, leave) }
        let login = twitchLogin
        guest?.withLiveHandle { ct_session_set_twitch($0, login) }
        host?.withLiveHandle { ct_host_set_twitch($0, login) }
        // The viewer queue's "!join CODE" from the stream's chats
        let channel = chatLogin, reads: Int32 = chatRead ? 1 : 0
        guest?.withLiveHandle { ct_session_queue_chat($0, channel, reads) }
        host?.withLiveHandle { ct_host_queue_chat($0, channel, reads) }
        model?.hud?.live(toldLive)
    }

    /// Levels and parts from the settings; who is left out; the room's music where the host lets it in.
    private func applyMix() {
        ct_live_set_levels(Int32(LiveSettings.int("live/game_level")), Int32(LiveSettings.int("live/voices_level")),
                           Int32(LiveSettings.int("live/mic_level")))
        ct_live_set_parts(LiveSettings.bool("live/voices") ? 1 : 0, LiveSettings.bool("live/own_mic") ? 1 : 0)
        var mask: UInt64 = 0
        var music = false
        let noStreams = 1 << 5, musicInStreams = 1 << 7
        let players: [Player] = guest?.room?.players ?? host?.players ?? []
        for p in players where p.slot >= 0 && p.slot < 64 {
            if p.media & noStreams != 0 { mask |= 1 << UInt64(p.slot) }
            if p.host && p.media & musicInStreams != 0 { music = true }
        }
        for slot in guest?.mutedForMe ?? [] where slot >= 0 && slot < 64 { mask |= 1 << UInt64(slot) }
        ct_live_set_left_out(mask)
        ct_live_set_room_music(music ? 1 : 0)
    }

    private func settingsChanged() {
        applyMix()
        applyFlags()
        loadPlaces()
    }

    // ------------------------------------------------------------------ the places it goes to

    /// The list as the settings have it now; while live, what changed in it happens at once, the others go on.
    private func loadPlaces() {
        guard !testing else { return }
        let before = places, now = LiveSettings.places()
        let saved = Dictionary(uniqueKeysWithValues: now.filter(LiveSettings.keySaved).map { ($0.id, LiveSettings.keyAt($0)) })
        if saved != keys { keys = saved }
        guard now != before else { return }
        places = now
        guard live else { return }
        let changed = LivePlaces.changes(before, now)
        changed.gone.forEach { ct_live_remove_place($0) }
        changed.join.forEach(join)
        poll()
    }

    /// What a place that is on still needs, "" for nothing.
    func missing(_ p: LivePlace) -> String { needs(p) }
    private func needs(_ p: LivePlace) -> String { LivePlaces.missing(p, keySaved: keys[p.id] != nil) }

    /// The address with the key at its end; nil where the key cannot be read.
    private func addressOf(_ p: LivePlace) -> String? {
        let key = keys[p.id] != nil ? LiveSettings.secret(p.keyName) : ""
        return key.isEmpty && p.service != "other" ? nil : LivePlaces.address(p, key: key)
    }

    /// While live: this place connects (anew).
    private func join(_ p: LivePlace) {
        if needs(p).isEmpty, let address = addressOf(p) { ct_live_set_place(p.id, address, Int32(p.shape.rawValue)) }
    }

    /// A place of the running stream has another key (LiveSettings.saveSecret): it connects with it, the others stay.
    func keyChanged(_ name: String) {
        loadPlaces()
        guard live, let p = places.first(where: { $0.on && $0.keyName == name }) else { return }
        join(p)
        poll()
    }

    private func change(_ id: String, _ what: (inout LivePlace) -> Void) {
        var list = places
        guard let i = list.firstIndex(where: { $0.id == id }) else { return }
        what(&list[i])
        LiveSettings.setPlaces(list)
        loadPlaces()
    }

    /// A place on or off; while live it joins or leaves, the others go on.
    func setPlaceOn(_ id: String, _ on: Bool) { change(id) { $0.on = on } }

    /// A place that failed, once more.
    func retry(_ id: String) {
        if live, let p = places.first(where: { $0.on && $0.id == id }) { join(p) }
        poll()
    }

    /// What was copied becomes this place's stream key (`kind` "key"), its stream URL ("url"), or whichever of the two it
    /// is, both at once too ("any": TikTok gives both). What is wrong with it, "" for nothing.
    func paste(_ id: String, _ kind: String) -> String {
        guard let place = places.first(where: { $0.id == id }) else { return "" }
        let got = UIPasteboard.general.string ?? ""
        let note = kind == "url" ? LivePlaces.urlNote(got) : kind == "any" ? LivePlaces.eitherNote(got) : LivePlaces.keyNote(got)
        guard note.isEmpty else { return note }
        let found = LivePlaces.copied(got)
        if kind != "key" && !found.url.isEmpty { change(id) { $0.server = found.url } }
        if kind == "url" || found.key.isEmpty { return "" }
        return LiveSettings.saveSecret(place.keyName, found.key) ? "" : "The key could not be saved, so it is kept only until the app quits."
    }

    // ------------------------------------------------------------------ going live

    /// Goes live; returns what is missing, "" if it started (the desktop's LiveController::start()).
    @discardableResult
    func start() -> String {
        if live { return "" }
        let why = begin()
        showProblem(why)
        return why
    }

    /// The tests' way in (App.swift, --page golive): the panel's lines with places made up for them, nothing runs.
    func showTest() {
        places = [LivePlace(id: "a", service: "twitch", name: "Twitch", on: true, shape: .wide, server: ""),
                  LivePlace(id: "b", service: "youtube", name: "YouTube", on: true, shape: .upright, server: ""),
                  LivePlace(id: "c", service: "tiktok", name: "TikTok", on: true, shape: .upright, server: "rtmp://live.example/x"),
                  LivePlace(id: "d", service: "other", name: "live.example.org", on: false, shape: .wide, server: "rtmp://live.example.org/app")]
        keys = ["a": 0, "b": 0, "c": 0]
        placesNow = ["a": LivePlaceNow(state: "live", kbps: 3120, seconds: 754), "b": LivePlaceNow(state: "reconnecting"),
                     "c": LivePlaceNow(state: "failed", error: "The server refused the stream key.")]
        stats = ["seconds": 754, "kbps": 7240]
        state = "live"
        testing = true
    }
    @Published private(set) var testing = false

    /// The tests' way in (LiveSourcesTest.swift): both pictures are drawn as while live, but go nowhere.
    func showPictures() {
        mediaLock.lock()
        game = LiveGame()
        mediaLock.unlock()
        lead = .wide
        LiveShape.allCases.forEach { _ = makePart($0) }
    }

    private func begin() -> String {
        guard hasSource else { return "Going live works while you play." }
        var going: [(place: LivePlace, address: String)] = []
        var missing = ""
        for p in places where p.on {
            let needs = needs(p)
            if needs.isEmpty, let address = addressOf(p) {
                going.append((p, address))
            } else if missing.isEmpty {
                missing = LivePlaces.cannot(p, needs: needs)
            }
        }
        if going.isEmpty { return missing.isEmpty ? LivePlaces.noneOn : missing }
        installCallbacks()
        applyMix()
        let ca = Bundle.main.path(forResource: "psn-certificates", ofType: "pem")
        var error = [CChar](repeating: 0, count: 256)
        let pictures = LiveShape.allCases.map { quality($0) }.map {
            ct_live_picture(width: Int32($0.width), height: Int32($0.height), fps: Int32($0.fps), video_kbps: Int32($0.kbps))
        }
        // The core copies what it is told
        let words = going.map { (id: strdup($0.place.id), url: strdup($0.address)) }
        defer { words.forEach { free($0.id); free($0.url) } }
        let list = zip(going, words).map { ct_live_place(id: $1.id, url: $1.url, shape: Int32($0.place.shape.rawValue)) }
        guard ct_live_start(pictures, Int32(LivePlaces.audioKbps), ca, list, list.count, &error, error.count) != 0 else {
            let reason = String(cString: error)
            return reason.isEmpty ? "The last stream is still ending. Try again in a moment." : reason
        }
        stopping = false
        ct_live_set_encoder("VideoToolbox")
        let why = makePictures()
        if stage == nil {
            ct_live_stop()
            teardown()
            return why
        }
        attachFeed()
        toldLive = false
        state = "connecting"
        stats = [:]
        placesNow = [:]
        poll()
        pollTimer?.invalidate()
        pollTimer = Timer.scheduledTimer(withTimeInterval: 0.5, repeats: true) { [weak self] _ in self?.poll() }
        return ""
    }

    private func quality(_ shape: LiveShape) -> LiveQuality {
        shape == .upright ? LivePlaces.quality(shape, LiveSettings.string("live/upright_quality"), kbps: LiveSettings.int("live/upright_kbps"))
            : LivePlaces.quality(shape, LiveSettings.string("live/quality"), kbps: LiveSettings.int("live/video_kbps"))
    }

    // ---- its pictures: each made when the first place that takes it joins, ended when the last one leaves

    /// The game's decoder and the pictures the places take; what went wrong with the first one if none could be made.
    private func makePictures() -> String {
        mediaLock.lock()
        game = LiveGame()
        noAac = false
        mediaLock.unlock()
        covers = false
        var why = ""
        for shape in LiveShape.allCases where ct_live_uses(Int32(shape.rawValue)) != 0 {
            if stage == nil { lead = shape }
            let reason = makePart(shape)
            if why.isEmpty { why = reason }
        }
        ct_live_want_game_keyframe()
        return why
    }

    /// One picture with its page; "" or why this device cannot make it, which its places say then.
    private func makePart(_ shape: LiveShape) -> String {
        guard let game else { return "" }
        let picture = LivePicture(shape, quality(shape), game: game) { [weak self] in self?.died($0) }
        if let reason = picture.start() { return refuse(shape, reason) }
        let leads = shape == lead
        let page = LivePage(.stage, shape: shape, follows: !leads)
        let part = Part(picture: picture, page: page)
        page.onMessage = { [weak self, weak part] m in if let part { self?.stageMessage(part, m) } }
        page.pixels = CGSize(width: picture.width, height: picture.height)
        picture.stage = part.board
        picture.covered = covers
        mediaLock.lock()
        parts[shape] = part
        mediaLock.unlock()
        if leads { stage = page }
        listStages()
        return ""
    }

    /// This device cannot make this picture: its places say why, the other picture's go on.
    @discardableResult
    private func refuse(_ shape: LiveShape, _ reason: String) -> String {
        let why = parts[shape.other]?.picture.awake == true ? "This device's video encoder cannot make a second picture." : reason
        NSLog("live: no \(shape == .upright ? "upright" : "wide") picture: \(why)")
        ct_live_no_picture(Int32(shape.rawValue), why)
        return why
    }

    /// An encoder stopped by itself: once more, and if that does not hold, its places say so.
    private func died(_ picture: LivePicture) {
        guard let part = parts[picture.shape], part.picture === picture else { return }
        let again = part.died.map { Date().timeIntervalSince($0) > 30 } ?? true
        part.died = Date()
        if let why = again ? picture.wake() : LivePicture.noEncoder { refuse(picture.shape, why) }
        showBoards()
    }

    /// The pictures the places take now (places join, leave and give up at any time). The leading page stays while the
    /// other picture goes on, its encoder at rest: it makes the scenes, the alerts and their sounds for both.
    private func syncPictures() {
        guard game != nil else { return }
        for shape in [lead, lead.other] {
            let used = ct_live_uses(Int32(shape.rawValue)) != 0
            if let part = parts[shape] {
                if used {
                    if !part.picture.awake, let why = part.picture.wake() { refuse(shape, why) }
                } else if shape != lead {
                    endPart(shape)
                } else if ct_live_uses(Int32(shape.other.rawValue)) != 0 {
                    part.picture.rest()
                }
            } else if used, makePart(shape).isEmpty {
                attachFeed()
            }
        }
        showBoards()
    }

    private func listStages() {
        let now = [lead, lead.other].compactMap { parts[$0] }
        stages = now.map(\.page)
        boards = now.map(\.board)
        showBoards()
    }

    /// The pictures that go out, for the web pages on them: not the leading one's while its encoder is at rest.
    private func showBoards() {
        LiveWebPages.shared.show(parts.filter { $0.value.picture.awake }.mapValues(\.board))
    }

    /// A picture has web pages now, or none any more: over them its alerts are drawn by a page of their own.
    private func alertsApart(_ shape: LiveShape, _ on: Bool) {
        guard let part = parts[shape] else { return }
        if on {
            let page = LivePage(.alerts, shape: shape)
            // From when it can draw them, its picture's own page leaves them out
            page.onMessage = { [weak part] m in if m["type"] as? String == "ready" { part?.page.call("alertsApart", "true") } }
            part.board.alerts = page
        } else if part.board.alerts != nil {
            part.page.call("alertsApart", "false")
            part.board.alerts = nil
        }
    }

    private func endPart(_ shape: LiveShape) {
        mediaLock.lock()
        let part = parts.removeValue(forKey: shape)
        aacs[shape] = nil
        mediaLock.unlock()
        guard let part else { return }
        listStages()
        part.picture.stop()
        part.page.close()
        part.board.alerts = nil
        // Nothing follows any more
        if shape != lead { parts[lead]?.page.call("mirrorWanted", "false") }
        applyWants()
    }

    /// What viewers get of this shape now, for the preview in the stream menu.
    func preview(_ shape: LiveShape, _ done: @escaping (CGImage?) -> Void) {
        if let picture = parts[shape]?.picture { picture.preview(done) } else { done(nil) }
    }

    /// The game alone as the stream has it, small (LiveGame.still); nil where the next one takes its place.
    func gameStill(_ done: @escaping (Data?) -> Void) {
        if let game { game.still(done) } else { done(nil) }
    }

    func stop() {
        stopping = true
        ct_live_stop()
        teardown()
        poll()
    }

    /// Ends what this side runs for the stream (the pictures, their pages, the sounds) and tells the session.
    private func teardown() {
        stillTimer?.invalidate()
        stillTimer = nil
        mediaLock.lock()
        let ending = parts.values, decoder = game
        parts = [:]
        aacs = [:]
        game = nil
        mediaLock.unlock()
        listStages()
        ending.forEach {
            $0.picture.stop()
            $0.page.close()
            $0.board.alerts = nil
        }
        LiveWebPages.shared.scene(up: false)
        decoder?.stop()
        LiveSound.shared.stop()
        LiveVoice.shared.stop()
        stage = nil
        AppCompanion.shared.livePageGone()
        applyWants()
        sceneShown = "game"
        sceneChosen = "game"
        alerts = [:]
        clearViewer()
        attachFeed()
        toldLive = false
        chatRead = false
        chatLogin = ""
        closeChat()
        applyFlags()
    }

    /// The numbers.
    private func poll() {
        let size = ct_live_stats_json(nil, 0)
        var buf = [CChar](repeating: 0, count: Int(size) + 256)
        ct_live_stats_json(&buf, buf.count)
        guard let data = String(cString: buf).data(using: .utf8),
              let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any] else { return }
        let now = o["state"] as? String ?? "off"
        let over = now == "off" || now == "failed"
        stats = o
        if now != state { state = now }
        placesNow = placesOf(o, over: over)
        if over {
            pollTimer?.invalidate()
            pollTimer = nil
            stopping = false
            // It gave up by itself: the others should not see us as live any more
            if stage != nil || toldLive { teardown() }
        } else if now == "live" && !toldLive && !stopping {
            // On air: now everybody sees it (and keeps seeing it while a lost connection is made again)
            toldLive = true
            applyFlags()
        }
        if !over && !stopping { syncPictures() }
        sendStatus()
    }

    private func placesOf(_ o: [String: Any], over: Bool) -> [String: LivePlaceNow] {
        var out: [String: LivePlaceNow] = [:]
        for (id, value) in o["places"] as? [String: Any] ?? [:] {
            guard let p = value as? [String: Any] else { continue }
            func n(_ k: String) -> Int { (p[k] as? NSNumber)?.intValue ?? 0 }
            out[id] = LivePlaceNow(state: p["state"] as? String ?? "", error: p["error"] as? String ?? "", kbps: n("kbps"), seconds: n("seconds"),
                                   dropped: n("dropped"), reconnects: n("reconnects"))
        }
        // Switched on, but it cannot join yet: it says what it needs
        if !over {
            for p in places where p.on && out[p.id] == nil { out[p.id] = LivePlaceNow(state: "missing", error: needs(p)) }
        }
        return out
    }

    private func showProblem(_ text: String) {
        problem = text
        problemTimer?.invalidate()
        sendStatus()
        guard !text.isEmpty else { return }
        problemTimer = Timer.scheduledTimer(withTimeInterval: 8, repeats: false) { [weak self] _ in
            self?.problem = ""
            self?.sendStatus()
        }
    }

    // ------------------------------------------------------------------ the core's calls (its threads)

    private func installCallbacks() {
        guard !callbacksSet else { return }
        callbacksSet = true
        var cb = ct_live_callbacks()
        cb.audio = { _, shape, pcm, frames, time in
            guard let pcm, let shape = LiveShape(rawValue: Int(shape)) else { return }
            LiveStream.shared.aac(shape)?.encode(pcm, frames: Int(frames), time: time)
        }
        cb.keyframe = { _, shape in
            guard let shape = LiveShape(rawValue: Int(shape)) else { return }
            LiveStream.shared.withMedia { $1[shape]?.picture.keyframe() }
        }
        cb.video_config = { _, codec, _, _, data, size in
            guard let data, size > 0 else { return }
            let copy = Data(bytes: data, count: size)
            LiveStream.shared.withMedia { game, _ in game?.config(codec: codec, data: copy) }
        }
        cb.video_frame = { _, data, size, key in
            guard let data, size > 0 else { return }
            let copy = Data(bytes: data, count: size)
            LiveStream.shared.withMedia { game, _ in game?.frame(copy, key: key != 0) }
        }
        ct_live_set_callbacks(&cb)
    }

    private func withMedia(_ body: (LiveGame?, [LiveShape: Part]) -> Void) {
        mediaLock.lock()
        let g = game, p = parts
        mediaLock.unlock()
        body(g, p)
    }

    /// The sound's encoder of a shape: made with its first sound (the core's own thread, one at a time).
    private func aac(_ shape: LiveShape) -> LiveAac? {
        mediaLock.lock()
        let there = aacs[shape], wanted = parts[shape] != nil && !noAac
        mediaLock.unlock()
        guard there == nil, wanted else { return there }
        let made = LiveAac(shape: Int32(shape.rawValue))
        mediaLock.lock()
        if made == nil { noAac = true } else if parts[shape] != nil { aacs[shape] = made }
        mediaLock.unlock()
        if made == nil { ct_live_no_picture(Int32(shape.rawValue), "This device's sound encoder (AAC) could not start.") }
        return made
    }

    // ------------------------------------------------------------------ the stream's pages

    private func stageMessage(_ part: Part, _ m: [String: Any]) {
        guard let type = m["type"] as? String, parts[part.picture.shape] === part else { return }
        switch type {
        case "ready":
            sendStatus()
            sendSession()
            sendView()
            catchUp(part.page)
            // The leading page says what the following one draws, as long as there is one
            if parts[lead.other]?.page.ready == true { parts[lead]?.page.call("mirrorWanted", "true") }
            if part.board.alerts?.ready == true { part.page.call("alertsApart", "true") }
            if part.picture.shape == lead && chatPage != nil { watchChat(true) }
            if part.picture.shape == lead { AppCompanion.shared.livePage() }
        case "alerts-layer":
            part.board.alerts?.call("alertsLayer", liveQuote(m["data"] as? String ?? "{}"), liveScript(m["at"]))
        case "want":
            part.wants = m["inputs"] as? Bool ?? false
            applyWants()
        case "upright-game":
            // Where the game goes in the upright picture
            guard part.picture.shape == .upright else { return }
            func n(_ k: String, _ or: Double) -> Float { Float((m[k] as? NSNumber)?.doubleValue ?? or) }
            part.picture.place = ct_live_game(x: n("x", 0), y: n("y", 0), w: n("w", 1), h: n("h", 1), whole: m["whole"] as? Bool == true ? 1 : 0,
                                              blurred: m["blurred"] as? Bool == true ? 1 : 0, zoom: n("zoom", 1), fx: n("fx", 0.5), fy: n("fy", 0.5))
        default:
            if part.picture.shape == lead { leaderMessage(type, m) }
        }
    }

    /// What only the leading page says: it makes things happen, in both pictures.
    private func leaderMessage(_ type: String, _ m: [String: Any]) {
        switch type {
        case "mirror":
            // For the page that follows, as it is
            parts[lead.other]?.page.call("mirror", liveQuote(m["kind"] as? String ?? ""), liveScript(m["data"]))
        case "scene":
            sceneShown = m["id"] as? String ?? "game"
            sceneChosen = m["chosen"] as? String ?? sceneShown
            covers = m["covers"] as? Bool ?? false
            parts.values.forEach { $0.picture.covered = covers }
            LiveWebPages.shared.scene(up: sceneShown != "game")
            wantStills(m["wantsGamePicture"] as? Bool ?? false)
        case "alerts":
            alerts = m
        case "sound":
            let on = m["on"] as? String
            LiveSound.shared.play(src: m["src"] as? String ?? "", volume: (m["volume"] as? NSNumber)?.doubleValue ?? 100,
                                  stream: m["stream"] as? Bool ?? true, here: m["here"] as? Bool ?? false, on: on == "wide" ? 1 : on == "upright" ? 2 : 3)
        case "music":
            LiveSound.shared.music(src: m["src"] as? [String] ?? [], fallback: m["fallback"] as? String,
                                   shuffle: m["shuffle"] as? Bool ?? false, volume: (m["volume"] as? NSNumber)?.doubleValue ?? 100)
        case "viewer":
            press(m)
        case "twitch-live":
            let login = (m["login"] as? String ?? "").lowercased()
            let ok = login.count >= 3 && login.count <= 25 && login.allSatisfy { $0.isASCII && ($0.isLetter || $0.isNumber || $0 == "_") }
            twitchLogin = ok ? login : ""
            applyFlags()
        // The merged chat: whether one is read, a viewer's "!join CODE", and all of it while it is open here
        case "queue-chat":
            chatRead = m["reads"] as? Bool ?? false
            chatLogin = (m["twitch"] as? String ?? "").lowercased()
            applyFlags()
        case "queue-join":
            let json = liveJson(m)
            guest?.withLiveHandle { ct_session_queue_join($0, json) }
            host?.withLiveHandle { ct_host_queue_join($0, json) }
        case "companion": AppCompanion.shared.fromLive(m)
        case "companion-done": AppCompanion.shared.done((m["press"] as? NSNumber)?.uint64Value ?? 0, m["error"] as? String ?? "")
        case "chat": chatPage?.call("chatNow", liveJson(m))
        case "chat-sent": chatPage?.call("chatSent", liveQuote(m["problem"] as? String ?? ""))
        // The voice reads a message out loud, or leaves off ("")
        case "voice":
            LiveVoice.shared.say(m["text"] as? String ?? "", volume: (m["volume"] as? NSNumber)?.doubleValue ?? 80, stream: m["stream"] as? Bool ?? true) { [weak self] problem in
                self?.stage?.call("voiceDone", liveQuote(problem))
            }
        default:
            break
        }
    }

    /// From the settings page: the messages that are not its own.
    private func settingsMessage(_ m: [String: Any]) {
        switch m["type"] as? String ?? "" {
        case "ready":
            sendStatus()
            LiveWebPages.shared.look(false) // it says when it shows them (again)
        case "sources-look": LiveWebPages.shared.look(m["on"] as? Bool ?? false)
        case "source-reload": LiveWebPages.shared.reload(m["id"] as? String ?? "")
        case "place-retry": retry(m["id"] as? String ?? "")
        case "paste":
            let id = m["id"] as? String ?? "", kind = m["kind"] as? String ?? ""
            if kind == "source" {
                // A web page's address: the settings judge it
                let text = String((UIPasteboard.general.string ?? "").prefix(4000))
                settingsPage?.call("pasted", liveQuote(id), "\"source\"", "\"\"", liveQuote(text))
                return
            }
            settingsPage?.call("pasted", liveQuote(id), liveQuote(kind), liveQuote(paste(id, kind)))
        case "golive": start()
        case "stoplive": stop()
        case "close": closeSettings()
        case "chat-open":
            // Settings give way to it, the app's own too
            closeSettings()
            model?.settingsOpen = false
            openChat()
        case "alert-test": stage?.call("alertTest", liveQuote(m["kind"] as? String ?? "follow"))
        case "sound":
            LiveSound.shared.play(src: m["src"] as? String ?? "", volume: (m["volume"] as? NSNumber)?.doubleValue ?? 100,
                                  stream: (m["stream"] as? Bool ?? false) && live, here: m["here"] as? Bool ?? true)
        case "viewer": press(m)
        default: break
        }
    }

    /// Over everything, at one of its pages (its hash).
    func openSettings(_ hash: String = "") {
        guard settingsPage == nil else { return }
        let page = LivePage(.settings, hash: hash)
        page.onMessage = { [weak self] m in self?.settingsMessage(m) }
        settingsPage = page
    }

    // ---- the viewers' chat beside the game (docs/live-streaming.md, "One chat for every platform")

    /// Opens it at the right of the game (under its picture, held upright); only while the stream's page is there.
    func openChat() {
        guard chatPage == nil, stage != nil else { return }
        let page = LivePage(.chat)
        page.onMessage = { [weak self] m in self?.chatMessage(m) }
        chatPage = page
    }

    func closeChat() {
        guard let page = chatPage else { return }
        chatPage = nil
        chatTyping = false
        watchChat(false)
        page.close()
    }

    /// The stream's page tells every message only while somebody looks.
    private func watchChat(_ on: Bool) { stage?.call("chatDo", liveJson(["do": "watch", "on": on])) }

    private func chatMessage(_ m: [String: Any]) {
        switch m["type"] as? String ?? "" {
        case "ready": watchChat(true)
        case "chat-do": stage?.call("chatDo", liveJson(m))
        case "chat-typing": chatTyping = m["on"] as? Bool ?? false
        case "chat-settings":
            if let page = settingsPage { page.js("location.hash='#chat'") } else { openSettings("chat") }
        case "copy": UIPasteboard.general.string = m["text"] as? String ?? ""
        case "close": closeChat()
        default: break
        }
    }

    func closeSettings() {
        LiveWebPages.shared.look(false)
        settingsPage?.close()
        settingsPage = nil
        settingsEmbedded = false
    }

    /// The settings page is one of Settings' pages (SettingsWeb.swift), not laid over everything.
    @Published private(set) var settingsEmbedded = false

    /// The settings page as a page of the app's Settings (Live streaming, Stream scenes, Browser sources, Twitch, Chat,
    /// Alerts, Viewer actions, Twitch elements): one for all eight, its hash says which. One laid over everything gives way to it.
    func embeddedSettings(hash: String) -> LivePage {
        if let page = settingsPage, settingsEmbedded { return page }
        closeSettings()
        let page = LivePage(.settings, inSettings: true, hash: hash)
        page.onMessage = { [weak self] m in self?.settingsMessage(m) }
        settingsPage = page
        settingsEmbedded = true
        return page
    }

    /// The companion beside this device (AppCompanion.swift, web/js/live/companion.js): only while the stream's page is there.
    func companion(_ m: [String: Any]) { stage?.call("companion", liveJson(m)) }

    /// The session's menu: a scene, the countdown, the alerts.
    func showScene(_ id: String) { stage?.call("scene", liveQuote(id)) }
    func restartCountdown() { stage?.call("restartCountdown") }
    /// The lobby's layout: "grid" or "talker" (who talks big).
    func lobbyLayout(_ layout: String) { stage?.call("lobby", liveQuote(layout), "-1") }
    func alertCommand(_ command: String) { stage?.call("alerts", liveQuote(command)) }
    func testAlert() { stage?.call("alertTest", liveQuote("follow")) }

    private func sendStatus() {
        var s = stats
        s["state"] = state
        s["inSession"] = hasSource
        s["keyStore"] = LiveSettings.keyStore
        // What is missing for going live (Go live on the settings page), for a moment
        s["problem"] = problem
        s["where"] = LivePlaces.whereTo(places)
        s["places"] = live ? placesNow.mapValues { ["state": $0.state, "error": $0.error, "kbps": $0.kbps, "seconds": $0.seconds, "dropped": $0.dropped,
                                                    "reconnects": $0.reconnects] as [String: Any] } : [:]
        // Stream URLs are hidden on the settings page while they are not being typed
        s["streamerMode"] = Streamer.shared.on
        let json = liveJson(s)
        stages.forEach { $0.call("status", json, queue: false) }
        settingsPage?.call("status", json, queue: false)
    }

    private func sendView() {
        let json = liveJson(["width": Double(viewSize.width), "height": Double(viewSize.height)])
        stages.forEach { $0.call("view", json) }
    }

    /// What the scenes say about the session.
    private func sendSession() {
        guard !stages.isEmpty else { return }
        let me = model?.name.isEmpty == false ? model!.name : "Player"
        var o: [String: Any] = ["startedAt": startedAt.timeIntervalSince1970 * 1000, "ownName": me, "reconnecting": false]
        if let s = guest {
            o["kind"] = "guest"
            o["game"] = ""
            o["hostName"] = s.room?.hostName ?? ""
            o["justTalk"] = talkOnly
            if case .ended(let reason) = s.phase { o["reconnecting"] = reason == Int32(CT_END_HOST_RECONNECTING) }
            if s.phase == .connecting || s.phase == .stillLooking { o["reconnecting"] = true }
            // The host lets us run its viewer queue: its card on our stream ("Play with" us, the host's link), as the host's room.queue
            o["room"] = s.runsQueue ? ["queue": s.queueState] as [String: Any] : [String: Any]()
        } else if let c = console {
            o["game"] = model?.playingSeen?.running ?? ""
            o["kind"] = host != nil ? "host" : (c.isComputer ? "gc" : "console")
            o["hostName"] = me
            o["justTalk"] = false
            if c.state == .connecting { o["reconnecting"] = true }
            if let h = host {
                let max = (model?.settings.relaySetup.mode ?? 0) != 0 ? 16 : 8
                // The viewer queue as the host's state has it (web/js/live/scenes.js reads room.queue)
                o["room"] = ["title": "", "public": h.isPublic, "browsers": !h.web.isEmpty, "freePlaces": Swift.max(0, max - h.players.count),
                             "maxPlayers": max, "link": "", "webPage": h.web, "queue": h.queueState] as [String: Any]
            } else {
                o["room"] = [String: Any]()
            }
        } else {
            return
        }
        let json = liveJson(o)
        stages.forEach { $0.call("session", json) }
    }

    /// One's own console or game computer: only this player, for the display and the scenes.
    private func ownState() -> String {
        let me = model?.name.isEmpty == false ? model!.name : "Player"
        return liveJson(["you": 0, "mode": "together", "players": [["slot": 0, "name": me, "host": true, "canControl": true,
                                                                   "inControl": true, "controller": 0, "battery": 255, "player": 1,
                                                                   "media": 0, "avatar": ""] as [String: Any]]])
    }

    private var chatSeen = 0
    private func newChat(_ list: [ChatLine]) {
        guard let stage else { chatSeen = list.last?.seq ?? chatSeen; return }
        for line in list where line.seq > chatSeen && !line.history {
            stage.call("chat", liveJson(["slot": line.slot, "name": line.name, "text": line.text, "own": line.own]))
        }
        chatSeen = max(chatSeen, list.last?.seq ?? 0)
    }

    /// A still of the game every few seconds while a scene shows it (Be right back, Play with us, the lobby).
    private func wantStills(_ on: Bool) {
        stillTimer?.invalidate()
        stillTimer = nil
        guard on else { return }
        let take = { [weak self] in
            self?.game?.still { jpeg in
                guard let jpeg else { return }
                let picture = liveQuote(jpeg.base64EncodedString())
                DispatchQueue.main.async { self?.stages.forEach { $0.call("gamePicture", picture) } }
            }
        }
        take()
        stillTimer = Timer.scheduledTimer(withTimeInterval: 5, repeats: true) { _ in take() }
    }

    // ------------------------------------------------------------------ viewer actions

    private func press(_ m: [String: Any]) {
        func n(_ k: String) -> Int { (m[k] as? NSNumber)?.intValue ?? 0 }
        var p = PadState()
        p.buttons = UInt32(truncatingIfNeeded: n("buttons"))
        p.l2 = UInt8(clamping: n("l2"))
        p.r2 = UInt8(clamping: n("r2"))
        p.lx = Int16(clamping: n("lx"))
        p.ly = Int16(clamping: n("ly"))
        p.rx = Int16(clamping: n("rx"))
        p.ry = Int16(clamping: n("ry"))
        let ms = n("ms")
        viewerGen += 1
        let gen = viewerGen
        viewer = ms > 0 ? p : PadState()
        model?.sendPad()
        guard ms > 0 else { return }
        DispatchQueue.main.asyncAfter(deadline: .now() + .milliseconds(min(ms, 10000))) { [weak self] in
            guard let self, self.viewerGen == gen else { return }
            self.clearViewer()
        }
    }

    private func clearViewer() {
        viewerGen += 1
        guard viewer != PadState() else { return }
        viewer = PadState()
        model?.sendPad()
    }

    // ------------------------------------------------------------------ the display's feed for the stream's pages

    fileprivate func feedState(_ json: String) {
        if let data = json.data(using: .utf8), let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any] {
            let talk = o["talkOnly"] as? Bool ?? false
            if talk != talkOnly { DispatchQueue.main.async { self.talkOnly = talk; self.sendSession() } }
        }
        toStages.state(json)
    }
}

/// A session's display feed as calls into the stream's pages (web/js/live/bridge.js).
private final class PageFeed: DisplayFeed {
    private let lock = NSLock()
    private var pages: [LivePage]
    init(_ pages: [LivePage] = []) { self.pages = pages }

    func show(_ pages: [LivePage]) {
        lock.lock()
        self.pages = pages
        lock.unlock()
    }

    func state(_ json: String) { each("state", liveQuote(json)) }
    func inputs(_ json: String) { each("inputs", json, queue: false) }
    func blob(_ hash: String, _ data: Data, skin: Bool) { each("blob", liveQuote(hash), liveQuote(data.base64EncodedString()), skin ? "true" : "false") }
    func cam(_ slot: Int, _ jpeg: Data) { each("cam", String(slot), liveQuote(jpeg.base64EncodedString()), queue: false) }
    // Everybody's emotes fly in the stream; a controller's wheel and the pack chosen are this screen's alone
    func emote(_ json: String) { if !json.contains("\"wheel\"") && !json.contains("\"chosen\"") { each("emote", json, queue: false) } }

    private func each(_ name: String, _ args: String..., queue: Bool = true) {
        lock.lock()
        let pages = self.pages
        lock.unlock()
        guard !pages.isEmpty else { return }
        let code = "ctLive.\(name)(\(args.joined(separator: ",")))"
        pages.forEach { $0.js(code, queue: queue) }
    }
}

/// The session's display feed to the display on screen and the stream's pages alike.
private final class LiveFan: DisplayFeed {
    weak var hud: HudWeb?
    weak var stream: LiveStream?
    func state(_ json: String) { hud?.state(json); stream?.feedState(json) }
    func inputs(_ json: String) { hud?.inputs(json); stream?.toStages.inputs(json) }
    func blob(_ hash: String, _ data: Data, skin: Bool) { hud?.blob(hash, data, skin: skin); stream?.toStages.blob(hash, data, skin: skin) }
    func cam(_ slot: Int, _ jpeg: Data) { hud?.cam(slot, jpeg); stream?.toStages.cam(slot, jpeg) }
    func emote(_ json: String) { hud?.emote(json); stream?.toStages.emote(json) }
}
