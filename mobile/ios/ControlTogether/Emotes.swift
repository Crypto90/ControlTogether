// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Emotes in a session (the core's ct_session_emote, ct_host_emote, ct_emote_pad; the display draws them and plays
// their sounds, web/js/emotes.js): the packs this installation may send, the picker the stream menu's React
// opens on the display, as the desktop's stream menu and the page have it, and the premium packs' signed files
// (docs/emotes.md), fetched from the looks server, checked natively (ct_emote_pack_check: the web view cannot
// check Ed25519) and kept, for the display. Android: Emotes.kt.

import Compression
import CTCore
import Foundation

enum Emotes {
    /// The packs we may send, as the core finds them in the looks server's proofs: the free one first.
    static func packs(proofs: String, seed: Data?) -> [String] {
        var out = [CChar](repeating: 0, count: 256)
        if let seed, seed.count == 32 {
            _ = seed.withUnsafeBytes { ct_emote_packs(proofs, $0.bindMemory(to: UInt8.self).baseAddress, &out, out.count) }
        } else {
            _ = ct_emote_packs(proofs, nil, &out, out.count)
        }
        guard let data = String(cString: out).data(using: .utf8),
              let list = try? JSONSerialization.jsonObject(with: data) as? [String], !list.isEmpty else { return ["free"] }
        return list
    }

    /// The released packs (id -> version, Ko-fi code); asked again on a new UTC day (ListAge).
    private static var listed: [String: (version: Int, kofi: String)]?
    private static var listedAt: Double = 0
    private static var failedAt: Double = 0
    private static var fetching = Set<String>()
    private static let lock = NSLock()

    private static func valid(_ id: String) -> Bool {
        id != "free" && id.range(of: "^[a-z0-9-]{1,32}$", options: .regularExpression) != nil
    }

    private static func folder() -> URL {
        let dir = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0].appendingPathComponent("emotes")
        try? FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true)
        return dir
    }

    private static func get(_ url: String, limit: Int) async -> Data? {
        guard let u = URL(string: url) else { return nil }
        var request = URLRequest(url: u)
        request.timeoutInterval = 20
        guard let (data, response) = try? await URLSession.shared.data(for: request),
              (response as? HTTPURLResponse)?.statusCode == 200, data.count <= limit else { return nil }
        return data
    }

    private static func list() async -> [String: (version: Int, kofi: String)] {
        // A look that came out while the app runs: its pieces are listed at once (ListAge)
        lock.lock()
        if let l = listed, !ListAge.stale(listedAt: listedAt, failedAt: failedAt) { lock.unlock(); return l }
        if listed == nil, !ListAge.stale(listedAt: 0, failedAt: failedAt) { lock.unlock(); return [:] }
        lock.unlock()
        guard let body = await get(LooksWeb.looksURL + "?v=1", limit: 1 << 20),
              let o = try? JSONSerialization.jsonObject(with: body) as? [String: Any] else {
            lock.lock()
            failedAt = ListAge.now()
            let old = listed ?? [:]
            lock.unlock()
            return old
        }
        var out: [String: (version: Int, kofi: String)] = [:]
        for p in o["emotes"] as? [[String: Any]] ?? [] {
            guard let id = p["id"] as? String, valid(id) else { continue }
            let kofi = (p["kofi"] as? String ?? "").lowercased()
            let size = (p["size"] as? NSNumber)?.intValue ?? 0
            out[id] = (size > 0 ? max(1, (p["version"] as? NSNumber)?.intValue ?? 1) : 0,
                       kofi.range(of: "^[a-z0-9]{1,40}$", options: .regularExpression) != nil ? kofi : "")
        }
        lock.lock()
        listed = out
        listedAt = ListAge.now()
        lock.unlock()
        return out
    }

    private static func checked(_ data: Data) -> Bool {
        data.withUnsafeBytes { ct_emote_pack_check($0.bindMemory(to: UInt8.self).baseAddress, data.count) != 0 }
    }

    /// Every pack but the free one comes as data (docs/emotes.md: its emotes name or carry their motions): its
    /// emotes' ids and feelings for the core (ct_emote_pack_data), so that the packs we may send, what arrives and
    /// the game night know it.
    private static func teach(_ id: String, _ file: Data) {
        let bytes = [UInt8](file)
        guard bytes.count > 69 + 6 else { return }
        let len = Int(bytes[69]) << 24 | Int(bytes[70]) << 16 | Int(bytes[71]) << 8 | Int(bytes[72])
        guard len > 0, len <= 2 << 20 else { return }
        // qCompress's body: the length, then a zlib stream; Compression's ZLIB is its deflate without the 2-byte head
        let deflated = Array(bytes[75...])
        var out = [UInt8](repeating: 0, count: len)
        let n = deflated.withUnsafeBufferPointer { src in
            out.withUnsafeMutableBufferPointer { dst in
                compression_decode_buffer(dst.baseAddress!, len, src.baseAddress!, src.count, nil, COMPRESSION_ZLIB)
            }
        }
        guard n == len, let o = try? JSONSerialization.jsonObject(with: Data(out)) as? [String: Any],
              let emotes = o["emotes"] as? [[String: Any]], emotes.count == 8,
              // data: its emotes name their motions or carry them recorded (every pack but the free one)
              emotes[0]["motion"] != nil || emotes[0]["track"] != nil else { return }
        let ids = emotes.map { $0["id"] as? String ?? "" }.joined(separator: ",")
        let feelings = emotes.map { $0["feeling"] as? String ?? "" }.joined(separator: ",")
        _ = ct_emote_pack_data(id, ids, feelings)
    }

    /// The pack's file: the one kept, or fetched (and kept) when the server has a newer one; checked.
    private static func keep(_ id: String) async -> Data? {
        let dir = folder()
        let names = (try? FileManager.default.contentsOfDirectory(atPath: dir.path)) ?? []
        let kept = names.first { $0.hasPrefix("\(id)-v") && $0.hasSuffix(".psrptemote") }
        let version = await list()[id]?.version ?? 0
        if version > 0 && kept != "\(id)-v\(version).psrptemote",
           let fetched = await get(LooksWeb.looksURL + "?v=1&emote=" + id, limit: 768 * 1024), checked(fetched) {
            for old in names where old.hasPrefix("\(id)-v") { try? FileManager.default.removeItem(at: dir.appendingPathComponent(old)) }
            try? fetched.write(to: dir.appendingPathComponent("\(id)-v\(version).psrptemote"))
            teach(id, fetched)
            return fetched
        }
        if let kept, let data = try? Data(contentsOf: dir.appendingPathComponent(kept)), checked(data) {
            teach(id, data)
            return data
        }
        return nil
    }

    /// At the start (the app's launch): the packs kept here told to the core at once, then every released
    /// pack fetched when the server has a newer one (as the desktop app does), so that a session knows them all.
    static func prime() {
        Task.detached {
            let dir = folder()
            for name in (try? FileManager.default.contentsOfDirectory(atPath: dir.path)) ?? [] where name.hasSuffix(".psrptemote") {
                let id = String(name.prefix(upTo: name.range(of: "-v")?.lowerBound ?? name.endIndex))
                if let data = try? Data(contentsOf: dir.appendingPathComponent(name)), checked(data) { teach(id, data) }
            }
            for id in await list().keys {
                lock.lock()
                let fresh = fetching.insert(id).inserted
                lock.unlock()
                guard fresh else { continue }
                _ = await keep(id)
                lock.lock()
                fetching.remove(id)
                lock.unlock()
            }
        }
    }

    /// A premium pack's file for the display: the one kept, or fetched (and kept) when the server has a newer one;
    /// checked before it goes. `deliver` runs on the main queue, not at all without a pack.
    static func wantPack(_ id: String, deliver: @escaping (Data) -> Void) {
        guard valid(id) else { return }
        lock.lock()
        let fresh = fetching.insert(id).inserted
        lock.unlock()
        guard fresh else { return }
        Task.detached {
            defer { lock.lock(); fetching.remove(id); lock.unlock() }
            if let file = await keep(id) { DispatchQueue.main.async { deliver(file) } }
        }
    }

    /// Where "Get it" goes: the pack's Ko-fi item once the server names it, else the shop.
    static func shop(_ id: String) -> URL? {
        lock.lock()
        let kofi = listed?[id]?.kofi ?? ""
        lock.unlock()
        return URL(string: kofi.isEmpty ? "https://ko-fi.com/crypto90/shop" : "https://ko-fi.com/s/\(kofi)")
    }

    /// Packs that are earned, never sold (Kindred, web/js/emotemotion.js `earned`): their button opens one's friends.
    static let earned: Set<String> = ["kindred"]
    /// Opens one's friends (App): an earned pack's button, to bring three friends.
    static var bringFriends: (() -> Void)?

    /// What the display's picker shows (ctHud.react): the packs owned, the one chosen last, whether a controller is there.
    static func reactJson(owned: [String], pack: String, controller: Bool) -> String {
        let o: [String: Any] = ["owned": owned, "packId": owned.contains(pack) ? pack : "free", "controller": controller]
        guard let data = try? JSONSerialization.data(withJSONObject: o), let text = String(data: data, encoding: .utf8) else { return "{}" }
        return text
    }
}

/// When a list of the looks server is worth asking for again (as web/js/friends/giftview.js GiftSource.stale(),
/// Android's ListAge.kt and the desktop's weeklylook::ListedBeforeToday()): a look comes out at 00:00 UTC of its
/// day with its skin, nameplate, emote pack and entrance, and the app runs for days, so a list from before the UTC
/// day began, or older than six hours, is old; never within a minute of a failed try. Times in ms since 1970.
enum ListAge {
    static let againMs: Double = 6 * 3600 * 1000
    static let retryMs: Double = 60 * 1000
    private static let dayMs: Double = 24 * 3600 * 1000

    static func now() -> Double { Date().timeIntervalSince1970 * 1000 }

    static func stale(listedAt: Double, failedAt: Double, now: Double = ListAge.now()) -> Bool {
        if now - failedAt < retryMs { return false }
        return listedAt <= 0 || now - listedAt > againMs || (now / dayMs).rounded(.down) != (listedAt / dayMs).rounded(.down)
    }
}
