// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Going live, as the desktop's LiveController does it (gui/src/livecontroller.cpp,
// docs/live-streaming.md): the settings and the key, Go live and Stop live, the numbers every half a
// second, and telling the session: the others see LIVE next to this player's name once the stream
// is on air, and whether this player asks to be left out of their streams. One stream for the whole
// app; it follows whatever plays (a friend's session, one's own console or game computer, hosting it)
// and goes on with a session that takes a lost one's place, as the desktop's does.
//
// The core mixes the sound and sends (ctlive.h); LivePicture draws and encodes the picture; the
// stream's page (live.html, LiveWeb.swift) draws the display, the scenes, the alerts and the Twitch
// elements; LiveSound plays the alerts' sounds and the scenes' music into the mix.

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
    /// The stream's page, while live.
    @Published private(set) var stage: LivePage?
    /// A Just talk session (no game shared): "The game" is the plain view.
    @Published private(set) var talkOnly = false

    var live: Bool { state == "connecting" || state == "live" || state == "reconnecting" }

    /// The scenes as the desktop lists them (web/js/live/scenes.js SCENES).
    static let scenes: [(id: String, name: String)] = [
        ("game", "The game"), ("starting", "Starting soon"), ("lobby", "Lobby"), ("brb", "Be right back"),
        ("play", "Play with us"), ("difficulties", "Technical difficulties"), ("ending", "Thanks for watching"),
    ]

    /// Twitch's own choice of the nearest ingest server, over TLS (as the desktop's kTwitchServer).
    private static let twitchServer = "rtmps://ingest.global-contribute.live-video.net/app"
    private static let qualities: [String: (w: Int, h: Int, fps: Int, kbps: Int)] = [
        "720p30": (1280, 720, 30, 3000), "720p60": (1280, 720, 60, 4500),
        "1080p30": (1920, 1080, 30, 4500), "1080p60": (1920, 1080, 60, 6000),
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

    // ---- the stream (main thread; the core's threads read `media` under its lock)
    private let mediaLock = NSLock()
    private var picture: LivePicture?
    private var aac: LiveAac?
    private var pollTimer: Timer?
    private var stillTimer: Timer?
    private var problemTimer: Timer?
    private var toldLive = false
    /// Stop was asked for: the engine may say "live" a moment longer, which is not told any more.
    private var stopping = false
    private var callbacksSet = false
    private var twitchLogin = ""
    private var hudWants = false
    private var stageWants = false
    /// The size of the display on the device's screen (points), for the stream's display.
    var viewSize = CGSize(width: 1280, height: 720) {
        didSet { if oldValue != viewSize { sendView() } }
    }

    /// A viewer action held on top of the player's controller (AppModel.sendPad).
    private(set) var viewer = PadState()
    private var viewerGen = 0

    private let fan = LiveFan()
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
                    self?.stage?.call("talking", "[\(slots.map(String.init).joined(separator: ","))]")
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
        if guest == nil { stage?.call("state", liveQuote(hostStateJson)) }
    }

    private var hasSource: Bool { guest != nil || console != nil }

    private func sourceChanged() {
        endTimer?.invalidate()
        endTimer = nil
        attachFeed()
        applyFlags()
        applyMix()
        sendSession()
        sendStatus()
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
            if self.stage != nil {
                self.fan.hud = self.model?.hud
                self.fan.stage = self
                s.attach(self.fan)
            } else {
                s.attach(self.model?.hud)
            }
        }
    }

    func hudChanged() { attachFeed() }

    private func applyWants() {
        guest?.wantInputs(hudWants || (stage != nil && stageWants))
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

    private func begin() -> String {
        guard hasSource else { return "Going live works while you play." }
        let custom = LiveSettings.string("live/service") == "custom"
        var base = custom ? LiveSettings.string("live/server").trimmingCharacters(in: .whitespacesAndNewlines) : LiveStream.twitchServer
        while base.hasSuffix("/") { base.removeLast() }
        if custom && !base.hasPrefix("rtmp://") && !base.hasPrefix("rtmps://") {
            return "Add the address of your streaming service (rtmp:// or rtmps://) under Settings → Live streaming."
        }
        let key = LiveSettings.secret(custom ? "stream-key-custom" : "stream-key-twitch")
        if !custom && key.isEmpty { return "Add your Twitch stream key under Settings → Live streaming." }
        let q = LiveStream.qualities[LiveSettings.string("live/quality")] ?? LiveStream.qualities["720p30"]!
        let chosen = LiveSettings.int("live/video_kbps")
        let kbps = chosen > 0 ? min(max(chosen, 500), 20000) : q.kbps
        installCallbacks()
        applyMix()
        let url = key.isEmpty ? base : base + "/" + key
        let ca = Bundle.main.path(forResource: "psn-certificates", ofType: "pem")
        var error = [CChar](repeating: 0, count: 256)
        guard ct_live_start(url, ca, Int32(q.w), Int32(q.h), Int32(q.fps), Int32(kbps), 160, &error, error.count) != 0 else {
            let reason = String(cString: error)
            return reason.isEmpty ? "The last stream is still ending. Try again in a moment." : reason
        }
        stopping = false
        ct_live_set_encoder("VideoToolbox")
        let p = LivePicture(width: q.w, height: q.h, fps: q.fps, kbps: kbps)
        let page = LivePage(.stage)
        page.onMessage = { [weak self] m in self?.stageMessage(m) }
        p.stage = page.view
        mediaLock.lock()
        picture = p
        aac = LiveAac()
        mediaLock.unlock()
        stage = page
        p.start()
        attachFeed()
        toldLive = false
        state = "connecting"
        stats = [:]
        sendStatus()
        pollTimer?.invalidate()
        pollTimer = Timer.scheduledTimer(withTimeInterval: 0.5, repeats: true) { [weak self] _ in self?.poll() }
        return ""
    }

    func stop() {
        stopping = true
        ct_live_stop()
        teardown()
        poll()
    }

    /// Ends what this side runs for the stream (the picture, its page, the sounds) and tells the session.
    private func teardown() {
        stillTimer?.invalidate()
        stillTimer = nil
        mediaLock.lock()
        let p = picture
        picture = nil
        aac = nil
        mediaLock.unlock()
        p?.stop()
        LiveSound.shared.stop()
        stage?.close()
        stage = nil
        stageWants = false
        applyWants()
        sceneShown = "game"
        sceneChosen = "game"
        alerts = [:]
        clearViewer()
        attachFeed()
        if toldLive {
            toldLive = false
        }
        applyFlags()
    }

    private func poll() {
        var buf = [CChar](repeating: 0, count: 2048)
        ct_live_stats_json(&buf, buf.count)
        guard let data = String(cString: buf).data(using: .utf8),
              let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any] else { return }
        let now = o["state"] as? String ?? "off"
        stats = o
        if now != state { state = now }
        if now == "off" || now == "failed" {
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
        sendStatus()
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
        cb.audio = { _, pcm, frames, time in
            guard let pcm else { return }
            LiveStream.shared.withMedia { _, aac in aac?.encode(pcm, frames: Int(frames), time: time) }
        }
        cb.keyframe = { _ in
            LiveStream.shared.withMedia { p, _ in p?.keyframe() }
        }
        cb.video_config = { _, codec, _, _, data, size in
            guard let data, size > 0 else { return }
            let copy = Data(bytes: data, count: size)
            LiveStream.shared.withMedia { p, _ in p?.gameConfig(codec: codec, data: copy) }
        }
        cb.video_frame = { _, data, size, key in
            guard let data, size > 0 else { return }
            let copy = Data(bytes: data, count: size)
            LiveStream.shared.withMedia { p, _ in p?.gameFrame(copy, key: key != 0) }
        }
        ct_live_set_callbacks(&cb)
    }

    private func withMedia(_ body: (LivePicture?, LiveAac?) -> Void) {
        mediaLock.lock()
        let p = picture, a = aac
        mediaLock.unlock()
        body(p, a)
    }

    // ------------------------------------------------------------------ the stream's page

    private func stageMessage(_ m: [String: Any]) {
        guard let type = m["type"] as? String else { return }
        switch type {
        case "ready":
            sendStatus()
            sendSession()
            sendView()
            if guest == nil {
                stage?.call("state", liveQuote(host != nil && !hostStateJson.isEmpty ? hostStateJson : ownState()))
            }
            attachFeed()
        case "want":
            stageWants = m["inputs"] as? Bool ?? false
            applyWants()
        case "scene":
            sceneShown = m["id"] as? String ?? "game"
            sceneChosen = m["chosen"] as? String ?? sceneShown
            mediaLock.lock()
            picture?.covered = m["covers"] as? Bool ?? false
            mediaLock.unlock()
            wantStills(m["wantsGamePicture"] as? Bool ?? false)
        case "alerts":
            alerts = m
        case "sound":
            LiveSound.shared.play(src: m["src"] as? String ?? "", volume: (m["volume"] as? NSNumber)?.doubleValue ?? 100,
                                  stream: m["stream"] as? Bool ?? true, here: m["here"] as? Bool ?? false)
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
        default:
            break
        }
    }

    /// From the settings page: the messages that are not its own.
    private func settingsMessage(_ m: [String: Any]) {
        switch m["type"] as? String ?? "" {
        case "ready": sendStatus()
        case "golive": start()
        case "stoplive": stop()
        case "close": closeSettings()
        case "alert-test": stage?.call("alertTest", liveQuote(m["kind"] as? String ?? "follow"))
        case "sound":
            LiveSound.shared.play(src: m["src"] as? String ?? "", volume: (m["volume"] as? NSNumber)?.doubleValue ?? 100,
                                  stream: (m["stream"] as? Bool ?? false) && live, here: m["here"] as? Bool ?? true)
        case "viewer": press(m)
        default: break
        }
    }

    func openSettings() {
        guard settingsPage == nil else { return }
        let page = LivePage(.settings)
        page.onMessage = { [weak self] m in self?.settingsMessage(m) }
        settingsPage = page
    }

    func closeSettings() {
        settingsPage?.close()
        settingsPage = nil
        settingsEmbedded = false
    }

    /// The settings page is one of Settings' pages (SettingsWeb.swift), not laid over everything.
    @Published private(set) var settingsEmbedded = false

    /// The settings page as a page of the app's Settings (Live streaming, Stream scenes, Twitch, Alerts, Viewer
    /// actions, Twitch elements): one for all six, its hash says which. One laid over everything gives way to it.
    func embeddedSettings(hash: String) -> LivePage {
        if let page = settingsPage, settingsEmbedded { return page }
        closeSettings()
        let page = LivePage(.settings, inSettings: true, hash: hash)
        page.onMessage = { [weak self] m in self?.settingsMessage(m) }
        settingsPage = page
        settingsEmbedded = true
        return page
    }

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
        let json = liveJson(s)
        stage?.call("status", json, queue: false)
        settingsPage?.call("status", json, queue: false)
    }

    private func sendView() {
        stage?.call("view", liveJson(["width": Double(viewSize.width), "height": Double(viewSize.height)]))
    }

    /// What the scenes say about the session.
    private func sendSession() {
        guard let stage else { return }
        let me = model?.name.isEmpty == false ? model!.name : "Player"
        var o: [String: Any] = ["startedAt": startedAt.timeIntervalSince1970 * 1000, "ownName": me, "reconnecting": false]
        if let s = guest {
            o["kind"] = "guest"
            o["game"] = ""
            o["hostName"] = s.room?.hostName ?? ""
            o["justTalk"] = talkOnly
            if case .ended(let reason) = s.phase { o["reconnecting"] = reason == Int32(CT_END_HOST_RECONNECTING) }
            if s.phase == .connecting { o["reconnecting"] = true }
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
        stage.call("session", liveJson(o))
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
            self?.withMedia { p, _ in
                p?.still { jpeg in
                    guard let jpeg else { return }
                    LiveStream.shared.stage?.call("gamePicture", liveQuote(jpeg.base64EncodedString()))
                }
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

    // ------------------------------------------------------------------ the display's feed for the stream's page

    fileprivate func feedState(_ json: String) {
        if let data = json.data(using: .utf8), let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any] {
            let talk = o["talkOnly"] as? Bool ?? false
            if talk != talkOnly { DispatchQueue.main.async { self.talkOnly = talk; self.sendSession() } }
        }
        stage?.call("state", liveQuote(json))
    }
    fileprivate func feedInputs(_ json: String) { stage?.call("inputs", json, queue: false) }
    fileprivate func feedBlob(_ hash: String, _ data: Data, skin: Bool) {
        stage?.call("blob", liveQuote(hash), liveQuote(data.base64EncodedString()), skin ? "true" : "false")
    }
    fileprivate func feedCam(_ slot: Int, _ jpeg: Data) {
        stage?.call("cam", String(slot), liveQuote(jpeg.base64EncodedString()), queue: false)
    }
}

/// The session's display feed to the display on screen and the stream's page alike.
private final class LiveFan: DisplayFeed {
    weak var hud: HudWeb?
    weak var stage: LiveStream?
    func state(_ json: String) { hud?.state(json); stage?.feedState(json) }
    func inputs(_ json: String) { hud?.inputs(json); stage?.feedInputs(json) }
    func blob(_ hash: String, _ data: Data, skin: Bool) { hud?.blob(hash, data, skin: skin); stage?.feedBlob(hash, data, skin: skin) }
    func cam(_ slot: Int, _ jpeg: Data) { hud?.cam(slot, jpeg); stage?.feedCam(slot, jpeg) }
}
