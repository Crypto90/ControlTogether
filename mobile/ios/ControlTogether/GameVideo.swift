// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The game picture of a session: fitted, zoomed or stretched, at the quality chosen, as the Android
// app's ui/GameVideo.kt.
//
// Default quality without Smoother motion: the layer decodes and shows each frame itself (nothing
// copied; HDR shows as HDR), fitted or stretched by the layer and zoomed by scaling it. "High
// quality", "HQ + spatial" and "Blend pictures" draw it with the graphics chip (VideoRenderer.swift,
// Video.metal): VideoLayer decodes into pictures Metal reads as they are (VideoToolbox, or the
// processor's decoder where Settings › Picture's Hardware decoder says so), and Settings › Picture's
// colours go on them as they are turned into RGB. An HDR picture always goes the layer's way, and so
// does the rest of the session once the graphics chip's way failed (logged).

import CTCore
import Metal
import QuartzCore
import SwiftUI
import UIKit

struct GameVideoView: View {
    @ObservedObject private var session: Session
    private let look: VideoLook
    /// Blend with (Settings' Picture, under Smoother motion): 0 Oversample, 1 Hermite, 2 Linear, 3 Cubic.
    /// Followed as it changes.
    @AppStorage("blend_with") private var blendWith = 0

    /// `fit` "fit", "zoom" or "stretch"; `zoom` -1...4; `quality` 0 Default, 1 High quality, 2 HQ + spatial; `smooth` 0 Off, 1 Blend pictures.
    init(session: Session, fit: String, zoom: Double, quality: Int, smooth: Int) {
        _session = ObservedObject(wrappedValue: session)
        look = VideoLook(fit: fit, zoom: max(-1, min(4, zoom)), quality: quality, smooth: smooth)
    }

    var body: some View {
        let r = session.room
        var look = self.look
        look.blend = max(0, min(3, blendWith))
        return GameVideoSurface(video: session.video, look: look,
                                ratio: r.flatMap { $0.width > 0 && $0.height > 0 ? Double($0.width) / Double($0.height) : nil },
                                hdrCodec: r?.codec == Int(CT_CODEC_H265_HDR))
    }
}

private struct GameVideoSurface: UIViewRepresentable {
    let video: VideoLayer
    let look: VideoLook
    let ratio: Double?
    let hdrCodec: Bool

    func makeUIView(context: Context) -> GameVideoHost { GameVideoHost(video: video) }

    func updateUIView(_ host: GameVideoHost, context: Context) {
        host.show(look, ratio: ratio, hdrCodec: hdrCodec)
    }

    static func dismantleUIView(_ host: GameVideoHost, coordinator: ()) {
        host.release()
    }
}

/**
 The picture's place on the screen (main thread): the layer, or over it the graphics chip's view,
 whichever way the choices and the picture ask for. Switching ways starts with a key frame.
 */
final class GameVideoHost: UIView {
    private let video: VideoLayer
    private var metal: MetalVideoView?
    private var look = VideoLook()
    private var ratio: Double?
    private var hdrCodec = false
    private var released = false

    init(video: VideoLayer) {
        self.video = video
        super.init(frame: .zero)
        backgroundColor = .black
        clipsToBounds = true
        isUserInteractionEnabled = false
        video.layer.removeFromSuperlayer()
        layer.addSublayer(video.layer)
    }

    required init?(coder: NSCoder) { fatalError("not from a storyboard") }

    func show(_ look: VideoLook, ratio: Double?, hdrCodec: Bool) {
        // The session's news updates the view often: only what changed is done again
        let changed = look != self.look || ratio != self.ratio || hdrCodec != self.hdrCodec
        self.look = look
        self.ratio = ratio
        self.hdrCodec = hdrCodec
        choose()
        if changed {
            metal?.show(look)
            setNeedsLayout()
        }
    }

    /// The graphics chip's way where the choices ask for it and it can; else the layer's.
    private func choose() {
        guard !released else { return }
        let wanted = (look.quality != 0 || look.smooth != 0) && !hdrCodec && !video.isHdr && !video.gpuFailed
        if wanted && metal == nil {
            guard let m = MetalVideoView(onFail: { [weak self] in self?.failed() }) else {
                NSLog("ControlTogether picture: shown the plain way from now on (no Metal here)")
                video.gpuFailed = true
                return
            }
            m.frame = bounds
            addSubview(m)
            m.show(look)
            metal = m
            CATransaction.begin()
            CATransaction.setDisableActions(true)
            video.layer.isHidden = true
            CATransaction.commit()
            video.decode(to: { [weak m] picture in m?.picture(picture) }, failed: { [weak self] in self?.failed() })
        } else if !wanted && metal != nil {
            plain()
        }
    }

    private func plain() {
        guard let m = metal else { return }
        video.decode(to: nil)
        m.stop()
        m.removeFromSuperview()
        metal = nil
        CATransaction.begin()
        CATransaction.setDisableActions(true)
        video.layer.isHidden = false
        CATransaction.commit()
        setNeedsLayout()
    }

    /// The graphics chip's way failed: the layer's way for the rest of the session.
    private func failed() {
        video.gpuFailed = true
        plain()
    }

    /// The view goes: the layer's way again, should the session go on without it.
    func release() {
        plain()
        released = true
        video.layer.removeFromSuperlayer()
    }

    override func layoutSubviews() {
        super.layoutSubviews()
        metal?.frame = bounds
        // The layer's way: Fit keeps the shape, Stretch fills, Zoom scales the fitted picture (cut at the edges)
        CATransaction.begin()
        CATransaction.setDisableActions(true)
        let l = video.layer
        l.setAffineTransform(.identity)
        l.videoGravity = look.fit == "stretch" ? .resize : .resizeAspect
        l.frame = bounds
        if look.fit == "zoom", bounds.width > 0, bounds.height > 0 {
            var r = ratio ?? 0
            if r <= 0 {
                let s = video.pictureSize
                r = s.width > 0 && s.height > 0 ? Double(s.width / s.height) : 16.0 / 9.0
            }
            let sx = Double(bounds.width) / r
            let sy = Double(bounds.height)
            let s = CGFloat(VideoPlace.zoomScale(look.zoom, sx, sy))
            l.setAffineTransform(CGAffineTransform(scaleX: s, y: s))
        }
        CATransaction.commit()
    }
}

/**
 The graphics chip's view: a CAMetalLayer the renderer draws into, on a queue of its own. A picture
 is drawn as soon as it comes; with Blend pictures at each of the screen's refreshes (as fast as the
 screen goes) while the newest is being mixed in. Nothing is drawn while the app is in the
 background (iOS allows the graphics chip no work there). Whatever goes wrong is logged and
 `onFail` is called once on the main thread: the caller shows the picture the layer's way.
 */
final class MetalVideoView: UIView {
    override class var layerClass: AnyClass { CAMetalLayer.self }
    private var metalLayer: CAMetalLayer { layer as! CAMetalLayer }

    private let renderer: VideoRenderer
    private let onFail: () -> Void
    private let queue = DispatchQueue(label: "ct.video.draw", qos: .userInteractive)

    // The drawing queue's own
    private var look = VideoLook()
    private var refreshHz = 60.0
    private var blending = false
    private var dirty = false
    private var failedOnce = false

    // Shared (`lock`): the picture waiting to be taken, a refresh's draw waiting, the app away
    private let lock = NSLock()
    private var pending: (CVPixelBuffer, CFTimeInterval)?
    private var tickQueued = false
    private var suspended = false

    // The main thread's
    private var link: CADisplayLink?
    private var smoothOn = false
    private var stopped = false
    private var observers: [NSObjectProtocol] = []

    init?(onFail: @escaping () -> Void) {
        guard let device = MTLCreateSystemDefaultDevice() else { return nil }
        guard let library = device.makeDefaultLibrary() else {
            NSLog("ControlTogether picture: the app's shaders are missing")
            return nil
        }
        do {
            renderer = try VideoRenderer(device: device, library: library)
        } catch {
            NSLog("ControlTogether picture: the graphics chip's way not set up (%@)", "\(error)")
            return nil
        }
        self.onFail = onFail
        super.init(frame: .zero)
        backgroundColor = .black
        isOpaque = true
        isUserInteractionEnabled = false
        let l = metalLayer
        l.device = device
        l.pixelFormat = VideoRenderer.pixelFormat
        l.framebufferOnly = true
        l.isOpaque = true
        l.maximumDrawableCount = 3
        // The picture's colours are BT.709's: matched to the screen's as the layer's way does
        l.colorspace = CGColorSpace(name: CGColorSpace.itur_709)
        suspended = UIApplication.shared.applicationState == .background
        let center = NotificationCenter.default
        observers.append(center.addObserver(forName: UIApplication.didEnterBackgroundNotification, object: nil, queue: .main) { [weak self] _ in
            self?.away(true)
        })
        observers.append(center.addObserver(forName: UIApplication.willEnterForegroundNotification, object: nil, queue: .main) { [weak self] _ in
            self?.away(false)
        })
    }

    required init?(coder: NSCoder) { fatalError("not from a storyboard") }

    deinit {
        observers.forEach { NotificationCenter.default.removeObserver($0) }
        link?.invalidate()
    }

    // ---- the main thread's side

    func show(_ look: VideoLook) {
        smoothOn = look.smooth == 1
        updateLink()
        queue.async { [weak self] in
            guard let self else { return }
            self.look = look
            self.redraw()
        }
    }

    /// Off the screen for good: nothing more is drawn.
    func stop() {
        stopped = true
        updateLink()
        lock.lock()
        suspended = true
        pending = nil
        lock.unlock()
    }

    override func layoutSubviews() {
        super.layoutSubviews()
        let scale = window?.screen.nativeScale ?? UIScreen.main.nativeScale
        contentScaleFactor = scale
        let size = CGSize(width: max(1, (bounds.width * scale).rounded()), height: max(1, (bounds.height * scale).rounded()))
        queue.async { [weak self] in
            guard let self, self.metalLayer.drawableSize != size else { return }
            CATransaction.begin()
            CATransaction.setDisableActions(true)
            self.metalLayer.drawableSize = size
            CATransaction.commit()
            self.redraw()
        }
    }

    override func didMoveToWindow() {
        super.didMoveToWindow()
        updateLink()
        setNeedsLayout()
    }

    private func away(_ on: Bool) {
        lock.lock()
        suspended = on || stopped
        lock.unlock()
        updateLink()
        if !on { queue.async { [weak self] in self?.redraw() } }
    }

    /// Blend pictures: the screen's refreshes, as many as it has (120 a second on a ProMotion screen).
    private func updateLink() {
        lock.lock()
        let away = suspended
        lock.unlock()
        let wanted = smoothOn && window != nil && !away && !stopped
        if wanted && link == nil {
            let target = LinkTarget()
            target.view = self
            let l = CADisplayLink(target: target, selector: #selector(LinkTarget.tick(_:)))
            let most = Float(window?.screen.maximumFramesPerSecond ?? UIScreen.main.maximumFramesPerSecond)
            l.preferredFrameRateRange = CAFrameRateRange(minimum: min(60, most), maximum: most, preferred: most)
            l.add(to: .main, forMode: .common)
            link = l
        } else if !wanted, let l = link {
            l.invalidate()
            link = nil
        }
    }

    fileprivate func tick(_ link: CADisplayLink) {
        let period = link.targetTimestamp - link.timestamp
        let hz = period > 0.001 ? 1 / period : 60
        lock.lock()
        if tickQueued || suspended {
            lock.unlock()
            return
        }
        tickQueued = true
        lock.unlock()
        queue.async { [weak self] in
            guard let self else { return }
            self.lock.lock()
            self.tickQueued = false
            self.lock.unlock()
            self.refreshHz = hz
            if self.dirty || self.blending {
                self.dirty = false
                self.drawNow(nil)
            }
        }
    }

    // ---- the decoder's side

    /// A decoded picture (any thread): taken on the drawing queue; one that is still waiting gives way to it.
    func picture(_ buffer: CVPixelBuffer) {
        let at = CACurrentMediaTime()
        lock.lock()
        let queued = pending != nil
        let away = suspended
        if !away { pending = (buffer, at) }
        lock.unlock()
        if queued || away { return }
        queue.async { [weak self] in self?.takePending() }
    }

    // ---- the drawing queue's

    private func takePending() {
        lock.lock()
        let p = pending
        pending = nil
        let away = suspended
        lock.unlock()
        guard let p, !away, !failedOnce else { return }
        guard let cb = renderer.commands.makeCommandBuffer() else { return fail("no command buffer") }
        do {
            try renderer.take(p.0, at: p.1, colours: Self.colours(), cb: cb)
        } catch {
            return fail("\(error)")
        }
        if look.smooth == 1 {
            // Mixed in at the screen's refreshes
            watch(cb)
            cb.commit()
            dirty = true
        } else {
            drawNow(cb)
        }
    }

    /// Settings › Picture's colours as they are now (read with each picture, so a change shows at once); nil when they change nothing.
    private static func colours() -> VideoColours? {
        guard var a = PictureSettings.adjust else { return nil }
        var m = [Float](repeating: 0, count: 12)
        let exponent = ct_picture_matrix(&a, &m)
        return VideoColours(matrix: m, exponent: exponent)
    }

    private func redraw() {
        if look.smooth == 1 {
            dirty = true
        } else {
            drawNow(nil)
        }
    }

    /// The picture onto the screen now (with what `cb` already holds).
    private func drawNow(_ given: MTLCommandBuffer?) {
        lock.lock()
        let away = suspended
        lock.unlock()
        guard !away, !failedOnce, renderer.hasPicture else {
            given?.commit()
            return
        }
        guard let cb = given ?? renderer.commands.makeCommandBuffer() else { return fail("no command buffer") }
        guard let drawable = metalLayer.nextDrawable() else {
            // None free in time (the screen is busy): the next picture or refresh draws
            watch(cb)
            cb.commit()
            return
        }
        do {
            blending = try renderer.draw(into: drawable.texture, look: look, refreshHz: refreshHz, now: CACurrentMediaTime(), cb: cb)
        } catch {
            cb.commit()
            return fail("\(error)")
        }
        cb.present(drawable)
        watch(cb)
        cb.commit()
    }

    /// A command buffer's end: an error other than the app being in the background ends this way.
    private func watch(_ cb: MTLCommandBuffer) {
        cb.addCompletedHandler { [weak self] cb in
            guard cb.status == .error, let e = cb.error as NSError? else { return }
            if e.domain == MTLCommandBufferErrorDomain && e.code == Int(MTLCommandBufferError.Code.notPermitted.rawValue) { return }
            self?.queue.async { self?.fail("the graphics chip: \(e.localizedDescription)") }
        }
    }

    private func fail(_ why: String) {
        guard !failedOnce else { return }
        failedOnce = true
        NSLog("ControlTogether picture: shown the plain way from now on (%@)", why)
        let done = onFail
        DispatchQueue.main.async { done() }
    }
}

/// The display link's target: it would keep the view otherwise.
private final class LinkTarget: NSObject {
    weak var view: MetalVideoView?

    @objc func tick(_ link: CADisplayLink) {
        guard let view else {
            link.invalidate()
            return
        }
        view.tick(link)
    }
}
