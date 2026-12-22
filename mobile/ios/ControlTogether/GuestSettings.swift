// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// What Settings has for joining, as the desktop's settings pages for someone who joins (and the
// Android app's GuestSettings.kt): Voice & webcam (the voice chat with its microphone and speaker
// tests, the music, the webcam with a look at one's own picture, being left out of streams), the
// picture's quality and smoother motion, teaching a controller, the touchpad from the D-pad, and
// Keyboard & mouse. Each change is kept at once (AppSettings here, PlaySettings for the session
// settings, the same keys and defaults as the Android app's) and, in a session, applied at once.
// When a session ends, While streaming and Buttons are SettingsSession.swift's.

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
    /// The others' controller presses heard while a session shows everybody's controller (web/js/presssounds.js in the
    /// display), and how loud, 0...100: on and quiet unless changed, as the desktop's.
    var pressSounds: Bool { get { flag("press_sounds", true) } set { put(newValue, "press_sounds") } }
    var pressVolume: Int { get { max(0, min(100, number("press_volume", 50))) } set { put(max(0, min(100, newValue)), "press_volume") } }
    /// The webcam: "front" or "back", its picture size (0 Small, 1 Medium, 2 Large), on when a session starts.
    var camFacing: String { get { text("cam_facing", "front") == "back" ? "back" : "front" } set { put(newValue, "cam_facing") } }
    var camSize: Int { get { min(2, max(0, number("cam_size", 1))) } set { put(min(2, max(0, newValue)), "cam_size") } }
    var camOnStart: Bool { get { flag("cam_on_start", false) } set { put(newValue, "cam_on_start") } }
    /// Show the other players' webcams; leave me out of their streams.
    var showCams: Bool { get { flag("show_cams", true) } set { put(newValue, "show_cams") } }
    var noStreams: Bool { get { flag("no_streams", false) } set { put(newValue, "no_streams") } }
    /// The picture on the screen: "fit", "zoom" or "stretch", the zoom (-1...4, -1 "No black bars").
    var pictureFit: String {
        get { let f = text("picture_fit", "fit"); return ["fit", "zoom", "stretch"].contains(f) ? f : "fit" }
        set { put(newValue, "picture_fit") }
    }
    var pictureZoom: Double {
        get { min(4, max(-1, UserDefaults.standard.object(forKey: "picture_zoom") as? Double ?? 0)) }
        set { put(min(4, max(-1, newValue)), "picture_zoom") }
    }
    /// Keyboard & mouse: the keys page's last {type:'keys'} message, as it came ("" nothing set yet).
    var keysJson: String { get { text("keys_json", "") } set { put(newValue, "keys_json") } }
    /// Just talk: the lobby (true) or the plain view.
    var lobby: Bool { get { flag("lobby", true) } set { put(newValue, "lobby") } }
    /// Emotes: the pack the controller's wheel and the picker send from (their last), the wheel on or off.
    var emotePack: String { get { text("emote_pack", "free") } set { put(newValue, "emote_pack") } }
    var emoteWheel: Bool { get { flag("emote_wheel", true) } set { put(newValue, "emote_wheel") } }
}

/// A controller's buttons in the desktop's numbering, as its lists have them (play_menu_buttons, play_dpad_buttons).
enum PadButtons {
    static let names = ["None", "Cross", "Circle", "Square", "Triangle", "D-pad left", "D-pad right", "D-pad up", "D-pad down",
                        "L1", "R1", "L3", "R3", "Options", "Create", "Touchpad", "PS"]
    /// The same as key caps, as the desktop's.
    static let caps = ["", "✕", "○", "□", "△", "←", "→", "↑", "↓",
                       "L1", "R1", "L3", "R3", "Options", "Create", "Touchpad", "PS"]

    /// Buttons in the desktop's numbering as CT_BUTTON_* bits held together.
    static func bits(_ list: [Int]) -> UInt32 { list.reduce(0) { $0 | ct_button_from_index(Int32($1)) } }

    /// "9,10,11,12" as four places (0 none).
    static func list(_ text: String) -> [Int] {
        let numbers = text.split(separator: ",").map { min(16, max(0, Int($0.trimmingCharacters(in: .whitespaces)) ?? 0)) }
        return Array((numbers + [0, 0, 0, 0]).prefix(4))
    }
}

// MARK: - Controllers (Settings › Controllers and Keyboard & mouse)

/// Controllers › Connected now: teaching a controller its buttons (Teach.swift).
struct GuestControllerOptions: View {
    @EnvironmentObject var model: AppModel
    @ObservedObject var pads: Pads

    var body: some View {
        let inGame = model.session != nil || model.consoleSession != nil
        SRow("Teach a controller its buttons",
             inGame ? "Outside a session, under Settings › Controllers."
                 : "For a controller whose buttons mix up: you show it which button is which. Reset gives it back the buttons it came with.",
             keywords: "teach map remap buttons mixed up wrong layout reset", enabled: !inGame && pads.canTeach) {
            SButton("Teach…") { model.teachOpen = true }
            SButton("Reset…") { model.teachReset = true }
        }
    }
}

/// Controllers › Touchpad from the D-pad (App.swift's padfx), for controllers without one.
struct TouchpadGroup: View {
    @State private var on = false
    @State private var step = 30.0

    var body: some View {
        SGroup("Touchpad from the D-pad", note: "for controllers without one") {
            SToggle("Swipe with the D-pad", "Switch the D-pad to swiping on the touchpad.", on: on, keywords: "touchpad swipe dpad xbox") {
                on = $0
                PlaySettings.dpadTouch = $0
            }
            SSlider("Swipe step", "How far one press moves.", value: step, range: 1...1079, step: 1, shown: Self.millimetres(Int(step.rounded())),
                    enabled: on, keywords: "touchpad swipe distance", valueWidth: 72, done: { PlaySettings.dpadStep = Int(step.rounded()) }) { step = $0 }
            ButtonsHeld(title: "Switch between D-pad and touchpad", text: "Hold these together.", enabled: on,
                        buttons: PlaySettings.dpadButtons) { PlaySettings.dpadButtons = $0 }
        }
        .onAppear {
            on = PlaySettings.dpadTouch
            step = Double(PlaySettings.dpadStep)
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

/// Keyboard & mouse: its page (web/keys.html) with each button's key, walking and aiming with the mouse.
struct KeysGroup: View {
    @EnvironmentObject var model: AppModel
    var body: some View {
        SGroup("Keys and mouse") {
            SRow("Keyboard & mouse",
                 "Each button's key, walking with the keys and aiming with the mouse, the mouse as the touchpad: on a page of their own, as the desktop's.",
                 keywords: "keyboard mouse keys bindings wasd aim sensitivity") {
                SButton("Open…", icon: "keyboard") { model.openKeys() }
            }
        }
    }
}

// MARK: - Voice & webcam

/**
 Voice & webcam as the desktop's settings page of that name (Voice chat, Music, Chat, Webcam, When others
 go live). The tests (microphone, speakers, one's webcam) only outside a session: in one, the stream menu
 shows them.
 */
struct GuestSettingsGroups: View {
    @EnvironmentObject var model: AppModel
    @State private var voice = true
    @State private var startMuted = false
    @State private var voices = 100.0
    @State private var music = 80.0
    @State private var duck = true
    @State private var previews = true
    @State private var noStreams = false

    var body: some View {
        // In a session (or while this device's sound is busy with one's own): the tests wait
        let inGame = model.session != nil || model.consoleSession != nil || model.deviceShare.host != nil
        SGroup("Voice chat") {
            SToggle("Take part in the voice chat", "The app asks for your microphone when you join.", on: voice, keywords: "voice chat microphone talk") {
                voice = $0
                model.settings.voiceOn = $0
            }
            SToggle("Start with my microphone muted", "While you play, the stream menu mutes and unmutes you.", on: startMuted, enabled: voice,
                    keywords: "mute microphone start") {
                startMuted = $0
                model.settings.voiceStartMuted = $0
            }
            SSlider("Volume of the others", "Everyone in the voice chat.", value: voices, range: 0...100, step: 5, shown: voices < 0.5 ? "Off" : "\(Int(voices)) %",
                    enabled: voice, keywords: "voice loudness players friends", width: 210, textMinimum: 140) {
                voices = $0
                model.settings.voiceVolume = Int($0)
                model.applyVolumes()
            }
            MicTestRow(inGame: inGame)
            SpeakerTestRow(inGame: inGame)
            SNote("Use headphones. If a friend hears themselves, their voice is coming out of your speakers into your microphone.")
        }
        .onAppear {
            let s = model.settings
            voice = s.voiceOn
            startMuted = s.voiceStartMuted
            voices = Double(s.voiceVolume)
            music = Double(s.musicVolume)
            duck = s.musicDuck
            previews = s.chatPreviews
            noStreams = s.noStreams
        }
        SGroup("Music") {
            SSlider("Music volume", "When the host shares music with the room.", value: music, range: 0...100, step: 5, shown: music < 0.5 ? "Off" : "\(Int(music)) %",
                    keywords: "music loudness room host song", width: 210, textMinimum: 140) {
                music = $0
                model.settings.musicVolume = Int($0)
                model.applyVolumes()
            }
            SToggle("Lower the music while someone talks", "So you always hear your friends.", on: duck, keywords: "duck music voice lower") {
                duck = $0
                model.settings.musicDuck = $0
                model.applyGuestSettings()
            }
        }
        SGroup("Chat") {
            SToggle("Preview links I post", "In sessions. Your app opens the link once to make the preview; the others never open it.", on: previews,
                    keywords: "link preview chat url") {
                previews = $0
                model.settings.chatPreviews = $0
            }
        }
        SGroup("Webcam") { WebcamOptions(inGame: inGame) }
        SGroup("When others go live") {
            SToggle("Leave me out of their streams",
                    "Your voice, webcam and name stay out of what the other players stream with the app or its OBS overlay. A recording of the app's window or of their computer's sound still has them. Players with an older version of the app do not know this yet.",
                    on: noStreams, keywords: "privacy stream twitch live leave out") {
                noStreams = $0
                model.settings.noStreams = $0
                model.applyGuestSettings()
            }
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
        SRow("Microphone test", text, keywords: "microphone test level loud quiet", enabled: !inGame, textMinimum: 180) {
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
                .frame(width: 140, height: 10)
                .clipShape(Capsule())
            }
            SButton(test.testing ? "Stop" : "Test") { if test.testing { test.stop() } else { test.start() } }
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
        SRow("Speaker test", text, keywords: "speaker headphones test left right stereo", enabled: !inGame) {
            SButton("Play", icon: "speaker") { play() }.disabled(since != nil)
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
        SChoice("Camera", "The one on the side of the screen, or the one on the back.", choices: ["Front", "Back"], chosen: facing == "back" ? 1 : 0,
                keywords: "camera front back selfie") { i in
            facing = i == 1 ? "back" : "front"
            model.settings.camFacing = facing
            model.applyGuestSettings()
            if preview != nil { startPreview() }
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
        SChoice("Picture size", Self.sizes[min(2, max(0, size))], choices: ["Small", "Medium", "Large"], chosen: min(2, max(0, size)),
                keywords: "webcam resolution size bitrate") { s in
            size = s
            model.settings.camSize = s
            model.applyGuestSettings()
            if preview != nil { startPreview() }
        }
        SRow("Your picture",
             inGame ? "While you play, the stream menu shows it."
                 : preview != nil ? "As your friends see it, at the size chosen above." : "See your webcam before you play. Nothing is sent.",
             keywords: "webcam preview test camera", enabled: !inGame && Webcam.available) {
            SButton(preview != nil ? "Hide" : "Show", icon: "camera") { if preview != nil { stopPreview() } else { startPreview() } }
        }
        if preview != nil {
            SBlock {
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
            }
        }
        SToggle("On when a session starts", "While you play, the stream menu switches it on and off.", on: camOn, keywords: "webcam start automatic") {
            camOn = $0
            model.settings.camOnStart = $0
        }
        SToggle("Show the other players' webcams", "Their tiles over the game and in the players panel.", on: showCams, keywords: "webcams others tiles hide") {
            showCams = $0
            model.settings.showCams = $0
            model.applyGuestSettings()
        }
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
 Buttons held together (the stream menu's, SettingsSession.swift; the D-pad's switch): their caps joined
 by "+", and Change… for four lists of buttons, as the desktop's rows.
 */
struct ButtonsHeld: View {
    let title: String
    let text: String
    let enabled: Bool
    var sub = false
    let onButtons: ([Int]) -> Void
    @State private var chosen: [Int]
    @State private var changing = false

    init(title: String, text: String, enabled: Bool, sub: Bool = false, buttons: [Int], onButtons: @escaping ([Int]) -> Void) {
        self.title = title
        self.text = text
        self.enabled = enabled
        self.sub = sub
        self.onButtons = onButtons
        _chosen = State(initialValue: Array((buttons + [0, 0, 0, 0]).prefix(4)))
    }

    var body: some View {
        let caps = chosen.filter { (1...16).contains($0) }
        SRow(title, text, keywords: "buttons combo hold together", enabled: enabled, sub: sub, textMinimum: 160) {
            HStack(spacing: 5) {
                ForEach(Array(caps.enumerated()), id: \.offset) { i, b in
                    if i > 0 { Text("+").font(Ct.font(12)).foregroundColor(Ct.textDim) }
                    Keycap(text: PadButtons.caps[b])
                }
                if caps.isEmpty { Text("No buttons").font(Ct.font(14)).foregroundColor(Ct.textDim) }
            }
            SButton(changing ? "Done" : "Change…") { changing.toggle() }
        }
        if changing && enabled {
            SRow("Buttons", "Up to four, held together.", sub: true, find: false) {
                Flow(spacing: 8) {
                    ForEach(0..<4, id: \.self) { i in
                        CtDropdown(names: PadButtons.names, chosen: chosen[i]) { pick in
                            chosen[i] = pick
                            onButtons(chosen)
                        }
                        .environment(\.settingsRow, "buttons/\(title)/\(i)")
                    }
                }
            }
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
