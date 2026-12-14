// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Emotes in a session (the core's ct_session_emote, ct_host_emote, ct_emote_pad; the display draws them and plays
// their sounds, web/js/emotes.js): the packs this installation may send, the picker the stream menu's React
// opens on the display, as the desktop's stream menu and the page have it, and the premium packs' signed files
// (docs/emotes.md), fetched from the looks server, checked natively (ct_emote_pack_check: the web view cannot
// check Ed25519) and kept, for the display. Android: Emotes.kt.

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

    /// The released packs (id -> version, Ko-fi code), asked once a run.
    private static var listed: [String: (version: Int, kofi: String)]?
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
        lock.lock()
        if let l = listed { lock.unlock(); return l }
        lock.unlock()
        guard let body = await get(LooksWeb.looksURL + "?v=1", limit: 1 << 20),
              let o = try? JSONSerialization.jsonObject(with: body) as? [String: Any] else { return [:] }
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
        lock.unlock()
        return out
    }

    private static func checked(_ data: Data) -> Bool {
        data.withUnsafeBytes { ct_emote_pack_check($0.bindMemory(to: UInt8.self).baseAddress, data.count) != 0 }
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
            let dir = folder()
            let names = (try? FileManager.default.contentsOfDirectory(atPath: dir.path)) ?? []
            let kept = names.first { $0.hasPrefix("\(id)-v") && $0.hasSuffix(".psrptemote") }
            let version = await list()[id]?.version ?? 0
            var file: Data?
            if version > 0 && kept != "\(id)-v\(version).psrptemote",
               let fetched = await get(LooksWeb.looksURL + "?v=1&emote=" + id, limit: 768 * 1024), checked(fetched) {
                for old in names where old.hasPrefix("\(id)-v") { try? FileManager.default.removeItem(at: dir.appendingPathComponent(old)) }
                try? fetched.write(to: dir.appendingPathComponent("\(id)-v\(version).psrptemote"))
                file = fetched
            }
            if file == nil, let kept, let data = try? Data(contentsOf: dir.appendingPathComponent(kept)), checked(data) {
                file = data
            }
            if let file { DispatchQueue.main.async { deliver(file) } }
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
