// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The game picture through the graphics chip, with Metal (the shaders in Video.metal), for the
// Quality presets "High quality" and "HQ + spatial" and for Smoother motion's "Blend pictures", as
// the Android app's GlVideo.kt. The decoder's picture (YCbCr, as VideoLayer decodes it on this way)
// is turned into RGB as it comes (with Settings › Picture's colours, where they change something),
// into the newest of three pictures of its own size; each draw puts it where GameVideoView's fit,
// zoom or stretch place it:
//  - Default: as the screen's own scaling would (bilinear), for Blend pictures alone
//  - High quality: a sharp bicubic scaler (Catmull-Rom)
//  - HQ + spatial: FSR 1's EASU into a picture of the part on the screen, then RCAS onto the
//    screen, when the picture is shown larger than it comes; else as High quality
//  - Blend pictures: the newest pictures, mixed at each of the screen's refreshes by how long the
//    newest has been there, the way "Blend with" says (the desktop's frame mixers); nothing waits
//    for a later picture: almost no delay
// Nothing here knows of views: GameVideo.swift draws into a CAMetalLayer with it. Not thread safe:
// one serial queue calls it.

import CoreGraphics
import CoreVideo
import Foundation
import Metal
import QuartzCore

/// How the picture is to be shown (GameVideoView's choices).
struct VideoLook: Equatable {
    /// "fit", "zoom" or "stretch".
    var fit = "fit"
    /// Zoom's amount, -1...4 (the page's zoomScale).
    var zoom = 0.0
    /// 0 Default, 1 High quality, 2 HQ + spatial.
    var quality = 0
    /// 0 Off, 1 Blend pictures.
    var smooth = 0
    /// Blend with: 0 Oversample, 1 Hermite, 2 Linear, 3 Cubic.
    var blend = 0
}

/**
 Settings › Picture's colours (the core's ct_picture_matrix) on the picture's R'G'B' as it is
 decoded: rgb = matrix * rgb + offset, then pow(max(rgb, 0), exponent).
 */
struct VideoColours: Equatable {
    /// The 3 x 3 matrix row by row, then the offset: 12 values.
    var matrix: [Float]
    var exponent: Float
}

/**
 Blend with: how much of each of the newest three pictures is shown, `since` seconds after the
 newest came (the desktop's frame mixers, libplacebo's, without waiting for a later picture).
 `refresh` is the screen's refresh period, `period` the pictures' (their usual distance), `pictures`
 how many there are (2 or 3). The weights (newest, the one before, the one before that) add up to
 1; `moving` while they still change from refresh to refresh.
 */
enum VideoMix {
    static func weights(blend: Int, since: Double, refresh: Double, period: Double, pictures: Int) -> (weights: SIMD3<Float>, moving: Bool) {
        if blend == 0 {
            // Oversample: the newest takes over within one refresh
            let a = max(0, min(1, since / max(0.001, refresh)))
            return (SIMD3(Float(a), Float(1 - a), 0), a < 1)
        }
        let t = max(0, min(1, since / max(0.001, period)))
        switch blend {
        case 1:
            // Hermite: smooth in and out
            let a = t * t * (3 - 2 * t)
            return (SIMD3(Float(a), Float(1 - a), 0), t < 1)
        case 2:
            // Linear
            return (SIMD3(Float(t), Float(1 - t), 0), t < 1)
        default:
            // Cubic (a B-spline over two pictures each side): the later picture is not there yet, so
            // the rest share its part
            let n = cubic(1 - t)
            let p = cubic(t)
            let b = pictures >= 3 ? cubic(1 + t) : 0
            let sum = n + p + b
            return (SIMD3(Float(n / sum), Float(p / sum), Float(b / sum)), t < 1)
        }
    }

    /// libplacebo's "cubic" frame mixer: the B-spline (B 1, C 0), two pictures wide each side.
    static func cubic(_ x: Double) -> Double {
        let x = abs(x)
        if x < 1 { return (3 * x * x * x - 6 * x * x + 4) / 6 }
        if x < 2 { return (2 - x) * (2 - x) * (2 - x) / 6 }
        return 0
    }
}

enum VideoPlace {
    /**
     Where the picture goes in a view of viewW x viewH: its box. Fit keeps its shape, Stretch fills,
     Zoom scales the fitted box by the page's zoomScale (it may reach beyond the view, which cuts it).
     */
    static func box(fit: String, zoom: Double, viewW: Double, viewH: Double, picW: Double, picH: Double) -> CGRect {
        if fit == "stretch" || picW <= 0 || picH <= 0 || viewW <= 0 || viewH <= 0 {
            return CGRect(x: 0, y: 0, width: viewW, height: viewH)
        }
        let sx = viewW / picW
        let sy = viewH / picH
        var s = min(sx, sy)
        if fit == "zoom" { s *= zoomScale(zoom, sx, sy) }
        let w = picW * s
        let h = picH * s
        return CGRect(x: (viewW - w) / 2, y: (viewH - h) / 2, width: w, height: h)
    }

    /**
     The page's zoomScale (web/js/app.js): from 0 up the fitted picture 1 + z times as large; towards
     -1 the black bars go, at -1 the picture covers the view.
     */
    static func zoomScale(_ z: Double, _ sx: Double, _ sy: Double) -> Double {
        let z = max(-1, min(4, z))
        guard sx > 0, sy > 0 else { return 1 }
        return z >= 0 ? 1 + z : 1 + (max(sx, sy) / min(sx, sy) - 1) * -z
    }
}

enum VideoRendererError: Error, CustomStringConvertible {
    case setup(String)
    case picture(String)

    var description: String {
        switch self {
        case .setup(let why): return "setting up: \(why)"
        case .picture(let why): return "a picture: \(why)"
        }
    }
}

final class VideoRenderer {
    /// Below this the picture is about as large as it comes: HQ + spatial draws it as High quality.
    static let minFactor = 1.05
    /// RCAS' sharpness: 0.2 stops below the most, as the page and the desktop app have it.
    static let sharpness = Float(pow(2.0, -0.2))
    /// What everything is drawn as (the screen's layer too).
    static let pixelFormat = MTLPixelFormat.bgra8Unorm

    let device: MTLDevice
    let commands: MTLCommandQueue
    private let cache: CVMetalTextureCache
    private let copy: MTLRenderPipelineState
    private let blendPass: MTLRenderPipelineState
    private let bilinear: MTLRenderPipelineState
    private let bicubic: MTLRenderPipelineState
    private let easu: MTLRenderPipelineState
    private let rcas: MTLRenderPipelineState
    private let maxSide = 8192

    // The three newest pictures as they came (ring[cur] the newest), when each came, and the usual
    // distance between them (0 before there are two)
    private var ring: [MTLTexture] = []
    private var cur = 0
    private var frames = 0
    private var arrived: [CFTimeInterval] = [0, 0, 0]
    private var period = 0.0
    // Blend pictures' mix of them, and EASU's picture of the part on the screen
    private var mixed: MTLTexture?
    private var mid: MTLTexture?

    /// The shaders from `library` (the app's default one, made from Video.metal).
    init(device: MTLDevice, library: MTLLibrary) throws {
        self.device = device
        guard let q = device.makeCommandQueue() else { throw VideoRendererError.setup("no command queue") }
        commands = q
        var c: CVMetalTextureCache?
        guard CVMetalTextureCacheCreate(kCFAllocatorDefault, nil, device, nil, &c) == kCVReturnSuccess, let c else {
            throw VideoRendererError.setup("no texture cache")
        }
        cache = c
        guard let vertex = library.makeFunction(name: "ct_video_vertex") else { throw VideoRendererError.setup("no vertex shader") }
        func pipeline(_ name: String) throws -> MTLRenderPipelineState {
            guard let fragment = library.makeFunction(name: name) else { throw VideoRendererError.setup("no shader \(name)") }
            let d = MTLRenderPipelineDescriptor()
            d.vertexFunction = vertex
            d.fragmentFunction = fragment
            d.colorAttachments[0].pixelFormat = Self.pixelFormat
            do {
                return try device.makeRenderPipelineState(descriptor: d)
            } catch {
                throw VideoRendererError.setup("\(name) not taken: \(error)")
            }
        }
        copy = try pipeline("ct_video_copy")
        blendPass = try pipeline("ct_video_blend")
        bilinear = try pipeline("ct_video_bilinear")
        bicubic = try pipeline("ct_video_bicubic")
        easu = try pipeline("ct_video_easu")
        rcas = try pipeline("ct_video_rcas")
    }

    /// A picture came: there is something to draw.
    var hasPicture: Bool { frames > 0 }

    /// The size of the pictures as they come now (0 x 0 before the first).
    var pictureSize: CGSize { ring.isEmpty ? .zero : CGSize(width: ring[0].width, height: ring[0].height) }

    // ---------------------------------------------------------------- a picture from the decoder

    /**
     The decoder's picture (two planes: Y, and Cb and Cr together; 8 or 10 bits) turned into RGB as
     the newest of our three pictures, as part of `cb`. The colours as the picture says (BT.709, BT.601
     or BT.2020; video or full range), then `colours` (nil: none) on them.
     */
    func take(_ pb: CVPixelBuffer, at time: CFTimeInterval, colours: VideoColours? = nil, cb: MTLCommandBuffer) throws {
        let type = CVPixelBufferGetPixelFormatType(pb)
        let full: Bool
        let lumaFormat: MTLPixelFormat
        let chromaFormat: MTLPixelFormat
        switch type {
        case kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange, kCVPixelFormatType_420YpCbCr8BiPlanarFullRange:
            full = type == kCVPixelFormatType_420YpCbCr8BiPlanarFullRange
            lumaFormat = .r8Unorm
            chromaFormat = .rg8Unorm
        case kCVPixelFormatType_420YpCbCr10BiPlanarVideoRange, kCVPixelFormatType_420YpCbCr10BiPlanarFullRange:
            full = type == kCVPixelFormatType_420YpCbCr10BiPlanarFullRange
            lumaFormat = .r16Unorm
            chromaFormat = .rg16Unorm
        default:
            throw VideoRendererError.picture("pixel format \(type) not known")
        }
        guard CVPixelBufferGetPlaneCount(pb) == 2 else { throw VideoRendererError.picture("not two planes") }
        let w = CVPixelBufferGetWidthOfPlane(pb, 0)
        let h = CVPixelBufferGetHeightOfPlane(pb, 0)
        guard w > 0, h > 0 else { throw VideoRendererError.picture("empty") }
        let luma = try texture(pb, plane: 0, format: lumaFormat)
        let chroma = try texture(pb, plane: 1, format: chromaFormat)

        // Our pictures at the size it comes (within what the chip takes)
        var rw = w
        var rh = h
        if rw > maxSide || rh > maxSide {
            let s = min(Double(maxSide) / Double(rw), Double(maxSide) / Double(rh))
            rw = max(1, Int(Double(rw) * s))
            rh = max(1, Int(Double(rh) * s))
        }
        if ring.count != 3 || ring[0].width != rw || ring[0].height != rh {
            ring = [try target(rw, rh), try target(rw, rh), try target(rw, rh)]
            mixed = nil
            frames = 0
            cur = 0
            period = 0
        }
        let next = frames == 0 ? 0 : (cur + 1) % 3
        var m = Self.yuvMatrix(Self.matrixKind(pb, height: h), full: full)
        if let colours { m = Self.adjusted(m, colours) }
        m.size = SIMD4<Float>(Float(rw), Float(rh), 0, 0)
        try pass(cb, into: ring[next], clear: false) { enc in
            enc.setRenderPipelineState(copy)
            enc.setFragmentTexture(CVMetalTextureGetTexture(luma), index: 0)
            enc.setFragmentTexture(CVMetalTextureGetTexture(chroma), index: 1)
            enc.setFragmentBytes(&m, length: MemoryLayout<Yuv>.stride, index: 0)
            enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
        }
        // The decoder's buffer and its textures stay until the chip is done with them
        cb.addCompletedHandler { _ in
            withExtendedLifetime((luma, chroma, pb)) {}
        }
        if frames > 0 {
            // The pictures' usual distance: a pause or a burst moves it only a little
            let gap = max(0.004, min(0.1, time - arrived[cur]))
            period = period == 0 ? gap : period * 0.9 + gap * 0.1
        }
        cur = next
        arrived[cur] = time
        if frames < 3 { frames += 1 }
        CVMetalTextureCacheFlush(cache, 0)
    }

    private func texture(_ pb: CVPixelBuffer, plane: Int, format: MTLPixelFormat) throws -> CVMetalTexture {
        var t: CVMetalTexture?
        let w = CVPixelBufferGetWidthOfPlane(pb, plane)
        let h = CVPixelBufferGetHeightOfPlane(pb, plane)
        let status = CVMetalTextureCacheCreateTextureFromImage(kCFAllocatorDefault, cache, pb, nil, format, w, h, plane, &t)
        guard status == kCVReturnSuccess, let t, CVMetalTextureGetTexture(t) != nil else {
            throw VideoRendererError.picture("plane \(plane) not on the graphics chip (\(status))")
        }
        return t
    }

    /// A picture of our own (8 bits a colour) that can be drawn into and read.
    private func target(_ w: Int, _ h: Int) throws -> MTLTexture {
        let d = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: Self.pixelFormat, width: w, height: h, mipmapped: false)
        d.usage = [.renderTarget, .shaderRead]
        d.storageMode = .private
        guard let t = device.makeTexture(descriptor: d) else { throw VideoRendererError.picture("no picture of \(w) x \(h)") }
        return t
    }

    // ---------------------------------------------------------------- the colours

    /// The rows of the YCbCr to RGB matrix, the picture's size, and the colours' exponent (Video.metal's CtVideoYuv).
    struct Yuv {
        var r = SIMD4<Float>(repeating: 0)
        var g = SIMD4<Float>(repeating: 0)
        var b = SIMD4<Float>(repeating: 0)
        var size = SIMD4<Float>(repeating: 0)
        /// x the exponent, y 1 where it is used.
        var curve = SIMD4<Float>(1, 0, 0, 0)
    }

    /// `colours`' matrix and offset folded into the YCbCr to RGB rows (one matrix, as the desktop's), its exponent after them.
    static func adjusted(_ yuv: Yuv, _ colours: VideoColours) -> Yuv {
        guard colours.matrix.count == 12 else { return yuv }
        let c = colours.matrix
        var out = yuv
        func row(_ i: Int) -> SIMD4<Float> {
            var v = yuv.r * c[i * 3] + yuv.g * c[i * 3 + 1] + yuv.b * c[i * 3 + 2]
            v.w += c[9 + i]
            return v
        }
        out.r = row(0)
        out.g = row(1)
        out.b = row(2)
        out.curve = SIMD4(colours.exponent, abs(colours.exponent - 1) > 0.0005 ? 1 : 0, 0, 0)
        return out
    }

    enum Matrix { case bt709, bt601, bt2020 }

    /// What the picture says of its colours; without a word, BT.709 for HD and BT.601 below it.
    static func matrixKind(_ pb: CVPixelBuffer, height: Int) -> Matrix {
        if let v = CVBufferCopyAttachment(pb, kCVImageBufferYCbCrMatrixKey, nil) as? String {
            if v == (kCVImageBufferYCbCrMatrix_ITU_R_601_4 as String) || v == (kCVImageBufferYCbCrMatrix_SMPTE_240M_1995 as String) {
                return .bt601
            }
            if v == (kCVImageBufferYCbCrMatrix_ITU_R_2020 as String) { return .bt2020 }
            if v == (kCVImageBufferYCbCrMatrix_ITU_R_709_2 as String) { return .bt709 }
        }
        return height > 576 ? .bt709 : .bt601
    }

    /// Y', Cb, Cr (as the texture reads them, 0...1) to R'G'B'.
    static func yuvMatrix(_ kind: Matrix, full: Bool) -> Yuv {
        let kr: Float
        let kb: Float
        switch kind {
        case .bt709: kr = 0.2126; kb = 0.0722
        case .bt601: kr = 0.299; kb = 0.114
        case .bt2020: kr = 0.2627; kb = 0.0593
        }
        let kg = 1 - kr - kb
        let ys: Float = full ? 1 : 255.0 / 219.0
        let yo: Float = full ? 0 : 16.0 / 255.0
        let cs: Float = full ? 1 : 255.0 / 224.0
        let co: Float = 128.0 / 255.0
        // R = Y + a Cr, G = Y - b Cb - c Cr, B = Y + d Cb (Y, Cb, Cr scaled and centred)
        let a = 2 * (1 - kr)
        let bb = 2 * kb * (1 - kb) / kg
        let c = 2 * kr * (1 - kr) / kg
        let d = 2 * (1 - kb)
        var m = Yuv()
        m.r = SIMD4(ys, 0, a * cs, -ys * yo - a * cs * co)
        m.g = SIMD4(ys, -bb * cs, -c * cs, -ys * yo + (bb + c) * cs * co)
        m.b = SIMD4(ys, d * cs, 0, -ys * yo - d * cs * co)
        return m
    }

    // ---------------------------------------------------------------- drawing

    /**
     The picture onto `out` as `look` places it, as part of `cb`: black around it. True while the
     mix still changes (Blend pictures): draw again at the next refresh.
     */
    @discardableResult
    func draw(into out: MTLTexture, look: VideoLook, refreshHz: Double, now: CFTimeInterval, cb: MTLCommandBuffer) throws -> Bool {
        var src: MTLTexture? = frames > 0 ? ring[cur] : nil
        var blending = false
        if look.smooth == 1 && frames >= 2 {
            let refresh = 1 / max(20, min(500, refreshHz))
            let mix = VideoMix.weights(blend: look.blend, since: now - arrived[cur], refresh: refresh,
                                       period: period > 0 ? period : refresh, pictures: frames)
            blending = mix.moving
            if mix.weights.x < 1 {
                if mixed == nil { mixed = try target(ring[0].width, ring[0].height) }
                let previous = ring[(cur + 2) % 3]
                let before = frames >= 3 ? ring[(cur + 1) % 3] : previous
                var u = SIMD4<Float>(mix.weights.x, mix.weights.y, frames >= 3 ? mix.weights.z : 0, 0)
                try pass(cb, into: mixed!, clear: false) { enc in
                    enc.setRenderPipelineState(blendPass)
                    enc.setFragmentTexture(ring[cur], index: 0)
                    enc.setFragmentTexture(previous, index: 1)
                    enc.setFragmentTexture(before, index: 2)
                    enc.setFragmentBytes(&u, length: MemoryLayout<SIMD4<Float>>.stride, index: 0)
                    enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
                }
                src = mixed
            }
        }
        guard let src else {
            try pass(cb, into: out, clear: true) { _ in }
            return false
        }
        try scale(src, look: look, out: out, cb: cb)
        return blending
    }

    /// The picture onto the screen at its place there: only the part on the screen is worked out.
    private func scale(_ src: MTLTexture, look: VideoLook, out: MTLTexture, cb: MTLCommandBuffer) throws {
        let w = out.width
        let h = out.height
        let box = VideoPlace.box(fit: look.fit, zoom: look.zoom, viewW: Double(w), viewH: Double(h),
                                 picW: Double(src.width), picH: Double(src.height))
        let ox = Double(box.minX), oy = Double(box.minY), ow = Double(box.width), oh = Double(box.height)
        let x0 = max(0, Int(floor(ox)))
        let y0 = max(0, Int(floor(oy)))
        let x1 = min(w, Int(ceil(ox + ow)))
        let y1 = min(h, Int(ceil(oy + oh)))
        guard x1 > x0, y1 > y0, ow > 0, oh > 0 else {
            try pass(cb, into: out, clear: true) { _ in }
            return
        }
        let vw = x1 - x0
        let vh = y1 - y0
        let viewport = MTLViewport(originX: Double(x0), originY: Double(y0), width: Double(vw), height: Double(vh), znear: 0, zfar: 1)
        let larger = min(ow / Double(src.width), oh / Double(src.height)) >= Self.minFactor
        if look.quality == 2 && larger && vw <= maxSide && vh <= maxSide {
            // EASU into a picture of the part on the screen...
            if mid == nil || mid!.width != vw || mid!.height != vh { mid = try target(vw, vh) }
            let part = mid!
            var e = SIMD4<Float>(Float(Double(x0) - ox), Float(Double(y0) - oy), Float(ow), Float(oh))
            try pass(cb, into: part, clear: false) { enc in
                enc.setRenderPipelineState(easu)
                enc.setFragmentTexture(src, index: 0)
                enc.setFragmentBytes(&e, length: MemoryLayout<SIMD4<Float>>.stride, index: 0)
                enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
            }
            // ...then RCAS onto the screen
            var r = SIMD4<Float>(Float(x0), Float(y0), Self.sharpness, 0)
            try pass(cb, into: out, clear: true) { enc in
                enc.setRenderPipelineState(rcas)
                enc.setViewport(viewport)
                enc.setFragmentTexture(part, index: 0)
                enc.setFragmentBytes(&r, length: MemoryLayout<SIMD4<Float>>.stride, index: 0)
                enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
            }
        } else {
            let p = look.quality >= 1 ? bicubic : bilinear
            var b = SIMD4<Float>(Float(ox), Float(oy), Float(ow), Float(oh))
            try pass(cb, into: out, clear: true) { enc in
                enc.setRenderPipelineState(p)
                enc.setViewport(viewport)
                enc.setFragmentTexture(src, index: 0)
                enc.setFragmentBytes(&b, length: MemoryLayout<SIMD4<Float>>.stride, index: 0)
                enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
            }
        }
    }

    /// One pass into `into` (cleared to black first, or drawn over whole).
    private func pass(_ cb: MTLCommandBuffer, into: MTLTexture, clear: Bool, _ body: (MTLRenderCommandEncoder) -> Void) throws {
        let d = MTLRenderPassDescriptor()
        d.colorAttachments[0].texture = into
        d.colorAttachments[0].loadAction = clear ? .clear : .dontCare
        d.colorAttachments[0].clearColor = MTLClearColor(red: 0, green: 0, blue: 0, alpha: 1)
        d.colorAttachments[0].storeAction = .store
        guard let enc = cb.makeRenderCommandEncoder(descriptor: d) else { throw VideoRendererError.picture("no encoder") }
        body(enc)
        enc.endEncoding()
    }
}
