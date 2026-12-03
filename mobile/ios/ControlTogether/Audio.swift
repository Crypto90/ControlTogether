// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The sound: the game, the room's music and each player's voice on players of their own in one
// AVAudioEngine, with little waiting (at most about 80 ms queued each; a frame that comes when that
// is full is left out). With the voice chat on, the microphone too, through the system's voice
// processing (its echo cancelling keeps the game and the others' voices out of it). When the system
// stops the engine (a call, another app's sound, a new route), the next sound starts it again.

import AVFoundation
import CTCore

final class AudioOut {
    private let engine = AVAudioEngine()
    private let lock = NSLock()
    private var players: [Int32: (node: AVAudioPlayerNode, format: AVAudioFormat, queued: Int)] = [:]
    private var running = false
    private var micOn = false
    private var tapped = false
    /// After a start that failed: not tried again before then (systemUptime).
    private var retryAt = 0.0
    private var observers: [NSObjectProtocol] = []
    /// What the microphone hears, mono 16-bit, while the voice chat is on.
    var onMic: ((UnsafePointer<Int16>, Int, Int) -> Void)?
    /**
     * A voice call the whole time (This device: friends' voices while the game plays): the system's
     * voice processing on from the start, so that what plays here is taken out of the microphone,
     * and voices play as a call's do. The microphone's sound goes to onMic only while it is on.
     * Set before the first sound.
     */
    var voiceCall = false
    private let micGate = NSLock()
    private var micSends = false
    /// The microphone one's own console or game computer hears (not the voice chat's): mono 16-bit, while on.
    var onConsoleMic: ((UnsafePointer<Int16>, Int, Int) -> Void)?
    private var consoleMicOn = false
    private var consoleMicSends = false
    /// Each sound's volume, 0...1: the game, the voices, the room's music.
    private var gameVolume: Float = 1
    private var voiceVolume: Float = 1
    private var musicVolume: Float = 0.8
    /// Sound › Sound buffer (SessionSettings.swift): the game's sound plays once this much waits, and again
    /// so after it ran dry; at most twice that waits.
    private var gameFrames = 0
    private var gamePrimed = false

    init() {
        // Later, not on the posting thread: it may post while this holds the lock (starting the engine)
        let center = NotificationCenter.default
        observers.append(center.addObserver(forName: .AVAudioEngineConfigurationChange, object: engine, queue: nil) { [weak self] _ in
            DispatchQueue.global().async { self?.lost() }
        })
        observers.append(center.addObserver(forName: AVAudioSession.interruptionNotification, object: nil, queue: nil) { [weak self] _ in
            DispatchQueue.global().async { self?.lost() }
        })
    }

    deinit {
        observers.forEach { NotificationCenter.default.removeObserver($0) }
    }

    /// The system stopped the engine: everything is set up again with the next sound.
    private func lost() {
        lock.lock()
        defer { lock.unlock() }
        if running && !engine.isRunning { stopLocked() }
    }

    /// Starts the sound now, before the first of it comes, and so keeps the app running in the
    /// background (sharing one's console goes on while another app is in front).
    func keepRunning() {
        lock.lock()
        defer { lock.unlock() }
        if !running || !engine.isRunning {
            stopLocked()
            startLocked()
        }
    }

    /// The room's music (1) and one's own played to it (2, OwnMusic) at the Music volume.
    private func volume(_ stream: Int32) -> Float {
        stream >= 16 ? voiceVolume : stream == 1 || stream == 2 ? musicVolume : gameVolume
    }

    /// The settings' volumes, at once for what plays.
    func setVolumes(game: Float, voices: Float, music: Float) {
        lock.lock()
        defer { lock.unlock() }
        gameVolume = game
        voiceVolume = voices
        musicVolume = music
        for (stream, p) in players { p.node.volume = volume(stream) }
    }

    func play(stream: Int32, _ pcm: UnsafePointer<Int16>, frames: Int, channels: Int, rate: Double) {
        lock.lock()
        defer { lock.unlock() }
        if !running || !engine.isRunning {
            if ProcessInfo.processInfo.systemUptime < retryAt { return }
            stopLocked()
            startLocked()
        }
        guard running else { return }
        let game = stream == Int32(CT_STREAM_GAME)
        var entry = players[stream]
        if entry == nil || entry!.format.sampleRate != rate || Int(entry!.format.channelCount) != channels {
            if let old = entry { old.node.stop(); engine.detach(old.node) }
            guard let f = AVAudioFormat(commonFormat: .pcmFormatFloat32, sampleRate: rate,
                                        channels: AVAudioChannelCount(channels), interleaved: false) else { return }
            let node = AVAudioPlayerNode()
            engine.attach(node)
            engine.connect(node, to: engine.mainMixerNode, format: f)
            node.volume = volume(stream)
            if game {
                gameFrames = 0
                gamePrimed = false
            } else {
                node.play()
            }
            entry = (node, f, 0)
        }
        let target = Int(rate) * PlaySettings.soundBufferMs / 1000
        if game, let e = entry, gamePrimed, gameFrames <= 0 {
            // Ran dry: it waits for the buffer again
            e.node.pause()
            gamePrimed = false
        }
        guard var e = entry, game ? gameFrames + frames <= max(2 * target, 2 * frames) : e.queued < 8,
              let buffer = AVAudioPCMBuffer(pcmFormat: e.format, frameCapacity: AVAudioFrameCount(frames)) else {
            players[stream] = entry
            return
        }
        buffer.frameLength = AVAudioFrameCount(frames)
        let scale: Float = 1.0 / 32768.0
        for c in 0..<channels {
            let out = buffer.floatChannelData![c]
            for i in 0..<frames { out[i] = Float(pcm[i * channels + c]) * scale }
        }
        e.queued += 1
        players[stream] = e
        let node = e.node
        e.node.scheduleBuffer(buffer) { [weak self] in
            guard let self else { return }
            self.lock.lock()
            if var x = self.players[stream] { x.queued -= 1; self.players[stream] = x }
            if game && self.players[stream]?.node === node { self.gameFrames -= frames }
            self.lock.unlock()
        }
        if game {
            gameFrames += frames
            if !gamePrimed && gameFrames >= target {
                gamePrimed = true
                e.node.play()
            }
        }
    }

    /// The voice chat's microphone on or off (the system asks for permission the first time).
    func microphone(_ on: Bool) {
        lock.lock()
        defer { lock.unlock() }
        guard on != micOn else { return }
        micOn = on
        micGate.lock()
        micSends = on
        micGate.unlock()
        // A voice call has the microphone and its processing already: only whether it is sent changes
        if voiceCall && running && engine.isRunning { return }
        if consoleMicOn && running && engine.isRunning { return } // the console's microphone has it already
        stopLocked() // the session's category and the voice processing change: start again
        startLocked()
    }

    /// The microphone one's own console or game computer hears on or off (the system asks for permission the first time).
    func consoleMicrophone(_ on: Bool) {
        lock.lock()
        defer { lock.unlock() }
        guard on != consoleMicOn else { return }
        consoleMicOn = on
        micGate.lock()
        consoleMicSends = on
        micGate.unlock()
        // Recording already (the voice chat, a voice call): only whether it is sent changes
        if (micOn || voiceCall) && running && engine.isRunning && tapped { return }
        stopLocked()
        startLocked()
    }

    private func startLocked() {
        _ = engine.mainMixerNode // the mixer to the speaker: an engine without it does not start
        let session = AVAudioSession.sharedInstance()
        // A voice call only with the microphone's permission (without it, plain sound)
        let record = micOn || consoleMicOn || (voiceCall && session.recordPermission == .granted)
        if record {
            try? session.setCategory(.playAndRecord, mode: voiceCall ? .voiceChat : .default,
                                     options: [.defaultToSpeaker, .allowBluetooth, .allowBluetoothA2DP, .mixWithOthers])
        } else {
            try? session.setCategory(.playback, mode: .default, options: [.mixWithOthers])
        }
        try? session.setPreferredIOBufferDuration(0.005)
        try? session.setActive(true)
        SoundDevices.apply(session) // Settings › Devices: the chosen microphone and speakers
        micGate.lock()
        micSends = micOn
        consoleMicSends = consoleMicOn
        micGate.unlock()
        if record {
            let input = engine.inputNode
            // Settings › Cleaner voice: iOS's voice processing (echo and noise removed), always in a call of This device
            try? input.setVoiceProcessingEnabled(voiceCall || AppOptions.voiceClean)
            // The game's sound (another app) stays as loud as it is while the voice processing runs
            if #available(iOS 17.0, *) {
                input.voiceProcessingOtherAudioDuckingConfiguration =
                    AVAudioVoiceProcessingOtherAudioDuckingConfiguration(enableAdvancedDucking: false, duckingLevel: .min)
            }
            let format = input.outputFormat(forBus: 0)
            input.installTap(onBus: 0, bufferSize: 960, format: format) { [weak self] buffer, _ in
                guard let self, let data = buffer.floatChannelData else { return }
                self.micGate.lock()
                let sends = self.micSends
                let toConsole = self.consoleMicSends
                self.micGate.unlock()
                guard sends || toConsole else { return }
                let n = Int(buffer.frameLength)
                var mono = [Int16](repeating: 0, count: n)
                for i in 0..<n { mono[i] = Int16(max(-32768, min(32767, data[0][i] * 32767))) }
                mono.withUnsafeBufferPointer {
                    if sends { self.onMic?($0.baseAddress!, n, Int(format.sampleRate)) }
                    if toConsole { self.onConsoleMic?($0.baseAddress!, n, Int(format.sampleRate)) }
                }
            }
            tapped = true
        }
        do {
            try engine.start()
            running = true
        } catch {
            running = false
            retryAt = ProcessInfo.processInfo.systemUptime + 1
        }
    }

    func stop() {
        lock.lock()
        micOn = false
        consoleMicOn = false
        micGate.lock()
        micSends = false
        consoleMicSends = false
        micGate.unlock()
        stopLocked()
        lock.unlock()
    }

    private func stopLocked() {
        if tapped {
            engine.inputNode.removeTap(onBus: 0)
            tapped = false
        }
        if running {
            for (_, p) in players { p.node.stop(); engine.detach(p.node) }
            engine.stop()
        }
        players.removeAll()
        gameFrames = 0
        gamePrimed = false
        running = false
    }
}
