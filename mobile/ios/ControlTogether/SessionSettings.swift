// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The desktop's settings for a session that the app lacked, as Android has them (PlaySettings.kt,
// PadMaps.kt): General › When a session ends and While streaming, Sound › Sound buffer, and
// Controllers › Teach a controller its buttons, Buttons and Touchpad from the D-pad. The shared
// core does the D-pad's finger, the microphone's level and the chime (ctplay.h). Kept under the same
// names as on Android. The views are SettingsSession.swift's, the dialogs SessionViews.swift's.

import CTCore
import Combine
import Foundation
import GameController

/// The settings, read where they act. A change counts up `version`: the session reads them again.
final class PlaySettings: ObservableObject {
    static let shared = PlaySettings()
    @Published private(set) var version = 0

    private static var d: UserDefaults { .standard }
    private static func changed() {
        if Thread.isMainThread { shared.version += 1 } else { DispatchQueue.main.async { shared.version += 1 } }
    }

    static let closeLeaveOn = 0
    static let closeRest = 1
    static let closeAsk = 2

    /// The desktop's defaults (AppModel's start).
    static func registerDefaults() {
        d.register(defaults: [
            "play_closing": closeAsk, "play_when_locked": closeLeaveOn, "play_reconnect": true,
            "play_no_picture": false, "play_no_sound": false, "play_menu_combo": true, "play_menu_buttons": "9,10,11,12",
            "play_sound_buffer": 50, "play_by_position": false, "play_background": true,
            "play_dpad_touch": true, "play_dpad_step": 30, "play_dpad_buttons": "9,10,7,0",
        ])
        GCController.shouldMonitorBackgroundEvents = background
    }

    // ---- General › When a session ends

    /// Closing the stream: what happens to one's own console when one leaves (close*).
    static var closing: Int {
        get { d.integer(forKey: "play_closing") }
        set { d.set(newValue, forKey: "play_closing"); changed() }
    }
    /// When this device sleeps (locks): closeRest or closeLeaveOn.
    static var whenLocked: Int {
        get { d.integer(forKey: "play_when_locked") }
        set { d.set(newValue, forKey: "play_when_locked"); changed() }
    }
    /// Reconnect by itself: to one's own console, or as a guest to the host.
    static var reconnect: Bool {
        get { d.bool(forKey: "play_reconnect") }
        set { d.set(newValue, forKey: "play_reconnect"); changed() }
    }

    // ---- General › While streaming

    /// On this device: no picture, no sound (one's own console's or game computer's; friends still get both).
    static var noPicture: Bool {
        get { d.bool(forKey: "play_no_picture") }
        set { d.set(newValue, forKey: "play_no_picture"); changed() }
    }
    static var noSound: Bool {
        get { d.bool(forKey: "play_no_sound") }
        set { d.set(newValue, forKey: "play_no_sound"); changed() }
    }
    /// Stream menu on the controller: on, and its buttons (button choices, 0 none).
    static var menuCombo: Bool {
        get { d.bool(forKey: "play_menu_combo") }
        set { d.set(newValue, forKey: "play_menu_combo"); changed() }
    }
    static var menuButtons: [Int] {
        get { choices("play_menu_buttons", [9, 10, 11, 12]) }
        set { setChoices("play_menu_buttons", newValue) }
    }

    // ---- Sound

    /// Sound buffer, 10...100 ms (the desktop's default 50): the game's sound waits for this much.
    static var soundBufferMs: Int {
        get { max(10, min(100, d.integer(forKey: "play_sound_buffer"))) }
        set { d.set(max(10, min(100, newValue)), forKey: "play_sound_buffer"); changed() }
    }

    // ---- Controllers

    /// Buttons by position: by where they sit, not their label (Nintendo-style layouts).
    static var byPosition: Bool {
        get { d.bool(forKey: "play_by_position") }
        set { d.set(newValue, forKey: "play_by_position"); changed() }
    }
    /// Also when another window is in front: the controller keeps playing (GameController's background events).
    static var background: Bool {
        get { d.bool(forKey: "play_background") }
        set {
            d.set(newValue, forKey: "play_background")
            GCController.shouldMonitorBackgroundEvents = newValue
            changed()
        }
    }
    /// Touchpad from the D-pad: on, the step (1...1079, shown as / 100 mm), the buttons that switch.
    static var dpadTouch: Bool {
        get { d.bool(forKey: "play_dpad_touch") }
        set { d.set(newValue, forKey: "play_dpad_touch"); changed() }
    }
    static var dpadStep: Int {
        get { max(1, min(1079, d.integer(forKey: "play_dpad_step"))) }
        set { d.set(max(1, min(1079, newValue)), forKey: "play_dpad_step"); changed() }
    }
    static var dpadButtons: [Int] {
        get { choices("play_dpad_buttons", [9, 10, 7, 0]) }
        set { setChoices("play_dpad_buttons", newValue) }
    }

    /// A controller's taught buttons (PadMap), by its kind; "" none.
    static func mapping(_ id: String) -> String { d.string(forKey: "play_padmap_\(id)") ?? "" }
    static func setMapping(_ id: String, _ text: String) {
        if text.isEmpty { d.removeObject(forKey: "play_padmap_\(id)") } else { d.set(text, forKey: "play_padmap_\(id)") }
        changed()
    }

    private static func choices(_ key: String, _ fallback: [Int]) -> [Int] {
        guard let text = d.string(forKey: key) else { return fallback }
        let list = text.split(separator: ",").compactMap { Int($0.trimmingCharacters(in: .whitespaces)) }.map { max(0, min(16, $0)) }
        return list.count == 4 ? list : fallback
    }

    private static func setChoices(_ key: String, _ v: [Int]) {
        d.set(Array((v + [0, 0, 0, 0]).prefix(4)).map(String.init).joined(separator: ","), forKey: key)
        changed()
    }
}

/// The desktop's button choices (Stream menu on the controller, Touchpad from the D-pad).
enum ButtonChoices {
    /// 0 is none; choice i is the button bit 1 << (i - 1) (CT_BUTTON_*).
    static let names = ["None", "Cross", "Circle", "Square", "Triangle", "D-pad left", "D-pad right", "D-pad up", "D-pad down",
                        "L1", "R1", "L3", "R3", "Options", "Create", "Touchpad", "PS"]
    /// The same on a key cap.
    static let caps = ["", "✕", "○", "□", "△", "←", "→", "↑", "↓", "L1", "R1", "L3", "R3", "Options", "Create", "Touchpad", "PS"]

    static func bits(_ choices: [Int]) -> UInt32 {
        choices.filter { (1...16).contains($0) }.reduce(UInt32(0)) { $0 | (UInt32(1) << ($1 - 1)) }
    }
}

/// Opening the session's menu from the controller (Stream menu on the controller), and a taught Mic button.
final class StreamMenu: ObservableObject {
    static let shared = StreamMenu()
    @Published private(set) var asked = 0
    @Published private(set) var mic = 0
    func ask() { asked += 1 }
    func micButton() { mic += 1 }
}

/**
 The controller on its way to the game, as the desktop's stream does it: the stream menu's buttons
 (all held, then one let go: the menu opens) and Touchpad from the D-pad (the core's ct_dpad_touch).
 Also when another window is in front off: nothing is pressed while the app is not the one in front.
 */
final class PlayInput {
    private let dpad: OpaquePointer? = ct_dpad_touch_new()
    private var lastButtons: UInt32 = 0
    private var setupSeen = -1
    /// The D-pad's finger moves by itself: again in 10 ms.
    private(set) var busy = false

    deinit { ct_dpad_touch_free(dpad) }

    func reset() {
        ct_dpad_touch_reset(dpad)
        lastButtons = 0
        busy = false
    }

    /// What goes to the game. toGame false: the stream menu is open and has the controller.
    func process(_ p: PadState, now: UInt64, inFront: Bool, toGame: Bool) -> ct_pad {
        let v = PlaySettings.shared.version
        if v != setupSeen {
            setupSeen = v
            ct_dpad_touch_setup(dpad, PlaySettings.dpadTouch ? 1 : 0, Int32(PlaySettings.dpadStep), ButtonChoices.bits(PlaySettings.dpadButtons))
        }
        let held = inFront || PlaySettings.background ? p : PadState()
        if PlaySettings.menuCombo {
            let combo = ButtonChoices.bits(PlaySettings.menuButtons)
            if combo != 0 && lastButtons & combo == combo && held.buttons & combo != combo { StreamMenu.shared.ask() }
        }
        lastButtons = held.buttons
        let g = toGame ? held : PadState()
        var pad = ct_pad()
        pad.buttons = g.buttons
        pad.l2 = g.l2
        pad.r2 = g.r2
        pad.left_x = g.lx
        pad.left_y = g.ly
        pad.right_x = g.rx
        pad.right_y = g.ry
        busy = ct_dpad_touch_apply(dpad, &pad, now) != 0
        return pad
    }
}

/**
 Teach a controller its buttons (the desktop's Controllers › Teach a controller its buttons): which
 of a controller's elements is which PlayStation button, with "Also the sticks and L2 / R2" its sticks
 and triggers too. Kept by the controller's kind. A source, by GameController's names for its
 elements: "b:<button>" (a button, or a trigger's travel), "d:<pad>:x" or "d:<pad>:y" (a stick's or
 D-pad's axis, y down as the console's; "+" or "-" after it one half), "a:<axis>" likewise.
 */
struct PadMap {
    static let l2 = 16, r2 = 17, lx = 18, ly = 19, rx = 20, ry = 21, mic = 22

    /// The dialog's names, by target.
    static let names = ["Cross", "Circle", "Square", "Triangle", "D-pad left", "D-pad right", "D-pad up", "D-pad down",
                        "L1", "R1", "L3", "R3", "Options", "Create / Share", "Touchpad", "PS button",
                        "L2", "R2", "Left stick X", "Left stick Y", "Right stick X", "Right stick Y", "Mic button"]

    var sticks: Bool
    var sources: [Int: [String]]

    static func read(_ text: String) -> PadMap? {
        guard !text.isEmpty, let o = try? JSONSerialization.jsonObject(with: Data(text.utf8)) as? [String: Any],
              let m = o["map"] as? [String: Any] else { return nil }
        var out: [Int: [String]] = [:]
        for (k, v) in m { if let t = Int(k), let list = v as? [String] { out[t] = list } }
        return PadMap(sticks: o["sticks"] as? Bool ?? false, sources: out)
    }

    var text: String {
        var m: [String: [String]] = [:]
        for (t, list) in sources where !list.isEmpty { m[String(t)] = list }
        guard let data = try? JSONSerialization.data(withJSONObject: ["sticks": sticks, "map": m] as [String: Any], options: [.sortedKeys]) else { return "" }
        return String(data: data, encoding: .utf8) ?? ""
    }

    /// What the dialog lists: the buttons, L2 and R2, the sticks' axes with "Also the sticks", the Mic button.
    static func targets(_ sticks: Bool) -> [Int] { Array(0..<16) + [l2, r2] + (sticks ? [lx, ly, rx, ry] : []) + [mic] }

    /// A controller's kind, as its taught buttons are kept.
    static func id(of c: GCController) -> String { "\(c.vendorName ?? ""):\(c.productCategory)" }

    /// The buttons a controller came with, as Pads reads it: where teaching starts.
    static func standard() -> [Int: [String]] {
        func b(_ name: String) -> [String] { ["b:" + name] }
        let dpad = "d:" + GCInputDirectionPad
        return [
            0: b(GCInputButtonA), 1: b(GCInputButtonB), 2: b(GCInputButtonX), 3: b(GCInputButtonY),
            4: [dpad + ":x-"], 5: [dpad + ":x+"], 6: [dpad + ":y-"], 7: [dpad + ":y+"],
            8: b(GCInputLeftShoulder), 9: b(GCInputRightShoulder), 10: b(GCInputLeftThumbstickButton), 11: b(GCInputRightThumbstickButton),
            12: b(GCInputButtonMenu), 13: b(GCInputButtonOptions), 14: b(GCInputDualShockTouchpadButton), 15: b(GCInputButtonHome),
            l2: b(GCInputLeftTrigger), r2: b(GCInputRightTrigger),
            lx: ["d:" + GCInputLeftThumbstick + ":x"], ly: ["d:" + GCInputLeftThumbstick + ":y"],
            rx: ["d:" + GCInputRightThumbstick + ":x"], ry: ["d:" + GCInputRightThumbstick + ":y"],
        ]
    }

    /// A source's level now: a button 0...1, an axis -1...1 (one half 0...1).
    static func level(_ src: String, _ p: GCPhysicalInputProfile) -> Float {
        if src.hasPrefix("b:") { return p.buttons[String(src.dropFirst(2))]?.value ?? 0 }
        var body = String(src.dropFirst(2))
        var half: Character?
        if let last = body.last, last == "+" || last == "-" { half = last; body.removeLast() }
        var v: Float = 0
        if src.hasPrefix("d:") {
            guard let i = body.lastIndex(of: ":") else { return 0 }
            let axis = body[body.index(after: i)...]
            guard let pad = p.dpads[String(body[..<i])] else { return 0 }
            v = axis == "x" ? pad.xAxis.value : -pad.yAxis.value
        } else if src.hasPrefix("a:") {
            v = p.axes[body]?.value ?? 0
        }
        if half == "+" { return max(0, v) }
        if half == "-" { return max(0, -v) }
        return v
    }

    private func pressed(_ t: Int, _ p: GCPhysicalInputProfile) -> Bool {
        (sources[t] ?? []).contains { PadMap.level($0, p) > 0.5 }
    }

    /// What the controller does now, by what it was taught.
    func state(_ p: GCPhysicalInputProfile, plain: PadState) -> PadState {
        var buttons: UInt32 = 0
        for t in 0..<16 where pressed(t, p) { buttons |= UInt32(1) << t }
        // Without the sticks, L2 and R2 are taught as buttons (fully pressed or not), the triggers' own travel stays
        if !sticks {
            var s = plain
            s.buttons = buttons
            if pressed(PadMap.l2, p) { s.l2 = 255 }
            if pressed(PadMap.r2, p) { s.r2 = 255 }
            return s
        }
        func trigger(_ t: Int) -> UInt8 {
            let v = (sources[t] ?? []).map { max(0, min(1, PadMap.level($0, p))) }.max() ?? 0
            return UInt8(max(0, min(255, Int((v * 255).rounded()))))
        }
        func stick(_ t: Int) -> Int16 {
            let v = (sources[t] ?? []).map { PadMap.level($0, p) }.max { abs($0) < abs($1) } ?? 0
            return Int16(max(-32768, min(32767, Int((v * 32767).rounded()))))
        }
        return PadState(buttons: buttons, l2: trigger(PadMap.l2), r2: trigger(PadMap.r2),
                        lx: stick(PadMap.lx), ly: stick(PadMap.ly), rx: stick(PadMap.rx), ry: stick(PadMap.ry))
    }

    func micHeld(_ p: GCPhysicalInputProfile) -> Bool { pressed(PadMap.mic, p) }
}

/// The teach dialog listens to the controllers while it is open: every change goes here first (Pads).
enum PadCapture {
    /// The listener: a controller and its elements as they are now; true when it took the change.
    private(set) static var listener: ((GCController, GCPhysicalInputProfile) -> Bool)?
    private static var owner = ""

    /// A part of the dialog listens from now on (`who`: which, so that one leaving does not end the next one's).
    static func listen(_ who: String, _ f: @escaping (GCController, GCPhysicalInputProfile) -> Bool) {
        owner = who
        listener = f
    }

    static func stop(_ who: String) {
        guard owner == who else { return }
        owner = ""
        listener = nil
    }

    /**
     What is pressed or moved now, as sources: buttons pressed, a stick or the D-pad more than 60 % of
     the way (by its half, or `whole` its axis), other axes the same. Buttons first unless `whole`.
     */
    static func active(_ p: GCPhysicalInputProfile, whole: Bool) -> [String] {
        var buttons: [String] = []
        for name in p.buttons.keys.sorted() where p.buttons[name]?.isPressed == true { buttons.append("b:" + name) }
        var axes: [String] = []
        for name in p.dpads.keys.sorted() {
            guard let pad = p.dpads[name] else { continue }
            let x = pad.xAxis.value, y = -pad.yAxis.value
            if abs(x) > 0.6 { axes.append("d:\(name):x" + (whole ? "" : x > 0 ? "+" : "-")) }
            if abs(y) > 0.6 { axes.append("d:\(name):y" + (whole ? "" : y > 0 ? "+" : "-")) }
        }
        for name in p.axes.keys.sorted() {
            guard let v = p.axes[name]?.value, abs(v) > 0.6 else { continue }
            axes.append("a:" + name + (whole ? "" : v > 0 ? "+" : "-"))
        }
        return whole ? axes + buttons : buttons + axes
    }

    /// How a source reads in the dialog.
    static func shown(_ src: String) -> String {
        let body = String(src.dropFirst(2))
        if src.hasPrefix("b:") { return body }
        if src.hasPrefix("d:"), let i = body.lastIndex(of: ":") {
            let name = String(body[..<i])
            switch String(body[body.index(after: i)...]) {
            case "x": return name + " X"
            case "y": return name + " Y"
            case "x+": return name + " right"
            case "x-": return name + " left"
            case "y+": return name + " down"
            case "y-": return name + " up"
            default: return name
            }
        }
        if let last = body.last, last == "+" || last == "-" { return String(body.dropLast()) + " " + String(last) }
        return body
    }
}
