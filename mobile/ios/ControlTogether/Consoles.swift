// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Your PS5 or PS4: the consoles this app is registered with, the ones the network shows,
// registering with the console's PIN and the PSN account (Sony's own sign-in page, as the desktop
// app does it), and playing on one through the shared core (ct_finder, ct_console_*): the same
// picture and sound path as a friend's session.

import CTCore
import SwiftUI
import UIKit
import WebKit

struct FoundConsole: Identifiable, Equatable {
    var id: String { host }
    let host: String
    let name: String
    let ps5: Bool
    let target: Int32
    /// "ready", "standby" (resting) or "unknown".
    let state: String
    let consoleId: String
    let running: String
    /// The running game's title id (PPSA01234), for its picture in a public room; "" when none.
    var titleId: String = ""
}

struct MyConsole: Codable, Identifiable, Equatable {
    var id: String { consoleId.isEmpty ? host : consoleId }
    let consoleId: String
    var host: String
    let name: String
    let ps5: Bool
    /// What ct_console_register gave ({"key","morning",...}).
    let registration: String

    var key: String {
        guard let data = registration.data(using: .utf8),
              let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any] else { return "" }
        return o["key"] as? String ?? ""
    }
}

/// Registered consoles, the PSN account id and the picture asked, kept in UserDefaults.
final class ConsoleStore {
    private let d = UserDefaults.standard

    var list: [MyConsole] {
        get { (try? JSONDecoder().decode([MyConsole].self, from: d.data(forKey: "consoles") ?? Data())) ?? [] }
        set { d.set(try? JSONEncoder().encode(newValue), forKey: "consoles") }
    }

    func keep(_ c: MyConsole) -> [MyConsole] {
        list = [c] + list.filter { $0.id != c.id && $0.host != c.host }
        return list
    }

    func forget(_ c: MyConsole) -> [MyConsole] {
        list = list.filter { $0 != c }
        return list
    }

    /// A console that moved to another address: the new one kept.
    func moved(id: String, host: String) {
        if list.contains(where: { $0.consoleId == id && $0.host != host }) {
            list = list.map { var c = $0; if c.consoleId == id { c.host = host }; return c }
        }
    }

    var accountId: String { get { d.string(forKey: "psn_account_id") ?? "" } set { d.set(newValue, forKey: "psn_account_id") } }
    var height: Int { let h = d.integer(forKey: "console_height"); return h == 0 ? 720 : h }
    var fps: Int { let f = d.integer(forKey: "console_fps"); return f == 0 ? 60 : f }
}

/// Looking for consoles on the network while it lives: one's own at their addresses and `address` first, then the
/// others of the network one by one. iOS sends no question to everybody at once for an app without Apple's
/// multicast entitlement, which a copy signed with one's own Apple ID cannot have.
final class ConsoleFinder: ObservableObject {
    @Published private(set) var found: [String: FoundConsole] = [:]
    /// iOS lets the app ask nobody in the local network (Settings › Privacy & Security › Local Network).
    @Published private(set) var blocked = false
    private var handle: OpaquePointer?
    private var look: Timer?
    private var refused = 0

    init(address: String = "") {
        let known = ([address] + ConsoleStore().list.map(\.host)).filter { !$0.isEmpty }.joined(separator: ",")
        handle = ct_finder_new_each(known, { user, json in
            guard let user, let json, let data = String(cString: json).data(using: .utf8),
                  let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any] else { return }
            let finder = Unmanaged<ConsoleFinder>.fromOpaque(user).takeUnretainedValue()
            let c = FoundConsole(host: o["host"] as? String ?? "", name: o["name"] as? String ?? "", ps5: o["ps5"] as? Bool ?? true,
                                 target: Int32(o["target"] as? Int ?? 0), state: o["state"] as? String ?? "",
                                 consoleId: o["id"] as? String ?? "", running: o["running"] as? String ?? "",
                                 titleId: o["titleId"] as? String ?? "")
            DispatchQueue.main.async { finder.found[c.host] = c }
        }, Unmanaged.passUnretained(self).toOpaque())
        // Said after a few seconds of it: iOS says no as well while its own question is on the screen
        look = Timer.scheduledTimer(withTimeInterval: 1, repeats: true) { [weak self] _ in
            guard let self, let h = self.handle else { return }
            self.refused = ct_finder_blocked(h) != 0 ? self.refused + 1 : 0
            if self.blocked != (self.refused >= 5) { self.blocked = self.refused >= 5 }
        }
    }

    var works: Bool { handle != nil }

    func close() {
        look?.invalidate()
        guard let h = handle else { return }
        handle = nil
        DispatchQueue.global().async { ct_finder_free(h) }
    }

    deinit {
        look?.invalidate()
        if let h = handle { ct_finder_free(h) }
    }
}

/// Signing in with PlayStation on Sony's own page (as the desktop app does it): its redirect's code
/// becomes the tokens, which tell the account's id. The tokens open the way to one's console away
/// from home (PsnAway); the access token lasts about an hour, the refresh token makes a new one.
enum Psn {
    static let clientId = "ba495a24-818c-472b-b12d-ff231c1b5745"
    static let clientSecret = "mvaiZkRsAsI1IBkY"
    static let scope = "psn:clientapp referenceDataService:countryConfig.read pushNotification:webSocket.desktop.connect sessionManager:remotePlaySession.system.update"
    static let redirect = "https://remoteplay.dl.playstation.net/remoteplay/redirect"
    static let tokenURL = "https://auth.api.sonyentertainmentnetwork.com/2.0/oauth/token"
    /// Sony's page, with a new id of this device for PSN (as the desktop's): away from home needs it in the tokens.
    static var loginURL: URL {
        let s = scope.addingPercentEncoding(withAllowedCharacters: .alphanumerics) ?? ""
        var duid = [CChar](repeating: 0, count: 64)
        ct_psn_client_duid(&duid, duid.count)
        return URL(string: "https://auth.api.sonyentertainmentnetwork.com/2.0/oauth/authorize?service_entity=urn:service-entity:psn"
            + "&response_type=code&client_id=\(clientId)&redirect_uri=\(redirect)&scope=\(s)"
            + "&request_locale=en_US&ui=pr&service_logo=ps&layout_type=popup&smcid=remoteplay&prompt=always&PlatformPrivacyWs1=minimal&"
            + "duid=\(String(cString: duid))&")!
    }

    struct Failure: LocalizedError {
        let errorDescription: String?
    }

    /// PSN answered with an error (status): 400 or 401 for a sign-in it no longer takes.
    struct Refused: LocalizedError {
        let status: Int
        var errorDescription: String? { "PlayStation Network said no (\(status))." }
    }

    /// The tokens: the access token, the refresh token and when the access token ends.
    struct Tokens {
        let access: String
        let refresh: String
        let expires: Date
    }

    private static func request(_ url: String, body: String?) -> URLRequest {
        var r = URLRequest(url: URL(string: url)!, timeoutInterval: 15)
        r.setValue("Basic " + Data("\(clientId):\(clientSecret)".utf8).base64EncodedString(), forHTTPHeaderField: "Authorization")
        if let body {
            r.httpMethod = "POST"
            r.setValue("application/x-www-form-urlencoded", forHTTPHeaderField: "Content-Type")
            r.httpBody = Data(body.utf8)
        }
        return r
    }

    private static func answer(_ data: Data?, _ response: URLResponse?) throws -> [String: Any] {
        let status = (response as? HTTPURLResponse)?.statusCode ?? 0
        if status >= 400 { throw Refused(status: status) }
        guard let data, let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any] else {
            throw Failure(errorDescription: "PlayStation Network said no (\(status)).")
        }
        return o
    }

    private static func call(_ url: String, body: String?) async throws -> [String: Any] {
        let (data, response) = try await URLSession.shared.data(for: request(url, body: body))
        return try answer(data, response)
    }

    /// The same, blocking (off the main thread).
    private static func callBlocking(_ url: String, body: String?) throws -> [String: Any] {
        final class Box { var data: Data?; var response: URLResponse?; var error: Error? }
        let box = Box()
        let done = DispatchSemaphore(value: 0)
        URLSession.shared.dataTask(with: request(url, body: body)) { data, response, error in
            box.data = data
            box.response = response
            box.error = error
            done.signal()
        }.resume()
        done.wait()
        if let e = box.error { throw e }
        return try answer(box.data, box.response)
    }

    private static func enc(_ s: String) -> String { s.addingPercentEncoding(withAllowedCharacters: .alphanumerics) ?? s }

    private static func tokens(_ o: [String: Any], refresh: String = "") throws -> Tokens {
        guard let access = o["access_token"] as? String else { throw Failure(errorDescription: "Signing in did not finish.") }
        let r = (o["refresh_token"] as? String).flatMap { $0.isEmpty ? nil : $0 } ?? refresh
        let seconds = (o["expires_in"] as? NSNumber)?.doubleValue ?? 3600
        return Tokens(access: access, refresh: r, expires: Date().addingTimeInterval(seconds))
    }

    /// The account id (base64 of 8 bytes) and the tokens for the code of the sign-in page's redirect.
    static func signIn(code: String) async throws -> (accountId: String, tokens: Tokens) {
        let t = try tokens(await call(tokenURL, body: "grant_type=authorization_code&code=\(enc(code))&scope=\(enc(scope))&redirect_uri=\(enc(redirect))&"))
        let info = try await call("\(tokenURL)/\(t.access)", body: nil)
        guard let text = info["user_id"] as? String, let user = UInt64(text) else { throw Failure(errorDescription: "The account id could not be found.") }
        var bytes = [UInt8](repeating: 0, count: 8)
        for i in 0..<8 { bytes[i] = UInt8((user >> (8 * UInt64(i))) & 0xff) } // little-endian, as the console wants it
        return (Data(bytes).base64EncodedString(), t)
    }

    /// A new access token from the refresh token, as the desktop's PSNToken. Blocking; Refused (400, 401) when PSN no longer takes it.
    static func refresh(_ refreshToken: String) throws -> Tokens {
        try tokens(callBlocking(tokenURL, body: "grant_type=refresh_token&refresh_token=\(enc(refreshToken))&scope=\(enc(scope))&redirect_uri=\(enc(redirect))&"),
                   refresh: refreshToken)
    }

    /**
     The account id that belongs to a PSN online ID, without signing in (the desktop's "Look it up by my PSN name", at the
     same place): only for accounts whose privacy settings let anyone find them. Throws with why not.
     */
    static func lookUp(_ onlineId: String) async throws -> String {
        guard let url = URL(string: "https://psn.flipscreen.games/search.php?username=" + enc(onlineId)) else {
            throw Failure(errorDescription: "there was no answer.")
        }
        let (data, _) = try await URLSession.shared.data(for: URLRequest(url: url, timeoutInterval: 15))
        let o = (try? JSONSerialization.jsonObject(with: data) as? [String: Any]) ?? [:]
        if let id = o["encoded_id"] as? String, !id.isEmpty { return id }
        let why = o["error"] as? String ?? ""
        throw Failure(errorDescription: why.isEmpty ? "there was no answer." : why)
    }

    static func isAccountId(_ text: String) -> Bool {
        Data(base64Encoded: text.trimmingCharacters(in: .whitespaces))?.count == 8
    }
}

/// A game computer this app is paired with: what ct_gc_pair gave, kept.
struct MyGameComputer: Codable, Identifiable, Equatable {
    let id: String
    var address: String
    let name: String
    let kind: String
    let pairing: String
}

struct FoundGameComputer: Identifiable, Equatable {
    let id: String
    let address: String
    let name: String
    let game: String
    let busy: Bool
    /// What wakes it from sleep (comma-separated), whether it updates itself, its version, who plays on it, its system.
    var wake = ""
    var updates = false
    var version = ""
    var busyWith = ""
    var system = ""
    /// Its drawing on the start page (tower, laptop, steamdeck, …): gui/res/gc-*.svg.
    var kind = ""
}

/// Paired game computers and this app's id with them, kept in UserDefaults.
final class GameComputerStore {
    private let d = UserDefaults.standard

    var list: [MyGameComputer] {
        get { (try? JSONDecoder().decode([MyGameComputer].self, from: d.data(forKey: "game_computers") ?? Data())) ?? [] }
        set { d.set(try? JSONEncoder().encode(newValue), forKey: "game_computers") }
    }

    func keep(_ g: MyGameComputer) -> [MyGameComputer] { list = [g] + list.filter { $0.id != g.id }; return list }
    func forget(_ g: MyGameComputer) -> [MyGameComputer] { list = list.filter { $0 != g }; return list }
    func moved(id: String, address: String) {
        if list.contains(where: { $0.id == id && $0.address != address }) {
            list = list.map { var g = $0; if g.id == id { g.address = address }; return g }
        }
    }

    /// This app's id with game computers, made once.
    var appId: String {
        if let id = d.string(forKey: "gc_app_id") { return id }
        var buf = [CChar](repeating: 0, count: 64)
        ct_gc_new_app_id(&buf, buf.count)
        let id = String(cString: buf)
        d.set(id, forKey: "gc_app_id")
        return id
    }
}

/// Looking for game computers every few seconds while it lives: the paired ones, `address` and whoever answered, and
/// every fifth time the other addresses of the network one by one (ConsoleFinder says why).
final class GameComputerFinder: ObservableObject {
    @Published private(set) var found: [String: FoundGameComputer] = [:]
    private var running = true

    init(address: String = "") {
        let known = [address] + GameComputerStore().list.map(\.address)
        Thread.detachNewThread { [weak self] in
            var times = 0
            var seen: [String] = []
            while let self, self.running {
                var out = [CChar](repeating: 0, count: 16384)
                let ask = Set(known + seen).filter { !$0.isEmpty }.joined(separator: ",")
                ct_gc_find_each(ask, times % 5 == 0 ? 1 : 0, 800, &out, out.count)
                times += 1
                if let data = String(cString: out).data(using: .utf8), let a = try? JSONSerialization.jsonObject(with: data) as? [[String: Any]] {
                    var map: [String: FoundGameComputer] = [:]
                    for o in a where !(o["openApp"] as? Bool ?? false) {
                        let port = o["port"] as? Int ?? 9413
                        let host = o["address"] as? String ?? ""
                        let g = FoundGameComputer(id: o["id"] as? String ?? "", address: port == 9413 ? host : "\(host):\(port)",
                                                  name: o["name"] as? String ?? "", game: o["game"] as? String ?? "", busy: o["busy"] as? Bool ?? false,
                                                  wake: (o["wake"] as? [String] ?? []).joined(separator: ","), updates: o["updates"] as? Bool ?? false,
                                                  version: o["version"] as? String ?? "", busyWith: o["busyWith"] as? String ?? "",
                                                  system: o["system"] as? String ?? "", kind: o["kind"] as? String ?? "")
                        map[g.id] = g
                    }
                    seen = map.values.map(\.address)
                    DispatchQueue.main.async { self.found = map }
                }
                for _ in 0..<30 where self.running { Thread.sleep(forTimeInterval: 0.1) }
            }
        }
    }

    func close() { running = false }
}

/// Playing on what is one's own: a PS5 or PS4 (ct_console) or a game computer (ct_gc).
final class ConsoleSession: ObservableObject {
    enum Target {
        case console(MyConsole)
        case gameComputer(MyGameComputer, appId: String, appName: String)
        /// Away from home, through PSN (PsnAway): `duid` the PS5's on PSN ("" the account's main PS4),
        /// `token` a fresh access token (blocking).
        case away(MyConsole, duid: String, accountId: String, token: () throws -> String)
    }
    enum State: Equatable {
        case connecting
        case playing
        case pin(incorrect: Bool)
        case ended(why: String, error: Bool)
    }

    @Published private(set) var state: State = .connecting
    @Published private(set) var stats: Stats?
    /// Away from home, the step on the way as the desktop's PSN view tells it: "psn", "console", "connecting".
    @Published private(set) var step = "psn"
    /// It played (the picture came) at least once.
    @Published private(set) var played = false
    /// It ended by a lost connection (not stopped, not put to rest): Reconnect by itself may get it back.
    @Published private(set) var lost = false
    /// We asked it to rest or sleep: its end is no loss.
    private var sleepAsked = false
    /// General › While streaming › On this device: the picture is off here (the session's thread), and
    /// once it is on again, it waits for a key frame.
    private var pictureOff = false
    private var keyAsked = false
    let target: Target
    /// Its name, and what it is ("PS5", "PS4", "Game computer").
    var name: String {
        switch target {
        case .console(let c), .away(let c, _, _, _): return c.name.isEmpty ? (c.ps5 ? "PS5" : "PS4") : c.name
        case .gameComputer(let g, _, _): return g.name.isEmpty ? "Game computer" : g.name
        }
    }
    var label: String {
        switch target {
        case .console(let c), .away(let c, _, _, _): return c.ps5 ? "PS5" : "PS4"
        case .gameComputer: return "Game computer"
        }
    }
    var isComputer: Bool { if case .gameComputer = target { return true }; return false }
    /// A console, not a game computer (General › Closing the stream, Reconnect by itself).
    var console: Bool { !isComputer }
    /// One's own console away from home, through PSN.
    var away: Bool { if case .away = target { return true }; return false }
    private var gc: OpaquePointer?
    private var kind = Int32(CT_CONTROLLER_NONE)
    let video = VideoLayer()
    var onRumble: ((Int, Int) -> Void)?
    var volume: Float = 1 { didSet { audio.setVolumes(game: volume, voices: 1, music: 1) } }
    /// Its sound; while it is shared, friends' voices and the host's microphone too (HostShare).
    let audio: AudioOut
    private let height: Int32
    private let fps: Int32
    private let lock = NSLock()
    private var handle: OpaquePointer?
    private var closed = false
    /// A start runs (blocking, not under the lock): close() asks it to give up, and it is freed after.
    private var starting = false
    // ---- the rest of what the desktop does with one's own (ctown.h)
    /// A console's codec and bit rate (Settings › Stream quality); nil: H.265 where it has it, the resolution's own rate.
    private let quality: OwnSettings.Quality?
    /// Wake up & play: a console resting, woken first.
    private let wakeFirst: Bool
    /// A game computer: its settings, the adapters that wake it where it sleeps, the controllers it plugs in at the start.
    private let own: OwnSettings?
    private let gcWake: String
    private let players: Int
    /// The microphone (the console's, or a game computer's "ControlTogether microphone") on from the start.
    private let micAtStart: Bool
    /// Wake up & play: it is woken now, played once it is up (a console resting, a game computer asleep).
    @Published private(set) var waking = false
    /// It was woken for this session (the words when it does not come).
    @Published private(set) var woken = false
    /// A game computer's mode (1 Game Mode, 2 Desktop Mode, 0 none), a switch under way, what it can do (CT_GC_FEATURE_*).
    @Published private(set) var gcMode = 0
    @Published private(set) var gcSwitching = 0
    @Published private(set) var gcFeatures: UInt32 = 0
    /// The microphone the console or game computer hears is on; a game computer takes it.
    @Published private(set) var mic = false
    @Published private(set) var takesMic = false
    /// Steam's games there (Start a game…): nil while asked, with why there are none.
    @Published private(set) var games: [(appid: UInt32, name: String)]? = []
    @Published private(set) var gamesProblem = ""
    /// A short notice from it (it cannot restart now, a game did not start), shown for a moment.
    @Published var notice = ""
    /// The connection is weak (the core's "weak", the rule of every app and the page): the desktop's "Weak connection" note.
    @Published private(set) var weak = false
    /// The console's login PIN, entered for it when it asks (Your consoles › PIN); "" none.
    private let savedPin: String
    /// Weak connection (Settings): the loss told to the console, a fresh picture after a failed repair (the warning's
    /// share is the core's, ct_set_weak_warning).
    private let lossReported: Int
    private let freshPicture: Bool
    // The desktop's notices when it does not answer or does not switch
    private var powerAsked: Int32 = 0
    private var switchAsked = false
    private var switchSeen = false
    private var padsNote = ""
    private var kindsSaid = false

    /// `audio`: an earlier session's sound to go on with (a console woken in the room that stayed).
    init(target: Target, height: Int, fps: Int, audio: AudioOut? = nil, quality: OwnSettings.Quality? = nil, wakeFirst: Bool = false,
         own: OwnSettings? = nil, gcWake: String = "", players: Int = 1, micAtStart: Bool = false, savedPin: String = "",
         lossReported: Int = 5, freshPicture: Bool = false) {
        self.audio = audio ?? AudioOut()
        self.target = target
        self.height = Int32(height)
        self.fps = Int32(fps)
        self.quality = quality
        self.wakeFirst = wakeFirst
        self.own = own
        self.gcWake = gcWake
        self.players = players
        self.micAtStart = micAtStart
        self.savedPin = savedPin
        self.lossReported = lossReported
        self.freshPicture = freshPicture
        video.onNeedKeyframe = { [weak self] in
            self?.withHandle { ct_console_request_keyframe($0) }
            self?.withComputer { ct_gc_request_keyframe($0) }
        }
    }

    private func withHandle(_ f: (OpaquePointer) -> Void) {
        lock.lock()
        defer { lock.unlock() }
        if let h = handle, !closed { f(h) }
    }

    /// What the picture shows now, for a public room's picture in the list: the next key frame, asked for now.
    func still(_ done: @escaping (CGImage?) -> Void) {
        video.nextStill(done)
        withHandle { ct_console_request_keyframe($0) }
        withComputer { ct_gc_request_keyframe($0) }
    }

    /// A game computer while playing (the stream menu's Bit rate, the desktop's room panel): kbit/s, 0 Auto,
    /// from now on; false where it keeps its own (before 1.0.0).
    @discardableResult
    func setBitrate(_ kbps: Int) -> Bool {
        var taken = false
        withComputer { taken = ct_gc_set_bitrate($0, Int32(kbps)) != 0 }
        return taken
    }

    private func withComputer(_ f: (OpaquePointer) -> Void) {
        lock.lock()
        defer { lock.unlock() }
        if let g = gc, !closed { f(g) }
    }

    private func publish(_ change: @escaping (ConsoleSession) -> Void) {
        DispatchQueue.main.async { change(self) }
    }

    private static func of(_ user: UnsafeMutableRawPointer?) -> ConsoleSession {
        Unmanaged<ConsoleSession>.fromOpaque(user!).takeUnretainedValue()
    }

    func begin() {
        let hdr = Hdr.consoleWanted // asked of the screen here, on the main thread
        Thread.detachNewThread { [self] in
            var cb = ct_callbacks()
            cb.user = Unmanaged.passUnretained(self).toOpaque()
            cb.video_config = { user, codec, _, _, data, size in
                guard let data else { return }
                ConsoleSession.of(user).video.configure(codec: codec, data: Data(bytes: data, count: size))
            }
            cb.video_frame = { user, data, size, key, _ in
                guard let data else { return }
                let s = ConsoleSession.of(user)
                // General › While streaming › On this device: no picture here (friends still get it); back on, from a key frame
                if PlaySettings.noPicture {
                    s.pictureOff = true
                    return
                }
                if s.pictureOff {
                    if key == 0 {
                        if !s.keyAsked {
                            s.keyAsked = true
                            DispatchQueue.global().async { s.video.onNeedKeyframe?() }
                        }
                        return
                    }
                    s.pictureOff = false
                    s.keyAsked = false
                }
                s.video.frame(Data(bytes: data, count: size), key: key != 0)
            }
            cb.audio = { user, stream, pcm, frames, channels, rate in
                guard let pcm else { return }
                // On this device: no sound here (friends' voices still play)
                if stream == Int32(CT_STREAM_GAME) && PlaySettings.noSound { return }
                ConsoleSession.of(user).audio.play(stream: stream, pcm, frames: Int(frames), channels: Int(channels), rate: Double(rate))
            }
            cb.rumble = { user, left, right in ConsoleSession.of(user).publish { $0.onRumble?(Int(left), Int(right)) } }
            cb.haptics = { _, pcm, frames, rate in
                guard let pcm else { return }
                PadHaptics.shared.play(pcm, frames: Int(frames), rate: Int(rate))
            }
            cb.console = { user, json in
                guard let json, let data = String(cString: json).data(using: .utf8),
                      let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any] else { return }
                let s = ConsoleSession.of(user)
                switch o["event"] as? String ?? "" {
                case "connected":
                    s.publish {
                        $0.played = true
                        $0.waking = false
                        $0.state = .playing
                        // "Console microphone on at the start" (a game computer: once it says it takes one)
                        if $0.micAtStart && (!$0.isComputer || $0.takesMic) { $0.setMic(true) }
                    }
                case "psn": s.publish { $0.step = o["step"] as? String ?? "" }
                case "pin":
                    // Its login PIN saved (Your consoles › PIN): entered for it, unless it was wrong (as the desktop's)
                    let incorrect = o["incorrect"] as? Bool ?? false
                    s.publish {
                        if $0.savedPin.count == 4 && !incorrect { $0.loginPin($0.savedPin) } else { $0.state = .pin(incorrect: incorrect) }
                    }
                case "led", "triggers", "player", "intensity": s.publish { $0.onEffect?(o) }
                case "quit":
                    s.publish {
                        let error = o["error"] as? Bool ?? true
                        $0.lost = error && $0.played && !$0.sleepAsked
                        $0.state = .ended(why: o["reason"] as? String ?? "", error: error)
                    }
                case "waking": s.publish { $0.woken = true; $0.waking = true }
                case "awake": s.publish { $0.waking = false }
                case "modes":
                    let pads = o["pads"] as? Int ?? 0
                    let problem = o["padsProblem"] as? String ?? ""
                    s.publish {
                        $0.gcMode = o["mode"] as? Int ?? 0
                        let switching = o["switching"] as? Int ?? 0
                        if switching != 0 { $0.switchSeen = true }
                        $0.gcSwitching = switching
                        $0.gcFeatures = UInt32(o["features"] as? Int ?? 0)
                        let takes = o["takesMic"] as? Bool ?? false
                        if takes && !$0.takesMic && $0.micAtStart && $0.played && !$0.mic { $0.takesMic = true; $0.setMic(true) }
                        $0.takesMic = takes
                        // The controllers there, in the desktop's notices: a PlayStation controller plugged in as an Xbox one (once),
                        // or none for the players (when it changes)
                        if pads > 0 && !problem.isEmpty && !$0.kindsSaid {
                            $0.kindsSaid = true
                            $0.notice = "\($0.name) plays your PlayStation controller as an Xbox controller. \"Set up controllers\" there once changes that."
                        }
                        let none = pads == 0 ? problem : ""
                        if none != $0.padsNote {
                            $0.padsNote = none
                            if !none.isEmpty { $0.notice = "\($0.name) has no controllers for the players: you and your friends watch there. \(none)" }
                        }
                    }
                case "games":
                    let list = (o["games"] as? [[String: Any]] ?? []).map { (appid: UInt32($0["appid"] as? Int ?? 0), name: $0["name"] as? String ?? "") }
                    let problem = o["problem"] as? String ?? ""
                    s.publish { $0.games = list; $0.gamesProblem = problem }
                case "launch":
                    let ok = o["ok"] as? Bool ?? false
                    let op = o["op"] as? Int ?? 0
                    let text = o["text"] as? String ?? ""
                    s.publish {
                        $0.notice = !ok ? "Steam did not start it on \($0.name): \(text)"
                            : op == 2 ? "Big Picture opens on \($0.name)." : "Steam starts the game on \($0.name)."
                    }
                case "power":
                    // Sleep, restart or shut down: done, the session ends with it; or why not, in the desktop's words
                    let doing = o["doing"] as? Bool ?? false
                    let action = o["action"] as? Int ?? 0
                    let why = o["text"] as? String ?? ""
                    s.publish {
                        $0.powerAsked = 0
                        guard !doing else { return }
                        $0.notice = action == 1 ? "\($0.name) cannot go to sleep from here: \(why)"
                            : action == 2 ? "\($0.name) cannot restart from here: \(why)" : "\($0.name) cannot shut down from here: \(why)"
                    }
                default: break
                }
            }
            cb.ended = { user, reason in
                ConsoleSession.of(user).publish {
                    if case .ended = $0.state { return }
                    $0.state = .ended(why: reason == Int32(CT_END_REMOVED) ? "Someone else took it over." : "\($0.name) is gone.", error: true)
                }
            }
            var error = [CChar](repeating: 0, count: 256)
            switch target {
            case .console(let console):
                // As Settings › Stream quality says; else H.265 where the console has it (a PS5), HDR where this screen shows it
                let codec = quality?.codec ?? Int32(console.ps5 ? (hdr ? CT_CODEC_H265_HDR : CT_CODEC_H265) : CT_CODEC_H264)
                guard let h = ct_console_new(console.host, console.ps5 ? 1 : 0, console.registration, height, fps, codec, &cb, &error, error.count) else {
                    let why = String(cString: error)
                    publish { $0.state = .ended(why: why.isEmpty ? "The session could not start." : why, error: true) }
                    return
                }
                ct_console_set_bitrate(h, Int32(quality?.kbps ?? 0))
                ct_console_set_link(h, Int32(lossReported), freshPicture ? 1 : 0)
                if wakeFirst { ct_console_wake_first(h) } // Wake up & play: woken first, played once it is up
                lock.lock()
                if closed { lock.unlock(); ct_console_free(h); return }
                handle = h
                starting = true
                lock.unlock()
                // Waking it first takes some seconds: not under the lock (close() asks it to give up)
                let ok = ct_console_connect(h, &error, error.count) != 0
                if finishStart() { ct_console_free(h); audio.stop(); return }
                if !ok {
                    let why = String(cString: error)
                    publish { $0.state = .ended(why: why.isEmpty ? "The session could not start." : why, error: true) }
                    return
                }
            case .away(let console, let duid, let accountId, let token):
                let codec = quality?.codec ?? Int32(console.ps5 ? CT_CODEC_H265 : CT_CODEC_H264)
                let access: String
                do { access = try token() } catch {
                    let why = error.localizedDescription
                    publish { $0.state = .ended(why: why, error: true) }
                    return
                }
                guard let h = ct_console_new_psn(access, accountId, duid, console.ps5 ? 1 : 0, height, fps, codec, &cb, &error, error.count) else {
                    let why = String(cString: error)
                    publish { $0.state = .ended(why: why.isEmpty ? "The session could not start." : why, error: true) }
                    return
                }
                ct_console_set_bitrate(h, Int32(quality?.kbps ?? 0))
                ct_console_set_link(h, Int32(lossReported), freshPicture ? 1 : 0)
                lock.lock()
                if closed { lock.unlock(); ct_console_free(h); return }
                handle = h
                starting = true
                lock.unlock()
                // The way through PSN first, some seconds: not under the lock
                let ok = ct_console_connect(h, &error, error.count) != 0
                if finishStart() { ct_console_free(h); audio.stop(); return }
                if !ok {
                    let why = String(cString: error)
                    publish { $0.state = .ended(why: why.isEmpty ? "The session could not start." : why, error: true) }
                    return
                }
            case .gameComputer(let g, let appId, let appName):
                guard let h = ct_gc_new(g.address, appId, appName, g.pairing, height, fps, &cb, &error, error.count) else {
                    let why = String(cString: error)
                    publish { $0.state = .ended(why: why.isEmpty ? "The session could not start." : why, error: true) }
                    return
                }
                // As Settings › Stream quality › Game computers says, sharing what was chosen for it, woken first where it sleeps
                if let own {
                    let codecs = own.gcCodecs()
                    ct_gc_set_quality(h, Int32(own.gcBitrate), codecs, own.gcHdrAsked(codecs) ? 1 : 0, own.gcMatchScreen ? 1 : 0)
                    ct_gc_set_target(h, own.gcTarget(g.id))
                }
                if !gcWake.isEmpty { ct_gc_set_wake(h, gcWake) }
                ct_gc_set_players(h, Int32(max(1, min(4, players))))
                lock.lock()
                if closed { lock.unlock(); ct_gc_free(h); return }
                gc = h
                starting = true
                lock.unlock()
                // Until its picture starts: not under the lock
                let ok = ct_gc_connect(h, &error, error.count) != 0
                if finishStart() { ct_gc_free(h); audio.stop(); return }
                if !ok {
                    let why = String(cString: error)
                    publish { $0.state = .ended(why: why.isEmpty ? "The game computer did not let us in." : why, error: true) }
                    return
                }
            }
            while true {
                Thread.sleep(forTimeInterval: 1)
                lock.lock()
                guard !closed, handle != nil || gc != nil else { lock.unlock(); return }
                var buf = [CChar](repeating: 0, count: 256)
                if let h = handle { ct_console_stats_json(h, &buf, buf.count) } else if let g = gc { ct_gc_stats_json(g, &buf, buf.count) }
                lock.unlock()
                if let data = String(cString: buf).data(using: .utf8), let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any] {
                    let loss = (o["loss"] as? NSNumber)?.doubleValue ?? -1
                    let weak = (o["weak"] as? NSNumber)?.boolValue ?? false
                    let st = Stats(rtt: o["rtt"] as? Int ?? 0, fps: (o["fps"] as? NSNumber)?.doubleValue ?? 0, kbps: (o["kbps"] as? NSNumber)?.doubleValue ?? 0,
                                   lost: o["lost"] as? Int ?? 0, recovered: o["recovered"] as? Int ?? 0, loss: loss, weak: weak)
                    publish {
                        $0.stats = st
                        // "Weak connection", the desktop's and the page's rule: the core's (coplay/weaknote.h)
                        $0.weak = weak
                    }
                }
            }
        }
    }

    /// After a start outside the lock: whether it was left meanwhile (then close() only asked it to give
    /// up, and the caller frees it).
    private func finishStart() -> Bool {
        lock.lock()
        starting = false
        let gone = closed
        lock.unlock()
        return gone
    }

    /// The kind of controller in hand (a game computer plugs in the same).
    func setController(_ k: Int32) { kind = k }

    /// The fingers on the controller's touchpad (two places; id -1 for none), and its motion (nil: it lies still).
    func setTouches(_ t: [ct_touch]) {
        guard t.count >= 2 else { return }
        t.withUnsafeBufferPointer { b in
            withHandle { ct_console_set_touches($0, b.baseAddress) }
            withComputer { ct_gc_set_touches($0, b.baseAddress) }
        }
    }

    func setMotion(_ m: ct_motion?) {
        withHandle { h in if var m { ct_console_set_motion(h, &m) } else { ct_console_set_motion(h, nil) } }
        withComputer { g in if var m { ct_gc_set_motion(g, &m) } else { ct_gc_set_motion(g, nil) } }
    }

    /// Shares what it plays with a host on this device (HostShare).
    func shareWith(_ host: OpaquePointer) {
        withHandle { ct_host_share_console(host, $0) }
        withComputer { ct_host_share_gc(host, $0) }
    }

    /// Its desktop from here (a game computer): the pointer at x, y (0...65535), buttons, the wheel's step, keys held.
    func desktop(buttons: Int, x: Int, y: Int, wheelY: Int, keys: [UInt8]) {
        withComputer { g in
            keys.withUnsafeBufferPointer { ct_gc_desktop(g, Int32(buttons), Int32(x), Int32(y), Int32(wheelY), 0, $0.baseAddress, $0.count, 0) }
        }
    }

    /// The DualSense's light bar and adaptive triggers, as the game sets them (JSON events).
    var onEffect: (([String: Any]) -> Void)?

    /// The desktop's "Disconnect controller": your controllers stop playing until you connect them again.
    @Published private(set) var controllerOff = false

    func setControllerOff(_ off: Bool) {
        controllerOff = off
        if off { setPad(PadState()) }
    }

    func setPad(_ state: PadState) {
        let p = controllerOff ? PadState() : state
        var gpad = ct_pad()
        gpad.buttons = p.buttons
        gpad.l2 = p.l2
        gpad.r2 = p.r2
        gpad.left_x = p.lx
        gpad.left_y = p.ly
        gpad.right_x = p.rx
        gpad.right_y = p.ry
        let k = kind
        withComputer { ct_gc_set_pad($0, &gpad, k) }
        withHandle { h in
            var pad = ct_pad()
            pad.buttons = p.buttons
            pad.l2 = p.l2
            pad.r2 = p.r2
            pad.left_x = p.lx
            pad.left_y = p.ly
            pad.right_x = p.rx
            pad.right_y = p.ry
            ct_console_set_pad(h, &pad)
        }
    }

    func loginPin(_ pin: String) {
        withHandle { ct_console_login_pin($0, pin) }
        state = .connecting
    }

    func sleep() {
        sleepAsked = true
        withHandle { ct_console_sleep($0) }
        withComputer { _ = ct_gc_power($0, 1) }
    }

    // ---- the rest of what the desktop's stream menu does with it

    /// The microphone the console hears (or a game computer's "ControlTogether microphone"), on or off: the desktop's microphone button.
    func setMic(_ on: Bool) {
        withHandle { ct_console_set_mic($0, on ? 1 : 0, on ? 0 : 1) }
        withComputer { ct_gc_set_mic($0, on ? 1 : 0, 0) }
        mic = on
        if on {
            audio.onConsoleMic = { [weak self] pcm, frames, rate in
                self?.withHandle { ct_console_mic($0, pcm, frames, Int32(rate)) }
                self?.withComputer { ct_gc_mic($0, pcm, frames, Int32(rate)) }
            }
        }
        audio.consoleMicrophone(on)
        if !on { audio.onConsoleMic = nil }
    }

    /// A game computer: sleep (1), restart (2) or shut down (3); it answers with a "power" event, or the desktop's notice after 10 s.
    func power(_ action: Int32) {
        var asked = false
        withComputer { asked = ct_gc_power($0, action) != 0 }
        guard asked else { return }
        powerAsked = action
        // No answer at all: it never heard (the session goes on)
        DispatchQueue.main.asyncAfter(deadline: .now() + 10) { [weak self] in
            guard let self, self.powerAsked == action, self.state == .playing else { return }
            self.powerAsked = 0
            self.notice = "\(self.name) did not answer. Its log there says why (journalctl --user -u psrpt-host)."
        }
    }

    /// A SteamOS game computer: to Game Mode (1) or Desktop Mode (2); the desktop's notice when it does not start switching.
    func switchMode(_ mode: Int32) {
        var asked = false
        withComputer { ct_gc_switch_mode($0, mode); asked = true }
        guard asked else { return }
        switchAsked = true
        switchSeen = false
        DispatchQueue.main.asyncAfter(deadline: .now() + 8) { [weak self] in
            guard let self, self.switchAsked else { return }
            self.switchAsked = false
            if !self.switchSeen && self.state == .playing {
                self.notice = "\(self.name) did not switch modes. Its log there says why (journalctl --user -u psrpt-host)."
            }
        }
    }

    /// Steam's games there, for Start a game… (the answer: games).
    func listGames() {
        var asked = false
        withComputer { asked = ct_gc_list_games($0) != 0 }
        if asked {
            games = nil
            gamesProblem = ""
        }
    }

    /// Big Picture (0) or a Steam game there.
    func launch(_ appid: UInt32) { withComputer { _ = ct_gc_launch($0, appid) } }

    /// Several controllers in hand, each its own player on a game computer (player 1 first).
    func setPads(_ players: [(PadState, Int32)]) {
        guard !players.isEmpty else { return }
        let off = controllerOff
        var pads = players.map { player -> ct_pad in
            let p = off ? (PadState(), player.1) : player
            var c = ct_pad()
            c.buttons = p.0.buttons
            c.l2 = p.0.l2
            c.r2 = p.0.r2
            c.left_x = p.0.lx
            c.left_y = p.0.ly
            c.right_x = p.0.rx
            c.right_y = p.0.ry
            return c
        }
        var kinds = players.map { $0.1 }
        withComputer { g in
            pads.withUnsafeMutableBufferPointer { p in
                kinds.withUnsafeMutableBufferPointer { k in ct_gc_set_pads(g, p.baseAddress, k.baseAddress, p.count) }
            }
        }
    }

    /// `keepSound`: its sound goes on, for the session that follows it (the room that stayed).
    func close(keepSound: Bool = false) {
        // The console's microphone is this session's: the one that follows opens its own
        audio.onConsoleMic = nil
        if keepSound && mic { audio.consoleMicrophone(false) }
        lock.lock()
        guard !closed else { lock.unlock(); return }
        closed = true
        let h = handle
        let g = gc
        let waiting = starting
        handle = nil
        gc = nil
        lock.unlock()
        // A start still waiting gives up, and its thread frees it once it returned
        if waiting {
            if let g { ct_gc_cancel(g) }
            if let h { ct_console_cancel(h) }
        }
        DispatchQueue.global().async { [audio] in
            if !waiting {
                if let h { ct_console_free(h) }
                if let g { ct_gc_free(g) }
            }
            if !keepSound { audio.stop() }
        }
    }
}

// ------------------------------------------------------------------ views

// The start page's cards of your consoles and game computers: ConsoleGrid.swift

/**
 Registering this app with a console, once, as the desktop's page (RegistDialog): three steps in the order they are done,
 the PlayStation account, the page on the console, the number it shows (or none, where the account knows the console).
 What the app knows by itself is behind More. Signed in to PSN and PSN knows the console as the page opens: the desktop's
 question first, whether it registers by itself. Opened from the Host page, it goes back there.
 */
struct RegisterView: View {
    @EnvironmentObject var model: AppModel
    let console: FoundConsole
    @State private var pin = ""
    @State private var account = ""
    /// Its address, and which console it is (for a PS4 its system software, as the registration knows it: 1000 for 8.0 or
    /// newer, 900 for 7.x): what the network said of it until another is chosen under More.
    @State private var address: String
    @State private var ps5: Bool
    @State private var target: Int32
    /// The passcode of the user on the console, entered for them from then on; "" none.
    @State private var loginPin = ""
    /// The rest of the fields: shown at once where the address is still missing.
    @State private var more: Bool
    @State private var signingIn = false
    @State private var signInError = ""
    /// Look it up by my PSN name: its field under the step.
    @State private var lookUp = false
    /// Registering with the number, or by itself through PSN (the desktop's "Register by itself"), and why that did not work:
    /// each said where it was pressed.
    @State private var busy = false
    @State private var error = ""
    @State private var autoBusy = false
    @State private var autoError = ""
    /// Change: the account's field under More gets the focus.
    @FocusState private var accountFocus: Bool
    /// The desktop's question, until it is answered with "Register by hand": then the page with its steps.
    @State private var asking: Bool
    @ObservedObject private var away = PsnAway.shared
    @ObservedObject private var streamer = Streamer.shared

    init(console: FoundConsole) {
        self.console = console
        _address = State(initialValue: console.host)
        _ps5 = State(initialValue: console.ps5)
        _target = State(initialValue: console.target)
        _more = State(initialValue: console.host.isEmpty)
        _asking = State(initialValue: PsnAway.shared.registerDuid(for: console) != nil)
    }

    private var name: String { console.name.isEmpty ? (ps5 ? "PS5" : "PS4") : console.name }
    private var host: String { address.trimmingCharacters(in: .whitespacesAndNewlines) }
    private var signedIn: Bool { Psn.isAccountId(account) }
    private var typed: Bool { pin.count == 8 }
    private var working: Bool { busy || autoBusy }
    private var ready: Bool {
        !working && !host.isEmpty && typed && signedIn && (loginPin.isEmpty || loginPin.count == 4)
    }
    /// The PSN account signed in here knows this console (the one found, not another address typed): no number needed.
    private var known: Bool {
        RegisterTest.known || (host == console.host && ps5 == console.ps5 && away.registerDuid(for: console) != nil)
    }

    var body: some View {
        Group {
            if asking {
                question
            } else {
                page
            }
        }
        .onAppear {
            account = model.consoleStore.accountId
            if RegisterTest.ready || RegisterTest.known { account = "AAECAwQFBgc=" }
            if RegisterTest.ready { pin = "12345678" }
        }
        .sheet(isPresented: $signingIn) {
            PsnSignInPage(close: { signingIn = false }) { result in
                signingIn = false
                switch result {
                case .success(let id): take(id)
                case .failure(let e): signInError = e.localizedDescription
                }
            }
        }
    }

    /// The account, signed in to or looked up: kept for the next console too.
    private func take(_ id: String) {
        account = id
        model.consoleStore.accountId = id
        signInError = ""
        lookUp = false
    }

    private func startSignIn() {
        signInError = ""
        signingIn = true
    }

    /// Signed in to PSN and PSN knows it: it registers by itself, without the number; as the desktop asks it first.
    private var question: some View {
        CtDialogLayer(spec: DialogSpec(
            title: autoBusy ? "Registering \(name)…" : "Register it by itself?",
            text: console.ps5 ? "With your PSN account the app registers the console by itself. Or register it by hand, with the number the console shows."
                : "With your PSN account the app registers the console by itself, if it is the main PS4 of that account. Or register it by hand, with the number the console shows.",
            kicker: "Your consoles", icon: "console",
            primary: autoBusy ? "Registering…" : "Register by itself", onPrimary: registerByItself,
            secondary: "Register by hand", onSecondary: { if !autoBusy { asking = false; autoError = "" } },
            onDismiss: { if !autoBusy { model.registering = nil } }, cancelIsSecondary: false, primaryEnabled: !autoBusy
        )) {
            problem(autoError)
            if autoBusy { ProgressView().tint(Ct.focus) }
        }
    }

    private var page: some View {
        CtPage(title: console.name.isEmpty ? "Register a console" : "Set up \(name)", button: working ? "Registering…" : "Register", buttonEnabled: ready,
               back: { model.registering = nil }, press: { if ready { register() } }) {
            signIn
            if known { knownHere }
            onTheConsole
            theNumber
            moreButton
            if more { moreCard }
            Text("Needed once per console.").font(Ct.font(13)).foregroundColor(Ct.textDim).padding(.leading, 4)
        }
    }

    // ---- 1: the PlayStation account

    private var signIn: some View {
        RegisterStep(number: 1, done: signedIn, title: "Sign in to PlayStation") {
            if signedIn {
                HStack(alignment: .top, spacing: 12) {
                    RegisterWords(text: "Done: the app has your account ID, never your password.")
                    Button("Change") {
                        withAnimation(.easeOut(duration: 0.15)) { more = true }
                        // Shown first
                        DispatchQueue.main.asyncAfter(deadline: .now() + 0.2) { accountFocus = true }
                    }
                    .buttonStyle(PillButtonStyle(kind: "ghost", small: true)).fixedSize()
                }
            } else {
                RegisterWords(text: "On Sony's own page: the app gets your account ID, never your password.")
                Flow(spacing: 8) {
                    Button("Sign in", action: startSignIn).buttonStyle(PillButtonStyle(kind: "primary", small: true))
                    Button("Look it up by my PSN name") { lookUp.toggle() }.buttonStyle(PillButtonStyle(kind: "ghost", small: true))
                }
                if lookUp { RegisterLookUp(found: take) }
            }
            problem(signInError)
        }
    }

    // ---- the account knows this console: no number needed

    private var knownHere: some View {
        RegisterStep(number: 2, title: "Your account knows this console") {
            RegisterWords(text: ps5 ? "The app registers it by itself. Or use the number below."
                          : "The app registers it by itself, if it is the main PS4 of your account. Or use the number below.")
            HStack(spacing: 12) {
                Button(autoBusy ? "Registering…" : "Register by itself", action: registerByItself)
                    .buttonStyle(PillButtonStyle(kind: "primary", small: true)).disabled(working)
                if autoBusy { ProgressView().tint(Ct.focus) }
            }
            problem(autoError)
        }
    }

    /// What did not work, in red.
    @ViewBuilder private func problem(_ why: String) -> some View {
        if !why.isEmpty { Text(why).font(Ct.font(14)).foregroundColor(Ct.bad).fixedSize(horizontal: false, vertical: true) }
    }

    // ---- 2: where the console shows the number

    private var onTheConsole: some View {
        let path = ps5 ? ["Settings", "System", "Remote Play", "Enable Remote Play: on", "Link Device"]
            : ["Settings", "Remote Play Connection Settings", "Enable Remote Play: on", "Add Device"]
        return RegisterStep(number: known ? 0 : 2, title: ps5 ? "On the PS5, open this page" : "On the PS4, open this page") {
            Flow(spacing: 8) {
                ForEach(Array(path.enumerated()), id: \.offset) { i, stop in
                    HStack(spacing: 8) {
                        MenuKeycap(text: stop)
                        if i < path.count - 1 { CtIcon(name: "chevron-right", color: Ct.textDim).frame(width: 13, height: 13) }
                    }
                    .frame(height: 28)
                }
            }
            RegisterWords(text: "It shows an 8-digit number, valid for a few minutes.")
        }
    }

    // ---- 3: the number

    private var theNumber: some View {
        RegisterStep(number: known ? 0 : 3, done: typed, title: "Type the number here") {
            FormField(prompt: "8 digits", text: $pin, keyboard: .numberPad, big: true, secure: streamer.on) { if ready { register() } }
                .accessibilityLabel("Number from the console")
                .onChange(of: pin) { v in let d = String(v.filter(\.isNumber).prefix(8)); if d != v { pin = d } }
            if busy {
                HStack(spacing: 12) {
                    ProgressView().tint(Ct.focus)
                    Text("Registering the console…").font(Ct.font(14)).foregroundColor(Ct.textSoft)
                }
            }
            problem(error)
        }
    }

    // ---- everything the app usually knows by itself

    private var moreButton: some View {
        Button { withAnimation(.easeOut(duration: 0.15)) { more.toggle() } } label: {
            IconLabel(text: "More: address, PS4, login PIN", icon: more ? "chevron-down" : "chevron-right")
        }
        .buttonStyle(PillButtonStyle(kind: "ghost", small: true))
    }

    private var moreCard: some View {
        VStack(alignment: .leading, spacing: 14) {
            RegisterField(label: "Console address") {
                FormField(prompt: "IP address or host name", text: $address, keyboard: .numbersAndPunctuation, secure: streamer.on)
            }
            RegisterField(label: "Console") {
                Segmented(items: ["PS5", "PS4"], chosen: ps5 ? 0 : 1) {
                    ps5 = $0 == 0
                    // The one the network showed keeps what it said of itself
                    target = ps5 == console.ps5 ? console.target : ps5 ? 1000100 : 1000
                }
            }
            // The PS4 registers differently by its system software
            if !ps5 {
                RegisterField(label: "PS4 system software") {
                    Segmented(items: ["8.0 or newer", "7.0 to 7.55"], chosen: target == 900 ? 1 : target == 0 || target == 1000 ? 0 : -1) {
                        target = $0 == 1 ? 900 : 1000
                    }
                    Text("The version is in Settings → System → System Information on the PS4. This app registers a PS4 from 7.0 on.").font(Ct.font(12)).foregroundColor(Ct.textDim)
                        .fixedSize(horizontal: false, vertical: true)
                }
            }
            RegisterField(label: "PSN account ID") {
                FormField(prompt: "Filled in by signing in", text: $account, keyboard: .asciiCapable, secure: streamer.on)
                    .focused($accountFocus)
                if signedIn {
                    Button("Sign in again", action: startSignIn).buttonStyle(PillButtonStyle(kind: "ghost", small: true))
                }
            }
            RegisterField(label: "Login PIN, if you use one") {
                FormField(prompt: "4 digits, or empty", text: $loginPin, keyboard: .numberPad, secure: streamer.on)
                    .onChange(of: loginPin) { v in let d = String(v.filter(\.isNumber).prefix(4)); if d != v { loginPin = d } }
            }
        }
        .padding(20)
        .frame(maxWidth: .infinity, alignment: .leading)
        .background(RoundedRectangle(cornerRadius: 20, style: .continuous).fill(Ct.card))
        .overlay(RoundedRectangle(cornerRadius: 20, style: .continuous).stroke(Ct.line, lineWidth: 1))
    }

    // ---- registering

    /// Registered: kept under the id the network shows for it, which is its network card's number; with the login PIN typed
    /// here, which the app enters from then on (as Your consoles › PIN saves it).
    private func keep(_ c: FoundConsole, _ answer: String) {
        let o = answer.data(using: .utf8).flatMap { try? JSONSerialization.jsonObject(with: $0) as? [String: Any] } ?? [:]
        let nick = o["nickname"] as? String ?? ""
        let id = c.host == console.host ? console.consoleId : (o["mac"] as? String ?? "").uppercased()
        let mine = MyConsole(consoleId: id, host: c.host, name: nick.isEmpty ? c.name : nick, ps5: c.ps5, registration: answer)
        if loginPin.count == 4 { model.own.setConsolePin(mine, loginPin) }
        model.keepConsole(mine)
    }

    /// Through PSN, without the PIN: blocking up to a minute, off the main thread.
    private func registerByItself() {
        guard !working else { return }
        autoBusy = true
        autoError = ""
        let c = console
        DispatchQueue.global().async {
            let result = Result { try PsnAway.shared.register(c) }
            DispatchQueue.main.async {
                autoBusy = false
                switch result {
                case .success(let answer): keep(c, answer)
                case .failure(let e): autoError = e.localizedDescription
                }
            }
        }
    }

    private func register() {
        busy = true
        error = ""
        let id = account.trimmingCharacters(in: .whitespacesAndNewlines)
        model.consoleStore.accountId = id
        // As the network showed it, or as typed under More: another address is another console, without its name
        let same = host == console.host && ps5 == console.ps5
        let c = FoundConsole(host: host, name: same ? console.name : "", ps5: ps5, target: target, state: console.state, consoleId: "", running: "")
        let digits = pin
        DispatchQueue.global().async {
            var out = [CChar](repeating: 0, count: 1024)
            var why = [CChar](repeating: 0, count: 256)
            let ok = ct_console_register(c.host, c.ps5 ? 1 : 0, c.target, id, digits, &out, out.count, &why, why.count) != 0
            let answer = String(cString: out)
            let reason = String(cString: why)
            DispatchQueue.main.async {
                busy = false
                if ok { keep(c, answer) } else { error = reason }
            }
        }
    }
}

/// Look it up by my PSN name, as the desktop's page (PSNLoginDialog's look-up): the account's id without signing in.
private struct RegisterLookUp: View {
    let found: (String) -> Void
    @State private var name = ""
    @State private var looking = false
    @State private var problem = ""
    @ObservedObject private var streamer = Streamer.shared

    var body: some View {
        let typed = name.trimmingCharacters(in: .whitespacesAndNewlines)
        VStack(alignment: .leading, spacing: 8) {
            Text("Looks up the account ID that belongs to a PSN online ID, without logging in. It works only if your PSN privacy settings let anyone find you when they search.")
                .font(Ct.font(14)).foregroundColor(Ct.textDim).lineSpacing(2).fixedSize(horizontal: false, vertical: true)
            FormField(prompt: "Your PSN name", text: $name, keyboard: .asciiCapable, secure: streamer.on, submit: look)
                .onChange(of: name) { v in if v.count > 32 { name = String(v.prefix(32)) } }
            Button(action: look) { IconLabel(text: looking ? "Looking…" : "Look up", icon: "search") }
                .buttonStyle(PillButtonStyle(kind: "primary", small: true)).disabled(looking || typed.isEmpty)
            if !problem.isEmpty {
                Text("That did not work: \(problem)").font(Ct.font(14)).foregroundColor(Ct.bad).fixedSize(horizontal: false, vertical: true)
            }
        }
    }

    private func look() {
        let id = name.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !id.isEmpty, !looking else { return }
        looking = true
        problem = ""
        Task { @MainActor in
            do {
                let account = try await Psn.lookUp(id)
                looking = false
                found(account)
            } catch {
                looking = false
                problem = error.localizedDescription
            }
        }
    }
}

/// The tests' pictures of the steps (--page register-ready: signed in and the number typed; register-known: the account
/// knows the console), without a sign-in and without a network.
private enum RegisterTest {
    static let ready = GridTest.asked == "register-ready"
    static let known = GridTest.asked == "register-known"
}

/// One step of the page: its number (0: none, for another way to do the same), or a tick once it is done; its title, what it takes.
private struct RegisterStep<Content: View>: View {
    let number: Int
    var done = false
    let title: String
    @ViewBuilder let content: Content

    var body: some View {
        HStack(alignment: .top, spacing: 14) {
            ZStack {
                if done {
                    Circle().fill(Color(hex: 0x1F9D6F))
                    CtIcon(name: "check").frame(width: 16, height: 16)
                } else if number > 0 {
                    Circle().fill(Color(hex: 0x8C52FF).opacity(0.22))
                    Text("\(number)").font(Ct.font(15, .heavy)).foregroundColor(Color(hex: 0xD9C9FF))
                }
            }
            .frame(width: 32, height: 32)
            .accessibilityHidden(true)
            VStack(alignment: .leading, spacing: 10) {
                Text(title).font(Ct.font(17, .heavy)).foregroundColor(Ct.text).fixedSize(horizontal: false, vertical: true)
                    .frame(minHeight: 32, alignment: .leading)
                    .accessibilityValue(done ? "Done" : "")
                content
            }
            .frame(maxWidth: .infinity, alignment: .leading)
        }
        .padding(.horizontal, 18).padding(.vertical, 16)
        .frame(maxWidth: .infinity, alignment: .leading)
        .background(RoundedRectangle(cornerRadius: 20, style: .continuous).fill(Ct.card))
        .overlay(RoundedRectangle(cornerRadius: 20, style: .continuous).stroke(Ct.line, lineWidth: 1))
    }
}

/// A line of a step.
private struct RegisterWords: View {
    let text: String
    var body: some View {
        Text(text).font(Ct.font(14)).foregroundColor(Ct.textSoft).lineSpacing(2).fixedSize(horizontal: false, vertical: true)
            .frame(maxWidth: .infinity, alignment: .leading)
    }
}

/// A field under More with its label.
private struct RegisterField<Content: View>: View {
    let label: String
    @ViewBuilder let content: Content
    var body: some View {
        VStack(alignment: .leading, spacing: 8) {
            FormLabel(label)
            content
        }
    }
}

/// Log in to PSN as the desktop's page (PSNLoginDialog): Sony's own page under the app's title bar, Back leaves it.
struct PsnSignInPage: View {
    let close: () -> Void
    let done: (Result<String, Error>) -> Void

    var body: some View {
        CtPage(title: "Log in to PSN", header: "Sony's own page: this app gets your account ID, never your password", width: 760, scrolls: false, back: close) {
            PsnSignInView(done: done)
                .clipShape(RoundedRectangle(cornerRadius: 18, style: .continuous))
                .frame(maxWidth: .infinity, maxHeight: .infinity)
        }
    }
}

/// Sony's own sign-in page; its redirect's code becomes the tokens and the account id, kept for
/// away from home too (PsnAway).
struct PsnSignInView: UIViewRepresentable {
    let done: (Result<String, Error>) -> Void

    func makeCoordinator() -> Coordinator { Coordinator(done: done) }

    func makeUIView(context: Context) -> WKWebView {
        let v = WKWebView(frame: .zero, configuration: WKWebViewConfiguration())
        v.navigationDelegate = context.coordinator
        v.load(URLRequest(url: Psn.loginURL))
        return v
    }

    func updateUIView(_ uiView: WKWebView, context: Context) {}

    final class Coordinator: NSObject, WKNavigationDelegate {
        let done: (Result<String, Error>) -> Void
        init(done: @escaping (Result<String, Error>) -> Void) { self.done = done }

        func webView(_ webView: WKWebView, decidePolicyFor action: WKNavigationAction, decisionHandler: @escaping (WKNavigationActionPolicy) -> Void) {
            guard let url = action.request.url, url.absoluteString.hasPrefix(Psn.redirect) else {
                decisionHandler(.allow)
                return
            }
            decisionHandler(.cancel)
            let code = URLComponents(url: url, resolvingAgainstBaseURL: false)?.queryItems?.first { $0.name == "code" }?.value ?? ""
            guard !code.isEmpty else { return done(.failure(Psn.Failure(errorDescription: "Signing in did not finish."))) }
            Task {
                do {
                    let r = try await Psn.signIn(code: code)
                    await MainActor.run {
                        PsnAway.shared.keep(accountId: r.accountId, tokens: r.tokens) // for away from home too
                        done(.success(r.accountId))
                    }
                } catch { await MainActor.run { done(.failure(error)) } }
            }
        }
    }
}

/// Playing on one's own console: the picture, the touch controls or a controller, a small menu.
struct ConsolePlayView: View {
    @EnvironmentObject var model: AppModel
    @ObservedObject var session: ConsoleSession
    @ObservedObject var pads: Pads
    @State private var menu = false
    @State private var touch = true
    /// The statistics: 0 off, 1 one line of what Settings chose, 2 every number (as the desktop's stats button steps; kept).
    @State private var stats = 0
    @State private var pin = ""
    @State private var desktop = false
    @State private var setupOpen = false
    /// The room's chat big, while shared.
    @State private var chatOpen = false
    /// Start a game… (Steam's games there), and the questions before modes and power.
    @State private var gamesOpen = false
    @State private var asking: OwnAsk?
    /// The game's volume in the dock (Settings keeps it); the custom renderer settings from Placebo….
    @State private var volume = 100
    @State private var placebo = false

    /// Where the card for the first friend may be over the game now (FirstFriend.swift); nil while something is in front of it.
    private var friendCardPlace: FirstFriendPlace? {
        guard model.hostShare != nil, session.state == .playing, session.gcSwitching == 0 else { return nil }
        if menu || chatOpen || setupOpen || desktop { return nil }
        return touch && !pads.inUse ? .touch : .free
    }

    /// The menu can open: while it plays, and while the console sleeps in a room that stays.
    private var menuReachable: Bool { session.state == .playing || model.roomAsleep }

    var body: some View {
        ZStack {
            Color.black.ignoresSafeArea()
            VideoView(video: session.video).ignoresSafeArea()
            // General › While streaming › On this device (SessionViews.swift)
            if session.state == .playing { PictureOffNote(shared: model.hostShare != nil) }
            // The pointer hidden over the game while nothing is open over it (Settings › Mouse pointer, Picture.swift)
            PointerHider(active: session.state == .playing && !menu && !chatOpen && !setupOpen).frame(width: 0, height: 0)
            if desktop && session.state == .playing {
                DesktopLayer(ratio: 16 / 9, send: { b, x, y, w, k in session.desktop(buttons: b, x: x, y: y, wheelY: w, keys: k) },
                             done: { desktop = false })
            } else if session.state == .playing && touch && !pads.inUse && !menu {
                TouchControls(playstation: !session.isComputer) { model.setTouch($0) }.ignoresSafeArea()
                CtIconButton(icon: "more", label: "Menu", size: 44) { menu = true }
                    .frame(maxHeight: .infinity, alignment: .top).padding(.top, 64)
            } else if session.state == .playing {
                Color.clear.contentShape(Rectangle()).onTapGesture { if !(touch && pads.touched()) { menu.toggle() } }
            }
            // As for a friend's session: one line of what Settings chose, or every number; while
            // shared, the guests too, as the desktop's statistics (HostTurns.swift)
            if stats > 0, let s = session.stats, !(stats == 1 && compactLine(s).isEmpty) {
                VStack(alignment: .leading, spacing: 4) {
                    Text(stats == 1 ? compactLine(s)
                         : String(format: "%.1f frames a second\n%d ms there and back\n%.2f Mbit/s\n%d frames lost, %d repaired", s.fps, s.rtt, s.kbps / 1000, s.lost, s.recovered))
                        .font(.system(size: 12, weight: .medium)).foregroundColor(.white)
                        .padding(.horizontal, 8).padding(.vertical, 4)
                        .background(RoundedRectangle(cornerRadius: 8).fill(Color.black.opacity(0.55)))
                    if let h = model.hostShare { GuestStatsOverlay(host: h, settings: model.settings) }
                }
                .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .topLeading).padding(12)
            }
            // A game computer switching modes: the session stays, the picture comes back (the menu goes over it)
            OwnSwitchingOverlay(session: session) { menu = true }
            switch session.state {
            case .connecting:
                centre {
                    ProgressView().tint(Ct.focus)
                    Text(!session.waking ? "Connecting to \(session.name)…" : session.isComputer ? "Waking \(session.name)" : "Waking \(session.name)…")
                        .font(Ct.font(17, .semibold)).foregroundColor(Ct.text).padding(.top, 14)
                    // Wake up & play, in the desktop's words, with its steps
                    if session.waking {
                        Text(session.isComputer ? "It was asleep: the app woke it over the network. It connects by itself as soon as it is up."
                             : "A console in rest mode takes a few seconds to wake.")
                            .font(Ct.font(14)).foregroundColor(Ct.textSoft).multilineTextAlignment(.center).padding(.top, 6)
                        Text(session.isComputer ? "Waking it  ›  Reaching it  ›  Starting the picture" : "Waking it  ›  Reaching the console  ›  Starting the picture")
                            .font(Ct.font(12)).foregroundColor(Ct.textDim).padding(.top, 4)
                    }
                    if session.away {
                        // As the desktop's PSN view: over the internet, its three steps
                        Text("Over the internet, through PSN. This takes a few seconds.")
                            .font(Ct.font(14)).foregroundColor(Ct.textSoft).padding(.top, 6)
                        Text(session.step == "console" ? "Linking the console…" : session.step == "connecting" ? "Connecting to it…" : "Reaching PSN…")
                            .font(Ct.font(12)).foregroundColor(Ct.textDim).padding(.top, 4)
                    }
                    Button("Cancel") { model.leaveConsole() }.buttonStyle(CtButtonStyle(primary: false)).padding(.top, 14)
                }
            case .pin(let incorrect):
                // The desktop's passcode box (Dialogs.swift) over the waiting picture
                PasscodeDialog(consoleName: session.name, incorrect: incorrect, logIn: { session.loginPin($0) }, cancel: { model.leaveConsole() })
            case .ended where model.roomAsleep:
                // The room stays while the console sleeps: friends wait in it, and wake it where the host lets them
                // The desktop's words (its stream view), with the button where it names the stream menu's keys
                centre {
                    Text(model.roomWaking ? "Waking the console…" : "The console is asleep").font(Ct.font(22, .bold)).foregroundColor(Ct.text)
                    Text(model.roomWaking ? "The room stays while it wakes." : "The room stays. To play on, wake the console.")
                        .font(Ct.font(14)).foregroundColor(Ct.textSoft).multilineTextAlignment(.center)
                        .padding(.top, 6).padding(.bottom, 14)
                    Flow(spacing: 8) {
                        if !model.roomWaking { Button("Wake the console") { model.wakeRoomConsole() }.buttonStyle(CtButtonStyle()) }
                        if model.hostShare != nil { Button("Friends here") { menu = true }.buttonStyle(CtButtonStyle(primary: false)) }
                        Button("Leave") { model.leaveConsole() }.buttonStyle(CtButtonStyle(primary: false))
                    }
                }
            case .ended(let why, let error):
                centre {
                    Text(session.away && !session.played ? "Couldn't connect over the internet"
                         : session.woken && !session.played && !session.isComputer ? "The console didn’t wake up"
                         : error ? "The session ended" : "The session is over")
                        .font(Ct.font(22, .bold)).foregroundColor(Ct.text)
                    Text(why).font(Ct.font(14)).foregroundColor(Ct.textSoft).padding(.top, 6).padding(.bottom, 14)
                    Button(session.woken && !session.played && !session.isComputer ? "Back to your consoles" : "Back") { model.leaveConsole() }
                        .buttonStyle(CtButtonStyle())
                }
            case .playing:
                EmptyView()
            }
            OwnNotice(session: session)
            // At the top in the middle, as a guest's (PlayNotes.swift), the desktop's and the page's: out of the statistics' corner
            WeakConnectionNote(session: session)
                .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .top)
                .padding(.top, 58).allowsHitTesting(false)
            if let h = model.hostShare, !menu, !setupOpen {
                // Friends' webcams over the game while it is shared, as in a session (the display shows them where it runs)
                if model.hud == nil {
                    HostCams(host: h).frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .topTrailing)
                        .padding(.top, 12).padding(.trailing, 12).allowsHitTesting(false)
                }
                // Somebody knocks: a note on the game picture, as the desktop's, with Let in and No on it
                KnockNote(host: h) { menu = true }
            }
            if menu && menuReachable { ownMenu }
            // The room's chat big, at the side (the whole screen on an iPhone upright)
            if chatOpen, let h = model.hostShare { ChatSidePanel(source: h) { chatOpen = false } }
        }
        .animation(.easeOut(duration: 0.2), value: chatOpen)
        .onAppear {
            stats = model.settings.statsLevel
            volume = model.settings.gameVolume
            if session.state == .playing { shareIfAsked(session.state) }
        }
        // Host… on the start page chose it: its sharing page opens by itself once it plays (as the desktop's Host page)
        .onChange(of: session.state) { st in shareIfAsked(st) }
        // Set elsewhere (the companion on another device): what is kept is read again
        .onReceive(PlaySettings.shared.$version.dropFirst()) { _ in
            stats = model.settings.statsLevel
            volume = model.settings.gameVolume
        }
        // Sharing stopped: its chat goes with it
        .onChange(of: model.hostShare == nil) { gone in if gone { chatOpen = false } }
        .ownAsk($asking, session: session,
                wakes: model.playingComputer.map { !model.own.gcWake($0.id).isEmpty } ?? false,
                friends: model.hostShare.map { h in h.players.contains { !$0.host } } ?? false)
        .sheet(isPresented: $gamesOpen) {
            GcGamesSheet(session: session) { gamesOpen = false }
        }
        .fullScreenCover(isPresented: $placebo) { RendererSheet() }
        // General › Stream menu on the controller's buttons and ⌘O open and close the menu here too; the controller
        // then moves around it (PadFocus), from Back to game as on the desktop
        .onReceive(model.playAsks.$menuToggle.dropFirst()) { _ in
            guard menuReachable, !setupOpen, model.stopAsk == nil else { return }
            chatOpen = false
            menu.toggle()
            if menu { DispatchQueue.main.async { PadFocus.shared.focus("menu.back") } }
        }
        // The viewers' chat opened (from the menu's Go live): the menu gives way to it
        .onReceive(LiveStream.shared.$chatPage) { if $0 != nil { menu = false } }
        .onChange(of: menu || chatOpen) { open in
            model.menuFront = open
            model.front = open
        }
        .onDisappear {
            model.menuFront = false
            model.front = false
        }
        .overlay {
            if setupOpen {
                ZStack {
                    Color.black.opacity(0.5).ignoresSafeArea()
                    ShareSetupView(kind: session.shareKind, start: { choice in
                        setupOpen = false
                        model.startSharing(choice)
                        menu = true
                    }, cancel: { setupOpen = false },
                    playing: model.playingSeen?.running ?? "", titleId: model.playingSeen?.titleId ?? "")
                }
            }
        }
        .modifier(FirstFriendSpot(place: friendCardPlace))
        .statusBarHidden(true)
        .persistentSystemOverlays(.hidden)
    }

    // MARK: - the menu

    /**
     One's own console's or game computer's menu, as the desktop's stream menu for its host
     (StreamMenu.swift): Hosting on…, Go live, Back to game and End session along the top; the room
     while it is shared (HostRoomPanel), else Share with friends; sound, quality, the controller, the
     overlays and the game computer's own in the dock.
     */
    private var ownMenu: some View {
        let playing = session.state == .playing
        let s = session.stats
        let shared = model.hostShare != nil
        return StreamMenu(
            connection: ConnectionInfo(text: !playing ? "\(session.name) is asleep" : shared ? "Hosting on \(session.name)" : "Connected to \(session.name)",
                                       waiting: !playing || session.gcSwitching != 0,
                                       mbps: playing ? s.map { $0.kbps / 1000 } : nil,
                                       loss: playing ? s.flatMap { $0.loss >= 0 ? $0.loss : nil } : nil,
                                       dropped: max(0, s?.dropped ?? 0)),
            exitText: "End session", cap: menuCap(padInUse: pads.inUse),
            onClose: { menu = false },
            // General › Closing the stream: asks first, or puts it to rest, as set (App.swift)
            onExit: { model.askLeaveConsole() },
            exits: {
                GoLivePill()
                ClipPill { menu = false }
            },
            below: { LivePanel() },
            panel: { ownPanel },
            dock: { ownDock })
    }

    @ViewBuilder private var ownPanel: some View {
        if let h = model.hostShare {
            HostRoomPanel(host: h, openChat: { menu = false; chatOpen = true }, stop: { menu = false; model.stopSharing() })
        } else {
            PanelHeader(title: "Play Together", line: "Only you play now.")
            Text("Share it: friends join with the app or in a web browser, play along with their own controllers, talk and use the webcam.")
                .font(Ct.font(13)).foregroundColor(Ct.textSoft).fixedSize(horizontal: false, vertical: true)
            Button { menu = false; setupOpen = true } label: { IconLabel(text: "Share with friends", icon: "people") }
                .buttonStyle(CtButtonStyle())
                .padFocus("own.share") { menu = false; setupOpen = true }
            Flow(spacing: 8) {
                PanelPill(text: "Friends", icon: "people", id: "own.friends") { menu = false; model.openFriends() }
            }
        }
    }

    @ViewBuilder private var ownDock: some View {
        let playing = session.state == .playing
        let there = session.name
        if playing {
            VolumeGroup(volume: volume) { v in
                volume = v
                model.settings.gameVolume = v
                session.volume = Float(v) / 100
            }
            DockLine()
            QualityGroup { menu = false; placebo = true }
            // A game computer's bit rate while playing (the desktop's room panel has it): 1.0.0 and newer take it at once
            if session.isComputer && session.gcFeatures & UInt32(CT_GC_FEATURE_RATE) != 0 {
                GcBitrateMenu(session: session, own: model.own)
            }
            ControllerMenu(settings: model.settings, onControllers: { menu = false; model.openSettings(at: "controllers") },
                           onKeys: { menu = false; model.openKeys() }, onCompanion: { menu = false; model.openSettings(at: "companion") })
            if model.hud != nil && model.hostShare != nil {
                OverlaysMenu(onArrange: { menu = false; model.hud?.arrange() }, onOptions: { menu = false; model.hud?.options() },
                         onSources: { menu = false; LiveStream.shared.openSettings("sources") })
            }
        }
        LiveDockMenus()
        if playing {
            DockLine()
            // The console's own microphone; a game computer's "ControlTogether microphone" where it has one
            if !session.isComputer || session.takesMic {
                DockButton(icon: session.mic ? "mic" : "mic-off",
                           tip: session.isComputer ? (session.mic ? "Microphone on \(there): on" : "Microphone on \(there): off")
                               : (session.mic ? "Console mic on" : "Console mic off"),
                           checked: session.mic, id: "dock.mic") { session.setMic(!session.mic) }
            }
            let many = session.isComputer && model.padPlayers.count > 1
            let off = session.controllerOff
            DockButton(icon: "gamepad", text: off ? (many ? "Connect controllers" : "Connect controller") : (many ? "Disconnect controllers" : "Disconnect controller"),
                       tip: off ? "Your controller is disconnected: the game gets nothing from it, and nobody sees it. Connect it again to play."
                           : many ? "All controllers here stop playing and leave everybody's display, until you connect them again."
                           : "Your controller stops playing and leaves everybody's display, until you connect it again.",
                       checked: off, id: "dock.controlleroff") { session.setControllerOff(!off) }
            if let aims = model.mouseAimsShown {
                DockButton(icon: "keyboard", text: "Mouse aims",
                           tip: aims ? "While you play, the mouse is caught and aims. This menu lets it go."
                               : "Aim with the mouse and walk with the keys, as in a game on a computer",
                           checked: aims, id: "dock.aims") { model.setMouseAims(!aims) }
            }
            // A SteamOS game computer: to Desktop Mode and back (not while it switches; while its desktop waits for a choice, back to Game Mode)
            if session.isComputer && session.gcMode > 0 {
                let toDesktop = session.gcMode == 1
                DockButton(icon: toDesktop ? "monitor" : "gamepad", text: toDesktop ? "Desktop Mode" : "Game Mode",
                           tip: toDesktop ? "Switch \(there) to Desktop Mode" : "Switch \(there) to Game Mode",
                           enabled: session.gcSwitching == 0 || session.gcSwitching == 3, id: "dock.gcmode") {
                    menu = false
                    asking = .mode(toDesktop: toDesktop)
                }
            }
            let canLaunch = session.isComputer && session.gcFeatures & UInt32(CT_GC_FEATURE_LAUNCH) != 0
            let canPower = session.isComputer && session.gcFeatures & UInt32(CT_GC_FEATURE_POWER) != 0
            if canLaunch || canPower {
                let wakes = model.playingComputer.map { !model.own.gcWake($0.id).isEmpty } ?? false
                DockMenu(icon: "power", text: "Game computer", id: "dock.gc") {
                    if canLaunch {
                        SmEntry(text: "Start Big Picture", detail: "Steam's big screen on \(there)", icon: "tv", id: "gc.bigpicture") {
                            session.launch(0)
                            menu = false
                        }
                        SmEntry(text: "Start a game…", detail: "One of Steam's games installed there", icon: "play", id: "gc.games") {
                            menu = false
                            gamesOpen = true
                        }
                    }
                    if canLaunch && canPower { SmMenuLine() }
                    if canPower {
                        SmEntry(text: "Sleep", detail: wakes ? "Ends the session; the app wakes it next time" : "Ends the session; wake it there to play again",
                                icon: "moon", id: "gc.sleep") { menu = false; asking = .power(1) }
                        SmEntry(text: "Restart", detail: "Ends the session; back in a minute or two", icon: "refresh", id: "gc.restart") {
                            menu = false
                            asking = .power(2)
                        }
                        SmEntry(text: "Shut down", detail: "Ends the session; switch it on there to play again", icon: "power", danger: true, id: "gc.shutdown") {
                            menu = false
                            asking = .power(3)
                        }
                    }
                }
            }
            if session.isComputer {
                DockButton(icon: "remote-desktop", text: "Its desktop", id: "dock.desktop") { menu = false; desktop = true }
            }
            // A console rests from here (a game computer sleeps from its own menu above, asked first)
            if !session.isComputer {
                DockButton(icon: "moon", text: "Put it to rest", tip: "The console goes to rest mode; the session ends", id: "dock.rest") {
                    menu = false
                    session.sleep()
                }
            }
            DockButton(icon: nil, text: touch ? "Hide touch" : "Touch controls", checked: touch, id: "dock.touch") { touch.toggle() }
            StatsButton(level: stats) {
                stats = (stats + 1) % 3
                model.settings.statsLevel = stats
            }
        }
        DockButton(icon: "sliders", tip: "Settings", id: "dock.settings") { menu = false; model.settingsOpen = true }
    }

    /// Host… chose it: once it plays, Share with friends opens (once; it ended before playing: not at all).
    private func shareIfAsked(_ st: ConsoleSession.State) {
        guard model.shareWhenPlaying else { return }
        if st == .playing {
            model.shareWhenPlaying = false
            if model.hostShare == nil {
                menu = false
                setupOpen = true
            }
        } else if case .ended = st {
            model.shareWhenPlaying = false
        }
    }

    private func centre<C: View>(@ViewBuilder _ content: () -> C) -> some View {
        ZStack {
            Ct.ground.opacity(0.92).ignoresSafeArea()
            VStack(spacing: 0) { content() }.padding(24).frame(maxWidth: 480)
        }
    }

    /// The compact line, as the desktop's (ct_stats_line): the items chosen in Settings that apply here.
    private func compactLine(_ s: Stats) -> String {
        var v = ct_stats_values(shown_fps: s.shown, arriving_fps: s.fps, rtt_ms: Double(s.rtt), mbps: s.kbps / 1000,
                                loss_percent: s.loss, frames_lost: Int32(clamping: s.lost), frames_dropped: Int32(clamping: s.dropped),
                                decode_ms: -1, encode_ms: -1)
        var out = [CChar](repeating: 0, count: 256)
        _ = ct_stats_line(&v, UInt32(truncatingIfNeeded: model.settings.statsItems) & ~AppSettings.statsSkipped, &out, out.count)
        return String(cString: out)
    }
}

/// Somebody knocks while one's console or game computer is shared: the desktop's note over the game, with Let in and No on it; a press on its words opens the menu.
struct KnockNote: View {
    @ObservedObject var host: HostShare
    let open: () -> Void

    var body: some View {
        if let k = host.knocked {
            HStack(spacing: 8) {
                Button {
                    host.knocked = nil
                    open()
                } label: {
                    Text(k.words("?") + (k.web && k.more == 0 ? " · from a web browser" : ""))
                        .font(Ct.font(14, .semibold)).foregroundColor(.white).lineLimit(1)
                }
                .buttonStyle(.plain)
                Button("Let in") {
                    host.admit(k, true)
                    host.knocked = nil
                }
                .buttonStyle(CtButtonStyle(h: 14, v: 7))
                Button("No") {
                    host.admit(k, false)
                    host.knocked = nil
                }
                .buttonStyle(CtButtonStyle(primary: false, h: 14, v: 7))
            }
            .padding(.leading, 16).padding(.trailing, 6).padding(.vertical, 6)
            .background(Capsule().fill(Sm.pill))
            .overlay(Capsule().stroke(Ct.wait.opacity(0.55), lineWidth: 1))
            .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .top)
            .padding(.top, 14)
            .task(id: k.id) {
                try? await Task.sleep(nanoseconds: 12_000_000_000)
                if host.knocked?.id == k.id { host.knocked = nil }
            }
        }
    }
}

/// Pairing with a game computer, as the desktop's page (GameComputerPairDialog): it shows an 8-digit PIN on its screen,
/// typed here once.
struct PairView: View {
    @EnvironmentObject var model: AppModel
    let computer: FoundGameComputer
    @State private var pin = ""
    @State private var asked = false
    @State private var shown = true
    @State private var busy = false
    @State private var error = ""

    var body: some View {
        let there = computer.name.isEmpty ? "the game computer" : computer.name
        let ready = !busy && pin.filter(\.isNumber).count == 8
        CtPage(title: "Pair \(there)", header: "Game computer", button: busy ? "Pairing…" : "Pair", buttonEnabled: ready,
               back: { model.pairingComputer = nil }, press: { if ready { pair() } }) {
            FormCard(title: "Type the PIN it shows",
                     text: !asked ? "Asking \(there) to show a PIN…"
                        : shown ? "\(there) shows an 8-digit PIN on its screen now. Type it here to pair this app with it, once."
                        : "Type the 8-digit PIN of \(there) here to pair this app with it, once.",
                     footnote: "On a Steam Deck in Game Mode it shows over the game. No PIN on its screen (closed, or a computer without a desktop)? On that computer, press Show a PIN in its app under Settings › Game computer, or run controltogether-host pair in a terminal or over SSH. The PIN works for 5 minutes.") {
                FormLabel("PIN")
                FormField(prompt: "8 digits", text: $pin, keyboard: .numberPad, big: true) { if ready { pair() } }
                    .onChange(of: pin) { v in let d = String(v.filter(\.isNumber).prefix(8)); if d != v { pin = d } }
                if !error.isEmpty { Text(error).font(Ct.font(14)).foregroundColor(Ct.bad).fixedSize(horizontal: false, vertical: true) }
                HStack(spacing: 14) {
                    Button { error = ""; ask() } label: { IconLabel(text: "Show a new PIN", icon: "refresh") }
                        .buttonStyle(CtButtonStyle(primary: false, h: 16, v: 10))
                    if busy { ProgressView().tint(Ct.focus) }
                }
            }
        }
        .onAppear { ask() }
    }

    private func ask() {
        let c = computer
        let id = model.gcStore.appId
        let name = model.appName
        DispatchQueue.global().async {
            var why = [CChar](repeating: 0, count: 512)
            let shown = ct_gc_ask_pin(c.address, id, name, &why, why.count) != 0
            let reason = String(cString: why)
            DispatchQueue.main.async {
                asked = true
                self.shown = shown
                if !shown { error = reason }
            }
        }
    }

    private func pair() {
        busy = true
        error = ""
        let c = computer
        let id = model.gcStore.appId
        let name = model.appName
        let digits = pin.filter(\.isNumber)
        DispatchQueue.global().async {
            var out = [CChar](repeating: 0, count: 1024)
            var why = [CChar](repeating: 0, count: 512)
            let ok = ct_gc_pair(c.address, id, name, c.id, digits, &out, out.count, &why, why.count) != 0
            let answer = String(cString: out)
            let reason = String(cString: why)
            DispatchQueue.main.async {
                busy = false
                guard ok else { error = reason; return }
                var gname = c.name
                var kind = ""
                var hostId = c.id
                if let data = answer.data(using: .utf8), let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any] {
                    if let n = o["name"] as? String, !n.isEmpty { gname = n }
                    kind = o["kind"] as? String ?? ""
                    if let h = o["hostId"] as? String, !h.isEmpty { hostId = h }
                }
                model.keepComputer(MyGameComputer(id: hostId, address: c.address, name: gname, kind: kind, pairing: answer))
            }
        }
    }
}

/**
 Remote desktop over the picture: the finger is the pointer (where it touches, the pointer is), a
 tap clicks, a touch held half a second clicks with the right button; the wheel by its buttons; a
 field below types on the computer. `send(buttons, x, y, wheelY, keys)` with x, y 0...65535.
 */
struct DesktopLayer: View {
    let ratio: CGFloat
    let send: (Int, Int, Int, Int, [UInt8]) -> Void
    let done: () -> Void
    @State private var text = ""
    @State private var last = (0, 0)
    @State private var started: Date?
    @State private var moved: CGFloat = 0

    var body: some View {
        ZStack(alignment: .bottom) {
            GeometryReader { geo in
                let w = min(geo.size.width, geo.size.height * ratio)
                let h = w / ratio
                Color.white.opacity(0.001)
                    .frame(width: w, height: h)
                    .position(x: geo.size.width / 2, y: geo.size.height / 2)
                    .gesture(DragGesture(minimumDistance: 0).onChanged { v in
                        if started == nil { started = Date(); moved = 0 }
                        let p = (Int(max(0, min(1, v.location.x / w)) * 65535), Int(max(0, min(1, v.location.y / h)) * 65535))
                        moved = max(moved, abs(v.translation.width) + abs(v.translation.height))
                        last = p
                        send(0, p.0, p.1, 0, [])
                    }.onEnded { _ in
                        let held = Date().timeIntervalSince(started ?? Date())
                        if moved < 12 {
                            // A tap: a click; a touch held half a second: the right button
                            send(held > 0.5 ? 2 : 1, last.0, last.1, 0, [])
                            send(0, last.0, last.1, 0, [])
                        }
                        started = nil
                    })
            }
            HStack(spacing: 8) {
                TextField("", text: $text, prompt: Text("Type on the computer").foregroundColor(Ct.textDim))
                    .font(Ct.font(15)).foregroundColor(Ct.text).textInputAutocapitalization(.never).autocorrectionDisabled()
                    .padding(10).background(RoundedRectangle(cornerRadius: 10).fill(Ct.field.opacity(0.92)))
                    .onSubmit { type(text + "\n"); text = "" }
                Button("▲") { send(0, last.0, last.1, 120, []) }.buttonStyle(CtButtonStyle(primary: false))
                Button("▼") { send(0, last.0, last.1, -120, []) }.buttonStyle(CtButtonStyle(primary: false))
                Button("Done") { done() }.buttonStyle(CtButtonStyle(primary: false))
            }
            .padding(12)
            .frame(maxWidth: 680)
        }
    }

    /// Typed text as key presses: each character down and up again, with Shift where it needs it (US layout).
    private func type(_ s: String) {
        for c in s {
            guard let u = Self.usage(of: c) else { continue }
            send(0, last.0, last.1, 0, u.1 ? [0xE1, u.0] : [u.0])
            send(0, last.0, last.1, 0, [])
        }
    }

    static func usage(of c: Character) -> (UInt8, Bool)? {
        if let a = c.asciiValue {
            switch a {
            case 97...122: return (UInt8(0x04 + Int(a) - 97), false)
            case 65...90: return (UInt8(0x04 + Int(a) - 65), true)
            case 49...57: return (UInt8(0x1E + Int(a) - 49), false)
            case 48: return (0x27, false)
            case 32: return (0x2C, false)
            case 10: return (0x28, false)
            default: break
            }
        }
        let table: [Character: (UInt8, Bool)] = [
            "-": (0x2D, false), "_": (0x2D, true), "=": (0x2E, false), "+": (0x2E, true), ".": (0x37, false), ">": (0x37, true),
            ",": (0x36, false), "<": (0x36, true), "/": (0x38, false), "?": (0x38, true), ";": (0x33, false), ":": (0x33, true),
            "'": (0x34, false), "\"": (0x34, true), "!": (0x1E, true), "@": (0x1F, true), "#": (0x20, true), "$": (0x21, true),
            "%": (0x22, true), "^": (0x23, true), "&": (0x24, true), "*": (0x25, true), "(": (0x26, true), ")": (0x27, true),
        ]
        return table[c]
    }
}
