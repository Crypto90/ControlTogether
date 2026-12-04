// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The intro film, as the desktop app's (gui/src/qml/intro, IntroPlayer.qml): what the app is for and how it works, at
// the first start of a new installation and from "How it works" on the start page. Rendered from the desktop's own
// film for the apps (scripts/intro, mobile=1; mobile/intro/raw): upright on a phone held upright, wide everywhere else.
// As the desktop's player: Skip (Close at the end) and the sound at the top, the chapters under the film (a tap goes
// there) with Pause beside them, a tap on the film pauses; at its end the film's doors are pressed where it draws
// them: Host a game, Join a friend, Watch again.
//
// Keys and the controller, as the desktop's: Space or A pauses and plays, Left and Right (L1, R1) go a chapter back
// and on, M or Y switches the sound, Escape or B leaves; at the end A or Return takes the lit door, the arrows move.

import AVFoundation
import GameController
import SwiftUI
import UIKit

/// The film's picture: an AVPlayerLayer that fills its view, the film fitted into it.
private final class FilmLayerView: UIView {
    override class var layerClass: AnyClass { AVPlayerLayer.self }
    var playerLayer: AVPlayerLayer { layer as! AVPlayerLayer }
}

private struct FilmView: UIViewRepresentable {
    let player: AVPlayer

    func makeUIView(context: Context) -> FilmLayerView {
        let v = FilmLayerView()
        v.playerLayer.player = player
        v.playerLayer.videoGravity = .resizeAspect
        v.backgroundColor = .clear
        return v
    }

    func updateUIView(_ uiView: FilmLayerView, context: Context) {}
}

/// The film's chapters, as the desktop's (IntroFilm.qml): where each starts (s) and what it is called.
private let chapters: [(start: Double, title: String)] = [
    (0, "Welcome"), (4.8, "Play together"), (12, "What you share"), (19.2, "Invite friends"),
    (26.4, "Who plays"), (33.6, "Talk and see"), (40.8, "Streaming"), (48, "Get started"),
]
/// Where the last chapter ends (IntroFilm.qml: the end's start and 2.6 s).
private let filmEnd = 50.6

/// The film, its player and where it is.
final class IntroFilm: ObservableObject {
    let tall: Bool
    let player: AVPlayer
    /// The doors are there (from 48 s on, and they stay).
    @Published var atEnd = false
    /// Where the film is (s), for the chapters.
    @Published var at: Double = 0
    @Published var playing = true
    @Published var muted = UserDefaults.standard.bool(forKey: "intro_muted") {
        didSet {
            player.isMuted = muted
            UserDefaults.standard.set(muted, forKey: "intro_muted")
        }
    }
    private var observer: Any?

    init(tall: Bool) {
        self.tall = tall
        let url = Bundle.main.url(forResource: tall ? "intro_tall" : "intro_wide", withExtension: "mp4")
        player = url.map { AVPlayer(url: $0) } ?? AVPlayer()
        player.isMuted = muted
        observer = player.addPeriodicTimeObserver(forInterval: CMTime(value: 1, timescale: 12), queue: .main) { [weak self] t in
            guard let self else { return }
            self.at = t.seconds
            let end = t.seconds >= 48.5
            if end != self.atEnd { self.atEnd = end }
        }
    }

    var playable: Bool { player.currentItem != nil }

    var chapter: Int { chapters.lastIndex { at >= $0.start } ?? 0 }

    func toggle() {
        guard !atEnd else { return }
        playing.toggle()
        if playing { player.play() } else { player.pause() }
    }

    func seek(_ to: Double) {
        at = max(0, min(filmEnd, to))
        player.seek(to: CMTime(seconds: at, preferredTimescale: 600), toleranceBefore: .zero, toleranceAfter: .zero)
        if playing { player.play() }
    }

    /// The chapter after this one, or the one before (the start of this one first, as players do).
    func step(_ forward: Bool) {
        guard !atEnd else { return }
        let c = chapter
        if forward {
            if c < chapters.count - 1 { seek(chapters[c + 1].start) }
            return
        }
        seek(at - chapters[c].start > 1.5 || c == 0 ? chapters[c].start : chapters[c - 1].start)
    }

    func again() {
        atEnd = false
        playing = true
        seek(0)
        player.play()
    }

    deinit {
        if let observer { player.removeTimeObserver(observer) }
        player.pause()
    }
}

/// A door the film draws, as a part of its picture.
private struct FilmDoor: Identifiable {
    let id: String
    let label: String
    let rect: CGRect
}

/**
 The controller while the intro is open (outside a session nothing else reads it): its buttons as they are pressed, read
 a few dozen times a second, without taking the controller's handlers from the rest of the app.
 */
private final class IntroPad: ObservableObject {
    private var timer: Timer?
    private var held: Set<String> = []
    var pressed: (String) -> Void = { _ in }

    func start() {
        timer = Timer.scheduledTimer(withTimeInterval: 1.0 / 30, repeats: true) { [weak self] _ in self?.poll() }
    }

    func stop() {
        timer?.invalidate()
        timer = nil
    }

    private func poll() {
        guard let pad = (GCController.current ?? GCController.controllers().first)?.extendedGamepad else { return }
        let now: [String: Bool] = [
            "a": pad.buttonA.isPressed, "b": pad.buttonB.isPressed, "y": pad.buttonY.isPressed,
            "left": pad.dpad.left.isPressed || pad.leftThumbstick.xAxis.value < -0.6,
            "right": pad.dpad.right.isPressed || pad.leftThumbstick.xAxis.value > 0.6,
            "up": pad.dpad.up.isPressed || pad.leftThumbstick.yAxis.value > 0.6,
            "down": pad.dpad.down.isPressed || pad.leftThumbstick.yAxis.value < -0.6,
            "l1": pad.leftShoulder.isPressed, "r1": pad.rightShoulder.isPressed,
        ]
        for (k, down) in now {
            if down && !held.contains(k) { held.insert(k); pressed(k) } else if !down { held.remove(k) }
        }
    }

    deinit { timer?.invalidate() }
}

struct IntroView: View {
    @EnvironmentObject var model: AppModel
    @StateObject private var film = IntroFilm(tall: UIScreen.main.bounds.height > UIScreen.main.bounds.width)
    @StateObject private var pad = IntroPad()
    @ObservedObject private var pads = PadGlyphWatch.shared
    /// The door the keys and the controller are on at the end (0 Host, 1 Join, 2 Watch again).
    @State private var lit = 0

    /// Where the film draws its doors, as parts of the picture (IntroFilm.qml at its end): x0, y0, x1, y1.
    private var doors: [FilmDoor] {
        film.tall ? [
            FilmDoor(id: "host", label: "Host a game", rect: CGRect(x: 0.217, y: 0.365, width: 0.565, height: 0.143)),
            FilmDoor(id: "join", label: "Join a friend", rect: CGRect(x: 0.217, y: 0.521, width: 0.565, height: 0.143)),
            FilmDoor(id: "again", label: "Watch again", rect: CGRect(x: 0.404, y: 0.693, width: 0.192, height: 0.029)),
        ] : [
            FilmDoor(id: "host", label: "Host a game", rect: CGRect(x: 0.245, y: 0.542, width: 0.244, height: 0.194)),
            FilmDoor(id: "join", label: "Join a friend", rect: CGRect(x: 0.510, y: 0.542, width: 0.245, height: 0.194)),
            FilmDoor(id: "again", label: "Watch again", rect: CGRect(x: 0.446, y: 0.782, width: 0.108, height: 0.051)),
        ]
    }

    var body: some View {
        ZStack {
            Ct.ground.ignoresSafeArea()
            GeometryReader { geo in
                // The picture's place: the film fitted into the screen, centred
                let aspect: CGFloat = film.tall ? 9.0 / 16.0 : 16.0 / 9.0
                let w = min(geo.size.width, geo.size.height * aspect)
                let h = w / aspect
                let x0 = (geo.size.width - w) / 2
                let y0 = (geo.size.height - h) / 2
                ZStack(alignment: .topLeading) {
                    FilmView(player: film.player)
                        .frame(width: w, height: h)
                        // A tap on the film pauses and plays, as in every player
                        .contentShape(Rectangle())
                        .onTapGesture { film.toggle() }
                    if film.atEnd {
                        ForEach(Array(doors.enumerated()), id: \.element.id) { i, door in
                            RoundedRectangle(cornerRadius: 14).stroke(Ct.focus, lineWidth: 2)
                                .opacity(pads.glyphs != nil && lit == i ? 1 : 0)
                                .background(Color.white.opacity(0.001))
                                .frame(width: door.rect.width * w, height: door.rect.height * h)
                                .contentShape(Rectangle())
                                .offset(x: door.rect.minX * w, y: door.rect.minY * h)
                                .onTapGesture { open(door.id) }
                                .accessibilityLabel(door.label)
                                .accessibilityAddTraits(.isButton)
                        }
                    }
                }
                .frame(width: w, height: h)
                .offset(x: x0, y: y0)
            }
            .ignoresSafeArea()
            // Paused: says so in the middle
            if !film.playing && !film.atEnd {
                HStack(spacing: 12) {
                    PauseBars(color: Ct.text, width: 5, height: 18)
                    Text("Paused").font(Ct.font(16, .heavy)).foregroundColor(Ct.text)
                }
                .padding(.horizontal, 22).frame(height: 56)
                .background(Capsule().fill(Color(red: 0.05, green: 0.04, blue: 0.12).opacity(0.82)))
                .overlay(Capsule().stroke(Color.white.opacity(0.16), lineWidth: 1))
                .allowsHitTesting(false)
            }
            // The way out and the sound, at the top right
            HStack(spacing: 10) {
                RoundButton(label: film.muted ? "Sound on" : "Sound off", action: { film.muted.toggle() }) {
                    CtIcon(name: film.muted ? "speaker-off" : "speaker", color: Color(hex: 0xD9D5F2)).frame(width: 16, height: 16)
                }
                .keyboardShortcut("m", modifiers: [])
                Button { model.introDone("skip") } label: { IconLabel(text: film.atEnd ? "Close" : "Skip", trailing: film.atEnd ? "close" : "forward") }
                    .buttonStyle(CtButtonStyle(primary: false, h: 16, v: 8))
                    .keyboardShortcut(.cancelAction)
            }
            .padding(.top, 18).padding(.trailing, 20)
            .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .topTrailing)
            // The chapters under the film, Pause beside them
            GeometryReader { geo in
                let barWidth = min(geo.size.width - 120, 860)
                if barWidth > 200 {
                    HStack(alignment: .bottom, spacing: 18) {
                        RoundButton(label: film.playing ? "Pause" : "Play", action: { film.toggle() }) {
                            if film.playing && !film.atEnd {
                                PauseBars(color: Color(hex: 0xD9D5F2), width: 4, height: 12)
                            } else {
                                CtIcon(name: "play", color: Color(hex: 0xD9D5F2)).frame(width: 15, height: 15)
                            }
                        }
                        .opacity(film.atEnd ? 0.35 : 1)
                        .disabled(film.atEnd)
                        .keyboardShortcut(.space, modifiers: [])
                        ChapterBar(film: film, width: barWidth)
                    }
                    .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .bottom)
                    .padding(.bottom, 18)
                }
            }
            // Left and Right: the chapter before and after (as the desktop's keys)
            Button("") { film.step(false) }.keyboardShortcut(.leftArrow, modifiers: []).opacity(0).allowsHitTesting(false)
            Button("") { film.step(true) }.keyboardShortcut(.rightArrow, modifiers: []).opacity(0).allowsHitTesting(false)
        }
        .onAppear {
            // A copy without the film (it could not be found): straight on to the app
            if film.playable { film.player.play() } else { model.introDone("skip") }
            pad.pressed = { key in controller(key) }
            pad.start()
        }
        .onDisappear { pad.stop() }
    }

    /// The controller, as the desktop's keys: A pauses (at the end: the lit door), B leaves, Y the sound, the D-pad and L1/R1 the chapters.
    private func controller(_ key: String) {
        switch key {
        case "a": if film.atEnd { open(doors[lit].id) } else { film.toggle() }
        case "b": model.introDone("skip")
        case "y": film.muted.toggle()
        case "left", "l1": if film.atEnd { lit = lit == 2 ? 0 : max(0, lit - 1) } else { film.step(false) }
        case "right", "r1": if film.atEnd { lit = min(1, lit + 1) } else { film.step(true) }
        case "down": if film.atEnd { lit = 2 }
        case "up": if film.atEnd && lit == 2 { lit = 0 }
        default: break
        }
    }

    private func open(_ door: String) {
        if door == "again" { lit = 0; film.again() } else { model.introDone(door) }
    }
}

/// Pause's two bars.
private struct PauseBars: View {
    let color: Color
    let width: CGFloat
    let height: CGFloat
    var body: some View {
        HStack(spacing: width * 0.9) {
            RoundedRectangle(cornerRadius: 2).fill(color).frame(width: width, height: height)
            RoundedRectangle(cornerRadius: 2).fill(color).frame(width: width, height: height)
        }
    }
}

/// The player's round buttons (the sound, Pause), as the desktop's.
private struct RoundButton<Content: View>: View {
    let label: String
    let action: () -> Void
    @ViewBuilder var content: Content

    var body: some View {
        Button(action: action) {
            content
                .frame(width: 36, height: 36)
                .background(Circle().fill(Color.white.opacity(0.06)))
                .overlay(Circle().stroke(Color.white.opacity(0.1), lineWidth: 1))
                .contentShape(Circle())
        }
        .buttonStyle(.plain)
        .accessibilityLabel(label)
    }
}

/// The desktop's chapter bar: the chapter's name over it, one segment for each, filled as the film goes (purple to
/// pink from the first to the last); a tap on one goes there.
private struct ChapterBar: View {
    @ObservedObject var film: IntroFilm
    let width: CGFloat
    @State private var touched = -1

    var body: some View {
        VStack(alignment: .leading, spacing: 6) {
            Text(chapters[touched >= 0 ? touched : film.chapter].title).font(Ct.font(12, .bold)).foregroundColor(Ct.textDim)
            HStack(spacing: 8) {
                ForEach(chapters.indices, id: \.self) { i in
                    let start = chapters[i].start
                    let end = i < chapters.count - 1 ? chapters[i + 1].start : filmEnd
                    let done = min(1, max(0, (film.at - start) / (end - start)))
                    let k = Double(i) / Double(chapters.count - 1)
                    let tint = Color(red: (167 + (240 - 167) * k) / 255, green: (123 + (70 - 123) * k) / 255, blue: (255 + (155 - 255) * k) / 255)
                    GeometryReader { g in
                        let h: CGFloat = touched == i ? 7 : 4
                        ZStack(alignment: .leading) {
                            Capsule().fill(Color.white.opacity(0.16)).frame(height: h)
                            if done > 0 { Capsule().fill(tint).frame(width: max(h, g.size.width * done), height: h) }
                        }
                        .frame(height: 22)
                    }
                    .frame(height: 22)
                    .contentShape(Rectangle())
                    .onTapGesture { film.seek(start) }
                    .onLongPressGesture(minimumDuration: 0.2, pressing: { on in touched = on ? i : -1 }, perform: { film.seek(start) })
                }
            }
        }
        .frame(width: width)
    }
}
