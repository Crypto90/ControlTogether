// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The picture: H.264 or H.265 as it arrives, handed to AVSampleBufferDisplayLayer, which decodes it
// with the hardware and shows each frame at once. Annex B (start codes) becomes the length-prefixed
// form the layer takes; the parameter sets become its format description. In the background (a
// shared console's sound goes on there) the layer gets nothing, as iOS lets no decoder work there;
// back in front, it starts anew with a key frame. An HDR picture (a PS5's H.265 HDR10) carries its
// colours in the format description: the layer shows it in HDR (EDR) where the screen can, and maps
// it to SDR elsewhere.
//
// The graphics chip's way (GameVideo.swift, for the Quality presets and Smoother motion): the same
// frames go to a decoder of our own instead (VideoToolbox, into pictures Metal can read without a
// copy; or the processor's, Picture.swift's, where Settings › Picture's Hardware decoder says so),
// and each decoded picture to the renderer. HDR stays on the layer's way; so does the rest of the
// session once this way failed.

import AVFoundation
import CTCore
import CoreMedia
import SwiftUI
import UIKit
import VideoToolbox

final class VideoLayer {
    let layer = AVSampleBufferDisplayLayer()
    /// The layer failed or a frame was refused: the host should send a key frame.
    var onNeedKeyframe: (() -> Void)?

    private let queue = DispatchQueue(label: "ct.video")
    /// Settings › Picture's own colours and decoder (Picture.swift), where they are chosen.
    private let stage = PictureStage()
    private var format: CMVideoFormatDescription?
    private var hevc = false
    private var codec = Int32(CT_CODEC_H264)
    private var needKey = true
    private var away = false
    private var observers: [NSObjectProtocol] = []
    /// A still of the next key frame is wanted (a public room's picture in the list): decoded apart, then nil again.
    private var wantStill: ((CGImage?) -> Void)?

    // The graphics chip's way (on `queue`): where decoded pictures go, our decoder, and its troubles
    private var sink: ((CVPixelBuffer) -> Void)?
    private var failedSink: (() -> Void)?
    private var decoder: VTDecompressionSession?
    /// Key frames in a row the decoder could not decode: after a few this way gives up.
    private var keyFailures = 0
    /// The processor's decoder (the stage's) decodes on this way now, instead of VideoToolbox.
    private var onProcessor = false

    // Read from any thread (`lock`): the statistics, the picture's kind and size, whether this way failed
    private let lock = NSLock()
    /// Frames handed on to be shown, and frames left out here (waiting for a key frame, or not decoded), since asked.
    private var shownCount = 0
    private var droppedCount = 0
    private var decodeTime = 0.0
    private var decoded = 0
    private var hdrNow = false
    private var gpuGaveUp = false
    private var size = CGSize.zero

    init() {
        layer.videoGravity = .resizeAspect
        layer.backgroundColor = UIColor.black.cgColor
        if #available(iOS 17.0, *) { layer.wantsExtendedDynamicRangeContent = true }
        stage.onNeedKeyframe = { [weak self] in self?.onNeedKeyframe?() }
        let center = NotificationCenter.default
        observers.append(center.addObserver(forName: UIApplication.didEnterBackgroundNotification, object: nil, queue: nil) { [weak self] _ in
            self?.queue.async { self?.away = true }
        })
        observers.append(center.addObserver(forName: UIApplication.willEnterForegroundNotification, object: nil, queue: nil) { [weak self] _ in
            self?.restart()
        })
    }

    deinit {
        observers.forEach { NotificationCenter.default.removeObserver($0) }
        if let decoder { VTDecompressionSessionInvalidate(decoder) }
    }

    func configure(codec: Int32, data: Data) {
        queue.async { [self] in
            hevc = codec != Int32(CT_CODEC_H264)
            self.codec = codec
            stage.config = data
            makeFormat(from: data)
            needKey = true
        }
    }

    func frame(_ data: Data, key: Bool) {
        queue.async { [self] in
            if away { return } // the next key frame is asked for when the app is back
            if key {
                makeFormat(from: data) // parameter sets in band, as some hosts send them
            }
            guard let format else { return }
            if needKey && !key { count(dropped: 1); return }
            if sink != nil {
                // Settings › Picture's Hardware decoder: the processor's (Off, or Auto after the chip's failed) or the chip's
                let processor = stage.processorWanted
                if processor != onProcessor {
                    // Another decoder from here on: it starts at a key frame
                    onProcessor = processor
                    dropDecoder()
                    stage.reset()
                    if !key {
                        needKey = true
                        count(dropped: 1)
                        onNeedKeyframe?()
                        return
                    }
                }
                if processor {
                    decodeOnProcessor(data, key: key, format: format)
                } else {
                    decode(data, key: key, format: format)
                }
                return
            }
            if layer.status == .failed {
                stage.layerFailed() // Auto: the processor's decoder after the chip's failed again and again
                layer.flush()
                needKey = true
                count(dropped: 1)
                onNeedKeyframe?()
                return
            }
            needKey = false
            guard let sample = sampleBuffer(lengthPrefixed(data), format: format) else { return }
            // The colours or the processor's decoder (Picture.swift) take it where chosen; else the layer decodes it
            if !stage.take(sample, annexB: data, key: key, codec: codec, format: format, layer: layer) { layer.enqueue(sample) }
            count(shown: 1)
            if key { still(from: sample, format: format) }
        }
    }

    /// For the statistics: frames shown and dropped here since the last call (not from the queue).
    func takeCounts() -> (shown: Int, dropped: Int) {
        lock.lock()
        defer { lock.unlock() }
        let c = (shown: shownCount, dropped: droppedCount)
        shownCount = 0
        droppedCount = 0
        return c
    }

    /// For the statistics: a picture's time in the decoder (ms) since the last call; -1 when not known (the layer's way).
    func takeDecodeMs() -> Double {
        lock.lock()
        defer { lock.unlock() }
        let ms = decoded > 0 ? decodeTime / Double(decoded) * 1000 : -1
        decodeTime = 0
        decoded = 0
        return ms
    }

    private func count(shown: Int = 0, dropped: Int = 0) {
        lock.lock()
        shownCount += shown
        droppedCount += dropped
        lock.unlock()
    }

    /// The picture is HDR (by its codec or its colours): it is shown the layer's way. Any thread.
    var isHdr: Bool {
        lock.lock()
        defer { lock.unlock() }
        return hdrNow
    }

    /// The graphics chip's way failed in this session: the layer's way from now on. Any thread.
    var gpuFailed: Bool {
        get {
            lock.lock()
            defer { lock.unlock() }
            return gpuGaveUp
        }
        set {
            lock.lock()
            gpuGaveUp = newValue
            lock.unlock()
        }
    }

    /// The picture's size as its parameter sets say (zero before the first). Any thread.
    var pictureSize: CGSize {
        lock.lock()
        defer { lock.unlock() }
        return size
    }

    /// The picture of the next key frame, decoded on its own (the layer cannot be read back); nil without one.
    func nextStill(_ done: @escaping (CGImage?) -> Void) {
        queue.async { [self] in
            wantStill?(nil)
            wantStill = done
        }
    }

    private func still(from sample: CMSampleBuffer, format: CMVideoFormatDescription) {
        guard let done = wantStill else { return }
        wantStill = nil
        done(still(sample, format: format))
    }

    private func still(_ sample: CMSampleBuffer, format: CMVideoFormatDescription) -> CGImage? {
        var session: VTDecompressionSession?
        let attributes = [kCVPixelBufferPixelFormatTypeKey: kCVPixelFormatType_32BGRA] as CFDictionary
        guard VTDecompressionSessionCreate(allocator: nil, formatDescription: format, decoderSpecification: nil,
                                           imageBufferAttributes: attributes, outputCallback: nil,
                                           decompressionSessionOut: &session) == noErr, let session else { return nil }
        defer { VTDecompressionSessionInvalidate(session) }
        var image: CGImage?
        let status = VTDecompressionSessionDecodeFrame(session, sampleBuffer: sample, flags: [], infoFlagsOut: nil) { status, _, buffer, _, _ in
            if status == noErr, let buffer { VTCreateCGImageFromCVPixelBuffer(buffer, options: nil, imageOut: &image) }
        }
        VTDecompressionSessionWaitForAsynchronousFrames(session)
        return status == noErr ? image : nil
    }

    /// The layer starts anew (back from the background): a key frame first.
    func restart() {
        queue.async { [self] in
            away = false
            stage.reset()
            layer.flush()
            // iOS may have taken the decoder away while in the background: a new one with the key frame
            dropDecoder()
            needKey = true
            onNeedKeyframe?()
        }
    }

    // ---- the graphics chip's way

    /**
     Decoded pictures to `sink` (on the decoder's thread) instead of the layer; nil: the layer's way
     again. Either way it starts with the next key frame, asked for now. `failed` is called once (on
     the main thread) when this way cannot go on: an HDR picture, or the decoder failing; the layer
     shows the picture from then on.
     */
    func decode(to sink: ((CVPixelBuffer) -> Void)?, failed: (() -> Void)? = nil) {
        queue.async { [self] in
            let was = self.sink != nil
            self.sink = sink
            failedSink = sink == nil ? nil : failed
            keyFailures = 0
            onProcessor = false
            if sink == nil { dropDecoder() }
            guard was != (sink != nil) else { return }
            layer.flush()
            needKey = true
            onNeedKeyframe?()
        }
    }

    /// This way gives up for the rest of the session (on `queue`): the layer takes over at the next key frame.
    private func giveUp(_ why: String) {
        guard sink != nil else { return }
        NSLog("ControlTogether picture: shown the plain way from now on (%@)", why)
        gpuFailed = true
        let failed = failedSink
        sink = nil
        failedSink = nil
        dropDecoder()
        layer.flush()
        needKey = true
        onNeedKeyframe?()
        if let failed { DispatchQueue.main.async { failed() } }
    }

    private func dropDecoder() {
        if let decoder {
            VTDecompressionSessionWaitForAsynchronousFrames(decoder)
            VTDecompressionSessionInvalidate(decoder)
        }
        decoder = nil
    }

    /// Our decoder for the picture as it is now: a new one when the format changed beyond what it takes.
    private func decoder(for format: CMVideoFormatDescription) -> VTDecompressionSession? {
        if let decoder, VTDecompressionSessionCanAcceptFormatDescription(decoder, formatDescription: format) { return decoder }
        dropDecoder()
        var full = false
        if let range = CMFormatDescriptionGetExtension(format, extensionKey: kCMFormatDescriptionExtension_FullRangeVideo) as? Bool {
            full = range
        }
        // Two planes (Y, then Cb and Cr), 8 bits, in memory the graphics chip reads as it is
        let attributes: [CFString: Any] = [
            kCVPixelBufferPixelFormatTypeKey: full ? kCVPixelFormatType_420YpCbCr8BiPlanarFullRange
                : kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange,
            kCVPixelBufferMetalCompatibilityKey: true,
            kCVPixelBufferIOSurfacePropertiesKey: [:] as CFDictionary,
        ]
        var made: VTDecompressionSession?
        let status = VTDecompressionSessionCreate(allocator: nil, formatDescription: format, decoderSpecification: nil,
                                                  imageBufferAttributes: attributes as CFDictionary, outputCallback: nil,
                                                  decompressionSessionOut: &made)
        guard status == noErr, let made else {
            giveUp("no decoder (\(status))")
            return nil
        }
        VTSessionSetProperty(made, key: kVTDecompressionPropertyKey_RealTime, value: kCFBooleanTrue)
        decoder = made
        return made
    }

    /// A frame through our decoder, its picture to the sink (on `queue`).
    private func decode(_ data: Data, key: Bool, format: CMVideoFormatDescription) {
        if isHdr {
            giveUp("an HDR picture")
            return
        }
        guard let d = decoder(for: format) else { return }
        needKey = false
        guard let sample = sampleBuffer(lengthPrefixed(data), format: format) else { return }
        let started = CACurrentMediaTime()
        var result = OSStatus(kVTVideoDecoderBadDataErr)
        var delivered = false
        // Neither asynchronous nor in display order: the picture comes before this returns, on this queue
        let status = VTDecompressionSessionDecodeFrame(d, sampleBuffer: sample, flags: [], infoFlagsOut: nil) { [weak self] status, _, image, _, _ in
            result = status
            guard let self, status == noErr, let image else { return }
            delivered = true
            let took = CACurrentMediaTime() - started
            self.lock.lock()
            self.shownCount += 1
            self.decodeTime += took
            self.decoded += 1
            self.lock.unlock()
            self.sink?(image)
        }
        if status == noErr && result == noErr {
            if !delivered { count(dropped: 1) } // the decoder let it go without a picture
            if key {
                keyFailures = 0
                still(from: sample, format: format)
            }
            return
        }
        // Not decoded (a frame that lost a piece, or the decoder gone): again from the next key frame
        count(dropped: 1)
        if status == OSStatus(kVTInvalidSessionErr) || result == OSStatus(kVTInvalidSessionErr) { dropDecoder() }
        // Counted as the layer's failures are: Auto goes on with the processor's decoder after a few
        stage.layerFailed()
        if stage.processorWanted {
            keyFailures = 0
        } else if key {
            keyFailures += 1
            if keyFailures >= 3 {
                giveUp("key frames not decoded (\(status))")
                return
            }
        }
        needKey = true
        onNeedKeyframe?()
    }

    /// A frame through the processor's decoder (Picture.swift's), its picture to the sink (on `queue`).
    private func decodeOnProcessor(_ data: Data, key: Bool, format: CMVideoFormatDescription) {
        if isHdr {
            giveUp("an HDR picture")
            return
        }
        needKey = false
        let started = CACurrentMediaTime()
        var lost = false
        let image = stage.decodeOnProcessor(key ? stage.config + data : data, codec: codec, lost: &lost)
        if let image {
            let took = CACurrentMediaTime() - started
            lock.lock()
            shownCount += 1
            decodeTime += took
            decoded += 1
            lock.unlock()
            sink?(image)
        } else {
            count(dropped: 1)
        }
        if lost {
            // It lost its place: again from the next key frame
            needKey = true
            onNeedKeyframe?()
            return
        }
        if key, wantStill != nil, let sample = sampleBuffer(lengthPrefixed(data), format: format) {
            still(from: sample, format: format)
        }
    }

    // ---- Annex B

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

    private func makeFormat(from data: Data) {
        let units = nalUnits(data)
        func first(_ t: Int) -> Data? { units.first { type(of: $0) == t } }
        var made: CMVideoFormatDescription?
        var hdr = false
        if hevc {
            guard let vps = first(32), let sps = first(33), let pps = first(34) else { return }
            let sets = [vps, sps, pps]
            let colours = hdrColours(data)
            hdr = colours != nil || codec == Int32(CT_CODEC_H265_HDR)
            withPointers(sets) { pointers, sizes in
                CMVideoFormatDescriptionCreateFromHEVCParameterSets(allocator: nil, parameterSetCount: sets.count,
                    parameterSetPointers: pointers, parameterSetSizes: sizes, nalUnitHeaderLength: 4,
                    extensions: colours, formatDescriptionOut: &made)
            }
        } else {
            guard let sps = first(7), let pps = first(8) else { return }
            let sets = [sps, pps]
            withPointers(sets) { pointers, sizes in
                CMVideoFormatDescriptionCreateFromH264ParameterSets(allocator: nil, parameterSetCount: sets.count,
                    parameterSetPointers: pointers, parameterSetSizes: sizes, nalUnitHeaderLength: 4,
                    formatDescriptionOut: &made)
            }
        }
        if let made {
            format = made
            let d = CMVideoFormatDescriptionGetPresentationDimensions(made, usePixelAspectRatio: true, useCleanAperture: true)
            lock.lock()
            hdrNow = hdr
            size = d
            lock.unlock()
        }
    }

    /**
     An HDR picture's colours (PQ or HLG in BT.2020, as its sequence parameter set says, or HDR10 when
     only the codec says so) for its format description; nil for SDR, whose description stays as the
     parameter sets make it.
     */
    private func hdrColours(_ data: Data) -> CFDictionary? {
        var c = ct_video_color()
        let read = data.withUnsafeBytes { raw in
            ct_video_color_read(codec, raw.bindMemory(to: UInt8.self).baseAddress, data.count, &c)
        }
        if read == 0 {
            guard codec == Int32(CT_CODEC_H265_HDR) else { return nil }
            c.primaries = 9; c.transfer = 16; c.matrix = 9; c.full_range = 0; c.hdr = 1
        }
        guard c.hdr != 0 else { return nil }
        let colours: [CFString: Any] = [
            kCMFormatDescriptionExtension_ColorPrimaries: c.primaries == 1 ? kCMFormatDescriptionColorPrimaries_ITU_R_709_2
                : kCMFormatDescriptionColorPrimaries_ITU_R_2020,
            kCMFormatDescriptionExtension_TransferFunction: c.transfer == 18 ? kCMFormatDescriptionTransferFunction_ITU_R_2100_HLG
                : kCMFormatDescriptionTransferFunction_SMPTE_ST_2084_PQ,
            kCMFormatDescriptionExtension_YCbCrMatrix: c.matrix == 1 ? kCMFormatDescriptionYCbCrMatrix_ITU_R_709_2
                : kCMFormatDescriptionYCbCrMatrix_ITU_R_2020,
            kCMFormatDescriptionExtension_FullRangeVideo: c.full_range != 0,
        ]
        return colours as CFDictionary
    }

    private func withPointers(_ sets: [Data], _ body: (UnsafePointer<UnsafePointer<UInt8>>, UnsafePointer<Int>) -> Void) {
        let copies = sets.map { d -> UnsafeMutablePointer<UInt8> in
            let p = UnsafeMutablePointer<UInt8>.allocate(capacity: d.count)
            d.copyBytes(to: p, count: d.count)
            return p
        }
        defer { copies.forEach { $0.deallocate() } }
        let pointers = copies.map { UnsafePointer($0) }
        let sizes = sets.map { $0.count }
        pointers.withUnsafeBufferPointer { pp in
            sizes.withUnsafeBufferPointer { sp in body(pp.baseAddress!, sp.baseAddress!) }
        }
    }

    /// Each NAL unit with its length in front (4 bytes, big endian), without the parameter sets.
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
            sampleSizeArray: &size, sampleBufferOut: &sample) == noErr, let sample else { return nil }
        if let attachments = CMSampleBufferGetSampleAttachmentsArray(sample, createIfNecessary: true) {
            let dict = unsafeBitCast(CFArrayGetValueAtIndex(attachments, 0), to: CFMutableDictionary.self)
            CFDictionarySetValue(dict, Unmanaged.passUnretained(kCMSampleAttachmentKey_DisplayImmediately).toOpaque(),
                                 Unmanaged.passUnretained(kCFBooleanTrue).toOpaque())
        }
        return sample
    }
}

/** The layer in a view, filling the screen; the picture keeps its shape (one's own console's picture). */
struct VideoView: UIViewRepresentable {
    let video: VideoLayer

    final class Host: UIView {
        var video: VideoLayer?
        override func layoutSubviews() {
            super.layoutSubviews()
            CATransaction.begin()
            CATransaction.setDisableActions(true)
            video?.layer.frame = bounds
            CATransaction.commit()
        }
    }

    func makeUIView(context: Context) -> Host {
        let v = Host()
        v.backgroundColor = .black
        v.video = video
        v.layer.addSublayer(video.layer)
        return v
    }

    func updateUIView(_ uiView: Host, context: Context) {}
}

/// HDR from one's own PS5: asked for where this screen shows HDR (EDR) and the setting is on.
enum Hdr {
    /// This screen shows more than SDR's brightness (an HDR or XDR screen). The main thread's.
    static var supported: Bool { UIScreen.main.potentialEDRHeadroom > 1.0 }

    /// Settings › Picture › HDR, on unless switched off.
    static var wanted: Bool {
        get { UserDefaults.standard.object(forKey: "console_hdr") as? Bool ?? true }
        set { UserDefaults.standard.set(newValue, forKey: "console_hdr") }
    }

    /// Whether to ask one's own PS5 for HDR now. The main thread's.
    static var consoleWanted: Bool { wanted && supported }
}
