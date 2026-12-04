// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The picture: H.264 or H.265 as it arrives, handed to AVSampleBufferDisplayLayer, which decodes it
// with the hardware and shows each frame at once. Annex B (start codes) becomes the length-prefixed
// form the layer takes; the parameter sets become its format description. In the background (a
// shared console's sound goes on there) the layer gets nothing, as iOS lets no decoder work there;
// back in front, it starts anew with a key frame. An HDR picture (a PS5's H.265 HDR10) carries its
// colours in the format description: the layer shows it in HDR (EDR) where the screen can, and maps
// it to SDR elsewhere. While Settings › Picture's Rendering or Your screen ask for the renderer
// (Rendering.swift), each frame is decoded here (Picture.swift's stage: VideoToolbox, 10 bits for
// HDR, or the processor's decoder where Settings › Picture's Hardware decoder says so) and drawn by
// it onto a Metal layer over this one, Settings › Picture's colours with it; HDR too. Once the
// renderer failed on this device, the layer shows the picture again for the rest of the app's run.

import AVFoundation
import CTCore
import CoreMedia
import SwiftUI
import UIKit
import VideoToolbox

final class VideoLayer {
    let layer = AVSampleBufferDisplayLayer()
    /// The renderer's layer, over the display layer; shown while the renderer draws (Rendering.swift).
    let metal = CAMetalLayer()
    let renderer: PictureRenderer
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

    // Read from any thread (`lock`): the statistics, the picture's kind and size
    private let lock = NSLock()
    /// Frames handed on to be shown, and frames left out here (waiting for a key frame, or not decoded), since asked.
    private var shownCount = 0
    private var droppedCount = 0
    private var decodeTime = 0.0
    private var decoded = 0
    private var hdrNow = false
    private var size = CGSize.zero

    init() {
        layer.videoGravity = .resizeAspect
        layer.backgroundColor = UIColor.black.cgColor
        if #available(iOS 17.0, *) { layer.wantsExtendedDynamicRangeContent = true }
        metal.isHidden = true
        renderer = PictureRenderer(layer: metal)
        stage.onNeedKeyframe = { [weak self] in self?.onNeedKeyframe?() }
        stage.renderer = renderer
        stage.showRenderer = { [weak self] on in
            DispatchQueue.main.async {
                CATransaction.begin()
                CATransaction.setDisableActions(true)
                self?.metal.isHidden = !on
                CATransaction.commit()
            }
        }
        // The renderer failed here: the display layer shows the picture again, from a key frame
        renderer.onFailed = { [weak self] in self?.restart() }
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
    }

    func configure(codec: Int32, data: Data) {
        queue.async { [self] in
            hevc = codec != Int32(CT_CODEC_H264)
            self.codec = codec
            stage.config = data
            stage.colour = streamColour(data)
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
            let started = CACurrentMediaTime()
            if !stage.take(sample, annexB: data, key: key, codec: codec, format: format, layer: layer) { layer.enqueue(sample) }
            if stage.decodesHere {
                // Decoded here (the colours, the processor's decoder, the renderer): its time for the statistics
                let took = CACurrentMediaTime() - started
                lock.lock()
                decodeTime += took
                decoded += 1
                lock.unlock()
            }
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

    /// For the statistics: a picture's time in the decoder (ms) since the last call; -1 when not known (the layer decodes).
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

    /// The picture is HDR (by its codec or its colours). Any thread.
    var isHdr: Bool {
        lock.lock()
        defer { lock.unlock() }
        return hdrNow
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
            needKey = true
            onNeedKeyframe?()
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

    /// The picture's colours as its parameter sets say (HDR10 when only the codec says HDR), for the renderer.
    private func streamColour(_ data: Data) -> ct_video_color? {
        var c = ct_video_color()
        let read = data.withUnsafeBytes { raw in
            ct_video_color_read(codec, raw.bindMemory(to: UInt8.self).baseAddress, data.count, &c)
        }
        if read != 0 { return c }
        guard codec == Int32(CT_CODEC_H265_HDR) else { return nil }
        c.primaries = 9; c.transfer = 16; c.matrix = 9; c.full_range = 0; c.bit_depth = 10; c.hdr = 1
        return c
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
            // The renderer's layer over it, as many pixels as the screen has there
            let scale = window?.screen.scale ?? UIScreen.main.scale
            video?.metal.frame = bounds
            video?.metal.contentsScale = scale
            CATransaction.commit()
            if bounds.width > 0 && bounds.height > 0 {
                video?.renderer.resize(width: Int(bounds.width * scale), height: Int(bounds.height * scale))
            }
        }
    }

    func makeUIView(context: Context) -> Host {
        let v = Host()
        v.backgroundColor = .black
        v.video = video
        v.layer.addSublayer(video.layer)
        v.layer.addSublayer(video.metal)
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
