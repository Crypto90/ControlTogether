// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// This device's screen as H.264 for friends: ReplayKit's pictures turned upright
// (VTPixelRotationSession), fitted into the size sent with black bars where the shapes differ
// (VTPixelTransferSession), encoded by the hardware in real time, and handed on as Annex B: on each
// key frame the parameter sets first, on their own. A still screen brings no pictures, so the last
// one is encoded again every half second. No CoreImage and reused buffers: an extension has about
// 50 MB.

import CoreMedia
import CoreVideo
import Foundation
import ImageIO
import VideoToolbox

final class ScreenEncoder {
    let width: Int
    let height: Int
    let fps: Int
    /// Annex B as it comes (on the encoder's thread): the parameter sets, then each frame.
    var onOutput: ((UnsafePointer<UInt8>, Int) -> Void)?

    private let queue = DispatchQueue(label: "ct.share.encoder")
    private var bitRate: Int
    // On `queue`:
    private var session: VTCompressionSession?
    private var rotator: VTPixelRotationSession?
    private var turnedBy = -1
    private var scaler: VTPixelTransferSession?
    private var turned: CVPixelBuffer?
    private var last: CVPixelBuffer?
    private var lastAt = 0.0
    /// The last picture's time, in milliseconds: each one later than the one before.
    private var lastTime: CMTimeValue = 0
    private var forceKey = true
    private var timer: DispatchSourceTimer?
    private var stopped = false
    // The newest picture from ReplayKit, not encoded yet (with `pendingLock`): one at most is held
    private let pendingLock = NSLock()
    private var pending: (CVPixelBuffer, CGImagePropertyOrientation)?
    // On the encoder's output thread (with `emitLock`)
    private let emitLock = NSLock()
    private var raw = [UInt8]()
    private var out = [UInt8]()

    init(width: Int, height: Int, fps: Int, bitRate: Int = 5_000_000) {
        self.width = width
        self.height = height
        self.fps = fps
        self.bitRate = bitRate
        queue.async { [self] in
            makeSession()
            var r: VTPixelRotationSession?
            if VTPixelRotationSessionCreate(nil, &r) == noErr { rotator = r }
            var t: VTPixelTransferSession?
            if VTPixelTransferSessionCreate(allocator: nil, pixelTransferSessionOut: &t) == noErr, let t {
                VTSessionSetProperty(t, key: kVTPixelTransferPropertyKey_ScalingMode, value: kVTScalingMode_Letterbox)
                VTSessionSetProperty(t, key: kVTPixelTransferPropertyKey_RealTime, value: kCFBooleanTrue)
                VTSessionSetProperty(t, key: kVTPixelTransferPropertyKey_DestinationColorPrimaries, value: kCVImageBufferColorPrimaries_ITU_R_709_2)
                VTSessionSetProperty(t, key: kVTPixelTransferPropertyKey_DestinationTransferFunction, value: kCVImageBufferTransferFunction_ITU_R_709_2)
                VTSessionSetProperty(t, key: kVTPixelTransferPropertyKey_DestinationYCbCrMatrix, value: kCVImageBufferYCbCrMatrix_ITU_R_709_2)
                scaler = t
            }
            let tick = DispatchSource.makeTimerSource(queue: queue)
            tick.schedule(deadline: .now() + 0.1, repeating: 1.0 / Double(max(1, fps)))
            tick.setEventHandler { [weak self] in self?.tick() }
            tick.resume()
            timer = tick
        }
    }

    /// The size sent for a screen of `screen` pixels: landscape, `high` pixels high in the screen's own shape
    /// (as the app's Settings › This device chose it), both multiples of 16, never more than the screen.
    static func size(screen: CGSize, high: Int) -> (Int, Int) {
        let long = max(screen.width, screen.height)
        let short = min(screen.width, screen.height)
        guard long > 0, short > 0 else { return (1280, 720) }
        let h = max(368, min(high, Int(short)) / 16 * 16)
        let w = Int((Double(h) * Double(long / short) / 16).rounded()) * 16
        return (w, h)
    }

    /// The size sent for a screen of `screen` pixels: landscape, `wide` pixels wide, both multiples of 16.
    static func size(screen: CGSize, wide: Int = 1280) -> (Int, Int) {
        let long = max(screen.width, screen.height)
        let short = min(screen.width, screen.height)
        guard long > 0, short > 0 else { return (wide, 720) }
        // Never wider than the screen itself
        let w = max(640, min(wide, Int(long) / 16 * 16))
        let high = Int((Double(w) * Double(short / long) / 16).rounded()) * 16
        return (w, max(16, min(w, high)))
    }

    /// A picture from ReplayKit and how it is turned (RPVideoSampleOrientationKey).
    func push(_ pixels: CVPixelBuffer, orientation: CGImagePropertyOrientation) {
        pendingLock.lock()
        pending = (pixels, orientation)
        pendingLock.unlock()
        queue.async { [weak self] in self?.tick() }
    }

    /// A friend needs a key frame: the next picture is one (sent again at once when the screen is still).
    /// The last picture sent, for a public room's picture in the list (nil before the first).
    func lastImage() -> CGImage? {
        queue.sync {
            guard let l = last else { return nil }
            var image: CGImage?
            VTCreateCGImageFromCVPixelBuffer(l, options: nil, imageOut: &image)
            return image
        }
    }

    /// Another bit rate from now on (the app's room panel, bit/s): the encoder takes it as it goes.
    func setBitRate(_ value: Int) {
        queue.async { [weak self] in
            guard let self else { return }
            self.bitRate = value
            guard let s = self.session else { return }
            VTSessionSetProperty(s, key: kVTCompressionPropertyKey_AverageBitRate, value: NSNumber(value: value))
            VTSessionSetProperty(s, key: kVTCompressionPropertyKey_DataRateLimits,
                                 value: [NSNumber(value: value / 8 * 3 / 2), NSNumber(value: 1)] as CFArray)
        }
    }

    func forceKeyFrame() {
        queue.async { [weak self] in
            guard let self else { return }
            self.forceKey = true
            self.tick()
        }
    }

    func stop() {
        queue.sync {
            stopped = true
            timer?.cancel()
            timer = nil
            if let s = session { VTCompressionSessionInvalidate(s) }
            session = nil
            if let r = rotator { VTPixelRotationSessionInvalidate(r) }
            rotator = nil
            if let t = scaler { VTPixelTransferSessionInvalidate(t) }
            scaler = nil
            turned = nil
            last = nil
        }
        pendingLock.lock()
        pending = nil
        pendingLock.unlock()
    }

    // ---- on `queue`

    private func tick() {
        guard !stopped else { return }
        if session == nil { makeSession() }
        let now = ProcessInfo.processInfo.systemUptime
        // At most `fps` pictures a second; one that comes sooner waits for the next tick
        if now - lastAt < 1.0 / Double(max(1, fps)) - 0.004 && !forceKey { return }
        pendingLock.lock()
        let next = pending
        pending = nil
        pendingLock.unlock()
        if let next {
            if let fitted = fit(next.0, next.1) { last = fitted }
            if let l = last { encode(l, now) }
        } else if let l = last, forceKey || now - lastAt >= 0.5 {
            encode(l, now)
        }
    }

    private func makeSession() {
        var made: VTCompressionSession?
        let attributes: [String: Any] = [
            kCVPixelBufferPixelFormatTypeKey as String: NSNumber(value: kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange),
            kCVPixelBufferWidthKey as String: NSNumber(value: width),
            kCVPixelBufferHeightKey as String: NSNumber(value: height),
            kCVPixelBufferIOSurfacePropertiesKey as String: [String: Any](),
        ]
        guard VTCompressionSessionCreate(allocator: nil, width: Int32(width), height: Int32(height), codecType: kCMVideoCodecType_H264,
                                         encoderSpecification: nil, imageBufferAttributes: attributes as CFDictionary,
                                         compressedDataAllocator: nil, outputCallback: nil, refcon: nil,
                                         compressionSessionOut: &made) == noErr, let s = made else { return }
        VTSessionSetProperty(s, key: kVTCompressionPropertyKey_RealTime, value: kCFBooleanTrue)
        VTSessionSetProperty(s, key: kVTCompressionPropertyKey_ProfileLevel, value: kVTProfileLevel_H264_High_AutoLevel)
        VTSessionSetProperty(s, key: kVTCompressionPropertyKey_AllowFrameReordering, value: kCFBooleanFalse)
        VTSessionSetProperty(s, key: kVTCompressionPropertyKey_AverageBitRate, value: NSNumber(value: bitRate))
        // Bursts at most half again as much, over a second
        VTSessionSetProperty(s, key: kVTCompressionPropertyKey_DataRateLimits,
                             value: [NSNumber(value: bitRate / 8 * 3 / 2), NSNumber(value: 1)] as CFArray)
        VTSessionSetProperty(s, key: kVTCompressionPropertyKey_ExpectedFrameRate, value: NSNumber(value: fps))
        VTSessionSetProperty(s, key: kVTCompressionPropertyKey_MaxKeyFrameInterval, value: NSNumber(value: fps * 2))
        VTSessionSetProperty(s, key: kVTCompressionPropertyKey_MaxKeyFrameIntervalDuration, value: NSNumber(value: 2))
        VTSessionSetProperty(s, key: kVTCompressionPropertyKey_ColorPrimaries, value: kCVImageBufferColorPrimaries_ITU_R_709_2)
        VTSessionSetProperty(s, key: kVTCompressionPropertyKey_TransferFunction, value: kCVImageBufferTransferFunction_ITU_R_709_2)
        VTSessionSetProperty(s, key: kVTCompressionPropertyKey_YCbCrMatrix, value: kCVImageBufferYCbCrMatrix_ITU_R_709_2)
        VTCompressionSessionPrepareToEncodeFrames(s)
        session = s
        forceKey = true
    }

    /// The picture upright and fitted into the size sent, in a buffer of the encoder's pool.
    private func fit(_ source: CVPixelBuffer, _ orientation: CGImagePropertyOrientation) -> CVPixelBuffer? {
        guard let session, let scaler, let pool = VTCompressionSessionGetPixelBufferPool(session) else { return nil }
        // How far to turn it clockwise. ReplayKit's "left" is a picture to turn clockwise (as
        // WebRTC's and others' broadcast extensions read it); "right" the other way.
        let turn: Int
        switch orientation {
        case .left, .leftMirrored: turn = 90
        case .right, .rightMirrored: turn = 270
        case .down, .downMirrored: turn = 180
        default: turn = 0
        }
        var image = source
        if turn != 0, let rotator {
            let w = CVPixelBufferGetWidth(source)
            let h = CVPixelBufferGetHeight(source)
            let (tw, th) = turn == 180 ? (w, h) : (h, w)
            let format = CVPixelBufferGetPixelFormatType(source)
            if turned == nil || CVPixelBufferGetWidth(turned!) != tw || CVPixelBufferGetHeight(turned!) != th
                || CVPixelBufferGetPixelFormatType(turned!) != format {
                turned = nil // the old one goes before the new one is made
                var made: CVPixelBuffer?
                let attributes: [String: Any] = [kCVPixelBufferIOSurfacePropertiesKey as String: [String: Any]()]
                if CVPixelBufferCreate(nil, tw, th, format, attributes as CFDictionary, &made) == kCVReturnSuccess { turned = made }
            }
            if turnedBy != turn {
                let value = turn == 90 ? kVTRotation_CW90 : turn == 180 ? kVTRotation_180 : kVTRotation_CCW90
                VTSessionSetProperty(rotator, key: kVTPixelRotationPropertyKey_Rotation, value: value)
                turnedBy = turn
            }
            // Not turned (sideways, but shown) where it cannot be
            if let turned, VTPixelRotationSessionRotateImage(rotator, source, turned) == noErr { image = turned }
        }
        var fitted: CVPixelBuffer?
        guard CVPixelBufferPoolCreatePixelBuffer(nil, pool, &fitted) == kCVReturnSuccess, let fitted,
              VTPixelTransferSessionTransferImage(scaler, from: image, to: fitted) == noErr else { return nil }
        return fitted
    }

    private func encode(_ image: CVPixelBuffer, _ now: Double) {
        if session == nil { makeSession() }
        guard let session else { return }
        var options: CFDictionary?
        if forceKey { options = [kVTEncodeFrameOptionKey_ForceKeyFrame as String: true] as CFDictionary }
        lastAt = now
        lastTime = max(lastTime + 1, CMTimeValue(now * 1000))
        let time = CMTime(value: lastTime, timescale: 1000)
        let status = VTCompressionSessionEncodeFrame(session, imageBuffer: image, presentationTimeStamp: time,
                                                     duration: CMTime(value: 1, timescale: Int32(max(1, fps))),
                                                     frameProperties: options, infoFlagsOut: nil) { [weak self] status, _, sample in
            guard status == noErr, let sample, let self else { return }
            self.emit(sample)
        }
        if status == noErr {
            forceKey = false
        } else if status == kVTInvalidSessionErr {
            // The encoder went away (the device was locked, for one): a new one, starting with a key frame
            VTCompressionSessionInvalidate(session)
            self.session = nil
        }
    }

    // ---- on the encoder's output thread

    private func emit(_ sample: CMSampleBuffer) {
        emitLock.lock()
        defer { emitLock.unlock() }
        guard let format = CMSampleBufferGetFormatDescription(sample), let block = CMSampleBufferGetDataBuffer(sample) else { return }
        var key = true
        if let attachments = CMSampleBufferGetSampleAttachmentsArray(sample, createIfNecessary: false) as? [[String: Any]],
           let first = attachments.first {
            key = !(first[kCMSampleAttachmentKey_NotSync as String] as? Bool ?? false)
        }
        var count = 0
        var lengthSize: Int32 = 4
        _ = CMVideoFormatDescriptionGetH264ParameterSetAtIndex(format, parameterSetIndex: 0, parameterSetPointerOut: nil, parameterSetSizeOut: nil,
                                                               parameterSetCountOut: &count, nalUnitHeaderLengthOut: &lengthSize)
        let startCode: [UInt8] = [0, 0, 0, 1]
        if key {
            // SPS and PPS with their start codes, as one buffer before the frame
            out.removeAll(keepingCapacity: true)
            for i in 0..<count {
                var pointer: UnsafePointer<UInt8>?
                var size = 0
                if CMVideoFormatDescriptionGetH264ParameterSetAtIndex(format, parameterSetIndex: i, parameterSetPointerOut: &pointer,
                                                                      parameterSetSizeOut: &size, parameterSetCountOut: nil,
                                                                      nalUnitHeaderLengthOut: nil) == noErr, let pointer {
                    out.append(contentsOf: startCode)
                    out.append(contentsOf: UnsafeBufferPointer(start: pointer, count: size))
                }
            }
            if !out.isEmpty { out.withUnsafeBufferPointer { onOutput?($0.baseAddress!, $0.count) } }
        }
        // The frame: each NAL unit's length in front becomes a start code
        let total = CMBlockBufferGetDataLength(block)
        guard total > 0 else { return }
        if raw.count < total { raw = [UInt8](repeating: 0, count: total) }
        let copied = raw.withUnsafeMutableBytes { CMBlockBufferCopyDataBytes(block, atOffset: 0, dataLength: total, destination: $0.baseAddress!) }
        guard copied == kCMBlockBufferNoErr else { return }
        let n = Int(lengthSize)
        guard n >= 1 && n <= 4 else { return }
        out.removeAll(keepingCapacity: true)
        var i = 0
        while i + n <= total {
            var length = 0
            for k in 0..<n { length = length << 8 | Int(raw[i + k]) }
            i += n
            guard length > 0, i + length <= total else { break }
            out.append(contentsOf: startCode)
            out.append(contentsOf: raw[i..<(i + length)])
            i += length
        }
        if !out.isEmpty { out.withUnsafeBufferPointer { onOutput?($0.baseAddress!, $0.count) } }
    }
}
