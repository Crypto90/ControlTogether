// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Settings the desktop app has and the phone's lacked, with the desktop's words: the speakers and the
// microphone (Sound & Wi-Fi › Devices), the decoder (Picture › Decoding), the picture's colours
// (Picture › Rendering › Custom renderer settings › Colour), the mouse pointer (Picture › Window)
// and the local automation (Network & invites › Automation).

import AVFoundation
import CTCore
import SwiftUI

/// Picture › Window's pointer (an iPad has no window: the pointer is the part that counts) and Decoding.
struct PictureDecodingSections: View {
    @State private var hide = PictureSettings.hidePointer
    @State private var decoder = PictureSettings.decoder

    private var names: [String] {
        PictureSettings.processorDecoder ? ["Auto", "VideoToolbox", "Off: the processor"] : ["Auto", "VideoToolbox"]
    }

    var body: some View {
        SGroup("Mouse pointer") {
            SToggle("Hide the mouse pointer while streaming", "Over the game picture, while nothing is open over it.", on: hide,
                    keywords: "cursor mouse pointer hide") {
                hide = $0
                PictureSettings.hidePointer = $0
            }
        }
        SGroup("Decoding") {
            SDrop("Hardware decoder", "Auto picks the graphics chip when it can.", names: names, chosen: min(decoder, names.count - 1),
                  keywords: "decoder hardware gpu videotoolbox software") { i in
                decoder = i
                PictureSettings.decoder = i
            }
        }
    }
}

/// Picture › Rendering › Custom renderer settings › Colour, as its page in the desktop's dialog.
struct ColourSection: View {
    @State private var on = PictureSettings.colours
    @State private var preset = PictureSettings.preset
    @State private var brightness = PictureSettings.brightness
    @State private var contrast = PictureSettings.contrast
    @State private var saturation = PictureSettings.saturation
    @State private var hue = PictureSettings.hue
    @State private var gamma = PictureSettings.gamma
    @State private var temperature = PictureSettings.temperature

    var body: some View {
        SGroup("Colour") {
            SToggle("Adjust the colours", "Brightness, contrast, saturation, hue, gamma and temperature of the picture.", on: on,
                    keywords: "colour color brightness contrast saturation hue gamma temperature") {
                on = $0
                PictureSettings.colours = $0
            }
            if on {
                SChoice("Preset", "Neutral leaves the picture as it comes; Custom uses the values below.", choices: ["Custom", "Neutral"],
                        chosen: min(preset, 1), keywords: "colour preset neutral custom", sub: true) {
                    preset = $0
                    PictureSettings.preset = $0
                }
            }
            if on && preset == 0 {
                Amount(title: "Brightness", text: "Darker to the left, brighter to the right; 0 leaves it.", value: $brightness, from: -1, to: 1,
                       format: "%.2f") { PictureSettings.brightness = $0 }
                Amount(title: "Contrast", text: "1 leaves it.", value: $contrast, from: 0, to: 100, format: "%.1f", wide: true) { PictureSettings.contrast = $0 }
                Amount(title: "Saturation", text: "0 is grey, 1 leaves it.", value: $saturation, from: 0, to: 100, format: "%.1f", wide: true) {
                    PictureSettings.saturation = $0
                }
                Amount(title: "Hue", text: "Turns every colour around the colour wheel; 0 leaves it.", value: $hue, from: 0, to: 6.28, format: "%.2f") {
                    PictureSettings.hue = $0
                }
                Amount(title: "Gamma", text: "Lifts or deepens the middle tones; 1 leaves it.", value: $gamma, from: 0, to: 100, format: "%.1f", wide: true) {
                    PictureSettings.gamma = $0
                }
                Amount(title: "Temperature", text: "Warmer or cooler; 0 leaves it.", value: $temperature, from: -1.143, to: 5.286, format: "%.3f") {
                    PictureSettings.temperature = $0
                }
            }
        }
    }
}

/// Sound & Wi-Fi › Devices: speakers and microphone.
struct DevicesSection: View {
    @State private var microphone = SoundDevices.microphone
    @State private var speakers = SoundDevices.speakers
    @State private var inputs = SoundDevices.inputs
    @State private var output = SoundDevices.outputNow
    private let routes = NotificationCenter.default.publisher(for: AVAudioSession.routeChangeNotification)

    var body: some View {
        let speakerNames = ["System default", "This \(UIDevice.current.model)'s speaker"]
        let micNames = ["System default"] + inputs.map(\.name)
        let micAt = microphone.isEmpty ? 0 : (inputs.firstIndex { $0.id == microphone }.map { $0 + 1 } ?? -1)
        SGroup("Devices", note: "also for the voice chat") {
            SRow("Speakers", output.isEmpty ? "" : "Now: \(output)", keywords: "audio output headphones speaker airplay bluetooth device", textMinimum: 200) {
                CtDropdown(names: speakerNames, chosen: speakers == "speaker" ? 1 : 0) { i in
                    speakers = i == 1 ? "speaker" : ""
                    SoundDevices.speakers = speakers
                }
                // iOS's own list: AirPlay, Bluetooth, the speaker
                RoutePicker().frame(width: 36, height: 36)
            }
            SDrop("Microphone", "", names: micNames, chosen: micAt, shown: micAt < 0 ? "System default (yours is not connected)" : nil,
                  keywords: "audio input mic headset device") { i in
                microphone = i == 0 ? "" : inputs[i - 1].id
                SoundDevices.microphone = microphone
            }
        }
        .onReceive(routes) { _ in
            DispatchQueue.main.async {
                inputs = SoundDevices.inputs
                output = SoundDevices.outputNow
            }
        }
    }
}

/**
 Network & invites › Automation: Shortcuts and Siri run one's sessions (Automation.swift) while it is
 on, as programs on the desktop's computer do with its key. iOS runs them only for this iPhone's
 or iPad's own user, so no key is needed.
 */
struct AutomationSection: View {
    @State private var on = Automation.on

    var body: some View {
        SGroup("Automation") {
            SToggle("Local automation",
                    "Shortcuts on this device, such as a booking system's or your own, can run your sessions: lock, let in, remove, chat, who plays. Never from a web page or another device.",
                    on: on, keywords: "automation shortcuts siri api") {
                on = $0
                Automation.on = $0
            }
        }
    }
}

/// A dropdown for the stream menu's Quality: what is chosen, the list when pressed.
struct MorePick: View {
    let shown: String
    let names: [String]
    let pick: (Int) -> Void

    init(_ shown: String, _ names: [String], pick: @escaping (Int) -> Void) {
        self.shown = shown
        self.names = names
        self.pick = pick
    }

    var body: some View {
        Menu {
            ForEach(Array(names.enumerated()), id: \.offset) { i, name in
                Button(name) { pick(i) }
            }
        } label: {
            HStack(spacing: 6) {
                Text(shown).lineLimit(1)
                Image(systemName: "chevron.down").font(.system(size: 11, weight: .bold))
            }
            .font(Ct.font(14, .bold)).foregroundColor(.white)
            .padding(.horizontal, 14).padding(.vertical, 8)
            .background(Capsule().fill(Ct.cardHigh))
            .overlay(Capsule().stroke(Ct.lineStrong, lineWidth: 1))
        }
    }
}

/**
 One value on a slider with the desktop's range. The wide ones (0 to 100, 1 neutral) have 0 to 1 on
 the slider's first half and 1 to 100 on the second. The controller moves it in fiftieths.
 */
private struct Amount: View {
    let title: String
    let text: String
    @Binding var value: Float
    let from: Float
    let to: Float
    let format: String
    var wide = false
    let save: (Float) -> Void

    private func toSlider(_ v: Float) -> Float { !wide ? v : v <= 1 ? v / 2 : 0.5 + log(v) / log(100) / 2 }
    private func fromSlider(_ p: Float) -> Float { !wide ? p : p <= 0.5 ? p * 2 : pow(100, (p - 0.5) * 2) }

    var body: some View {
        let lo: Float = wide ? 0 : from
        let hi: Float = wide ? 1 : to
        SSlider(title, text, value: Double(min(max(toSlider(value), lo), hi)), range: Double(lo)...Double(hi), step: Double(hi - lo) / 50,
                shown: String(format: format, value), keywords: "colour color picture", sub: true, valueWidth: 56, width: 230) { p in
            value = min(max(fromSlider(Float(p)), from), to)
            save(value)
        }
    }
}
