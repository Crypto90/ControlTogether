// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The game picture for the live stream (LivePicture.swift): decoded once, apart from the screen's, for
// both pictures of the stream, and drawn into each where it goes there. In the wide one all of it, black
// where the shapes differ; in the upright one where the stream's page says (LivePlaces.swift
// LiveShape, web/js/live/bridge.js 'upright-game'): cut to its place, over a blurred and darker copy of
// itself. The rules of the cut are the core's (ctlive.h ct_live_game_cut), the same as the Android
// app's. Nothing of iOS alone in here: scripts/live-check.sh draws with it on any Mac.

import CoreImage
import CoreMedia
import CoreVideo
import CTCore
import Foundation
import ImageIO
import VideoToolbox

/// The game as this player gets it (ct_live_callbacks.video_*, the core's threads), decoded (VTDecompressionSession, BGRA).
final class LiveGame {
    private let decodeQueue = DispatchQueue(label: "ct.live.decode")
    // On decodeQueue
    private var format: CMVideoFormatDescription?
    private var formatKey = Data()
    private var decoder: VTDecompressionSession?
    private var hevc = false
    private var needKey = true
    // The newest decoded picture (with gameLock)
    private let gameLock = NSLock()
    private var game: CVPixelBuffer?
    private let stillLock = NSLock()
    private var wantStill: ((Data?) -> Void)?

    /// The newest picture; nil before the first one.
    var picture: CVPixelBuffer? {
        gameLock.lock()
        defer { gameLock.unlock() }
        return game
    }

    func stop() {
        decodeQueue.sync {
            if let d = decoder { VTDecompressionSessionInvalidate(d) }
            decoder = nil
            format = nil
        }
        gameLock.lock()
        game = nil
        gameLock.unlock()
        still(nil)
    }

    /// A still of the game for the scenes (JPEG, 640 x 360): the next picture decoded.
    func still(_ done: ((Data?) -> Void)?) {
        stillLock.lock()
        let before = wantStill
        wantStill = done
        stillLock.unlock()
        before?(nil)
    }

    // ---- the game picture, from the core (its threads)

    func config(codec: Int32, data: Data) {
        decodeQueue.async { [self] in
            hevc = codec != Int32(CT_CODEC_H264)
            makeFormat(data)
            needKey = true
        }
    }

    func frame(_ data: Data, key: Bool) {
        decodeQueue.async { [self] in
            if key { makeFormat(data) }
            guard let format else { return }
            if needKey && !key { return }
            if decoder == nil && !makeDecoder(format) { return }
            guard let decoder, let sample = sampleBuffer(lengthPrefixed(data), format: format) else { return }
            needKey = false
            let status = VTDecompressionSessionDecodeFrame(decoder, sampleBuffer: sample, flags: [], infoFlagsOut: nil) { [weak self] status, _, buffer, _, _ in
                guard let self else { return }
                if status == noErr, let buffer {
                    self.gameLock.lock()
                    self.game = buffer
                    self.gameLock.unlock()
                    self.takeStill(buffer)
                }
            }
            if status != noErr {
                // The decoder went away (the background) or the picture was not one it could read
                VTDecompressionSessionInvalidate(decoder)
                self.decoder = nil
                needKey = true
                ct_live_want_game_keyframe()
            }
        }
    }

    private func takeStill(_ buffer: CVPixelBuffer) {
        stillLock.lock()
        let done = wantStill
        wantStill = nil
        stillLock.unlock()
        guard let done else { return }
        DispatchQueue.global().async { done(LiveGame.jpeg(buffer, width: 640, height: 360)) }
    }

    /// A picture as JPEG, all of it, black where the shapes differ.
    static func jpeg(_ buffer: CVPixelBuffer, width: Int, height: Int) -> Data? {
        var image: CGImage?
        VTCreateCGImageFromCVPixelBuffer(buffer, options: nil, imageOut: &image)
        guard let image, let ctx = CGContext(data: nil, width: width, height: height, bitsPerComponent: 8, bytesPerRow: 0, space: CGColorSpaceCreateDeviceRGB(),
                                             bitmapInfo: CGImageAlphaInfo.noneSkipFirst.rawValue | CGBitmapInfo.byteOrder32Little.rawValue) else { return nil }
        ctx.interpolationQuality = .high
        ctx.setFillColor(red: 0, green: 0, blue: 0, alpha: 1)
        ctx.fill(CGRect(x: 0, y: 0, width: width, height: height))
        let w = CGFloat(image.width), h = CGFloat(image.height)
        let s = min(CGFloat(width) / w, CGFloat(height) / h)
        ctx.draw(image, in: CGRect(x: (CGFloat(width) - w * s) / 2, y: (CGFloat(height) - h * s) / 2, width: w * s, height: h * s))
        let out = NSMutableData()
        guard let made = ctx.makeImage(), let to = CGImageDestinationCreateWithData(out, "public.jpeg" as CFString, 1, nil) else { return nil }
        CGImageDestinationAddImage(to, made, [kCGImageDestinationLossyCompressionQuality as String: 0.8] as CFDictionary)
        return CGImageDestinationFinalize(to) ? out as Data : nil
    }

    private func makeDecoder(_ format: CMVideoFormatDescription) -> Bool {
        let attributes: [String: Any] = [
            kCVPixelBufferPixelFormatTypeKey as String: NSNumber(value: kCVPixelFormatType_32BGRA),
            kCVPixelBufferIOSurfacePropertiesKey as String: [String: Any](),
        ]
        var made: VTDecompressionSession?
        guard VTDecompressionSessionCreate(allocator: nil, formatDescription: format, decoderSpecification: nil,
                                           imageBufferAttributes: attributes as CFDictionary, outputCallback: nil,
                                           decompressionSessionOut: &made) == noErr, let made else { return false }
        VTSessionSetProperty(made, key: kVTDecompressionPropertyKey_RealTime, value: kCFBooleanTrue)
        decoder = made
        return true
    }

    // ---- Annex B of the game picture, for the decoder (decodeQueue)

    private func nalUnits(_ data: Data) -> [Data] {
        var units: [Data] = []
        let b = [UInt8](data)
        var i = 0
        var start = -1
        while i + 2 < b.count {
            if b[i] == 0 && b[i + 1] == 0 && (b[i + 2] == 1 || (i + 3 < b.count && b[i + 2] == 0 && b[i + 3] == 1)) {
                let codeLength = b[i + 2] == 1 ? 3 : 4
                if start >= 0 { units.append(Data(b[start..<i])) }
                i += codeLength
                start = i
            } else {
                i += 1
            }
        }
        if start >= 0 && start < b.count { units.append(Data(b[start...])) }
        return units.filter { !$0.isEmpty }
    }

    private func type(of unit: Data) -> Int {
        guard let first = unit.first else { return -1 }
        return hevc ? Int((first >> 1) & 0x3f) : Int(first & 0x1f)
    }

    private func isParameterSet(_ t: Int) -> Bool { hevc ? (t == 32 || t == 33 || t == 34) : (t == 7 || t == 8) }

    private func makeFormat(_ data: Data) {
        let units = nalUnits(data)
        func first(_ t: Int) -> Data? { units.first { type(of: $0) == t } }
        let sets: [Data]
        if hevc {
            guard let vps = first(32), let sps = first(33), let pps = first(34) else { return }
            sets = [vps, sps, pps]
        } else {
            guard let sps = first(7), let pps = first(8) else { return }
            sets = [sps, pps]
        }
        let key = sets.reduce(Data(), +)
        if key == formatKey && format != nil { return }
        var made: CMVideoFormatDescription?
        let copies = sets.map { d -> UnsafeMutablePointer<UInt8> in
            let p = UnsafeMutablePointer<UInt8>.allocate(capacity: d.count)
            d.copyBytes(to: p, count: d.count)
            return p
        }
        defer { copies.forEach { $0.deallocate() } }
        let pointers = copies.map { UnsafePointer($0) }
        let sizes = sets.map { $0.count }
        pointers.withUnsafeBufferPointer { pp in
            sizes.withUnsafeBufferPointer { sp in
                if hevc {
                    _ = CMVideoFormatDescriptionCreateFromHEVCParameterSets(allocator: nil, parameterSetCount: sets.count,
                        parameterSetPointers: pp.baseAddress!, parameterSetSizes: sp.baseAddress!, nalUnitHeaderLength: 4,
                        extensions: nil, formatDescriptionOut: &made)
                } else {
                    _ = CMVideoFormatDescriptionCreateFromH264ParameterSets(allocator: nil, parameterSetCount: sets.count,
                        parameterSetPointers: pp.baseAddress!, parameterSetSizes: sp.baseAddress!, nalUnitHeaderLength: 4,
                        formatDescriptionOut: &made)
                }
            }
        }
        guard let made else { return }
        format = made
        formatKey = key
        // Another picture size or codec: a decoder of its own
        if let d = decoder { VTDecompressionSessionInvalidate(d) }
        decoder = nil
    }

    private func lengthPrefixed(_ data: Data) -> Data {
        var out = Data(capacity: data.count + 16)
        for unit in nalUnits(data) where !isParameterSet(type(of: unit)) {
            var n = UInt32(unit.count).bigEndian
            out.append(Data(bytes: &n, count: 4))
            out.append(unit)
        }
        return out
    }

    private func sampleBuffer(_ data: Data, format: CMVideoFormatDescription) -> CMSampleBuffer? {
        guard !data.isEmpty else { return nil }
        var block: CMBlockBuffer?
        guard CMBlockBufferCreateWithMemoryBlock(allocator: kCFAllocatorDefault, memoryBlock: nil, blockLength: data.count,
            blockAllocator: kCFAllocatorDefault, customBlockSource: nil, offsetToData: 0, dataLength: data.count,
            flags: 0, blockBufferOut: &block) == kCMBlockBufferNoErr, let block else { return nil }
        data.withUnsafeBytes { raw in
            _ = CMBlockBufferReplaceDataBytes(with: raw.baseAddress!, blockBuffer: block, offsetIntoDestination: 0, dataLength: data.count)
        }
        var sample: CMSampleBuffer?
        var size = data.count
        guard CMSampleBufferCreateReady(allocator: kCFAllocatorDefault, dataBuffer: block, formatDescription: format,
            sampleCount: 1, sampleTimingEntryCount: 0, sampleTimingArray: nil, sampleSizeEntryCount: 1,
            sampleSizeArray: &size, sampleBufferOut: &sample) == noErr else { return nil }
        return sample
    }
}

/// The game drawn into a picture of the stream (one per picture, one thread at a time).
final class LiveGameDrawing {
    private var scaler: VTPixelTransferSession?
    /// An HDR game in the stream's ordinary colours, for the cut.
    private var plainer: VTPixelTransferSession?
    private var plain: CVPixelBuffer?
    // The colours go through as they are
    private lazy var context = CIContext(options: [.workingColorSpace: NSNull(), .outputColorSpace: NSNull(), .cacheIntermediates: false])

    /// The copy behind the game: drawn this small, then made large again softly it is blurred.
    private static let tiny = CGSize(width: 27, height: 48)
    /// How much of its light it keeps (web/js/live/bridge.js, upright-game).
    private static let behindLight: CGFloat = 0.42

    init() {
        scaler = LiveGameDrawing.transfer(kVTScalingMode_Letterbox)
    }

    deinit { stop() }

    func stop() {
        for t in [scaler, plainer] { if let t { VTPixelTransferSessionInvalidate(t) } }
        scaler = nil
        plainer = nil
        plain = nil
    }

    private static func transfer(_ mode: CFString) -> VTPixelTransferSession? {
        var made: VTPixelTransferSession?
        guard VTPixelTransferSessionCreate(allocator: nil, pixelTransferSessionOut: &made) == noErr, let t = made else { return nil }
        VTSessionSetProperty(t, key: kVTPixelTransferPropertyKey_ScalingMode, value: mode)
        VTSessionSetProperty(t, key: kVTPixelTransferPropertyKey_RealTime, value: kCFBooleanTrue)
        // The stream is ordinary SDR (BT.709), as the desktop maps an HDR game to it
        VTSessionSetProperty(t, key: kVTPixelTransferPropertyKey_DestinationColorPrimaries, value: kCVImageBufferColorPrimaries_ITU_R_709_2)
        VTSessionSetProperty(t, key: kVTPixelTransferPropertyKey_DestinationTransferFunction, value: kCVImageBufferTransferFunction_ITU_R_709_2)
        return t
    }

    /// The wide picture's: all of the game, black where the shapes differ.
    func wide(_ game: CVPixelBuffer, into frame: CVPixelBuffer) {
        if let scaler { _ = VTPixelTransferSessionTransferImage(scaler, from: game, to: frame) }
    }

    /// Where the page wants it, over its blurred copy or black.
    func placed(_ game: CVPixelBuffer, _ place: ct_live_game, into frame: CVPixelBuffer) {
        let game = ordinary(game)
        let size = CGSize(width: CVPixelBufferGetWidth(frame), height: CVPixelBufferGetHeight(frame))
        let all = CGRect(origin: .zero, size: size)
        let image = CIImage(cvPixelBuffer: game, options: [.colorSpace: NSNull()])
        var out = CIImage(color: CIColor(red: 0, green: 0, blue: 0)).cropped(to: all)
        if place.blurred != 0 {
            var behind = ct_live_game()
            ct_live_game_behind(&behind)
            if let copy = blurred(image, behind, size) { out = copy.cropped(to: all).composited(over: out) }
        }
        if let shown = cut(image, place, size) { out = shown.composited(over: out) }
        context.render(out, to: frame, bounds: all, colorSpace: nil)
    }

    private func ordinary(_ game: CVPixelBuffer) -> CVPixelBuffer {
        let transfer = CVBufferCopyAttachment(game, kCVImageBufferTransferFunctionKey, nil) as? String
        guard transfer == kCVImageBufferTransferFunction_SMPTE_ST_2084_PQ as String || transfer == kCVImageBufferTransferFunction_ITU_R_2100_HLG as String
        else { return game }
        let w = CVPixelBufferGetWidth(game), h = CVPixelBufferGetHeight(game)
        if plainer == nil { plainer = LiveGameDrawing.transfer(kVTScalingMode_Normal) }
        if plain == nil || CVPixelBufferGetWidth(plain!) != w || CVPixelBufferGetHeight(plain!) != h {
            plain = nil
            CVPixelBufferCreate(nil, w, h, kCVPixelFormatType_32BGRA, [kCVPixelBufferIOSurfacePropertiesKey as String: [String: Any]()] as CFDictionary, &plain)
        }
        guard let plainer, let plain, VTPixelTransferSessionTransferImage(plainer, from: game, to: plain) == noErr else { return game }
        return plain
    }

    /// The part that shows and where it goes, in Core Image's pixels (from the bottom left), whole ones in the picture.
    private func cutOf(_ image: CIImage, _ place: ct_live_game, _ size: CGSize) -> (from: CGRect, to: CGRect)? {
        var place = place
        var c = ct_live_cut()
        let w = image.extent.width, h = image.extent.height
        ct_live_game_cut(&place, Int32(size.width), Int32(size.height), Int32(w), Int32(h), &c)
        let from = CGRect(x: CGFloat(c.sx) * w, y: CGFloat(1 - c.sy - c.sh) * h, width: CGFloat(c.sw) * w, height: CGFloat(c.sh) * h)
        let left = (CGFloat(c.x) * size.width).rounded(), right = (CGFloat(c.x + c.w) * size.width).rounded()
        let top = (CGFloat(c.y) * size.height).rounded(), bottom = (CGFloat(c.y + c.h) * size.height).rounded()
        guard from.width >= 1, from.height >= 1, right > left, bottom > top else { return nil }
        return (from, CGRect(x: left, y: size.height - bottom, width: right - left, height: bottom - top))
    }

    private func cut(_ image: CIImage, _ place: ct_live_game, _ size: CGSize) -> CIImage? {
        guard let (from, to) = cutOf(image, place, size) else { return nil }
        return scaled(image, from, to.size).transformed(by: CGAffineTransform(translationX: to.minX, y: to.minY)).cropped(to: to)
    }

    /// `from` of the image at the origin, as large as `size`; its edges go on past it.
    private func scaled(_ image: CIImage, _ from: CGRect, _ size: CGSize) -> CIImage {
        image.cropped(to: from).clampedToExtent()
            .transformed(by: CGAffineTransform(translationX: -from.minX, y: -from.minY).concatenating(CGAffineTransform(scaleX: size.width / from.width, y: size.height / from.height)),
                         highQualityDownsample: true)
    }

    private func blurred(_ image: CIImage, _ place: ct_live_game, _ size: CGSize) -> CIImage? {
        guard let (from, _) = cutOf(image, place, size) else { return nil }
        let tiny = LiveGameDrawing.tiny, light = LiveGameDrawing.behindLight
        let small = scaled(image, from, tiny).cropped(to: CGRect(origin: .zero, size: tiny)).clampedToExtent()
        let up = size.height / tiny.height
        // B 1, C 0: a cubic B-spline, which never shows the small copy's pixels
        return small.applyingFilter("CIBicubicScaleTransform", parameters: ["inputScale": up, "inputAspectRatio": size.width / tiny.width / up, "inputB": 1, "inputC": 0])
            .applyingFilter("CIColorMatrix", parameters: ["inputRVector": CIVector(x: light, y: 0, z: 0, w: 0), "inputGVector": CIVector(x: 0, y: light, z: 0, w: 0),
                                                          "inputBVector": CIVector(x: 0, y: 0, z: light, w: 0)])
    }
}
