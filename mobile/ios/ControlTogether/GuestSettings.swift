// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// What Settings has for joining, as the desktop's settings pages for someone who joins (and the
// Android app's GuestSettings.kt): Voice & webcam (the voice chat with its microphone and speaker
// tests, the music, the webcam with a look at one's own picture, being left out of streams), when
// a session ends, the stream menu on the controller, the picture's quality and smoother motion,
// teaching a controller, the touchpad from the D-pad, and Keyboard & mouse. Each change is kept at
// once (AppSettings, the same keys and defaults as the Android app's) and, in a session, applied at
// once.

import AVFoundation
import CTCore
import SwiftUI
import UIKit

// MARK: - what is kept

extension AppSettings {
    private func flag(_ key: String, _ fallback: Bool) -> Bool { UserDefaults.standard.object(forKey: key) as? Bool ?? fallback }
    private func number(_ key: String, _ fallback: Int) -> Int { UserDefaults.standard.object(forKey: key) as? Int ?? fallback }
    private func text(_ key: String, _ fallback: String) -> String { UserDefaults.standard.string(forKey: key) ?? fallback }
    private func put(_ value: Any, _ key: String) { UserDefaults.standard.set(value, forKey: key) }

    /// Join "With my controller only": no picture or sound here (one sits in front of the same TV).
    var controllerOnly: Bool { get { flag("controller_only", false) } set { put(newValue, "controller_only") } }
    /// Take part in the voice chat at a session's start, and with the microphone muted.
    var voiceOn: Bool { get { flag("voice_on", true) } set { put(newValue, "voice_on") } }
    var voiceStartMuted: Bool { get { flag("voice_start_muted", false) } set { put(newValue, "voice_start_muted") } }
    /// Lower the music while someone talks; the room's music off for us.
    var musicDuck: Bool { get { flag("music_duck", true) } set { put(newValue, "music_duck") } }
    var musicMuted: Bool { get { flag("music_muted", false) } set { put(newValue, "music_muted") } }
    /// The webcam: "front" or "back", its picture size (0 Small, 1 Medium, 2 Large), on when a session starts.
    var camFacing: String { get { text("cam_facing", "front") == "back" ? "back" : "front" } set { put(newValue, "cam_facing") } }
    var camSize: Int { get { min(2, max(0, number("cam_size", 1))) } set { put(min(2, max(0, newValue)), "cam_size") } }
    var camOnStart: Bool { get { flag("cam_on_start", false) } set { put(newValue, "cam_on_start") } }
    /// Show the other players' webcams; leave me out of their streams.
    var showCams: Bool { get { flag("show_cams", true) } set { put(newValue, "show_cams") } }
    var noStreams: Bool { get { flag("no_streams", false) } set { put(newValue, "no_streams") } }
    /// Closing the stream: 2 Ask me, 1 Rest mode, 0 Leave it on.
    var closeAction: Int { get { min(2, max(0, number("close_action", 2))) } set { put(min(2, max(0, newValue)), "close_action") } }
    /// Reconnect by itself.
    var rejoin: Bool { get { flag("rejoin", true) } set { put(newValue, "rejoin") } }
    /// The stream menu on the controller, and its buttons (the desktop's numbering, up to four, 0 none).
    var menuOn: Bool { get { flag("menu_on", true) } set { put(newValue, "menu_on") } }
    var menuButtons: [Int] {
        get { PadButtons.list(text("menu_buttons", "9,10,11,12")) }
        set { put(newValue.map(String.init).joined(separator: ","), "menu_buttons") }
    }
    /// Buttons by position (Pads reads it as it maps a controller).
    var buttonsByPosition: Bool { get { flag("buttons_by_position", false) } set { put(newValue, "buttons_by_position") } }
    /// Touchpad from the D-pad: on, how far one press moves (1...1079), the buttons that switch.
    var dpadTouch: Bool { get { flag("dpad_touch", false) } set { put(newValue, "dpad_touch") } }
    var dpadTouchStep: Int { get { min(1079, max(1, number("dpad_touch_step", 30))) } set { put(min(1079, max(1, newValue)), "dpad_touch_step") } }
    var dpadTouchButtons: [Int] {
        get { PadButtons.list(text("dpad_touch_buttons", "9,10,7")) }
        set { put(newValue.map(String.init).joined(separator: ","), "dpad_touch_buttons") }
    }
    /// The picture on the screen: "fit", "zoom" or "stretch", the zoom (-1...4, -1 "No black bars").
    var pictureFit: String {
        get { let f = text("picture_fit", "fit"); return ["fit", "zoom", "stretch"].contains(f) ? f : "fit" }
        set { put(newValue, "picture_fit") }
    }
    var pictureZoom: Double {
        get { min(4, max(-1, UserDefaults.standard.object(forKey: "picture_zoom") as? Double ?? 0)) }
        set { put(min(4, max(-1, newValue)), "picture_zoom") }
    }
    /// Quality preset: 0 Default, 1 High quality, 2 HQ + spatial; Smoother motion: 0 Off, 1 Blend pictures.
    var videoQuality: Int { get { min(2, max(0, number("video_quality", 0))) } set { put(min(2, max(0, newValue)), "video_quality") } }
    var smoothMotion: Int { get { min(1, max(0, number("smooth_motion", 0))) } set { put(min(1, max(0, newValue)), "smooth_motion") } }
    /// Blend with (under Blend pictures): 0 Oversample, 1 Hermite, 2 Linear, 3 Cubic, as the desktop's frame mixers.
    var blendWith: Int { get { min(3, max(0, number("blend_with", 0))) } set { put(min(3, max(0, newValue)), "blend_with") } }
    /// Keyboard & mouse: the keys page's last {type:'keys'} message, as it came ("" nothing set yet).
    var keysJson: String { get { text("keys_json", "") } set { put(newValue, "keys_json") } }
    /// Just talk: the lobby (true) or the plain view.
    var lobby: Bool { get { flag("lobby", true) } set { put(newValue, "lobby") } }
}

/// A controller's buttons in the desktop's numbering, as its lists have them (menu_buttons, dpad_touch_buttons).
enum PadButtons {
    static let names = ["None", "Cross", "Circle", "Square", "Triangle", "D-pad left", "D-pad right", "D-pad up", "D-pad down",
                        "L1", "R1", "L3", "R3", "Options", "Create", "Touchpad", "PS"]
    /// The same as key caps.
    static let caps = ["", "✕", "○", "□", "△", "D-pad left", "D-pad right", "D-pad up", "D-pad down",
                       "L1", "R1", "L3", "R3", "Options", "Create", "Touchpad", "PS"]

    /// Buttons in the desktop's numbering as CT_BUTTON_* bits held together.
    static func bits(_ list: [Int]) -> UInt32 { list.reduce(0) { $0 | ct_button_from_index(Int32($1)) } }

    /// "9,10,11,12" as four places (0 none).
    static func list(_ text: String) -> [Int] {
        let numbers = text.split(separator: ",").map { min(16, max(0, Int($0.trimmingCharacters(in: .whitespaces)) ?? 0)) }
        return Array((numbers + [0, 0, 0, 0]).prefix(4))
    }
}

// MARK: - Picture (in Settings' Picture group)

/// Quality preset and Smoother motion (with Blend with under it), as the desktop's Picture settings (the stream menu has the first two too).
struct GuestPictureOptions: View {
    @EnvironmentObject var model: AppModel
    @State private var quality = 0
    @State private var smooth = 0
    @State private var blend = 0

    var body: some View {
        VStack(alignment: .leading, spacing: 0) {
            GOption("Quality preset", "Upscaling and filters. Also in the stream menu.") {
                Flow(spacing: 6) {
                    ForEach([(0, "Default"), (1, "High quality"), (2, "HQ + spatial")], id: \.0) { q, label in
                        Button(label) { quality = q; model.settings.videoQuality = q }.buttonStyle(SmallButton(primary: quality == q))
                    }
                }
            }
            GOption("Smoother motion", smooth == 1 ? "Blends neighbouring pictures: softer motion, almost no delay." : "Every picture as it comes.") {
                Flow(spacing: 6) {
                    ForEach([(0, "Off"), (1, "Blend pictures")], id: \.0) { s, label in
                        Button(label) { smooth = s; model.settings.smoothMotion = s }.buttonStyle(SmallButton(primary: smooth == s))
                    }
                }
            }
            if smooth == 1 {
                // A row under Smoother motion, as the desktop's (no explaining line there either)
                GOption("Blend with", "") {
                    Flow(spacing: 6) {
                        ForEach([(0, "Oversample"), (1, "Hermite"), (2, "Linear"), (3, "Cubic")], id: \.0) { b, label in
                            Button(label) { blend = b; model.settings.blendWith = b }.buttonStyle(SmallButton(primary: blend == b))
                        }
                    }
                }
                .padding(.leading, 16)
            }
        }
        .onAppear {
            quality = model.settings.videoQuality
            smooth = model.settings.smoothMotion
            blend = model.settings.blendWith
        }
    }
}

// MARK: - Controllers (in Settings' Controllers group, and the groups after it)

/// Teaching a controller its buttons, and buttons by position.
struct GuestControllerOptions: View {
    @EnvironmentObject var model: AppModel
    @ObservedObject var pads: Pads
    @State private var byPosition = false

    var body: some View {
        let inGame = model.session != nil || model.consoleSession != nil
        let canTeach = !inGame && pads.canTeach
        VStack(alignment: .leading, spacing: 0) {
            GOption("Teach a controller its buttons",
                    inGame ? "Outside a session, under Settings → Controllers."
                        : "For a controller whose buttons mix up: you show it which button is which. Reset gives it back the buttons it came with.",
                    enabled: canTeach) {
                Flow(spacing: 6) {
                    Button("Teach…") { model.teachOpen = true }.buttonStyle(SmallButton(primary: false))
                    Button("Reset…") { model.teachReset = true }.buttonStyle(SmallButton(primary: false))
                }
            }
            GOption("Buttons by position", "By where they sit, not their label: for Nintendo-style layouts.") {
                GSwitch(byPosition) { byPosition = $0; model.settings.buttonsByPosition = $0; model.applyGuestSettings() }
            }
        }
        .onAppear { byPosition = model.settings.buttonsByPosition }
    }
}

/// Touchpad from the D-pad, and Keyboard & mouse: after the Controllers group.
struct GuestControllerGroups: View {
    @EnvironmentObject var model: AppModel
    @State private var on = false
    @State private var step = 30.0

    var body: some View {
        VStack(alignment: .leading, spacing: 14) {
            GGroup("Touchpad from the D-pad", note: "for controllers without one") {
                GOption("Swipe with the D-pad", "Switch the D-pad to swiping on the touchpad.") {
                    GSwitch(on) { on = $0; model.settings.dpadTouch = $0; model.applyGuestSettings() }
                }
                GOption("Swipe step", "How far one press moves.", enabled: on) {
                    HStack(spacing: 10) {
                        Slider(value: $step, in: 1...1079, step: 1) { editing in if !editing { model.applyGuestSettings() } }
                            .tint(Ct.buttonFrom)
                            .onChange(of: step) { model.settings.dpadTouchStep = Int($0.rounded()) }
                        Text(Self.millimetres(Int(step.rounded()))).font(Ct.font(14, .bold)).foregroundColor(Ct.headingSoft)
                            .frame(width: 80, alignment: .trailing)
                    }
                }
                ButtonsHeld(title: "Switch between D-pad and touchpad", text: "Hold these together.", enabled: on,
                            buttons: model.settings.dpadTouchButtons) { model.settings.dpadTouchButtons = $0; model.applyGuestSettings() }
            }
            GGroup("Keyboard & mouse") {
                GOption("Keyboard & mouse",
                        "Play with the keyboard as a controller, and with the mouse too: walk with the keys and aim with the mouse, as in a game on a computer.") {
                    Button("Open…") { model.openKeys() }.buttonStyle(SmallButton(primary: false))
                }
            }
        }
        .onAppear {
            on = model.settings.dpadTouch
            step = Double(model.settings.dpadTouchStep)
        }
    }

    /// The swipe step as the desktop shows it: hundredths, "0.3 mm".
    static func millimetres(_ step: Int) -> String {
        var s = String(format: "%.2f", Double(step) / 100)
        while s.hasSuffix("0") { s.removeLast() }
        if s.hasSuffix(".") { s.removeLast() }
        return s + " mm"
    }
}

// MARK: - Voice & webcam, leaving, the stream menu

/**
 Voice & webcam as the desktop's settings page of that name (Voice chat, Music, Webcam, When others
 go live), When a session ends, and While streaming. The tests (microphone, speakers, one's webcam)
 only outside a session: in one, the stream menu shows them.
 */
struct GuestSettingsGroups: View {
    @EnvironmentObject var model: AppModel
    @State private var voice = true
    @State private var startMuted = false
    @State private var duck = true
    @State private var noStreams = false
    @State private var close = 2
    @State private var rejoin = true
    @State private var menuOn = true

    var body: some View {
        // In a session (or while this device's sound is busy with one's own): the tests wait
        let inGame = model.session != nil || model.consoleSession != nil || model.deviceShare.host != nil
        VStack(alignment: .leading, spacing: 14) {
            GGroup("Voice chat") {
                GOption("Take part in the voice chat", "The app asks for your microphone when you join.") {
                    GSwitch(voice) { voice = $0; model.settings.voiceOn = $0 }
                }
                GOption("Start with my microphone muted", "While you play, the stream menu mutes and unmutes you.", enabled: voice) {
                    GSwitch(startMuted) { startMuted = $0; model.settings.voiceStartMuted = $0 }
                }
                MicTestRow(inGame: inGame)
                SpeakerTestRow(inGame: inGame)
                GNote("Use headphones. If a friend hears themselves, their voice is coming out of your speakers into your microphone.")
            }
            GGroup("Music") {
                GOption("Lower the music while someone talks", "So you always hear your friends.") {
                    GSwitch(duck) { duck = $0; model.settings.musicDuck = $0; model.applyGuestSettings() }
                }
            }
            GGroup("Webcam") { WebcamOptions(inGame: inGame) }
            GGroup("When others go live") {
                GOption("Leave me out of their streams",
                        "Your voice, webcam and name stay out of what the other players stream. Players with an older version of the app do not know this yet.") {
                    GSwitch(noStreams) { noStreams = $0; model.settings.noStreams = $0; model.applyGuestSettings() }
                }
            }
            GGroup("When a session ends") {
                GOption("Closing the stream",
                        "What happens to the console when you leave. It is your friend's: you are only asked where the host lets guests decide that.") {
                    Flow(spacing: 6) {
                        ForEach([(2, "Ask me"), (1, "Rest mode"), (0, "Leave it on")], id: \.0) { a, label in
                            Button(label) { close = a; model.settings.closeAction = a }.buttonStyle(SmallButton(primary: close == a))
                        }
                    }
                }
                GOption("Reconnect by itself", "Gets a lost connection back without asking: as a guest, to the host.") {
                    GSwitch(rejoin) { rejoin = $0; model.settings.rejoin = $0; model.applyGuestSettings() }
                }
            }
            GGroup("While streaming") {
                GOption("Stream menu on the controller", "Hold these buttons together. On the keyboard it is always ⌘O.") {
                    GSwitch(menuOn) { menuOn = $0; model.settings.menuOn = $0; model.applyGuestSettings() }
                }
                ButtonsHeld(title: "", text: "", enabled: menuOn, buttons: model.settings.menuButtons) {
                    model.settings.menuButtons = $0
                    model.applyGuestSettings()
                }
            }
        }
        .onAppear {
            let s = model.settings
            voice = s.voiceOn
            startMuted = s.voiceStartMuted
            duck = s.musicDuck
            noStreams = s.noStreams
            close = s.closeAction
            rejoin = s.rejoin
            menuOn = s.menuOn
        }
    }
}

// MARK: - the tests

/**
 Microphone test: how loud the microphone hears one, with the mark from which friends hear one.
 Nothing is sent; it stops after two minutes, or when the page goes.
 */
private struct MicTestRow: View {
    let inGame: Bool
    @StateObject private var test = MicTest()
    private let gate = Int(ct_voice_gate())

    var body: some View {
        GOption("Microphone test", text, enabled: !inGame) {
            HStack(spacing: 12) {
                Button(test.testing ? "Stop" : "Test") { if test.testing { test.stop() } else { test.start() } }
                    .buttonStyle(SmallButton(primary: false))
                if test.testing {
                    // The level, and the mark from which the others hear you
                    GeometryReader { geo in
                        ZStack(alignment: .leading) {
                            Capsule().fill(Ct.raised)
                            Capsule().fill(test.level >= gate ? Ct.good : Ct.buttonFrom)
                                .frame(width: geo.size.width * CGFloat(min(100, max(0, test.level))) / 100)
                            Rectangle().fill(Color.white).frame(width: 2)
                                .offset(x: geo.size.width * CGFloat(min(100, max(1, gate))) / 100 - 2)
                        }
                    }
                    .frame(height: 10)
                    .clipShape(Capsule())
                }
            }
        }
        .onDisappear { test.stop() }
        .onChange(of: inGame) { if $0 { test.stop() } }
    }

    private var text: String {
        if inGame { return "While you play, the stream menu shows how loud you are." }
        if !test.error.isEmpty { return "The microphone could not be opened: \(test.error)" }
        if test.testing {
            return test.level >= gate ? "Your friends hear this. Talk as you would while playing." : "Talk: from the mark on, your friends hear you."
        }
        return "See how loud your microphone hears you. Nothing is sent."
    }
}

/// The microphone as the voice chat opens it, only to show its level (ct_voice_level).
final class MicTest: ObservableObject {
    @Published private(set) var testing = false
    @Published private(set) var level = 0
    @Published private(set) var error = ""
    private var engine: AVAudioEngine?
    private var timer: Timer?
    /// Each test its own number: one that ended late says nothing about the next.
    private var gen = 0
    // The tap's thread's: the loudest since the meter was last shown
    private var loudest: Int32 = 0
    private var shownAt = 0.0

    private struct Failure: LocalizedError {
        let errorDescription: String?
    }

    func start() {
        guard !testing else { return }
        error = ""
        let audio = AVAudioSession.sharedInstance()
        switch audio.recordPermission {
        case .granted:
            open()
        case .denied:
            error = "iOS did not allow it."
        default:
            audio.requestRecordPermission { ok in
                DispatchQueue.main.async { if ok { self.open() } else { self.error = "iOS did not allow it." } }
            }
        }
    }

    private func open() {
        guard !testing else { return }
        gen += 1
        let mine = gen
        do {
            let audio = AVAudioSession.sharedInstance()
            try audio.setCategory(.playAndRecord, mode: .default, options: [.defaultToSpeaker, .allowBluetooth, .mixWithOthers])
            try audio.setActive(true)
            let e = AVAudioEngine()
            let input = e.inputNode
            let format = input.outputFormat(forBus: 0)
            guard format.sampleRate > 0, format.channelCount > 0 else { throw Failure(errorDescription: "iOS found no microphone.") }
            loudest = 0
            shownAt = 0
            input.installTap(onBus: 0, bufferSize: 1024, format: format) { [weak self] buffer, _ in
                guard let self, let data = buffer.floatChannelData else { return }
                let n = Int(buffer.frameLength)
                var mono = [Int16](repeating: 0, count: n)
                for i in 0..<n { mono[i] = Int16(max(-32768, min(32767, data[0][i] * 32767))) }
                let l = mono.withUnsafeBufferPointer { ct_voice_level($0.baseAddress, n) }
                self.loudest = max(self.loudest, l)
                // About twenty times a second is enough for the meter
                let now = ProcessInfo.processInfo.systemUptime
                if now - self.shownAt >= 0.05 {
                    let shown = Int(self.loudest)
                    self.shownAt = now
                    self.loudest = 0
                    DispatchQueue.main.async { if self.gen == mine && self.testing { self.level = shown } }
                }
            }
            try e.start()
            engine = e
            level = 0
            testing = true
            timer = Timer.scheduledTimer(withTimeInterval: 120, repeats: false) { [weak self] _ in self?.stop() }
        } catch {
            self.error = error.localizedDescription
            stop()
        }
    }

    func stop() {
        gen += 1
        timer?.invalidate()
        timer = nil
        let was = engine != nil
        if let e = engine {
            e.inputNode.removeTap(onBus: 0)
            e.stop()
        }
        engine = nil
        testing = false
        level = 0
        if was { try? AVAudioSession.sharedInstance().setActive(false, options: .notifyOthersOnDeactivation) }
    }

    deinit {
        timer?.invalidate()
        engine?.inputNode.removeTap(onBus: 0)
        engine?.stop()
    }
}

/// Speaker test: a chime on the left, then on the right, then on both.
private struct SpeakerTestRow: View {
    let inGame: Bool
    @State private var since: Date?
    @State private var step = 0
    @State private var error = ""
    @State private var sound: CtSound?

    var body: some View {
        GOption("Speaker test", text, enabled: !inGame) {
            Button("Play") { play() }.buttonStyle(SmallButton(primary: false)).disabled(since != nil)
        }
        .task(id: since) {
            guard let since else { return }
            var steps = [Int32](repeating: 0, count: 4)
            ct_sound_speaker_steps(&steps)
            while !Task.isCancelled {
                let t = Int32(Date().timeIntervalSince(since) * 1000)
                step = t >= steps[2] ? 2 : t >= steps[1] ? 1 : 0
                if t >= steps[3] { break }
                try? await Task.sleep(nanoseconds: 50_000_000)
            }
        }
        .onDisappear { sound?.stop() }
    }

    private var text: String {
        if inGame { return "While you play, the game and your friends are the test." }
        if !error.isEmpty { return "The speakers could not be opened: \(error)" }
        if since != nil { return ["Playing on the left…", "Playing on the right…", "Playing on both…"][min(2, max(0, step))] }
        return "A chime on the left, then on the right, then on both."
    }

    private func play() {
        error = ""
        step = 0
        let s = CtSound(Int32(CT_SOUND_SPEAKER_TEST))
        sound = s
        since = Date()
        s.play { ok in
            guard sound === s else { return }
            sound = nil
            since = nil
            if !ok { error = "iOS did not play it." }
        }
    }
}

/// The webcam: which camera, how large its picture, one's own picture before playing, and the others'.
private struct WebcamOptions: View {
    @EnvironmentObject var model: AppModel
    let inGame: Bool
    @State private var facing = "front"
    @State private var size = 1
    @State private var camOn = false
    @State private var showCams = true
    @State private var preview: Webcam?
    @State private var picture: UIImage?

    private static let sizes = ["320 × 180, about 0.4 Mbit/s", "480 × 270, about 1 Mbit/s", "640 × 360, about 2.5 Mbit/s"]

    var body: some View {
        VStack(alignment: .leading, spacing: 0) {
            GOption("Camera", "") {
                Flow(spacing: 6) {
                    ForEach([("front", "Front"), ("back", "Back")], id: \.0) { f, label in
                        Button(label) {
                            facing = f
                            model.settings.camFacing = f
                            model.applyGuestSettings()
                            if preview != nil { startPreview() }
                        }
                        .buttonStyle(SmallButton(primary: facing == f))
                    }
                }
            }
            GOption("Picture size", Self.sizes[min(2, max(0, size))]) {
                Flow(spacing: 6) {
                    ForEach([(0, "Small"), (1, "Medium"), (2, "Large")], id: \.0) { s, label in
                        Button(label) {
                            size = s
                            model.settings.camSize = s
                            model.applyGuestSettings()
                            if preview != nil { startPreview() }
                        }
                        .buttonStyle(SmallButton(primary: size == s))
                    }
                }
            }
            GOption("Your picture",
                    inGame ? "While you play, the stream menu shows it."
                        : preview != nil ? "As your friends see it, at the size chosen above." : "See your webcam before you play. Nothing is sent.",
                    enabled: !inGame && Webcam.available) {
                Button(preview != nil ? "Hide" : "Show") { if preview != nil { stopPreview() } else { startPreview() } }
                    .buttonStyle(SmallButton(primary: false))
            }
            if preview != nil {
                // Rounded like the webcam tiles in a session; mirrored as in a mirror for the front camera
                ZStack {
                    RoundedRectangle(cornerRadius: 12).fill(Ct.field)
                    if let picture {
                        Image(uiImage: picture).resizable().scaledToFit()
                            .scaleEffect(x: facing != "back" ? -1 : 1, y: 1)
                    } else {
                        Text("Starting the camera…").font(Ct.font(12)).foregroundColor(Ct.textDim)
                    }
                }
                .aspectRatio(16 / 9, contentMode: .fit)
                .frame(maxWidth: 360)
                .clipShape(RoundedRectangle(cornerRadius: 12))
                .overlay(RoundedRectangle(cornerRadius: 12).stroke(Ct.lineStrong, lineWidth: 1))
                .padding(.top, 4).padding(.bottom, 6)
            }
            GOption("On when a session starts", "While you play, the stream menu switches it on and off.") {
                GSwitch(camOn) { camOn = $0; model.settings.camOnStart = $0 }
            }
            GOption("Show the other players' webcams", "") {
                GSwitch(showCams) { showCams = $0; model.settings.showCams = $0; model.applyGuestSettings() }
            }
        }
        .onAppear {
            let s = model.settings
            facing = s.camFacing
            size = s.camSize
            camOn = s.camOnStart
            showCams = s.showCams
        }
        .onDisappear { stopPreview() }
        .onChange(of: inGame) { if $0 { stopPreview() } }
    }

    /// As the others would get it: the size chosen above, the camera chosen; nothing is sent.
    private func startPreview() {
        preview?.stop()
        picture = nil
        let w = Webcam(facing: facing, size: size)
        w.onFrame = { jpeg in
            let image = UIImage(data: jpeg)
            DispatchQueue.main.async { if preview === w { picture = image } }
        }
        w.onDenied = { DispatchQueue.main.async { if preview === w { stopPreview() } } }
        preview = w
        w.start()
    }

    private func stopPreview() {
        preview?.stop()
        preview = nil
        picture = nil
    }
}

// MARK: - buttons held together

/**
 Buttons held together (the stream menu's, the D-pad's switch): their caps joined by "+", and
 Change… for four lists of buttons, as the desktop's rows. `title` empty: the caps under the row before.
 */
private struct ButtonsHeld: View {
    let title: String
    let text: String
    let enabled: Bool
    let onButtons: ([Int]) -> Void
    @State private var chosen: [Int]
    @State private var changing = false

    init(title: String, text: String, enabled: Bool, buttons: [Int], onButtons: @escaping ([Int]) -> Void) {
        self.title = title
        self.text = text
        self.enabled = enabled
        self.onButtons = onButtons
        _chosen = State(initialValue: Array((buttons + [0, 0, 0, 0]).prefix(4)))
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 0) {
            if title.isEmpty {
                row.padding(.top, 2).padding(.bottom, 6).opacity(enabled ? 1 : 0.5)
            } else {
                GOption(title, text, enabled: enabled) { row }
            }
            if changing && enabled {
                GOption("Buttons", "Up to four, held together.") {
                    Flow(spacing: 8) {
                        ForEach(0..<4, id: \.self) { i in
                            ButtonPicker(value: chosen[i]) { pick in
                                chosen[i] = pick
                                onButtons(chosen)
                            }
                        }
                    }
                }
            }
        }
    }

    private var row: some View {
        let caps = chosen.filter { (1...16).contains($0) }
        return HStack(spacing: 10) {
            HStack(spacing: 5) {
                ForEach(Array(caps.enumerated()), id: \.offset) { i, b in
                    if i > 0 { Text("+").font(Ct.font(12)).foregroundColor(Ct.textSoft) }
                    Keycap(text: PadButtons.caps[b])
                }
                if caps.isEmpty { Text("No buttons").font(Ct.font(14)).foregroundColor(Ct.textDim) }
            }
            Button(changing ? "Done" : "Change…") { changing.toggle() }
                .buttonStyle(SmallButton(primary: false)).disabled(!enabled)
        }
    }
}

/// One of the desktop's button lists (None, Cross … PS).
private struct ButtonPicker: View {
    let value: Int
    let onPick: (Int) -> Void

    var body: some View {
        Menu {
            ForEach(PadButtons.names.indices, id: \.self) { i in
                Button { onPick(i) } label: {
                    if i == value { Label(PadButtons.names[i], systemImage: "checkmark") } else { Text(PadButtons.names[i]) }
                }
            }
        } label: {
            Text((PadButtons.names.indices.contains(value) ? PadButtons.names[value] : "None") + "  ▾")
                .font(Ct.font(14, .bold)).foregroundColor(.white)
                .padding(.horizontal, 14).padding(.vertical, 8)
                .background(Capsule().fill(Ct.cardHigh))
                .overlay(Capsule().stroke(Ct.lineStrong, lineWidth: 1))
        }
    }
}

/// A button's cap, as the desktop's Keycap.
private struct Keycap: View {
    let text: String
    var body: some View {
        Text(text).font(Ct.font(12, .bold)).foregroundColor(Ct.text).lineLimit(1)
            .padding(.horizontal, 8).padding(.vertical, 3)
            .background(RoundedRectangle(cornerRadius: 7).fill(Ct.raised))
            .overlay(RoundedRectangle(cornerRadius: 7).stroke(Ct.lineStrong, lineWidth: 1))
    }
}

// MARK: - the look of Settings (its own helpers, under other names)

/// A group of Settings: its title (and a note beside it), and its card.
private struct GGroup<Content: View>: View {
    let title: String
    let note: String
    let content: Content

    init(_ title: String, note: String = "", @ViewBuilder content: () -> Content) {
        self.title = title
        self.note = note
        self.content = content()
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 0) {
            HStack(alignment: .firstTextBaseline, spacing: 8) {
                Text(title.uppercased()).font(Ct.font(12, .bold)).foregroundColor(Ct.heading)
                if !note.isEmpty { Text(note).font(Ct.font(12)).foregroundColor(Ct.textDim) }
            }
            .padding(.top, 8).padding(.bottom, 10)
            CtCard { content }
        }
    }
}

/// One option: a clear title, a line that explains it, and its control.
private struct GOption<Control: View>: View {
    let title: String
    let text: String
    let enabled: Bool
    let control: Control

    init(_ title: String, _ text: String, enabled: Bool = true, @ViewBuilder control: () -> Control) {
        self.title = title
        self.text = text
        self.enabled = enabled
        self.control = control()
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 2) {
            Text(title).font(Ct.font(15, .semibold)).foregroundColor(Ct.text)
            if !text.isEmpty {
                Text(text).font(Ct.font(12)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true)
            }
            control.padding(.top, 8)
        }
        .padding(.vertical, 6)
        .opacity(enabled ? 1 : 0.5)
        .disabled(!enabled)
    }
}

/// A switch of the settings, kept as it changes.
private struct GSwitch: View {
    let on: Bool
    let set: (Bool) -> Void

    init(_ on: Bool, set: @escaping (Bool) -> Void) {
        self.on = on
        self.set = set
    }

    var body: some View {
        Toggle("", isOn: Binding(get: { on }, set: set)).labelsHidden().tint(Ct.buttonFrom)
    }
}

private struct GNote: View {
    let text: String
    init(_ text: String) { self.text = text }
    var body: some View {
        Text(text).font(Ct.font(12)).foregroundColor(Ct.headingSoft).fixedSize(horizontal: false, vertical: true).padding(.top, 8)
    }
}
