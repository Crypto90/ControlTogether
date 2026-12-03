// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Webcams, the room's music and the apps' sounds: our camera's small pictures for the others (eight
// a second, JPEG, as the desktop app's; the camera and the size of Settings › Webcam), the others'
// over the game (a tap shows one big), the music as the desktop's player shows it to guests, and
// the sounds of the shared core (a turn's notes, the speaker test).

import AVFoundation
import CTCore
import SwiftUI
import UIKit

/**
 Our webcam for the others: eight small pictures a second (JPEG), as the desktop app's webcam sends
 them. `facing` "front" (else the back one when there is none) or "back"; `size` the settings'
 Picture size, 16:9 as the desktop's: 0 Small 320 × 180, 1 Medium 480 × 270, 2 Large 640 × 360
 (upright while the device is held upright); -1 as it comes, 320 pixels on its longer side.
 */
final class Webcam: NSObject, AVCaptureVideoDataOutputSampleBufferDelegate {
    private let capture = AVCaptureSession()
    private let queue = DispatchQueue(label: "ct.webcam")
    private var last = Date.distantPast
    private let context = CIContext()
    private let facing: String
    private let size: Int
    private var turned: NSObjectProtocol?
    var onFrame: ((Data) -> Void)?
    /// iOS does not let the app use the camera.
    var onDenied: (() -> Void)?

    static var available: Bool { AVCaptureDevice.default(for: .video) != nil }

    init(facing: String = "front", size: Int = -1) {
        self.facing = facing
        self.size = size
        super.init()
    }

    deinit {
        if let turned { NotificationCenter.default.removeObserver(turned) }
    }

    func start() {
        AVCaptureDevice.requestAccess(for: .video) { granted in
            guard granted else { self.onDenied?(); return }
            self.queue.async { self.configure(); self.capture.startRunning() }
        }
        // Its pictures stand as the device is held
        DispatchQueue.main.async { [self] in
            UIDevice.current.beginGeneratingDeviceOrientationNotifications()
            let now = UIDevice.current.orientation
            queue.async { self.follow(now) }
            if turned == nil {
                turned = NotificationCenter.default.addObserver(forName: UIDevice.orientationDidChangeNotification, object: nil, queue: .main) { [weak self] _ in
                    let o = UIDevice.current.orientation
                    self?.queue.async { self?.follow(o) }
                }
            }
        }
    }

    func stop() { queue.async { self.capture.stopRunning() } }

    private func configure() {
        guard capture.inputs.isEmpty else { return }
        capture.sessionPreset = .vga640x480
        let front = AVCaptureDevice.default(.builtInWideAngleCamera, for: .video, position: .front)
        let back = AVCaptureDevice.default(.builtInWideAngleCamera, for: .video, position: .back)
        let device = (facing == "back" ? back ?? front : front ?? back) ?? AVCaptureDevice.default(for: .video)
        guard let device, let input = try? AVCaptureDeviceInput(device: device), capture.canAddInput(input) else { return }
        capture.addInput(input)
        let output = AVCaptureVideoDataOutput()
        output.alwaysDiscardsLateVideoFrames = true
        output.setSampleBufferDelegate(self, queue: queue)
        if capture.canAddOutput(output) { capture.addOutput(output) }
        output.connection(with: .video)?.videoOrientation = orientation
    }

    /// How the pictures stand (the queue's): as the device is held, upright while it lies flat.
    private var orientation = AVCaptureVideoOrientation.portrait

    private func follow(_ device: UIDeviceOrientation) {
        switch device {
        case .portrait: orientation = .portrait
        case .portraitUpsideDown: orientation = .portraitUpsideDown
        case .landscapeLeft: orientation = .landscapeRight
        case .landscapeRight: orientation = .landscapeLeft
        default: return
        }
        for output in capture.outputs { output.connection(with: .video)?.videoOrientation = orientation }
    }

    func captureOutput(_ output: AVCaptureOutput, didOutput sample: CMSampleBuffer, from connection: AVCaptureConnection) {
        let now = Date()
        guard now.timeIntervalSince(last) >= 0.125, let pixels = CMSampleBufferGetImageBuffer(sample) else { return }
        last = now
        let image = CIImage(cvPixelBuffer: pixels)
        let small: CIImage
        let wide: CGFloat = size == 2 ? 640 : size == 1 ? 480 : size == 0 ? 320 : 0
        if wide > 0 {
            // The middle 16:9 (9:16 when the picture stands upright), `wide` pixels on its longer side
            let w = image.extent.width, h = image.extent.height
            let longer = max(w, h), shorter = min(w, h)
            var cutLong = longer, cutShort = (longer * 9 / 16).rounded()
            if cutShort > shorter {
                cutShort = shorter
                cutLong = (shorter * 16 / 9).rounded()
            }
            let cw = w >= h ? cutLong : cutShort
            let ch = w >= h ? cutShort : cutLong
            let cut = CGRect(x: image.extent.minX + ((w - cw) / 2).rounded(), y: image.extent.minY + ((h - ch) / 2).rounded(), width: cw, height: ch)
            let scale = wide / cutLong
            small = image.cropped(to: cut)
                .transformed(by: CGAffineTransform(translationX: -cut.minX, y: -cut.minY))
                .transformed(by: CGAffineTransform(scaleX: scale, y: scale))
        } else {
            let scale = 320 / max(image.extent.width, image.extent.height)
            small = image.transformed(by: CGAffineTransform(scaleX: scale, y: scale))
        }
        guard let cg = context.createCGImage(small, from: small.extent.integral),
              let jpeg = UIImage(cgImage: cg).jpegData(compressionQuality: 0.7) else { return }
        onFrame?(jpeg)
    }
}

/**
 The webcams over the game, at the right: every player who has one on, ourselves mirrored (the front
 camera's picture); a tap opens one big (`onOpen` with its slot).
 */
struct WebcamTiles: View {
    @ObservedObject var session: Session
    var mirrorOwn = true
    var onOpen: ((Int) -> Void)?

    var body: some View {
        let you = session.room?.you ?? -1
        // The display on the game picture shows them (Overlays › Webcams, which can be moved and hidden)
        let shown = session.displayOn ? [] : (session.room?.players ?? []).filter { $0.slot != you && $0.media & 4 != 0 && session.cams[$0.slot] != nil }
        VStack(spacing: 6) {
            ForEach(shown) { p in
                CamTile(jpeg: session.cams[p.slot]!, name: p.name, mirror: false, onTap: onOpen.map { open in { open(p.slot) } })
            }
            if !session.displayOn, session.camera, let own = session.ownCam {
                CamTile(jpeg: own, name: "You", mirror: mirrorOwn, onTap: onOpen.map { open in { open(you) } })
            }
        }
    }
}

/// One webcam's picture with the player's name, as the tiles over the game show them; ours mirrored.
struct CamTile: View {
    let jpeg: Data
    let name: String
    let mirror: Bool
    var onTap: (() -> Void)?

    var body: some View {
        if let image = UIImage(data: jpeg) {
            ZStack(alignment: .bottomLeading) {
                Image(uiImage: image).resizable().scaledToFill().frame(width: 128, height: 96).clipped()
                    .scaleEffect(x: mirror ? -1 : 1, y: 1)
                Text(name).font(Ct.font(12, .semibold)).foregroundColor(.white).lineLimit(1)
                    .padding(.horizontal, 6).padding(.vertical, 2).background(Color.black.opacity(0.45))
            }
            .frame(width: 128, height: 96).cornerRadius(10)
            .overlay(RoundedRectangle(cornerRadius: 10).stroke(Ct.lineStrong, lineWidth: 1))
            .contentShape(Rectangle())
            .onTapGesture { onTap?() }
            .allowsHitTesting(onTap != nil)
        }
    }
}

/// A webcam filling the screen over the game; a tap closes it.
struct BigCam: View {
    let jpeg: Data?
    let name: String
    let mirror: Bool
    let onClose: () -> Void

    var body: some View {
        ZStack(alignment: .bottomLeading) {
            Color.black.opacity(0.92).ignoresSafeArea()
            if let jpeg, let image = UIImage(data: jpeg) {
                Image(uiImage: image).resizable().scaledToFit()
                    .scaleEffect(x: mirror ? -1 : 1, y: 1)
                    .frame(maxWidth: .infinity, maxHeight: .infinity)
                    .padding(16)
            }
            Text(name).font(Ct.font(14, .semibold)).foregroundColor(.white)
                .padding(.horizontal, 10).padding(.vertical, 4)
                .background(RoundedRectangle(cornerRadius: 8).fill(Color.black.opacity(0.5)))
                .padding(24)
        }
        .contentShape(Rectangle())
        .onTapGesture { onClose() }
    }
}

/**
 One of the apps' sounds (ct_sound: a turn's note, the speaker test), played once; stop() ends it
 early. 16-bit stereo at 48 kHz from the shared core, played as the system plays a short file.
 */
final class CtSound: NSObject, AVAudioPlayerDelegate {
    private var player: AVAudioPlayer?
    private var done: ((Bool) -> Void)?
    /// The sounds that play now: kept until they end.
    private static var playing: [CtSound] = []

    init(_ kind: Int32) {
        super.init()
        let frames = ct_sound(kind, nil, 0)
        guard frames > 0 else { return }
        var pcm = [Int16](repeating: 0, count: frames * 2)
        let made = ct_sound(kind, &pcm, frames)
        player = try? AVAudioPlayer(data: Self.wave(pcm, frames: made))
        player?.delegate = self
    }

    /// Plays it; `done` on the main thread at its end (true), or when it could not play (false).
    func play(done: @escaping (Bool) -> Void = { _ in }) {
        guard let player else { return done(false) }
        // Heard with the ringer switched off too, beside what else plays
        let audio = AVAudioSession.sharedInstance()
        if audio.category != .playback && audio.category != .playAndRecord {
            try? audio.setCategory(.playback, mode: .default, options: [.mixWithOthers])
        }
        try? audio.setActive(true)
        self.done = done
        Self.playing.append(self)
        if !player.play() { finish(false) }
    }

    func stop() {
        player?.stop()
        finish(false)
    }

    func audioPlayerDidFinishPlaying(_ player: AVAudioPlayer, successfully flag: Bool) { finish(flag) }
    func audioPlayerDecodeErrorDidOccur(_ player: AVAudioPlayer, error: Error?) { finish(false) }

    private func finish(_ ok: Bool) {
        let d = done
        done = nil
        Self.playing.removeAll { $0 === self }
        d?(ok)
    }

    /// A turn's sound with a light tap of the device (a phone's, not the controller's).
    static func turn(_ kind: Int32) {
        CtSound(kind).play()
        UIImpactFeedbackGenerator(style: .light).impactOccurred(intensity: kind == Int32(CT_SOUND_TURN_NOW) ? 1 : 0.7)
    }

    /// The samples as a WAV file in memory.
    private static func wave(_ pcm: [Int16], frames: Int) -> Data {
        var d = Data()
        func put32(_ v: UInt32) { withUnsafeBytes(of: v.littleEndian) { d.append(contentsOf: $0) } }
        func put16(_ v: UInt16) { withUnsafeBytes(of: v.littleEndian) { d.append(contentsOf: $0) } }
        let bytes = UInt32(frames * 4)
        d.append(contentsOf: Array("RIFF".utf8)); put32(36 + bytes); d.append(contentsOf: Array("WAVE".utf8))
        d.append(contentsOf: Array("fmt ".utf8)); put32(16); put16(1); put16(2); put32(48000); put32(48000 * 4); put16(4); put16(16)
        d.append(contentsOf: Array("data".utf8)); put32(bytes)
        pcm.withUnsafeBytes { d.append(contentsOf: $0.prefix(Int(bytes))) } // little-endian already, as WAV wants
        return d
    }
}

/// Your own music…: the player of one's own music to the room, where the host lets guests (or while ours plays).
struct OwnMusicButton: View {
    @ObservedObject var music: OwnMusic
    /// The room's music says that the host lets guests play theirs.
    let allowed: Bool
    @State private var open = false

    var body: some View {
        if allowed || music.state.on || music.state.may {
            Flow(spacing: 6) {
                Button("Your own music…") { open = true }.buttonStyle(CtButtonStyle(primary: !music.state.on))
                if music.state.on {
                    Button("Stop playing your music") { music.stop() }.buttonStyle(CtButtonStyle(primary: false))
                }
            }
            .padding(.top, 4)
            .sheet(isPresented: $open) { OwnMusicSheet(music: music).presentationDetents([.large]) }
        }
    }
}

/// The room's music: cover, song, who plays it, progress, the controls the host allows, its list; and one's own.
struct MusicCard: View {
    @ObservedObject var session: Session
    @State private var position = 0
    private let tick = Timer.publish(every: 1, on: .main, in: .common).autoconnect()

    var body: some View {
        if let m = session.music, m.kind != 0 {
            card(m)
        } else if let own = session.ownMusic, session.music?.guestsPlay == true || own.state.on {
            // Nothing plays yet, and the host lets friends play theirs
            VStack(alignment: .leading, spacing: 6) {
                Text("MUSIC").font(Ct.font(12, .semibold)).foregroundColor(Ct.heading)
                Text("The host lets friends play their own music to the room: the last who starts plays.")
                    .font(Ct.font(13)).foregroundColor(Ct.textSoft).fixedSize(horizontal: false, vertical: true)
                OwnMusicButton(music: own, allowed: true)
                JamRowView(jam: session.music?.jam ?? "")
            }
            .padding(12)
            .background(RoundedRectangle(cornerRadius: 14).fill(Ct.raised))
            .padding(.top, 14)
        } else if let jam = session.music?.jam, !jam.isEmpty {
            // The host's Spotify Jam, also while nothing plays to the room (RoomMusicMore.swift)
            JamRowView(jam: jam)
                .padding(12)
                .background(RoundedRectangle(cornerRadius: 14).fill(Ct.raised))
                .padding(.top, 14)
        }
    }

    private func card(_ m: Music) -> some View {
        VStack(alignment: .leading, spacing: 8) {
            HStack(spacing: 12) {
                ZStack {
                    RoundedRectangle(cornerRadius: 8).fill(Ct.cardHigh)
                    if let data = session.blobs[m.cover], let image = UIImage(data: data) {
                        Image(uiImage: image).resizable().scaledToFill()
                    } else {
                        Text("♪").foregroundColor(Ct.headingSoft)
                    }
                }
                .frame(width: 54, height: 54).clipShape(RoundedRectangle(cornerRadius: 8))
                VStack(alignment: .leading, spacing: 2) {
                    Text(m.title.isEmpty ? "Music" : m.title).font(Ct.font(14, .semibold)).foregroundColor(Ct.text).lineLimit(1)
                    let who = m.dj != 0 && m.dj == session.room?.you ? "you" : session.room?.players.first { $0.slot == m.dj }?.name
                    Text([m.artist.isEmpty ? nil : m.artist, who.map { "from \($0)" }].compactMap { $0 }.joined(separator: " · "))
                        .font(Ct.font(12)).foregroundColor(Ct.textDim).lineLimit(1)
                }
            }
            if m.durationMs > 0 {
                ProgressView(value: Double(min(position, m.durationMs)), total: Double(m.durationMs)).tint(Ct.focus)
                HStack {
                    Text(clock(min(position, m.durationMs))); Spacer(); Text(clock(m.durationMs))
                }.font(Ct.font(12)).foregroundColor(Ct.textDim)
            }
            if m.guestsControl {
                HStack(spacing: 6) {
                    PadButton("⏮", primary: false, id: "play.music.back") { session.music(4, track: m.track) }
                    PadButton(m.playing ? "Pause" : "Play", id: "play.music.play") { session.music(m.playing ? 2 : 1, track: m.track) }
                    PadButton("⏭", primary: false, id: "play.music.skip") { session.music(3, track: m.track) }
                }
                if !m.list.isEmpty {
                    Text("THE HOST'S LIST").font(Ct.font(12, .semibold)).foregroundColor(Ct.heading).padding(.top, 6)
                    ForEach(Array(m.list.prefix(30).enumerated()), id: \.offset) { i, song in
                        HStack {
                            VStack(alignment: .leading, spacing: 1) {
                                Text(song.title).font(Ct.font(14)).foregroundColor(Ct.text).lineLimit(1)
                                if !song.artist.isEmpty { Text(song.artist).font(Ct.font(12)).foregroundColor(Ct.textDim).lineLimit(1) }
                            }
                            Spacer()
                            Button("Next") { session.music(7, track: i) }.font(Ct.font(12, .semibold)).foregroundColor(Ct.headingSoft)
                                .padFocus("play.music.next.\(i)") { session.music(7, track: i) }
                        }
                        .contentShape(Rectangle())
                        .onTapGesture { session.music(6, track: i) }
                    }
                }
            }
            if let own = session.ownMusic { OwnMusicButton(music: own, allowed: m.guestsPlay) }
            JamRowView(jam: m.jam)
        }
        .padding(12)
        .background(RoundedRectangle(cornerRadius: 14).fill(Ct.raised))
        .padding(.top, 14)
        .onAppear { position = m.positionMs }
        .onChange(of: m.positionMs) { position = $0 }
        .onReceive(tick) { _ in if session.music?.playing == true { position += 1000 } }
    }

    private func clock(_ ms: Int) -> String { String(format: "%d:%02d", ms / 60000, ms / 1000 % 60) }
}
