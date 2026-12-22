// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The stream's own sounds, as the desktop's alerts and SceneMusic make them (gui/src/livealerts.cpp,
// gui/src/scenemusic.cpp): an alert's sound decoded whole into the stream's mix, played out after any
// still playing (and on this device too where the page says so); a scene's music decoded a quarter
// of a second ahead into the mix, at its level, fading in and out over 1.5 s when the scene changes.
// A single track loops; several play in order (or shuffled) and start over; a file that cannot be
// played is skipped, and when none can, the scene's own track plays. Where a sound comes from:
// "builtin:<name>" the app's (web/live/sounds, gui/res/sounds), "look:<id>/<file>" a look's,
// "own:<name>" a file of the player's own (Application Support/live-own).

import AVFoundation
import CTCore

final class LiveSound: NSObject, AVAudioPlayerDelegate {
    static let shared = LiveSound()

    private let queue = DispatchQueue(label: "ct.live.sound")
    private static let rate = 48000.0
    private static let fadeSamples = 1.5 * rate
    private let format = AVAudioFormat(commonFormat: .pcmFormatFloat32, sampleRate: rate, channels: 2, interleaved: false)!

    /// The desktop's level curve: (v/100)^2.
    static func gain(_ volume: Double) -> Float {
        let v = max(0, min(1, volume / 100))
        return Float(v * v)
    }

    /// The file behind a sound's name, or nil.
    static func file(_ src: String) -> URL? {
        if src.hasPrefix("builtin:") {
            let name = String(src.dropFirst(8))
            guard LivePageFiles.safe(name) else { return nil }
            return LivePageFiles.bundleWeb?.appendingPathComponent("live/sounds/\(name).flac")
        }
        if src.hasPrefix("look:") {
            let rest = src.dropFirst(5)
            guard let slash = rest.firstIndex(of: "/") else { return nil }
            let id = String(rest[..<slash]), name = String(rest[rest.index(after: slash)...])
            guard LivePageFiles.safe(id), LivePageFiles.safe(name) else { return nil }
            return LiveLooks.file(id: id, name: name)
        }
        if src.hasPrefix("own:") {
            let name = String(src.dropFirst(4))
            guard LivePageFiles.safe(name) else { return nil }
            return LivePageFiles.ownFolder.appendingPathComponent(name)
        }
        return nil
    }

    // ---- an alert's sound

    private var players: [AVAudioPlayer] = []

    func play(src: String, volume: Double, stream: Bool, here: Bool, on pictures: Int32 = 3) {
        guard let url = LiveSound.file(src) else { return }
        let gain = LiveSound.gain(volume)
        if here {
            DispatchQueue.main.async { [self] in
                guard let p = try? AVAudioPlayer(contentsOf: url) else { return }
                p.volume = gain
                p.delegate = self
                players.append(p)
                p.play()
            }
        }
        guard stream else { return }
        queue.async { [self] in
            guard ct_live_running() != 0, let reader = Reader(url: url, format: format) else { return }
            var pcm: [Int16] = []
            while let chunk = reader.read(4096), chunk.frameLength > 0 {
                append(chunk, gain: gain, to: &pcm)
                if pcm.count > Int(LiveSound.rate) * 2 * 30 { break } // 30 s at most
            }
            guard !pcm.isEmpty else { return }
            pcm.withUnsafeBufferPointer { ct_live_pcm(Int32(CT_LIVE_EFFECT), pictures, $0.baseAddress, pcm.count / 2, 2, Int32(LiveSound.rate)) }
        }
    }

    func audioPlayerDidFinishPlaying(_ player: AVAudioPlayer, successfully flag: Bool) {
        players.removeAll { $0 === player }
    }

    private func append(_ buffer: AVAudioPCMBuffer, gain: Float, to pcm: inout [Int16]) {
        guard let data = buffer.floatChannelData else { return }
        let n = Int(buffer.frameLength)
        let right = buffer.format.channelCount > 1 ? 1 : 0
        pcm.reserveCapacity(pcm.count + n * 2)
        for i in 0..<n {
            pcm.append(LiveSound.sample(data[0][i] * gain))
            pcm.append(LiveSound.sample(data[right][i] * gain))
        }
    }

    private static func sample(_ v: Float) -> Int16 { Int16(max(-32768, min(32767, (v * 32767).rounded()))) }

    // ---- a scene's music

    /// One scene's music: its list, what plays, how loud and where its fade is.
    private final class Program {
        let key: String
        var list: [URL]
        let fallback: URL?
        let shuffle: Bool
        var at = -1
        var reader: Reader?
        var gain: Float
        var targetGain: Float
        var fade: Float = 0
        var fadingOut = false
        var usingFallback = false
        init(key: String, list: [URL], fallback: URL?, shuffle: Bool, gain: Float) {
            self.key = key
            self.list = list
            self.fallback = fallback
            self.shuffle = shuffle
            self.gain = gain
            self.targetGain = gain
        }
    }

    private var programs: [Program] = []
    private var timer: DispatchSourceTimer?

    /// The scene's music now ([] fades out what plays).
    func music(src: [String], fallback: String?, shuffle: Bool, volume: Double) {
        queue.async { [self] in
            let gain = LiveSound.gain(volume)
            let key = src.joined(separator: "|") + "/\(shuffle)/" + (fallback ?? "")
            if src.isEmpty && (fallback ?? "").isEmpty {
                programs.forEach { $0.fadingOut = true }
                return
            }
            if let now = programs.last, !now.fadingOut, now.key == key {
                now.targetGain = gain // only the level changed
                return
            }
            programs.forEach { $0.fadingOut = true }
            var list = src.compactMap(LiveSound.file)
            if shuffle { list.shuffle() }
            let p = Program(key: key, list: list, fallback: fallback.flatMap(LiveSound.file), shuffle: shuffle, gain: gain)
            programs.append(p)
            next(p)
            startTimer()
        }
    }

    /// Everything stops at once (the stream ended).
    func stop() {
        queue.async { [self] in
            programs.removeAll()
            timer?.cancel()
            timer = nil
        }
        DispatchQueue.main.async { [self] in
            players.forEach { $0.stop() }
            players.removeAll()
        }
    }

    /// The next track that plays; the scene's own when none of the list can.
    private func next(_ p: Program) {
        if p.list.count == 1, let r = p.reader {
            r.rewind() // a single track loops
            return
        }
        for _ in 0..<max(1, p.list.count) where !p.list.isEmpty {
            p.at = (p.at + 1) % p.list.count
            if p.at == 0 && p.shuffle && p.reader != nil { p.list.shuffle() }
            if let r = Reader(url: p.list[p.at], format: format) {
                p.reader = r
                return
            }
        }
        if !p.usingFallback, let f = p.fallback {
            p.usingFallback = true
            p.list = [f]
            p.at = -1
            p.reader = nil
            next(p)
            return
        }
        p.reader = nil
    }

    private func startTimer() {
        guard timer == nil else { return }
        let t = DispatchSource.makeTimerSource(queue: queue)
        t.schedule(deadline: .now(), repeating: 0.05)
        t.setEventHandler { [weak self] in self?.feed() }
        t.resume()
        timer = t
    }

    /// A quarter of a second ahead in the stream's mix.
    private func feed() {
        programs.removeAll { $0.fadingOut && $0.fade <= 0 }
        guard ct_live_running() != 0, !programs.isEmpty else {
            if programs.isEmpty { timer?.cancel(); timer = nil }
            return
        }
        let chunk = 1024
        var rounds = 0
        while ct_live_music_queued() < Int(LiveSound.rate / 4) && rounds < 12 {
            rounds += 1
            var mix = [Float](repeating: 0, count: chunk * 2)
            for p in programs {
                var done = 0
                var restarts = 0
                while done < chunk, p.reader != nil {
                    guard let r = p.reader, let b = r.read(chunk - done), b.frameLength > 0, let data = b.floatChannelData else {
                        // At its end: the next track, or the same again (a file that gives nothing is not tried forever)
                        restarts += 1
                        if restarts > 3 { p.reader = nil; break }
                        next(p)
                        continue
                    }
                    let n = Int(b.frameLength)
                    let right = b.format.channelCount > 1 ? 1 : 0
                    let step = Float(1 / LiveSound.fadeSamples)
                    for i in 0..<n {
                        p.fade = p.fadingOut ? max(0, p.fade - step) : min(1, p.fade + step)
                        // The level moves over 0.3 s when only it changed
                        p.gain += (p.targetGain - p.gain) * Float(1 / (0.3 * LiveSound.rate))
                        let g = p.gain * p.fade
                        mix[(done + i) * 2] += data[0][i] * g
                        mix[(done + i) * 2 + 1] += data[right][i] * g
                    }
                    done += n
                }
                // Nothing left to play: what fades out is gone at once
                if p.reader == nil && p.fadingOut { p.fade = 0 }
            }
            var pcm = [Int16](repeating: 0, count: chunk * 2)
            for i in 0..<(chunk * 2) { pcm[i] = LiveSound.sample(mix[i]) }
            pcm.withUnsafeBufferPointer { ct_live_pcm(Int32(CT_LIVE_MUSIC), 0, $0.baseAddress, chunk, 2, Int32(LiveSound.rate)) }
        }
    }

    /// A file read in pieces, at 48 kHz stereo (AVAudioConverter where it is not).
    private final class Reader {
        let file: AVAudioFile
        let out: AVAudioFormat
        let converter: AVAudioConverter?
        private var inBuffer: AVAudioPCMBuffer?
        private(set) var ended = false

        init?(url: URL, format: AVAudioFormat) {
            guard let f = try? AVAudioFile(forReading: url), f.length > 0 else { return nil }
            file = f
            out = format
            let source = f.processingFormat
            if source.sampleRate == format.sampleRate && source.channelCount == format.channelCount
                && source.commonFormat == .pcmFormatFloat32 && !source.isInterleaved {
                converter = nil
            } else {
                guard let c = AVAudioConverter(from: source, to: format) else { return nil }
                converter = c
            }
        }

        func rewind() {
            file.framePosition = 0
            ended = false
            converter?.reset()
        }

        /// Up to `frames` frames; an empty buffer at the end.
        func read(_ frames: Int) -> AVAudioPCMBuffer? {
            guard let buffer = AVAudioPCMBuffer(pcmFormat: out, frameCapacity: AVAudioFrameCount(frames)) else { return nil }
            if ended { return buffer }
            guard let converter else {
                do { try file.read(into: buffer, frameCount: AVAudioFrameCount(frames)) } catch { ended = true }
                if buffer.frameLength == 0 { ended = true }
                return buffer
            }
            let ratio = file.processingFormat.sampleRate / out.sampleRate
            let need = AVAudioFrameCount(Double(frames) * ratio) + 32
            if inBuffer == nil || inBuffer!.frameCapacity < need {
                inBuffer = AVAudioPCMBuffer(pcmFormat: file.processingFormat, frameCapacity: need)
            }
            var error: NSError?
            let status = converter.convert(to: buffer, error: &error) { [self] count, state in
                guard let input = inBuffer else { state.pointee = .endOfStream; return nil }
                input.frameLength = 0
                let want = min(count, input.frameCapacity)
                do { try file.read(into: input, frameCount: want) } catch { }
                if input.frameLength == 0 {
                    state.pointee = .endOfStream
                    return nil
                }
                state.pointee = .haveData
                return input
            }
            if status == .endOfStream || status == .error || buffer.frameLength == 0 { ended = buffer.frameLength == 0 || status != .haveData }
            return buffer
        }
    }
}
