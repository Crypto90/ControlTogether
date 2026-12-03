// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Game controllers through Apple's GameController: DualSense, DualShock 4, Xbox controllers and
// other MFi ones. Buttons by their place, as on the desktop: the bottom one is Cross (A).
//
// On top of Apple's own mapping, as the desktop app does with SDL's (and the Android app with
// Android's):
//  - Buttons by label (the setting "Buttons by position" off, as it starts): a Nintendo-style
//    controller (a Switch Pro Controller, Joy-Cons) has A on the right and B at the bottom. Apple
//    gives a controller's buttons by where they sit (buttonA the bottom one, as on an Xbox
//    controller; assumed for Nintendo's too, as Android does), so by label Cross and Circle swap,
//    and Square and Triangle: its "A" is Cross, as SDL's labels make it on the desktop. By position
//    nothing changes.
//  - Taught buttons (Settings › Controllers › Teach…, Teach.swift): per model of controller (its
//    vendor name and product category), which of its buttons, D-pad ways and stick ways does which
//    PlayStation button, one or two each, as the desktop's teaching keeps them; with "Also the
//    sticks and L2 / R2" the sticks too. A taught model has a whole table of its own, kept under
//    its own key as the Android app keeps its own (PlaySettings.mapping).
//
// And the controller's extras for the game: the touchpad's two fingers of a DualSense or DualShock
// 4, and the motion sensors of the controller in use while a session plays (GCMotion).

import CTCore
import Combine
import CoreHaptics
import GameController
import QuartzCore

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
    /// The controller used last.
    private weak var used: GCController?

    init() {
        let center = NotificationCenter.default
        observers.append(center.addObserver(forName: .GCControllerDidConnect, object: nil, queue: .main) { [weak self] n in
            self?.attach(n.object as? GCController)
        })
        observers.append(center.addObserver(forName: .GCControllerDidDisconnect, object: nil, queue: .main) { [weak self] n in
            self?.detached(n.object as? GCController)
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
        pad.valueChangedHandler = { [weak self, weak controller] gamepad, _ in
            guard let self, let controller else { return }
            self.changed(controller, gamepad)
        }
        // The touchpad's fingers come as two direction pads of their own
        let touchpads: [GCControllerDirectionPad]
        if let ds = pad as? GCDualSenseGamepad {
            touchpads = [ds.touchpadPrimary, ds.touchpadSecondary]
        } else if let ds4 = pad as? GCDualShockGamepad {
            touchpads = [ds4.touchpadPrimary, ds4.touchpadSecondary]
        } else {
            touchpads = []
        }
        for t in touchpads {
            t.valueChangedHandler = { [weak self, weak controller] _, _, _ in
                guard let self, let controller, self.onRaw == nil else { return }
                self.noteController(controller)
                self.touchpad(controller)
            }
        }
        if sensorsOn { followSensors() }
    }

    private func detached(_ controller: GCController?) {
        connected = !GCController.controllers().isEmpty
        if GCController.controllers().isEmpty { inUse = false }
        state = PadState()
        onChange?(PadState())
        if controller == nil || controller === used || used == nil {
            setTouches(Self.noTouches)
        }
        if let controller, controller === sensorController {
            dropSensors()
            followSensors()
            onExtras?()
        }
    }

    /// Something of a controller changed (on the main thread).
    private func changed(_ controller: GCController, _ gamepad: GCExtendedGamepad) {
        noteController(controller)
        if let raw = onRaw {
            // Teaching: each button as it is, before anything is made of it; nothing goes to the game
            teachScan(controller, gamepad, raw)
            return
        }
        kind = Self.kind(of: gamepad)
        name = controller.vendorName ?? ""
        state = mapped(controller, gamepad)
        onEach?(controller, state) // each its own player on a game computer (PadPlayers), before the send
        noteUse(state)
        onChange?(state)
        onTest?(state)
        touchpad(controller)
    }

    /// The controller in use from now on: the motion sensors follow it.
    private func noteController(_ c: GCController) {
        guard used !== c else { return }
        used = c
        if sensorsOn { followSensors() }
    }

    /// Each controller's own state as it changes (several in hand, each its own player: Own.swift's PadPlayers).
    var onEach: ((GCController?, PadState) -> Void)?

    static func kind(of pad: GCExtendedGamepad) -> Int32 {
        if pad is GCDualSenseGamepad { return Int32(CT_CONTROLLER_DUALSENSE) }
        if pad is GCDualShockGamepad { return Int32(CT_CONTROLLER_DUALSHOCK4) }
        if pad is GCXboxGamepad { return Int32(CT_CONTROLLER_XBOX) }
        return Int32(CT_CONTROLLER_OTHER)
    }

    /// Apple's own mapping, buttons by where they sit.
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
        return PadState(
            buttons: b,
            l2: trigger(p.leftTrigger.value), r2: trigger(p.rightTrigger.value),
            lx: axis(p.leftThumbstick.xAxis.value), ly: axis(-p.leftThumbstick.yAxis.value), // y down, as the console's
            rx: axis(p.rightThumbstick.xAxis.value), ry: axis(-p.rightThumbstick.yAxis.value))
    }

    private static func axis(_ v: Float) -> Int16 { Int16(max(-32768, min(32767, Int(v * 32767)))) }
    private static func trigger(_ v: Float) -> UInt8 { UInt8(max(0, min(255, Int(v * 255)))) }

    // ---- buttons by label, and taught buttons

    /// Beyond the 16 buttons' bits (CT_BUTTON_*), what a taught button may do too.
    static let targetL2: UInt32 = 1 << 16
    static let targetR2: UInt32 = 1 << 17
    static let targetLeftX: UInt32 = 1 << 18
    static let targetLeftY: UInt32 = 1 << 19
    static let targetRightX: UInt32 = 1 << 20
    static let targetRightY: UInt32 = 1 << 21
    /// The desktop's "Mic button": let go, it mutes and unmutes one's microphone where there is one (onMicButton).
    static let targetMic: UInt32 = 1 << 22

    /// The taught "Mic button" was pressed and let go (main thread).
    var onMicButton: (() -> Void)?
    private var micHeld = false

    /// A Nintendo-style controller: A on the right, B at the bottom (by its name, as Apple gives no layout).
    static func nintendo(_ c: GCController) -> Bool {
        let s = ((c.vendorName ?? "") + " " + c.productCategory).lowercased()
        return s.contains("nintendo") || s.contains("switch") || s.contains("joy-con") || s.contains("joycon")
            || s.contains("pro controller")
    }

    /// Cross and Circle swapped, and Square and Triangle: a Nintendo-style controller by its labels.
    static func byLabel(_ t: UInt32) -> UInt32 {
        let cross = UInt32(CT_BUTTON_CROSS), circle = UInt32(CT_BUTTON_CIRCLE)
        let square = UInt32(CT_BUTTON_SQUARE), triangle = UInt32(CT_BUTTON_TRIANGLE)
        var r = t & ~(cross | circle | square | triangle)
        if t & cross != 0 { r |= circle }
        if t & circle != 0 { r |= cross }
        if t & square != 0 { r |= triangle }
        if t & triangle != 0 { r |= square }
        return r
    }

    private var byPosition: Bool { PlaySettings.byPosition }

    /// What the controller does now: as taught, else Apple's (by label unless Buttons by position).
    private func mapped(_ c: GCController, _ p: GCExtendedGamepad) -> PadState {
        guard let table = taughtTable(c) else {
            var s = Self.state(of: p)
            if Self.nintendo(c) && !byPosition { s.buttons = Self.byLabel(s.buttons) }
            micHeld = false
            return s
        }
        let (values, pressed) = Self.sourceValues(p)
        var s = PadState()
        var l2: Float = 0, r2: Float = 0
        var sticks: [UInt32: Float] = [:]
        var mic = false
        for (target, sources) in table {
            for source in sources {
                let v = values[source] ?? 0
                switch target {
                case Self.targetL2: l2 = max(l2, v)
                case Self.targetR2: r2 = max(r2, v)
                case Self.targetLeftX, Self.targetLeftY, Self.targetRightX, Self.targetRightY:
                    // A stick's way does its whole axis; a button pushes it all the way
                    let a = Self.isStick(source) ? Self.wholeAxis(source, values) : v
                    if abs(a) > abs(sticks[target] ?? 0) { sticks[target] = a }
                case Self.targetMic: if pressed.contains(source) { mic = true }
                default: if pressed.contains(source) { s.buttons |= target & 0xFFFF }
                }
            }
        }
        s.l2 = Self.trigger(l2)
        s.r2 = Self.trigger(r2)
        s.lx = Self.axis(sticks[Self.targetLeftX] ?? 0)
        s.ly = Self.axis(sticks[Self.targetLeftY] ?? 0)
        s.rx = Self.axis(sticks[Self.targetRightX] ?? 0)
        s.ry = Self.axis(sticks[Self.targetRightY] ?? 0)
        if micHeld && !mic { onMicButton?() } // as the desktop: when it is let go
        micHeld = mic
        return s
    }

    // A source of a controller's input, by Apple's names for its elements:
    //   "b:<button>"                       a button (a trigger too), 0...1
    //   "d:<pad>:up|down|left|right"       a way of a D-pad, 0...1
    //   "s:<stick>:x+|x-|y+|y-"            a way of a stick (y+ down, as the console's), 0...1

    static func isStick(_ source: String) -> Bool { source.hasPrefix("s:") }

    /// A stick's whole axis (-1...1, y down) from one of its ways.
    private static func wholeAxis(_ source: String, _ values: [String: Float]) -> Float {
        let base = String(source.dropLast())
        return (values[base + "+"] ?? 0) - (values[base + "-"] ?? 0)
    }

    /// The direction pads that are sticks (and their names), the touchpad's fingers left out.
    private static func dpads(_ p: GCExtendedGamepad) -> (pads: [(String, GCControllerDirectionPad)], sticks: Set<String>) {
        var pads: [(String, GCControllerDirectionPad)] = []
        var sticks = Set<String>()
        for (name, d) in p.dpads {
            if name == GCInputDualShockTouchpadOne || name == GCInputDualShockTouchpadTwo { continue }
            if let ds = p as? GCDualSenseGamepad, d === ds.touchpadPrimary || d === ds.touchpadSecondary { continue }
            if let ds4 = p as? GCDualShockGamepad, d === ds4.touchpadPrimary || d === ds4.touchpadSecondary { continue }
            pads.append((name, d))
            if d === p.leftThumbstick || d === p.rightThumbstick || name == GCInputLeftThumbstick || name == GCInputRightThumbstick {
                sticks.insert(name)
            }
        }
        return (pads, sticks)
    }

    /// Every source of the controller: how far it is pressed now (0...1), and whether it counts as pressed.
    static func sourceValues(_ p: GCExtendedGamepad) -> (values: [String: Float], pressed: Set<String>) {
        var out: [String: Float] = [:]
        var pressed = Set<String>()
        let (pads, sticks) = dpads(p)
        var parts = Set<ObjectIdentifier>()
        func button(_ source: String, _ b: GCControllerButtonInput) {
            out[source] = b.value
            if b.isPressed { pressed.insert(source) }
        }
        for (name, d) in pads {
            for b in [d.up, d.down, d.left, d.right] { parts.insert(ObjectIdentifier(b)) }
            if sticks.contains(name) {
                let x = d.xAxis.value
                let y = -d.yAxis.value
                let ways: [(String, Float)] = [("x+", max(0, x)), ("x-", max(0, -x)), ("y+", max(0, y)), ("y-", max(0, -y))]
                for (way, v) in ways {
                    out["s:\(name):\(way)"] = v
                    if v > 0.5 { pressed.insert("s:\(name):\(way)") }
                }
            } else {
                button("d:\(name):up", d.up)
                button("d:\(name):down", d.down)
                button("d:\(name):left", d.left)
                button("d:\(name):right", d.right)
            }
        }
        for (name, b) in p.buttons where !parts.contains(ObjectIdentifier(b)) {
            button("b:\(name)", b)
        }
        return (out, pressed)
    }

    /// The model of a controller, as taught buttons are kept: every controller of it gets them.
    static func model(_ c: GCController) -> String { "\(c.vendorName ?? ""):\(c.productCategory)" }

    /// What each target does without teaching (Apple's, by label unless Buttons by position): the target's sources.
    func defaultTable(_ c: GCController) -> [UInt32: [String]] {
        guard let p = c.extendedGamepad else { return [:] }
        var table: [UInt32: [String]] = [:]
        func key(_ e: GCControllerButtonInput?) -> String? {
            guard let e else { return nil }
            return p.buttons.first { $0.value === e }.map { "b:\($0.key)" }
        }
        func add(_ target: UInt32, _ source: String?) {
            guard let source else { return }
            table[target, default: []].append(source)
        }
        let swap = Self.nintendo(c) && !byPosition
        func face(_ bit: UInt32) -> UInt32 { swap ? Self.byLabel(bit) : bit }
        add(face(UInt32(CT_BUTTON_CROSS)), key(p.buttonA))
        add(face(UInt32(CT_BUTTON_CIRCLE)), key(p.buttonB))
        add(face(UInt32(CT_BUTTON_SQUARE)), key(p.buttonX))
        add(face(UInt32(CT_BUTTON_TRIANGLE)), key(p.buttonY))
        add(UInt32(CT_BUTTON_L1), key(p.leftShoulder))
        add(UInt32(CT_BUTTON_R1), key(p.rightShoulder))
        add(Self.targetL2, key(p.leftTrigger))
        add(Self.targetR2, key(p.rightTrigger))
        add(UInt32(CT_BUTTON_L3), key(p.leftThumbstickButton))
        add(UInt32(CT_BUTTON_R3), key(p.rightThumbstickButton))
        add(UInt32(CT_BUTTON_OPTIONS), key(p.buttonMenu))
        add(UInt32(CT_BUTTON_SHARE), key(p.buttonOptions))
        add(UInt32(CT_BUTTON_PS), key(p.buttonHome))
        if let ds = p as? GCDualSenseGamepad { add(UInt32(CT_BUTTON_TOUCHPAD), key(ds.touchpadButton)) }
        if let ds4 = p as? GCDualShockGamepad { add(UInt32(CT_BUTTON_TOUCHPAD), key(ds4.touchpadButton)) }
        if let d = p.dpads.first(where: { $0.value === p.dpad })?.key {
            add(UInt32(CT_BUTTON_DPAD_UP), "d:\(d):up")
            add(UInt32(CT_BUTTON_DPAD_DOWN), "d:\(d):down")
            add(UInt32(CT_BUTTON_DPAD_LEFT), "d:\(d):left")
            add(UInt32(CT_BUTTON_DPAD_RIGHT), "d:\(d):right")
        }
        if let l = p.dpads.first(where: { $0.value === p.leftThumbstick })?.key {
            add(Self.targetLeftX, "s:\(l):x+")
            add(Self.targetLeftY, "s:\(l):y+")
        }
        if let r = p.dpads.first(where: { $0.value === p.rightThumbstick })?.key {
            add(Self.targetRightX, "s:\(r):x+")
            add(Self.targetRightY, "s:\(r):y+")
        }
        return table
    }

    /// What the controller does now, as the Teach page starts from: as taught, else its default.
    func teachTable(_ c: GCController) -> [UInt32: [String]] {
        taughtTable(c) ?? defaultTable(c)
    }

    /// The controller's own name for a source, as the Teach page shows it (its label, not what it was mapped to).
    func sourceName(_ c: GCController?, _ source: String) -> String {
        let parts = source.split(separator: ":", maxSplits: 2, omittingEmptySubsequences: false).map(String.init)
        guard parts.count >= 2 else { return source }
        let element = parts[1]
        let p = c?.extendedGamepad
        func label(_ e: GCControllerElement?) -> String? {
            guard let e else { return nil }
            let n = e.unmappedLocalizedName ?? e.localizedName
            return n?.isEmpty == false ? n : nil
        }
        switch parts[0] {
        case "b":
            return label(p?.buttons[element]) ?? element.replacingOccurrences(of: "Button ", with: "")
        case "d":
            let way = parts.count > 2 ? parts[2] : ""
            if element == GCInputDirectionPad { return "D-pad \(way)" }
            let pad = p?.dpads[element]
            let named: GCControllerButtonInput? = way == "up" ? pad?.up : way == "down" ? pad?.down : way == "left" ? pad?.left : pad?.right
            if let n = label(named), n.lowercased() != way { return n }
            return "\(label(pad) ?? element) \(way)"
        case "s":
            let way = parts.count > 2 ? parts[2] : ""
            let stick = element == GCInputLeftThumbstick ? "L stick" : element == GCInputRightThumbstick ? "R stick"
                : (label(p?.dpads[element]) ?? element)
            let ways = ["x+": "right", "x-": "left", "y+": "down", "y-": "up"]
            return "\(stick) \(ways[way] ?? way)"
        default:
            return source
        }
    }

    // ---- teaching (Teach.swift)

    /**
     While the Teach page is open: each source as it is pressed (down) and let go, before anything is
     made of it; nothing goes to the game. A stick's way counts only with `teachSticks` (Also the
     sticks and L2 / R2), and once it was seen at rest.
     */
    var onRaw: ((GCController, String, Bool) -> Void)? {
        didSet {
            rawHeld.removeAll()
            atRest.removeAll()
            if onRaw != nil {
                state = PadState()
                onChange?(PadState())
            }
        }
    }
    var teachSticks = false
    private var rawHeld: [ObjectIdentifier: Set<String>] = [:]
    private var atRest: [ObjectIdentifier: Set<String>] = [:]

    private func teachScan(_ c: GCController, _ p: GCExtendedGamepad, _ raw: (GCController, String, Bool) -> Void) {
        let id = ObjectIdentifier(c)
        var now = Set<String>()
        let (values, pressed) = Self.sourceValues(p)
        for (source, v) in values {
            if Self.isStick(source) {
                if v <= 0.25 { atRest[id, default: []].insert(source) }
                if teachSticks && v > 0.5 && atRest[id]?.contains(source) == true { now.insert(source) }
            } else if pressed.contains(source) {
                now.insert(source)
            }
        }
        let before = rawHeld[id] ?? []
        rawHeld[id] = now
        for s in before.subtracting(now).sorted() { raw(c, s, false) }
        for s in now.subtracting(before).sorted() { raw(c, s, true) }
    }

    /**
     Taught tables per model of controller, as read once (nil: not taught): target (CT_BUTTON_* bit or
     one of the targets above) to its sources. Kept as the Android app keeps its own (PlaySettings.mapping,
     "play_padmap_<model>"): {"sticks": …, "map": {"<target>": [source, …]}}, a target by its bit's number
     (0…15 the buttons, 16 L2, 17 R2, 18…21 the sticks' axes, 22 the Mic button), "sticks" whether the
     sticks and L2 / R2 were taught; a source by Apple's names: "b:<button>", "d:<pad>:x|y" with "+" or
     "-" for one half of an axis (y down) or without for the whole axis, "a:<axis>" likewise.
     */
    private var taught: [String: [UInt32: [String]]?] = [:]

    private func taughtTable(_ c: GCController) -> [UInt32: [String]]? {
        let model = Self.model(c)
        if let known = taught[model] { return known }
        let table = readTaught(PlaySettings.mapping(model), c)
        taught[model] = .some(table)
        return table
    }

    /// The targets the sticks and L2 / R2 do (taught only with "sticks").
    private static let analogTargets: [UInt32] = [targetL2, targetR2, targetLeftX, targetLeftY, targetRightX, targetRightY]

    /// A kept table as this controller's sources; without "sticks" its own sticks and triggers.
    private func readTaught(_ text: String, _ c: GCController) -> [UInt32: [String]]? {
        guard !text.isEmpty, let p = c.extendedGamepad,
              let o = try? JSONSerialization.jsonObject(with: Data(text.utf8)) as? [String: Any],
              let m = o["map"] as? [String: Any] else { return nil }
        var table: [UInt32: [String]] = [:]
        for (key, value) in m {
            guard let t = Int(key), (0...22).contains(t), let list = value as? [String] else { continue }
            let sources = list.compactMap { Self.readSource($0, p) }
            if !sources.isEmpty { table[UInt32(1) << UInt32(t)] = Array(sources.prefix(2)) }
        }
        if o["sticks"] as? Bool != true {
            // L2 and R2 taught as buttons stay; the sticks are the controller's own
            let plain = defaultTable(c)
            for t in Self.analogTargets where table[t] == nil || !(t == Self.targetL2 || t == Self.targetR2) {
                table[t] = plain[t]
            }
        }
        return table.isEmpty ? nil : table
    }

    /// A kept source as this controller's (nil: it has none such).
    private static func readSource(_ src: String, _ p: GCExtendedGamepad) -> String? {
        let (pads, sticks) = dpads(p)
        // A way of a direction pad: a stick's ("s:"), or the D-pad's ("d:"); a whole axis as its "+" way
        func way(_ name: String, _ axis: String, _ half: String?) -> String? {
            guard pads.contains(where: { $0.0 == name }) else { return nil }
            if sticks.contains(name) { return "s:\(name):\(axis)\(half ?? "+")" }
            switch (axis, half ?? "+") {
            case ("x", "-"): return "d:\(name):left"
            case ("x", _): return "d:\(name):right"
            case ("y", "-"): return "d:\(name):up"
            default: return "d:\(name):down"
            }
        }
        var body = String(src.dropFirst(2))
        if src.hasPrefix("b:") {
            // A direction pad's own button: its way
            if let e = p.buttons[body] {
                for (name, d) in pads {
                    if e === d.up { return way(name, "y", "-") }
                    if e === d.down { return way(name, "y", "+") }
                    if e === d.left { return way(name, "x", "-") }
                    if e === d.right { return way(name, "x", "+") }
                }
            }
            return src
        }
        var half: String?
        if let last = body.last, last == "+" || last == "-" {
            half = String(last)
            body.removeLast()
        }
        if src.hasPrefix("d:"), let i = body.lastIndex(of: ":") {
            let axis = String(body[body.index(after: i)...])
            return axis == "x" || axis == "y" ? way(String(body[..<i]), axis, half) : nil
        }
        if src.hasPrefix("a:"), let e = p.axes[body] {
            for (name, d) in pads {
                if e === d.xAxis { return way(name, "x", half) }
                // Apple's y is up, the kept one down
                if e === d.yAxis { return way(name, "y", half.map { $0 == "+" ? "-" : "+" }) }
            }
        }
        return nil
    }

    /// A table as it is kept (`sticks`: the sticks and L2 / R2 are taught too).
    private static func keptTable(_ table: [UInt32: [String]], sticks: Bool) -> String {
        var m: [String: [String]] = [:]
        for (target, sources) in table where !sources.isEmpty && target.nonzeroBitCount == 1 {
            let t = target.trailingZeroBitCount
            guard t <= 22 else { continue }
            m[String(t)] = sources.map { keptSource($0, wholeAxis: (18...21).contains(t)) }
        }
        guard let data = try? JSONSerialization.data(withJSONObject: ["sticks": sticks, "map": m] as [String: Any], options: [.sortedKeys]) else {
            return ""
        }
        return String(data: data, encoding: .utf8) ?? ""
    }

    /// A source as it is kept; a stick's way for a stick's axis is that whole axis (wholeAxis).
    private static func keptSource(_ s: String, wholeAxis: Bool) -> String {
        let parts = s.split(separator: ":", omittingEmptySubsequences: false).map(String.init)
        guard parts.count == 3 else { return s }
        switch parts[0] {
        case "d": return "d:\(parts[1]):" + (["up": "y-", "down": "y+", "left": "x-", "right": "x+"][parts[2]] ?? parts[2])
        case "s": return "d:\(parts[1]):" + (wholeAxis ? String(parts[2].prefix(1)) : parts[2])
        default: return s
        }
    }

    /// The taught buttons were kept together before ("pad_teach"): each model's go to its own key, once (PlaySettings).
    static func migrateTaught() {
        let d = UserDefaults.standard
        guard let text = d.string(forKey: "pad_teach") else { return }
        if let data = text.data(using: .utf8), let o = try? JSONSerialization.jsonObject(with: data) as? [String: [String: [String]]] {
            for (model, m) in o where PlaySettings.mapping(model).isEmpty {
                var table: [UInt32: [String]] = [:]
                for (t, sources) in m {
                    if let bit = UInt32(t), !sources.isEmpty { table[bit] = Array(sources.prefix(2)) }
                }
                // Each table had every target, the sticks and triggers too
                if !table.isEmpty { PlaySettings.setMapping(model, keptTable(table, sticks: true)) }
            }
        }
        d.removeObject(forKey: "pad_teach")
    }

    /// Keeps what was taught (the same as its default: it has its own buttons again).
    func saveTeach(_ c: GCController, _ table: [UInt32: [String]]) {
        let kept = table.filter { !$0.value.isEmpty }
        let plain = defaultTable(c).filter { !$0.value.isEmpty }
        let model = Self.model(c)
        if kept == plain {
            PlaySettings.setMapping(model, "")
        } else {
            PlaySettings.setMapping(model, Self.keptTable(kept, sticks: Self.analogTargets.contains { kept[$0] != plain[$0] }))
        }
        taught[model] = nil
        reset()
    }

    /// A controller is connected that can be taught.
    var canTeach: Bool { GCController.controllers().contains { $0.extendedGamepad != nil } }

    /// One controller gets back the buttons it came with: true when it had been taught.
    @discardableResult
    func resetTeach(_ c: GCController) -> Bool {
        let done = taughtTable(c) != nil
        let model = Self.model(c)
        PlaySettings.setMapping(model, "")
        taught[model] = nil
        reset()
        return done
    }

    /// Nothing held any more (after teaching): the next change says what is.
    private func reset() {
        micHeld = false
        state = PadState()
        onChange?(PadState())
    }

    // ---- the touchpad and the motion sensors

    /// Called on the main thread when the touchpad's fingers or the motion changed.
    var onExtras: (() -> Void)?

    private static let noTouches = [ct_touch(id: -1, x: 0, y: 0), ct_touch(id: -1, x: 0, y: 0)]

    /// The touchpad's fingers of the controller in use: always two, id -1 for none; x 0...1919, y 0...1079 from its top left.
    private(set) var touches: [ct_touch] = Pads.noTouches
    private var nextTouchId: Int32 = 0

    /**
     A DualSense's or DualShock 4's touchpad: Apple gives each finger as a direction pad, -1...1 each
     way (up positive); a finger is down while it is not exactly in the middle (as SDL reads it). A
     finger that comes down gets a new id.
     */
    private func touchpad(_ c: GCController) {
        guard c === used else { return }
        let fingers: [GCControllerDirectionPad]
        if let ds = c.extendedGamepad as? GCDualSenseGamepad {
            fingers = [ds.touchpadPrimary, ds.touchpadSecondary]
        } else if let ds4 = c.extendedGamepad as? GCDualShockGamepad {
            fingers = [ds4.touchpadPrimary, ds4.touchpadSecondary]
        } else {
            if touches[0].id != -1 || touches[1].id != -1 { setTouches(Self.noTouches) }
            return
        }
        var next = touches
        for (i, f) in fingers.enumerated() {
            let x = f.xAxis.value
            let y = f.yAxis.value
            if x == 0 && y == 0 {
                next[i] = ct_touch(id: -1, x: 0, y: 0)
                continue
            }
            var id = touches[i].id
            if id < 0 {
                id = nextTouchId
                nextTouchId = (nextTouchId + 1) & 0x7f
            }
            let px = Int32(max(0, min(1919, ((x + 1) / 2 * 1919).rounded())))
            let py = Int32(max(0, min(1079, ((1 - y) / 2 * 1079).rounded())))
            next[i] = ct_touch(id: id, x: px, y: py)
        }
        setTouches(next)
    }

    private func setTouches(_ t: [ct_touch]) {
        let same = zip(t, touches).allSatisfy { $0.id == $1.id && $0.x == $1.x && $0.y == $1.y }
        guard !same else { return }
        touches = t
        onExtras?()
    }

    private var sensorsOn = false
    private weak var sensorController: GCController?
    private var motionNow: ct_motion?
    private var motionAt: CFTimeInterval = 0

    /**
     The motion of the controller in use while the sensors are on, in SDL's axes as the core takes it
     (x right, y up, z towards the player; rad/s and g, gravity in it); nil without one, or a second
     after the last reading.
     */
    var motion: ct_motion? {
        guard sensorsOn, let m = motionNow, CACurrentMediaTime() - motionAt < 1 else { return nil }
        return m
    }

    /// A session plays: the motion of the controller in use goes to the game.
    func startSensors() {
        sensorsOn = true
        followSensors()
    }

    func stopSensors() {
        sensorsOn = false
        dropSensors()
        onExtras?()
    }

    /// The sensors of the controller in use (or of the first one with them, before any was used).
    private func followSensors() {
        var wanted: GCController?
        if sensorsOn {
            if let u = used, u.extendedGamepad != nil, GCController.controllers().contains(where: { $0 === u }) {
                wanted = u.motion != nil ? u : nil
            } else {
                wanted = GCController.controllers().first { $0.extendedGamepad != nil && $0.motion != nil }
            }
        }
        if wanted === sensorController && (wanted == nil || wanted?.motion?.valueChangedHandler != nil) { return }
        dropSensors()
        guard let c = wanted, let m = c.motion else { return }
        if m.sensorsRequireManualActivation { m.sensorsActive = true }
        m.valueChangedHandler = { [weak self] m in self?.moved(m) }
        sensorController = c
    }

    private func dropSensors() {
        if let m = sensorController?.motion {
            m.valueChangedHandler = nil
            if m.sensorsRequireManualActivation { m.sensorsActive = false }
        }
        sensorController = nil
        motionNow = nil
    }

    /**
     A reading of the controller's sensors (on the main thread). Apple counts them as for its own
     devices lying flat (assumed for a controller as SDL and Moonlight take it): x to the right, y
     away from the player, z up out of its face, and the acceleration as the pull of gravity (lying
     still: 0, 0, -1). SDL's axes are x right, y up, z towards the player, with the acceleration the
     other way round (lying still: 0, +1, 0): rotation (x, z, -y), acceleration (-x, -z, y).
     */
    private func moved(_ m: GCMotion) {
        let r = m.hasRotationRate ? m.rotationRate : GCRotationRate(x: 0, y: 0, z: 0)
        var a = m.acceleration
        if m.hasGravityAndUserAcceleration {
            a = GCAcceleration(x: m.gravity.x + m.userAcceleration.x, y: m.gravity.y + m.userAcceleration.y,
                               z: m.gravity.z + m.userAcceleration.z)
        }
        let now = CACurrentMediaTime()
        motionNow = ct_motion(gyro_x: Float(r.x), gyro_y: Float(r.z), gyro_z: Float(-r.y),
                              accel_x: Float(-a.x), accel_y: Float(-a.z), accel_z: Float(a.y),
                              time_us: UInt64(now * 1_000_000))
        motionAt = now
        onExtras?()
    }
}
