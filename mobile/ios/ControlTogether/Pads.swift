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
        // A keyboard and a mouse: their keys (GCKeyCode is the USB HID usage) and movements
        observers.append(center.addObserver(forName: .GCKeyboardDidConnect, object: nil, queue: .main) { [weak self] n in
            self?.attachKeyboard(n.object as? GCKeyboard)
        })
        observers.append(center.addObserver(forName: .GCMouseDidConnect, object: nil, queue: .main) { [weak self] n in
            self?.attachMouse(n.object as? GCMouse)
        })
        attachKeyboard(GCKeyboard.coalesced)
        GCMouse.mice().forEach { attachMouse($0) }
    }

    /// A key went down or up (its USB HID usage).
    var onKey: ((Int, Bool) -> Void)?
    /// The mouse moved (down and right positive), a button (1 left, 2 right, 3 middle), the wheel (notches, up positive).
    var onMouseMove: ((Double, Double) -> Void)?
    var onMouseButton: ((Int, Bool) -> Void)?
    var onWheel: ((Int) -> Void)?

    private func attachKeyboard(_ k: GCKeyboard?) {
        k?.keyboardInput?.keyChangedHandler = { [weak self] _, _, code, pressed in
            DispatchQueue.main.async { self?.onKey?(Int(code.rawValue), pressed) }
        }
    }

    private func attachMouse(_ m: GCMouse?) {
        guard let input = m?.mouseInput else { return }
        input.mouseMovedHandler = { [weak self] _, dx, dy in
            DispatchQueue.main.async { self?.onMouseMove?(Double(dx), Double(-dy)) }
        }
        input.leftButton.pressedChangedHandler = { [weak self] _, _, on in DispatchQueue.main.async { self?.onMouseButton?(1, on) } }
        input.rightButton?.pressedChangedHandler = { [weak self] _, _, on in DispatchQueue.main.async { self?.onMouseButton?(2, on) } }
        input.middleButton?.pressedChangedHandler = { [weak self] _, _, on in DispatchQueue.main.async { self?.onMouseButton?(3, on) } }
        input.scroll.yAxis.valueChangedHandler = { [weak self] _, v in
            let notches = Int(v.rounded())
            if notches != 0 { DispatchQueue.main.async { self?.onWheel?(notches) } }
        }
    }

    // ---- what the game sets on a DualSense: its light bar, player lights and adaptive triggers

    /// The console's setting for the adaptive triggers is Off: they stay free.
    private var triggersOff = false

    func effect(_ o: [String: Any]) {
        // The console's strength settings: the haptics' (Haptics.swift), and the triggers on or off
        if o["event"] as? String == "intensity" {
            let value = o["value"] as? Int ?? 1
            if o["kind"] as? String == "haptics" {
                PadHaptics.shared.setConsoleStrength(value)
            } else {
                triggersOff = value == 0
                if triggersOff, let ds = (GCController.current ?? GCController.controllers().first)?.extendedGamepad as? GCDualSenseGamepad {
                    ds.leftTrigger.setModeOff()
                    ds.rightTrigger.setModeOff()
                }
            }
            return
        }
        guard let c = GCController.current ?? GCController.controllers().first else { return }
        switch o["event"] as? String ?? "" {
        case "led":
            let rgb = o["rgb"] as? [Int] ?? [0, 0, 0]
            guard rgb.count == 3 else { return }
            c.light?.color = GCColor(red: Float(rgb[0]) / 255, green: Float(rgb[1]) / 255, blue: Float(rgb[2]) / 255)
        case "player":
            let i = (o["index"] as? Int ?? 0) - 1
            c.playerIndex = GCControllerPlayerIndex(rawValue: i) ?? .indexUnset
        case "triggers":
            guard !triggersOff, let ds = c.extendedGamepad as? GCDualSenseGamepad else { return }
            Self.trigger(ds.leftTrigger, type: o["typeLeft"] as? Int ?? 0, p: o["left"] as? [Int] ?? [])
            Self.trigger(ds.rightTrigger, type: o["typeRight"] as? Int ?? 0, p: o["right"] as? [Int] ?? [])
        default:
            break
        }
    }

    /**
     The DualSense's trigger effect as the game sends it (its mode byte and ten parameters) in
     Apple's terms: resistance from a point, a section like a gun's trigger, or vibration. The
     zone forms (0x21, 0x25, 0x26) are taken at their first zone and their strength.
     */
    private static func trigger(_ t: GCDualSenseAdaptiveTrigger, type: Int, p: [Int]) {
        let v = p + [Int](repeating: 0, count: max(0, 10 - p.count))
        func f(_ x: Int, _ of: Float = 255) -> Float { max(0, min(1, Float(x) / of)) }
        func zones() -> (first: Float, last: Float) {
            let bits = v[0] | v[1] << 8
            guard bits != 0 else { return (0, 1) }
            let first = (0..<10).first { bits & (1 << $0) != 0 } ?? 0
            let last = (0..<10).last { bits & (1 << $0) != 0 } ?? 9
            return (Float(first) / 9, Float(last) / 9)
        }
        switch type {
        case 0x01: t.setModeFeedbackWithStartPosition(f(v[0]), resistiveStrength: f(v[1]))
        case 0x02: t.setModeWeaponWithStartPosition(f(v[0]), endPosition: f(v[1]), resistiveStrength: f(v[2]))
        case 0x06: t.setModeVibrationWithStartPosition(f(v[2]), amplitude: f(v[1]), frequency: f(v[0]))
        case 0x21: t.setModeFeedbackWithStartPosition(zones().first, resistiveStrength: f((v[2] & 7) + 1, 8))
        case 0x25: t.setModeWeaponWithStartPosition(zones().first, endPosition: zones().last, resistiveStrength: f(v[2] + 1, 8))
        case 0x26: t.setModeVibrationWithStartPosition(zones().first, amplitude: f((v[2] & 7) + 1, 8), frequency: f(v[8]))
        default: t.setModeOff()
        }
    }

    /// Back to the controller's own: no light set, triggers free, the haptics still.
    func clearEffects() {
        triggersOff = false
        PadHaptics.shared.stop()
        PadHaptics.shared.setConsoleStrength(1)
        guard let c = GCController.current ?? GCController.controllers().first else { return }
        if let ds = c.extendedGamepad as? GCDualSenseGamepad {
            ds.leftTrigger.setModeOff()
            ds.rightTrigger.setModeOff()
        }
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
        guard let controller, let pad = controller.extendedGamepad else { return }
        connected = true
        // The home button goes to the game, not to the system's own screen
        pad.buttonHome?.preferredSystemGestureState = .disabled
        pad.buttonOptions?.preferredSystemGestureState = .disabled
        let name = controller.vendorName ?? ""
        let nintendo = Self.isNintendo(controller)
        pad.valueChangedHandler = { [weak self, weak controller] gamepad, _ in
            guard let self, let controller else { return }
            // Teach a controller its buttons (SessionSettings.swift): the dialog has the controller first
            if let listen = PadCapture.listener, listen(controller, controller.physicalInputProfile) { return }
            self.kind = Self.kind(of: gamepad)
            self.name = name
            self.state = self.mapped(controller, gamepad, nintendo: nintendo)
            self.onEach?(controller, self.state) // each its own player on a game computer (PadPlayers), before the send
            self.noteUse(self.state)
            self.onChange?(self.state)
            self.onTest?(self.state)
        }
    }

    // ---- Controllers › Teach a controller its buttons, Buttons by position (SessionSettings.swift)

    private var maps: [String: PadMap?] = [:]
    private var mapsSeen = -1
    private var micHeld = false

    /// The controller as taught, else by its labels; by position where Buttons by position says so.
    private func mapped(_ c: GCController, _ g: GCExtendedGamepad, nintendo: Bool) -> PadState {
        var plain = Self.state(of: g)
        let v = PlaySettings.shared.version
        if v != mapsSeen {
            mapsSeen = v
            maps = [:]
        }
        let id = PadMap.id(of: c)
        let map: PadMap?
        if let cached = maps[id] {
            map = cached
        } else {
            map = PadMap.read(PlaySettings.mapping(id))
            maps[id] = .some(map)
        }
        if let map {
            // A taught Mic button: the session's microphone on or off (App.swift)
            let held = map.micHeld(c.physicalInputProfile)
            if held && !micHeld { StreamMenu.shared.micButton() }
            micHeld = held
            return map.state(c.physicalInputProfile, plain: plain)
        }
        // iOS gives a Nintendo-style controller's buttons by their labels (its A, on the right, is Cross), as the
        // desktop's default: by position, the bottom one is Cross, A and B swap, and X and Y
        if nintendo && PlaySettings.byPosition { plain.buttons = Self.swapFaces(plain.buttons) }
        return plain
    }

    private static func isNintendo(_ c: GCController) -> Bool {
        let s = (c.productCategory + " " + (c.vendorName ?? "")).lowercased()
        return s.contains("switch") || s.contains("joy-con") || s.contains("nintendo")
    }

    private static func swapFaces(_ b: UInt32) -> UInt32 {
        let cross = UInt32(CT_BUTTON_CROSS), circle = UInt32(CT_BUTTON_CIRCLE)
        let square = UInt32(CT_BUTTON_SQUARE), triangle = UInt32(CT_BUTTON_TRIANGLE)
        var out = b & ~(cross | circle | square | triangle)
        if b & cross != 0 { out |= circle }
        if b & circle != 0 { out |= cross }
        if b & square != 0 { out |= triangle }
        if b & triangle != 0 { out |= square }
        return out
    }

    /// Each controller's own state as it changes (several in hand, each its own player: Own.swift's PadPlayers).
    var onEach: ((GCController?, PadState) -> Void)?

    static func kind(of pad: GCExtendedGamepad) -> Int32 {
        if pad is GCDualSenseGamepad { return Int32(CT_CONTROLLER_DUALSENSE) }
        if pad is GCDualShockGamepad { return Int32(CT_CONTROLLER_DUALSHOCK4) }
        if pad is GCXboxGamepad { return Int32(CT_CONTROLLER_XBOX) }
        return Int32(CT_CONTROLLER_OTHER)
    }

    static func state(of p: GCExtendedGamepad) -> PadState {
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
