// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Settings › Picture › Rendering and Your screen, as the desktop's: the quality preset, the custom
// renderer settings (libplacebo's options by their own names, as the desktop keeps them), vertical
// sync, frame delivery, smoother motion, and what this screen is. The core's renderer (ctrender.h:
// libplacebo on Vulkan through MoltenVK, Metal underneath) draws the decoded pictures onto a
// CAMetalLayer over the display layer. While the settings ask for nothing (the Fast preset, Direct,
// the rest on Auto and the colours as they are), the display layer shows the stream itself, as
// before: HDR as the stream has it, the least delay.

import CTCore
import Foundation
import QuartzCore
import SwiftUI
import UIKit

/// The settings, kept with the app's other settings (UserDefaults: a setting set holds them too).
enum RenderSettings {
    private static var d: UserDefaults { .standard }

    /// The desktop's quality presets, in its order (ctrender.h's names).
    static let presetValues = ["fast", "default", "high_quality", "high_quality_spatial", "high_quality_advanced_spatial", "custom"]
    static let presetNames = ["Fast", "Default", "High quality", "HQ + spatial", "HQ + advanced spatial", "Custom"]
    static let fast = 0, highQuality = 2, custom = 5
    /// Blend with: the desktop's frame mixers (its None is Smoother motion's Off).
    static let mixerValues = ["oversample", "hermite", "linear", "cubic"]
    static let mixerNames = ["Oversample", "Hermite", "Linear", "Cubic"]

    /// Whether this build has the renderer (libplacebo).
    static let available = ct_render_available() != 0

    private static func int(_ key: String, _ def: Int) -> Int { d.object(forKey: key) as? Int ?? def }
    private static func put(_ key: String, _ v: Any) { d.set(v, forKey: key); changed() }

    /// Quality preset: High quality, as the desktop's.
    static var preset: Int { get { min(max(int("render_preset", highQuality), 0), custom) } set { put("render_preset", newValue) } }
    /// Vertical sync: off, as the desktop's.
    static var vsync: Bool { get { d.bool(forKey: "render_vsync") } set { put("render_vsync", newValue) } }
    /// Frame delivery: Direct (false, the desktop's) or Frame queue.
    static var frameQueue: Bool { get { d.bool(forKey: "render_frame_queue") } set { put("render_frame_queue", newValue) } }
    /// Smoother motion: 0 Off, 1 Blend pictures, 2 Generate pictures.
    static var smooth: Int { get { min(max(int("render_smooth", 0), 0), 2) } set { put("render_smooth", newValue) } }
    /// Blend with: Oversample (where none was chosen, as the desktop's), Hermite, Linear, Cubic.
    static var mixer: Int { get { min(max(int("render_mixer", 0), 0), 3) } set { put("render_mixer", newValue) } }
    /// Your screen: libplacebo's primaries and transfer (0 Auto), nits (0 Auto), n:1 (0 Auto, -1 infinite).
    static var colourSpace: Int { get { int("render_target_prim", 0) } set { put("render_target_prim", newValue) } }
    static var brightnessCurve: Int { get { int("render_target_trc", 0) } set { put("render_target_trc", newValue) } }
    static var peak: Int { get { int("render_target_peak", 0) } set { put("render_target_peak", newValue) } }
    static var contrast: Int { get { int("render_target_contrast", 0) } set { put("render_target_contrast", newValue) } }

    /// One of the custom renderer settings as written, or nil while none was.
    static func placebo(_ key: String) -> String? { d.string(forKey: "placebo.\(key)") }

    static func placeboAll() -> [String: String] {
        var out: [String: String] = [:]
        for (k, v) in d.dictionaryRepresentation() where k.hasPrefix("placebo.") {
            if let s = v as? String { out[String(k.dropFirst(8))] = s }
        }
        return out
    }

    /// Writes one (nil removes it: the desktop's "Custom" of a preset).
    static func setPlacebo(_ key: String, _ value: String?) {
        if let value { d.set(value, forKey: "placebo.\(key)") } else { d.removeObject(forKey: "placebo.\(key)") }
        changed()
    }

    /// Once: the guest view's own Quality preset, Smoother motion and Blend with of earlier builds
    /// (video_quality, smooth_motion, blend_with) into these, by their names, then gone.
    static func migrate() {
        let old = ["video_quality", "smooth_motion", "blend_with"]
        guard old.contains(where: { d.object(forKey: $0) != nil }) else { return }
        // Its Default, High quality and HQ + spatial are the desktop's presets of those names
        if let q = d.object(forKey: "video_quality") as? Int, d.object(forKey: "render_preset") == nil {
            d.set(q == 1 ? highQuality : q == 2 ? 3 : 1, forKey: "render_preset")
        }
        if let s = d.object(forKey: "smooth_motion") as? Int, d.object(forKey: "render_smooth") == nil {
            d.set(min(max(s, 0), 1), forKey: "render_smooth")
        }
        if let b = d.object(forKey: "blend_with") as? Int, d.object(forKey: "render_mixer") == nil {
            d.set(min(max(b, 0), 3), forKey: "render_mixer")
        }
        old.forEach { d.removeObject(forKey: $0) }
    }

    /// The desktop's first start writes these; so does this app's, once.
    static func seed() {
        guard !d.bool(forKey: "render_seeded") else { return }
        if let data = String(cString: ct_render_options(0)).data(using: .utf8),
           let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any], let seed = o["seed"] as? [String: String] {
            for (k, v) in seed where d.object(forKey: "placebo.\(k)") == nil { d.set(v, forKey: "placebo.\(k)") }
        }
        d.set(true, forKey: "render_seeded")
        changed()
    }

    /// The settings as the core reads them (ctrender.h), the Colour settings with them.
    static func text() -> String {
        var t = "preset=\(presetValues[preset])\nvsync=\(vsync ? "yes" : "no")\nframe_queue=\(frameQueue ? "yes" : "no")\n"
        t += "smooth_motion=\(smooth)\nframe_mixer=\(mixerValues[mixer])\n"
        t += "target_prim=\(colourSpace)\ntarget_trc=\(brightnessCurve)\ntarget_peak=\(peak)\ntarget_contrast=\(contrast)\n"
        if PictureSettings.colours && PictureSettings.preset == 0 {
            t += "colours=yes\nbrightness=\(PictureSettings.brightness)\ncontrast=\(PictureSettings.contrast)\n"
            t += "saturation=\(PictureSettings.saturation)\nhue=\(PictureSettings.hue)\ngamma=\(PictureSettings.gamma)\n"
            t += "temperature=\(PictureSettings.temperature)\n"
        }
        for (k, v) in placeboAll().sorted(by: { $0.key < $1.key }) { t += "placebo.\(k)=\(v)\n" }
        return t
    }

    // ---- What the picture's stage reads (from its own queues): the text and whether it asks for the renderer

    private static let lock = NSLock()
    private static var current: (text: String, wanted: Bool, version: Int) = ("", false, 0)
    private static var failed = false

    /// The settings changed (here or in Picture.swift's colours): the renderer takes them at once.
    static func changed() {
        let t = text()
        let wanted = available && ct_render_direct(t) == 0
        lock.lock()
        current = (t, wanted, current.version + 1)
        lock.unlock()
    }

    static func snapshot() -> (text: String, wanted: Bool, version: Int) {
        lock.lock()
        let c = current
        lock.unlock()
        if c.version != 0 { return c }
        // The first use: earlier builds' keys moved over, the desktop's first-start values written
        migrate()
        seed()
        changed()
        lock.lock()
        defer { lock.unlock() }
        return current
    }

    /// Whether the renderer draws the picture now: the settings ask for it and it has not failed here.
    static var wanted: Bool {
        let s = snapshot()
        lock.lock()
        defer { lock.unlock() }
        return s.wanted && !failed
    }

    /// The renderer failed on this device: the picture goes on as before, for as long as the app runs.
    static func fail() {
        lock.lock()
        failed = true
        lock.unlock()
    }

    /**
     The system gave the renderer no HDR surface here: an HDR picture on a screen that shows HDR goes
     to the display layer (HDR kept) for as long as the app runs.
     */
    static var noHdr: Bool {
        lock.lock()
        defer { lock.unlock() }
        return hdrless
    }
    private static var hdrless = false
    static func setNoHdr() {
        lock.lock()
        let was = hdrless
        hdrless = true
        lock.unlock()
        if !was { NSLog("ControlTogether renderer: no HDR surface here: HDR pictures go to the screen as the system shows them (HDR kept)") }
    }

    /// What the settings add to each picture's delay, in milliseconds, for a stream at `fps` (a guide).
    static func delayMs(fps: Double = 60, hz: Double = Double(UIScreen.main.maximumFramesPerSecond)) -> Double {
        ct_render_added_delay_ms(text(), fps, hz)
    }

    // ---- The custom renderer settings' pages (the core's, ctrender.h)

    struct Row { let kind, key, title, text, def, when: String; let choices: [(label: String, value: String)]; let from, to, step: Double; let decimals: Int }
    struct Group { let title, text: String; let rows: [Row] }
    struct Section { let title: String; let groups: [Group] }
    struct Page { let id, title: String; let sections: [Section] }

    static let pages: [Page] = {
        guard let data = String(cString: ct_render_options(0)).data(using: .utf8),
              let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any], let pages = o["pages"] as? [[String: Any]] else { return [] }
        return pages.map { p in
            Page(id: p["id"] as? String ?? "", title: p["title"] as? String ?? "", sections: (p["sections"] as? [[String: Any]] ?? []).map { s in
                Section(title: s["title"] as? String ?? "", groups: (s["groups"] as? [[String: Any]] ?? []).map { g in
                    Group(title: g["title"] as? String ?? "", text: g["text"] as? String ?? "", rows: (g["rows"] as? [[String: Any]] ?? []).map { r in
                        Row(kind: r["kind"] as? String ?? "", key: r["key"] as? String ?? "", title: r["title"] as? String ?? "",
                            text: r["text"] as? String ?? "", def: r["default"] as? String ?? "", when: r["when"] as? String ?? "",
                            choices: (r["choices"] as? [[String]] ?? []).compactMap { $0.count == 2 ? (label: $0[0], value: $0[1]) : nil },
                            from: (r["from"] as? NSNumber)?.doubleValue ?? 0, to: (r["to"] as? NSNumber)?.doubleValue ?? 0,
                            step: (r["step"] as? NSNumber)?.doubleValue ?? 1, decimals: (r["decimals"] as? NSNumber)?.intValue ?? 0)
                    })
                })
            })
        }
    }()

    /// Each key's value shown while none was written (the desktop's getter's default).
    static let defaults: [String: String] = {
        var out: [String: String] = [:]
        for p in pages { for s in p.sections { for g in s.groups { for r in g.rows where !r.key.isEmpty && r.kind != "open" && r.kind != "link" {
            out[r.key] = r.def
        } } } }
        return out
    }()

    /// Whether a row is shown: "key=a|b;other!=c", each by the value shown.
    static func shown(_ rule: String, _ value: (String) -> String) -> Bool {
        rule.split(separator: ";").allSatisfy { part in
            let p = String(part)
            let not = p.contains("!=")
            let pieces = p.components(separatedBy: not ? "!=" : "=")
            let now = value(pieces[0])
            let match = (pieces.count > 1 ? pieces[1] : "").split(separator: "|", omittingEmptySubsequences: false).contains { String($0) == now }
            return not ? !match : match
        }
    }

    /// The tests' way in (mobile.yml's --render-test): "fast", "hq" or "linear" (Fast, Your screen's curve on Linear).
    static func testSetup(_ which: String) {
        preset = which == "hq" ? highQuality : fast
        vsync = false
        frameQueue = false
        smooth = 0
        colourSpace = 0
        brightnessCurve = which == "linear" ? 3 : 0
        peak = 0
        contrast = 0
        PictureSettings.colours = false
        changed()
    }
}

/**
 * The renderer on a CAMetalLayer: each decoded picture (NV12, or 10 bits for HDR) as it comes
 * (Direct), or at each refresh of the screen (Frame queue, Smoother motion: a display link). Every
 * call into the core on its own queue.
 */
final class PictureRenderer {
    let layer: CAMetalLayer
    /// It failed: the picture goes back to the display layer (on the main thread).
    var onFailed: (() -> Void)?

    private let queue = DispatchQueue(label: "ct.render", qos: .userInteractive)
    private var r: OpaquePointer?
    private var version = -1
    private var paced = false
    private var failures = 0
    private var colour: ct_video_color?
    // Set on the main thread, read on the queue
    private let lock = NSLock()
    private var pixels = (width: 0, height: 0)
    private var hz = 60.0
    private var placed = (fit: Int32(CT_RENDER_FIT), zoom: 0.0)
    /// The screen shows HDR (EDR headroom above 1), as last asked (on the queue).
    private var edr = false
    private var link: CADisplayLink?
    private var ticking = false

    init(layer: CAMetalLayer) {
        self.layer = layer
        layer.isOpaque = true
        layer.backgroundColor = UIColor.black.cgColor
        layer.framebufferOnly = false
        _ = Self.logger
    }

    deinit {
        // Every block on the queue holds this renderer: none runs any more
        if let l = link { DispatchQueue.main.async { l.invalidate() } }
        if let r { ct_render_free(r) }
    }

    private static let logger: Void = {
        ct_render_set_logger { line in
            if let line { NSLog("ControlTogether %@", String(cString: line)) }
        }
    }()

    var active: Bool { queue.sync { r != nil } }

    /// Makes the renderer on the layer; false where it cannot draw here.
    func start(colour: ct_video_color?) -> Bool {
        queue.sync {
            if r == nil {
                r = ct_render_new_metal(Unmanaged.passUnretained(layer).toOpaque())
                version = -1
                failures = 0
            }
            self.colour = colour
            if let r {
                if var c = colour { ct_render_colour(r, &c) } else { ct_render_colour(r, nil) }
                NSLog("ControlTogether renderer: drawing the picture")
            }
            return r != nil
        }
    }

    func stop() {
        queue.sync {
            if let r { ct_render_free(r) }
            r = nil
        }
        DispatchQueue.main.async { [weak self] in self?.setPaced(false) }
    }

    /// The layer's size on the screen, in pixels (the main thread's).
    func resize(width: Int, height: Int) {
        lock.lock()
        pixels = (width, height)
        lock.unlock()
        CATransaction.begin()
        CATransaction.setDisableActions(true)
        layer.drawableSize = CGSize(width: width, height: height)
        CATransaction.commit()
    }

    /// Fit, Zoom or Stretch ("fit", "zoom", "stretch") and Zoom's amount (-1...4), as the game view's: the
    /// renderer places the picture in the whole layer, drawn again at once.
    func place(fit: String, zoom: Double) {
        let f = fit == "zoom" ? Int32(CT_RENDER_ZOOM) : fit == "stretch" ? Int32(CT_RENDER_STRETCH) : Int32(CT_RENDER_FIT)
        let z = zoom.isFinite ? max(-1, min(4, zoom)) : 0
        lock.lock()
        let same = placed.fit == f && placed.zoom == z
        placed = (f, z)
        lock.unlock()
        if same { return }
        queue.async { [self] in
            guard let r else { return }
            apply(r)
            if !paced { draw(r) }
        }
    }

    /// A decoded picture: copied into the renderer, drawn at once unless it waits for the refresh.
    func push(_ buffer: CVPixelBuffer) {
        queue.async { [self] in
            guard let r else { return }
            apply(r)
            let format = CVPixelBufferGetPixelFormatType(buffer)
            let bits: Int32 = format == kCVPixelFormatType_420YpCbCr10BiPlanarVideoRange || format == kCVPixelFormatType_420YpCbCr10BiPlanarFullRange ? 10 : 8
            let full: Int32 = format == kCVPixelFormatType_420YpCbCr8BiPlanarFullRange || format == kCVPixelFormatType_420YpCbCr10BiPlanarFullRange ? 1 : 0
            CVPixelBufferLockBaseAddress(buffer, .readOnly)
            var pushed: Int32 = -1
            if let y = CVPixelBufferGetBaseAddressOfPlane(buffer, 0), let uv = CVPixelBufferGetBaseAddressOfPlane(buffer, 1) {
                pushed = ct_render_push_nv12(r, y, CVPixelBufferGetBytesPerRowOfPlane(buffer, 0), uv, CVPixelBufferGetBytesPerRowOfPlane(buffer, 1),
                                             Int32(CVPixelBufferGetWidth(buffer)), Int32(CVPixelBufferGetHeight(buffer)), bits, full, CACurrentMediaTime())
            }
            CVPixelBufferUnlockBaseAddress(buffer, .readOnly)
            if pushed < 0 { failed(); return }
            if !paced { draw(r) }
        }
    }

    /// The settings and the screen, when they changed (on the queue).
    private func apply(_ r: OpaquePointer) {
        let s = RenderSettings.snapshot()
        if s.version != version {
            version = s.version
            ct_render_set(r, s.text)
            let now = ct_render_paced(r) != 0
            if now != paced {
                paced = now
                DispatchQueue.main.async { [weak self] in self?.setPaced(now) }
            }
        }
        lock.lock()
        let p = pixels, rate = hz, where_ = placed
        lock.unlock()
        ct_render_place(r, where_.fit, where_.zoom)
        // HDR: the core asks the swapchain for the stream's colours; the screen's headroom times SDR's white as its peak
        let headroom = Double(UIScreen.main.potentialEDRHeadroom)
        edr = headroom > 1
        ct_render_screen(r, Int32(p.width), Int32(p.height), rate, headroom > 1 ? 1 : 0, headroom > 1 ? Float(headroom * 100) : 0)
    }

    private func draw(_ r: OpaquePointer) {
        let drawn = ct_render_draw(r, CACurrentMediaTime())
        if drawn < 0 { failed() } else if drawn > 0 {
            failures = 0
            // An HDR picture on a screen that shows HDR, gone out in SDR: the display layer keeps HDR (Picture.swift)
            if edr, (colour?.hdr ?? 0) != 0, ct_render_output_hdr(r) == 0 { RenderSettings.setNoHdr() }
        }
    }

    private func failed() {
        failures += 1
        guard failures >= 3, let r else { return }
        NSLog("ControlTogether renderer: it failed here: the picture goes on as before")
        ct_render_free(r)
        self.r = nil
        RenderSettings.fail()
        DispatchQueue.main.async { [weak self] in
            self?.setPaced(false)
            self?.onFailed?()
        }
    }

    // ---- At each refresh (Frame queue, Smoother motion)

    private final class Tick: NSObject {
        weak var owner: PictureRenderer?
        @objc func fire(_ link: CADisplayLink) { owner?.tick(link) }
    }

    private func setPaced(_ on: Bool) {
        if on && link == nil {
            let t = Tick()
            t.owner = self
            let l = CADisplayLink(target: t, selector: #selector(Tick.fire(_:)))
            let most = Float(UIScreen.main.maximumFramesPerSecond)
            l.preferredFrameRateRange = CAFrameRateRange(minimum: min(60, most), maximum: most, preferred: most)
            l.add(to: .main, forMode: .common)
            link = l
        } else if !on, let l = link {
            l.invalidate()
            link = nil
        }
    }

    private func tick(_ link: CADisplayLink) {
        let period = link.targetTimestamp - link.timestamp
        if period > 0.001 {
            lock.lock()
            hz = 1 / period
            lock.unlock()
        }
        guard !ticking else { return } // the last refresh's drawing is still under way
        // iOS gives the graphics chip no work in the background: a drawing there would count as failed
        guard UIApplication.shared.applicationState != .background else { return }
        ticking = true
        queue.async { [self] in
            if let r, paced {
                apply(r)
                draw(r)
            }
            DispatchQueue.main.async { self.ticking = false }
        }
    }
}

// ---- The tests' picture (mobile.yml): the renderer on a test pattern, without a session

/// SMPTE-like colour bars in NV12, drawn by the renderer with the settings of `--render-test`.
struct RenderTestView: UIViewRepresentable {
    /// `--render-test fast|hq|linear`: the settings set for it, once.
    static let which: String? = {
        let a = CommandLine.arguments
        guard let i = a.firstIndex(of: "--render-test"), i + 1 < a.count else { return nil }
        RenderSettings.seed()
        RenderSettings.testSetup(a[i + 1])
        return a[i + 1]
    }()

    final class Host: UIView {
        let metal = CAMetalLayer()
        var renderer: PictureRenderer?
        private var timer: Timer?

        override init(frame: CGRect) {
            super.init(frame: frame)
            backgroundColor = .black
            layer.addSublayer(metal)
        }

        required init?(coder: NSCoder) { fatalError() }

        override func layoutSubviews() {
            super.layoutSubviews()
            let scale = window?.screen.scale ?? UIScreen.main.scale
            metal.frame = bounds
            metal.contentsScale = scale
            guard bounds.width > 0 else { return }
            if renderer == nil {
                let r = PictureRenderer(layer: metal)
                let ok = r.start(colour: nil)
                NSLog("ControlTogether renderer test: %@", ok ? "the renderer draws here" : "no renderer here")
                renderer = ok ? r : nil
                let bars = Self.bars()
                timer = Timer.scheduledTimer(withTimeInterval: 1.0 / 30, repeats: true) { [weak self] _ in
                    if let bars { self?.renderer?.push(bars) }
                }
            }
            renderer?.resize(width: Int(bounds.width * scale), height: Int(bounds.height * scale))
        }

        /// 1280×720, seven bars (75 % white, yellow, cyan, green, magenta, red, blue), limited range BT.709.
        static func bars() -> CVPixelBuffer? {
            let w = 1280, h = 720
            var buffer: CVPixelBuffer?
            let attributes = [kCVPixelBufferIOSurfacePropertiesKey: [:] as [String: Any]] as CFDictionary
            guard CVPixelBufferCreate(nil, w, h, kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange, attributes, &buffer) == kCVReturnSuccess,
                  let buffer else { return nil }
            let colours: [(Double, Double, Double)] = [(0.75, 0.75, 0.75), (0.75, 0.75, 0), (0, 0.75, 0.75), (0, 0.75, 0),
                                                       (0.75, 0, 0.75), (0.75, 0, 0), (0, 0, 0.75)]
            func yuv(_ c: (Double, Double, Double)) -> (UInt8, UInt8, UInt8) {
                let y = 0.2126 * c.0 + 0.7152 * c.1 + 0.0722 * c.2
                let cb = (c.2 - y) / 1.8556, cr = (c.0 - y) / 1.5748
                return (UInt8(16 + 219 * y), UInt8(128 + 224 * cb), UInt8(128 + 224 * cr))
            }
            CVPixelBufferLockBaseAddress(buffer, [])
            if let yp = CVPixelBufferGetBaseAddressOfPlane(buffer, 0)?.assumingMemoryBound(to: UInt8.self),
               let uvp = CVPixelBufferGetBaseAddressOfPlane(buffer, 1)?.assumingMemoryBound(to: UInt8.self) {
                let ys = CVPixelBufferGetBytesPerRowOfPlane(buffer, 0), uvs = CVPixelBufferGetBytesPerRowOfPlane(buffer, 1)
                for x in 0..<w {
                    let v = yuv(colours[min(6, x * 7 / w)])
                    for row in 0..<h { yp[row * ys + x] = v.0 }
                    if x % 2 == 0 {
                        for row in 0..<(h / 2) {
                            uvp[row * uvs + x] = v.1
                            uvp[row * uvs + x + 1] = v.2
                        }
                    }
                }
            }
            CVPixelBufferUnlockBaseAddress(buffer, [])
            return buffer
        }
    }

    func makeUIView(context: Context) -> Host { Host() }
    func updateUIView(_ uiView: Host, context: Context) {}
}
