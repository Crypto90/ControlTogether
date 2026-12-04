// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The DualSense's haptics as the console plays them (ct_callbacks.haptics: 3 kHz samples for its
// two actuators, 10 ms at a time), on the controller in hand through Core Haptics. iOS plays no raw
// samples on a controller, so each hand's samples become one continuous haptic that follows them:
// its intensity their level, its sharpness their pitch, changed as each packet comes. A DualSense
// (any controller with handles) gets each hand on its own side, others both hands as one.

import CoreHaptics
import Foundation
import GameController

final class PadHaptics {
    static let shared = PadHaptics()

    private let queue = DispatchQueue(label: "ct.haptics", qos: .userInteractive)
    /// The controller in hand (from the main thread, where GameController says what changed).
    private var target: GCController?
    private var controller: GCController?
    private var hands: [Hand] = []
    private var failedAt = Date.distantPast
    /// The console's own strength for its haptics (its "intensity" event) as a factor.
    private var console: Float = 1
    private var observers: [NSObjectProtocol] = []

    private struct Level {
        var intensity: Float
        var sharpness: Float
    }

    private final class Hand {
        let engine: CHHapticEngine
        var player: CHHapticAdvancedPatternPlayer?
        var startedAt = Date.distantPast
        var loudAt = Date.distantPast
        var sent = Level(intensity: 0, sharpness: 0.5)
        var sharpness: Float = 0.5
        init(engine: CHHapticEngine) { self.engine = engine }
    }

    private init() {
        let center = NotificationCenter.default
        for name in [Notification.Name.GCControllerDidConnect, .GCControllerDidDisconnect, .GCControllerDidBecomeCurrent] {
            observers.append(center.addObserver(forName: name, object: nil, queue: .main) { [weak self] _ in self?.follow() })
        }
        DispatchQueue.main.async { [weak self] in self?.follow() }
    }

    private func follow() {
        let c = GCController.current ?? GCController.controllers().first
        queue.async { [self] in target = c }
    }

    /// The console's strength setting for its haptics: 0 off, 1 strong, 2 medium, 3 weak.
    func setConsoleStrength(_ value: Int) {
        queue.async { [self] in console = value == 0 ? 0 : value == 2 ? 0.5 : value == 3 ? 0.33 : 1 }
    }

    /// One packet of the console's haptics (16-bit, left and right interleaved), from the library's thread.
    func play(_ pcm: UnsafePointer<Int16>, frames: Int, rate: Int) {
        guard frames > 0, rate > 0 else { return }
        // Each hand's level (its mean, as the desktop app's rumble from haptics takes it) and pitch (zero crossings)
        var sum = [0, 0], crossings = [0, 0]
        var last = [pcm[0], pcm[1]]
        for i in 0..<frames {
            for h in 0..<2 {
                let v = pcm[2 * i + h]
                sum[h] += abs(Int(v))
                if (v < 0) != (last[h] < 0) { crossings[h] += 1 }
                last[h] = v
            }
        }
        let seconds = Float(frames) / Float(rate)
        let level = (0..<2).map { h -> Level in
            let mean = Float(sum[h]) / Float(frames) / 32768
            let hz = Float(crossings[h]) / 2 / seconds
            // 40 Hz soft and round … 400 Hz and more crisp
            let sharp = max(0, min(1, log2(max(hz, 1) / 40) / log2(10)))
            return Level(intensity: mean * 2, sharpness: sharp)
        }
        queue.async { [self] in apply(level[0], level[1]) }
    }

    /// The session ended: the controller's haptics stop.
    func stop() {
        queue.async { [self] in drop() }
    }

    // ---- on the queue

    private func apply(_ left: Level, _ right: Level) {
        if target !== controller {
            drop()
            controller = target
        }
        guard let haptics = controller?.haptics else { return }
        if hands.isEmpty {
            guard Date().timeIntervalSince(failedAt) > 2 else { return }
            hands = make(haptics)
            if hands.isEmpty {
                failedAt = Date()
                return
            }
        }
        // The rumble strength chosen in the settings, and the console's own
        let level = UserDefaults.standard.object(forKey: "rumble_level") as? Int ?? 3
        let gain = Float(AppSettings.rumble(level, 100)) / 100 * console
        let levels = hands.count == 2 ? [left, right]
            : [Level(intensity: max(left.intensity, right.intensity), sharpness: left.intensity >= right.intensity ? left.sharpness : right.sharpness)]
        for (hand, l) in zip(hands, levels) {
            var i = min(1, l.intensity * gain)
            if i < 0.01 { i = 0 } // a resting actuator's noise
            drive(hand, Level(intensity: i, sharpness: l.sharpness))
        }
    }

    private func make(_ haptics: GCDeviceHaptics) -> [Hand] {
        let both = haptics.supportedLocalities.contains(.leftHandle) && haptics.supportedLocalities.contains(.rightHandle)
        var out: [Hand] = []
        for locality in both ? [GCHapticsLocality.leftHandle, .rightHandle] : [.default] {
            guard let engine = haptics.createEngine(withLocality: locality) else { return [] }
            engine.playsHapticsOnly = true
            // Stopped or reset by the system (the app in the background, the controller gone): made anew when needed
            engine.stoppedHandler = { [weak self, weak engine] _ in
                self?.queue.async { if let self, self.hands.contains(where: { $0.engine === engine }) { self.drop() } }
            }
            engine.resetHandler = { [weak self, weak engine] in
                self?.queue.async { if let self, self.hands.contains(where: { $0.engine === engine }) { self.drop() } }
            }
            do { try engine.start() } catch { return [] }
            out.append(Hand(engine: engine))
        }
        return out
    }

    private func drive(_ hand: Hand, _ level: Level) {
        let now = Date()
        // The pitch smoothed: a packet holds only a few of a low sound's waves
        hand.sharpness += (level.sharpness - hand.sharpness) * 0.35
        let want = Level(intensity: level.intensity, sharpness: hand.sharpness)
        if want.intensity > 0 { hand.loudAt = now }
        if let player = hand.player {
            // Quiet for a while: the actuators rest; a continuous haptic lasts 30 s at most, so it starts anew before
            if want.intensity == 0 && now.timeIntervalSince(hand.loudAt) > 1.5 {
                try? player.stop(atTime: CHHapticTimeImmediate)
                hand.player = nil
                hand.sent = Level(intensity: 0, sharpness: 0.5)
                return
            }
            if now.timeIntervalSince(hand.startedAt) > 25 {
                try? player.stop(atTime: CHHapticTimeImmediate)
                hand.player = nil
            }
        }
        if hand.player == nil {
            guard want.intensity > 0 else { return }
            start(hand, want)
            return
        }
        let changed = abs(want.intensity - hand.sent.intensity) >= 0.02 || abs(want.sharpness - hand.sent.sharpness) >= 0.05
            || (want.intensity == 0 && hand.sent.intensity != 0)
        guard changed, let player = hand.player else { return }
        do {
            try player.sendParameters(controls(want), atTime: CHHapticTimeImmediate)
            hand.sent = want
        } catch {
            drop()
        }
    }

    /// The continuous haptic, at full strength and middle sharpness, which the controls scale and shift.
    private func start(_ hand: Hand, _ level: Level) {
        let event = CHHapticEvent(eventType: .hapticContinuous, parameters: [
            CHHapticEventParameter(parameterID: .hapticIntensity, value: 1),
            CHHapticEventParameter(parameterID: .hapticSharpness, value: 0.5),
        ], relativeTime: 0, duration: 30)
        do {
            let pattern = try CHHapticPattern(events: [event], parameters: controls(level))
            let player = try hand.engine.makeAdvancedPlayer(with: pattern)
            try player.start(atTime: CHHapticTimeImmediate)
            hand.player = player
            hand.startedAt = Date()
            hand.sent = level
        } catch {
            drop()
            failedAt = Date()
        }
    }

    private func controls(_ level: Level) -> [CHHapticDynamicParameter] {
        [CHHapticDynamicParameter(parameterID: .hapticIntensityControl, value: level.intensity, relativeTime: 0),
         CHHapticDynamicParameter(parameterID: .hapticSharpnessControl, value: level.sharpness - 0.5, relativeTime: 0)]
    }

    private func drop() {
        let old = hands
        hands = []
        for hand in old {
            if let p = hand.player { try? p.stop(atTime: CHHapticTimeImmediate) }
            hand.engine.stop(completionHandler: nil)
        }
    }
}
