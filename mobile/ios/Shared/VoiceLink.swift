// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Sharing this device: the voice chat between the broadcast extension (the host, which hears the
// friends) and the app (which plays their voices as a voice call and hears the microphone with the
// system's echo cancellation), as the voice apps that share a screen do it. Sound goes as it comes,
// without files, through a local datagram socket each side has in the app group's folder: friends'
// voices to the app, the microphone to the extension; and the webcams the same ways (a picture is one
// datagram: the socket's buffers are made large enough). Packets that find nobody are dropped.
//
//     0  kind      1 a friend's voice (to the app), 2 the microphone (to the extension),
//                  3 a friend's webcam picture (to the app), 4 ours (to the extension): JPEG from byte 8
//     1  slot      the friend's (voices)
//     2  channels
//     3  0
//     4  rate      u32, little-endian
//     8  samples   16-bit, interleaved; at most 480 frames of mono or 240 of stereo

import Darwin
import Foundation

final class VoiceLink {
    static let appSocket = "voice-app.sock"
    static let extensionSocket = "voice-ext.sock"
    static let kindVoice: UInt8 = 1
    static let kindMic: UInt8 = 2
    static let kindCam: UInt8 = 3
    static let kindOwnCam: UInt8 = 4
    /// The most samples in one packet: a local datagram may be about 2 KB here.
    private static let most = 480

    private var fd: Int32 = -1
    private let own: String
    private let peer: String
    private var closed = false
    private let lock = NSLock()
    /// What came: kind, slot, channels, rate, samples. On the link's own thread.
    var onPacket: ((UInt8, UInt8, Int, Int, UnsafeBufferPointer<Int16>) -> Void)?
    /// A webcam's picture that came: kind, slot, JPEG. On the link's own thread.
    var onPicture: ((UInt8, UInt8, Data) -> Void)?

    /// Bound at `ownName`, sending to `peerName`, both in the app group's folder; nil without it.
    init?(own ownName: String, peer peerName: String) {
        guard let folder = ShareChannel.folder else { return nil }
        own = folder.appendingPathComponent(ownName).path
        peer = folder.appendingPathComponent(peerName).path
        // sun_path holds 104 bytes here
        guard own.utf8.count < 100, peer.utf8.count < 100 else { return nil }
        fd = socket(AF_UNIX, SOCK_DGRAM, 0)
        guard fd >= 0 else { return nil }
        var size: Int32 = 256 * 1024
        setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &size, socklen_t(MemoryLayout<Int32>.size))
        setsockopt(fd, SOL_SOCKET, SO_SNDBUF, &size, socklen_t(MemoryLayout<Int32>.size))
        // The receiving thread looks now and then whether the link was closed
        var wait = timeval(tv_sec: 0, tv_usec: 300_000)
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &wait, socklen_t(MemoryLayout<timeval>.size))
        unlink(own)
        var address = VoiceLink.address(own)
        let bound = withUnsafePointer(to: &address) {
            $0.withMemoryRebound(to: sockaddr.self, capacity: 1) { bind(fd, $0, socklen_t(MemoryLayout<sockaddr_un>.size)) }
        }
        guard bound == 0 else {
            Darwin.close(fd)
            return nil
        }
        let thread = Thread { [weak self] in self?.receive() }
        thread.name = "ct.voice.link"
        thread.qualityOfService = .userInteractive
        thread.start()
    }

    deinit { close() }

    func close() {
        lock.lock()
        defer { lock.unlock() }
        guard !closed else { return }
        closed = true
        // A shutdown wakes the receiving thread, which then closes the socket
        shutdown(fd, SHUT_RDWR)
        unlink(own)
    }

    /// Sends 16-bit samples, in packets the socket takes.
    func send(kind: UInt8, slot: UInt8, channels: Int, rate: Int, _ pcm: UnsafePointer<Int16>, frames: Int) {
        guard channels > 0, frames > 0 else { return }
        var peerAddress = VoiceLink.address(peer)
        let step = max(1, VoiceLink.most / channels)
        var packet = [UInt8](repeating: 0, count: 8 + VoiceLink.most * 2)
        var at = 0
        while at < frames {
            let n = min(step, frames - at)
            packet[0] = kind
            packet[1] = slot
            packet[2] = UInt8(channels)
            packet[3] = 0
            let r = UInt32(rate)
            packet[4] = UInt8(r & 0xff)
            packet[5] = UInt8((r >> 8) & 0xff)
            packet[6] = UInt8((r >> 16) & 0xff)
            packet[7] = UInt8((r >> 24) & 0xff)
            let bytes = n * channels * 2
            packet.withUnsafeMutableBytes { raw in
                _ = memcpy(raw.baseAddress! + 8, pcm + at * channels, bytes)
            }
            lock.lock()
            if !closed {
                _ = packet.withUnsafeBytes { raw in
                    withUnsafePointer(to: &peerAddress) {
                        $0.withMemoryRebound(to: sockaddr.self, capacity: 1) {
                            sendto(fd, raw.baseAddress, 8 + bytes, MSG_DONTWAIT, $0, socklen_t(MemoryLayout<sockaddr_un>.size))
                        }
                    }
                }
            }
            lock.unlock()
            at += n
        }
    }

    /// One webcam picture (JPEG, at most 60 KB).
    func send(kind: UInt8, slot: UInt8, picture: Data) {
        guard !picture.isEmpty, picture.count <= 60_000 else { return }
        var peerAddress = VoiceLink.address(peer)
        var packet = Data([kind, slot, 0, 0, 0, 0, 0, 0])
        packet.append(picture)
        lock.lock()
        defer { lock.unlock() }
        guard !closed else { return }
        _ = packet.withUnsafeBytes { raw in
            withUnsafePointer(to: &peerAddress) {
                $0.withMemoryRebound(to: sockaddr.self, capacity: 1) {
                    sendto(fd, raw.baseAddress, packet.count, MSG_DONTWAIT, $0, socklen_t(MemoryLayout<sockaddr_un>.size))
                }
            }
        }
    }

    private func receive() {
        var buffer = [UInt8](repeating: 0, count: 65536)
        var samples = [Int16](repeating: 0, count: 2048)
        while true {
            let got = buffer.withUnsafeMutableBytes { recv(fd, $0.baseAddress, $0.count, 0) }
            let why = errno
            lock.lock()
            let done = closed
            lock.unlock()
            if done { break }
            if got < 0 {
                if why == EINTR || why == EAGAIN || why == EWOULDBLOCK { continue }
                break
            }
            guard got >= 8 else { continue }
            if buffer[0] == VoiceLink.kindCam || buffer[0] == VoiceLink.kindOwnCam {
                onPicture?(buffer[0], buffer[1], Data(buffer[8..<got]))
                continue
            }
            let channels = Int(buffer[2])
            let rate = Int(UInt32(buffer[4]) | UInt32(buffer[5]) << 8 | UInt32(buffer[6]) << 16 | UInt32(buffer[7]) << 24)
            let count = (got - 8) / 2
            guard channels > 0, rate >= 8000, count > 0, count <= samples.count else { continue }
            samples.withUnsafeMutableBytes { out in
                buffer.withUnsafeBytes { raw in _ = memcpy(out.baseAddress!, raw.baseAddress! + 8, count * 2) }
            }
            samples.withUnsafeBufferPointer { all in
                onPacket?(buffer[0], buffer[1], channels, rate, UnsafeBufferPointer(rebasing: all[0..<count]))
            }
        }
        Darwin.close(fd)
    }

    private static func address(_ path: String) -> sockaddr_un {
        var a = sockaddr_un()
        a.sun_family = sa_family_t(AF_UNIX)
        withUnsafeMutableBytes(of: &a.sun_path) { raw in
            let bytes = Array(path.utf8.prefix(raw.count - 1))
            raw.copyBytes(from: bytes)
            raw[bytes.count] = 0
        }
        return a
    }
}
