// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Nameplates for the web views that draw them (the display on the game picture, Friends, Controller skins and
// its shop, the game night's card: docs/controller-skins.md "Nameplates"). Every nameplate comes from the looks
// server's list (`plates`: the numbers its ring is drawn with, `art` the version of its decoration's pictures);
// the pictures are two signed files a nameplate (coplay/nameplateart.h: "base", a still picture and a small
// sheet; "large", a large sheet), fetched from the looks server, checked natively (ct_plate_art_check: the web
// views may not check Ed25519) and kept, as the premium emote packs' (Emotes.swift). The pages take them with
// web/js/platesart.js addCheckedPlateArt. Android: Plates.kt.

import CTCore
import Foundation

enum Plates {
    /// The looks server's list (its text) and when it came: asked again after an hour (a new look's nameplate).
    private static var listed: (at: Date, text: String)?
    /// What waits for each file being fetched ("<id>.<part>"): every page that asked.
    private static var waiting: [String: [(Data) -> Void]] = [:]
    private static let lock = NSLock()

    private static func valid(_ id: String) -> Bool {
        id.range(of: "^[a-z0-9][a-z0-9-]{0,31}$", options: .regularExpression) != nil
    }

    private static func folder() -> URL {
        let dir = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0].appendingPathComponent("plates")
        try? FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true)
        return dir
    }

    private static func get(_ url: String, limit: Int) async -> Data? {
        guard let u = URL(string: url) else { return nil }
        var request = URLRequest(url: u)
        request.timeoutInterval = 20
        request.setValue("ControlTogether-iOS", forHTTPHeaderField: "User-Agent")
        guard let (data, response) = try? await URLSession.shared.data(for: request),
              (response as? HTTPURLResponse)?.statusCode == 200, data.count <= limit else { return nil }
        return data
    }

    /// The looks server's list as text, once an hour at most; nil without an answer.
    static func list() async -> String? {
        lock.lock()
        let had = listed
        lock.unlock()
        if let had, Date().timeIntervalSince(had.at) < 3600 { return had.text }
        guard let body = await get(LooksWeb.looksURL + "?v=1", limit: 1 << 20),
              let o = try? JSONSerialization.jsonObject(with: body) as? [String: Any], o["ok"] as? Bool == true,
              let text = String(data: body, encoding: .utf8) else { return had?.text }
        lock.lock()
        listed = (Date(), text)
        lock.unlock()
        return text
    }

    /// The list for a page (its text), on the main queue; nothing without one.
    static func wantList(deliver: @escaping (String) -> Void) {
        Task.detached {
            if let text = await list() { DispatchQueue.main.async { deliver(text) } }
        }
    }

    /// The version of a nameplate's pictures as the list names it; 0: none (not listed, or the ring alone).
    private static func artVersion(_ id: String) async -> Int {
        guard let text = await list(), let data = text.data(using: .utf8),
              let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any] else { return 0 }
        for p in o["plates"] as? [[String: Any]] ?? [] where p["id"] as? String == id {
            return max(0, (p["art"] as? NSNumber)?.intValue ?? 0)
        }
        return 0
    }

    private static func checked(_ data: Data) -> Bool {
        data.withUnsafeBytes { ct_plate_art_check($0.bindMemory(to: UInt8.self).baseAddress, data.count) != 0 }
    }

    /// A nameplate's pictures file for a page ("base" or "large"): the one kept, or fetched (and kept) when the
    /// server has a newer one; checked before it goes. `deliver` runs on the main queue, not at all without a
    /// file; pages that ask while it is being fetched get the same one.
    static func wantArt(_ id: String, part: String, deliver: @escaping (Data) -> Void) {
        guard valid(id), part == "base" || part == "large" else { return }
        let key = "\(id).\(part)"
        lock.lock()
        if waiting[key] != nil {
            waiting[key]?.append(deliver)
            lock.unlock()
            return
        }
        waiting[key] = [deliver]
        lock.unlock()
        Task.detached {
            let file = await artFile(id, part: part, key: key)
            lock.lock()
            let all = waiting.removeValue(forKey: key) ?? []
            lock.unlock()
            if let file { DispatchQueue.main.async { all.forEach { $0(file) } } }
        }
    }

    private static func artFile(_ id: String, part: String, key: String) async -> Data? {
        let dir = folder()
        // "<id>.<part>-v<version>.psrptplate": an id has no dot, so the parts never mix
        let names = (try? FileManager.default.contentsOfDirectory(atPath: dir.path)) ?? []
        let kept = names.first { $0.hasPrefix("\(key)-v") && $0.hasSuffix(".psrptplate") }
        let version = await artVersion(id)
        if version > 0 && kept != "\(key)-v\(version).psrptplate",
           let fetched = await get(LooksWeb.looksURL + "?v=1&plate=\(id)&part=\(part)", limit: 3 * 1024 * 1024) {
            if checked(fetched) {
                for old in names where old.hasPrefix("\(key)-v") { try? FileManager.default.removeItem(at: dir.appendingPathComponent(old)) }
                try? fetched.write(to: dir.appendingPathComponent("\(key)-v\(version).psrptplate"))
                return fetched
            }
            NSLog("ControlTogether plates: %@ (%@) from the looks server is not the project's", id, part)
        }
        if let kept, let data = try? Data(contentsOf: dir.appendingPathComponent(kept)), checked(data) { return data }
        NSLog("ControlTogether plates: no pictures for %@ (%@, version %ld): its ring alone", id, part, version)
        return nil
    }

    /// A page's message {type: 'plateArtWanted', id, part}: its file, checked, to `deliver` as base64.
    static func wanted(_ m: [String: Any], deliver: @escaping (String) -> Void) {
        wantArt(m["id"] as? String ?? "", part: m["part"] as? String ?? "") { deliver($0.base64EncodedString()) }
    }
}
