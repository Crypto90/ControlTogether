// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The desktop's settings for a session, with its words (gui/src/qml/settings): General › When a
// session ends and While streaming (with streamer mode), Sound & Wi-Fi › Game sound's Sound buffer, and
// Controllers › Buttons. "This computer" is "this device" here. They are kept in SessionSettings.swift;
// Voice & webcam, Teach a controller its buttons and Touchpad from the D-pad are GuestSettings.swift's.

import SwiftUI

/// General › When a session ends: one's own console's, and a friend's where the host lets us decide (the stop question, SessionViews.swift).
struct WhenSessionEndsSection: View {
    @State private var closing = PlaySettings.closing
    @State private var locked = PlaySettings.whenLocked
    @State private var reconnect = PlaySettings.reconnect

    var body: some View {
        let closes = [PlaySettings.closeAsk, PlaySettings.closeRest, PlaySettings.closeLeaveOn]
        let sleeps = [PlaySettings.closeRest, PlaySettings.closeLeaveOn]
        SGroup("When a session ends") {
            SChoice("Closing the stream", "What happens to the console when you leave.", choices: ["Ask me", "Rest mode", "Leave it on"],
                    chosen: closes.firstIndex(of: closing) ?? 0, keywords: "rest mode standby quit leave close console") {
                closing = closes[$0]
                PlaySettings.closing = closing
            }
            // A phone or tablet sleeps when it locks: the closest to a computer's sleep
            SChoice("When this device sleeps",
                    "What happens to the console then: when the screen goes off or the device locks while you play on your own console.",
                    choices: ["Rest mode", "Leave it on"], chosen: sleeps.firstIndex(of: locked) ?? 0, keywords: "sleep lock screen off rest") {
                locked = sleeps[$0]
                PlaySettings.whenLocked = locked
            }
            SToggle("Reconnect by itself", "Gets a lost connection back without asking: to the console, or as a guest to the host.", on: reconnect,
                    keywords: "reconnect automatic lost connection rejoin") {
                reconnect = $0
                PlaySettings.reconnect = $0
            }
        }
    }
}

/// General › While streaming: On this device, streamer mode, and the stream menu on the controller (App.swift's padfx opens it).
struct WhileStreamingSection: View {
    @ObservedObject private var streamer = Streamer.shared
    @State private var picture = !PlaySettings.noPicture
    @State private var sound = !PlaySettings.noSound
    @State private var combo = PlaySettings.menuCombo
    @ObservedObject private var clips = Clips.shared

    var body: some View {
        SGroup("While streaming") {
            SRow("On this device",
                 "Both off when you play on the TV and only use this device for your controller, with your own console or game computer. "
                     + "Friends who join still get both. Sharing has the same as “I play on the TV”.",
                 keywords: "picture sound controller only tv") {
                // The desktop's chips: lit with a tick while on
                SButton("Picture", primary: picture, icon: picture ? "check" : nil) { picture.toggle(); PlaySettings.noPicture = !picture }
                SButton("Sound", primary: sound, icon: sound ? "check" : nil) { sound.toggle(); PlaySettings.noSound = !sound }
            }
            SToggle("Streamer mode", "Hides addresses, invites and console IDs while your screen is on a stream.", on: streamer.on,
                    keywords: "streamer privacy hide invite address obs twitch") { streamer.on = $0 }
            SToggle("Clips", "Keeps the last moments in memory while you play. Save clip in the stream menu, or Create held and R3 make a "
                        + "clip of them. Nothing leaves this device.", on: clips.wanted,
                    keywords: "clip replay record recording video last seconds save highlight") { clips.wanted = $0 }
            SChoice("Clip length", "How far back a clip reaches. A minute takes about 110 MB of memory while you play; at a PS5’s best quality a clip can come out shorter.",
                    choices: Clips.lengths.map { $0 < 60 ? "\($0) s" : "\($0 / 60) min" }, chosen: Clips.lengths.firstIndex(of: clips.seconds) ?? 1,
                    enabled: clips.wanted, keywords: "clip replay seconds minutes duration memory ram", sub: true) { clips.seconds = Clips.lengths[$0] }
            ClipKeyRow()
            SToggle("Stream menu on the controller", "Hold these buttons together. On the keyboard it is always ⌘O.", on: combo,
                    keywords: "menu combo buttons controller open") {
                combo = $0
                PlaySettings.menuCombo = $0
            }
            ButtonsHeld(title: "Buttons", text: "Held together, they open the stream menu.", enabled: combo, sub: true,
                        buttons: PlaySettings.menuButtons) { PlaySettings.menuButtons = $0 }
        }
    }
}

/// Sound & Wi-Fi › Game sound's Sound buffer (Audio.swift waits for it).
struct SoundBufferOption: View {
    @State private var tens = Double(PlaySettings.soundBufferMs / 10)
    var body: some View {
        SSlider("Sound buffer", "Larger is smoother on a weak line, smaller has less delay.", value: tens, range: 1...10, step: 1,
                shown: "\(Int(tens.rounded()) * 10) ms", keywords: "audio buffer size latency delay crackling", width: 210, textMinimum: 140,
                done: { PlaySettings.soundBufferMs = Int(tens.rounded()) * 10 }) { tens = $0 }
    }
}

/// Controllers › Buttons: in the background, and by position (Pads.swift).
struct ButtonsSection: View {
    @State private var background = PlaySettings.background
    @State private var byPosition = PlaySettings.byPosition
    var body: some View {
        SGroup("Buttons") {
            SToggle("Also when another window is in front",
                    "Keeps reading the controller while another app is in front, in Split View or Stage Manager, or while this app is in the background. Off, nothing is pressed meanwhile.",
                    on: background, keywords: "background focus window front split view") {
                background = $0
                PlaySettings.background = $0
            }
            SToggle("Buttons by position", "By where they sit, not their label: for Nintendo-style layouts.", on: byPosition,
                    keywords: "nintendo layout swap a b x y position") {
                byPosition = $0
                PlaySettings.byPosition = $0
            }
        }
    }
}
