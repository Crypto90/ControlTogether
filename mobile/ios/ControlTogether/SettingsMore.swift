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
        VStack(alignment: .leading, spacing: 14) {
            MoreSection("Mouse pointer") {
                MoreOption("Hide the mouse pointer while streaming") {
                    Toggle("", isOn: $hide).labelsHidden().tint(Ct.buttonFrom)
                        .onChange(of: hide) { PictureSettings.hidePointer = $0 }
                }
            }
            MoreSection("Decoding") {
                MoreOption("Hardware decoder", "Auto picks the graphics chip when it can.") {
                    MorePick(names[min(decoder, names.count - 1)], names) { i in
                        decoder = i
                        PictureSettings.decoder = i
                    }
                }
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
        MoreSection("Colour", text: "Brightness, contrast, saturation, hue, gamma and temperature of the picture.") {
            MoreOption("Adjust the colours") {
                Toggle("", isOn: $on).labelsHidden().tint(Ct.buttonFrom).onChange(of: on) { PictureSettings.colours = $0 }
            }
            if on {
                MoreOption("Preset") {
                    MorePick(["Custom", "Neutral"][min(preset, 1)], ["Custom", "Neutral"]) { i in
                        preset = i
                        PictureSettings.preset = i
                    }
                }
            }
            if on && preset == 0 {
                Amount(title: "Brightness", value: $brightness, from: -1, to: 1, format: "%.2f") { PictureSettings.brightness = $0 }
                Amount(title: "Contrast", value: $contrast, from: 0, to: 100, format: "%.1f", wide: true) { PictureSettings.contrast = $0 }
                Amount(title: "Saturation", value: $saturation, from: 0, to: 100, format: "%.1f", wide: true) { PictureSettings.saturation = $0 }
                Amount(title: "Hue", value: $hue, from: 0, to: 6.28, format: "%.2f") { PictureSettings.hue = $0 }
                Amount(title: "Gamma", value: $gamma, from: 0, to: 100, format: "%.1f", wide: true) { PictureSettings.gamma = $0 }
                Amount(title: "Temperature", value: $temperature, from: -1.143, to: 5.286, format: "%.3f") { PictureSettings.temperature = $0 }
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
        MoreSection("Devices", note: "also for the voice chat") {
            MoreOption("Speakers", output.isEmpty ? "" : "Now: \(output)") {
                HStack(spacing: 10) {
                    let names = ["System default", "This \(UIDevice.current.model)'s speaker"]
                    MorePick(speakers == "speaker" ? names[1] : names[0], names) { i in
                        speakers = i == 1 ? "speaker" : ""
                        SoundDevices.speakers = speakers
                    }
                    // iOS's own list: AirPlay, Bluetooth, the speaker
                    RoutePicker().frame(width: 36, height: 36)
                }
            }
            MoreOption("Microphone") {
                let names = ["System default"] + inputs.map(\.name)
                let shown = microphone.isEmpty ? "System default" : inputs.first { $0.id == microphone }?.name ?? "System default (yours is not connected)"
                MorePick(shown, names) { i in
                    microphone = i == 0 ? "" : inputs[i - 1].id
                    SoundDevices.microphone = microphone
                }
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
 * Network & invites › Automation: Shortcuts and Siri run one's sessions (Automation.swift) while it is
 * on, as programs on the desktop's computer do with its key. iOS runs them only for this iPhone's
 * or iPad's own user, so no key is needed.
 */
struct AutomationSection: View {
    @State private var on = Automation.on

    var body: some View {
        MoreSection("Automation") {
            MoreOption("Local automation",
                       "Shortcuts on this device, such as a booking system's or your own, can run your sessions: lock, let in, remove, chat, who plays. Never from a web page or another device.") {
                Toggle("", isOn: $on).labelsHidden().tint(Ct.buttonFrom).onChange(of: on) { Automation.on = $0 }
            }
        }
    }
}

// ---- Parts, drawn as Settings.swift draws its own

struct MoreSection<Content: View>: View {
    let title: String
    var note = ""
    var text = ""
    @ViewBuilder let content: () -> Content

    init(_ title: String, note: String = "", text: String = "", @ViewBuilder content: @escaping () -> Content) {
        self.title = title
        self.note = note
        self.text = text
        self.content = content
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 0) {
            HStack {
                Text(title.uppercased()).font(Ct.font(12, .bold)).foregroundColor(Ct.heading)
                Spacer()
                if !note.isEmpty { Text(note).font(Ct.font(12)).foregroundColor(Ct.textDim) }
            }
            .padding(.top, 8).padding(.bottom, 10)
            CtCard {
                if !text.isEmpty {
                    Text(text).font(Ct.font(12)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true).padding(.bottom, 6)
                }
                content()
            }
        }
    }
}

struct MoreOption<Control: View>: View {
    let title: String
    var text = ""
    @ViewBuilder let control: () -> Control

    init(_ title: String, _ text: String = "", @ViewBuilder control: @escaping () -> Control) {
        self.title = title
        self.text = text
        self.control = control
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 2) {
            Text(title).font(Ct.font(15, .semibold)).foregroundColor(Ct.text)
            if !text.isEmpty {
                Text(text).font(Ct.font(12)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true)
            }
            control().padding(.top, 8)
        }
        .padding(.vertical, 6)
        .frame(maxWidth: .infinity, alignment: .leading)
    }
}

/// A dropdown as the desktop's: what is chosen, the list when pressed.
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
 * One value on a slider with the desktop's range. The wide ones (0 to 100, 1 neutral) have 0 to 1 on
 * the slider's first half and 1 to 100 on the second.
 */
private struct Amount: View {
    let title: String
    @Binding var value: Float
    let from: Float
    let to: Float
    let format: String
    var wide = false
    let save: (Float) -> Void

    private func toSlider(_ v: Float) -> Float { !wide ? v : v <= 1 ? v / 2 : 0.5 + log(v) / log(100) / 2 }
    private func fromSlider(_ p: Float) -> Float { !wide ? p : p <= 0.5 ? p * 2 : pow(100, (p - 0.5) * 2) }

    var body: some View {
        VStack(alignment: .leading, spacing: 2) {
            HStack {
                Text(title).font(Ct.font(15, .semibold)).foregroundColor(Ct.text)
                Spacer()
                Text(String(format: format, value)).font(Ct.font(14, .bold)).foregroundColor(Ct.headingSoft)
            }
            Slider(value: Binding(get: { toSlider(value) }, set: { p in
                value = min(max(fromSlider(p), from), to)
                save(value)
            }), in: (wide ? 0 : from)...(wide ? 1 : to)).tint(Ct.buttonFrom)
        }
        .padding(.vertical, 4)
    }
}
