// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Clips (docs/clips.md), as the desktop app has them (gui/src/clips.cpp): while something plays the core keeps the
// last seconds in memory (ctclip.h), Save clip makes a file of them, and the trim page (web/clip.html, the page's
// own) makes a video of one: it draws it and encodes its picture; its sound (the system's AAC encoder) and the file
// are made here. The clips stay on this device, the last few of them.

import AudioToolbox
import AVFoundation
import Combine
import CTCore
import SwiftUI
import UIKit
import WebKit

/// One kept clip: its file is named after when it was made (Unix time, milliseconds).
final class KeptClip: ObservableObject, Identifiable {
    let id: String
    let game: String
    let seconds: Int
    /// A JPEG of the game as one saved it; it comes a moment after the clip.
    @Published var thumb: Data?

    init(id: String, game: String, seconds: Int, thumb: Data?) {
        self.id = id
        self.game = game
        self.seconds = seconds
        self.thumb = thumb
    }
}

final class Clips: ObservableObject {
    static let shared = Clips()
    /// Each is up to 110 MB: a phone keeps fewer than a computer.
    private static let most = 5
    private static let again: TimeInterval = 2

    /// The kept ones, the newest first.
    @Published private(set) var kept: [KeptClip] = []
    /// "Save clip" is there: something plays and clips are on.
    @Published private(set) var on = false
    @Published private(set) var saving = false
    /// The note over the game that one was kept; after the session the ones nobody opened yet.
    @Published var note: KeptClip?
    @Published var waiting: [KeptClip] = []
    /// Settings › General › While streaming.
    @Published var wanted: Bool {
        didSet {
            UserDefaults.standard.set(wanted, forKey: "clips_wanted")
            sync()
        }
    }
    /// How long a clip may be, in seconds (coplay/clip.h kClipLengths): a phone has less memory than a computer, so no 2 minutes.
    static let lengths = [15, 30, 60]
    /// How many seconds a clip has; changed while one plays, it counts from then on.
    @Published var seconds: Int {
        didSet {
            UserDefaults.standard.set(seconds, forKey: "clips_seconds")
            ct_clip_set_seconds(Int32(seconds))
        }
    }
    /// The key that saves one, 0 for none.
    @Published var key: Int { didSet { UserDefaults.standard.set(key, forKey: "clips_key") } }
    /// While Settings waits for that key: each key pressed goes there (AppModel.onKey), with what is held.
    var choosing: ((Int, Set<Int>) -> Void)?
    /// Saves one (the app's model): the controller (Create held and R3), the stream menu.
    var onSave: (() -> Void)?
    /// Opens one of the kept ones on the trim page, the newest for "".
    var open: ((String) -> Void)?

    private var playing = false
    private var session: [KeptClip] = []
    private var savedAt = Date.distantPast
    private let worker = DispatchQueue(label: "clips", qos: .userInitiated)

    /// What was chosen on the trim page last, as the page keeps it.
    static var look: String {
        get { UserDefaults.standard.string(forKey: "clips_look") ?? "" }
        set { UserDefaults.standard.set(newValue, forKey: "clips_look") }
    }

    static let folder: URL = {
        let url = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0].appendingPathComponent("clips", isDirectory: true)
        try? FileManager.default.createDirectory(at: url, withIntermediateDirectories: true)
        // Not into the phone's backup: they are large, and become videos
        var values = URLResourceValues()
        values.isExcludedFromBackup = true
        var out = url
        try? out.setResourceValues(values)
        return out
    }()

    static func file(_ id: String, _ end: String = "ctclip") -> URL {
        folder.appendingPathComponent(id.filter { $0.isASCII && $0.isNumber } + "." + end)
    }

    private init() {
        wanted = UserDefaults.standard.object(forKey: "clips_wanted") as? Bool ?? true
        let length = UserDefaults.standard.integer(forKey: "clips_seconds")
        seconds = Clips.lengths.contains(length) ? length : 30
        key = UserDefaults.standard.object(forKey: "clips_key") as? Int ?? HidShortcut.command | 0x0E // ⌘K
        let names = (try? FileManager.default.contentsOfDirectory(atPath: Clips.folder.path)) ?? []
        kept = names.filter { $0.hasSuffix(".json") }.sorted(by: >).compactMap { name in
            let id = String(name.dropLast(5))
            guard FileManager.default.fileExists(atPath: Clips.file(id).path), let data = try? Data(contentsOf: Clips.file(id, "json")),
                  let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any] else { return nil }
            return KeptClip(id: id, game: o["game"] as? String ?? "", seconds: o["seconds"] as? Int ?? 0, thumb: try? Data(contentsOf: Clips.file(id, "jpg")))
        }
    }

    private func sync() {
        on = playing && wanted
        ct_clip_set_seconds(Int32(seconds))
        ct_clip_set_on(on ? 1 : 0)
    }

    /// Whether something plays now (a friend's session, one's own console, sharing); each new session begins empty.
    func playing(_ now: Bool) {
        if now == playing { return }
        playing = now
        note = nil
        waiting = now ? [] : session.filter { c in kept.contains { $0 === c } }
        session = []
        sync()
    }

    /// One was opened: nothing waits any more.
    func seen() {
        session = []
        waiting = []
        note = nil
    }

    /// Keeps the last seconds. `still`: a picture of the game; `tell`: everybody in the session; `failed`: why nothing was kept.
    func save(game: String, still: (@escaping (CGImage?) -> Void) -> Void, tell: @escaping (Int) -> Void, failed: @escaping (String) -> Void) {
        guard playing else { return }
        if !wanted { return failed("Clips are switched off under Settings › General.") }
        if saving || Date().timeIntervalSince(savedAt) < Clips.again { return } // pressed twice in the excitement: one clip
        saving = true
        let made = Int64(Date().timeIntervalSince1970 * 1000)
        let id = String(made)
        var picture: Data?
        var clip: KeptClip?
        still { image in
            guard let image, let jpeg = RoomPictures.jpeg(image, width: 480, height: 270, most: 64 * 1024) else { return }
            try? jpeg.write(to: Clips.file(id, "jpg"))
            DispatchQueue.main.async {
                picture = jpeg
                clip?.thumb = jpeg
            }
        }
        worker.async {
            let seconds = Int(ct_clip_save(Clips.file(id).path, game, made))
            if seconds > 0, let words = try? JSONSerialization.data(withJSONObject: ["seconds": seconds, "game": game, "made": made]) {
                try? words.write(to: Clips.file(id, "json"))
            }
            DispatchQueue.main.async { [self] in
                saving = false
                if seconds == 0 { return failed("There is nothing to keep yet. Try again in a moment.") }
                if seconds < 0 { return failed("The clip could not be kept: is there room on this device?") }
                savedAt = Date()
                let c = KeptClip(id: id, game: game, seconds: seconds, thumb: picture)
                clip = c
                kept.insert(c, at: 0)
                while kept.count > Clips.most { remove(kept.last!.id) }
                if playing { session.insert(c, at: 0) }
                note = c
                AppLog.info("A clip of the last \(seconds) seconds was kept")
                tell(seconds)
            }
        }
    }

    func remove(_ id: String) {
        kept.removeAll { $0.id == id }
        worker.async { for end in ["json", "jpg", "ctclip"] { try? FileManager.default.removeItem(at: Clips.file(id, end)) } }
    }
}

/// All of a clip's sound as AAC-LC (48 kHz, stereo, 192 kbit/s) by the system's encoder, and its run-up.
enum ClipAac {
    private final class Feed {
        let next: (UnsafeMutablePointer<Int16>, Int) -> Int
        let buffer = UnsafeMutablePointer<Int16>.allocate(capacity: 1024 * 2)
        init(_ next: @escaping (UnsafeMutablePointer<Int16>, Int) -> Int) { self.next = next }
        deinit { buffer.deallocate() }
    }

    /// `next` gives the following frames (at most as many as asked for), 0 at the end; `frame` gets each AAC frame.
    static func encode(_ next: @escaping (UnsafeMutablePointer<Int16>, Int) -> Int, frame: (UnsafePointer<UInt8>, Int) -> Void) -> Int? {
        var inFormat = AudioStreamBasicDescription(mSampleRate: 48000, mFormatID: kAudioFormatLinearPCM,
                                                   mFormatFlags: kLinearPCMFormatFlagIsSignedInteger | kLinearPCMFormatFlagIsPacked,
                                                   mBytesPerPacket: 4, mFramesPerPacket: 1, mBytesPerFrame: 4,
                                                   mChannelsPerFrame: 2, mBitsPerChannel: 16, mReserved: 0)
        var outFormat = AudioStreamBasicDescription(mSampleRate: 48000, mFormatID: kAudioFormatMPEG4AAC,
                                                    mFormatFlags: AudioFormatFlags(MPEG4ObjectID.AAC_LC.rawValue),
                                                    mBytesPerPacket: 0, mFramesPerPacket: 1024, mBytesPerFrame: 0,
                                                    mChannelsPerFrame: 2, mBitsPerChannel: 0, mReserved: 0)
        var made: AudioConverterRef?
        guard AudioConverterNew(&inFormat, &outFormat, &made) == noErr, let converter = made else { return nil }
        defer { AudioConverterDispose(converter) }
        var rate: UInt32 = 192_000
        AudioConverterSetProperty(converter, kAudioConverterEncodeBitRate, UInt32(MemoryLayout<UInt32>.size), &rate)
        let feed = Feed(next)
        var output = [UInt8](repeating: 0, count: 8192)
        while true {
            var packets: UInt32 = 1
            var description = AudioStreamPacketDescription()
            let status: OSStatus = output.withUnsafeMutableBytes { raw in
                var list = AudioBufferList(mNumberBuffers: 1, mBuffers: AudioBuffer(mNumberChannels: 2, mDataByteSize: UInt32(raw.count), mData: raw.baseAddress))
                let s = AudioConverterFillComplexBuffer(converter, { _, count, data, _, user in
                    let feed = Unmanaged<Feed>.fromOpaque(user!).takeUnretainedValue()
                    let n = feed.next(feed.buffer, min(1024, Int(count.pointee)))
                    count.pointee = UInt32(n)
                    data.pointee.mNumberBuffers = 1
                    data.pointee.mBuffers.mNumberChannels = 2
                    data.pointee.mBuffers.mDataByteSize = UInt32(n * 4)
                    data.pointee.mBuffers.mData = UnsafeMutableRawPointer(feed.buffer)
                    return noErr // with no frames: the end, and what it still holds comes out
                }, Unmanaged.passUnretained(feed).toOpaque(), &packets, &list, &description)
                if s == noErr && packets == 1 {
                    let size = Int(description.mDataByteSize > 0 ? description.mDataByteSize : list.mBuffers.mDataByteSize)
                    if size > 0 { frame(raw.baseAddress!.assumingMemoryBound(to: UInt8.self), size) }
                }
                return s
            }
            if status != noErr { return nil }
            if packets == 0 { break }
        }
        // Apple's encoder says its run-up
        var prime = AudioConverterPrimeInfo()
        var size = UInt32(MemoryLayout<AudioConverterPrimeInfo>.size)
        guard AudioConverterGetProperty(converter, kAudioConverterPrimeInfo, &size, &prime) == noErr, prime.leadingFrames > 0 else { return 2112 }
        return Int(prime.leadingFrames)
    }
}

/// Your clip (web/clip.html, js/clip/clipapp.js), in a web view of its own.
final class ClipsWeb: NSObject, WKScriptMessageHandler {
    var onClose: (() -> Void)?
    private let first: String
    private let supporter: Bool
    /// The emote packs the player has: those can be put into a clip.
    private let packs: [String]
    private let files = AppPageFiles()
    private let worker = DispatchQueue(label: "clip-video", qos: .userInitiated)
    /// The video being made (the worker's), and where the last one is.
    private var video: OpaquePointer?
    private let made = FileManager.default.temporaryDirectory.appendingPathComponent("clip.mp4")
    private var held: UInt32 = 0
    /// The tests (--page clip-save): the simulator's video encoder never answers, so the clip's own pictures become the
    /// video at once (ctClips.test), and it stays in the temporary folder.
    var testing = false
    lazy var view: WKWebView = makeView(self, files: files, page: "clip.html", clear: false)

    init(first: String, supporter: Bool, packs: [String] = ["free"]) {
        self.first = first
        self.supporter = supporter
        self.packs = packs
    }

    func close() {
        view.configuration.userContentController.removeScriptMessageHandler(forName: "ct")
        view.removeFromSuperview()
        worker.async { self.drop() }
    }

    /// Circle, Escape: a video under way stops, else the page closes.
    func back() { js("ctClips.back()") }

    /// A controller in hand moves around the page: its D-pad the arrows, Cross presses, Circle goes back.
    func pad(_ p: PadState) {
        let pressed = p.buttons & ~held
        held = p.buttons
        for (bit, key) in [(CT_BUTTON_DPAD_UP, "ArrowUp"), (CT_BUTTON_DPAD_DOWN, "ArrowDown"), (CT_BUTTON_DPAD_LEFT, "ArrowLeft"),
                           (CT_BUTTON_DPAD_RIGHT, "ArrowRight"), (CT_BUTTON_CROSS, "Enter"), (CT_BUTTON_CIRCLE, "Escape")]
            where pressed & UInt32(bit) != 0 {
            js("ctClips.key('\(key)')")
        }
    }

    private func drop() {
        if let video { ct_clip_video_free(video) }
        video = nil
    }

    private func js(_ code: String) {
        DispatchQueue.main.async { self.view.evaluateJavaScript("window.ctClips && " + code) }
    }

    private func load() {
        let kept = Clips.shared.kept.map { ["id": $0.id, "seconds": $0.seconds,
                                            "thumb": $0.thumb.map { "data:image/jpeg;base64," + $0.base64EncodedString() } ?? ""] as [String: Any] }
        let o: [String: Any] = ["kept": kept, "id": first, "supporter": supporter, "look": Clips.look, "packs": packs, "save": true, "share": true,
                                "cannot": "Making a video needs iOS 16.4 or newer."]
        guard let data = try? JSONSerialization.data(withJSONObject: o), let text = String(data: data, encoding: .utf8) else { return }
        js("ctClips.load(\(text))")
    }

    func userContentController(_ controller: WKUserContentController, didReceive message: WKScriptMessage) {
        guard let m = message.body as? [String: Any], let type = m["type"] as? String else { return }
        func number(_ key: String) -> Int64 { (m[key] as? NSNumber)?.int64Value ?? 0 }
        switch type {
        case "ready": load()
        case "look": Clips.look = m["look"] as? String ?? ""
        case "opened":
            let problem = m["problem"] as? String ?? ""
            AppLog.info(problem.isEmpty ? "Your clip is open" : problem)
            if testing && problem.isEmpty { js("ctClips.test()") }
        case "remove": Clips.shared.remove(m["id"] as? String ?? "")
        case "close": onClose?()
        case "begin":
            let path = Clips.file(m["id"] as? String ?? "").path
            let (from, to, w, h) = (number("from"), number("to"), number("width"), number("height"))
            let (game, voice, silent) = (number("game"), number("voice"), number("silent"))
            worker.async { [self] in
                drop()
                video = ct_clip_video_new(path, UInt32(clamping: from), UInt32(clamping: to), Int32(clamping: w), Int32(clamping: h))
                if let video { ct_clip_video_levels(video, Int32(clamping: game), Int32(clamping: voice), UInt32(truncatingIfNeeded: silent)) }
            }
        case "sound":
            // An emote's or an entrance's own sound: 48 kHz, stereo, 16 bit
            guard let text = m["data"] as? String else { return }
            let (ms, gain) = (number("ms"), number("gain"))
            worker.async { [self] in
                guard let video, let data = Data(base64Encoded: text), data.count >= 4 else { return }
                var samples = [Int16](repeating: 0, count: data.count / 2)
                _ = samples.withUnsafeMutableBytes { data.copyBytes(to: $0) }
                ct_clip_video_extra(video, UInt32(clamping: ms), Int32(clamping: gain), samples, samples.count / 2)
            }
        // What the players wear and threw, fetched and checked as for the display (HudWeb)
        case "plates": Plates.wantList { [weak self] text in self?.js("ctClips.plates(\(jsQuote(text)))") }
        case "plateArtWanted": Plates.wanted(m) { [weak self] data in self?.js("ctClips.plateArt(\(jsQuote(data)))") }
        case "emotePackWanted":
            if let pack = m["pack"] as? String {
                Emotes.wantPack(pack) { [weak self] data in self?.js("ctClips.emotePack(\(jsQuote(data.base64EncodedString())))") }
            }
        case "entranceWanted":
            if let entrance = m["entrance"] as? String {
                Entrances.want(entrance) { [weak self] data in self?.js("ctClips.entrance(\(jsQuote(data.base64EncodedString())))") }
            }
        case "picture":
            // In order: the messages come on one thread, the worker takes them one after the other
            guard let text = m["data"] as? String else { return }
            let (us, key) = (number("us"), m["key"] as? Bool ?? false)
            worker.async { [self] in
                guard let video, let data = Data(base64Encoded: text) else { return }
                _ = data.withUnsafeBytes { ct_clip_video_picture(video, $0.bindMemory(to: UInt8.self).baseAddress, data.count, us, key ? 1 : 0) }
            }
        case "end":
            let us = number("us")
            worker.async { [self] in
                let ok = finish(us)
                drop()
                AppLog.info(ok ? "A clip's video was made" : "A clip's video could not be made")
                js("ctClips.made(\(ok))")
            }
        case "stop": worker.async { self.drop() }
        case "save": worker.async { self.save() }
        case "share":
            let name = m["name"] as? String ?? "Clip.mp4"
            worker.async { self.share(name) }
        default: break
        }
    }

    /// The sound encoded and the file written.
    private func finish(_ us: Int64) -> Bool {
        guard let video else { return false }
        if ct_clip_video_sound(video, 0, nil, 0) > 0 {
            var at = 0
            var frames: [Data] = []
            let priming = ClipAac.encode({ out, n in
                let got = ct_clip_video_sound(video, at, out, n)
                at += got
                return got
            }, frame: { frames.append(Data(bytes: $0, count: $1)) })
            if let priming {
                // AAC-LC, 48 kHz, stereo
                let config: [UInt8] = [0x11, 0x90]
                ct_clip_video_aac_config(video, config, config.count, Int32(priming))
                for f in frames { f.withUnsafeBytes { ct_clip_video_aac(video, $0.bindMemory(to: UInt8.self).baseAddress, f.count) } }
            }
        }
        return ct_clip_video_finish(video, made.path, us) == 1
    }

    // ---- what becomes of it

    private func save() {
        if testing {
            let copy = FileManager.default.temporaryDirectory.appendingPathComponent("clip-test.mp4")
            try? FileManager.default.removeItem(at: copy)
            try? FileManager.default.copyItem(at: made, to: copy)
            return js("ctClips.done('Saved for the test')")
        }
        guard UIVideoAtPathIsCompatibleWithSavedPhotosAlbum(made.path) else { return js("ctClips.failed('This device cannot keep this video in Photos.')") }
        UISaveVideoAtPathToSavedPhotosAlbum(made.path, self, #selector(saved(_:error:context:)), nil)
    }

    @objc private func saved(_ path: String, error: Error?, context: UnsafeRawPointer?) {
        js(error == nil ? "ctClips.done('Saved in Photos')"
            : "ctClips.failed('Photos did not take it. ControlTogether may need to be allowed to add to Photos, in the Settings app.')")
    }

    private func share(_ name: String) {
        let folder = FileManager.default.temporaryDirectory.appendingPathComponent("clip-share", isDirectory: true)
        try? FileManager.default.removeItem(at: folder)
        try? FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
        let safe = String(name.map { "/\\:*?\"<>|".contains($0) ? " " : $0 }.prefix(120))
        let file = folder.appendingPathComponent(safe.isEmpty ? "Clip.mp4" : safe)
        guard (try? FileManager.default.copyItem(at: made, to: file)) != nil else { return js("ctClips.failed('The video could not be shared.')") }
        js("ctClips.done('')")
        DispatchQueue.main.async {
            let vc = UIActivityViewController(activityItems: [file], applicationActivities: nil)
            guard let top = UIApplication.shared.connectedScenes.compactMap({ ($0 as? UIWindowScene)?.keyWindow }).first?.rootViewController else { return }
            var shown = top
            while let p = shown.presentedViewController { shown = p }
            vc.popoverPresentationController?.sourceView = shown.view
            vc.popoverPresentationController?.sourceRect = CGRect(x: shown.view.bounds.midX, y: shown.view.bounds.maxY - 60, width: 0, height: 0)
            shown.present(vc, animated: true)
        }
    }
}

// ---- the views

struct ClipsView: UIViewRepresentable {
    let web: ClipsWeb
    func makeUIView(context: Context) -> WKWebView {
        web.view.removeFromSuperview()
        return web.view
    }
    func updateUIView(_ uiView: WKWebView, context: Context) {}
}

/// A key of the app's own that the player chooses (the clips'): its modifiers and its HID usage in one number.
enum HidShortcut {
    static let control = 0x100, shift = 0x200, option = 0x400, command = 0x800

    /// What was pressed, or 0 where it cannot be one: a letter or a digit needs ⌃, ⌥ or ⌘, F1 to F24 nothing.
    static func of(_ usage: Int, held: Set<Int>) -> Int {
        let mods = (held.contains(0xE0) || held.contains(0xE4) ? control : 0) | (held.contains(0xE1) || held.contains(0xE5) ? shift : 0)
            | (held.contains(0xE2) || held.contains(0xE6) ? option : 0) | (held.contains(0xE3) || held.contains(0xE7) ? command : 0)
        switch usage {
        case 0x3A...0x45, 0x68...0x73: return mods | usage
        case 0x04...0x27: return mods & ~shift != 0 ? mods | usage : 0
        default: return 0
        }
    }

    /// "⌘K", "F13"; "" for none.
    static func text(_ key: Int) -> String {
        let u = key & 0xFF
        let name: String
        switch u {
        case 0x04...0x1D: name = String(UnicodeScalar(UInt8(0x41 + u - 0x04)))
        case 0x1E...0x26: name = String(u - 0x1D)
        case 0x27: name = "0"
        case 0x3A...0x45: name = "F\(u - 0x39)"
        case 0x68...0x73: name = "F\(u - 0x68 + 13)"
        default: return ""
        }
        return (key & control != 0 ? "⌃" : "") + (key & option != 0 ? "⌥" : "") + (key & shift != 0 ? "⇧" : "") + (key & command != 0 ? "⌘" : "") + name
    }

    /// What the app has this key for already, in words, or "" (AppModel.shortcut).
    static func use(_ key: Int) -> String {
        switch key {
        case command | 0x12: return "the stream menu"
        case command | 0x17: return "the chat"
        case command | shift | 0x16: return "the stream statistics"
        default: return ""
        }
    }
}

/// "Clip key" (the desktop's KeyButton.qml): press it, then the key. Only where a keyboard is there.
struct ClipKeyRow: View {
    @ObservedObject private var clips = Clips.shared
    @State private var waiting = false
    @State private var hint = ""
    private let there = GCKeyboardThere.now

    var body: some View {
        if there {
            SRow("Clip key", waiting ? hint : clips.key == 0 ? "None: the stream menu, or Create held and R3."
                     : "While you play, on a keyboard or a macro pad at this device.",
                 keywords: "clip hotkey shortcut key keyboard stream deck save", enabled: clips.wanted, sub: true) {
                SButton(waiting ? "Press the key…" : clips.key == 0 ? "None" : HidShortcut.text(clips.key)) {
                    if waiting { done() } else { wait() }
                }
            }
            .onDisappear { done() }
        }
    }

    private func done() {
        waiting = false
        clips.choosing = nil
    }

    private func wait() {
        waiting = true
        hint = "Press it now. Escape keeps the one you have, Delete leaves none."
        clips.choosing = { usage, held in
            if (0xE0...0xE7).contains(usage) { return } // a modifier alone: the rest comes
            if usage == 0x29 { return done() }
            if usage == 0x2A || usage == 0x4C {
                clips.key = 0
                return done()
            }
            let key = HidShortcut.of(usage, held: held)
            let use = HidShortcut.use(key)
            if key == 0 {
                hint = "That one cannot be it: ⌘, ⌃ or ⌥ with a letter or a digit, or F1 to F24."
            } else if !use.isEmpty {
                hint = "\(HidShortcut.text(key)) is for \(use) already. Press another one."
            } else {
                clips.key = key
                done()
            }
        }
    }
}

/// "Save clip" among the stream menu's ways out, as the desktop's: there while something plays and clips are on.
struct ClipPill: View {
    @ObservedObject private var clips = Clips.shared
    var close: () -> Void = {}
    var body: some View {
        if clips.on {
            TopPill(text: "Save clip", icon: "clip", hint: "Keeps the last \(clips.seconds) seconds, to make a video of them", id: "menu.clip") {
                close()
                clips.onSave?()
            }
        }
    }
}

/// The kept clips on the start page, there once one was saved.
struct YourClipsButton: View {
    @ObservedObject private var clips = Clips.shared
    var size: CGFloat = 46
    var trailing: CGFloat = 0
    var body: some View {
        if !clips.kept.isEmpty {
            CtIconButton(icon: "clip", label: "Your clips", size: size) { clips.open?("") }.padding(.trailing, trailing)
        }
    }
}

/// Whether something plays, the note that a clip was kept (over the game, or on the start page afterwards), and the trim page.
struct ClipsLayer: View {
    @EnvironmentObject var model: AppModel
    @ObservedObject private var clips = Clips.shared
    @ObservedObject private var night = GameNight.shared
    /// The start page with nothing over it, read while a note waits.
    let allowed: () -> Bool
    @State private var free = false
    @State private var tick = Timer.publish(every: 1.5, on: .main, in: .common).autoconnect()

    private var plays: Bool { model.session != nil || model.consoleSession != nil || model.hostShare != nil || model.deviceShare.host != nil }
    /// One's own console without a room: only oneself is in a clip.
    private var alone: Bool { model.consoleSession != nil && model.session == nil && model.hostShare == nil }

    var body: some View {
        ZStack {
            if model.clipsWeb == nil {
                if plays, let c = clips.note {
                    VStack {
                        ClipNote(clip: c, waiting: 0, onOpen: { clips.open?(c.id) }, onClose: { clips.note = nil })
                            .frame(maxWidth: 520).padding(.horizontal, 16).padding(.top, 58)
                        Spacer()
                    }
                    .task(id: c.id) {
                        try? await Task.sleep(nanoseconds: 8_000_000_000)
                        if clips.note === c { clips.note = nil }
                    }
                } else if !plays, let c = clips.waiting.first, night.note == nil, night.sheet == nil, free {
                    VStack {
                        Spacer()
                        ClipNote(clip: c, waiting: clips.waiting.count, onOpen: { clips.open?(c.id) }, onClose: { clips.waiting = [] })
                            .frame(maxWidth: 560).padding(16)
                    }
                    .task(id: c.id) {
                        try? await Task.sleep(nanoseconds: 60_000_000_000)
                        clips.waiting = []
                    }
                }
            }
            if let web = model.clipsWeb {
                ClipsView(web: web).ignoresSafeArea(edges: .bottom).background(Ct.ground.ignoresSafeArea())
            }
        }
        .onReceive(tick) { _ in if !clips.waiting.isEmpty && free != allowed() { free.toggle() } }
        .onAppear { told() }
        .onChange(of: plays) { _ in told() }
        .onChange(of: alone) { _ in told() }
    }

    private func told() {
        clips.playing(plays)
        guard alone else { return }
        let look = model.settings.ownLook()
        let skin = look.skin ?? Data()
        skin.withUnsafeBytes {
            ct_clip_alone_look(model.shownKind(), look.colour, look.colourDs4, look.colourXb, look.plate,
                               skin.isEmpty ? nil : $0.bindMemory(to: UInt8.self).baseAddress, skin.count)
        }
        let picture = model.avatar ?? Data()
        picture.withUnsafeBytes { ct_clip_alone(model.nightName, $0.bindMemory(to: UInt8.self).baseAddress, picture.count) }
    }
}

/// As the desktop's ClipNote.qml.
private struct ClipNote: View {
    @ObservedObject var clip: KeptClip
    let waiting: Int
    let onOpen: () -> Void
    let onClose: () -> Void
    @Environment(\.ctScreen) private var screen

    private var title: String {
        waiting > 1 ? "\(waiting) clips of this evening are waiting" : waiting == 1 ? "Your clip of this evening is waiting"
            : "The last \(clip.seconds) seconds are saved"
    }

    var body: some View {
        HStack(spacing: 12) {
            // An iPhone held upright has no room for the picture beside the words
            if screen.width >= 480 {
                ZStack {
                    Color(hex: 0x08061A)
                    if let data = clip.thumb, let image = UIImage(data: data) { Image(uiImage: image).resizable().scaledToFill() }
                }
                .frame(width: 86, height: 48).clipShape(RoundedRectangle(cornerRadius: 10, style: .continuous))
            }
            VStack(alignment: .leading, spacing: 2) {
                Text(title).font(Ct.font(14, .bold)).foregroundColor(Ct.text).lineLimit(2)
                Text(waiting > 0 ? "Cut it and make a video of it, wide or upright" : "Make a video of them now, or after the game")
                    .font(Ct.font(12)).foregroundColor(Ct.textSoft).lineLimit(2)
            }
            .fixedSize(horizontal: false, vertical: true)
            Spacer(minLength: 0)
            Button("Open", action: onOpen).buttonStyle(CtButtonStyle(primary: true, h: 16, v: 8))
            Button(action: onClose) { CtIcon(name: "close", color: Ct.textSoft).frame(width: 16, height: 16).padding(10) }
                .accessibilityLabel("Close")
        }
        .padding(.leading, screen.width >= 480 ? 10 : 16).padding(.trailing, 6).padding(.vertical, 8)
        .background(RoundedRectangle(cornerRadius: 18, style: .continuous)
            .fill(LinearGradient(stops: [.init(color: Color(hex: 0x2B1F55), location: 0), .init(color: Ct.cardHigh, location: 0.6)],
                                 startPoint: .leading, endPoint: .trailing)))
        .overlay(RoundedRectangle(cornerRadius: 18, style: .continuous).stroke(Color(red: 140 / 255, green: 82 / 255, blue: 1).opacity(0.4), lineWidth: 1))
    }
}

extension AppModel {
    func openClip(_ id: String) {
        guard let one = Clips.shared.kept.first(where: { $0.id == id }) ?? Clips.shared.kept.first, clipsWeb == nil else { return }
        // Nothing stays pressed in the game meanwhile
        session?.setPad(PadState())
        consoleSession?.setPad(PadState())
        Clips.shared.seen()
        let web = ClipsWeb(first: one.id, supporter: !settings.validSupporterKey.isEmpty,
                           packs: Emotes.packs(proofs: settings.proofs, seed: settings.installationSeed))
        web.onClose = { [weak self] in self?.closeClips() }
        clipsWeb = web
        syncAway()
    }

    func closeClips() {
        clipsWeb?.close()
        clipsWeb = nil
        syncAway()
        sendPad()
    }

    /// Save clip (the menu, its key, the controller): of the friend's session, one's own console or what is shared from here.
    func saveClip() {
        let host = hostShare ?? deviceShare.host
        Clips.shared.save(game: host?.nightGame.game ?? "", still: { [self] done in
            if let s = session { s.still(done) } else if let c = consoleSession { c.still(done) } else if let h = host { h.still(done) } else { done(nil) }
        }, tell: { [weak self] seconds in
            if let s = self?.session { s.tellClip(seconds) } else { host?.tellClip(seconds) }
        }, failed: { [weak self] why in
            self?.notice = why
            DispatchQueue.main.asyncAfter(deadline: .now() + 4) { if self?.notice == why { self?.notice = nil } }
        })
    }
}
