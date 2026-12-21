// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The stream's pictures and sound, made on this device as the desktop's live::Engine makes them
// (gui/src/livestream.cpp, uprightpicture.cpp): the game picture as this player gets it, drawn a second
// time at the stream's size, with the stream's page on top (live.html: the display, the Twitch elements,
// the scene up, the alerts), encoded as H.264 by the hardware; the core's mix encoded as AAC-LC. The
// core sends both (FLV over RTMP or RTMPS, mobile/core ctlive.h). There is one LivePicture for each
// shape a place takes, the wide one and the upright one for phones, each with its own page and encoder;
// the game is decoded once for both (LiveGame.swift).
//
// On a steady clock of the stream's frame rate the newest game picture is drawn into a buffer of the
// stream's size (black where it is not; all black while a scene covers it or there is none yet), the
// page drawn over it (drawHierarchy: the page's web view lies behind the game on screen, where WebKit
// keeps drawing it), and the buffer encoded (VTCompressionSession: real time, no reordered frames, a key
// frame every two seconds and whenever the core asks). In the background iOS lets no encoder work: then
// the last key frame goes out again once a second, so that the stream keeps a picture while the sound
// goes on.

import AudioToolbox
import CoreMedia
import CoreVideo
import CTCore
import UIKit
import VideoToolbox

/// One picture of the stream (main thread, unless said).
final class LivePicture {
    let shape: LiveShape
    let width: Int
    let height: Int
    let fps: Int
    let kbps: Int
    /// The scene up covers the game: it is left out (the scene is opaque).
    var covered = false
    /// Where the game goes in it, as an upright page says (web/js/live/bridge.js 'upright-game').
    var place = ct_live_game()
    /// The page drawn over the game, behind the game on screen.
    weak var stage: UIView?
    /// Pictures of it go out: its encoder is not at rest (rest()).
    private(set) var awake = false

    private let game: LiveGame
    private let onDead: (LivePicture) -> Void
    private var drawing: LiveGameDrawing?
    private var link: CADisplayLink?
    private var session: VTCompressionSession?
    private var forceKey = true
    private var lastTime: Int64 = -1
    private var background = false
    private var observers: [NSObjectProtocol] = []
    private var repeatTimer: Timer?
    /// Pictures in a row the encoder did not take.
    private var refused = 0
    /// The newest picture as it went to the encoder, for the preview.
    private var shown: CVPixelBuffer?
    // The last key frame as sent (Annex B with its parameter sets), for the background (with emitLock)
    private let emitLock = NSLock()
    private var lastKey = Data()
    private var raw = [UInt8]()
    private var out = Data()

    /// `onDead`: its encoder stopped by itself and does not start again.
    init(_ shape: LiveShape, _ quality: LiveQuality, game: LiveGame, onDead: @escaping (LivePicture) -> Void) {
        self.shape = shape
        width = quality.width
        height = quality.height
        fps = max(1, quality.fps)
        kbps = quality.kbps
        self.game = game
        self.onDead = onDead
        ct_live_game_wide(&place)
    }

    // ---- running

    static let noEncoder = "This device's video encoder (H.264) could not start."

    /// Starts the clock: nil, or what went wrong, in the desktop's words.
    func start() -> String? {
        background = UIApplication.shared.applicationState == .background
        guard background || makeEncoder() else { return LivePicture.noEncoder }
        awake = true
        drawing = LiveGameDrawing()
        let l = CADisplayLink(target: self, selector: #selector(tick))
        l.preferredFrameRateRange = CAFrameRateRange(minimum: Float(fps), maximum: Float(fps), preferred: Float(fps))
        l.add(to: .main, forMode: .common)
        link = l
        let center = NotificationCenter.default
        observers.append(center.addObserver(forName: UIApplication.didEnterBackgroundNotification, object: nil, queue: .main) { [weak self] _ in
            self?.toBackground(true)
        })
        observers.append(center.addObserver(forName: UIApplication.willEnterForegroundNotification, object: nil, queue: .main) { [weak self] _ in
            self?.toBackground(false)
        })
        return nil
    }

    /// Ends it.
    func stop() {
        rest()
        link?.invalidate()
        link = nil
        observers.forEach { NotificationCenter.default.removeObserver($0) }
        observers.removeAll()
        drawing?.stop()
        drawing = nil
    }

    /// Nobody takes this picture any more, but its page leads the other one's: the page goes on, the encoder ends.
    func rest() {
        awake = false
        link?.isPaused = true
        repeatTimer?.invalidate()
        repeatTimer = nil
        endEncoder()
        shown = nil
        emitLock.lock()
        lastKey = Data()
        emitLock.unlock()
    }

    /// A place takes it again: as start().
    func wake() -> String? {
        if awake { return nil }
        guard background || makeEncoder() else { return LivePicture.noEncoder }
        awake = true
        link?.isPaused = false
        if background { toBackground(true) }
        return nil
    }

    /// The core wants a key frame (a new connection; any thread).
    func keyframe() {
        DispatchQueue.main.async { [weak self] in self?.forceKey = true }
    }

    /// What viewers get now, for the preview in the stream menu; nil before the first picture and at rest.
    func preview(_ done: @escaping (CGImage?) -> Void) {
        guard let shown else { return done(nil) }
        DispatchQueue.global(qos: .userInitiated).async {
            var image: CGImage?
            VTCreateCGImageFromCVPixelBuffer(shown, options: nil, imageOut: &image)
            DispatchQueue.main.async { done(image) }
        }
    }

    private func toBackground(_ on: Bool) {
        background = on
        repeatTimer?.invalidate()
        repeatTimer = nil
        guard awake else { return }
        if on {
            // No encoder works in the background: the last key frame again, once a second
            repeatTimer = Timer.scheduledTimer(withTimeInterval: 1, repeats: true) { [weak self] _ in self?.repeatKey() }
        } else {
            endEncoder()
            _ = makeEncoder()
            ct_live_want_game_keyframe()
        }
    }

    private func repeatKey() {
        emitLock.lock()
        let key = lastKey
        emitLock.unlock()
        guard !key.isEmpty else { return }
        let time = nextTime()
        key.withUnsafeBytes { ct_live_video(Int32(shape.rawValue), $0.bindMemory(to: UInt8.self).baseAddress, key.count, time, 1) }
    }

    private func nextTime() -> Int64 {
        let now = ct_live_clock_ms()
        lastTime = max(lastTime + 1, now)
        return lastTime
    }

    // ---- the clock

    @objc private func tick() {
        guard awake, !background else { return }
        guard let session = session ?? remade(), let pool = VTCompressionSessionGetPixelBufferPool(session) else { return }
        var made: CVPixelBuffer?
        guard CVPixelBufferPoolCreatePixelBuffer(nil, pool, &made) == kCVReturnSuccess, let frame = made else { return }
        let picture = covered ? nil : game.picture
        if let picture, shape == .upright {
            drawing?.placed(picture, place, into: frame)
        } else {
            // Black first (a buffer of the pool may hold an older picture where the bars are), then the game
            withContext(frame) { ctx in
                ctx.setFillColor(UIColor.black.cgColor)
                ctx.fill(CGRect(x: 0, y: 0, width: width, height: height))
            }
            if let picture { drawing?.wide(picture, into: frame) }
        }
        withContext(frame) { ctx in
            if let stage, stage.window != nil {
                // UIKit draws with its origin at the top
                ctx.translateBy(x: 0, y: CGFloat(height))
                ctx.scaleBy(x: 1, y: -1)
                // As large as the picture (LiveLayer sees to it): each pixel as it is. Fitting it would take three times as long
                let scale = stage.traitCollection.displayScale
                if abs(stage.bounds.width * scale - CGFloat(width)) < 1, abs(stage.bounds.height * scale - CGFloat(height)) < 1 { ctx.interpolationQuality = .none }
                UIGraphicsPushContext(ctx)
                stage.drawHierarchy(in: CGRect(x: 0, y: 0, width: width, height: height), afterScreenUpdates: false)
                UIGraphicsPopContext()
            }
        }
        shown = frame
        encode(frame, session)
    }

    /// A bitmap context on the buffer's own memory, while it is locked.
    private func withContext(_ frame: CVPixelBuffer, _ body: (CGContext) -> Void) {
        CVPixelBufferLockBaseAddress(frame, [])
        defer { CVPixelBufferUnlockBaseAddress(frame, []) }
        guard let base = CVPixelBufferGetBaseAddress(frame),
              let ctx = CGContext(data: base, width: width, height: height, bitsPerComponent: 8,
                                  bytesPerRow: CVPixelBufferGetBytesPerRow(frame), space: CGColorSpaceCreateDeviceRGB(),
                                  bitmapInfo: CGImageAlphaInfo.premultipliedFirst.rawValue | CGBitmapInfo.byteOrder32Little.rawValue)
        else { return }
        body(ctx)
    }

    /// The encoder went away: another one; not for a second, and the picture has none any more.
    private func remade() -> VTCompressionSession? {
        if !makeEncoder() { countRefused() }
        return session
    }

    private func countRefused() {
        refused += 1
        guard refused > fps, awake, !background else { return }
        refused = 0
        rest()
        onDead(self)
    }

    private func endEncoder() {
        if let s = session { VTCompressionSessionInvalidate(s) }
        session = nil
    }

    private func makeEncoder() -> Bool {
        var made: VTCompressionSession?
        let attributes: [String: Any] = [
            kCVPixelBufferPixelFormatTypeKey as String: NSNumber(value: kCVPixelFormatType_32BGRA),
            kCVPixelBufferWidthKey as String: NSNumber(value: width),
            kCVPixelBufferHeightKey as String: NSNumber(value: height),
            kCVPixelBufferIOSurfacePropertiesKey as String: [String: Any](),
            kCVPixelBufferCGBitmapContextCompatibilityKey as String: true,
        ]
        guard VTCompressionSessionCreate(allocator: nil, width: Int32(width), height: Int32(height), codecType: kCMVideoCodecType_H264,
                                         encoderSpecification: nil, imageBufferAttributes: attributes as CFDictionary,
                                         compressedDataAllocator: nil, outputCallback: nil, refcon: nil,
                                         compressionSessionOut: &made) == noErr, let s = made else { return false }
        let bitRate = kbps * 1000
        VTSessionSetProperty(s, key: kVTCompressionPropertyKey_RealTime, value: kCFBooleanTrue)
        VTSessionSetProperty(s, key: kVTCompressionPropertyKey_ProfileLevel, value: kVTProfileLevel_H264_High_AutoLevel)
        VTSessionSetProperty(s, key: kVTCompressionPropertyKey_AllowFrameReordering, value: kCFBooleanFalse)
        VTSessionSetProperty(s, key: kVTCompressionPropertyKey_AverageBitRate, value: NSNumber(value: bitRate))
        VTSessionSetProperty(s, key: kVTCompressionPropertyKey_DataRateLimits,
                             value: [NSNumber(value: bitRate / 8 * 3 / 2), NSNumber(value: 1)] as CFArray)
        VTSessionSetProperty(s, key: kVTCompressionPropertyKey_ExpectedFrameRate, value: NSNumber(value: fps))
        // A full picture every two seconds, as Twitch wants it
        VTSessionSetProperty(s, key: kVTCompressionPropertyKey_MaxKeyFrameInterval, value: NSNumber(value: fps * 2))
        VTSessionSetProperty(s, key: kVTCompressionPropertyKey_MaxKeyFrameIntervalDuration, value: NSNumber(value: 2))
        VTSessionSetProperty(s, key: kVTCompressionPropertyKey_ColorPrimaries, value: kCVImageBufferColorPrimaries_ITU_R_709_2)
        VTSessionSetProperty(s, key: kVTCompressionPropertyKey_TransferFunction, value: kCVImageBufferTransferFunction_ITU_R_709_2)
        VTSessionSetProperty(s, key: kVTCompressionPropertyKey_YCbCrMatrix, value: kCVImageBufferYCbCrMatrix_ITU_R_709_2)
        VTCompressionSessionPrepareToEncodeFrames(s)
        session = s
        forceKey = true
        return true
    }

    private func encode(_ image: CVPixelBuffer, _ session: VTCompressionSession) {
        var options: CFDictionary?
        if forceKey { options = [kVTEncodeFrameOptionKey_ForceKeyFrame as String: true] as CFDictionary }
        let time = nextTime()
        let status = VTCompressionSessionEncodeFrame(session, imageBuffer: image, presentationTimeStamp: CMTime(value: time, timescale: 1000),
                                                     duration: CMTime(value: 1, timescale: Int32(fps)),
                                                     frameProperties: options, infoFlagsOut: nil) { [weak self] status, _, sample in
            guard let self else { return }
            guard status == noErr, let sample else {
                // One it left out has no error; one it could not make has
                if status != noErr { DispatchQueue.main.async { self.encodeFailed(session) } }
                return
            }
            self.emit(sample, time: time)
            DispatchQueue.main.async { self.refused = 0 }
        }
        if status == noErr { forceKey = false } else { encodeFailed(session, gone: status == kVTInvalidSessionErr) }
    }

    /// The encoder did not take a picture, or could not make one of it.
    private func encodeFailed(_ of: VTCompressionSession, gone: Bool = false) {
        guard session === of else { return }
        forceKey = true
        if gone { endEncoder() }
        countRefused()
    }

    /// One encoded picture as Annex B to the core; key frames with their parameter sets in front.
    private func emit(_ sample: CMSampleBuffer, time: Int64) {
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
        out.removeAll(keepingCapacity: true)
        if key {
            for i in 0..<count {
                var pointer: UnsafePointer<UInt8>?
                var size = 0
                if CMVideoFormatDescriptionGetH264ParameterSetAtIndex(format, parameterSetIndex: i, parameterSetPointerOut: &pointer,
                                                                      parameterSetSizeOut: &size, parameterSetCountOut: nil,
                                                                      nalUnitHeaderLengthOut: nil) == noErr, let pointer {
                    out.append(contentsOf: startCode)
                    out.append(pointer, count: size)
                }
            }
        }
        let total = CMBlockBufferGetDataLength(block)
        guard total > 0 else { return }
        if raw.count < total { raw = [UInt8](repeating: 0, count: total) }
        let copied = raw.withUnsafeMutableBytes { CMBlockBufferCopyDataBytes(block, atOffset: 0, dataLength: total, destination: $0.baseAddress!) }
        guard copied == kCMBlockBufferNoErr else { return }
        let n = Int(lengthSize)
        guard n >= 1 && n <= 4 else { return }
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
        guard !out.isEmpty else { return }
        if key { lastKey = out }
        out.withUnsafeBytes { ct_live_video(Int32(shape.rawValue), $0.bindMemory(to: UInt8.self).baseAddress, out.count, time, key ? 1 : 0) }
    }
}

/// The core's mix for one shape as AAC-LC, 48 kHz stereo, 160 kbit/s (AudioConverter), back to the core with its time.
final class LiveAac {
    private let shape: Int32
    private var converter: AudioConverterRef?
    private var times: [Int64] = []
    private let input = UnsafeMutablePointer<Int16>.allocate(capacity: 2048)
    private var inputFrames = 0
    private var inputTaken = true
    private var output = [UInt8](repeating: 0, count: 4096)
    private let lock = NSLock()

    init?(shape: Int32) {
        self.shape = shape
        var inFormat = AudioStreamBasicDescription(mSampleRate: 48000, mFormatID: kAudioFormatLinearPCM,
                                                   mFormatFlags: kLinearPCMFormatFlagIsSignedInteger | kLinearPCMFormatFlagIsPacked,
                                                   mBytesPerPacket: 4, mFramesPerPacket: 1, mBytesPerFrame: 4,
                                                   mChannelsPerFrame: 2, mBitsPerChannel: 16, mReserved: 0)
        var outFormat = AudioStreamBasicDescription(mSampleRate: 48000, mFormatID: kAudioFormatMPEG4AAC,
                                                    mFormatFlags: AudioFormatFlags(MPEG4ObjectID.AAC_LC.rawValue),
                                                    mBytesPerPacket: 0, mFramesPerPacket: 1024, mBytesPerFrame: 0,
                                                    mChannelsPerFrame: 2, mBitsPerChannel: 0, mReserved: 0)
        var made: AudioConverterRef?
        guard AudioConverterNew(&inFormat, &outFormat, &made) == noErr, let made else { return nil }
        var rate = UInt32(LivePlaces.audioKbps * 1000)
        AudioConverterSetProperty(made, kAudioConverterEncodeBitRate, UInt32(MemoryLayout<UInt32>.size), &rate)
        converter = made
    }

    deinit {
        if let converter { AudioConverterDispose(converter) }
        input.deallocate()
    }

    /// 1024 frames of the mix (the core's thread): its AAC frame, when one is ready, goes to the core.
    func encode(_ pcm: UnsafePointer<Int16>, frames: Int, time: Int64) {
        lock.lock()
        defer { lock.unlock() }
        guard let converter, frames > 0, frames <= 1024 else { return }
        for i in 0..<(frames * 2) { input[i] = pcm[i] }
        inputFrames = frames
        inputTaken = false
        times.append(time)
        if times.count > 8 { times.removeFirst(times.count - 8) }
        while true {
            var packets: UInt32 = 1
            var description = AudioStreamPacketDescription()
            let status: OSStatus = output.withUnsafeMutableBytes { raw in
                var list = AudioBufferList(mNumberBuffers: 1, mBuffers: AudioBuffer(mNumberChannels: 2, mDataByteSize: UInt32(raw.count), mData: raw.baseAddress))
                let me = Unmanaged.passUnretained(self).toOpaque()
                let s = AudioConverterFillComplexBuffer(converter, { _, count, data, _, user in
                    let aac = Unmanaged<LiveAac>.fromOpaque(user!).takeUnretainedValue()
                    if aac.inputTaken {
                        count.pointee = 0
                        return 1 // nothing more now
                    }
                    aac.inputTaken = true
                    count.pointee = UInt32(aac.inputFrames)
                    data.pointee.mNumberBuffers = 1
                    data.pointee.mBuffers.mNumberChannels = 2
                    data.pointee.mBuffers.mDataByteSize = UInt32(aac.inputFrames * 4)
                    data.pointee.mBuffers.mData = UnsafeMutableRawPointer(aac.input)
                    return noErr
                }, me, &packets, &list, &description)
                if packets == 1 {
                    let size = Int(description.mDataByteSize > 0 ? description.mDataByteSize : list.mBuffers.mDataByteSize)
                    if size > 0, !times.isEmpty {
                        let t = times.removeFirst()
                        ct_live_audio(shape, raw.baseAddress!.assumingMemoryBound(to: UInt8.self), size, t)
                    }
                }
                return s
            }
            if packets == 0 || status != noErr { break }
        }
    }
}
