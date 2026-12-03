// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Webcams and the room's music: our camera's small pictures for the others (the front camera,
// eight a second, 320 points wide, JPEG, as the desktop app's), the others' over the game, and the
// music as the desktop's player shows it to guests.

import AVFoundation
import SwiftUI
import UIKit

final class Webcam: NSObject, AVCaptureVideoDataOutputSampleBufferDelegate {
    private let capture = AVCaptureSession()
    private let queue = DispatchQueue(label: "ct.webcam")
    private var last = Date.distantPast
    private let context = CIContext()
    var onFrame: ((Data) -> Void)?

    static var available: Bool { AVCaptureDevice.default(for: .video) != nil }

    func start() {
        AVCaptureDevice.requestAccess(for: .video) { granted in
            guard granted else { return }
            self.queue.async { self.configure(); self.capture.startRunning() }
        }
    }

    func stop() { queue.async { self.capture.stopRunning() } }

    private func configure() {
        guard capture.inputs.isEmpty else { return }
        capture.sessionPreset = .vga640x480
        let device = AVCaptureDevice.default(.builtInWideAngleCamera, for: .video, position: .front) ?? AVCaptureDevice.default(for: .video)
        guard let device, let input = try? AVCaptureDeviceInput(device: device), capture.canAddInput(input) else { return }
        capture.addInput(input)
        let output = AVCaptureVideoDataOutput()
        output.alwaysDiscardsLateVideoFrames = true
        output.setSampleBufferDelegate(self, queue: queue)
        if capture.canAddOutput(output) { capture.addOutput(output) }
        output.connection(with: .video)?.videoOrientation = .portrait
    }

    func captureOutput(_ output: AVCaptureOutput, didOutput sample: CMSampleBuffer, from connection: AVCaptureConnection) {
        let now = Date()
        guard now.timeIntervalSince(last) >= 0.125, let pixels = CMSampleBufferGetImageBuffer(sample) else { return }
        last = now
        let image = CIImage(cvPixelBuffer: pixels)
        let scale = 320 / max(image.extent.width, image.extent.height)
        let small = image.transformed(by: CGAffineTransform(scaleX: scale, y: scale))
        guard let cg = context.createCGImage(small, from: small.extent),
              let jpeg = UIImage(cgImage: cg).jpegData(compressionQuality: 0.7) else { return }
        onFrame?(jpeg)
    }
}

/// The webcams over the game, at the right: every player who has one on, ourselves mirrored.
struct WebcamTiles: View {
    @ObservedObject var session: Session

    var body: some View {
        let you = session.room?.you ?? -1
        // The display on the game picture shows them (Overlays › Webcams, which can be moved and hidden)
        let shown = session.displayOn ? [] : (session.room?.players ?? []).filter { $0.slot != you && $0.media & 4 != 0 && session.cams[$0.slot] != nil }
        VStack(spacing: 6) {
            ForEach(shown) { p in tile(session.cams[p.slot]!, p.name, mirror: false) }
            if !session.displayOn, session.camera, let own = session.ownCam { tile(own, "You", mirror: true) }
        }
    }

    private func tile(_ jpeg: Data, _ name: String, mirror: Bool) -> some View { CamTile(jpeg: jpeg, name: name, mirror: mirror) }
}

/// One webcam's picture with the player's name, as the tiles over the game show them; ours mirrored.
struct CamTile: View {
    let jpeg: Data
    let name: String
    let mirror: Bool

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
        }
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
                    Button("⏮") { session.music(4, track: m.track) }.buttonStyle(CtButtonStyle(primary: false))
                    Button(m.playing ? "Pause" : "Play") { session.music(m.playing ? 2 : 1, track: m.track) }.buttonStyle(CtButtonStyle())
                    Button("⏭") { session.music(3, track: m.track) }.buttonStyle(CtButtonStyle(primary: false))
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
