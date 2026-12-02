// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Music of one's own to the room (ctroom.h, ct_music_*), as the desktop app's music player
// (gui/src/roommusicfiles.cpp): songs picked from Files, kept with their bookmarks so that the list
// comes back next time, decoded by AVFoundation when the core asks (16-bit samples at the file's own
// rate, which the core takes to 48 kHz and sends as the room's music), their tags and covers read
// here. As a guest where the host lets guests play music to the room (the last who starts plays), or
// as the host; a friend's music played to the host's room is heard through it too.

import AVFoundation
import CTCore
import SwiftUI
import UIKit

/// A song of the list, as the core's state says it.
struct OwnSong: Equatable, Identifiable {
    let index: Int
    let uri: String
    let title: String
    let artist: String
    let album: String
    let durationMs: Int
    var id: String { "\(index)-\(uri)" }
}

/// What the player shows (ct_music_state_json).
struct OwnMusicState: Equatable {
    struct Friend: Equatable {
        var title = ""
        var artist = ""
        var album = ""
        /// Its cover by hash (OwnMusic.friendCovers).
        var cover = ""
        var playing = false
        var positionMs = 0
        var durationMs = 0
    }

    var host = false
    /// Ours is the room's music.
    var on = false
    var playing = false
    var current = -1
    var track = 0
    var positionMs = 0
    var durationMs = 0
    var shuffle = false
    /// 0 off, 1 the whole list, 2 this song (CT_MUSIC_REPEAT_*).
    var repeatMode = 0
    var list: [OwnSong] = []
    /// We may play to the room now: always as the host, a guest where the host lets guests.
    var may = false
    var guestsControl = false
    var guestsPlay = false
    /// Hosting: the slot of a friend whose music plays to the room (0 none), their name and what it is.
    var dj = 0
    var djName = ""
    var djNow = Friend()
    var notice = ""
    var noticeSeq = 0

    /// Ours plays to the room now.
    var sounding: Bool { on && playing }

    static func parse(_ json: String) -> OwnMusicState? {
        guard let data = json.data(using: .utf8),
              let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any] else { return nil }
        var s = OwnMusicState()
        s.host = o["host"] as? Bool ?? false
        s.on = o["on"] as? Bool ?? false
        s.playing = o["playing"] as? Bool ?? false
        s.current = o["current"] as? Int ?? -1
        s.track = o["track"] as? Int ?? 0
        s.positionMs = o["positionMs"] as? Int ?? 0
        s.durationMs = o["durationMs"] as? Int ?? 0
        s.shuffle = o["shuffle"] as? Bool ?? false
        s.repeatMode = o["repeat"] as? Int ?? 0
        s.list = (o["list"] as? [[String: Any]] ?? []).enumerated().map { i, t in
            OwnSong(index: i, uri: t["uri"] as? String ?? "", title: t["title"] as? String ?? "", artist: t["artist"] as? String ?? "",
                    album: t["album"] as? String ?? "", durationMs: t["durationMs"] as? Int ?? 0)
        }
        s.may = o["may"] as? Bool ?? false
        s.guestsControl = o["guestsControl"] as? Bool ?? false
        s.guestsPlay = o["guestsPlay"] as? Bool ?? false
        s.dj = o["dj"] as? Int ?? 0
        s.djName = o["djName"] as? String ?? ""
        if let d = o["djNow"] as? [String: Any] {
            s.djNow = Friend(title: d["title"] as? String ?? "", artist: d["artist"] as? String ?? "", album: d["album"] as? String ?? "",
                             cover: d["cover"] as? String ?? "", playing: d["playing"] as? Bool ?? false,
                             positionMs: d["positionMs"] as? Int ?? 0, durationMs: d["durationMs"] as? Int ?? 0)
        }
        s.notice = o["notice"] as? String ?? ""
        s.noticeSeq = o["noticeSeq"] as? Int ?? 0
        return s
    }
}

/// A value filled in by an async task, for code that waits for it on a thread of its own.
private final class Waited<T> {
    var value: T?
}

final class OwnMusic: ObservableObject {
    /// The AudioOut stream for one's own music (heard at the Music volume, apart from the room's).
    static let stream: Int32 = 2

    @Published private(set) var state = OwnMusicState()
    /// When the state came: the position is counted on from it while ours plays.
    @Published private(set) var stateAt = Date()
    /// The list's covers, by the song's uri.
    @Published private(set) var covers: [String: UIImage] = [:]
    /// A friend's cover while their music plays to the room (hosting), by hash.
    @Published private(set) var friendCovers: [String: Data] = [:]
    /// What the core has to say (somebody else's music took over, the host stopped music from guests), for a while.
    @Published private(set) var notice: String?

    let hosting: Bool
    private let lock = NSLock()
    private var music: OpaquePointer?
    /// The files by the uri the core knows them by: their bookmarks (with lock).
    private var files: [String: Data] = [:]
    private let decoding = DispatchQueue(label: "ct.ownmusic.decode", qos: .userInitiated)
    private let hear: (UnsafePointer<Int16>, Int) -> Void
    private var lastNotice = 0
    /// The list is written down only once the one kept from last time is in (or the player changed it).
    private var saving = false
    private var restoredCount = 0

    private static let listKey = "own_music_list"
    private static let shuffleKey = "own_music_shuffle"
    private static let repeatKey = "own_music_repeat"

    private init(hosting: Bool, hear: @escaping (UnsafePointer<Int16>, Int) -> Void) {
        self.hosting = hosting
        self.hear = hear
    }

    /// The player of a session we joined (after ct_session_start); free it with close() before the session.
    static func guest(_ session: OpaquePointer, hear: @escaping (UnsafePointer<Int16>, Int) -> Void) -> OwnMusic? {
        let m = OwnMusic(hosting: false, hear: hear)
        var cb = m.callbacks()
        guard let p = ct_music_new_guest(session, &cb) else { return nil }
        m.attach(p)
        return m
    }

    /// The host's player (after ct_host_start); free it with close() before the host.
    static func host(_ host: OpaquePointer, hear: @escaping (UnsafePointer<Int16>, Int) -> Void) -> OwnMusic? {
        let m = OwnMusic(hosting: true, hear: hear)
        var cb = m.callbacks()
        guard let p = ct_music_new_host(host, &cb) else { return nil }
        m.attach(p)
        return m
    }

    private static func of(_ user: UnsafeMutableRawPointer) -> OwnMusic {
        Unmanaged<OwnMusic>.fromOpaque(user).takeUnretainedValue()
    }

    private func callbacks() -> ct_music_callbacks {
        var cb = ct_music_callbacks()
        cb.user = Unmanaged.passUnretained(self).toOpaque()
        cb.open = { user, uri, position, gen in
            guard let user, let uri else { return }
            let m = OwnMusic.of(user)
            let file = String(cString: uri)
            m.decoding.async { m.decode(file, from: Int(position), gen: gen) }
        }
        cb.state = { user, json in
            guard let user, let json, let s = OwnMusicState.parse(String(cString: json)) else { return }
            let m = OwnMusic.of(user)
            DispatchQueue.main.async { m.apply(s) }
        }
        cb.audio = { user, pcm, frames in
            guard let user, let pcm else { return }
            OwnMusic.of(user).hear(pcm, Int(frames))
        }
        cb.blob = { user, hash, data, size in
            guard let user, let hash, let data else { return }
            let key = String(cString: hash)
            let bytes = Data(bytes: data, count: size)
            let m = OwnMusic.of(user)
            DispatchQueue.main.async { m.friendCovers[key] = bytes }
        }
        return cb
    }

    private func attach(_ p: OpaquePointer) {
        lock.lock()
        music = p
        lock.unlock()
        restore()
    }

    /// Frees the player (ours stops playing to the room). The decoding stops by itself.
    func close() {
        lock.lock()
        let m = music
        music = nil
        lock.unlock()
        if let m { ct_music_free(m) }
    }

    private func with(_ body: (OpaquePointer) -> Void) {
        lock.lock()
        defer { lock.unlock() }
        if let m = music { body(m) }
    }

    // ---- what the player's screen does (main thread)

    /// Songs picked in Files: added at once with their file names, their tags and covers a moment later.
    func add(_ urls: [URL]) {
        saving = true
        for url in urls {
            let scoped = url.startAccessingSecurityScopedResource()
            defer { if scoped { url.stopAccessingSecurityScopedResource() } }
            guard let bookmark = try? url.bookmarkData() else { continue }
            let uri = url.absoluteString
            lock.lock()
            files[uri] = bookmark
            lock.unlock()
            with { _ = ct_music_add($0, uri, url.deletingPathExtension().lastPathComponent, "", "", 0) }
            readTags(uri, bookmark)
        }
    }

    func play(_ index: Int) { with { ct_music_play($0, Int32(index)) } }
    func playNext(_ index: Int) { with { ct_music_play_next($0, Int32(index)) } }
    /// Pause, or play (with nothing chosen yet, the first song).
    func toggle() {
        let on = state.sounding
        with { ct_music_set_playing($0, on ? 0 : 1) }
    }
    func next() { with { ct_music_next($0) } }
    func previous() { with { ct_music_previous($0) } }
    func seek(_ ms: Int) { with { ct_music_seek($0, UInt32(max(0, ms))) } }
    func remove(_ index: Int) {
        saving = true
        with { ct_music_remove($0, Int32(index)) }
    }
    func move(_ from: Int, _ to: Int) {
        saving = true
        with { ct_music_move($0, Int32(from), Int32(to)) }
    }
    func clear() {
        saving = true
        with { ct_music_clear($0) }
    }
    func setShuffle(_ on: Bool) {
        with { ct_music_set_shuffle($0, on ? 1 : 0) }
        UserDefaults.standard.set(on, forKey: Self.shuffleKey)
    }
    /// Off, the whole list, this song, and round again.
    func cycleRepeat() {
        let mode = (state.repeatMode + 1) % 3
        with { ct_music_set_repeat($0, Int32(mode)) }
        UserDefaults.standard.set(mode, forKey: Self.repeatKey)
    }
    /// Ours stops playing to the room ("Stop the music"); the list stays.
    func stop() { with { ct_music_stop($0) } }
    /// Hosting: whether friends control our music and play their own to the room.
    func setGuests(control: Bool, play: Bool) { with { ct_music_set_guests($0, control ? 1 : 0, play ? 1 : 0) } }

    /// Where the song that plays is now, counted on from the last state while ours plays.
    func position(at date: Date) -> Int {
        var at = state.positionMs
        if state.sounding { at += Int(date.timeIntervalSince(stateAt) * 1000) }
        let length = state.durationMs
        return length > 0 ? min(max(0, at), length) : max(0, at)
    }

    private func apply(_ s: OwnMusicState) {
        let listChanged = s.list != state.list
        if s.list.count >= restoredCount { saving = true }
        state = s
        stateAt = Date()
        if s.noticeSeq != lastNotice {
            lastNotice = s.noticeSeq
            if !s.notice.isEmpty {
                notice = s.notice
                let shown = s.noticeSeq
                DispatchQueue.main.asyncAfter(deadline: .now() + 6) { [weak self] in
                    if self?.lastNotice == shown { self?.notice = nil }
                }
            }
        }
        if listChanged && saving { save() }
    }

    // ---- the list kept for next time (UserDefaults: each song's bookmark and tags)

    private func save() {
        lock.lock()
        let known = files
        lock.unlock()
        let list: [[String: Any]] = state.list.compactMap { t in
            guard let bookmark = known[t.uri] else { return nil }
            return ["bm": bookmark, "title": t.title, "artist": t.artist, "album": t.album, "durationMs": t.durationMs]
        }
        UserDefaults.standard.set(list, forKey: Self.listKey)
    }

    private func restore() {
        let d = UserDefaults.standard
        let saved = d.array(forKey: Self.listKey) as? [[String: Any]] ?? []
        var count = 0
        for e in saved {
            guard let bookmark = e["bm"] as? Data, let url = Self.resolve(bookmark) else { continue }
            let uri = url.absoluteString
            lock.lock()
            files[uri] = bookmark
            lock.unlock()
            let title = e["title"] as? String ?? url.deletingPathExtension().lastPathComponent
            with {
                _ = ct_music_add($0, uri, title, e["artist"] as? String ?? "", e["album"] as? String ?? "",
                                 UInt32(max(0, e["durationMs"] as? Int ?? 0)))
            }
            count += 1
            readTags(uri, bookmark)
        }
        restoredCount = count
        if count == 0 { saving = true }
        let shuffle = d.bool(forKey: Self.shuffleKey)
        let mode = d.integer(forKey: Self.repeatKey)
        with { m in
            if shuffle { ct_music_set_shuffle(m, 1) }
            if mode != 0 { ct_music_set_repeat(m, Int32(mode)) }
        }
    }

    private static func resolve(_ bookmark: Data) -> URL? {
        var stale = false
        return try? URL(resolvingBookmarkData: bookmark, options: [], relativeTo: nil, bookmarkDataIsStale: &stale)
    }

    // ---- a song's tags and cover, read in the background

    private func readTags(_ uri: String, _ bookmark: Data) {
        Task.detached(priority: .utility) { [weak self] in
            guard let url = OwnMusic.resolve(bookmark) else { return }
            let scoped = url.startAccessingSecurityScopedResource()
            defer { if scoped { url.stopAccessingSecurityScopedResource() } }
            let asset = AVURLAsset(url: url)
            guard let loaded = try? await asset.load(.commonMetadata, .duration) else { return }
            let (metadata, duration) = loaded
            var title = "", artist = "", album = ""
            var artwork: Data?
            for item in metadata {
                switch item.commonKey {
                case .some(.commonKeyTitle): title = (try? await item.load(.stringValue)).flatMap { $0 } ?? ""
                case .some(.commonKeyArtist): artist = (try? await item.load(.stringValue)).flatMap { $0 } ?? ""
                case .some(.commonKeyAlbumName): album = (try? await item.load(.stringValue)).flatMap { $0 } ?? ""
                case .some(.commonKeyArtwork):
                    if artwork == nil { artwork = (try? await item.load(.dataValue)).flatMap { $0 } }
                default: break
                }
            }
            let seconds = CMTimeGetSeconds(duration)
            let ms = seconds.isFinite && seconds > 0 ? UInt32(min(seconds * 1000, Double(UInt32.max))) : 0
            let jpeg = artwork.flatMap(OwnMusic.coverJpeg)
            guard let self else { return }
            let cover = jpeg ?? Data()
            cover.withUnsafeBytes { raw in
                let bytes = cover.isEmpty ? nil : raw.bindMemory(to: UInt8.self).baseAddress
                self.with { ct_music_tags($0, uri, title, artist, album, ms, bytes, cover.count) }
            }
            if let jpeg, let image = UIImage(data: jpeg) {
                await MainActor.run { self.covers[uri] = image }
            }
        }
    }

    /// A cover for the room: square from its middle, at most 320 x 320 and 48 KB, JPEG.
    static func coverJpeg(_ data: Data) -> Data? {
        guard let image = UIImage(data: data), let cg = image.cgImage else { return nil }
        let side = CGFloat(min(cg.width, cg.height))
        guard side > 0 else { return nil }
        let crop = CGRect(x: (CGFloat(cg.width) - side) / 2, y: (CGFloat(cg.height) - side) / 2, width: side, height: side)
        guard let square = cg.cropping(to: crop) else { return nil }
        var size = min(320, side)
        var quality: CGFloat = 0.85
        let format = UIGraphicsImageRendererFormat()
        format.scale = 1
        while true {
            let drawn = UIGraphicsImageRenderer(size: CGSize(width: size, height: size), format: format).image { _ in
                UIImage(cgImage: square).draw(in: CGRect(x: 0, y: 0, width: size, height: size))
            }
            guard let out = drawn.jpegData(compressionQuality: quality) else { return nil }
            if out.count <= 48 * 1024 { return out }
            if size <= 96 { return nil }
            if quality > 0.55 { quality -= 0.1 } else { size = (size * 0.8).rounded() }
        }
    }

    // ---- decoding: what the core asked for, as long as it is the song it wants (on `decoding`)

    private func feed(_ gen: UInt32, _ pcm: UnsafePointer<Int16>?, _ frames: Int, _ channels: Int, _ rate: Int) -> Int32 {
        lock.lock()
        defer { lock.unlock() }
        guard let m = music else { return 0 }
        return ct_music_feed(m, gen, pcm, frames, Int32(channels), Int32(rate))
    }

    private func ended(_ gen: UInt32) { with { ct_music_feed_end($0, gen) } }

    private static func audioTrack(_ asset: AVURLAsset) -> AVAssetTrack? {
        let done = DispatchSemaphore(value: 0)
        let found = Waited<AVAssetTrack>()
        asset.loadTracks(withMediaType: .audio) { tracks, _ in
            found.value = tracks?.first
            done.signal()
        }
        done.wait()
        return found.value
    }

    private func decode(_ uri: String, from position: Int, gen: UInt32) {
        // Another song asked for meanwhile: this one is stale already
        if feed(gen, nil, 0, 2, 48000) == 0 { return }
        lock.lock()
        let bookmark = files[uri]
        lock.unlock()
        guard let bookmark, let url = Self.resolve(bookmark) else { ended(gen); return }
        let scoped = url.startAccessingSecurityScopedResource()
        defer { if scoped { url.stopAccessingSecurityScopedResource() } }
        let asset = AVURLAsset(url: url)
        guard let track = Self.audioTrack(asset), let reader = try? AVAssetReader(asset: asset) else { ended(gen); return }
        // 16-bit samples, interleaved, at the file's own rate and channels: the core takes them to 48 kHz stereo
        let output = AVAssetReaderTrackOutput(track: track, outputSettings: [
            AVFormatIDKey: kAudioFormatLinearPCM,
            AVLinearPCMBitDepthKey: 16,
            AVLinearPCMIsFloatKey: false,
            AVLinearPCMIsBigEndianKey: false,
            AVLinearPCMIsNonInterleaved: false,
        ])
        output.alwaysCopiesSampleData = false
        guard reader.canAdd(output) else { ended(gen); return }
        reader.add(output)
        if position > 0 {
            reader.timeRange = CMTimeRange(start: CMTime(value: CMTimeValue(position), timescale: 1000), duration: .positiveInfinity)
        }
        guard reader.startReading() else { ended(gen); return }
        defer { if reader.status == .reading { reader.cancelReading() } }
        var samples = [Int16]()
        while let buffer = output.copyNextSampleBuffer() {
            guard let description = CMSampleBufferGetFormatDescription(buffer),
                  let format = CMAudioFormatDescriptionGetStreamBasicDescription(description)?.pointee,
                  let block = CMSampleBufferGetDataBuffer(buffer) else { continue }
            let channels = Int(format.mChannelsPerFrame)
            let rate = Int(format.mSampleRate)
            let bytes = CMBlockBufferGetDataLength(block)
            guard channels > 0, rate > 0, bytes >= 2 * channels else { continue }
            if samples.count < bytes / 2 { samples = [Int16](repeating: 0, count: bytes / 2) }
            let copied = samples.withUnsafeMutableBytes { raw in
                CMBlockBufferCopyDataBytes(block, atOffset: 0, dataLength: bytes, destination: raw.baseAddress!) == kCMBlockBufferNoErr
            }
            guard copied else { continue }
            let frames = bytes / 2 / channels
            var result = samples.withUnsafeBufferPointer { feed(gen, $0.baseAddress, frames, channels, rate) }
            // It plays in real time: enough waits now, so ask again in a moment
            while result == 2 {
                Thread.sleep(forTimeInterval: 0.03)
                result = feed(gen, nil, 0, channels, rate)
            }
            if result == 0 { return } // another song, or the player is gone
        }
        ended(gen)
    }
}
