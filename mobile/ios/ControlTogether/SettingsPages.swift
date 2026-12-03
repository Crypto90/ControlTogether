// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The settings after the desktop's Network › Servers, General (streamer mode), notifications'
// words, Sound & Wi-Fi's weak connection and cleaner voice, This device's picture, Setting sets,
// Updates & logs: what they keep, the app's log, the sets, the look for a newer version, and their
// parts of the settings page.

import AVFoundation
import CTCore
import OSLog
import SwiftUI
import UIKit
import UniformTypeIdentifiers

// ==================================================================== what is kept

/// Kept with the other settings (UserDefaults), so that a setting set holds them too.
enum AppOptions {
    private static var d: UserDefaults { .standard }

    static func registerDefaults() {
        d.register(defaults: ["weak_wifi": 3, "voice_clean": true, "log_sanitize": true, "device_height": 1080, "device_fps": 60,
                              "device_kbps": 0, "update_check": true])
    }

    // ---- Network & invites › Servers: "" the project's own, or one's own address
    static var meetServer: String { get { d.string(forKey: "meet_server") ?? "" } set { d.set(newValue.trimmingCharacters(in: .whitespaces), forKey: "meet_server") } }
    /// The list of public rooms: "" the project's, "off", or one's own; one's own waits while switched off.
    static var roomsServer: String { get { d.string(forKey: "rooms_server") ?? "" } set { d.set(newValue.trimmingCharacters(in: .whitespaces), forKey: "rooms_server") } }
    static var roomsServerKept: String { get { d.string(forKey: "rooms_server_kept") ?? "" } set { d.set(newValue, forKey: "rooms_server_kept") } }
    static var pageServer: String { get { d.string(forKey: "page_server") ?? "" } set { d.set(newValue.trimmingCharacters(in: .whitespaces), forKey: "page_server") } }

    /// The address a server's setting stands for ("" when switched off), or nil when it is no address of that kind.
    static func serverUrl(_ kind: Int32, _ setting: String) -> String? {
        var out = [CChar](repeating: 0, count: 512)
        return ct_server_url(kind, setting, &out, out.count) != 0 ? String(cString: out) : nil
    }

    /// The list of public rooms now: "" switched off, nil when one's own is no address.
    static var roomsUrl: String? { serverUrl(Int32(CT_SERVER_ROOMS), roomsServer) }

    /// One's own servers for a host about to start (after ct_host_set_network).
    static func hostServers(_ h: OpaquePointer) {
        _ = ct_host_set_servers(h, meetServer, roomsServer, pageServer)
    }

    // ---- General, notifications, joining
    static var notifyWords: Bool { get { d.bool(forKey: "notify_words") } set { d.set(newValue, forKey: "notify_words") } }
    static var controllerOnly: Bool { get { d.bool(forKey: "controller_only") } set { d.set(newValue, forKey: "controller_only") } }

    // ---- Sound & Wi-Fi
    static var weakWifi: Int { get { d.integer(forKey: "weak_wifi") } set { d.set(max(0, min(100, newValue)), forKey: "weak_wifi") } }
    /// The voice chat's microphone through iOS's voice processing (echo cancelling and noise suppression).
    static var voiceClean: Bool { get { d.bool(forKey: "voice_clean") } set { d.set(newValue, forKey: "voice_clean") } }

    // ---- Updates & logs
    static var logSanitize: Bool { get { d.bool(forKey: "log_sanitize") } set { d.set(newValue, forKey: "log_sanitize") } }
    static var logVerbose: Bool { get { d.bool(forKey: "log_verbose") } set { d.set(newValue, forKey: "log_verbose") } }
    static var updateCheck: Bool { get { d.bool(forKey: "update_check") } set { d.set(newValue, forKey: "update_check") } }

    // ---- This device
    static var deviceHeight: Int { get { d.integer(forKey: "device_height") } set { d.set(newValue, forKey: "device_height") } }
    static var deviceFps: Int { get { d.integer(forKey: "device_fps") } set { d.set(newValue, forKey: "device_fps") } }
    /// kbit/s for each friend: 0 Auto (by the picture), else Fixed, 1 to 100 Mbit/s.
    static var deviceKbps: Int { get { d.integer(forKey: "device_kbps") } set { d.set(max(0, min(100_000, newValue)), forKey: "device_kbps") } }
}

/// Streamer mode, as the screens read it: invites, room codes and addresses are hidden while it is on.
final class Streamer: ObservableObject {
    static let shared = Streamer()
    @Published var on = UserDefaults.standard.bool(forKey: "streamer_mode") {
        didSet { UserDefaults.standard.set(on, forKey: "streamer_mode") }
    }

    /// A secret as shown in streamer mode: its kind stays readable, the rest is dots.
    static func hide(_ text: String) -> String {
        guard shared.on, !text.isEmpty else { return text }
        if let r = text.range(of: "://"), text.distance(from: text.startIndex, to: r.lowerBound) <= 24 {
            return String(text[..<r.upperBound]) + "••••••••••••"
        }
        return "••••••••••••"
    }

    static func hideCode(_ code: String) -> String { shared.on && !code.isEmpty ? "•••• •••• ••••" : code }
}

/// Streamer mode over a field (the own internet address): its text hidden unless it is being typed, as the desktop's.
struct StreamerMasked: ViewModifier {
    let filled: Bool
    @ObservedObject private var streamer = Streamer.shared
    @FocusState private var typing: Bool
    func body(content: Content) -> some View {
        content.focused($typing).overlay {
            if streamer.on && filled && !typing {
                RoundedRectangle(cornerRadius: 9).fill(Ct.field).padding(1)
                    .overlay(alignment: .leading) {
                        Text("••••••••••••").font(Ct.font(15)).foregroundColor(Ct.text).padding(.horizontal, 12)
                    }
                    .allowsHitTesting(false)
            }
        }
    }
}

/// The core's form POST (ct_callbacks.http_post) where no session is (Recent sessions' look).
enum CoreHttp {
    static let post: @convention(c) (UnsafeMutableRawPointer?, UnsafeMutableRawPointer?, UnsafePointer<CChar>?, UnsafePointer<CChar>?, UInt32) -> Int32 = { _, answer, url, body, timeout in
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
        payload.withUnsafeBytes { raw in ct_http_answer(answer, status, raw.bindMemory(to: CChar.self).baseAddress, payload.count) }
        return 1
    }

    /// Whether the host of a session joined before shares it now: 1 open now, 2 not, 0 unknown. Blocks.
    static func recentLook(_ invite: String) -> Int {
        var cb = ct_callbacks()
        cb.http_post = post
        return Int(ct_recent_look(invite, &cb))
    }
}

// ==================================================================== the log

/**
 * The app's log, as the desktop's log folder: what happens (joining, hosting, updates, what went
 * wrong) in a file of its own, the last run's kept too, and what iOS kept of this run's own lines
 * when it is read. "Hide personal details" leaves addresses, invites and IDs out of what is shown
 * and sent; "Detailed logs" writes much more.
 */
enum AppLog {
    private static let queue = DispatchQueue(label: "ct.log")
    private static let logger = Logger(subsystem: "net.gamernova.controltogether", category: "app")
    private static var file: URL?
    private static let started = Date()
    private static let stamp: DateFormatter = {
        let f = DateFormatter()
        f.locale = Locale(identifier: "en_US_POSIX")
        f.dateFormat = "yyyy-MM-dd HH:mm:ss.SSS"
        return f
    }()

    static var folder: URL {
        FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0].appendingPathComponent("logs")
    }

    static func start() {
        guard file == nil else { return }
        _ = started
        try? FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
        let now = folder.appendingPathComponent("controltogether.log")
        let before = folder.appendingPathComponent("controltogether.previous.log")
        try? FileManager.default.removeItem(at: before)
        try? FileManager.default.moveItem(at: now, to: before)
        file = now
        let version = Bundle.main.infoDictionary?["CFBundleShortVersionString"] as? String ?? "?"
        info("ControlTogether \(version) (core \(String(cString: ct_version()))) on \(UIDevice.current.model), \(UIDevice.current.systemName) \(UIDevice.current.systemVersion)")
        NSSetUncaughtExceptionHandler { e in
            AppLog.append("E", "The app stopped: \(e.name.rawValue) \(e.reason ?? "") \(e.callStackSymbols.prefix(20).joined(separator: "\n"))")
        }
    }

    static func info(_ text: String) { write("I", text) }
    static func warn(_ text: String) { write("W", text) }
    /// Only with Detailed logs.
    static func detail(_ text: @autoclosure () -> String) { if AppOptions.logVerbose { write("D", text()) } }

    private static func write(_ level: String, _ text: String) {
        logger.log("\(level, privacy: .public) \(text, privacy: .public)")
        queue.async { append(level, text) }
    }

    fileprivate static func append(_ level: String, _ text: String) {
        guard let file else { return }
        let line = "\(stamp.string(from: Date())) \(level) \(text)\n"
        if let h = try? FileHandle(forWritingTo: file) {
            h.seekToEndOfFile()
            if h.offsetInFile > 512 * 1024 {
                // Too long: its newer half stays
                h.closeFile()
                let all = (try? String(contentsOf: file, encoding: .utf8)) ?? ""
                try? ("… (older lines left out)\n" + all.suffix(256 * 1024) + line).write(to: file, atomically: true, encoding: .utf8)
                return
            }
            h.write(Data(line.utf8))
            h.closeFile()
        } else {
            try? line.write(to: file, atomically: true, encoding: .utf8)
        }
    }

    /// The log to read or send: this run's, what iOS kept of it, the run before; sanitized where asked.
    static func read(sanitize: Bool) -> String {
        let version = Bundle.main.infoDictionary?["CFBundleShortVersionString"] as? String ?? "?"
        var out = "ControlTogether \(version) · \(UIDevice.current.model) · \(UIDevice.current.systemName) \(UIDevice.current.systemVersion)\n\n"
        out += "== This run ==\n"
        out += (try? String(contentsOf: folder.appendingPathComponent("controltogether.log"), encoding: .utf8)) ?? "(empty)\n"
        out += "\n== iOS about this run ==\n" + systemLines()
        if let before = try? String(contentsOf: folder.appendingPathComponent("controltogether.previous.log"), encoding: .utf8) {
            out += "\n== The run before ==\n" + before
        }
        return sanitize ? sanitized(out) : out
    }

    /// The app's own lines that iOS kept for this run (os_log, NSLog).
    private static func systemLines() -> String {
        guard let store = try? OSLogStore(scope: .currentProcessIdentifier),
              let entries = try? store.getEntries(at: store.position(date: started)) else { return "(iOS did not say)\n" }
        var lines: [String] = []
        for case let e as OSLogEntryLog in entries {
            if !AppOptions.logVerbose && e.level.rawValue < OSLogEntryLog.Level.notice.rawValue { continue }
            lines.append("\(stamp.string(from: e.date)) \(e.subsystem) \(e.composedMessage)")
        }
        return lines.suffix(AppOptions.logVerbose ? 2000 : 600).joined(separator: "\n") + "\n"
    }

    private static let patterns: [(String, String)] = [
        (#"(?:controltogether|psrpt|controltogether-relay|psrpt-relay)://\S+"#, "(hidden link)"),
        (#"(https?://\S*?)#\S+"#, "$1#(hidden)"),
        (#"\b(?:[0-9a-fA-F]{2}[:-]){5}[0-9a-fA-F]{2}\b"#, "(device ID)"),
        (#"\b(?:[0-9a-fA-F]{1,4}:){2,7}[0-9a-fA-F]{1,4}\b"#, "(address)"),
        (#"\b(?:\d{1,3}\.){3}\d{1,3}\b"#, "(address)"),
        (#"\b[\w.+-]+@[\w-]+\.[\w.-]+\b"#, "(e-mail)"),
        (#"\b[0-9a-fA-F]{24,}\b"#, "(ID)"),
        (#"\b\d{10,}\b"#, "(number)"),
    ]

    /// What can be sent: addresses, invites and links' keys, e-mail addresses and long IDs left out.
    static func sanitized(_ text: String) -> String {
        var t = text
        for (p, with) in patterns {
            t = t.replacingOccurrences(of: p, with: with, options: .regularExpression)
        }
        return t
    }
}

// ==================================================================== setting sets

/**
 * Setting sets, as the desktop's: complete sets of settings, each with its own consoles, game
 * computers, PSN sign-in, name and picture. The set in use lives in the settings as ever; the
 * others wait as a copy. What belongs to this installation stays with it whatever the set.
 */
enum SettingSets {
    private static var d: UserDefaults { .standard }
    private static let store = UserDefaults(suiteName: "net.gamernova.controltogether.sets") ?? .standard
    /** Who this installation is to hosts and the looks server, what it bought, the film seen: not a set's. */
    static let installation: Set<String> = ["player_id", "owner_token", "installation_seed", "proofs", "intro", "streamer_mode_seen"]
    /// Settings both apps keep under the same names: what a file from the other kind of device brings.
    static let common: Set<String> = ["name", "vol_game", "vol_voice", "vol_music", "meet", "stun", "rumble_level", "stats_level",
                                      "stats_items", "look_kind", "look_colour", "look_colour_ds4", "look_colour_xb", "look_shape",
                                      "supporter_key", "meet_server", "rooms_server", "rooms_server_kept", "page_server", "streamer_mode",
                                      "notify_words", "weak_wifi", "controller_only", "log_sanitize", "log_verbose", "device_height",
                                      "device_fps", "device_kbps", "host_web", "voice_clean",
                                      // The session settings (SessionSettings.swift)
                                      "play_closing", "play_when_locked", "play_reconnect", "play_no_picture", "play_no_sound",
                                      "play_menu_combo", "play_menu_buttons", "play_sound_buffer", "play_by_position", "play_background",
                                      "play_dpad_touch", "play_dpad_step", "play_dpad_buttons",
                                      // A guest's choices, the picture, Keyboard & mouse, Just talk's lobby (GuestSettings.swift); not
                                      // picture_zoom, a Float on Android (a whole Double here would go as a whole number)
                                      "voice_on", "voice_start_muted", "music_duck", "music_muted", "cam_facing", "cam_size", "cam_on_start",
                                      "show_cams", "no_streams", "picture_fit", "keys_json", "lobby",
                                      // Hosting: who controls, each guest's statistics, the room link (HostTurns.swift)
                                      "turn_policy", "turn_may_pass", "turn_minutes", "turn_host_takes", "turn_skip_absent",
                                      "guests_switch_modes", "stream_stats_guests", "guest_stats_items", "room_link_name", "room_link_spelling",
                                      // Settings › Picture › Rendering and Your screen (Rendering.swift); the custom renderer
                                      // settings: isCommon
                                      "render_preset", "render_vsync", "render_frame_queue", "render_smooth", "render_mixer",
                                      "render_target_prim", "render_target_trc", "render_target_peak", "render_target_contrast"]
    /// One of `common`, or a custom renderer setting ("placebo.<option>", text on both).
    static func isCommon(_ key: String) -> Bool { common.contains(key) || key.hasPrefix("placebo.") }
    private static var avatarURL: URL {
        FileManager.default.urls(for: .documentDirectory, in: .userDomainMask)[0].appendingPathComponent("avatar.jpg")
    }

    static var current: String { store.string(forKey: "current") ?? "" }

    static func names() -> [String] {
        var list = Set((store.array(forKey: "names") as? [String] ?? []).filter { !$0.isEmpty })
        if !current.isEmpty { list.insert(current) }
        return [""] + list.sorted { $0.lowercased() < $1.lowercased() }
    }

    struct Summary { let consoles: Int; let psn: Bool; let streamer: Bool }

    static func summary(_ name: String) -> Summary {
        let values = name == current ? snapshot() : (store.dictionary(forKey: "set:\(name)") ?? [:])
        func count(_ key: String) -> Int {
            if let data = values[key] as? Data, let a = try? JSONSerialization.jsonObject(with: data) as? [Any] { return a.count }
            if let text = values[key] as? String, let a = try? JSONSerialization.jsonObject(with: Data(text.utf8)) as? [Any] { return a.count }
            return (values[key] as? [Any])?.count ?? 0
        }
        return Summary(consoles: count("consoles") + count("game_computers"),
                       psn: !((values["psn_refresh_token"] as? String) ?? "").isEmpty,
                       streamer: values["streamer_mode"] as? Bool ?? false)
    }

    static func problem(_ name: String, except: String? = nil) -> String? {
        let n = name.trimmingCharacters(in: .whitespaces)
        if n.isEmpty { return "A set needs a name." }
        if n.lowercased() == "default" || names().contains(where: { $0.lowercased() == n.lowercased() && $0 != except }) {
            return "There is a set with this name already."
        }
        if n.count > 40 { return "That name is too long." }
        return nil
    }

    static func create(_ name: String) {
        let n = name.trimmingCharacters(in: .whitespaces)
        guard problem(n) == nil else { return }
        park()
        clear()
        try? FileManager.default.removeItem(at: avatarURL)
        use(n)
    }

    static func switchTo(_ name: String) {
        guard name != current else { return }
        park()
        clear()
        restore(store.dictionary(forKey: "set:\(name)") ?? [:])
        store.removeObject(forKey: "set:\(name)")
        use(name)
    }

    @discardableResult
    static func rename(_ from: String, to: String) -> Bool {
        let n = to.trimmingCharacters(in: .whitespaces)
        guard !from.isEmpty, problem(n, except: from) == nil else { return false }
        if from == current { store.set(n, forKey: "current") } else {
            store.set(store.dictionary(forKey: "set:\(from)") ?? [:], forKey: "set:\(n)")
            store.removeObject(forKey: "set:\(from)")
        }
        store.set(names().filter { !$0.isEmpty && $0 != from } + [n], forKey: "names")
        return true
    }

    static func delete(_ name: String) {
        guard !name.isEmpty, name != current else { return }
        store.removeObject(forKey: "set:\(name)")
        store.set(names().filter { !$0.isEmpty && $0 != name }, forKey: "names")
    }

    /// The set in use as a file's text (the same form as the Android app's).
    static func export() -> Data {
        var values: [String: Any] = [:]
        for (k, v) in snapshot() {
            switch v {
            case let b as Bool where CFGetTypeID(v as AnyObject) == CFBooleanGetTypeID(): values[k] = ["t": "b", "v": b]
            case let i as Int: values[k] = ["t": "i", "v": i]
            case let x as Double: values[k] = ["t": "f", "v": x]
            case let s as String: values[k] = ["t": "s", "v": s]
            case let data as Data: values[k] = ["t": "d", "v": data.base64EncodedString()]
            default:
                if let plist = try? PropertyListSerialization.data(fromPropertyList: v, format: .binary, options: 0) {
                    values[k] = ["t": "p", "v": plist.base64EncodedString()]
                }
            }
        }
        let o: [String: Any] = ["app": "ControlTogether", "kind": "settings", "version": 1, "platform": "ios",
                                "set": current.isEmpty ? "Default" : current, "values": values]
        return (try? JSONSerialization.data(withJSONObject: o, options: [.prettyPrinted, .sortedKeys])) ?? Data()
    }

    /// A file from Take your settings along, into the set in use; nil when it worked, else why not.
    static func importFile(_ data: Data) -> String? {
        guard let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any],
              o["app"] as? String == "ControlTogether", o["kind"] as? String == "settings" else {
            return "This is no settings file of ControlTogether."
        }
        if (o["version"] as? Int ?? 1) > 1 { return "This file comes from a newer version of the app. Update this one first." }
        guard let values = o["values"] as? [String: Any] else { return "This settings file is empty." }
        let same = (o["platform"] as? String ?? "android") == "ios"
        var plain: [String: Any] = [:]
        for (k, item) in values {
            guard let item = item as? [String: Any], let t = item["t"] as? String else { continue }
            // From an Android device: the settings both keep the same way, and the picture
            if !same && !isCommon(k) && k != avatarKey { continue }
            switch t {
            case "b": plain[k] = item["v"] as? Bool ?? false
            case "i", "l": plain[k] = (item["v"] as? NSNumber)?.intValue ?? 0
            case "f": plain[k] = (item["v"] as? NSNumber)?.doubleValue ?? 0
            case "d": if let s = item["v"] as? String, let data = Data(base64Encoded: s) { plain[k] = data }
            case "p":
                if let s = item["v"] as? String, let data = Data(base64Encoded: s),
                   let v = try? PropertyListSerialization.propertyList(from: data, format: nil) { plain[k] = v }
            default: plain[k] = item["v"] as? String ?? ""
            }
        }
        if same { clear() }
        try? FileManager.default.removeItem(at: avatarURL)
        restore(plain)
        return nil
    }

    // ---- the copies

    private static let avatarKey = "__avatar"

    private static func mine(_ key: String) -> Bool { !installation.contains(key) }

    private static func snapshot() -> [String: Any] {
        guard let id = Bundle.main.bundleIdentifier, let all = d.persistentDomain(forName: id) else { return [:] }
        var out = all.filter { mine($0.key) }
        if let a = try? Data(contentsOf: avatarURL) { out[avatarKey] = a }
        return out
    }

    private static func restore(_ values: [String: Any]) {
        for (k, v) in values {
            if k == avatarKey {
                // A picture as the Android app writes it: base64 text
                if let a = (v as? Data) ?? (v as? String).flatMap({ Data(base64Encoded: $0) }) { try? a.write(to: avatarURL) }
                continue
            }
            if mine(k) { d.set(v, forKey: k) }
        }
    }

    private static func park() {
        store.set(snapshot(), forKey: "set:\(current)")
        store.set(names().filter { !$0.isEmpty }, forKey: "names")
    }

    private static func clear() {
        guard let id = Bundle.main.bundleIdentifier, let all = d.persistentDomain(forName: id) else { return }
        for k in all.keys where mine(k) { d.removeObject(forKey: k) }
    }

    private static func use(_ name: String) {
        store.set(name, forKey: "current")
        store.set(Array(Set(names().filter { !$0.isEmpty } + [name])).filter { !$0.isEmpty }, forKey: "names")
        d.set("seen", forKey: "intro")
    }
}

// ==================================================================== a newer version

/**
 * Whether a newer version is out, as the Android app's Updater asks (GitHub's latest release),
 * once a day at the start and when Settings opens. iOS installs apps only from the App Store or
 * signed by the user, so the app cannot update itself: it says where the new one is.
 */
final class ReleaseCheck: ObservableObject {
    static let shared = ReleaseCheck()
    private static let latest = "https://api.github.com/repos/Crypto90/ControlTogether/releases/latest"
    enum State: Equatable { case idle, checking, upToDate(elsewhere: String), available(version: String, page: String), failed(String) }
    @Published private(set) var state: State = .idle
    let version = Bundle.main.infoDictionary?["CFBundleShortVersionString"] as? String ?? "0"

    /// At the start: a notice when a newer one is out (once per version).
    func checkDaily(notice: @escaping (String) -> Void) {
        guard AppOptions.updateCheck else { return }
        let d = UserDefaults.standard
        // At every start, as the desktop's (not twice within a minute)
        guard Date().timeIntervalSince1970 - d.double(forKey: "update_checked") > 60 else { return }
        check { found in
            guard let found, d.string(forKey: "update_told") != found else { return }
            d.set(found, forKey: "update_told")
            notice("ControlTogether \(found) is out: Settings › Updates")
        }
    }

    func check(done: ((String?) -> Void)? = nil) {
        if state == .checking { return }
        state = .checking
        var request = URLRequest(url: URL(string: Self.latest)!, timeoutInterval: 12)
        request.setValue("application/vnd.github+json", forHTTPHeaderField: "Accept")
        request.setValue("ControlTogether-iOS/\(version)", forHTTPHeaderField: "User-Agent")
        URLSession.shared.dataTask(with: request) { [weak self] data, response, error in
            guard let self else { return }
            let status = (response as? HTTPURLResponse)?.statusCode ?? 0
            let parsed = data.flatMap { try? JSONSerialization.jsonObject(with: $0) as? [String: Any] }
            DispatchQueue.main.async {
                guard status == 200, let o = parsed else {
                    self.state = .failed(error == nil ? "GitHub did not answer as expected (HTTP \(status))." : "GitHub could not be reached.")
                    done?(nil)
                    return
                }
                UserDefaults.standard.set(Date().timeIntervalSince1970, forKey: "update_checked")
                let tag = (o["tag_name"] as? String ?? "").replacingOccurrences(of: "v", with: "", options: .anchored)
                let page = o["html_url"] as? String ?? "https://github.com/Crypto90/ControlTogether/releases/latest"
                guard Self.newer(tag, than: self.version) else { self.state = .upToDate(elsewhere: ""); done?(nil); return }
                let assets = (o["assets"] as? [[String: Any]] ?? []).compactMap { $0["name"] as? String }
                if assets.contains(where: { $0.hasSuffix("-ios-unsigned.ipa") || $0.hasSuffix(".ipa") }) {
                    self.state = .available(version: tag, page: page.hasPrefix("https://github.com/Crypto90/") ? page : "https://github.com/Crypto90/ControlTogether/releases/latest")
                    done?(tag)
                } else {
                    self.state = .upToDate(elsewhere: tag)
                    done?(nil)
                }
            }
        }.resume()
    }

    /// Whether version `a` is newer than `b`, part by part (1.0.9 < 1.0.10 < 1.1.0); plain versions only.
    static func newer(_ a: String, than b: String) -> Bool {
        func parts(_ s: String) -> [Int]? {
            guard !s.isEmpty, s.allSatisfy({ $0.isNumber || $0 == "." }) else { return nil }
            let p = s.split(separator: ".", omittingEmptySubsequences: false).map { Int($0.prefix(9)) }
            return p.contains(where: { $0 == nil }) ? nil : p.map { $0! }
        }
        guard let x = parts(a), let y = parts(b) else { return false }
        for i in 0..<max(x.count, y.count) {
            let p = i < x.count ? x[i] : 0, q = i < y.count ? y[i] : 0
            if p != q { return p > q }
        }
        return false
    }
}

// ==================================================================== the settings' parts

/// A group of the settings page, as SettingsView's: its title, then a card.
struct SettingsGroupView<Content: View>: View {
    let title: String
    @ViewBuilder var content: Content
    var body: some View {
        VStack(alignment: .leading, spacing: 0) {
            Text(title.uppercased()).font(Ct.font(12, .bold)).foregroundColor(Ct.heading).padding(.top, 8).padding(.bottom, 10)
            CtCard { content }
        }
    }
}

/// One option: a clear title, a line that explains it, and its control.
struct PageOption<Control: View>: View {
    let title: String
    let text: String
    @ViewBuilder var control: Control
    var body: some View {
        VStack(alignment: .leading, spacing: 2) {
            Text(title).font(Ct.font(15, .semibold)).foregroundColor(Ct.text)
            Text(text).font(Ct.font(12)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true)
            control.padding(.top, 8)
        }
        .padding(.vertical, 6)
    }
}

/// A switch beside its title and line.
struct MoreSwitch: View {
    let title: String
    let text: String
    @Binding var on: Bool
    var enabled = true
    var body: some View {
        HStack(alignment: .center, spacing: 12) {
            VStack(alignment: .leading, spacing: 2) {
                Text(title).font(Ct.font(15, .semibold)).foregroundColor(Ct.text)
                Text(text).font(Ct.font(12)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true)
            }
            Spacer(minLength: 8)
            Toggle("", isOn: $on).labelsHidden().tint(Ct.buttonFrom).disabled(!enabled)
        }
        .padding(.vertical, 6)
    }
}

private func moreNote(_ text: String) -> some View {
    Text(text).font(Ct.font(12)).foregroundColor(Ct.headingSoft).padding(.top, 8).fixedSize(horizontal: false, vertical: true)
}

private func moreField(_ prompt: String, text: Binding<String>) -> some View {
    TextField("", text: text, prompt: Text(prompt).foregroundColor(Ct.textDim))
        .font(Ct.font(15)).foregroundColor(Ct.text)
        .textInputAutocapitalization(.never).autocorrectionDisabled().keyboardType(.URL)
        .padding(.horizontal, 12).padding(.vertical, 10)
        .background(RoundedRectangle(cornerRadius: 10).fill(Ct.field))
        .overlay(RoundedRectangle(cornerRadius: 10).stroke(Ct.lineStrong, lineWidth: 1))
}

// ---- Network & invites

/// Settings › Network & invites, its Servers as the desktop's: the meeting point and the public rooms
/// (on or off, the default server or one's own), the page for browsers, the address lookup (STUN).
struct NetworkSection: View {
    @EnvironmentObject var model: AppModel
    @State private var meet = true
    @State private var roomsOn = true
    @State private var stun = ""

    private static func isOff(_ s: String) -> Bool { s.trimmingCharacters(in: .whitespaces).lowercased() == "off" }
    private static func defaultOf(_ kind: Int32) -> String { (AppOptions.serverUrl(kind, "") ?? "").replacingOccurrences(of: "https://", with: "") }

    var body: some View {
        SettingsGroupView(title: "Network & invites") {
            // How it stands, as the desktop's banner on top
            let ink = meet ? Ct.good : Ct.wait
            VStack(alignment: .leading, spacing: 2) {
                Text(meet ? "Friends get in through the meeting point. No port to open." : "The meeting point is off. Friends need a forwarded port.")
                    .font(Ct.font(14, .heavy)).foregroundColor(meet ? Color(hex: 0xD7FBE9) : Color(hex: 0xFDE9C0))
                Text(!meet ? "Friends in a web browser and public rooms need the meeting point."
                     : Self.isOff(stun) ? "Your internet address is not looked up, so the Internet invite works through the meeting point only."
                     : "Picture, sound and controllers go straight between you and your friends.")
                    .font(Ct.font(13)).foregroundColor(meet ? Color(hex: 0xB5E8CF) : Color(hex: 0xF1D9A4)).fixedSize(horizontal: false, vertical: true)
            }
            .padding(14).frame(maxWidth: .infinity, alignment: .leading)
            .background(RoundedRectangle(cornerRadius: 16).fill(ink.opacity(0.10)))
            .overlay(RoundedRectangle(cornerRadius: 16).stroke(ink.opacity(0.40), lineWidth: 1))
            .padding(.bottom, 10)

            MoreSwitch(title: "Meeting point",
                       text: meet ? "Lets friends in without a forwarded port. Each side leaves a short sealed note with its address there; nothing else passes through it."
                                  : "Off: friends need a forwarded port, friends in a web browser cannot come, and you cannot join others through it either.",
                       on: Binding(get: { meet }, set: { meet = $0; model.settings.meet = $0 }))
            ServerRow(value: AppOptions.meetServer, enabled: meet, defaultTitle: "Default server",
                      defaultAddress: Self.defaultOf(Int32(CT_SERVER_MEET)), ownHint: Self.defaultOf(Int32(CT_SERVER_MEET)),
                      problem: "This address does not work, so no meeting point is used.",
                      valid: { !(AppOptions.serverUrl(Int32(CT_SERVER_MEET), $0) ?? "").isEmpty }) { AppOptions.meetServer = $0 }
            MoreSwitch(title: "Public rooms",
                       text: roomsOn ? "The list under Join a friend and in Share with friends. It only lists rooms."
                                     : "Off: no list of public rooms under Join a friend, and no public room of your own.",
                       on: Binding(get: { roomsOn }, set: { on in
                           roomsOn = on
                           if on { AppOptions.roomsServer = AppOptions.roomsServerKept } else {
                               if !Self.isOff(AppOptions.roomsServer) { AppOptions.roomsServerKept = AppOptions.roomsServer }
                               AppOptions.roomsServer = "off"
                           }
                       }))
            ServerRow(value: roomsOn ? AppOptions.roomsServer : AppOptions.roomsServerKept, enabled: roomsOn, defaultTitle: "Default server",
                      defaultAddress: Self.defaultOf(Int32(CT_SERVER_ROOMS)), ownHint: Self.defaultOf(Int32(CT_SERVER_ROOMS)),
                      problem: "This address does not work. It needs https://, except on this device.",
                      valid: { !(AppOptions.serverUrl(Int32(CT_SERVER_ROOMS), $0) ?? "").isEmpty }) {
                if roomsOn { AppOptions.roomsServer = $0 } else { AppOptions.roomsServerKept = $0 }
            }
            .id(roomsOn)
            PageOption(title: "Page for browsers", text: "Where friends without the app open your link.") { EmptyView() }
            ServerRow(value: AppOptions.pageServer, enabled: true, defaultTitle: "Default page",
                      defaultAddress: Self.defaultOf(Int32(CT_SERVER_PAGE)), ownHint: Self.defaultOf(Int32(CT_SERVER_PAGE)),
                      problem: "This address does not work.", valid: { AppOptions.serverUrl(Int32(CT_SERVER_PAGE), $0) != nil },
                      ownTitle: "Your own copy of the page") { AppOptions.pageServer = $0 }
            PageOption(title: "Address lookup (STUN)", text: "Asked only for your internet address, for the Internet invite.") { EmptyView() }
            ServerRow(value: stun, enabled: true, defaultTitle: "Google's, then Cloudflare's",
                      defaultAddress: "stun.l.google.com:19302, stun.cloudflare.com:3478", ownHint: "host:port, or “off”",
                      problem: "That is no server address. Write it as host:port, such as stun.example.org:3478.",
                      valid: { Self.isOff($0) || ct_stun_check($0) != 0 },
                      offHere: true, offTitle: "Never asked",
                      offText: "Your internet address is not looked up. Enter it yourself, or rely on the meeting point.") { v in
                let value = Self.isOff(v) ? "off" : v
                stun = value
                model.settings.stun = value
            }
            if model.session != nil || model.hostShare != nil {
                moreNote("Network settings count from the next join, and from the next time you share.")
            }
        }
        .onAppear {
            meet = model.settings.meet
            roomsOn = !Self.isOff(AppOptions.roomsServer)
            stun = model.settings.stun
        }
    }
}

/// Which server a service uses, as the desktop's: the default one (its address shown), or one's own,
/// typed in when wanted ("Use my own…", and "Default" back); "off" where the service has no switch.
private struct ServerRow: View {
    let value: String
    let enabled: Bool
    let defaultTitle: String
    let defaultAddress: String
    let ownHint: String
    let problem: String
    let valid: (String) -> Bool
    var ownTitle = "Your own server"
    var offHere = false
    var offTitle = ""
    var offText = ""
    let commit: (String) -> Void
    @State private var saved: String?
    @State private var text = ""
    @State private var editing = false
    @State private var error = ""

    var body: some View {
        let current = saved ?? value
        let off = current.trimmingCharacters(in: .whitespaces).lowercased() == "off"
        let own = !current.isEmpty && (!off || offHere)
        VStack(alignment: .leading, spacing: 2) {
            Text(off && offHere && !editing ? offTitle : own && !editing ? ownTitle : defaultTitle)
                .font(Ct.font(14, .semibold)).foregroundColor(Ct.text)
            if off && offHere && !editing {
                Text(offText).font(Ct.font(12)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true)
            }
            if !(editing || own) {
                Text(defaultAddress).font(Ct.font(12)).foregroundColor(Ct.textDim)
                Button("Use my own…") { editing = true; text = ""; error = "" }.buttonStyle(SmallButton(primary: false)).padding(.top, 8)
            } else {
                moreField(ownHint, text: $text).onSubmit { use() }.onChange(of: text) { _ in error = "" }.padding(.top, 6)
                Flow(spacing: 8) {
                    Button("Use") { use() }.buttonStyle(SmallButton(primary: true)).disabled(text.trimmingCharacters(in: .whitespaces) == current)
                    Button("Default") { text = ""; use() }.buttonStyle(SmallButton(primary: false))
                }
                .padding(.top, 8)
                if !error.isEmpty { Text(error).font(Ct.font(12)).foregroundColor(Ct.bad).padding(.top, 6) }
            }
        }
        .padding(.leading, 14).padding(.bottom, 8)
        .opacity(enabled ? 1 : 0.5)
        .disabled(!enabled)
        .onAppear { text = value }
    }

    private func use() {
        let t = text.trimmingCharacters(in: .whitespaces)
        if t.isEmpty {
            saved = ""; editing = false; error = ""; commit("")
        } else if (t.lowercased() == "off" && !offHere) || !valid(t) {
            error = problem
        } else {
            saved = t; editing = false; error = ""; commit(t)
        }
    }
}

// ---- General, notifications' words, weak connection, cleaner voice, This device

struct GeneralSection: View {
    @ObservedObject private var streamer = Streamer.shared
    var body: some View {
        SettingsGroupView(title: "General") {
            MoreSwitch(title: "Streamer mode",
                       text: "Hides addresses, invites and console IDs while your screen is on a stream.",
                       on: $streamer.on)
        }
    }
}

/// As the desktop's General › Show the words in notifications.
struct NotifyWordsOption: View {
    @State private var words = AppOptions.notifyWords
    var body: some View {
        MoreSwitch(title: "Show the words in notifications",
                   text: "Off, a notification says who wrote, not what. On, anyone who sees your screen can read it.",
                   on: Binding(get: { words }, set: { words = $0; AppOptions.notifyWords = $0 }))
            .padding(.leading, 12)
    }
}

struct WeakConnectionSection: View {
    @State private var percent = Double(AppOptions.weakWifi)
    // Beside it, as the desktop's: one's own console's link (Own.swift), handed to it before each session starts
    private let own = OwnSettings()
    @State private var loss = Double(OwnSettings().lossReported)
    @State private var fresh = OwnSettings().freshPicture
    var body: some View {
        SettingsGroupView(title: "Weak connection") {
            ValueSlider(title: "Warn about weak Wi-Fi", text: "From this share of lost packets on.", value: $percent, range: 0...100,
                        shown: "\(Int(percent.rounded())) %") { AppOptions.weakWifi = Int($0.rounded()) }
            ValueSlider(title: "Loss told to the console", text: "At most this, so the console keeps the quality up.", value: $loss, range: 0...100,
                        shown: "\(Int(loss.rounded())) %") { own.lossReported = Int($0.rounded()) }
            MoreSwitch(title: "Fresh picture after a failed repair",
                       text: "When error correction cannot fix the picture, asks the console for a key frame.",
                       on: Binding(get: { fresh }, set: { fresh = $0; own.freshPicture = $0 }))
        }
    }
}

/// Cleaner voice, as the desktop's: Remove noise and echo. iOS's voice processing removes both
/// together; how strongly is iOS's own: its Mic Mode (Standard, Voice Isolation, Wide Spectrum),
/// chosen in Control Center while the voice chat runs, instead of the desktop's Noise and Echo in dB.
struct CleanerVoiceSection: View {
    @State private var clean = AppOptions.voiceClean
    var body: some View {
        SettingsGroupView(title: "Cleaner voice") {
            MoreSwitch(title: "Remove noise and echo",
                       text: "Noise suppression and echo cancellation for your microphone in the voice chat.",
                       on: Binding(get: { clean }, set: { clean = $0; AppOptions.voiceClean = $0 }))
            PageOption(title: "Noise and echo", text: "iOS sets how strongly, with its Mic Mode: Voice Isolation removes the most, Wide Spectrum none.") {
                Button("Mic Mode…") { AVCaptureDeviceShim.showMicModes() }.buttonStyle(SmallButton(primary: false))
            }
            .padding(.leading, 14)
            .opacity(clean ? 1 : 0.5)
            .disabled(!clean)
        }
    }
}

/// iOS's own sheet for the microphone's mode (iOS 15 and newer), where the app may show it.
enum AVCaptureDeviceShim {
    static func showMicModes() {
        AVCaptureDevice.showSystemUserInterface(.microphoneModes)
    }
}

/// This device, as the desktop's This computer on its Host page: the picture's height in the
/// screen's own shape, the frame rate, the bit rate (Auto by the picture, or Fixed).
struct ThisDeviceSection: View {
    @EnvironmentObject var model: AppModel
    @State private var height = AppOptions.deviceHeight
    @State private var fps = AppOptions.deviceFps
    @State private var kbps = AppOptions.deviceKbps
    @State private var fixed = Double(max(1, AppOptions.deviceKbps / 1000))
    let sharing: Bool
    init(sharing: Bool) { self.sharing = sharing }

    var body: some View {
        let p = DevicePicture.of(height: height, fps: fps, kbps: kbps)
        let relay = model.settings.hostRelay != 0
        SettingsGroupView(title: "This device") {
            PageOption(title: "Picture", text: "\(p.width) × \(p.height) in the screen's own shape, at \(p.fps) frames a second.") {
                Flow(spacing: 6) {
                    ForEach([(720, "720p"), (1080, "1080p"), (1440, "1440p"), (2160, "4K")], id: \.0) { h, label in
                        Button(label) { height = h; AppOptions.deviceHeight = h }.buttonStyle(SmallButton(primary: height == h))
                    }
                }
            }
            PageOption(title: "Frame rate", text: "Pictures per second") {
                Flow(spacing: 6) {
                    ForEach([(30, "30 fps"), (60, "60 fps")], id: \.0) { f, label in
                        Button(label) { fps = f; AppOptions.deviceFps = f }.buttonStyle(SmallButton(primary: fps == f))
                    }
                }
            }
            PageOption(title: "Bit rate", text: relay && p.auto ? "About \(p.mbps) Mbit/s. This device sends it once, and the relay sends each friend a copy. Less plays better for friends on a phone or a slow connection."
                       : relay ? "At most \(p.mbps) Mbit/s. This device sends it once, and the relay sends each friend a copy."
                       : p.auto ? "About \(p.mbps) Mbit/s of your upload for each friend: each gets a copy of their own. Less plays better for friends on a phone or a slow connection."
                       : "At most \(p.mbps) Mbit/s of your upload for each friend: each gets a copy of their own.") {
                Flow(spacing: 6) {
                    Button("Auto") { kbps = 0; AppOptions.deviceKbps = 0 }.buttonStyle(SmallButton(primary: kbps <= 0))
                    // Fixed starts where Auto is for this picture
                    Button("Fixed") {
                        if kbps <= 0 { kbps = max(1, p.mbps) * 1000; fixed = Double(kbps / 1000); AppOptions.deviceKbps = kbps }
                    }.buttonStyle(SmallButton(primary: kbps > 0))
                }
            }
            if kbps > 0 {
                ValueSlider(title: "", text: "", value: $fixed, range: 1...100, shown: "\(Int(fixed.rounded())) Mbit/s") {
                    kbps = Int($0.rounded()) * 1000
                    AppOptions.deviceKbps = kbps
                }
            }
            if sharing { moreNote("Counts from the next time you share this device.") }
        }
    }
}

/// What This device sends, as the desktop's This computer (gui/src/pcsource.cpp): the height chosen in
/// the screen's own shape (never more than it has), and the bit rate, Auto by the picture or Fixed.
struct DevicePicture {
    let width: Int
    let height: Int
    let fps: Int
    let kbps: Int
    let auto: Bool
    var mbps: Int { Int((Double(kbps) / 1000).rounded()) }

    static func of(height: Int, fps: Int, kbps: Int) -> DevicePicture {
        let screen = UIScreen.main.nativeBounds.size
        let long = max(screen.width, screen.height), short = max(1, min(screen.width, screen.height))
        let h = max(368, min(height, Int(short)) / 16 * 16)
        let w = Int((Double(h) * Double(long / short) / 16).rounded()) * 16
        let f = fps >= 60 ? 60 : 30
        return DevicePicture(width: w, height: h, fps: f, kbps: kbps > 0 ? kbps : auto(w, h, f), auto: kbps <= 0)
    }

    /// PcSource::BitrateFor: 15 Mbit/s for 1080p at 60, between 4 and 40.
    static func auto(_ w: Int, _ h: Int, _ fps: Int) -> Int {
        let pixels = Double(w) * Double(h) * Double(max(10, fps))
        return min(40000, max(4000, Int((15000 * pow(pixels / (1920.0 * 1080.0 * 60.0), 0.8)).rounded())))
    }
}

private struct ValueSlider: View {
    let title: String
    let text: String
    @Binding var value: Double
    let range: ClosedRange<Double>
    let shown: String
    let save: (Double) -> Void
    var body: some View {
        VStack(alignment: .leading, spacing: 2) {
            HStack {
                VStack(alignment: .leading, spacing: 2) {
                    if !title.isEmpty { Text(title).font(Ct.font(15, .semibold)).foregroundColor(Ct.text) }
                    if !text.isEmpty { Text(text).font(Ct.font(12)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true) }
                }
                Spacer()
                Text(shown).font(Ct.font(14, .bold)).foregroundColor(Ct.headingSoft)
            }
            Slider(value: $value, in: range, step: 1).tint(Ct.buttonFrom).onChange(of: value) { save($0) }
        }
        .padding(.vertical, 4)
    }
}

// ---- Setting sets

/// A settings file for the file pickers.
struct SettingsFile: FileDocument {
    static var readableContentTypes: [UTType] { [.json, .plainText] }
    static var writableContentTypes: [UTType] { [.json, .plainText] }
    var data: Data
    init(data: Data) { self.data = data }
    init(configuration: ReadConfiguration) throws { data = configuration.file.regularFileContents ?? Data() }
    func fileWrapper(configuration: WriteConfiguration) throws -> FileWrapper { FileWrapper(regularFileWithContents: data) }
}

/// Setting sets, as the desktop's: each with its own consoles and PSN sign-in, and the set in use
/// taken to another device in a file. Another set comes in use when the app opens again.
struct SetsSection: View {
    @State private var names = SettingSets.names()
    @State private var newOpen = false
    @State private var newName = ""
    @State private var renaming: String?
    @State private var renameText = ""
    @State private var problem = ""
    @State private var fileNote = ""
    @State private var exporting = false
    @State private var importing = false
    @State private var asking: SetAsk?
    @State private var reopen = ""

    private func shown(_ n: String) -> String { n.isEmpty ? "Default" : n }

    var body: some View {
        SettingsGroupView(title: "Setting sets") {
            Text("Complete sets of settings, each with its own consoles and PSN login: for example one for each person who uses this device.")
                .font(Ct.font(12)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true).padding(.bottom, 8)
            ForEach(names, id: \.self) { n in setRow(n) }
            if newOpen {
                moreField("Name of the new set", text: $newName).padding(.top, 8).onChange(of: newName) { _ in problem = "" }
                if !problem.isEmpty && renaming == nil { Text(problem).font(Ct.font(12)).foregroundColor(Ct.bad).padding(.top, 6) }
                Flow(spacing: 8) {
                    Button("Make it") {
                        if let p = SettingSets.problem(newName) { problem = p } else {
                            let n = newName.trimmingCharacters(in: .whitespaces)
                            asking = SetAsk(title: "Make the set “\(n)”?", text: "It starts with the usual settings. Open ControlTogether again to use it.", yes: "Make it") {
                                SettingSets.create(n)
                                reopen = n
                            }
                        }
                    }.buttonStyle(SmallButton(primary: true))
                    Button("Cancel") { newOpen = false; newName = ""; problem = "" }.buttonStyle(SmallButton(primary: false))
                }
                .padding(.top, 8)
            } else {
                PageOption(title: "New set", text: "Starts with the usual settings, and the app switches to it.") {
                    Button("New set") { newOpen = true; newName = ""; problem = "" }.buttonStyle(SmallButton(primary: false))
                }
            }
            PageOption(title: "Take your settings along", text: "Saves the set in use in a file you open on the other device.") {
                Flow(spacing: 8) {
                    Button("Save to a file…") { exporting = true }.buttonStyle(SmallButton(primary: false))
                    Button("Open a file…") { importing = true }.buttonStyle(SmallButton(primary: false))
                }
            }
            if !fileNote.isEmpty { moreNote(fileNote) }
        }
        .fileExporter(isPresented: $exporting, document: SettingsFile(data: SettingSets.export()), contentType: .json,
                      defaultFilename: "ControlTogether-\(shown(SettingSets.current)).json") { result in
            if case .success = result { fileNote = "Saved. Open the file on the other device: Settings › Setting sets › Open a file…" }
        }
        .fileImporter(isPresented: $importing, allowedContentTypes: [.json, .data]) { result in
            guard case let .success(url) = result else { return }
            let access = url.startAccessingSecurityScopedResource()
            defer { if access { url.stopAccessingSecurityScopedResource() } }
            guard let data = try? Data(contentsOf: url) else { fileNote = "The file could not be read."; return }
            asking = SetAsk(title: "Open these settings?", text: "They take the place of the set in use, “\(shown(SettingSets.current))”. Open ControlTogether again to use them.", yes: "Open them") {
                if let why = SettingSets.importFile(data) { fileNote = why } else { reopen = shown(SettingSets.current) }
            }
        }
        .alert(asking?.title ?? "", isPresented: Binding(get: { asking != nil }, set: { if !$0 { asking = nil } })) {
            if let a = asking {
                Button(a.yes, role: a.danger ? .destructive : nil) { a.action(); asking = nil }
                Button("Cancel", role: .cancel) { asking = nil }
            }
        } message: { Text(asking?.text ?? "") }
        .fullScreenCover(isPresented: Binding(get: { !reopen.isEmpty }, set: { _ in })) { ReopenView(name: reopen) }
    }

    @ViewBuilder private func setRow(_ n: String) -> some View {
        let inUse = n == SettingSets.current
        let s = SettingSets.summary(n)
        VStack(alignment: .leading, spacing: 4) {
            if renaming == n {
                moreField("New name of the set", text: $renameText).onChange(of: renameText) { _ in problem = "" }
                if !problem.isEmpty { Text(problem).font(Ct.font(12)).foregroundColor(Ct.bad) }
                Flow(spacing: 8) {
                    Button("Rename") {
                        if let p = SettingSets.problem(renameText, except: n) { problem = p } else {
                            SettingSets.rename(n, to: renameText); renaming = nil; names = SettingSets.names()
                        }
                    }.buttonStyle(SmallButton(primary: true))
                    Button("Cancel") { renaming = nil; problem = "" }.buttonStyle(SmallButton(primary: false))
                }
            } else {
                HStack {
                    VStack(alignment: .leading, spacing: 2) {
                        Text(shown(n)).font(Ct.font(15, .semibold)).foregroundColor(Ct.text)
                        Text((s.consoles == 0 ? "No consoles" : s.consoles == 1 ? "1 console" : "\(s.consoles) consoles") + " · "
                             + (s.psn ? "PSN logged in" : "PSN not logged in") + (s.streamer ? " · streamer mode on" : ""))
                            .font(Ct.font(12)).foregroundColor(Ct.textDim)
                    }
                    Spacer()
                    if inUse { Pill(text: "In use", color: Ct.good) }
                }
                Flow(spacing: 8) {
                    if !inUse {
                        Button("Switch to it") {
                            asking = SetAsk(title: "Switch to “\(shown(n))”?", text: "Its settings, consoles and PSN login. Open ControlTogether again to use them.", yes: "Switch") {
                                SettingSets.switchTo(n)
                                reopen = shown(n)
                            }
                        }.buttonStyle(SmallButton(primary: true))
                    }
                    if !n.isEmpty { Button("Rename") { renaming = n; renameText = n; problem = "" }.buttonStyle(SmallButton(primary: false)) }
                    if !inUse {
                        Button("Delete") {
                            asking = SetAsk(title: "Delete the set “\(shown(n))”?", text: "Its settings, consoles and PSN login go with it.", yes: "Delete", danger: true) {
                                SettingSets.delete(n)
                                names = SettingSets.names()
                            }
                        }.buttonStyle(SmallButton(primary: false))
                    }
                }
                .padding(.top, 4)
            }
        }
        .padding(12)
        .frame(maxWidth: .infinity, alignment: .leading)
        .background(RoundedRectangle(cornerRadius: 14).fill(inUse ? Ct.focus.opacity(0.10) : Ct.field))
        .overlay(RoundedRectangle(cornerRadius: 14).stroke(inUse ? Ct.focus.opacity(0.5) : Ct.line, lineWidth: 1))
        .padding(.vertical, 4)
    }
}

private struct SetAsk {
    let title: String
    let text: String
    let yes: String
    var danger = false
    let action: () -> Void
}

/// After another set came in use: the app has to open again (iOS lets no app start itself again).
private struct ReopenView: View {
    let name: String
    var body: some View {
        VStack(spacing: 14) {
            Text("“\(name)” is ready").font(Ct.font(24, .heavy)).foregroundColor(Ct.text)
            Text("Close ControlTogether and open it again: it starts with the set's settings, consoles and PSN login.")
                .font(Ct.font(15)).foregroundColor(Ct.textSoft).multilineTextAlignment(.center)
            Button("Close the app") { exit(0) }.buttonStyle(CtButtonStyle())
        }
        .padding(28)
        .frame(maxWidth: .infinity, maxHeight: .infinity)
        .background(Ct.ground.ignoresSafeArea())
    }
}

// ---- Updates, logs and help

/// Settings › Updates for iOS: whether a newer version is out and where it is (no update in the app on iOS).
struct UpdatesSection: View {
    @ObservedObject private var check = ReleaseCheck.shared
    @State private var automatic = AppOptions.updateCheck
    @State private var checkedNow = false
    var body: some View {
        SettingsGroupView(title: "Updates") {
            // As the desktop's Updates & logs: the version, a newer one, its download page
            switch check.state {
            case let .available(version, page):
                line("ControlTogether", "Version \(version) is out")
                Text("\(version) is out").font(Ct.font(15, .heavy)).foregroundColor(Ct.text).padding(.top, 6)
                // iOS installs apps only from the App Store or signed by the user: no Update and restart here
                Text("iOS lets apps update only through the App Store: install the new version as you installed this one.")
                    .font(Ct.font(12)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true)
                if let url = URL(string: page) {
                    Link("Open the download page", destination: url).buttonStyle(SmallButton(primary: true)).padding(.top, 8)
                }
            case let .failed(why):
                line("ControlTogether", "Version \(check.version)")
                Text(why).font(Ct.font(12)).foregroundColor(Ct.bad).padding(.top, 4)
                if automatic { Button("Check now") { checkedNow = true; check.check() }.buttonStyle(SmallButton(primary: false)).padding(.top, 8) }
            default:
                line("ControlTogether", "Version \(check.version)")
                if automatic {
                    Button(check.state == .checking ? "Checking…" : "Check now") { checkedNow = true; check.check() }
                        .buttonStyle(SmallButton(primary: false)).disabled(check.state == .checking).padding(.top, 8)
                    if checkedNow, case .upToDate = check.state {
                        Text("No newer version found").font(Ct.font(12)).foregroundColor(Ct.textDim).padding(.top, 4)
                    }
                }
            }
            MoreSwitch(title: "Check for updates", text: "Asks GitHub at start whether a newer version exists. Nothing is downloaded by itself.",
                       on: Binding(get: { automatic }, set: { automatic = $0; AppOptions.updateCheck = $0 }))
                .padding(.top, 12)
            PageOption(title: "Support the project", text: "A coffee on Ko-fi, opens in your browser.") {
                // Ko-fi's button as the desktop's: a heart and the name, in Ko-fi's coral
                Link(destination: URL(string: "https://ko-fi.com/crypto90")!) {
                    HStack(spacing: 6) {
                        Image(systemName: "heart.fill").font(.system(size: 12, weight: .bold))
                        Text("Ko-fi").font(Ct.font(14, .bold))
                    }
                    .foregroundColor(Color(hex: 0xFFB3B1))
                    .padding(.horizontal, 14).padding(.vertical, 8)
                    .background(Capsule().fill(Color(hex: 0xFF5E5B).opacity(0.1)))
                    .overlay(Capsule().stroke(Color(hex: 0xFF5E5B).opacity(0.6), lineWidth: 1))
                }
            }
            PageOption(title: "Community", text: "Questions, news and people to play with, on Reddit. Opens in your browser.") {
                Link("Reddit", destination: URL(string: "https://www.reddit.com/r/ControlTogether/")!).buttonStyle(SmallButton(primary: false))
            }
        }
        .onAppear { if automatic, case .idle = check.state { check.check() } }
    }

    private func line(_ title: String, _ text: String) -> some View {
        VStack(alignment: .leading, spacing: 2) {
            Text(title).font(Ct.font(15, .semibold)).foregroundColor(Ct.text)
            Text(text).font(Ct.font(12)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true)
        }
        .padding(.vertical, 4)
    }
}

/// Settings › Logs, as the desktop's: hide personal details, detailed logs, the log itself, Report a problem.
struct LogsSection: View {
    @State private var sanitize = AppOptions.logSanitize
    @State private var verbose = AppOptions.logVerbose
    @State private var showing = false
    var body: some View {
        SettingsGroupView(title: "Logs") {
            MoreSwitch(title: "Hide personal details", text: "Addresses, invites and account IDs are left out, so logs can be shared.",
                       on: Binding(get: { sanitize }, set: { sanitize = $0; AppOptions.logSanitize = $0 }))
            MoreSwitch(title: "Detailed logs", text: "Much more detail, for finding problems.",
                       on: Binding(get: { verbose }, set: { verbose = $0; AppOptions.logVerbose = $0 }))
            PageOption(title: "The log", text: "What the app did, this time and the time before, with what iOS kept of it. To read, send or save.") {
                Button("See the log") { showing = true }.buttonStyle(SmallButton(primary: false))
            }
            PageOption(title: "Report a problem", text: "On GitHub, opens in your browser. A log from above helps to find it.") {
                Link("GitHub", destination: URL(string: "https://github.com/Crypto90/ControlTogether/issues")!).buttonStyle(SmallButton(primary: false))
            }
        }
        .sheet(isPresented: $showing) { LogView(sanitize: sanitize) }
    }
}

private struct LogView: View {
    let sanitize: Bool
    @Environment(\.dismiss) private var dismiss
    @State private var text: String?
    @State private var saving = false
    var body: some View {
        VStack(alignment: .leading, spacing: 10) {
            HStack {
                VStack(alignment: .leading, spacing: 2) {
                    Text("The log").font(Ct.font(22, .heavy)).foregroundColor(Ct.text)
                    Text(sanitize ? "Without addresses, invites and IDs." : "With everything: addresses and invites too.")
                        .font(Ct.font(12)).foregroundColor(Ct.textDim)
                }
                Spacer()
                Button("Close") { dismiss() }.buttonStyle(SmallButton(primary: false))
            }
            if let t = text {
                Flow(spacing: 8) {
                    ShareLink(item: t, subject: Text("ControlTogether log")) { Text("Share") }.buttonStyle(SmallButton(primary: true))
                    Button("Save to a file…") { saving = true }.buttonStyle(SmallButton(primary: false))
                }
                ScrollView([.vertical, .horizontal]) {
                    Text(t).font(.system(size: 11, design: .monospaced)).foregroundColor(Ct.textSoft).textSelection(.enabled)
                        .padding(10)
                }
                .background(RoundedRectangle(cornerRadius: 12).fill(Ct.field))
            } else {
                ProgressView().tint(Ct.focus).frame(maxWidth: .infinity).padding(24)
            }
        }
        .padding(16)
        .background(Ct.ground.ignoresSafeArea())
        .task {
            let s = sanitize
            text = await Task.detached { AppLog.read(sanitize: s) }.value
        }
        .fileExporter(isPresented: $saving, document: SettingsFile(data: Data((text ?? "").utf8)), contentType: .plainText,
                      defaultFilename: "ControlTogether-log.txt") { _ in }
    }
}

/// About, credits and licenses, as the desktop's.
struct CreditsView: View {
    private let credits: [(String, String)] = [
        ("Built on chiaki-ng", "by Street Pea"),
        ("Fork of Chiaki", "by Florian Markl, at version 2.1.1"),
        ("License", "This program is free software: you can redistribute it and/or modify it under the terms of the GNU Affero General Public License version 3 as published by the Free Software Foundation.\n\n"
            + "This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for more details."),
    ]
    var body: some View {
        VStack(alignment: .leading, spacing: 2) {
            ForEach(credits, id: \.0) { title, text in
                Text(title).font(Ct.font(14, .semibold)).foregroundColor(Ct.text).padding(.top, 8)
                Text(text).font(Ct.font(12)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true)
            }
        }
        .padding(.top, 12)
    }
}
