// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Game controllers through Apple's GameController: DualSense, DualShock 4, Xbox controllers and
// other MFi ones. Buttons by their place, as on the desktop: the bottom one is Cross (A).

import CTCore
import Combine
import CoreHaptics
import GameController

final class Pads: ObservableObject {
    /// A controller is connected: the touch controls step aside.
    @Published private(set) var connected = false
    private(set) var kind = Int32(CT_CONTROLLER_NONE)
    /// What the controller in hand does now.
    private(set) var state = PadState()
    var onChange: ((PadState) -> Void)?
    /// The settings' test, while it is shown: every change of the controller in hand.
    var onTest: ((PadState) -> Void)?
    /// The controller in hand's own name, for the test.
    private(set) var name = ""
    /**
     A controller was used lately: the touch controls step aside, as on Android. Just connecting one
     is not enough (it may be asleep, or someone else's); touching the screen again after a few
     seconds without it brings them back.
     */
    @Published private(set) var inUse = false
    private var usedAt = Date.distantPast
    private var observers: [NSObjectProtocol] = []

    init() {
        let center = NotificationCenter.default
        observers.append(center.addObserver(forName: .GCControllerDidConnect, object: nil, queue: .main) { [weak self] n in
            self?.attach(n.object as? GCController)
        })
        observers.append(center.addObserver(forName: .GCControllerDidDisconnect, object: nil, queue: .main) { [weak self] _ in
            self?.connected = !GCController.controllers().isEmpty
            if GCController.controllers().isEmpty { self?.inUse = false }
            self?.state = PadState()
            self?.onChange?(PadState())
        })
        GCController.controllers().forEach { attach($0) }
    }

    deinit {
        observers.forEach { NotificationCenter.default.removeObserver($0) }
    }

    private var engine: CHHapticEngine?
    private var player: CHHapticAdvancedPatternPlayer?

    /// The console's rumble on the controller in hand (0..255 each), through its haptics.
    func rumble(_ left: Int, _ right: Int) {
        guard let controller = GCController.current ?? GCController.controllers().first, let haptics = controller.haptics else { return }
        if engine == nil {
            engine = haptics.createEngine(withLocality: .default)
            try? engine?.start()
        }
        try? player?.stop(atTime: CHHapticTimeImmediate)
        let strength = Float(max(left, right)) / 255
        guard strength > 0, let engine else { return }
        let event = CHHapticEvent(eventType: .hapticContinuous, parameters: [
            CHHapticEventParameter(parameterID: .hapticIntensity, value: strength),
            CHHapticEventParameter(parameterID: .hapticSharpness, value: Float(right) / 255 * 0.8 + 0.1),
        ], relativeTime: 0, duration: 5) // until the console says otherwise (it sends again before then)
        if let pattern = try? CHHapticPattern(events: [event], parameters: []) {
            player = try? engine.makeAdvancedPlayer(with: pattern)
            try? player?.start(atTime: CHHapticTimeImmediate)
        }
    }

    /// A button, a trigger or a stick moved on purpose (not a resting stick's drift): in use.
    private func noteUse(_ s: PadState) {
        let moved = s.buttons != 0 || s.l2 > 24 || s.r2 > 24
            || abs(Int(s.lx)) > 8000 || abs(Int(s.ly)) > 8000 || abs(Int(s.rx)) > 8000 || abs(Int(s.ry)) > 8000
        guard moved else { return }
        usedAt = Date()
        if !inUse { inUse = true }
    }

    /// The screen was touched: true when that brought the touch controls back (no controller for a while).
    @discardableResult
    func touched() -> Bool {
        guard inUse, Date().timeIntervalSince(usedAt) > 4 else { return false }
        inUse = false
        return true
    }

    private func attach(_ controller: GCController?) {
        guard let pad = controller?.extendedGamepad else { return }
        connected = true
        // The home button goes to the game, not to the system's own screen
        pad.buttonHome?.preferredSystemGestureState = .disabled
        pad.buttonOptions?.preferredSystemGestureState = .disabled
        let name = controller?.vendorName ?? ""
        pad.valueChangedHandler = { [weak self] gamepad, _ in
            guard let self else { return }
            self.kind = Self.kind(of: gamepad)
            self.name = name
            self.state = Self.state(of: gamepad)
            self.noteUse(self.state)
            self.onChange?(self.state)
            self.onTest?(self.state)
        }
    }

    private static func kind(of pad: GCExtendedGamepad) -> Int32 {
        if pad is GCDualSenseGamepad { return Int32(CT_CONTROLLER_DUALSENSE) }
        if pad is GCDualShockGamepad { return Int32(CT_CONTROLLER_DUALSHOCK4) }
        if pad is GCXboxGamepad { return Int32(CT_CONTROLLER_XBOX) }
        return Int32(CT_CONTROLLER_OTHER)
    }

    private static func state(of p: GCExtendedGamepad) -> PadState {
        var b: UInt32 = 0
        func on(_ button: GCControllerButtonInput?, _ bit: Int) {
            if button?.isPressed == true { b |= UInt32(bit) }
        }
        on(p.buttonA, Int(CT_BUTTON_CROSS))
        on(p.buttonB, Int(CT_BUTTON_CIRCLE))
        on(p.buttonX, Int(CT_BUTTON_SQUARE))
        on(p.buttonY, Int(CT_BUTTON_TRIANGLE))
        on(p.leftShoulder, Int(CT_BUTTON_L1))
        on(p.rightShoulder, Int(CT_BUTTON_R1))
        on(p.leftThumbstickButton, Int(CT_BUTTON_L3))
        on(p.rightThumbstickButton, Int(CT_BUTTON_R3))
        on(p.buttonMenu, Int(CT_BUTTON_OPTIONS))
        on(p.buttonOptions, Int(CT_BUTTON_SHARE))
        on(p.buttonHome, Int(CT_BUTTON_PS))
        on(p.dpad.up, Int(CT_BUTTON_DPAD_UP))
        on(p.dpad.down, Int(CT_BUTTON_DPAD_DOWN))
        on(p.dpad.left, Int(CT_BUTTON_DPAD_LEFT))
        on(p.dpad.right, Int(CT_BUTTON_DPAD_RIGHT))
        if let ds = p as? GCDualSenseGamepad { on(ds.touchpadButton, Int(CT_BUTTON_TOUCHPAD)) }
        if let ds4 = p as? GCDualShockGamepad { on(ds4.touchpadButton, Int(CT_BUTTON_TOUCHPAD)) }
        func axis(_ v: Float) -> Int16 { Int16(max(-32768, min(32767, Int(v * 32767)))) }
        func trigger(_ v: Float) -> UInt8 { UInt8(max(0, min(255, Int(v * 255)))) }
        return PadState(
            buttons: b,
            l2: trigger(p.leftTrigger.value), r2: trigger(p.rightTrigger.value),
            lx: axis(p.leftThumbstick.xAxis.value), ly: axis(-p.leftThumbstick.yAxis.value), // y down, as the console's
            rx: axis(p.rightThumbstick.xAxis.value), ry: axis(-p.rightThumbstick.yAxis.value))
    }
}
