// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The game picture as the desktop's Settings › Picture has it, where an iPhone or iPad has the same:
// Decoding › Hardware decoder (Auto, VideoToolbox, Off: the processor), the Colour settings of its
// custom renderer settings, and hiding the mouse pointer over the picture.
//
// With the colours as they are and the hardware decoding, the display layer decodes and shows the
// stream itself, as before (Video.swift). Otherwise this stage decodes each frame (VideoToolbox, or
// the core's decoder on the processor: FFmpeg's H.264 and H.265 decoders) and either hands it to the
// desktop's renderer (Settings › Picture › Rendering and Your screen, Rendering.swift), which draws
// the colours too, or puts the core's colour matrix on it with Core Image and hands the finished
// picture to the same layer.

import AVFoundation
import CoreImage
import CTCore
import SwiftUI
import UIKit
import VideoToolbox

/// Settings › Picture's choices, kept with the app's other settings (UserDefaults).
enum PictureSettings {
    private static var d: UserDefaults { .standard }

    /// Hardware decoder: 0 Auto (the graphics chip when it can), 1 VideoToolbox (the graphics chip only), 2 Off: the processor.
    static var decoder: Int {
        get { d.integer(forKey: "picture_decoder") }
        set { d.set(newValue, forKey: "picture_decoder") }
    }
    /// Whether this build has the decoder on the processor (the core with FFmpeg).
    static let processorDecoder = ct_softdec_available() != 0

    /// Adjust the colours: on, as the desktop's (it changes nothing while the values are neutral).
    static var colours: Bool {
        get { d.object(forKey: "picture_colours") as? Bool ?? true }
        set { d.set(newValue, forKey: "picture_colours"); RenderSettings.changed() }
    }
    /// Preset: 0 Custom, 1 Neutral.
    static var preset: Int {
        get { d.integer(forKey: "picture_colour_preset") }
        set { d.set(newValue, forKey: "picture_colour_preset"); RenderSettings.changed() }
    }
    private static func float(_ key: String, _ neutral: Float) -> Float { d.object(forKey: key) as? Float ?? neutral }
    // Each change goes to the renderer too, which draws the colours where it draws (Rendering.swift)
    static var brightness: Float { get { float("picture_brightness", 0) } set { d.set(newValue, forKey: "picture_brightness"); RenderSettings.changed() } }
    static var contrast: Float { get { float("picture_contrast", 1) } set { d.set(newValue, forKey: "picture_contrast"); RenderSettings.changed() } }
    static var saturation: Float { get { float("picture_saturation", 1) } set { d.set(newValue, forKey: "picture_saturation"); RenderSettings.changed() } }
    static var hue: Float { get { float("picture_hue", 0) } set { d.set(newValue, forKey: "picture_hue"); RenderSettings.changed() } }
    static var gamma: Float { get { float("picture_gamma", 1) } set { d.set(newValue, forKey: "picture_gamma"); RenderSettings.changed() } }
    static var temperature: Float { get { float("picture_temperature", 0) } set { d.set(newValue, forKey: "picture_temperature"); RenderSettings.changed() } }

    /// Hide the mouse pointer while streaming: on, as the desktop's.
    static var hidePointer: Bool {
        get { d.object(forKey: "picture_hide_pointer") as? Bool ?? true }
        set { d.set(newValue, forKey: "picture_hide_pointer") }
    }

    /// The colours to apply now; nil when they change nothing.
    static var adjust: ct_picture_adjust? {
        guard colours, preset == 0 else { return nil }
        var a = ct_picture_adjust(brightness: brightness, contrast: contrast, saturation: saturation, hue: hue,
                                  gamma: gamma, temperature: temperature)
        return ct_picture_is_neutral(&a) != 0 ? nil : a
    }
}

/**
 * One picture's own decoding and colouring, on its VideoLayer's queue. `take` says whether it took
 * the frame; when it does not, the layer decodes it as before.
 */
final class PictureStage {
    /// The layer to draw into should get a key frame (a new decoder starts there).
    var onNeedKeyframe: (() -> Void)?
    /// The stream's parameter sets (video_config), put before each key frame for the processor's decoder.
    var config = Data()
    /// The stream's colours, as its parameter sets say (for the renderer: HDR, ten bits).
    var colour: ct_video_color?
    /// The desktop's renderer (Rendering.swift), and showing its layer over the display layer.
    var renderer: PictureRenderer?
    var showRenderer: ((Bool) -> Void)?

    private var hardware: VTDecompressionSession?
    private var hardwareFormat: CMVideoFormatDescription?
    private var hardwareTenBit = false
    private var processor: OpaquePointer?
    private var processorCodec: Int32 = -1
    /// Auto after the graphics chip failed: the processor's for the rest of this picture.
    private var fellBack = false
    private var failures = 0
    private var lastFailure = 0.0
    /// What the last frame went through: 0 the layer itself, 1 VideoToolbox here, 2 the processor here; the
    /// renderer after VideoToolbox (3) or the processor (4).
    private var mode = 0
    private var waitKey = false
    /// The frames are decoded here (not by the layer): for the statistics' decoding time.
    var decodesHere: Bool { mode != 0 }
    private let context = CIContext(options: [.workingColorSpace: NSNull(), .outputColorSpace: NSNull(), .cacheIntermediates: false])
    private var pool: CVPixelBufferPool?
    private var poolSize = CGSize.zero
    private var nv12Pool: CVPixelBufferPool?
    private var nv12Size = CGSize.zero
    private var nv12Full = false

    deinit { reset() }

    /// The layer was flushed (back from the background): decoders start anew.
    func reset() {
        if let s = hardware { VTDecompressionSessionInvalidate(s) }
        hardware = nil
        hardwareFormat = nil
        if let p = processor { ct_softdec_free(p) }
        processor = nil
        processorCodec = -1
    }

    /// The layer failed to decode (status .failed): three times within ten seconds, and Auto goes on with the processor.
    func layerFailed() {
        guard PictureSettings.decoder == 0, PictureSettings.processorDecoder, !fellBack else { return }
        let now = ProcessInfo.processInfo.systemUptime
        failures = now - lastFailure < 10 ? failures + 1 : 1
        lastFailure = now
        if failures >= 3 {
            fellBack = true
            NSLog("ControlTogether picture: the graphics chip's decoder failed, the processor decodes from now on")
        }
    }

    /// The processor's decoder is the one now: Off: the processor, or Auto after the graphics chip's failed (where the build has it).
    var processorWanted: Bool {
        PictureSettings.processorDecoder && (PictureSettings.decoder == 2 || (PictureSettings.decoder == 0 && fellBack))
    }

    /// A frame: decoded and coloured here when the settings want it, and shown on `layer`.
    func take(_ sample: CMSampleBuffer, annexB: Data, key: Bool, codec: Int32, format: CMVideoFormatDescription,
              layer: AVSampleBufferDisplayLayer) -> Bool {
        let adjust = PictureSettings.adjust
        let wantProcessor = processorWanted
        // The renderer, unless it would take HDR from an HDR picture (no HDR surface here: Rendering.swift)
        let render = renderer != nil && RenderSettings.wanted && !(RenderSettings.noHdr && (colour?.hdr ?? 0) != 0)
        var now = render ? (wantProcessor ? 4 : 3) : wantProcessor ? 2 : adjust != nil ? 1 : 0
        if now != mode {
            // The renderer from here on, or not any more
            if now >= 3 && mode < 3 {
                if renderer?.start(colour: colour) == true {
                    showRenderer?(true)
                } else {
                    RenderSettings.fail()
                    NSLog("ControlTogether renderer: libplacebo cannot draw here: the picture goes on as before")
                    now = wantProcessor ? 2 : adjust != nil ? 1 : 0
                }
            } else if now < 3 && mode >= 3 {
                showRenderer?(false)
                renderer?.stop()
            }
        }
        if now != mode {
            // Another decoder from here on: the layer is emptied for it, and it starts at a key frame
            mode = now
            reset()
            layer.flush()
            startAtKey()
        }
        if waitKey {
            if !key { return true }
            waitKey = false
        }
        guard now != 0 else { return false }
        // Ten bits for an HDR picture the renderer draws; else NV12 as before
        let tenBit = now == 3 && (colour?.bit_depth ?? 8) > 8
        var lost = false
        let image = now == 2 || now == 4 ? decodeOnProcessor(key ? config + annexB : annexB, codec: codec, lost: &lost)
            : decodeOnChip(sample, format: format, tenBit: tenBit)
        if lost { startAtKey() }
        guard let image else { return true }
        if now >= 3 {
            renderer?.push(image)
            return true
        }
        guard let shown = colour(image, adjust) ?? (adjust == nil ? image : nil), let out = sampleBuffer(shown) else { return true }
        layer.enqueue(out)
        return true
    }

    /// Frames are left out until the next key frame, which the host is asked for (once).
    private func startAtKey() {
        waitKey = true
        onNeedKeyframe?()
    }

    // ---- Decoding

    private func decodeOnChip(_ sample: CMSampleBuffer, format: CMVideoFormatDescription, tenBit: Bool = false) -> CVPixelBuffer? {
        if hardware == nil || hardwareTenBit != tenBit || hardwareFormat.map({ !CMFormatDescriptionEqual($0, otherFormatDescription: format) }) ?? true {
            if let s = hardware { VTDecompressionSessionInvalidate(s) }
            hardware = nil
            hardwareTenBit = tenBit
            let attributes: [CFString: Any] = [
                kCVPixelBufferPixelFormatTypeKey: tenBit ? kCVPixelFormatType_420YpCbCr10BiPlanarVideoRange : kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange,
                kCVPixelBufferIOSurfacePropertiesKey: [:] as [String: Any],
            ]
            var made: VTDecompressionSession?
            guard VTDecompressionSessionCreate(allocator: nil, formatDescription: format, decoderSpecification: nil,
                                               imageBufferAttributes: attributes as CFDictionary, outputCallback: nil,
                                               decompressionSessionOut: &made) == noErr, let made else { return nil }
            VTSessionSetProperty(made, key: kVTDecompressionPropertyKey_RealTime, value: kCFBooleanTrue)
            hardware = made
            hardwareFormat = format
        }
        guard let session = hardware else { return nil }
        var out: CVPixelBuffer?
        let status = VTDecompressionSessionDecodeFrame(session, sampleBuffer: sample, flags: [], infoFlagsOut: nil) { status, _, buffer, _, _ in
            if status == noErr { out = buffer }
        }
        VTDecompressionSessionWaitForAsynchronousFrames(session)
        if status != noErr {
            // VideoToolbox's own failure counts as the layer's would (Auto's way to the processor)
            reset()
            layerFailed()
            startAtKey()
        }
        return out
    }

    /**
     A frame through the processor's decoder (the parameter sets before a key frame): its picture
     (8-bit NV12 the graphics chip can read), or nil while none is ready. `lost` when it lost its
     place: frames again from the next key frame. For the colours and for the renderer (take).
     */
    func decodeOnProcessor(_ data: Data, codec: Int32, lost: inout Bool) -> CVPixelBuffer? {
        if processor == nil || processorCodec != codec {
            if let p = processor { ct_softdec_free(p) }
            processor = ct_softdec_new(codec)
            processorCodec = codec
        }
        guard let p = processor else { return nil }
        var w: Int32 = 0, h: Int32 = 0, full: Int32 = 0
        let r = data.withUnsafeBytes { raw in
            ct_softdec_decode(p, raw.bindMemory(to: UInt8.self).baseAddress, data.count, &w, &h, &full)
        }
        if r < 0 {
            lost = true
            return nil
        }
        guard r == 1, w > 0, h > 0 else { return nil }
        let size = CGSize(width: Int(w), height: Int(h))
        if nv12Pool == nil || nv12Size != size || nv12Full != (full != 0) {
            let format = full != 0 ? kCVPixelFormatType_420YpCbCr8BiPlanarFullRange : kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange
            nv12Pool = makePool(format, size)
            nv12Size = size
            nv12Full = full != 0
        }
        guard let pool = nv12Pool else { return nil }
        var buffer: CVPixelBuffer?
        guard CVPixelBufferPoolCreatePixelBuffer(nil, pool, &buffer) == kCVReturnSuccess, let buffer else { return nil }
        CVPixelBufferLockBaseAddress(buffer, [])
        if let y = CVPixelBufferGetBaseAddressOfPlane(buffer, 0), let uv = CVPixelBufferGetBaseAddressOfPlane(buffer, 1) {
            ct_softdec_nv12(p, y.assumingMemoryBound(to: UInt8.self), CVPixelBufferGetBytesPerRowOfPlane(buffer, 0),
                            uv.assumingMemoryBound(to: UInt8.self), CVPixelBufferGetBytesPerRowOfPlane(buffer, 1))
        }
        CVPixelBufferUnlockBaseAddress(buffer, [])
        // The stream's colours as consoles and computers send them: BT.709
        CVBufferSetAttachment(buffer, kCVImageBufferYCbCrMatrixKey, kCVImageBufferYCbCrMatrix_ITU_R_709_2, .shouldPropagate)
        CVBufferSetAttachment(buffer, kCVImageBufferColorPrimariesKey, kCVImageBufferColorPrimaries_ITU_R_709_2, .shouldPropagate)
        CVBufferSetAttachment(buffer, kCVImageBufferTransferFunctionKey, kCVImageBufferTransferFunction_ITU_R_709_2, .shouldPropagate)
        return buffer
    }

    // ---- The colours

    /// The core's matrix (ct_picture_matrix) on R'G'B' as decoded, then its exponent: nil without colours to apply.
    private func colour(_ buffer: CVPixelBuffer, _ adjust: ct_picture_adjust?) -> CVPixelBuffer? {
        guard var a = adjust else { return nil }
        var m = [Float](repeating: 0, count: 12)
        let exponent = ct_picture_matrix(&a, &m)
        var image = CIImage(cvPixelBuffer: buffer)
        image = image.applyingFilter("CIColorMatrix", parameters: [
            "inputRVector": CIVector(x: CGFloat(m[0]), y: CGFloat(m[1]), z: CGFloat(m[2]), w: 0),
            "inputGVector": CIVector(x: CGFloat(m[3]), y: CGFloat(m[4]), z: CGFloat(m[5]), w: 0),
            "inputBVector": CIVector(x: CGFloat(m[6]), y: CGFloat(m[7]), z: CGFloat(m[8]), w: 0),
            "inputAVector": CIVector(x: 0, y: 0, z: 0, w: 1),
            "inputBiasVector": CIVector(x: CGFloat(m[9]), y: CGFloat(m[10]), z: CGFloat(m[11]), w: 0),
        ])
        image = image.applyingFilter("CIColorClamp", parameters: [
            "inputMinComponents": CIVector(x: 0, y: 0, z: 0, w: 0), "inputMaxComponents": CIVector(x: 1, y: 1, z: 1, w: 1),
        ])
        if abs(exponent - 1) > 0.0005 {
            image = image.applyingFilter("CIGammaAdjust", parameters: ["inputPower": exponent])
        }
        let size = CGSize(width: CVPixelBufferGetWidth(buffer), height: CVPixelBufferGetHeight(buffer))
        if pool == nil || poolSize != size {
            pool = makePool(kCVPixelFormatType_32BGRA, size)
            poolSize = size
        }
        guard let pool else { return nil }
        var out: CVPixelBuffer?
        guard CVPixelBufferPoolCreatePixelBuffer(nil, pool, &out) == kCVReturnSuccess, let out else { return nil }
        context.render(image, to: out, bounds: CGRect(origin: .zero, size: size), colorSpace: nil)
        return out
    }

    private func makePool(_ format: OSType, _ size: CGSize) -> CVPixelBufferPool? {
        let attributes: [CFString: Any] = [
            kCVPixelBufferPixelFormatTypeKey: format,
            kCVPixelBufferWidthKey: Int(size.width),
            kCVPixelBufferHeightKey: Int(size.height),
            kCVPixelBufferIOSurfacePropertiesKey: [:] as [String: Any],
            kCVPixelBufferMetalCompatibilityKey: true,
        ]
        var pool: CVPixelBufferPool?
        CVPixelBufferPoolCreate(nil, nil, attributes as CFDictionary, &pool)
        return pool
    }

    /// A finished picture for the layer, shown at once.
    private func sampleBuffer(_ buffer: CVPixelBuffer) -> CMSampleBuffer? {
        var format: CMVideoFormatDescription?
        guard CMVideoFormatDescriptionCreateForImageBuffer(allocator: nil, imageBuffer: buffer, formatDescriptionOut: &format) == noErr,
              let format else { return nil }
        var timing = CMSampleTimingInfo(duration: .invalid, presentationTimeStamp: .zero, decodeTimeStamp: .invalid)
        var sample: CMSampleBuffer?
        guard CMSampleBufferCreateReadyWithImageBuffer(allocator: nil, imageBuffer: buffer, formatDescription: format,
                                                       sampleTiming: &timing, sampleBufferOut: &sample) == noErr, let sample else { return nil }
        if let attachments = CMSampleBufferGetSampleAttachmentsArray(sample, createIfNecessary: true) {
            let dict = unsafeBitCast(CFArrayGetValueAtIndex(attachments, 0), to: CFMutableDictionary.self)
            CFDictionarySetValue(dict, Unmanaged.passUnretained(kCMSampleAttachmentKey_DisplayImmediately).toOpaque(),
                                 Unmanaged.passUnretained(kCFBooleanTrue).toOpaque())
        }
        return sample
    }
}

// ---- The mouse pointer over the game (iPad with a mouse or trackpad)

/**
 * Hides the pointer over the whole window while `active` (the game shows and nothing is open over
 * it), as the desktop hides it while streaming. Buttons keep their own pointer.
 */
struct PointerHider: UIViewRepresentable {
    var active: Bool

    final class Marker: UIView, UIPointerInteractionDelegate {
        var active = false { didSet { if active != oldValue { interaction?.invalidate() } } }
        private var interaction: UIPointerInteraction?
        private weak var host: UIView?

        override func didMoveToWindow() {
            super.didMoveToWindow()
            if let i = interaction { host?.removeInteraction(i) }
            interaction = nil
            guard let w = window else { return }
            let i = UIPointerInteraction(delegate: self)
            w.addInteraction(i)
            interaction = i
            host = w
        }

        func pointerInteraction(_ interaction: UIPointerInteraction, regionFor request: UIPointerRegionRequest,
                                defaultRegion: UIPointerRegion) -> UIPointerRegion? {
            active && PictureSettings.hidePointer ? defaultRegion : nil
        }

        func pointerInteraction(_ interaction: UIPointerInteraction, styleFor region: UIPointerRegion) -> UIPointerStyle? {
            .hidden()
        }

        deinit {
            if let i = interaction { host?.removeInteraction(i) }
        }
    }

    func makeUIView(context: Context) -> Marker {
        let v = Marker()
        v.isUserInteractionEnabled = false
        v.active = active
        return v
    }

    func updateUIView(_ uiView: Marker, context: Context) { uiView.active = active }
}
