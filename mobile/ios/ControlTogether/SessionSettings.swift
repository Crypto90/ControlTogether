// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The desktop's settings for a session, kept under the same names and in the same kinds as the
// Android app's (PlaySettings.kt): General › When a session ends and While streaming, Sound › Sound
// buffer, and Controllers › Buttons, Touchpad from the D-pad and the taught buttons. They act where
// they are read: the controller's extras and the menu in App.swift, the taught buttons in Pads.swift,
// the sound buffer in Audio.swift, On this device in Consoles.swift. Their rows are in
// SettingsSession.swift and GuestSettings.swift, the stop question in SessionViews.swift.

import Combine
import Foundation
import GameController

/// The settings, read where they act. A change counts up `version`: what reads them once reads them again.
final class PlaySettings: ObservableObject {
    static let shared = PlaySettings()
    @Published private(set) var version = 0

    private static var d: UserDefaults { .standard }
    private static func changed() {
        if Thread.isMainThread { shared.version += 1 } else { DispatchQueue.main.async { shared.version += 1 } }
    }
    /// Something of the session's screen was set elsewhere (the companion): it reads its settings again.
    static func readAgain() { changed() }

    static let closeLeaveOn = 0
    static let closeRest = 1
    static let closeAsk = 2

    /// The desktop's defaults (AppModel's start), after the older keys moved over.
    static func registerDefaults() {
        migrate()
        d.register(defaults: [
            "play_closing": closeAsk, "play_when_locked": closeLeaveOn, "play_reconnect": true,
            "play_no_picture": false, "play_no_sound": false, "play_menu_combo": true, "play_menu_buttons": "9,10,11,12",
            "play_sound_buffer": 50, "play_by_position": false, "play_background": true,
            "play_dpad_touch": true, "play_dpad_step": 30, "play_dpad_buttons": "9,10,7,0",
        ])
        GCController.shouldMonitorBackgroundEvents = background
    }

    /**
     Before these keys a guest's settings had keys of their own (GuestSettings.swift): each moves over
     once where the new one is not set yet (before the defaults are registered, so only what was set
     counts), and is removed. The taught buttons, kept together then, go to each controller's own key.
     */
    private static func migrate() {
        let moves: [(old: String, new: String)] = [
            ("close_action", "play_closing"), ("rejoin", "play_reconnect"), ("menu_on", "play_menu_combo"),
            ("menu_buttons", "play_menu_buttons"), ("buttons_by_position", "play_by_position"), ("dpad_touch", "play_dpad_touch"),
            ("dpad_touch_step", "play_dpad_step"), ("dpad_touch_buttons", "play_dpad_buttons"),
        ]
        for (old, new) in moves {
            guard let value = d.object(forKey: old) else { continue }
            if d.object(forKey: new) == nil {
                // The button lists: always four places now ("9,10,7" was three)
                if let text = value as? String, new.hasSuffix("_buttons") {
                    d.set(PadButtons.list(text).map(String.init).joined(separator: ","), forKey: new)
                } else {
                    d.set(value, forKey: new)
                }
            }
            d.removeObject(forKey: old)
        }
        Pads.migrateTaught()
    }

    // ---- General › When a session ends

    /// Closing the stream: one's own console when one leaves, and a friend's where the host lets us decide (close*).
    static var closing: Int {
        get { max(0, min(2, d.integer(forKey: "play_closing"))) }
        set { d.set(max(0, min(2, newValue)), forKey: "play_closing"); changed() }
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
    /// Stream menu on the controller: on, and its buttons (the desktop's numbering, four places, 0 none).
    static var menuCombo: Bool {
        get { d.bool(forKey: "play_menu_combo") }
        set { d.set(newValue, forKey: "play_menu_combo"); changed() }
    }
    static var menuButtons: [Int] {
        get { PadButtons.list(d.string(forKey: "play_menu_buttons") ?? "") }
        set { setButtons("play_menu_buttons", newValue) }
    }

    // ---- Sound

    /// Sound buffer, 10...100 ms (the desktop's default 50): the game's sound waits for this much.
    static var soundBufferMs: Int {
        get { max(10, min(100, d.integer(forKey: "play_sound_buffer"))) }
        set { d.set(max(10, min(100, newValue)), forKey: "play_sound_buffer"); changed() }
    }

    // ---- Controllers

    /// Buttons by position: by where they sit, not their label (Nintendo-style layouts; Pads).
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
    /// Touchpad from the D-pad: on, how far one press moves (1...1079, shown as hundredths of a millimetre), the buttons that switch.
    static var dpadTouch: Bool {
        get { d.bool(forKey: "play_dpad_touch") }
        set { d.set(newValue, forKey: "play_dpad_touch"); changed() }
    }
    static var dpadStep: Int {
        get { max(1, min(1079, d.integer(forKey: "play_dpad_step"))) }
        set { d.set(max(1, min(1079, newValue)), forKey: "play_dpad_step"); changed() }
    }
    static var dpadButtons: [Int] {
        get { PadButtons.list(d.string(forKey: "play_dpad_buttons") ?? "") }
        set { setButtons("play_dpad_buttons", newValue) }
    }

    /// A controller's taught buttons by its kind (Pads.model), as Pads keeps them; "" none.
    static func mapping(_ id: String) -> String { d.string(forKey: "play_padmap_\(id)") ?? "" }
    static func setMapping(_ id: String, _ text: String) {
        if text.isEmpty { d.removeObject(forKey: "play_padmap_\(id)") } else { d.set(text, forKey: "play_padmap_\(id)") }
        changed()
    }

    private static func setButtons(_ key: String, _ v: [Int]) {
        d.set(Array((v + [0, 0, 0, 0]).prefix(4)).map(String.init).joined(separator: ","), forKey: key)
        changed()
    }
}
