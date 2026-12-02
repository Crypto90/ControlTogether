// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// A public room's pictures in the list, as the desktop sends them (gui/src/coplayrooms.cpp): the
// game's cover from Sony's public catalog, a small picture of the game now and then (as often as the
// list says, ct_host_room_picture), and the players' pictures as 64 x 64 JPEGs (ct_host_room_faces).
// For the app (one's console or game computer) and the broadcast extension (this device).

import CTCore
import CoreGraphics
import Foundation
import ImageIO
import UniformTypeIdentifiers

enum RoomPictures {
    private static let coversLock = NSLock()
    private static var covers: [String: String] = [:]

    /// The game's picture on Sony's image server for a title id (PPSA01234), or "" when the catalog has none.
    /// The store of this device's country first, then the American one, as the desktop asks.
    static func cover(titleId: String, done: @escaping (String) -> Void) {
        guard titleId.range(of: "^[A-Z]{4}[0-9]{5}$", options: .regularExpression) != nil else { return done("") }
        coversLock.lock()
        let known = covers[titleId]
        coversLock.unlock()
        if let known { return done(known) }
        var markets = ["en-US"]
        if let region = Locale.current.region?.identifier, let language = Locale.current.language.languageCode?.identifier {
            let own = "\(language)-\(region)"
            if own != "en-US", own.range(of: "^[a-z]{2}-[A-Z]{2}$", options: .regularExpression) != nil { markets.insert(own, at: 0) }
        }
        ask(titleId, markets, done)
    }

    private static func ask(_ titleId: String, _ markets: [String], _ done: @escaping (String) -> Void) {
        guard let market = markets.first else { return done("") }
        let country = market.split(separator: "-").last.map(String.init) ?? "US"
        guard let url = URL(string: "https://m.np.playstation.com/api/catalog/v2/titles/\(titleId)_00/concepts?country=\(country)&language=\(market)&age=99")
        else { return done("") }
        URLSession.shared.dataTask(with: url) { data, response, _ in
            var found = ""
            if let data, data.count < 512 * 1024, (response as? HTTPURLResponse)?.statusCode == 200,
               let concepts = try? JSONSerialization.jsonObject(with: data) as? [[String: Any]] {
                outer: for c in concepts {
                    for image in (c["media"] as? [String: Any])?["images"] as? [[String: Any]] ?? [] {
                        if image["type"] as? String == "MASTER", let u = image["url"] as? String, u.hasPrefix("https://image.api.playstation.com/") {
                            found = u
                            break outer
                        }
                    }
                }
            }
            if found.isEmpty && markets.count > 1 { return ask(titleId, Array(markets.dropFirst()), done) }
            if data != nil {
                coversLock.lock()
                covers[titleId] = found
                coversLock.unlock()
            }
            done(found)
        }.resume()
    }

    /// A JPEG of `image` within w x h and `most` bytes, or nil.
    static func jpeg(_ image: CGImage, width w: Int, height h: Int, most: Int) -> Data? {
        let scale = min(Double(w) / Double(image.width), Double(h) / Double(image.height), 1)
        let sw = max(1, Int(Double(image.width) * scale))
        let sh = max(1, Int(Double(image.height) * scale))
        guard let ctx = CGContext(data: nil, width: sw, height: sh, bitsPerComponent: 8, bytesPerRow: 0,
                                  space: CGColorSpaceCreateDeviceRGB(), bitmapInfo: CGImageAlphaInfo.noneSkipLast.rawValue) else { return nil }
        ctx.interpolationQuality = .high
        ctx.draw(image, in: CGRect(x: 0, y: 0, width: sw, height: sh))
        guard let sized = ctx.makeImage() else { return nil }
        var quality = 0.8
        while quality >= 0.3 {
            let out = NSMutableData()
            guard let dest = CGImageDestinationCreateWithData(out, UTType.jpeg.identifier as CFString, 1, nil) else { return nil }
            CGImageDestinationAddImage(dest, sized, [kCGImageDestinationLossyCompressionQuality: quality] as CFDictionary)
            if CGImageDestinationFinalize(dest), out.length <= most { return out as Data }
            quality -= 0.12
        }
        return nil
    }

    /// A player's picture (an image file) as the list's 64 x 64 JPEG, the middle square of it.
    static func face(_ file: Data) -> Data? {
        guard let source = CGImageSourceCreateWithData(file as CFData, nil),
              let image = CGImageSourceCreateImageAtIndex(source, 0, nil) else { return nil }
        let side = min(image.width, image.height)
        guard let square = image.cropping(to: CGRect(x: (image.width - side) / 2, y: (image.height - side) / 2, width: side, height: side))
        else { return nil }
        return jpeg(square, width: 64, height: 64, most: 8 * 1024)
    }

    /// The players' pictures to the host, in the order of the state's players (nil: none).
    static func sendFaces(_ host: OpaquePointer, _ faces: [Data?]) {
        let copies = faces.map { $0.map { [UInt8]($0) } ?? [] }
        var pointers: [UnsafePointer<UInt8>?] = []
        var sizes: [Int] = []
        var buffers: [UnsafeMutablePointer<UInt8>] = []
        for c in copies {
            if c.isEmpty {
                pointers.append(nil)
                sizes.append(0)
            } else {
                let b = UnsafeMutablePointer<UInt8>.allocate(capacity: c.count)
                b.initialize(from: c, count: c.count)
                buffers.append(b)
                pointers.append(UnsafePointer(b))
                sizes.append(c.count)
            }
        }
        pointers.withUnsafeBufferPointer { p in
            sizes.withUnsafeBufferPointer { s in
                ct_host_room_faces(host, p.baseAddress, s.baseAddress, p.count)
            }
        }
        buffers.forEach { $0.deallocate() }
    }

    /// A picture of the game to the host.
    static func sendPicture(_ host: OpaquePointer, _ jpeg: Data) {
        jpeg.withUnsafeBytes { ct_host_room_picture(host, $0.bindMemory(to: UInt8.self).baseAddress, jpeg.count) }
    }

    /// The room JSON (ct_host_set_room's) with the cover put in.
    static func room(_ json: String, cover: String) -> String {
        guard var o = (try? JSONSerialization.jsonObject(with: Data(json.utf8))) as? [String: Any] else { return json }
        o["cover"] = cover
        guard let data = try? JSONSerialization.data(withJSONObject: o) else { return json }
        return String(decoding: data, as: UTF8.self)
    }

    /// What the room JSON says: whether it is public, and the game's title id.
    static func publicTitle(_ json: String) -> (Bool, String) {
        let o = (try? JSONSerialization.jsonObject(with: Data(json.utf8))) as? [String: Any] ?? [:]
        return (o["public"] as? Bool ?? false, o["titleId"] as? String ?? "")
    }
}

/// Who is in the room with which picture, and the pictures as they come (blob): the faces to send when they change.
final class RoomFaces {
    private let lock = NSLock()
    private var blobs: [String: Data] = [:]
    private var order: [String] = []
    private var sent: [String]?

    func blob(_ hash: String, _ data: Data) {
        lock.lock()
        blobs[hash] = data
        lock.unlock()
    }

    /// The state's players (their "avatar" hashes, the host first); the faces when something changed, else nil.
    func players(_ hashes: [String]) -> [Data?]? {
        lock.lock()
        defer { lock.unlock() }
        order = hashes
        let key = hashes.map { blobs[$0] != nil ? $0 : "" }
        if key == sent { return nil }
        sent = key
        return key.map { $0.isEmpty ? nil : blobs[$0].flatMap { RoomPictures.face($0) } }
    }

    /// After a picture came: the faces again with the players as they were.
    func again() -> [Data?]? {
        lock.lock()
        let hashes = order
        lock.unlock()
        return players(hashes)
    }
}
