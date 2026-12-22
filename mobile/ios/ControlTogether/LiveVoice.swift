// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The voice that reads the viewers' chat out loud (Settings › Chat; the desktop's ChatVoice, gui/src/chatvoice.cpp): the
// system's own, made into sound here instead of being played by it, so that the stream gets it too. What is read, and
// when, the stream's page decides (web/js/live/chat.js, ReadAloud): one text at a time.

import AVFoundation
import CTCore

final class LiveVoice {
    static let shared = LiveVoice()

    private static let piece = 0.04
    /// A voice that takes longer than this is stuck.
    private static let most = 15.0
    private static let none = "This device has no voice yet: get one in its settings, under Accessibility, Spoken Content."

    /// Everything but the message to the page happens here.
    private let queue = DispatchQueue(label: "ct.live.voice")
    private var synthesizer: AVSpeechSynthesizer?
    private var timer: DispatchSourceTimer?
    /// The text that is being said: what is still under way for another one is ignored.
    private var now = 0
    private var pcm: [Int16] = []
    private var rate = 0.0

    /// Says `text` and tells `done` (main thread) once it was heard, with what went wrong or ""; "" leaves off.
    func say(_ text: String, volume: Double, stream: Bool, done: @escaping (String) -> Void) {
        queue.async { [self] in
            halt()
            guard !text.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty else { return }
            let number = now
            let over = { [weak self] (problem: String) -> Void in
                guard let self, self.now == number else { return }
                self.halt()
                DispatchQueue.main.async { done(problem) }
            }
            let gain = LiveSound.gain(volume)
            let s = AVSpeechSynthesizer()
            synthesizer = s
            let speak = { [weak self] () -> Void in
                guard let self, self.now == number, self.timer == nil else { return }
                if self.pcm.isEmpty { over(LiveVoice.none) } else { self.feed(gain: gain, stream: stream) { over("") } }
            }
            queue.asyncAfter(deadline: .now() + LiveVoice.most) { speak() }
            s.write(AVSpeechUtterance(string: text)) { [weak self] buffer in
                guard let self, let b = buffer as? AVAudioPCMBuffer else { return }
                let made = LiveVoice.samples(b)
                let at = b.format.sampleRate
                self.queue.async {
                    guard self.now == number, self.timer == nil else { return }
                    // An empty piece is the end
                    if made.isEmpty { return speak() }
                    self.rate = at
                    if self.pcm.count < Int(at) * 60 { self.pcm += made }
                }
            }
        }
    }

    /// The stream ended: silent at once.
    func stop() {
        queue.async { [self] in halt() }
    }

    private func halt() {
        now += 1
        timer?.cancel()
        timer = nil
        synthesizer?.stopSpeaking(at: .immediate)
        synthesizer = nil
        pcm = []
    }

    /// As much as has been heard by now, and one piece ahead.
    private func feed(gain: Float, stream: Bool, end: @escaping () -> Void) {
        let since = DispatchTime.now().uptimeNanoseconds
        let piece = Int(rate * LiveVoice.piece)
        var at = 0
        let t = DispatchSource.makeTimerSource(queue: queue)
        t.schedule(deadline: .now(), repeating: LiveVoice.piece / 2)
        t.setEventHandler { [weak self] in
            guard let self else { return }
            let due = Int(Double(DispatchTime.now().uptimeNanoseconds - since) / 1e9 * self.rate) + piece
            while at < self.pcm.count && at + piece <= due {
                let n = min(piece, self.pcm.count - at)
                self.pcm.withUnsafeBufferPointer {
                    ct_live_voice($0.baseAddress! + at, n, 1, Int32(self.rate), gain, stream ? 3 : 0, 1)
                }
                at += n
            }
            LivePageSpeaker.shared.play()
            if at >= self.pcm.count { end() }
        }
        timer = t
        t.resume()
    }

    /// The first channel, 16 bit: the voices speak with one, some in floats.
    private static func samples(_ b: AVAudioPCMBuffer) -> [Int16] {
        let n = Int(b.frameLength)
        guard n > 0 else { return [] }
        let step = b.stride
        if let from = b.int16ChannelData?[0] { return (0..<n).map { from[$0 * step] } }
        if let from = b.floatChannelData?[0] { return (0..<n).map { Int16(max(-32768, min(32767, (from[$0 * step] * 32767).rounded()))) } }
        return []
    }
}
