// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The game's sound: the core's 16-bit samples played through AVAudioEngine, with little waiting
// (at most about 80 ms queued; a frame that comes when that is full is left out).

import AVFoundation

final class AudioOut {
    private let engine = AVAudioEngine()
    private let player = AVAudioPlayerNode()
    private var format: AVAudioFormat?
    private let lock = NSLock()
    private var queued = 0
    private var running = false

    func play(_ pcm: UnsafePointer<Int16>, frames: Int, channels: Int, rate: Double) {
        lock.lock()
        defer { lock.unlock() }
        if format == nil || format!.sampleRate != rate || Int(format!.channelCount) != channels {
            start(channels: channels, rate: rate)
        }
        guard running, let format, queued < 8,
              let buffer = AVAudioPCMBuffer(pcmFormat: format, frameCapacity: AVAudioFrameCount(frames)) else { return }
        buffer.frameLength = AVAudioFrameCount(frames)
        let scale = 1.0 / 32768.0
        for c in 0..<channels {
            let out = buffer.floatChannelData![c]
            for i in 0..<frames {
                out[i] = Float(Double(pcm[i * channels + c]) * scale)
            }
        }
        queued += 1
        player.scheduleBuffer(buffer) { [weak self] in
            guard let self else { return }
            self.lock.lock()
            self.queued -= 1
            self.lock.unlock()
        }
    }

    private func start(channels: Int, rate: Double) {
        stopLocked()
        let session = AVAudioSession.sharedInstance()
        try? session.setCategory(.playback, mode: .default, options: [.mixWithOthers])
        try? session.setPreferredIOBufferDuration(0.005)
        try? session.setActive(true)
        guard let f = AVAudioFormat(commonFormat: .pcmFormatFloat32, sampleRate: rate,
                                    channels: AVAudioChannelCount(channels), interleaved: false) else { return }
        engine.attach(player)
        engine.connect(player, to: engine.mainMixerNode, format: f)
        do {
            try engine.start()
            player.play()
            format = f
            running = true
        } catch {
            running = false
        }
    }

    func stop() {
        lock.lock()
        stopLocked()
        lock.unlock()
    }

    private func stopLocked() {
        if running {
            player.stop()
            engine.stop()
            engine.detach(player)
        }
        running = false
        format = nil
        queued = 0
    }
}
