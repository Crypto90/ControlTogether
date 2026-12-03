// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// One's own PS5, PS4 and game computer, what the desktop app's settings keep for them (and the
// Android app's Own.kt): Settings › Stream quality, the console microphone at the start, the
// consoles hidden from the start page, what each game computer shares and what wakes it; what this
// device decodes; several controllers in hand, each its own player on a game computer.

import CTCore
import Foundation
import GameController
import VideoToolbox

final class OwnSettings {
    private let d = UserDefaults.standard

    /// What a console sends: the resolution (1 360p, 2 540p, 3 720p, 4 1080p), frame rate, bit rate (kbit/s, 0 the resolution's own), codec.
    struct Quality {
        let resolution: Int
        let fps: Int
        let kbps: Int
        let codec: Int32
        var height: Int { OwnSettings.heights[max(0, min(3, resolution - 1))] }
    }

    static let heights = [360, 540, 720, 1080]
    static let names = ["360p", "540p", "720p", "1080p"]
    /// Mbit/s the console uses at a resolution when no bit rate is set.
    static let standardMbps = [2, 6, 10, 15]
    static let gcHeights = [720, 1080, 1440, 2160]
    static let gcRates = [30, 60, 120]

    private func key(_ what: String, _ kind: String, _ home: Bool) -> String { "q_\(what)_\(home ? "home" : "away")_\(kind.lowercased())" }

    private func int(_ key: String, _ fallback: Int) -> Int { d.object(forKey: key) == nil ? fallback : d.integer(forKey: key) }

    /// As the desktop's defaults: a PS5 1080p at home, a PS4 720p, 720p away; 60 fps; the resolution's bit rate; H.265.
    func resolution(_ kind: String, home: Bool) -> Int { max(1, min(4, int(key("res", kind, home), home && kind == "PS5" ? 4 : 3))) }
    func setResolution(_ kind: String, home: Bool, _ v: Int) {
        d.set(max(1, min(4, v)), forKey: key("res", kind, home))
        d.set(0, forKey: key("kbps", kind, home)) // the bit rate goes back to what the new resolution uses by itself
    }
    func fps(_ kind: String, home: Bool) -> Int { int(key("fps", kind, home), 60) >= 60 ? 60 : 30 }
    func setFps(_ kind: String, home: Bool, _ v: Int) { d.set(v, forKey: key("fps", kind, home)) }
    func bitrate(_ kind: String, home: Bool) -> Int { int(key("kbps", kind, home), 0) }
    func setBitrate(_ kind: String, home: Bool, _ kbps: Int) { d.set(kbps, forKey: key("kbps", kind, home)) }
    /// A PS5's codec: 0 H.264, 1 H.265 (HDR is Settings › Picture › HDR). A PS4 sends H.264.
    func codec(home: Bool) -> Int { max(0, min(1, int(key("codec", "PS5", home), 1))) }
    func setCodec(home: Bool, _ v: Int) { d.set(v, forKey: key("codec", "PS5", home)) }

    func resetDefaults(_ kind: String) {
        for home in [true, false] {
            for what in ["res", "fps", "kbps"] { d.removeObject(forKey: key(what, kind, home)) }
            if kind == "PS5" { d.removeObject(forKey: key("codec", kind, home)) }
        }
    }

    /// What to ask of a console: its kind's values for at home or away; the codec with HDR where it is wanted and shown here.
    func quality(ps5: Bool, home: Bool) -> Quality {
        let kind = ps5 ? "PS5" : "PS4"
        let codec: Int32 = !ps5 || codec(home: home) == 0 ? Int32(CT_CODEC_H264) : Hdr.consoleWanted ? Int32(CT_CODEC_H265_HDR) : Int32(CT_CODEC_H265)
        return Quality(resolution: resolution(kind, home: home), fps: fps(kind, home: home), kbps: bitrate(kind, home: home), codec: codec)
    }

    /// "Console microphone on at the start": the microphone the console or a game computer hears, not the voice chat.
    var micAtStart: Bool { get { d.bool(forKey: "console_mic_start") } set { d.set(newValue, forKey: "console_mic_start") } }

    // ---- Weak connection (the desktop's Sound & Wi-Fi), as its defaults

    /// "Warn about weak Wi-Fi": from this share of lost packets on (per cent).
    var wifiWarn: Int { get { max(0, min(100, int("wifi_warn_percent", 3))) } set { d.set(newValue, forKey: "wifi_warn_percent") } }
    /// "Loss told to the console": at most this (per cent), so the console keeps the quality up.
    var lossReported: Int { get { max(0, min(100, int("loss_reported_percent", 5))) } set { d.set(newValue, forKey: "loss_reported_percent") } }
    /// "Fresh picture after a failed repair".
    var freshPicture: Bool { get { d.bool(forKey: "idr_on_fec_failure") } set { d.set(newValue, forKey: "idr_on_fec_failure") } }

    // ---- Your consoles: each one's login PIN, and the one that starts right away

    static func consoleKey(_ c: MyConsole) -> String { c.consoleId.isEmpty ? c.host : c.consoleId }
    /// The passcode of the user on a console (4 digits), which the app enters for it; "" none.
    func consolePin(_ c: MyConsole) -> String { d.string(forKey: "console_pin_\(Self.consoleKey(c))") ?? "" }
    func setConsolePin(_ c: MyConsole, _ pin: String) { d.set(pin, forKey: "console_pin_\(Self.consoleKey(c))") }
    /// "Start right away": plays that console as soon as the app opens (its key, "" none).
    var startRightAway: String { get { d.string(forKey: "console_start_right_away") ?? "" } set { d.set(newValue, forKey: "console_start_right_away") } }

    // ---- consoles hidden from the start page (found on this network, not one's own)

    struct Hidden: Codable, Equatable, Identifiable {
        let id: String
        let name: String
        let host: String
        let ps5: Bool
    }

    var hidden: [Hidden] {
        get { (try? JSONDecoder().decode([Hidden].self, from: d.data(forKey: "consoles_hidden") ?? Data())) ?? [] }
        set { d.set(try? JSONEncoder().encode(newValue), forKey: "consoles_hidden") }
    }

    static func hiddenId(_ c: FoundConsole) -> String { c.consoleId.isEmpty ? c.host : c.consoleId }

    func hide(_ c: FoundConsole) -> [Hidden] {
        let id = Self.hiddenId(c)
        hidden = hidden.filter { $0.id != id } + [Hidden(id: id, name: c.name, host: c.host, ps5: c.ps5)]
        return hidden
    }

    func unhide(_ id: String) -> [Hidden] {
        hidden = hidden.filter { $0.id != id }
        return hidden
    }

    // ---- game computers (Settings › Stream quality › Game computers)

    var gcHeight: Int {
        get { let h = int("gc_height", 1080); return Self.gcHeights.contains(h) ? h : 1080 }
        set { d.set(newValue, forKey: "gc_height") }
    }
    var gcFps: Int {
        get { let f = int("gc_fps", 60); return Self.gcRates.contains(f) ? f : 60 }
        set { d.set(newValue, forKey: "gc_fps") }
    }
    /// kbit/s, fixed (up to 100 Mbit/s); 0 Auto, adapting to the network.
    var gcBitrate: Int { get { int("gc_kbps", 0) } set { d.set(newValue, forKey: "gc_kbps") } }
    /// 0 Automatic (HEVC or AV1 where both can, else H.264), 1 H.264, 2 HEVC, 3 AV1 (where this device does not decode it: HEVC instead, as the desktop's).
    var gcCodec: Int { get { max(0, min(3, int("gc_codec", 0))) } set { d.set(newValue, forKey: "gc_codec") } }
    var gcHdr: Bool { get { d.object(forKey: "gc_hdr") == nil ? true : d.bool(forKey: "gc_hdr") } set { d.set(newValue, forKey: "gc_hdr") } }
    var gcMatchScreen: Bool { get { d.bool(forKey: "gc_match_screen") } set { d.set(newValue, forKey: "gc_match_screen") } }

    /// The codecs to ask a game computer for (CT_GC_FEATURE_HEVC), as chosen and as this device decodes them.
    func gcCodecs() -> UInt32 {
        switch gcCodec {
        case 1: return 0
        // AV1 chosen: this device's decoder takes H.264 and HEVC, so HEVC instead (as the desktop does where it does not decode AV1)
        case 2, 3: return Decoders.hevc ? UInt32(CT_GC_FEATURE_HEVC) : 0
        default: return Decoders.hevcHardware ? UInt32(CT_GC_FEATURE_HEVC) : 0
        }
    }

    /// HDR from a game computer: where this screen shows it and a codec for it is asked.
    func gcHdrAsked(_ codecs: UInt32) -> Bool { gcHdr && codecs != 0 && Hdr.supported }

    /// Auto's numbers for the picture, as the desktop's: where it starts and how far it grows (Mbit/s).
    func gcAuto() -> (start: Int, max: Int) {
        let h = gcHeight
        let w = (h * 16 / 9 + 1) & ~1
        let pixels = Double(w) * Double(h) * Double(max(10, gcFps))
        let base = 1920.0 * 1080.0 * 60.0
        let start = max(4000, min(40000, Int((15000.0 * pow(pixels / base, 0.8)).rounded())))
        let most = max(10000, min(100000, Int((30000.0 * pow(pixels / base, 0.8)).rounded())))
        return (Int((Double(start) / 1000).rounded()), Int((Double(most) / 1000).rounded()))
    }

    /// What a game computer shares (one of its targets as JSON, "" its whole screen), by its id.
    func gcTarget(_ id: String) -> String { d.string(forKey: "gc_target_\(id)") ?? "" }
    func setGcTarget(_ id: String, _ json: String) { d.set(json, forKey: "gc_target_\(id)") }
    /// Its adapters that wake it, as it said when it was last found (comma-separated).
    func gcWake(_ id: String) -> String { d.string(forKey: "gc_wake_\(id)") ?? "" }
    func setGcWake(_ id: String, _ macs: String) {
        if !macs.isEmpty && macs != gcWake(id) { d.set(macs, forKey: "gc_wake_\(id)") }
    }
}

/// What this device's decoder takes, for what to ask a game computer for.
enum Decoders {
    /// H.265 in the system's decoder (every iPhone and iPad this app runs on), and on its own chip.
    static let hevc = true
    static let hevcHardware: Bool = VTIsHardwareDecodeSupported(kCMVideoCodecType_HEVC)
}

/// Whether a game computer's version is older than this app's ("0.9.8" before "1.0.1"): its card offers Update.
func olderThanApp(_ version: String) -> Bool {
    func parts(_ v: String) -> [Int] { v.split(whereSeparator: { $0 == "." || $0 == "-" }).compactMap { Int($0) } }
    guard !version.isEmpty else { return false }
    let app = parts(String(cString: ct_version()))
    let it = parts(version)
    for i in 0..<max(app.count, it.count) {
        let a = i < app.count ? app[i] : 0
        let b = i < it.count ? it[i] : 0
        if a != b { return b < a }
    }
    return false
}

/**
 Several controllers in hand, each its own player on a game computer, as the desktop's: the first
 one used is player 1 (with the touch controls and the keyboard), each further one used takes the
 next free player, up to four.
 */
final class PadPlayers {
    private var seats: [(controller: ObjectIdentifier, state: PadState, kind: Int32)] = []
    /// Used once all four players were taken: they play along as player 1, as the desktop's.
    private var along: [ObjectIdentifier: PadState] = [:]
    /// Something new took a seat: its name and its player (2 to 4), for a notice.
    var onSeated: ((String, Int) -> Void)?
    /// All four players are taken: its name, for the desktop's notice.
    var onFull: ((String) -> Void)?

    var count: Int { seats.count }

    /// Controllers connected now (for a game computer that plugs them in at the start).
    static var connected: Int { GCController.controllers().filter { $0.extendedGamepad != nil }.count }

    /// A controller's state changed: it takes a seat once it is used.
    func update(_ controller: GCController?, _ state: PadState) {
        guard let controller, let pad = controller.extendedGamepad else { return }
        let id = ObjectIdentifier(controller)
        if let i = seats.firstIndex(where: { $0.controller == id }) {
            seats[i].state = state
            return
        }
        if along[id] != nil {
            along[id] = state
            return
        }
        let used = state.buttons != 0 || state.l2 > 64 || state.r2 > 64
            || max(abs(Int(state.lx)), abs(Int(state.ly)), abs(Int(state.rx)), abs(Int(state.ry))) > 12000
        guard used else { return }
        if seats.count >= 4 {
            along[id] = state
            onFull?(controller.vendorName ?? "A controller")
            return
        }
        seats.append((id, state, Pads.kind(of: pad)))
        if seats.count > 1 { onSeated?(controller.vendorName ?? "A controller", seats.count) }
    }

    /// Each player's controller and kind, player 1 first (with those playing along).
    var states: [(PadState, Int32)] {
        seats.enumerated().map { i, s in (i == 0 ? along.values.reduce(s.state) { $0.merged($1) } : s.state, s.kind) }
    }

    func reset() {
        seats.removeAll()
        along.removeAll()
    }
}
