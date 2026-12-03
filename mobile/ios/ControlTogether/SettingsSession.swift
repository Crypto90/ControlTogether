// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The desktop's settings for a session that the app lacked, with its words (gui/src/qml/settings):
// General › When a session ends and While streaming, Sound › Sound buffer, Voice chat › Microphone
// test and Speaker test, Controllers › Teach a controller its buttons, Buttons, and Touchpad from the
// D-pad. "This computer" is "this device" here. What they do is SessionSettings.swift's.

import AVFoundation
import CTCore
import SwiftUI

/// General › When a session ends.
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

/// General › While streaming: On this device, and the stream menu on the controller.
struct WhileStreamingSection: View {
    @State private var picture = !PlaySettings.noPicture
    @State private var sound = !PlaySettings.noSound
    @State private var combo = PlaySettings.menuCombo
    @State private var buttons = PlaySettings.menuButtons
    @State private var changing = false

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
            PageOption(title: "Stream menu on the controller", text: "Hold these buttons together.") {
                HStack(spacing: 8) {
                    if combo {
                        Caps(choices: buttons)
                        Button(changing ? "Done" : "Change…") { changing.toggle() }.buttonStyle(SmallButton(primary: false))
                    }
                    Spacer(minLength: 0)
                    Toggle("", isOn: Binding(get: { combo }, set: { combo = $0; PlaySettings.menuCombo = $0 })).labelsHidden().tint(Ct.buttonFrom)
                }
            }
            if changing && combo {
                ButtonPickers(choices: buttons) { buttons = $0; PlaySettings.menuButtons = $0 }
            }
        }
    }
}

/// Sound › Sound buffer (in the Sound group, after the volumes).
struct SoundBufferOption: View {
    @State private var tens = Double(PlaySettings.soundBufferMs / 10)
    var body: some View {
        PlaySlider(title: "Sound buffer", text: "Larger is smoother on a weak line, smaller has less delay.", value: $tens, range: 1...10,
                   shown: "\(Int(tens.rounded()) * 10) ms") { PlaySettings.soundBufferMs = Int($0.rounded()) * 10 }
    }
}

/// Voice chat › Microphone test and Speaker test, with the tip at the card's foot.
struct VoiceTestsSection: View {
    let inGame: Bool
    var body: some View {
        SettingsGroupView(title: "Voice chat") {
            MicTest(inGame: inGame)
            SpeakerTest(inGame: inGame)
            Text("Use headphones. If a friend hears themselves, their voice is coming out of your speakers into your microphone.")
                .font(Ct.font(12)).foregroundColor(Ct.headingSoft).fixedSize(horizontal: false, vertical: true)
                .padding(12).frame(maxWidth: .infinity, alignment: .leading)
                .background(RoundedRectangle(cornerRadius: 12).fill(Color(hex: 0x1D1B3C)))
                .padding(.top, 10)
        }
    }
}

/// How loud the microphone hears you, with the voice chat's mark. Nothing is sent.
private final class MicTester: ObservableObject {
    @Published var level = 0
    @Published var testing = false
    @Published var error = ""
    private var engine: AVAudioEngine?

    func start() {
        let session = AVAudioSession.sharedInstance()
        switch session.recordPermission {
        case .denied:
            error = "iOS does not let the app use it. Allow the microphone in the app's settings."
            return
        case .undetermined:
            session.requestRecordPermission { ok in
                DispatchQueue.main.async {
                    if ok { self.start() } else { self.error = "iOS does not let the app use it. Allow the microphone in the app's settings." }
                }
            }
            return
        default:
            break
        }
        do {
            try session.setCategory(.playAndRecord, mode: .default, options: [.defaultToSpeaker, .allowBluetooth, .mixWithOthers])
            try session.setActive(true)
            SoundDevices.apply(session) // Settings › Devices: the chosen microphone
            let e = AVAudioEngine()
            let input = e.inputNode
            input.installTap(onBus: 0, bufferSize: 960, format: input.outputFormat(forBus: 0)) { [weak self] buffer, _ in
                guard let data = buffer.floatChannelData else { return }
                let n = Int(buffer.frameLength)
                var mono = [Int16](repeating: 0, count: n)
                for i in 0..<n { mono[i] = Int16(max(-32768, min(32767, data[0][i] * 32767))) }
                let level = Int(mono.withUnsafeBufferPointer { ct_mic_level($0.baseAddress, n) })
                DispatchQueue.main.async { self?.level = level }
            }
            try e.start()
            engine = e
            error = ""
            testing = true
        } catch let failure {
            stop()
            error = failure.localizedDescription
        }
    }

    func stop() {
        engine?.inputNode.removeTap(onBus: 0)
        engine?.stop()
        engine = nil
        testing = false
        level = 0
    }
}

private struct MicTest: View {
    let inGame: Bool
    @StateObject private var mic = MicTester()
    private let gate = Int(ct_mic_gate())

    var body: some View {
        let text = inGame ? "While you play, the session has the microphone: try it outside a session."
            : !mic.error.isEmpty ? "The microphone could not be opened: \(mic.error)"
            : mic.testing ? (mic.level >= gate ? "Your friends hear this. Talk as you would while playing." : "Talk: from the mark on, your friends hear you.")
            : "See how loud your microphone hears you. Nothing is sent."
        PageOption(title: "Microphone test", text: text) {
            HStack(spacing: 12) {
                if mic.testing { LevelBar(level: mic.level, gate: gate) }
                Button(mic.testing ? "Stop" : "Test") { if mic.testing { mic.stop() } else { mic.start() } }
                    .buttonStyle(SmallButton(primary: false)).disabled(inGame)
            }
        }
        .onDisappear { mic.stop() }
    }
}

/// The level, 0...100 as on the desktop, and the voice chat's mark.
private struct LevelBar: View {
    let level: Int
    let gate: Int
    var body: some View {
        GeometryReader { g in
            ZStack(alignment: .leading) {
                Capsule().fill(Color.white.opacity(0.08)).frame(height: 10)
                if level > 0 {
                    Capsule().fill(LinearGradient(colors: [Color(hex: 0x8C52FF), level >= gate ? Color(hex: 0x4FE0B0) : Color(hex: 0xB48CFF)],
                                                  startPoint: .leading, endPoint: .trailing))
                        .frame(width: g.size.width * CGFloat(level) / 100, height: 10)
                }
                RoundedRectangle(cornerRadius: 1).fill(Color(hex: 0xE7E4FA).opacity(0.8))
                    .frame(width: 2, height: 16).offset(x: g.size.width * CGFloat(gate) / 100 - 1)
            }
            .frame(height: 16)
        }
        .frame(height: 16)
    }
}

/// A chime on the left, then on the right, then on both.
private final class SpeakerTester: ObservableObject {
    @Published var side = 0
    @Published var error = ""
    private var player: AVAudioPlayer?
    private var timer: Timer?

    func play() {
        let frames = ct_test_chime(nil, 0)
        var pcm = [Int16](repeating: 0, count: frames * 2)
        _ = pcm.withUnsafeMutableBufferPointer { ct_test_chime($0.baseAddress, frames) }
        // A WAV in memory: 48 kHz, stereo, 16-bit
        var wav = Data()
        func u32(_ v: UInt32) { withUnsafeBytes(of: v.littleEndian) { wav.append(contentsOf: $0) } }
        func u16(_ v: UInt16) { withUnsafeBytes(of: v.littleEndian) { wav.append(contentsOf: $0) } }
        let bytes = UInt32(pcm.count * 2)
        wav.append(contentsOf: Array("RIFF".utf8)); u32(36 + bytes); wav.append(contentsOf: Array("WAVE".utf8))
        wav.append(contentsOf: Array("fmt ".utf8)); u32(16); u16(1); u16(2); u32(48000); u32(48000 * 4); u16(4); u16(16)
        wav.append(contentsOf: Array("data".utf8)); u32(bytes)
        pcm.withUnsafeBytes { wav.append(contentsOf: $0) }
        do {
            let session = AVAudioSession.sharedInstance()
            if session.category != .playAndRecord && session.category != .playback {
                try session.setCategory(.playback, mode: .default, options: [.mixWithOthers])
            }
            try session.setActive(true)
            SoundDevices.apply(session) // Settings › Devices: the chosen speakers
            let p = try AVAudioPlayer(data: wav)
            guard p.play() else { error = "they are in use or missing"; return }
            player = p
            error = ""
            side = 1
            let start = Date()
            timer = Timer.scheduledTimer(withTimeInterval: 0.04, repeats: true) { [weak self] t in
                guard let self else { t.invalidate(); return }
                let ms = Date().timeIntervalSince(start) * 1000
                if ms >= Double(CT_CHIME_MS) {
                    t.invalidate()
                    self.side = 0
                    self.player = nil
                } else {
                    self.side = ms < Double(CT_CHIME_RIGHT_MS) ? 1 : ms < Double(CT_CHIME_BOTH_MS) ? 2 : 3
                }
            }
        } catch let failure {
            error = failure.localizedDescription
            side = 0
        }
    }

    func stop() {
        timer?.invalidate()
        player?.stop()
        player = nil
        side = 0
    }
}

private struct SpeakerTest: View {
    let inGame: Bool
    @StateObject private var speaker = SpeakerTester()

    var body: some View {
        let sides = ["", "Playing on the left…", "Playing on the right…", "Playing on both…"]
        let text = inGame ? "While you play, the game and your friends are the test."
            : !speaker.error.isEmpty ? "The speakers could not be opened: \(speaker.error)"
            : speaker.side > 0 ? sides[speaker.side]
            : "A chime on the left, then on the right, then on both."
        PageOption(title: "Speaker test", text: text) {
            Button("Play") { speaker.play() }.buttonStyle(SmallButton(primary: false)).disabled(inGame || speaker.side > 0)
        }
        .onDisappear { speaker.stop() }
    }
}

/// Controllers › Teach a controller its buttons (in the Controllers group): the dialog is SessionViews.swift's.
struct TeachOption: View {
    let inGame: Bool
    var body: some View {
        PageOption(title: "Teach a controller its buttons",
                   text: inGame ? "Outside a session, under Settings → Controllers."
                       : "For a controller whose buttons mix up: you show it which button is which. Reset gives it back the buttons it came with.") {
            Flow(spacing: 6) {
                Button("Teach…") { TeachPad.shared.start(reset: false) }.buttonStyle(SmallButton(primary: false)).disabled(inGame)
                Button("Reset…") { TeachPad.shared.start(reset: true) }.buttonStyle(SmallButton(primary: false)).disabled(inGame)
            }
        }
    }
}

/// Controllers › Buttons: in the background, and by position.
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

/// Controllers › Touchpad from the D-pad, for controllers without one.
struct DpadTouchSection: View {
    @State private var on = PlaySettings.dpadTouch
    @State private var step = Double(PlaySettings.dpadStep)
    @State private var buttons = PlaySettings.dpadButtons
    @State private var changing = false

    var body: some View {
        MoreSection("Touchpad from the D-pad", note: "for controllers without one") {
            MoreSwitch(title: "Swipe with the D-pad", text: "Switch the D-pad to swiping on the touchpad.",
                       on: Binding(get: { on }, set: { on = $0; PlaySettings.dpadTouch = $0 }))
            VStack(alignment: .leading, spacing: 0) {
                PlaySlider(title: "Swipe step", text: "How far one press moves.", value: $step, range: 1...1079,
                           shown: "\(step.rounded() / 100) mm") { PlaySettings.dpadStep = Int($0.rounded()) }
                PageOption(title: "Switch between D-pad and touchpad", text: "Hold these together.") {
                    HStack(spacing: 8) {
                        Caps(choices: buttons)
                        Button(changing ? "Done" : "Change…") { changing.toggle() }.buttonStyle(SmallButton(primary: false))
                    }
                }
                if changing && on {
                    ButtonPickers(choices: buttons) { buttons = $0; PlaySettings.dpadButtons = $0 }
                }
            }
            .padding(.leading, 14)
            .opacity(on ? 1 : 0.5)
            .disabled(!on)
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

/// The buttons of a combination as key caps, "+" between them.
private struct Caps: View {
    let choices: [Int]
    var body: some View {
        let shown = choices.filter { (1...16).contains($0) }
        if shown.isEmpty {
            Text("No buttons").font(Ct.font(14)).foregroundColor(Ct.textDim)
        } else {
            HStack(spacing: 5) {
                ForEach(Array(shown.enumerated()), id: \.offset) { i, c in
                    if i > 0 { Text("+").font(Ct.font(12, .bold)).foregroundColor(Ct.textDim) }
                    Text(ButtonChoices.caps[c]).font(Ct.font(13, .bold)).foregroundColor(Ct.text)
                        .padding(.horizontal, 8).padding(.vertical, 3)
                        .background(RoundedRectangle(cornerRadius: 7).fill(Ct.raised))
                        .overlay(RoundedRectangle(cornerRadius: 7).stroke(Ct.lineStrong, lineWidth: 1))
                }
            }
        }
    }
}

/// Buttons: up to four, held together (the desktop's four dropdowns).
private struct ButtonPickers: View {
    let choices: [Int]
    let change: ([Int]) -> Void
    var body: some View {
        PageOption(title: "Buttons", text: "Up to four, held together.") {
            Flow(spacing: 6) {
                ForEach(0..<4, id: \.self) { i in
                    let now = i < choices.count ? choices[i] : 0
                    MorePick(ButtonChoices.names[now], ButtonChoices.names) { c in
                        var list = Array((choices + [0, 0, 0, 0]).prefix(4))
                        list[i] = c
                        change(list)
                    }
                }
            }
        }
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
