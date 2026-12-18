// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Entrances (docs/entrances.md): the display plays them as people come in (web/js/entrances.js); the premium
// ones' signed files are fetched from the looks server, checked natively (ct_entrance_check: the web view cannot
// check Ed25519) and kept here, for the display (ctHud.entrance). Android: Entrances.kt.

import CTCore
import Foundation

enum Entrances {
    /// The released entrances (id -> version, Ko-fi code); asked again on a new UTC day (ListAge in Emotes.swift).
    private static var listed: [String: (version: Int, kofi: String)]?
    private static var listedAt: Double = 0
    private static var failedAt: Double = 0
    private static var fetching = Set<String>()
    private static let lock = NSLock()

    private static func valid(_ id: String) -> Bool {
        id != "hello" && id.range(of: "^[a-z0-9-]{1,32}$", options: .regularExpression) != nil
    }

    private static func folder() -> URL {
        let dir = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0].appendingPathComponent("entrances")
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
        // A look that came out while the app runs: its entrance is listed at once (ListAge)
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
        for p in o["entrances"] as? [[String: Any]] ?? [] {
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
        data.withUnsafeBytes { ct_entrance_check($0.bindMemory(to: UInt8.self).baseAddress, data.count) != 0 }
    }

    /// A premium entrance's file for the display: the one kept, or fetched (and kept) when the server has a newer
    /// one; checked before it goes. `deliver` runs on the main queue, not at all without one.
    static func want(_ id: String, deliver: @escaping (Data) -> Void) {
        guard valid(id) else { return }
        lock.lock()
        let fresh = fetching.insert(id).inserted
        lock.unlock()
        guard fresh else { return }
        Task.detached {
            defer { lock.lock(); fetching.remove(id); lock.unlock() }
            let dir = folder()
            let names = (try? FileManager.default.contentsOfDirectory(atPath: dir.path)) ?? []
            let kept = names.first { $0.hasPrefix("\(id)-v") && $0.hasSuffix(".psrptentrance") }
            let version = await list()[id]?.version ?? 0
            var file: Data?
            if version > 0 && kept != "\(id)-v\(version).psrptentrance",
               let fetched = await get(LooksWeb.looksURL + "?v=1&entrance=" + id, limit: 512 * 1024), checked(fetched) {
                for old in names where old.hasPrefix("\(id)-v") { try? FileManager.default.removeItem(at: dir.appendingPathComponent(old)) }
                try? fetched.write(to: dir.appendingPathComponent("\(id)-v\(version).psrptentrance"))
                file = fetched
            }
            if file == nil, let kept, let data = try? Data(contentsOf: dir.appendingPathComponent(kept)), checked(data) {
                file = data
            }
            if let file { DispatchQueue.main.async { deliver(file) } }
        }
    }

    /// Where "Get it" goes: the entrance's Ko-fi item once the server names it, else the shop.
    static func shop(_ id: String) -> URL? {
        lock.lock()
        let kofi = listed?[id]?.kofi ?? ""
        lock.unlock()
        return URL(string: kofi.isEmpty ? "https://ko-fi.com/crypto90/shop" : "https://ko-fi.com/s/\(kofi)")
    }
}
