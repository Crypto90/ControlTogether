// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The desktop's settings for a session, with its words (gui/src/qml/settings): General › When a
// session ends and While streaming, Sound › Sound buffer, and Controllers › Buttons. "This computer"
// is "this device" here. They are kept in SessionSettings.swift; Voice & webcam, Teach a controller
// its buttons and Touchpad from the D-pad are GuestSettings.swift's rows.

import SwiftUI

/// General › When a session ends: one's own console's, and a friend's where the host lets us decide (the stop question, SessionViews.swift).
struct WhenSessionEndsSection: View {
    @State private var closing = PlaySettings.closing
    @State private var locked = PlaySettings.whenLocked
    @State private var reconnect = PlaySettings.reconnect

    var body: some View {
        SettingsGroupView(title: "When a session ends") {
            PageOption(title: "Closing the stream", text: "What happens to the console when you leave.") {
                Segments(choices: [(PlaySettings.closeAsk, "Ask me"), (PlaySettings.closeRest, "Rest mode"), (PlaySettings.closeLeaveOn, "Leave it on")],
                         chosen: closing) { closing = $0; PlaySettings.closing = $0 }
            }
            // A phone or tablet sleeps when it locks: the closest to a computer's sleep
            PageOption(title: "When this device sleeps",
                       text: "What happens to the console then: when the screen goes off or the device locks while you play on your own console.") {
                Segments(choices: [(PlaySettings.closeRest, "Rest mode"), (PlaySettings.closeLeaveOn, "Leave it on")],
                         chosen: locked) { locked = $0; PlaySettings.whenLocked = $0 }
            }
            MoreSwitch(title: "Reconnect by itself", text: "Gets a lost connection back without asking: to the console, or as a guest to the host.",
                       on: Binding(get: { reconnect }, set: { reconnect = $0; PlaySettings.reconnect = $0 }))
        }
    }
}

/// General › While streaming: On this device, and the stream menu on the controller (App.swift's padfx opens it).
struct WhileStreamingSection: View {
    @State private var picture = !PlaySettings.noPicture
    @State private var sound = !PlaySettings.noSound
    @State private var combo = PlaySettings.menuCombo

    var body: some View {
        SettingsGroupView(title: "While streaming") {
            PageOption(title: "On this device",
                       text: "Both off when you play on the TV and only use this device for your controller, with your own console or game computer. "
                           + "Friends who join still get both. Sharing has the same as “I play on the TV”.") {
                Flow(spacing: 6) {
                    Chip(label: "Picture", on: picture) { picture = $0; PlaySettings.noPicture = !$0 }
                    Chip(label: "Sound", on: sound) { sound = $0; PlaySettings.noSound = !$0 }
                }
            }
            MoreSwitch(title: "Stream menu on the controller", text: "Hold these buttons together. On the keyboard it is always ⌘O.",
                       on: Binding(get: { combo }, set: { combo = $0; PlaySettings.menuCombo = $0 }))
            ButtonsHeld(title: "", text: "", enabled: combo, buttons: PlaySettings.menuButtons) { PlaySettings.menuButtons = $0 }
        }
    }
}

/// Sound › Sound buffer (in the Sound group, after the volumes; Audio.swift waits for it).
struct SoundBufferOption: View {
    @State private var tens = Double(PlaySettings.soundBufferMs / 10)
    var body: some View {
        PlaySlider(title: "Sound buffer", text: "Larger is smoother on a weak line, smaller has less delay.", value: $tens, range: 1...10,
                   shown: "\(Int(tens.rounded()) * 10) ms") { PlaySettings.soundBufferMs = Int($0.rounded()) * 10 }
    }
}

/// Controllers › Buttons: in the background, and by position (Pads.swift).
struct ButtonsSection: View {
    @State private var background = PlaySettings.background
    @State private var byPosition = PlaySettings.byPosition
    var body: some View {
        SettingsGroupView(title: "Buttons") {
            MoreSwitch(title: "Also when another window is in front",
                       text: "Keeps reading the controller while another app is in front, in Split View or Stage Manager, or while this app is in the background. Off, nothing is pressed meanwhile.",
                       on: Binding(get: { background }, set: { background = $0; PlaySettings.background = $0 }))
            MoreSwitch(title: "Buttons by position", text: "By where they sit, not their label: for Nintendo-style layouts.",
                       on: Binding(get: { byPosition }, set: { byPosition = $0; PlaySettings.byPosition = $0 }))
        }
    }
}

// ---- Parts, as the other settings draw theirs

/// The desktop's segmented choice: one of a few, the chosen one lit.
private struct Segments: View {
    let choices: [(Int, String)]
    let chosen: Int
    let pick: (Int) -> Void
    var body: some View {
        Flow(spacing: 6) {
            ForEach(choices, id: \.0) { value, label in
                Button(label) { pick(value) }.buttonStyle(SmallButton(primary: chosen == value))
            }
        }
    }
}

/// The desktop's chip toggle (Picture, Sound): lit while on.
private struct Chip: View {
    let label: String
    let on: Bool
    let change: (Bool) -> Void
    var body: some View {
        Button(on ? "✓ \(label)" : label) { change(!on) }.buttonStyle(SmallButton(primary: on))
    }
}

/// A value on a slider with the desktop's range.
private struct PlaySlider: View {
    let title: String
    let text: String
    @Binding var value: Double
    let range: ClosedRange<Double>
    let shown: String
    let save: (Double) -> Void
    var body: some View {
        VStack(alignment: .leading, spacing: 2) {
            HStack {
                VStack(alignment: .leading, spacing: 2) {
                    Text(title).font(Ct.font(15, .semibold)).foregroundColor(Ct.text)
                    Text(text).font(Ct.font(12)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true)
                }
                Spacer()
                Text(shown).font(Ct.font(14, .bold)).foregroundColor(Ct.headingSoft)
            }
            Slider(value: $value, in: range, step: 1).tint(Ct.buttonFrom).onChange(of: value) { save($0) }
        }
        .padding(.vertical, 4)
    }
}
