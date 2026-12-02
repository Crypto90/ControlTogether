// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The intro film, as the desktop app's (gui/src/qml/intro): what the app is for and how it works, at
// the first start of a new installation and from "How it works" on the start page. Rendered from the
// desktop's own film for the apps (scripts/intro, mobile=1; mobile/intro/raw): upright on a phone held
// upright, wide everywhere else. Skip at any time; at its end the film's doors are pressed where it
// draws them, as on the desktop: Host a game, Join a friend, Watch again.

import AVFoundation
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

/// The film, its player and where it is.
final class IntroFilm: ObservableObject {
    let tall: Bool
    let player: AVPlayer
    /// The doors are there (from 48 s on, and they stay).
    @Published var atEnd = false
    private var observer: Any?

    init(tall: Bool) {
        self.tall = tall
        let url = Bundle.main.url(forResource: tall ? "intro_tall" : "intro_wide", withExtension: "mp4")
        player = url.map { AVPlayer(url: $0) } ?? AVPlayer()
        observer = player.addPeriodicTimeObserver(forInterval: CMTime(value: 1, timescale: 4), queue: .main) { [weak self] t in
            guard let self else { return }
            let end = t.seconds >= 48.5
            if end != self.atEnd { self.atEnd = end }
        }
    }

    var playable: Bool { player.currentItem != nil }

    func again() {
        atEnd = false
        player.seek(to: .zero)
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

struct IntroView: View {
    @EnvironmentObject var model: AppModel
    @StateObject private var film = IntroFilm(tall: UIScreen.main.bounds.height > UIScreen.main.bounds.width)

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
        ZStack(alignment: .topTrailing) {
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
                    if film.atEnd {
                        ForEach(doors) { door in
                            Color.white.opacity(0.001)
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
            Button("Skip") { model.introDone("skip") }
                .buttonStyle(CtButtonStyle(primary: false))
                .padding(16)
        }
        .onAppear {
            // A copy without the film (it could not be found): straight on to the app
            if film.playable { film.player.play() } else { model.introDone("skip") }
        }
    }

    private func open(_ door: String) {
        if door == "again" { film.again() } else { model.introDone(door) }
    }
}
