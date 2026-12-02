// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// ReplayKit's sound as the core takes it: interleaved 16-bit samples. The apps' sound comes as
// big-endian 16-bit on many iPhones, the microphone's as little-endian; Float32, 32-bit integers
// and channels one after the other are read too. The buffers are kept and reused.

import AudioToolbox
import CoreMedia
import Foundation

final class SoundReader {
    private let list = AudioBufferList.allocate(maximumBuffers: 8)
    /// The last sound read, `frames` × `channels` samples.
    private(set) var samples = [Int16]()

    deinit { free(list.unsafeMutablePointer) }

    /// Reads one buffer of sound into `samples`: at most two channels (one with `mono`), its rate;
    /// nil when it is not sound this knows.
    func read(_ sample: CMSampleBuffer, mono: Bool) -> (frames: Int, channels: Int, rate: Int)? {
        guard let format = CMSampleBufferGetFormatDescription(sample),
              let description = CMAudioFormatDescriptionGetStreamBasicDescription(format) else { return nil }
        let d = description.pointee
        let frames = CMSampleBufferGetNumSamples(sample)
        let channelsIn = Int(d.mChannelsPerFrame)
        let bits = Int(d.mBitsPerChannel)
        let float = d.mFormatFlags & kAudioFormatFlagIsFloat != 0
        let big = d.mFormatFlags & kAudioFormatFlagIsBigEndian != 0
        let planar = d.mFormatFlags & kAudioFormatFlagIsNonInterleaved != 0
        guard d.mFormatID == kAudioFormatLinearPCM, frames > 0, channelsIn > 0, d.mSampleRate > 0,
              float ? bits == 32 : (bits == 16 || bits == 32) else { return nil }
        var block: CMBlockBuffer?
        guard CMSampleBufferGetAudioBufferListWithRetainedBlockBuffer(
            sample, bufferListSizeNeededOut: nil, bufferListOut: list.unsafeMutablePointer,
            bufferListSize: AudioBufferList.sizeInBytes(maximumBuffers: 8), blockBufferAllocator: nil,
            blockBufferMemoryAllocator: nil, flags: kCMSampleBufferFlag_AudioBufferList_Assure16ByteAlignment,
            blockBufferOut: &block) == noErr, list.count > 0 else { return nil }
        let channels = mono ? 1 : min(2, channelsIn)
        if samples.count < frames * channels { samples = [Int16](repeating: 0, count: frames * channels) }
        let bytes = bits / 8
        let step = planar ? 1 : channelsIn
        // The block holds the sound the list points into: kept until it is read
        withExtendedLifetime(block) {
            samples.withUnsafeMutableBufferPointer { dst in
                for c in 0..<channels {
                    let buffer = planar ? list[min(c, list.count - 1)] : list[0]
                    guard let data = buffer.mData else { continue }
                    let available = Int(buffer.mDataByteSize) / bytes
                    let offset = planar ? 0 : c
                    for f in 0..<frames {
                        let i = f * step + offset
                        if i >= available { dst[f * channels + c] = 0; continue }
                        if float {
                            var v = data.loadUnaligned(fromByteOffset: i * 4, as: UInt32.self)
                            if big { v = v.byteSwapped }
                            let x = Float(bitPattern: v) * 32767
                            dst[f * channels + c] = x.isNaN ? 0 : Int16(max(-32768, min(32767, x)))
                        } else if bits == 16 {
                            var v = data.loadUnaligned(fromByteOffset: i * 2, as: UInt16.self)
                            if big { v = v.byteSwapped }
                            dst[f * channels + c] = Int16(bitPattern: v)
                        } else {
                            var v = data.loadUnaligned(fromByteOffset: i * 4, as: UInt32.self)
                            if big { v = v.byteSwapped }
                            dst[f * channels + c] = Int16(truncatingIfNeeded: Int32(bitPattern: v) >> 16)
                        }
                    }
                }
            }
        }
        return (frames, channels, Int(d.mSampleRate))
    }
}
