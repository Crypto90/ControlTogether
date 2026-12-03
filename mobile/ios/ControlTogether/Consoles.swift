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

/// Looking for consoles on the network while it lives.
final class ConsoleFinder: ObservableObject {
    @Published private(set) var found: [String: FoundConsole] = [:]
    private var handle: OpaquePointer?

    init(address: String = "") {
        handle = ct_finder_new(address, { user, json in
            guard let user, let json, let data = String(cString: json).data(using: .utf8),
                  let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any] else { return }
            let finder = Unmanaged<ConsoleFinder>.fromOpaque(user).takeUnretainedValue()
            let c = FoundConsole(host: o["host"] as? String ?? "", name: o["name"] as? String ?? "", ps5: o["ps5"] as? Bool ?? true,
                                 target: Int32(o["target"] as? Int ?? 0), state: o["state"] as? String ?? "",
                                 consoleId: o["id"] as? String ?? "", running: o["running"] as? String ?? "",
                                 titleId: o["titleId"] as? String ?? "")
            DispatchQueue.main.async { finder.found[c.host] = c }
        }, Unmanaged.passUnretained(self).toOpaque())
    }

    var works: Bool { handle != nil }

    func close() {
        guard let h = handle else { return }
        handle = nil
        DispatchQueue.global().async { ct_finder_free(h) }
    }

    deinit { if let h = handle { ct_finder_free(h) } }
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

/// Looking for game computers every few seconds while it lives.
final class GameComputerFinder: ObservableObject {
    @Published private(set) var found: [String: FoundGameComputer] = [:]
    private var running = true
    private let address: String

    init(address: String = "") {
        self.address = address
        Thread.detachNewThread { [weak self] in
            while let self, self.running {
                var out = [CChar](repeating: 0, count: 16384)
                ct_gc_find(self.address, 800, &out, out.count)
                if let data = String(cString: out).data(using: .utf8), let a = try? JSONSerialization.jsonObject(with: data) as? [[String: Any]] {
                    var map: [String: FoundGameComputer] = [:]
                    for o in a where !(o["openApp"] as? Bool ?? false) {
                        let port = o["port"] as? Int ?? 9413
                        let host = o["address"] as? String ?? ""
                        let g = FoundGameComputer(id: o["id"] as? String ?? "", address: port == 9413 ? host : "\(host):\(port)",
                                                  name: o["name"] as? String ?? "", game: o["game"] as? String ?? "", busy: o["busy"] as? Bool ?? false,
                                                  wake: (o["wake"] as? [String] ?? []).joined(separator: ","), updates: o["updates"] as? Bool ?? false,
                                                  version: o["version"] as? String ?? "", busyWith: o["busyWith"] as? String ?? "",
                                                  system: o["system"] as? String ?? "")
                        map[g.id] = g
                    }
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
    /// The connection loses more than Settings' share now: the desktop's "Weak connection" note.
    @Published private(set) var weak = false
    /// The console's login PIN, entered for it when it asks (Your consoles › PIN); "" none.
    private let savedPin: String
    /// Weak connection (Settings): the warning's share, the loss told to the console, a fresh picture after a failed repair.
    private let weakAt: Int
    private let lossReported: Int
    private let freshPicture: Bool
    private var losses: [Double] = []
    // The desktop's notices when it does not answer or does not switch
    private var powerAsked: Int32 = 0
    private var switchAsked = false
    private var switchSeen = false
    private var padsNote = ""
    private var kindsSaid = false

    /// `audio`: an earlier session's sound to go on with (a console woken in the room that stayed).
    init(target: Target, height: Int, fps: Int, audio: AudioOut? = nil, quality: OwnSettings.Quality? = nil, wakeFirst: Bool = false,
         own: OwnSettings? = nil, gcWake: String = "", players: Int = 1, micAtStart: Bool = false, savedPin: String = "", weakAt: Int = 3,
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
        self.weakAt = weakAt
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
                    let st = Stats(rtt: o["rtt"] as? Int ?? 0, fps: (o["fps"] as? NSNumber)?.doubleValue ?? 0, kbps: (o["kbps"] as? NSNumber)?.doubleValue ?? 0,
                                   lost: o["lost"] as? Int ?? 0, recovered: o["recovered"] as? Int ?? 0, loss: loss)
                    publish {
                        $0.stats = st
                        // "Weak connection", as the desktop's: the loss of the last ten seconds over Settings' share
                        guard loss >= 0 else { return }
                        $0.losses.append(loss)
                        if $0.losses.count > 10 { $0.losses.removeFirst() }
                        $0.weak = $0.losses.reduce(0, +) / Double($0.losses.count) > Double($0.weakAt)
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

/// Your PS5 or PS4, on the start page: looking on the network once asked (iOS asks first whether
/// the app may), the registered consoles always.
struct ConsolesSection: View {
    @EnvironmentObject var model: AppModel
    var body: some View {
        if let f = model.finder {
            Observed(finder: f)
        } else {
            ConsolesCard(found: [:], looking: false)
        }
    }

    private struct Observed: View {
        @ObservedObject var finder: ConsoleFinder
        var body: some View { ConsolesCard(found: finder.found, looking: true) }
    }
}

struct ConsolesCard: View {
    @EnvironmentObject var model: AppModel
    /// Away from home, the registered ones PSN reaches, as the desktop's "Play via PSN" entries for consoles not on the network.
    @ObservedObject private var away = PsnAway.shared
    let found: [String: FoundConsole]
    let looking: Bool
    @State private var address = ""
    @State private var signingIn = false
    @State private var signInError = ""
    /// A console on this network that is not one's own, asked whether to hide it.
    @State private var hiding: FoundConsole?
    /// A console's login PIN, being saved (the card's PIN).
    @State private var pinFor: MyConsole?

    var body: some View {
        CtCard {
            Text("Your PS5 or PS4").font(Ct.font(17, .bold)).foregroundColor(Ct.text)
            Text("Play your own console here, as with Sony's Remote Play: on the same network, or by its address.")
                .font(Ct.font(14)).foregroundColor(Ct.textSoft).padding(.top, 4).padding(.bottom, 10)
            ForEach(model.myConsoles) { c in
                let seen = found.values.first { !c.consoleId.isEmpty && $0.consoleId == c.consoleId } ?? found[c.host]
                // Not on this network and PSN reaches it: away from home (on the network it plays directly)
                let reachable = seen == nil && away.duid(for: c) != nil
                let resting = seen?.state == "standby"
                row(c.name.isEmpty ? (c.ps5 ? "PS5" : "PS4") : c.name,
                    seen?.state == "ready" ? (seen!.running.isEmpty ? "On" : "On · \(seen!.running)")
                        : resting ? "Rest mode"
                        : reachable && looking ? "Through PSN" : "Not seen on this network · \(Streamer.shared.on ? "address hidden" : c.host)", c.ps5) {
                    if reachable {
                        Button("Play via PSN") { model.playConsole(c, away: true) }.buttonStyle(CtButtonStyle())
                    }
                    // Resting: woken first, played once it is up (the desktop's Wake up & play)
                    Button(resting ? "Wake up & play" : "Play") { model.playConsole(c) }.buttonStyle(CtButtonStyle(primary: !reachable))
                    // Not seen here: woken at its address, as the desktop's Wake
                    if seen == nil {
                        Button("Wake") { model.wakeConsole(c) }.buttonStyle(CtButtonStyle(primary: false))
                    }
                    Button("PIN") { pinFor = c }.buttonStyle(CtButtonStyle(primary: false)) // its login PIN, as the desktop's card (Delete: Settings › Your consoles)
                }
            }
            ForEach(found.values.filter { f in !model.myConsoles.contains { ($0.consoleId == f.consoleId && !f.consoleId.isEmpty) || $0.host == f.host } }
                .filter { f in !model.hidden.contains { $0.id == OwnSettings.hiddenId(f) } }
                .sorted { $0.host < $1.host }) { f in
                // Signed in to PSN and PSN knows it: it registers by itself
                row(f.name.isEmpty ? (f.ps5 ? "PS5" : "PS4") : f.name,
                    away.registerDuid(for: f) != nil ? "Automatic registration available · on this network" : "Not registered yet · on this network", f.ps5) {
                    Button("Register") { model.registering = f }.buttonStyle(CtButtonStyle())
                    Button("Hide") { hiding = f }.buttonStyle(CtButtonStyle(primary: false))
                }
            }
            if !looking {
                Button("Look on this network") { model.startFinder(address: "") }.buttonStyle(CtButtonStyle(primary: model.myConsoles.isEmpty))
            } else if model.myConsoles.isEmpty && found.isEmpty {
                Text("Looking on this network… On iPhone and iPad a console is found more surely by its address.")
                    .font(Ct.font(12)).foregroundColor(Ct.textDim)
            }
            HStack(spacing: 8) {
                TextField("", text: $address, prompt: Text("Its address, such as 192.168.1.20").foregroundColor(Ct.textDim))
                    .font(Ct.font(14)).foregroundColor(Ct.text).keyboardType(.numbersAndPunctuation)
                    .textInputAutocapitalization(.never).autocorrectionDisabled()
                    .padding(.horizontal, 12).padding(.vertical, 10)
                    .background(RoundedRectangle(cornerRadius: 10).fill(Ct.field))
                    .overlay(RoundedRectangle(cornerRadius: 10).stroke(Ct.lineStrong, lineWidth: 1))
                Button("Look") { model.startFinder(address: address.trimmingCharacters(in: .whitespaces)) }
                    .buttonStyle(CtButtonStyle(primary: false)).disabled(address.trimmingCharacters(in: .whitespaces).isEmpty)
            }
            .padding(.top, 12)
            // Away from home: signed in to PSN or not (the desktop's Settings › Away from home (PSN))
            if !model.myConsoles.isEmpty || away.signedIn {
                Text("Away from home").font(Ct.font(15, .semibold)).foregroundColor(Ct.text).padding(.top, 16)
                Text(away.signedIn ? "Signed in to PSN. A console registered here that is not on this network plays through PSN: Play via PSN."
                        : "Play the consoles registered here from anywhere, through PSN. Sign in once with the PlayStation account that plays on them.")
                    .font(Ct.font(12)).foregroundColor(Ct.textDim).padding(.top, 2)
                let problem = signInError.isEmpty ? away.note : signInError
                if !problem.isEmpty { Text(problem).font(Ct.font(12)).foregroundColor(Ct.bad).padding(.top, 4) }
                Flow(spacing: 6) {
                    if away.signedIn {
                        Button("Sign out of PSN") { signInError = ""; away.signOut() }.buttonStyle(CtButtonStyle(primary: false))
                    } else {
                        Button("Sign in with PlayStation") { signInError = ""; signingIn = true }.buttonStyle(CtButtonStyle(primary: false))
                    }
                }
                .padding(.top, 8)
            }
        }
        .onAppear { away.update() }
        .onChange(of: away.signedIn) { _ in away.update() }
        .alert("Hide this console?", isPresented: Binding(get: { hiding != nil }, set: { if !$0 { hiding = nil } })) {
            Button("Hide") { if let f = hiding { model.hideConsole(f) }; hiding = nil }
            Button("Cancel", role: .cancel) { hiding = nil }
        } message: {
            Text("You can show it again under Settings › Your consoles › Hidden from the start page.")
        }
        .sheet(item: $pinFor) { c in ConsolePinView(console: c) { pinFor = nil } }
        .sheet(isPresented: $signingIn) {
            PsnSignInView { result in
                signingIn = false
                if case .failure(let e) = result { signInError = e.localizedDescription }
            }
        }
    }

    private func row<B: View>(_ name: String, _ line: String, _ ps5: Bool, @ViewBuilder buttons: () -> B) -> some View {
        VStack(alignment: .leading, spacing: 8) {
            HStack(spacing: 12) {
                Text(ps5 ? "PS5" : "PS4").font(Ct.font(12, .bold)).foregroundColor(Ct.headingSoft)
                    .frame(width: 42, height: 42).background(RoundedRectangle(cornerRadius: 12).fill(Ct.raised))
                VStack(alignment: .leading, spacing: 2) {
                    Text(name).font(Ct.font(15, .semibold)).foregroundColor(Ct.text)
                    Text(line).font(Ct.font(12)).foregroundColor(Ct.textDim)
                }
            }
            Flow(spacing: 6) { buttons() }.padding(.leading, 54)
        }
        .padding(.vertical, 6)
    }
}

/// Registering this app with a console: its eight digits and the PSN account that plays.
struct RegisterView: View {
    @EnvironmentObject var model: AppModel
    let console: FoundConsole
    @State private var pin = ""
    @State private var account = ""
    @State private var signingIn = false
    @State private var busy = false
    @State private var error = ""
    /// Registering through PSN, without the PIN (the desktop's "Register by itself").
    @State private var autoBusy = false
    /// The desktop's question answered with "Register by hand": the PIN's form.
    @State private var byHand = false
    @ObservedObject private var away = PsnAway.shared

    var body: some View {
        ZStack {
            Ct.ground.ignoresSafeArea()
            ScrollView {
                VStack(alignment: .leading, spacing: 12) {
                    // Signed in to PSN and PSN knows it: it registers by itself, without the PIN; as the desktop asks it first
                    if away.registerDuid(for: console) != nil && !byHand {
                        Text("Your consoles").font(Ct.font(12, .bold)).foregroundColor(Ct.headingSoft)
                        Text("Register it by itself?").font(Ct.font(24, .heavy)).foregroundColor(Ct.text)
                        Text(console.ps5 ? "With your PSN account the app registers the console by itself. Or register it by hand, with the number the console shows."
                             : "With your PSN account the app registers the console by itself, if it is the main PS4 of that account. Or register it by hand, with the number the console shows.")
                            .font(Ct.font(14)).foregroundColor(Ct.textSoft).fixedSize(horizontal: false, vertical: true)
                        Flow(spacing: 8) {
                            Button(autoBusy ? "Registering…" : "Register by itself") { registerByItself() }.buttonStyle(CtButtonStyle()).disabled(autoBusy)
                            Button("Register by hand") { byHand = true; error = "" }.buttonStyle(CtButtonStyle(primary: false)).disabled(autoBusy)
                            Button("Cancel") { model.registering = nil }.buttonStyle(CtButtonStyle(primary: false))
                        }
                        if !error.isEmpty { Text(error).font(Ct.font(14)).foregroundColor(Ct.bad) }
                        if autoBusy { ProgressView().tint(Ct.focus) }
                    } else {
                    Text("Register \(console.name.isEmpty ? "the console" : console.name)").font(Ct.font(24, .heavy)).foregroundColor(Ct.text)
                    Text("Once for this device. On the console: Settings › System › Remote Play › Pair device, then type the number it shows.")
                        .font(Ct.font(14)).foregroundColor(Ct.textSoft)
                    field("The console's number (8 digits)", text: $pin, keyboard: .numberPad)
                    Text("Your PlayStation Network account").font(Ct.font(15, .semibold)).foregroundColor(Ct.text).padding(.top, 6)
                    Text(account.isEmpty ? "The console wants to know who plays. Sign in once with PlayStation, or type the account id." : "Its id: \(account)")
                        .font(Ct.font(12)).foregroundColor(Ct.textDim)
                    Button(account.isEmpty ? "Sign in with PlayStation" : "Sign in again") { signingIn = true }
                        .buttonStyle(CtButtonStyle(primary: account.isEmpty))
                    field("Or the account id (such as aBcD1234eFg=)", text: $account, keyboard: .asciiCapable)
                    if !error.isEmpty { Text(error).font(Ct.font(14)).foregroundColor(Ct.bad) }
                    Flow(spacing: 8) {
                        Button(busy ? "Registering…" : "Register") { register() }
                            .buttonStyle(CtButtonStyle()).disabled(busy || pin.filter(\.isNumber).count != 8 || !Psn.isAccountId(account))
                        Button("Cancel") { model.registering = nil }.buttonStyle(CtButtonStyle(primary: false))
                    }
                    if busy { ProgressView().tint(Ct.focus) }
                    }
                }
                .padding(20)
                .frame(maxWidth: 720)
                .frame(maxWidth: .infinity)
            }
        }
        .onAppear { account = model.consoleStore.accountId }
        .sheet(isPresented: $signingIn) {
            PsnSignInView { result in
                signingIn = false
                switch result {
                case .success(let id):
                    account = id
                    model.consoleStore.accountId = id
                    error = ""
                case .failure(let e):
                    error = e.localizedDescription
                }
            }
        }
    }

    private func field(_ prompt: String, text: Binding<String>, keyboard: UIKeyboardType) -> some View {
        TextField("", text: text, prompt: Text(prompt).foregroundColor(Ct.textDim))
            .font(Ct.font(16)).foregroundColor(Ct.text).keyboardType(keyboard)
            .textInputAutocapitalization(.never).autocorrectionDisabled()
            .padding(.horizontal, 12).padding(.vertical, 12)
            .background(RoundedRectangle(cornerRadius: 10).fill(Ct.field))
            .overlay(RoundedRectangle(cornerRadius: 10).stroke(Ct.lineStrong, lineWidth: 1))
    }

    /// Through PSN, without the PIN: blocking up to a minute, off the main thread.
    private func registerByItself() {
        autoBusy = true
        error = ""
        let c = console
        DispatchQueue.global().async {
            let result = Result { try PsnAway.shared.register(c) }
            DispatchQueue.main.async {
                autoBusy = false
                switch result {
                case .success(let answer):
                    var name = c.name
                    if let data = answer.data(using: .utf8), let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any],
                       let nick = o["nickname"] as? String, !nick.isEmpty { name = nick }
                    model.keepConsole(MyConsole(consoleId: c.consoleId, host: c.host, name: name, ps5: c.ps5, registration: answer))
                case .failure(let e):
                    error = e.localizedDescription
                }
            }
        }
    }

    private func register() {
        busy = true
        error = ""
        model.consoleStore.accountId = account
        let c = console
        let digits = pin.filter(\.isNumber)
        let id = account
        DispatchQueue.global().async {
            var out = [CChar](repeating: 0, count: 1024)
            var why = [CChar](repeating: 0, count: 256)
            let ok = ct_console_register(c.host, c.ps5 ? 1 : 0, c.target, id, digits, &out, out.count, &why, why.count) != 0
            let answer = String(cString: out)
            let reason = String(cString: why)
            DispatchQueue.main.async {
                busy = false
                guard ok else { error = reason; return }
                var name = c.name
                if let data = answer.data(using: .utf8), let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any],
                   let nick = o["nickname"] as? String, !nick.isEmpty { name = nick }
                model.keepConsole(MyConsole(consoleId: c.consoleId, host: c.host, name: name, ps5: c.ps5, registration: answer))
            }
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
    @State private var hostOpen = false
    @State private var setupOpen = false
    /// Start a game… (Steam's games there), and the questions before modes and power.
    @State private var gamesOpen = false
    @State private var asking: OwnAsk?

    var body: some View {
        ZStack {
            Color.black.ignoresSafeArea()
            VideoView(video: session.video).ignoresSafeArea()
            // General › While streaming › On this device (SessionViews.swift)
            if session.state == .playing { PictureOffNote(shared: model.hostShare != nil) }
            // The pointer hidden over the game while nothing is open over it (Settings › Mouse pointer, Picture.swift)
            PointerHider(active: session.state == .playing && !menu && !hostOpen && !setupOpen).frame(width: 0, height: 0)
            if desktop && session.state == .playing {
                DesktopLayer(ratio: 16 / 9, send: { b, x, y, w, k in session.desktop(buttons: b, x: x, y: y, wheelY: w, keys: k) },
                             done: { desktop = false })
            } else if session.state == .playing && touch && !pads.inUse {
                TouchControls(playstation: !session.isComputer) { model.setTouch($0) }.ignoresSafeArea()
                Button { menu = true } label: {
                    Image(systemName: "line.3.horizontal").font(.system(size: 18, weight: .semibold)).foregroundColor(.white)
                        .frame(width: 44, height: 44).background(Circle().fill(Color.white.opacity(0.12)))
                }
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
                centre {
                    Text(incorrect ? "That was not the console's login PIN. Again:" : "The console asks for its login PIN.")
                        .font(Ct.font(17, .semibold)).foregroundColor(Ct.text)
                    SecureField("", text: $pin).keyboardType(.numberPad).font(Ct.font(20)).foregroundColor(Ct.text)
                        .padding(10).frame(maxWidth: 200).background(RoundedRectangle(cornerRadius: 10).fill(Ct.field)).padding(.top, 10)
                    Flow(spacing: 8) {
                        Button("OK") { session.loginPin(pin); pin = "" }.buttonStyle(CtButtonStyle()).disabled(pin.count != 4)
                        Button("Leave") { model.leaveConsole() }.buttonStyle(CtButtonStyle(primary: false))
                    }.padding(.top, 12)
                }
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
                        if model.hostShare != nil { Button("Friends here") { hostOpen = true }.buttonStyle(CtButtonStyle(primary: false)) }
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
            if menu && session.state == .playing {
                Color.black.opacity(0.45).ignoresSafeArea().onTapGesture { menu = false }
                PadFocusScroll {
                VStack(alignment: .leading, spacing: 10) {
                    Text(session.name).font(Ct.font(22, .bold)).foregroundColor(Ct.text)
                    Text("Your own \(session.isComputer ? "game computer" : session.label)").font(Ct.font(14)).foregroundColor(Ct.textSoft)
                    // Quality and smoother motion, as the desktop's stream menu (SettingsRendering.swift)
                    StreamPictureMenu()
                    // The controller moves around it too (PadFocus, SessionViews.swift)
                    Flow(spacing: 8) {
                        PadButton(touch ? "Hide touch" : "Touch controls", primary: false, id: "own.touch") { touch.toggle() }
                        PadButton(stats == 0 ? "Stats" : stats == 1 ? "Every number" : "Hide stats", primary: false, id: "own.stats") {
                            stats = (stats + 1) % 3
                            model.settings.statsLevel = stats
                        }
                        if session.isComputer {
                            PadButton("Its desktop", primary: false, id: "own.desktop") { menu = false; desktop = true }
                        }
                    }
                    // Its microphone, a game computer's modes, Steam and power (the desktop's stream menu)
                    OwnMenuExtras(session: session, close: { menu = false }, games: { menu = false; gamesOpen = true },
                                  ask: { menu = false; asking = $0 },
                                  wakes: model.playingComputer.map { !model.own.gcWake($0.id).isEmpty } ?? false,
                                  several: session.isComputer && model.padPlayers.count > 1)
                    Flow(spacing: 8) {
                        PadButton(model.hostShare == nil ? "Share with friends" : "Friends here", id: "own.share") {
                            menu = false
                            if model.hostShare == nil { setupOpen = true } else { hostOpen = true }
                        }
                    }
                    LiveMenuSection(close: { menu = false })
                    Flow(spacing: 8) {
                        PadButton("Back to the game", primary: false, id: "own.back") { menu = false }
                        // A game computer sleeps from its own menu above, asked first
                        if !session.isComputer {
                            PadButton("Put it to rest", primary: false, id: "own.sleep") { menu = false; session.sleep() }
                        }
                        // General › Closing the stream: asks first, or puts it to rest, as set (App.swift)
                        PadButton("Leave", primary: false, id: "own.leave") { model.askLeaveConsole() }
                    }
                }
                .padding(20)
                .frame(maxWidth: 480)
                .background(RoundedRectangle(cornerRadius: 22).fill(Ct.card))
                .padding(20)
                .onAppear { PadFocus.shared.setBack(0) { menu = false } }
                .onDisappear { PadFocus.shared.setBack(0, nil) }
                .frame(maxWidth: .infinity)
                }
            }
            OwnNotice(session: session)
            WeakConnectionNote(session: session)
                .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .topLeading)
                .padding(.leading, 24).padding(.top, stats > 0 ? 120 : 24).allowsHitTesting(false)
        }
        .onAppear { stats = model.settings.statsLevel }
        .ownAsk($asking, session: session,
                wakes: model.playingComputer.map { !model.own.gcWake($0.id).isEmpty } ?? false,
                friends: model.hostShare.map { h in h.players.contains { !$0.host } } ?? false)
        .sheet(isPresented: $gamesOpen) {
            GcGamesSheet(session: session) { gamesOpen = false }
        }
        // General › Stream menu on the controller's buttons and ⌘O open and close the menu here too; the controller
        // then moves around it (PadFocus)
        .onReceive(model.playAsks.$menuToggle.dropFirst()) { _ in
            guard session.state == .playing, !hostOpen, !setupOpen, model.stopAsk == nil else { return }
            menu.toggle()
            if menu { DispatchQueue.main.async { PadFocus.shared.focusFirst() } }
        }
        .onChange(of: menu) { model.menuFront = $0 }
        .onDisappear { model.menuFront = false }
        .overlay {
            if setupOpen {
                ZStack {
                    Color.black.opacity(0.5).ignoresSafeArea()
                    ShareSetupView(kind: session.shareKind, start: { choice in
                        setupOpen = false
                        model.startSharing(choice)
                        hostOpen = true
                    }, cancel: { setupOpen = false },
                    playing: model.playingSeen?.running ?? "", titleId: model.playingSeen?.titleId ?? "")
                }
            } else if hostOpen, let h = model.hostShare {
                ZStack {
                    Color.black.opacity(0.5).ignoresSafeArea()
                    HostPanel(host: h, stop: { hostOpen = false; model.stopSharing() }, close: { hostOpen = false })
                }
            } else if let h = model.hostShare {
                // Friends' webcams over the game while it is shared, as in a session
                HostCams(host: h).frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .topTrailing)
                    .padding(.top, 12).padding(.trailing, 12).allowsHitTesting(false)
                // Somebody knocks: a note on the game picture, as the desktop's; the answer is in the panel
                KnockNote(host: h) { menu = true }
            }
        }
        .statusBarHidden(true)
        .persistentSystemOverlays(.hidden)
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

/// Somebody knocks while one's console or game computer is shared: the desktop's note over the game, for a few seconds (a tap opens the menu).
struct KnockNote: View {
    @ObservedObject var host: HostShare
    let open: () -> Void

    var body: some View {
        if let k = host.knocked {
            Button {
                host.knocked = nil
                open()
            } label: {
                Text("\(k.name.isEmpty ? "?" : k.name) wants to join · open the menu to answer")
                    .font(Ct.font(14, .semibold)).foregroundColor(.white)
                    .padding(.horizontal, 16).padding(.vertical, 9)
                    .background(Capsule().fill(Ct.card.opacity(0.94)))
                    .overlay(Capsule().stroke(Ct.focus.opacity(0.7), lineWidth: 1))
            }
            .buttonStyle(.plain)
            .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .top)
            .padding(.top, 14)
            .task(id: k.id) {
                try? await Task.sleep(nanoseconds: 8_000_000_000)
                if host.knocked?.id == k.id { host.knocked = nil }
            }
        }
    }
}

/// Your game computer (a computer that runs controltogether-host), on the start page.
struct GameComputersSection: View {
    @EnvironmentObject var model: AppModel
    var body: some View {
        if let f = model.gcFinder {
            Observed(finder: f)
        } else if !model.myComputers.isEmpty {
            GameComputersCard(found: [:])
        }
    }

    private struct Observed: View {
        @ObservedObject var finder: GameComputerFinder
        var body: some View { GameComputersCard(found: finder.found) }
    }
}

struct GameComputersCard: View {
    @EnvironmentObject var model: AppModel
    let found: [String: FoundGameComputer]
    @State private var forgetting: MyGameComputer?

    var body: some View {
        if !model.myComputers.isEmpty || !found.isEmpty {
            CtCard {
                Text("Your game computer").font(Ct.font(17, .bold)).foregroundColor(Ct.text)
                Text("A computer that runs ControlTogether's host service: its screen and games here, your controller there.")
                    .font(Ct.font(14)).foregroundColor(Ct.textSoft).padding(.top, 4).padding(.bottom, 10)
                ForEach(model.myComputers) { g in
                    let seen = found[g.id]
                    // Not found, and it said which adapters wake it: asleep, Play wakes it first
                    let asleep = seen == nil && !model.own.gcWake(g.id).isEmpty
                    let outdated = seen.map { olderThanApp($0.version) } ?? false
                    row(g.name.isEmpty ? "Game computer" : g.name,
                        // The desktop's badges: Ready, "%1 plays" or In use, Asleep, Not found; the game it runs; Update available
                        // (streamer mode hides its address)
                        (asleep ? "Asleep" : seen == nil ? "Not found" : seen!.busy ? (seen!.busyWith.isEmpty ? "In use" : "\(seen!.busyWith) plays")
                            : seen!.game.isEmpty ? "Ready" : "Ready · \(seen!.game)") + (outdated ? " · Update available" : "")
                            + " · \(Streamer.shared.on ? "address hidden" : g.address)") {
                        Button(asleep ? "Wake up & play" : "Play") { model.playComputer(g) }.buttonStyle(CtButtonStyle())
                        if outdated {
                            Button("Update") { model.updateComputer(g) }.buttonStyle(CtButtonStyle(primary: false))
                        }
                        Button("What it shares…") { model.sharesFor = g }.buttonStyle(CtButtonStyle(primary: false))
                        Button("Forget") { forgetting = g }.buttonStyle(CtButtonStyle(primary: false))
                    }
                }
                .alert(forgetting.map { "Forget \($0.name.isEmpty ? "the game computer" : $0.name)?" } ?? "",
                       isPresented: Binding(get: { forgetting != nil }, set: { if !$0 { forgetting = nil } })) {
                    Button("Forget", role: .destructive) { if let g = forgetting { model.forgetComputer(g) }; forgetting = nil }
                    Button("Cancel", role: .cancel) { forgetting = nil }
                } message: {
                    Text("To play on it again, pair it again with the PIN it shows.")
                }
                ForEach(found.values.filter { f in !model.myComputers.contains { $0.id == f.id } }.sorted { $0.name < $1.name }) { f in
                    row(f.name.isEmpty ? "Game computer" : f.name, "Not paired yet · \(Streamer.shared.on ? "address hidden" : f.address)") {
                        Button("Pair") { model.pairingComputer = f }.buttonStyle(CtButtonStyle())
                    }
                }
            }
        }
    }

    private func row<B: View>(_ name: String, _ line: String, @ViewBuilder buttons: () -> B) -> some View {
        VStack(alignment: .leading, spacing: 8) {
            HStack(spacing: 12) {
                Text("PC").font(Ct.font(12, .bold)).foregroundColor(Ct.headingSoft)
                    .frame(width: 42, height: 42).background(RoundedRectangle(cornerRadius: 12).fill(Ct.raised))
                VStack(alignment: .leading, spacing: 2) {
                    Text(name).font(Ct.font(15, .semibold)).foregroundColor(Ct.text)
                    Text(line).font(Ct.font(12)).foregroundColor(Ct.textDim)
                }
            }
            Flow(spacing: 6) { buttons() }.padding(.leading, 54)
        }
        .padding(.vertical, 6)
    }
}

/// Pairing with a game computer: it shows a PIN on its screen, typed here.
struct PairView: View {
    @EnvironmentObject var model: AppModel
    let computer: FoundGameComputer
    @State private var pin = ""
    @State private var asked = false
    @State private var busy = false
    @State private var error = ""

    var body: some View {
        ZStack {
            Ct.ground.ignoresSafeArea()
            VStack(alignment: .leading, spacing: 12) {
                Text("Pair with \(computer.name.isEmpty ? "the game computer" : computer.name)").font(Ct.font(24, .heavy)).foregroundColor(Ct.text)
                Text(asked ? "Type the PIN it shows on its screen." : "Asking it to show a PIN…").font(Ct.font(14)).foregroundColor(Ct.textSoft)
                TextField("", text: $pin, prompt: Text("The PIN (8 digits)").foregroundColor(Ct.textDim))
                    .font(Ct.font(18)).foregroundColor(Ct.text).keyboardType(.numberPad)
                    .padding(12).background(RoundedRectangle(cornerRadius: 10).fill(Ct.field))
                    .overlay(RoundedRectangle(cornerRadius: 10).stroke(Ct.lineStrong, lineWidth: 1))
                if !error.isEmpty { Text(error).font(Ct.font(14)).foregroundColor(Ct.bad) }
                Flow(spacing: 8) {
                    Button(busy ? "Pairing…" : "Pair") { pair() }.buttonStyle(CtButtonStyle()).disabled(busy || pin.filter(\.isNumber).count != 8)
                    Button("Ask again") { ask() }.buttonStyle(CtButtonStyle(primary: false))
                    Button("Cancel") { model.pairingComputer = nil }.buttonStyle(CtButtonStyle(primary: false))
                }
                Spacer()
            }
            .padding(20)
            .frame(maxWidth: 720)
        }
        .onAppear { ask() }
    }

    private func ask() {
        let c = computer
        let id = model.gcStore.appId
        let name = model.appName
        DispatchQueue.global().async {
            let shown = ct_gc_ask_pin(c.address, id, name) != 0
            DispatchQueue.main.async {
                asked = true
                if !shown { error = "It shows no PIN. On the computer: controltogether-host pair, or the notification of its service." }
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
            var why = [CChar](repeating: 0, count: 256)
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
