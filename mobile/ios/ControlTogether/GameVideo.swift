// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The game picture of a session: fitted, zoomed or stretched, as the Android app's ui/GameVideo.kt.
//
// While Settings › Picture asks the renderer for nothing (the Fast preset, the rest neutral:
// Rendering.swift), the layer decodes and shows each frame itself (nothing copied; HDR shows as HDR),
// placed by its frame. Otherwise the desktop's renderer (libplacebo on MoltenVK, PictureRenderer)
// draws each picture onto its Metal layer over the whole view and places it there itself, HDR too;
// VideoLayer's stage decodes for it (VideoToolbox, or the processor's decoder where Settings ›
// Picture's Hardware decoder says so) and Settings › Picture's colours go with it. Once the renderer
// failed on this device, the layer shows the picture for the rest of the app's run (logged).

import CTCore
import QuartzCore
import SwiftUI
import UIKit

struct GameVideoView: View {
    @ObservedObject private var session: Session
    private let fit: String
    private let zoom: Double

    /// `fit` "fit", "zoom" or "stretch"; `zoom` -1...4.
    init(session: Session, fit: String, zoom: Double) {
        _session = ObservedObject(wrappedValue: session)
        self.fit = ["fit", "zoom", "stretch"].contains(fit) ? fit : "fit"
        self.zoom = max(-1, min(4, zoom))
    }

    var body: some View {
        let r = session.room
        return GameVideoSurface(video: session.video, fit: fit, zoom: zoom,
                                ratio: r.flatMap { $0.width > 0 && $0.height > 0 ? Double($0.width) / Double($0.height) : nil })
    }
}

private struct GameVideoSurface: UIViewRepresentable {
    let video: VideoLayer
    let fit: String
    let zoom: Double
    let ratio: Double?

    func makeUIView(context: Context) -> GameVideoHost { GameVideoHost(video: video) }

    func updateUIView(_ host: GameVideoHost, context: Context) {
        host.show(fit: fit, zoom: zoom, ratio: ratio)
    }

    static func dismantleUIView(_ host: GameVideoHost, coordinator: ()) {
        host.release()
    }
}

/**
 The picture's place on the screen (main thread): the display layer in the picture's box, and over
 the whole view the renderer's layer, shown while the renderer draws (VideoLayer shows and hides it),
 the renderer placing the picture in it by the same rule (ct_render_box).
 */
final class GameVideoHost: UIView {
    private let video: VideoLayer
    private var fit = "fit"
    private var zoom = 0.0
    private var ratio: Double?
    private var shown = false

    init(video: VideoLayer) {
        self.video = video
        super.init(frame: .zero)
        backgroundColor = .black
        clipsToBounds = true
        isUserInteractionEnabled = false
        video.layer.removeFromSuperlayer()
        video.metal.removeFromSuperlayer()
        layer.addSublayer(video.layer)
        layer.addSublayer(video.metal)
    }

    required init?(coder: NSCoder) { fatalError("not from a storyboard") }

    func show(fit: String, zoom: Double, ratio: Double?) {
        // The session's news updates the view often: only what changed is done again
        guard !shown || fit != self.fit || zoom != self.zoom || ratio != self.ratio else { return }
        shown = true
        self.fit = fit
        self.zoom = zoom
        self.ratio = ratio
        video.renderer.place(fit: fit, zoom: zoom)
        setNeedsLayout()
    }

    /// The view goes: its layers with it (the next view of the session takes them).
    func release() {
        if video.layer.superlayer === layer { video.layer.removeFromSuperlayer() }
        if video.metal.superlayer === layer { video.metal.removeFromSuperlayer() }
    }

    override func layoutSubviews() {
        super.layoutSubviews()
        CATransaction.begin()
        CATransaction.setDisableActions(true)
        // The renderer's layer over the whole view, as many pixels as the screen has there
        let scale = window?.screen.scale ?? UIScreen.main.scale
        video.metal.frame = bounds
        video.metal.contentsScale = scale
        if bounds.width > 0, bounds.height > 0 {
            video.renderer.resize(width: Int(bounds.width * scale), height: Int(bounds.height * scale))
        }
        // The layer's way: the picture's box by the core's rule (Fit keeps the shape, Stretch fills, Zoom
        // scales the fitted picture, cut at the edges)
        var r = ratio ?? 0
        if r <= 0 {
            let s = video.pictureSize
            r = s.width > 0 && s.height > 0 ? Double(s.width / s.height) : 16.0 / 9.0
        }
        var box = [Double](repeating: 0, count: 4)
        let mode = fit == "zoom" ? Int32(CT_RENDER_ZOOM) : fit == "stretch" ? Int32(CT_RENDER_STRETCH) : Int32(CT_RENDER_FIT)
        ct_render_box(mode, zoom, Double(bounds.width), Double(bounds.height), r, 1, &box)
        let l = video.layer
        l.setAffineTransform(.identity)
        l.videoGravity = .resize
        l.frame = CGRect(x: box[0], y: box[1], width: box[2], height: box[3])
        CATransaction.commit()
    }
}
