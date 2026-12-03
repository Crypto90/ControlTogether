// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The stream's picture and sound, made on this device as the desktop's live::Engine makes them
// (gui/src/livestream.cpp): the game picture as this player gets it, drawn a second time at the
// stream's size, with the stream's page on top (live.html: the display, the Twitch elements, the
// scene up, the alerts), encoded as H.264 by the hardware; the core's mix encoded as AAC-LC. The
// core sends both (FLV over RTMP or RTMPS, mobile/core ctlive.h).
//
// The game picture comes from the core (ct_live_callbacks.video_*) and is decoded apart from the
// screen's (VTDecompressionSession, BGRA). On a steady clock of the stream's frame rate the newest
// one is fitted into a buffer of the stream's size (VTPixelTransferSession, black bars where the
// shapes differ; all black while a scene covers it or there is none yet), the page drawn over it
// (drawHierarchy: the page's web view lies behind the game on screen, where WebKit keeps drawing it),
// and the buffer encoded (VTCompressionSession: real time, no reordered frames, a key frame every
// two seconds and whenever the core asks). In the background iOS lets no encoder work: then the
// last key frame goes out again once a second, so that the stream keeps a picture while the sound
// goes on.

import AudioToolbox
import CoreMedia
import CoreVideo
import CTCore
import UIKit
import VideoToolbox

final class LivePicture {
    let width: Int
    let height: Int
    let fps: Int
    let kbps: Int
    /// The scene up covers the game: it is left out (the scene is opaque).
    var covered = false
    /// The page drawn over the game, behind the game on screen (main thread).
    weak var stage: UIView?

    private let decodeQueue = DispatchQueue(label: "ct.live.decode")
    private let encodeLock = NSLock()
    // On decodeQueue
    private var format: CMVideoFormatDescription?
    private var formatKey = Data()
    private var decoder: VTDecompressionSession?
    private var hevc = false
    private var needKey = true
    // The newest decoded game picture (with gameLock)
    private let gameLock = NSLock()
    private var game: CVPixelBuffer?
    // On the main thread
    private var link: CADisplayLink?
    private var scaler: VTPixelTransferSession?
    private var session: VTCompressionSession?
    private var forceKey = true
    private var lastTime: Int64 = -1
    private var background = false
    private var observers: [NSObjectProtocol] = []
    private var repeatTimer: Timer?
    // The last key frame as sent (Annex B with its parameter sets), for the background (with emitLock)
    private let emitLock = NSLock()
    private var lastKey = Data()
    private var raw = [UInt8]()
    private var out = Data()
    private let stillLock = NSLock()
    private var wantStill: ((Data?) -> Void)?

    init(width: Int, height: Int, fps: Int, kbps: Int) {
        self.width = width
        self.height = height
        self.fps = max(1, fps)
        self.kbps = kbps
    }

    // ---- running

    /// Starts the clock (main thread).
    func start() {
        var t: VTPixelTransferSession?
        if VTPixelTransferSessionCreate(allocator: nil, pixelTransferSessionOut: &t) == noErr, let t {
            VTSessionSetProperty(t, key: kVTPixelTransferPropertyKey_ScalingMode, value: kVTScalingMode_Letterbox)
            VTSessionSetProperty(t, key: kVTPixelTransferPropertyKey_RealTime, value: kCFBooleanTrue)
            // The stream is ordinary SDR (BT.709), as the desktop maps an HDR game to it
            VTSessionSetProperty(t, key: kVTPixelTransferPropertyKey_DestinationColorPrimaries, value: kCVImageBufferColorPrimaries_ITU_R_709_2)
            VTSessionSetProperty(t, key: kVTPixelTransferPropertyKey_DestinationTransferFunction, value: kCVImageBufferTransferFunction_ITU_R_709_2)
            scaler = t
        }
        makeEncoder()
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
        ct_live_want_game_keyframe()
    }

    /// Ends it (main thread).
    func stop() {
        link?.invalidate()
        link = nil
        repeatTimer?.invalidate()
        repeatTimer = nil
        observers.forEach { NotificationCenter.default.removeObserver($0) }
        observers.removeAll()
        if let s = session { VTCompressionSessionInvalidate(s) }
        session = nil
        if let t = scaler { VTPixelTransferSessionInvalidate(t) }
        scaler = nil
        decodeQueue.sync {
            if let d = decoder { VTDecompressionSessionInvalidate(d) }
            decoder = nil
            format = nil
        }
        gameLock.lock()
        game = nil
        gameLock.unlock()
        stillLock.lock()
        wantStill?(nil)
        wantStill = nil
        stillLock.unlock()
    }

    /// The core wants a key frame (a new connection).
    func keyframe() {
        DispatchQueue.main.async { [weak self] in self?.forceKey = true }
    }

    /// A still of the game for the scenes (JPEG, 640 x 360): the next picture decoded.
    func still(_ done: @escaping (Data?) -> Void) {
        stillLock.lock()
        wantStill?(nil)
        wantStill = done
        stillLock.unlock()
    }

    private func toBackground(_ on: Bool) {
        background = on
        repeatTimer?.invalidate()
        repeatTimer = nil
        if on {
            // No encoder works in the background: the last key frame again, once a second
            repeatTimer = Timer.scheduledTimer(withTimeInterval: 1, repeats: true) { [weak self] _ in self?.repeatKey() }
        } else {
            if let s = session { VTCompressionSessionInvalidate(s) }
            session = nil
            makeEncoder()
            ct_live_want_game_keyframe()
        }
    }

    private func repeatKey() {
        emitLock.lock()
        let key = lastKey
        emitLock.unlock()
        guard !key.isEmpty else { return }
        let time = nextTime()
        key.withUnsafeBytes { ct_live_video($0.bindMemory(to: UInt8.self).baseAddress, key.count, time, 1) }
    }

    private func nextTime() -> Int64 {
        let now = ct_live_clock_ms()
        lastTime = max(lastTime + 1, now)
        return lastTime
    }

    // ---- the game picture, from the core (its threads)

    func gameConfig(codec: Int32, data: Data) {
        decodeQueue.async { [self] in
            hevc = codec != Int32(CT_CODEC_H264)
            makeFormat(data)
            needKey = true
        }
    }

    func gameFrame(_ data: Data, key: Bool) {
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
        DispatchQueue.global().async {
            var image: CGImage?
            VTCreateCGImageFromCVPixelBuffer(buffer, options: nil, imageOut: &image)
            guard let image else { return done(nil) }
            let size = CGSize(width: 640, height: 360)
            let format = UIGraphicsImageRendererFormat()
            format.scale = 1
            let jpeg = UIGraphicsImageRenderer(size: size, format: format).jpegData(withCompressionQuality: 0.8) { ctx in
                UIColor.black.setFill()
                ctx.fill(CGRect(origin: .zero, size: size))
                let w = CGFloat(image.width), h = CGFloat(image.height)
                let s = min(size.width / w, size.height / h)
                let r = CGRect(x: (size.width - w * s) / 2, y: (size.height - h * s) / 2, width: w * s, height: h * s)
                UIImage(cgImage: image).draw(in: r)
            }
            done(jpeg)
        }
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

    // ---- the clock (main thread)

    @objc private func tick() {
        guard !background, let session, let pool = VTCompressionSessionGetPixelBufferPool(session) else {
            if session == nil && !background { makeEncoder() }
            return
        }
        var made: CVPixelBuffer?
        guard CVPixelBufferPoolCreatePixelBuffer(nil, pool, &made) == kCVReturnSuccess, let frame = made else { return }
        gameLock.lock()
        let picture = covered ? nil : game
        gameLock.unlock()
        // Black first (a buffer of the pool may hold an older picture where the bars are), then the game
        withContext(frame) { ctx in
            ctx.setFillColor(UIColor.black.cgColor)
            ctx.fill(CGRect(x: 0, y: 0, width: width, height: height))
        }
        if let picture, let scaler {
            _ = VTPixelTransferSessionTransferImage(scaler, from: picture, to: frame)
        }
        withContext(frame) { ctx in
            if let stage, stage.window != nil {
                // UIKit draws with its origin at the top
                ctx.translateBy(x: 0, y: CGFloat(height))
                ctx.scaleBy(x: 1, y: -1)
                UIGraphicsPushContext(ctx)
                stage.drawHierarchy(in: CGRect(x: 0, y: 0, width: width, height: height), afterScreenUpdates: false)
                UIGraphicsPopContext()
            }
        }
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

    private func makeEncoder() {
        guard !background else { return }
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
                                         compressionSessionOut: &made) == noErr, let s = made else { return }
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
    }

    private func encode(_ image: CVPixelBuffer, _ session: VTCompressionSession) {
        var options: CFDictionary?
        if forceKey { options = [kVTEncodeFrameOptionKey_ForceKeyFrame as String: true] as CFDictionary }
        let time = nextTime()
        let status = VTCompressionSessionEncodeFrame(session, imageBuffer: image, presentationTimeStamp: CMTime(value: time, timescale: 1000),
                                                     duration: CMTime(value: 1, timescale: Int32(fps)),
                                                     frameProperties: options, infoFlagsOut: nil) { [weak self] status, _, sample in
            guard status == noErr, let sample, let self else { return }
            self.emit(sample, time: time)
        }
        if status == noErr {
            forceKey = false
        } else if status == kVTInvalidSessionErr {
            VTCompressionSessionInvalidate(session)
            self.session = nil
        }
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
        out.withUnsafeBytes { ct_live_video($0.bindMemory(to: UInt8.self).baseAddress, out.count, time, key ? 1 : 0) }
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

/// The core's mix as AAC-LC, 48 kHz stereo, 160 kbit/s (AudioConverter), back to the core with its time.
final class LiveAac {
    private var converter: AudioConverterRef?
    private var times: [Int64] = []
    private let input = UnsafeMutablePointer<Int16>.allocate(capacity: 2048)
    private var inputFrames = 0
    private var inputTaken = true
    private var output = [UInt8](repeating: 0, count: 4096)
    private let lock = NSLock()

    init?() {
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
        var rate: UInt32 = 160_000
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
                        ct_live_audio(raw.baseAddress!.assumingMemoryBound(to: UInt8.self), size, t)
                    }
                }
                return s
            }
            if packets == 0 || status != noErr { break }
        }
    }
}
