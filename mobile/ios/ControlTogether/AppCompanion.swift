// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The companion (docs/companion.md): a phone, a tablet or a browser window beside this device that shows what
// the app does and works its switches, as the desktop's (gui/src/appcompanion.cpp) and Android's (AppCompanion.kt).
// The core has the devices and the connection (ctcompanion.h); the live stream's part comes from the stream's
// page (web/js/live/companion.js), the display's and the emotes' from the display (web/js/companion/display.js),
// the room and the queue from the core's own state. Here is the rest: what plays, the clips, the sounds, the
// music, this device, and the presses. It runs while the app is on the screen or something plays.

import Combine
import CTCore
import SwiftUI
import UIKit

final class AppCompanion: ObservableObject {
    static let shared = AppCompanion()

    /// What the settings page shows (ct_companion_callbacks.state).
    private(set) var stateJson = "{}"
    /// How many are connected.
    @Published private(set) var here = 0

    private static let every: TimeInterval = 0.25
    private static let shotsEvery: TimeInterval = 0.35
    private static let roomChatMost = 60
    private static let tracksMost = 300
    private static let sceneEvery: TimeInterval = 4

    private var core: OpaquePointer?
    private weak var model: AppModel?
    private var watches: [AnyCancellable] = []
    private let worker = DispatchQueue(label: "ct.companion", qos: .utility)

    /// The switch in Settings, kept.
    private var wanted = UserDefaults.standard.bool(forKey: "companion_on")
    private var visible = true
    private var running = false

    /// Settings › Companion while it is on the screen: it asks the question itself.
    private weak var page: CompanionWeb?
    /// Who opened the code and waits for a word; `number` stands on its screen; `another`: the question before was about another device, a moment ago.
    private struct Asking: Equatable {
        var peer = "", name = "", kind = "", number = "", another = false
    }
    private var asking: Asking?
    private var askShown: Asking?

    private var seen = Set<String>()
    private var live: [String: Any] = [:]
    private var liveCan: [String] = []
    private var liveMessages: [Any] = []
    private weak var hud: HudWeb?
    private var hudParts: [String: Any] = [:]
    private var hudOwned: [String] = []

    private var tick: Timer?
    private var shots: Timer?
    private var scenes: Timer?
    private var soonAsked = false

    private init() {}

    // MARK: - when it runs

    /// Once, as the app starts (AutomationHook).
    func start(_ model: AppModel) {
        guard self.model == nil else { return }
        self.model = model
        let center = NotificationCenter.default
        watches = [
            center.publisher(for: UIApplication.didEnterBackgroundNotification).sink { [weak self] _ in self?.visible(false) },
            center.publisher(for: UIApplication.willEnterForegroundNotification).sink { [weak self] _ in self?.visible(true) },
            // It runs while something plays, also with the app in the background
            Publishers.CombineLatest4(model.$session.map { $0 != nil }, model.$consoleSession.map { $0 != nil },
                                      model.$hostShare.map { $0 != nil }, model.deviceShare.$host.map { $0 != nil })
                .map { $0 || $1 || $2 || $3 }.removeDuplicates()
                .sink { [weak self] _ in DispatchQueue.main.async { self?.sync() } },
            // Network & invites may be set anew (Settings closed)
            model.$settingsOpen.dropFirst().removeDuplicates().sink { [weak self] open in
                if !open { DispatchQueue.main.async { self?.network() } }
            },
            model.$hud.sink { [weak self] h in DispatchQueue.main.async { self?.setHud(h) } },
        ]
        sync()
    }

    private func visible(_ on: Bool) {
        visible = on
        page?.shown(on)
        sync()
    }

    private var guest: Session? { model?.session }
    private var host: HostShare? { guest != nil ? nil : model?.hostShare ?? model?.deviceShare.host }
    private var console: ConsoleSession? { guest != nil ? nil : model?.consoleSession }
    private var plays: Bool { guest != nil || host != nil || console != nil }

    private func sync() {
        let run = wanted && (visible || plays)
        if run == running && (core != nil || !run) { return }
        running = run
        if core == nil { make() }
        if let core { ct_companion_set_on(core, run ? 1 : 0) }
    }

    private func make() {
        guard core == nil else { return }
        var cb = ct_companion_callbacks()
        cb.http_post = HostNet.post
        cb.state = { _, json in
            guard let json else { return }
            let text = String(cString: json)
            DispatchQueue.main.async { AppCompanion.shared.stateCame(text) }
        }
        cb.keep = { _, kept in
            guard let kept else { return }
            UserDefaults.standard.set(String(cString: kept), forKey: "companion_kept")
        }
        cb.seen = { _, what in
            guard let what else { return }
            let now = Set(String(cString: what).split(separator: " ").map(String.init))
            DispatchQueue.main.async { AppCompanion.shared.seenCame(now) }
        }
        cb.act = { _, press, what, with in
            guard let what, let with else { return }
            let name = String(cString: what)
            let given = (try? JSONSerialization.jsonObject(with: Data(String(cString: with).utf8)) as? [String: Any]) ?? [:]
            DispatchQueue.main.async { AppCompanion.shared.act(press, name, given) }
        }
        cb.log = { _, text in
            if let text { AppLog.info("Companion: " + String(cString: text)) }
        }
        core = ct_companion_new(UserDefaults.standard.string(forKey: "companion_kept") ?? "", 0, &cb)
        network()
    }

    private func network() {
        guard let core, let s = model?.settings else { return }
        ct_companion_network(core, s.meet ? 1 : 0, s.stun, AppOptions.meetServer, AppOptions.pageServer)
    }

    // MARK: - Settings › Companion

    /// The settings page is made, or gone (nil).
    func setPage(_ p: CompanionWeb?) {
        page = p
        if p != nil { make() }
        ask()
    }

    /// A press on the settings page, or on the question over the game.
    func say(_ m: [String: Any]) {
        let was = wanted
        switch m["do"] as? String ?? "" {
        case "on": wanted = m["on"] as? Bool ?? false
        case "pairing": if m["on"] as? Bool ?? false { wanted = true }
        default: break
        }
        if wanted != was {
            UserDefaults.standard.set(wanted, forKey: "companion_on")
            sync()
        }
        if let core { ct_companion_page(core, liveJson(m)) }
    }

    private func stateCame(_ text: String) {
        guard let o = try? JSONSerialization.jsonObject(with: Data(text.utf8)) as? [String: Any] else { return }
        stateJson = text
        page?.state(text)
        asking = (o["asking"] as? [String: Any]).map {
            Asking(peer: $0["peer"] as? String ?? "", name: $0["name"] as? String ?? "", kind: $0["kind"] as? String ?? "",
                   number: $0["number"] as? String ?? "", another: $0["another"] as? Bool ?? false)
        }
        ask()
        let now = (o["here"] as? NSNumber)?.intValue ?? 0
        if (now > 0) != (here > 0) { watch(now > 0) }
        if here != now { here = now }
    }

    /**
     Somebody opened the companion with the code from this screen, and Settings › Companion is not on it any more (that
     page asks itself): may they, and what. The desktop's CompanionAsk.qml in the app's box, over everything.
     */
    private func ask() {
        guard let a = asking, page == nil else {
            hideAsk()
            return
        }
        if askShown == a { return }
        hideAsk()
        askShown = a
        let who = a.kind == "phone" ? "A phone" : a.kind == "tablet" ? "A tablet" : "A computer"
        let allow: (Int) -> Void = { [weak self] rights in self?.say(["do": "allow", "peer": a.peer, "rights": rights]) }
        var spec = DialogSpec(title: "“\(a.name)” wants to be a companion\(a.another ? " too" : "")",
                              text: "\(a.another ? "Another device. " : "")\(who) opened the code from this screen. Does it show the number \(a.number)? Then say what it may do.")
        spec.icon = a.kind == "phone" || a.kind == "tablet" ? a.kind : "monitor"
        spec.kicker = "Companion"
        spec.secondary = "Not at all"
        spec.onSecondary = { allow(0) }
        spec.onDismiss = { allow(0) }
        spec.pieces = AnyView(CompanionAskChoices(allow: allow))
        DialogCenter.shared.show("companion.ask." + a.peer, spec)
    }

    /// Each question is a box of its own: Circle's answer is set as a box appears, for the device it is about.
    private func hideAsk() {
        if let shown = askShown { DialogCenter.shared.hide("companion.ask." + shown.peer) }
        askShown = nil
    }

    private func seenCame(_ now: Set<String>) {
        let emotes = now.contains("emotes") != seen.contains("emotes")
        seen = now
        if emotes { watchHud(here > 0) }
        shots?.invalidate()
        shots = nil
        scenes?.invalidate()
        scenes = nil
        if now.contains("shots") {
            shots = Timer.scheduledTimer(withTimeInterval: Self.shotsEvery, repeats: true) { [weak self] _ in self?.takeShots() }
            takeShots()
        }
        if now.contains("scenes") {
            scenes = Timer.scheduledTimer(withTimeInterval: Self.sceneEvery, repeats: true) { [weak self] _ in self?.takeScene(first: false) }
            takeScene(first: true)
        }
    }

    // MARK: - the two pages that know a part of it

    private func watch(_ on: Bool) {
        tick?.invalidate()
        tick = nil
        LiveStream.shared.companion(["do": "watch", "on": on])
        watchHud(on)
        if on {
            tick = Timer.scheduledTimer(withTimeInterval: Self.every, repeats: true) { [weak self] _ in self?.look() }
            // The new number is there a moment later (stateCame)
            DispatchQueue.main.async { [weak self] in self?.look() }
        } else {
            livePageGone()
        }
    }

    /// The stream's page is there, or there anew.
    func livePage() {
        if here > 0 { LiveStream.shared.companion(["do": "watch", "on": true]) }
    }

    func livePageGone() {
        live = [:]
        liveCan = []
        liveMessages = []
    }

    func fromLive(_ m: [String: Any]) {
        for (name, part) in m["parts"] as? [String: Any] ?? [:] { live[name] = part }
        if let can = m["can"] as? [String] { liveCan = can }
        if let messages = m["messages"] as? [Any] { liveMessages = messages }
        soon()
    }

    private func setHud(_ h: HudWeb?) {
        guard hud !== h else { return }
        hud = h
        hudParts = [:]
        if h != nil && here > 0 { watchHud(true) }
    }

    private var owned: [String] { guest?.emotePacks ?? model?.hostShare?.emotePacks ?? ["free"] }

    private func watchHud(_ on: Bool) {
        hudOwned = owned
        hud?.companion(["do": "watch", "on": on, "pictures": on && seen.contains("emotes"), "owned": hudOwned])
    }

    func fromHud(_ m: [String: Any]) {
        hudParts = m
        soon()
    }

    func picture(_ see: String, _ name: String, _ data: String) {
        if let core { ct_companion_picture(core, see, name, data) }
    }

    func done(_ press: UInt64, _ error: String) {
        if let core { ct_companion_done(core, press, error) }
        soon()
    }

    // MARK: - what is

    /// What a person waits for goes out at once, after everything that follows from the press.
    private func soon() {
        guard !soonAsked else { return }
        soonAsked = true
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.04) { [weak self] in
            guard let self else { return }
            self.soonAsked = false
            if self.here > 0 { self.look() }
        }
    }

    private func look() {
        guard let core, model != nil else { return }
        if hud != nil && hudOwned != owned { watchHud(true) }
        let guest = self.guest, host = self.host, console = self.console
        let chat = live["chat"] as? [String: Any]
        func or(_ value: Any?) -> Any { value ?? NSNull() }
        let parts: [String: Any] = [
            "session": or(session(guest, host, console)),
            "live": or(livePart()),
            "roomchat": or(roomChat(guest, host)),
            "alerts": or(live["alerts"] as? [String: Any]),
            "looks": or(live["looks"] as? [String: Any]),
            "chat": or(chat),
            "overlays": or(overlays()),
            "display": or(hudParts["display"] as? [String: Any]),
            "emotes": or(guest != nil || host != nil ? hudParts["emotes"] as? [Any] : nil),
            "clips": clips(),
            "sound": sound(room: guest != nil || host != nil),
            "music": or(music(guest, host)),
            "device": or(device(guest, host, console)),
        ]
        var o: [String: Any] = [
            "app": ["name": deviceName(), "version": Bundle.main.object(forInfoDictionaryKey: "CFBundleShortVersionString") as? String ?? "", "device": kind],
            "can": can(guest, host, console),
            "parts": parts,
            "chat": chat != nil ? liveMessages : [],
        ]
        // The room and the queue as the core said them last: whole, as they came
        let now = ProcessInfo.processInfo.systemUptime
        if let guest, let s = guest.stateNow {
            o["guest"] = s.state
            o["age"] = Int((now - s.at) * 1000)
            o["mutedHere"] = guest.mutedForMe.sorted()
        } else if let host, let s = host.stateNow {
            o["host"] = s.state
            o["age"] = Int((now - s.at) * 1000)
            o["mutedHere"] = host.mutedHere.sorted()
            o["link"] = host.roomLink.isEmpty ? host.friendLink : host.roomLink
            o["eachTheirOwn"] = host.eachOwn
        }
        guard JSONSerialization.isValidJSONObject(o) else { return AppLog.warn("Companion: what is could not be written") }
        ct_companion_look(core, liveJson(o))
    }

    private var kind: String { UIDevice.current.userInterfaceIdiom == .pad ? "tablet" : "phone" }

    private func deviceName() -> String {
        let name = (model?.name ?? "").trimmingCharacters(in: .whitespaces)
        // Until somebody chose one, a player has the device's own name (AppModel.name)
        return name.isEmpty || name == UIDevice.current.name ? UIDevice.current.name : "\(name)’s \(kind)"
    }

    private func playsOn(_ host: HostShare?, _ console: ConsoleSession?) -> String {
        if let console { return console.name }
        if host?.device == true { return "This device" }
        return host?.talk == true ? "Just talk" : host?.sourceName ?? ""
    }

    private func session(_ guest: Session?, _ host: HostShare?, _ console: ConsoleSession?) -> [String: Any]? {
        guard guest != nil || host != nil || console != nil else { return nil }
        var s: [String: Any] = ["role": guest != nil ? "guest" : host != nil ? "host" : "alone"]
        if let guest {
            let name = guest.room?.hostName ?? ""
            s["title"] = name.isEmpty ? "A friend’s session" : "\(name)’s session"
        } else {
            let title = host?.roomTitle ?? ""
            s["title"] = title.isEmpty ? playsOn(host, console) : title
        }
        let game = host?.roomGame ?? ""
        s["game"] = game.isEmpty ? model?.playingSeen?.running ?? "" : game
        s["source"] = (guest?.room?.source ?? 0) != 0 || host?.device == true || console?.isComputer == true ? "computer" : "console"
        if guest != nil || host != nil {
            s["mic"] = ["on": guest != nil ? guest!.talking && !guest!.muted : host!.talking && !host!.muted]
            if Webcam.available { s["camera"] = ["on": guest?.camera ?? host!.camera] }
        }
        return s
    }

    /// On air, or with all it takes: a place without its key is there from the start, for everybody.
    private var streams: Bool {
        let stream = LiveStream.shared
        return stream.canGoLive && (stream.live || stream.places.contains { stream.missing($0).isEmpty })
    }

    private func livePart() -> [String: Any]? {
        let stream = LiveStream.shared
        guard streams else { return nil }
        let scenes = live["scenes"] as? [String: Any]
        let viewers = (scenes?["viewers"] as? NSNumber)?.intValue ?? -1
        let upright = stream.places.contains { $0.on && $0.shape == .upright }
        let on = stream.live
        var l: [String: Any] = [
            "on": on, "seconds": on ? (stream.stats["seconds"] as? NSNumber)?.intValue ?? 0 : 0,
            "wide": stream.places.contains { $0.on && $0.shape == .wide } || !upright, "upright": upright,
            "scene": scenes?["scene"] as? String ?? stream.sceneShown,
            "scenes": scenes?["scenes"] as? [Any] ?? LiveStream.scenes.map { ["id": $0.id, "name": $0.name] },
        ]
        if viewers >= 0 { l["viewers"] = viewers }
        l["places"] = stream.places.map { p -> [String: Any] in
            let now = on ? stream.placesNow[p.id] : nil
            let states = ["live": "live", "connecting": "starting", "reconnecting": "again"]
            var o: [String: Any] = ["id": p.id, "platform": p.service, "name": p.name, "on": p.on, "state": states[now?.state ?? ""] ?? "off"]
            let error = now?.error ?? ""
            let problem = error.isEmpty ? (p.on ? stream.missing(p) : "") : error
            if !problem.isEmpty { o["problem"] = problem }
            if viewers >= 0 && p.service == "twitch" && now?.state == "live" { o["viewers"] = viewers }
            return o
        }
        return l
    }

    private func roomChat(_ guest: Session?, _ host: HostShare?) -> [Any]? {
        guard let list = guest?.chat ?? host?.chat else { return nil }
        let deleted = (guest?.marks ?? host?.marks)?.deleted ?? []
        return list.suffix(Self.roomChatMost).map { line -> [String: Any] in
            var o: [String: Any] = ["key": String(line.seq), "name": line.name, "text": line.text]
            if line.own { o["mine"] = true }
            if deleted.contains(line.seq) { o["gone"] = true }
            return o
        }
    }

    private func overlays() -> [Any]? {
        let all = (live["overlays"] as? [Any] ?? []) + (hudParts["overlays"] as? [Any] ?? [])
        return all.isEmpty ? nil : all
    }

    private func clips() -> [String: Any] {
        let c = Clips.shared
        let kept = c.kept.map { k -> [String: Any] in
            let made = Date(timeIntervalSince1970: (Double(k.id) ?? 0) / 1000)
            let today = Calendar.current.isDateInToday(made)
            return ["id": k.id, "game": k.game, "seconds": k.seconds, "people": "",
                    "when": DateFormatter.localizedString(from: made, dateStyle: today ? .none : .short, timeStyle: today ? .short : .none)]
        }
        return ["wanted": c.wanted, "seconds": c.seconds, "lengths": Clips.lengths, "saving": c.saving, "here": plays, "kept": kept]
    }

    private func sound(room: Bool) -> [Any] {
        guard let s = model?.settings else { return [] }
        func level(_ id: String, _ name: String, _ value: Int) -> [String: Any] { ["id": id, "name": name, "value": value] }
        var out = [level("game", "Game", s.gameVolume)]
        if room { out += [level("voices", "Friends’ voices", s.voiceVolume), level("music", "Music in the room", s.musicVolume)] }
        // As the page has it until somebody chose (web/js/live/alerts.js)
        if streams { out.append(level("alerts", "Alerts", (LiveSettings.get("alerts/sound_volume") as? NSNumber)?.intValue ?? 80)) }
        return out
    }

    /// One's own list plays, or may (a guest: only while it is the room's music).
    private func ownList(_ guest: Session?, _ host: HostShare?) -> OwnMusic? {
        guard let guest else { return host?.ownMusic }
        return guest.ownMusic?.state.on == true ? guest.ownMusic : nil
    }

    private func music(_ guest: Session?, _ host: HostShare?) -> [String: Any]? {
        guard guest != nil || host != nil else { return nil }
        func song(_ index: Int, _ title: String, _ by: String) -> [String: Any] { ["index": index, "title": title, "by": by] }
        if let own = ownList(guest, host)?.state {
            let dj = own.dj != 0
            if own.list.isEmpty && !dj { return nil }
            let shown = own.list.indices.contains(own.current) ? own.list[own.current] : nil
            return ["title": dj ? own.djNow.title : shown?.title ?? "",
                    "by": dj ? (own.djNow.artist.isEmpty ? own.djName : own.djNow.artist) : shown?.artist ?? "",
                    "playing": dj ? own.djNow.playing : own.sounding, "mayPlay": !own.list.isEmpty, "current": dj ? -1 : own.current,
                    "tracks": own.list.prefix(Self.tracksMost).map { song($0.index, $0.title, $0.artist) }]
        }
        guard let now = guest?.music, now.kind != 0 else { return nil }
        let dj = guest?.room?.players.first { $0.slot == now.dj }?.name ?? ""
        return ["title": now.title, "by": now.artist.isEmpty ? dj : now.artist, "playing": now.playing, "mayPlay": now.guestsControl, "current": -1,
                "tracks": now.list.prefix(Self.tracksMost).enumerated().map { song($0.offset, $0.element.title, $0.element.artist) }]
    }

    private func device(_ guest: Session?, _ host: HostShare?, _ console: ConsoleSession?) -> [String: Any]? {
        guard let model, guest != nil || host != nil || console != nil else { return nil }
        var d: [String: Any] = ["name": guest != nil ? guest!.room?.hostName ?? "" : playsOn(host, console),
                                "asleep": guest?.room?.asleep ?? model.roomAsleep]
        if guest != nil { d["picture"] = model.settings.pictureFit }
        if guest != nil || console != nil { d["stats"] = model.settings.statsLevel > 0 }
        var numbers: [[String: Any]] = []
        if let s = guest?.stats ?? console?.stats {
            numbers.append(["id": "rate", "name": "Bit rate", "value": String(format: "%.1f Mbit/s", s.kbps / 1000)])
            if s.loss >= 0 { numbers.append(["id": "loss", "name": "Lost on the way", "value": String(format: "%.1f %%", s.loss)]) }
            if s.dropped >= 0 { numbers.append(["id": "dropped", "name": "Pictures left out", "value": String(s.dropped)]) }
        }
        d["numbers"] = numbers
        return d
    }

    private func can(_ guest: Session?, _ host: HostShare?, _ console: ConsoleSession?) -> [String] {
        var can = ["clips-on", "clips-length", "clip-remove", "volume"]
        guard let model, guest != nil || host != nil || console != nil else { return can }
        can += ["clip", "end"]
        if hud != nil { can += ["overlay", "display"] }
        if guest != nil { can.append("picture") }
        if guest != nil || console != nil { can.append("stats") }
        // A guest's is the host's console, where the host lets them
        if guest?.room?.me?.maySleep == true { can.append("end-sleep") } else if let console, console.console, !model.roomAsleep { can.append("end-sleep") }
        if streams { can += ["place", "live-start", "live-stop"] }
        can += liveCan.filter { !can.contains($0) }
        if let r = guest?.room { if r.asleep && r.me?.mayWake == true { can.append("wake") } } else if host != nil && model.roomAsleep { can.append("wake") }
        guard guest != nil || host != nil else { return can }
        if Webcam.available && guest?.room?.rights.camera != false { can.append("camera") }
        if host?.ownMusic != nil || guest?.music?.guestsControl == true || ownList(guest, nil) != nil { can.append("music") }
        return can
    }

    // MARK: - pictures, while somebody looks at them

    private static func jpeg(_ image: CGImage, across: Int, quality: CGFloat) -> String {
        let scale = min(1, CGFloat(across) / CGFloat(max(1, image.width)))
        let size = CGSize(width: max(1, (CGFloat(image.width) * scale).rounded()), height: max(1, (CGFloat(image.height) * scale).rounded()))
        let format = UIGraphicsImageRendererFormat()
        format.scale = 1
        format.opaque = true
        let small = UIGraphicsImageRenderer(size: size, format: format).image { _ in UIImage(cgImage: image).draw(in: CGRect(origin: .zero, size: size)) }
        return small.jpegData(compressionQuality: quality).map { "data:image/jpeg;base64," + $0.base64EncodedString() } ?? ""
    }

    private func send(_ see: String, _ name: String, _ image: CGImage?, across: Int, then: @escaping () -> Void = {}) {
        guard let image else {
            picture(see, name, "")
            return then()
        }
        worker.async {
            let data = Self.jpeg(image, across: across, quality: 0.7)
            DispatchQueue.main.async { [weak self] in
                self?.picture(see, name, data)
                then()
            }
        }
    }

    /// When each shape's picture was asked for, none while none is on its way.
    private var shotAt: [LiveShape: Date] = [:]

    /// What goes out now, a few times a second.
    private func takeShots() {
        for shape in LiveShape.allCases {
            // One at a time; an answer that never came (the picture ended meanwhile) is not waited for
            if let at = shotAt[shape], Date().timeIntervalSince(at) < 2 { continue }
            shotAt[shape] = Date()
            LiveStream.shared.preview(shape) { [weak self] image in
                self?.send("shots", shape == .upright ? "shot.upright" : "shot.wide", image, across: shape == .upright ? 270 : 640) { self?.shotAt[shape] = nil }
            }
        }
    }

    /// The game's own small picture, for the scene that shows it: the stream's while live, else one as somebody comes to look
    /// (a still needs a whole picture from the console or the host, which costs bit rate).
    private func takeScene(first: Bool) {
        let take: (CGImage?) -> Void = { [weak self] image in
            DispatchQueue.main.async { if let image { self?.send("scenes", "scene.game", image, across: 320) } }
        }
        if LiveStream.shared.live {
            LiveStream.shared.gameStill { data in take(data.flatMap { UIImage(data: $0)?.cgImage }) }
        } else if first {
            if let guest { guest.still(take) } else if let console { console.still(take) }
        }
    }

    // MARK: - presses

    /// web/js/live/companion.js PRESSES
    private static let onAir: Set<String> = ["scene", "countdown", "alert-skip", "alert-pause", "alert-clear", "alert-test", "overlay", "look",
                                             "chat-big", "chat-hide", "chat-test", "chat-send"]
    private static let noSession = "No session is running."
    private static let nobody = "They are not here any more."
    private static let unknown = "This app does not know that."

    private func act(_ press: UInt64, _ what: String, _ with: [String: Any]) {
        let m: [String: Any] = ["do": "press", "press": press, "what": what, "with": with]
        // These two answer themselves ("companion-done")
        if what == "display" || (what == "overlay" && (with["id"] as? String ?? "").hasPrefix("hud:")) {
            if let hud { hud.companion(m) } else { done(press, "There is no game picture right now.") }
        } else if Self.onAir.contains(what) {
            if LiveStream.shared.stage != nil { LiveStream.shared.companion(m) } else { done(press, "You are not live right now.") }
        } else {
            done(press, act(what, with))
        }
    }

    /// A number a device said, in the range the core's calls take: Int32(_:) ends the app with a larger one.
    private static func number(_ value: Any?) -> Int? {
        (value as? NSNumber).map { max(-1_000_000_000, min(1_000_000_000, $0.intValue)) }
    }

    /// What went wrong, "" for nothing.
    private func act(_ what: String, _ with: [String: Any]) -> String {
        guard let model else { return Self.noSession }
        func number(_ key: String, _ or: Int = 0) -> Int { Self.number(with[key]) ?? or }
        let id = with["id"] as? String ?? ""
        let on = with["on"] as? Bool ?? false
        let settings = model.settings
        switch what {
        case "clips-on": Clips.shared.wanted = on; return ""
        case "clips-length":
            if Clips.lengths.contains(number("seconds")) { Clips.shared.seconds = number("seconds") }
            return ""
        case "clip-remove": Clips.shared.remove(id); return ""
        case "volume": volume(id, max(0, min(100, number("value")))); return ""
        default: break
        }
        let guest = self.guest, host = self.host, console = self.console
        guard guest != nil || host != nil || console != nil else { return Self.noSession }
        switch what {
        case "clip":
            if !Clips.shared.wanted { return "Clips are switched off." }
            if !Clips.shared.on || Clips.shared.saving { return "There is nothing to keep yet, or one was saved a moment ago." }
            model.saveClip()
            return ""
        case "end": model.companionEnds(rest: false); return ""
        case "end-sleep": model.companionEnds(rest: true); return ""
        case "wake":
            if let guest { guest.wake() } else { model.wakeRoomConsole() }
            return ""
        case "picture":
            let mode = with["mode"] as? String ?? ""
            settings.pictureFit = ["zoom", "stretch"].contains(mode) ? mode : "fit"
            PlaySettings.readAgain()
            return ""
        case "stats":
            settings.statsLevel = on ? max(1, settings.statsLevel) : 0
            PlaySettings.readAgain()
            return ""
        case "place": LiveStream.shared.setPlaceOn(id, on); return ""
        case "live-start": return LiveStream.shared.start()
        case "live-stop": LiveStream.shared.stop(); return ""
        default: break
        }
        let queue: any QueueRunner
        if let guest { queue = guest } else if let host { queue = host } else { return "This session is not shared right now." }
        let slot = number("slot", -1)
        switch what {
        case "mic": mic(guest, host, on)
        case "camera": if guest != nil { model.camera(on) } else { host?.setCamera(on) }
        case "hear": if let guest { guest.muteForMe(slot, !on) } else { host?.muteHere(slot, !on) }
        case "say":
            let text = (with["text"] as? String ?? "").trimmingCharacters(in: .whitespacesAndNewlines)
            if text.utf8.count > 400 { return "That is too long." }
            if let guest { guest.say(text, previews: settings.chatPreviews) } else { host?.say(text, previews: settings.chatPreviews) }
        case "emote":
            // Sooner than a second after the last one it is left out: no word about it
            let pack = with["pack"] as? String ?? ""
            if let guest { guest.emote(pack, number("index")) } else { host?.emote(pack, number("index")) }
        case "music": music(guest, host, with["what"] as? String ?? "", number("index"))
        case "queue-on": queue.queueOn(on)
        case "queue-set": queue.queueSet(with.filter { ["seats", "turnMinutes", "subscribersFirst", "skipAbsent", "twitchOnly", "open"].contains($0.key) })
        case "queue-keep": queue.queueKeepRound()
        case "queue-remove": queue.queueRemove(id)
        case "round-over": queue.queueRoundOver()
        default:
            if let host { return room(host, what, with, slot, on) }
            switch what {
            case "give": guest?.passControl(slot)
            case "next-turn": guest?.endTurn()
            default: return Self.unknown
            }
        }
        return ""
    }

    private func volume(_ id: String, _ value: Int) {
        guard let model else { return }
        switch id {
        case "game": model.settings.gameVolume = value
        case "voices": model.settings.voiceVolume = value
        case "music": model.settings.musicVolume = value
        case "alerts": return LiveSettings.set("alerts/sound_volume", value)
        default: return
        }
        model.applyVolumes()
        PlaySettings.readAgain()
    }

    private func mic(_ guest: Session?, _ host: HostShare?, _ on: Bool) {
        let talking = guest?.talking ?? host?.talking ?? false
        // The permission first, asked on this device
        if on && !talking { if guest != nil { model?.talk(true) } else { host?.talk(true) } }
        if talking || on { if let guest { guest.mute(!on) } else { host?.mute(!on) } }
    }

    private func music(_ guest: Session?, _ host: HostShare?, _ what: String, _ index: Int) {
        if let own = ownList(guest, host) {
            switch what {
            case "toggle": own.toggle()
            case "next": own.next()
            case "previous": own.previous()
            case "play": own.play(index)
            default: break
            }
        } else if let guest, let m = guest.music {
            // A wish: the host's app answers it (ct_session_music)
            switch what {
            case "toggle": guest.music(m.playing ? 2 : 1, track: m.track)
            case "next": guest.music(3, track: m.track)
            case "previous": guest.music(4, track: m.track)
            case "play": guest.music(6, track: index)
            default: break
            }
        }
    }

    /// The host's own, with the words and checks of docs/automation.md.
    private func room(_ host: HostShare, _ what: String, _ with: [String: Any], _ slot: Int, _ on: Bool) -> String {
        let friend = host.players.contains { $0.slot == slot && !$0.host }
        func flag(_ key: String) -> Bool { with[key] as? Bool ?? false }
        func number(_ key: String) -> Int { Self.number(with[key]) ?? 0 }
        switch what {
        case "lock": host.lock(flag("locked"))
        case "join-policy":
            guard let p = ["open": 0, "watch-first": 1, "ask": 2][with["policy"] as? String ?? ""] else { return Self.unknown }
            host.setPolicy(p)
        case "mode":
            if host.device || host.talk { return "Friends watch this device: there is no controller to share." }
            switch with["mode"] as? String ?? "" {
            case "together": host.setMode(0)
            case "one-at-a-time": host.setMode(1)
            case "only-me": host.setMode(2)
            case "each-their-own":
                guard host.eachOwn else { return "Each their own controller only works on a game computer." }
                host.setMode(3)
            default: return Self.unknown
            }
        case "control":
            if let p = ["pick-up": 0, "host-decides": 1, "turns": 2][with["policy"] as? String ?? ""] { host.setTurnPolicy(p) }
            if with["turnMinutes"] != nil { host.setTurnMinutes(max(0, min(240, number("turnMinutes")))) }
            if with["mayPass"] != nil { host.setMayPass(flag("mayPass")) }
            if with["hostTakesTurns"] != nil { host.setHostTakesTurns(flag("hostTakesTurns")) }
            if with["skipAbsent"] != nil { host.setSkipAbsent(flag("skipAbsent")) }
            if with["guestSystemButtons"] != nil { host.setSystemButtons(flag("guestSystemButtons")) }
        case "give":
            guard slot == 0 || friend else { return Self.nobody }
            host.giveControl(slot)
        case "next-turn": host.nextTurn()
        case "pause-turns": host.pauseTurns(flag("paused"))
        case "extend-turn": host.extendTurn(max(1, min(240, number("minutes"))))
        case "can-play":
            guard friend else { return Self.nobody }
            host.letPlay(slot, flag("allowed"))
        case "kick":
            guard friend else { return Self.nobody }
            if flag("block") { host.block(slot) } else { host.kick(slot) }
        case "admit":
            guard let k = host.pending.first(where: { $0.id == with["id"] as? String }) else { return "They do not wait any more." }
            host.admit(k, flag("allow"))
        case "silence":
            guard friend else { return Self.nobody }
            host.silence(slot, on)
        case "cam-block":
            guard friend else { return Self.nobody }
            host.setCamBlocked(slot, on)
        default: return Self.unknown
        }
        return ""
    }
}

/// A state as the core said it, and when (ProcessInfo's systemUptime).
struct StateNow {
    let state: [String: Any]
    let at = ProcessInfo.processInfo.systemUptime
}

/// The question's three answers (the fourth, Not at all, is the box's own button).
private struct CompanionAskChoices: View {
    let allow: (Int) -> Void

    var body: some View {
        VStack(spacing: 8) {
            answer("Everything", "As if you sat here", 3)
            answer("Stream and chat", "Scenes, chat, alerts, queue", 2)
            answer("Only look", "Chat and numbers", 1)
        }
    }

    /// A card one can see is there to be pressed.
    private func answer(_ title: String, _ line: String, _ rights: Int) -> some View {
        let most = rights == 3
        let shape = RoundedRectangle(cornerRadius: 14)
        return Button { allow(rights) } label: {
            VStack(spacing: 1) {
                Text(title).font(Ct.font(14, .heavy)).foregroundColor(Ct.text)
                Text(line).font(Ct.font(12)).foregroundColor(most ? Color(hex: 0xDDD0FF) : Ct.textSoft).multilineTextAlignment(.center)
            }
            .padding(.horizontal, 12).padding(.vertical, 10)
            .frame(maxWidth: .infinity)
            .background(shape.fill(most ? Ct.buttonFrom : Color.white.opacity(0.07)))
            .overlay(shape.stroke(Ct.lineStrong, lineWidth: 1))
            .contentShape(shape)
        }
        .buttonStyle(SmPress())
        .padFocus("companion.\(rights)", layer: 8, radius: 14) { allow(rights) } // DialogHost's
    }
}

extension AppModel {
    /// The companion's End, and End with the console to sleep: the session ends as its own menu ends it.
    func companionEnds(rest: Bool) {
        if session != nil {
            leave(rest: rest)
        } else if let c = consoleSession {
            if rest && !roomAsleep { restThenLeave(c) } else { leaveConsole() }
        } else if let d = deviceShare.host {
            d.stopRemote()
        } else {
            stopSharing()
        }
    }
}
