// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The stream scenes' looks for the live pages and this week's look's page (web/js/live/bridge.js,
// "the stream scenes' looks"), as on Android (LiveLooks.kt): the look packs installed in the app's
// own folder (Application Support/looks/<id>/, checked and written by the core, ctlooks.h), the
// project's looks fetched from the looks server with this installation's owner token or the
// supporter key (never by a page), their pictures kept for the pages, and what the pages need to
// decide which looks may be used: the installed looks, the proofs and whether looks need them, in
// the live settings. LivePage (and LooksNotice) hand over every message whose type starts with
// "look", the paths /look/ and /scene/look/, and the sounds "look:<id>/<file>". And the supporter's
// proof for the heart in others' sessions (refreshSupporterProof), which goes there instead of the key.

import CryptoKit
import CTCore
import Foundation
import UIKit

enum LiveLooks {
    private static let maxPack = 40 * 1024 * 1024
    private static let lock = NSLock()
    private static var busy = Set<String>()
    private static let work = DispatchQueue(label: "ct.looks", qos: .utility, attributes: .concurrent)

    /// Set by the app (RootView): a session runs, so nothing installs by itself and no notice shows.
    static var inSession: () -> Bool = { false }
    /// Set by the app: the kinds of the controllers held (CT_CONTROLLER_*: 1 DualSense, 2 Xbox, 4 DualShock 4).
    static var heldKinds: () -> [Int] = { [] }
    /// Set by the app: Settings › Controller skins at Bought on Ko-fi (Redeem a code).
    static var openSkins: (() -> Void)?
    /// Set by the app: the shop for oneself on Controller skins (a shelf, or one thing's page).
    static var openShop: ((String, String) -> Void)?

    static func valid(_ id: String) -> Bool {
        guard let first = id.unicodeScalars.first, id.count <= 40 else { return false }
        let ok = CharacterSet(charactersIn: "abcdefghijklmnopqrstuvwxyz0123456789")
        return ok.contains(first) && id.unicodeScalars.allSatisfy { ok.contains($0) || $0 == "-" }
    }

    static var folder: URL {
        let base = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0]
        let dir = base.appendingPathComponent("looks", isDirectory: true)
        try? FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true)
        return dir
    }

    private static var previews: URL {
        let base = FileManager.default.urls(for: .cachesDirectory, in: .userDomainMask)[0]
        let dir = base.appendingPathComponent("looks-preview", isDirectory: true)
        try? FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true)
        return dir
    }

    /// Set by the app (LooksNotice.connect): your name and picture, for a look's set shown.
    static var me: () -> (String, Data?) = { ("", nil) }

    /**
     * A look's set as it stands for this player (Stream scenes' Use the whole set, setstage.js): of its
     * controller skin (`skin`, `version`, `skinEarned`), nameplate (`plate`) and emote pack (`pack`)
     * whether each is one's own (a supporter's but an earned one, or by its proof here) and in use.
     * `use`: the owned ones put in use first (the skin needs its file here). Each stays changeable on its
     * own afterwards. The entrance joins once one can choose one's own.
     */
    static func lookSet(_ a: [String: Any], use: Bool) -> [String: Any] {
        let s = AppSettings()
        let supporter = !s.validSupporterKey.isEmpty
        let kept = s.proofs
        let seed = s.installationSeed
        func form(_ v: Any?) -> String {
            let t = v as? String ?? ""
            return t.range(of: "^[a-z0-9][a-z0-9-]{0,39}$", options: .regularExpression) != nil ? t : ""
        }
        let skin = form(a["skin"])
        let version = (a["version"] as? NSNumber)?.intValue ?? 0
        let plate = form(a["plate"])
        let pack = form(a["pack"])
        var skinOwned = !skin.isEmpty && supporter && !(a["skinEarned"] as? Bool ?? false)
        if !skin.isEmpty, !skinOwned, let seed, seed.count == 32 {
            var out = [CChar](repeating: 0, count: 512)
            skinOwned = seed.withUnsafeBytes { ct_proof_pick(kept, $0.bindMemory(to: UInt8.self).baseAddress, skin, &out, out.count) } != 0
        }
        var plateOwned = !plate.isEmpty && supporter && plate != "kindred"
        if !plate.isEmpty, !plateOwned, let seed, seed.count == 32 {
            plateOwned = seed.withUnsafeBytes { ct_plate_owned(plate, kept, $0.bindMemory(to: UInt8.self).baseAddress) } != 0
        }
        let packOwned = !pack.isEmpty && Emotes.packs(proofs: kept, seed: seed).contains(pack)
        if use {
            if skinOwned, version > 0, FileManager.default.fileExists(atPath: s.skinFile(skin, version: version).path) {
                s.lookKind = Int(CT_LOOK_SKIN)
                s.lookSkin = skin
                s.lookSkinVersion = version
            }
            if plateOwned { s.plate = plate }
            if packOwned { s.emotePack = pack }
        }
        func piece(_ owned: Bool, _ inUse: Bool) -> [String: Any] { ["owned": owned, "inUse": inUse] }
        return ["ok": true,
                "skin": piece(skinOwned, !skin.isEmpty && s.lookKind == Int(CT_LOOK_SKIN) && s.lookSkin == skin),
                "plate": piece(plateOwned, !plate.isEmpty && s.plate == plate),
                "pack": piece(packOwned, !pack.isEmpty && s.emotePack == pack)]
    }

    /// A message of a page whose type starts with "look": true when it was one of the looks'.
    static func handle(_ message: [String: Any], reply: @escaping (String) -> Void) -> Bool {
        switch message["type"] as? String ?? "" {
        case "look-call":
            let id = (message["id"] as? NSNumber)?.intValue ?? 0
            let name = message["name"] as? String ?? ""
            let args = message["args"] as? [String: Any] ?? [:]
            work.async {
                call(name, args) { result in
                    let text = result.map { liveJson($0) } ?? "null"
                    DispatchQueue.main.async { reply("ctLive.lookDone(\(id), \(text))") }
                }
            }
        case "look-open-skins":
            DispatchQueue.main.async { openSkins?() }
        case "look-open-shop":
            let only = message["only"] as? String ?? ""
            let what = message["what"] as? String ?? ""
            DispatchQueue.main.async { openShop?(only, what) }
        case "look-remove":
            let id = message["id"] as? String ?? ""
            work.async { remove(id) }
        case "look-install":
            break // not used by the pages (bridge.js): installs go through look-call
        // A look's set shown (this week's showcase, Stream scenes' stage): your name and picture, the
        // looks server's list for a look's nameplate, a premium emote pack's or entrance's file, fetched
        // and checked as for a session's display, only to be seen
        case "look-me":
            let (name, avatar) = me()
            let picture = avatar.map { "data:image/jpeg;base64," + $0.base64EncodedString() } ?? ""
            DispatchQueue.main.async { reply("ctLive.me(\(liveJson(["name": name.isEmpty ? "Player" : name, "avatar": picture])))") }
        case "look-plates":
            guard let url = URL(string: LooksWeb.looksURL + "?v=1") else { break }
            URLSession.shared.dataTask(with: url) { data, _, _ in
                guard let data, data.count <= 1024 * 1024, let text = String(data: data, encoding: .utf8) else { return }
                DispatchQueue.main.async { reply("ctLive.plates(\(jsQuote(text)))") }
            }.resume()
        case "look-emote-pack":
            if let pack = message["pack"] as? String {
                Emotes.wantPack(pack) { data in reply("ctLive.emotePack(\(jsQuote(data.base64EncodedString())))") }
            }
        case "look-plate-art":
            Plates.wanted(message) { b64 in DispatchQueue.main.async { reply("ctLive.plateArt(\(jsQuote(b64)))") } }
        case "look-entrance":
            if let entrance = message["entrance"] as? String {
                Entrances.want(entrance) { data in reply("ctLive.entrance(\(jsQuote(data.base64EncodedString())))") }
            }
        default:
            return false
        }
        return true
    }

    /// /look/<id>/<file>, /scene/look/background/<id>/<file> and /look/-preview/<id>; nil for anything else.
    static func serve(_ path: String) -> (data: Data, mime: String)? {
        if path.hasPrefix("/look/-preview/") {
            let id = String(path.dropFirst("/look/-preview/".count).prefix { $0 != "?" })
            guard valid(id), let f = previewFile(id), let data = try? Data(contentsOf: f) else { return nil }
            return (data, pictureType(data))
        }
        let rest: Substring
        if path.hasPrefix("/scene/look/background/") {
            rest = path.dropFirst("/scene/look/background/".count)
        } else if path.hasPrefix("/look/") {
            rest = path.dropFirst("/look/".count)
        } else {
            return nil
        }
        let parts = rest.split(separator: "/", maxSplits: 1).map(String.init)
        guard parts.count == 2, let url = file(id: parts[0], name: String(parts[1].prefix { $0 != "?" })),
              let data = try? Data(contentsOf: url) else { return nil }
        return (data, LivePageFiles.types[url.pathExtension.lowercased()] ?? (url.pathExtension == "txt" ? "text/plain" : "application/octet-stream"))
    }

    /// A file of an installed look (never its pack.json), or nil.
    static func file(id: String, name: String) -> URL? {
        guard valid(id), LivePageFiles.safe(name), name != "pack.json" else { return nil }
        let url = folder.appendingPathComponent(id, isDirectory: true).appendingPathComponent(name)
        var dir: ObjCBool = false
        return FileManager.default.fileExists(atPath: url.path, isDirectory: &dir) && !dir.boolValue ? url : nil
    }

    // ---- the calls

    private static func call(_ name: String, _ a: [String: Any], done: @escaping ([String: Any]?) -> Void) {
        switch name {
        case "refresh":
            sync()
            done(["inSession": onMain(inSession)])
        case "state":
            done(["inSession": onMain(inSession)])
        case "list":
            request("\(LooksWeb.looksURL)?v=1", body: "", most: 1024 * 1024) { status, data, error in
                done(["status": status, "text": String(data: data, encoding: .utf8) ?? "", "error": error])
            }
        case "install":
            install(a["id"] as? String ?? "", owned: a["owned"] as? Bool ?? false, done: done)
        case "installFile":
            done(installFile(a["ref"] as? String ?? ""))
        case "remove":
            remove(a["id"] as? String ?? "")
            done(["ok": true])
        case "preview":
            preview(a["id"] as? String ?? "", version: (a["version"] as? NSNumber)?.intValue ?? 1) { done(["ok": $0]) }
        case "skinFile":
            skinFile(a["id"] as? String ?? "", version: (a["version"] as? NSNumber)?.intValue ?? 0, done: done)
        case "music":
            music(a["id"] as? String ?? "", done: done)
        case "shape":
            done(["shape": AppSettings().shape, "held": onMain(heldKinds)])
        case "setState":
            done(lookSet(a, use: false))
        case "useSet":
            done(lookSet(a, use: true))
        case "open":
            if let s = a["url"] as? String, let url = URL(string: s), url.scheme == "https",
               let host = url.host?.lowercased(), host == "ko-fi.com" || host.hasSuffix(".ko-fi.com") {
                DispatchQueue.main.async { UIApplication.shared.open(url) }
            }
            done(["ok": true])
        default:
            done(nil)
        }
    }

    private static func onMain<T>(_ f: () -> T) -> T {
        if Thread.isMainThread { return f() }
        return DispatchQueue.main.sync(execute: f)
    }

    /// The installed looks, the proofs and whether looks need them, into the live settings, each only when it changed.
    static func sync() {
        let dir = folder.path
        let need = ct_looks_installed(dir, nil, 0)
        var buf = [CChar](repeating: 0, count: need + 1)
        var installed: [String: Any] = [:]
        if ct_looks_installed(dir, &buf, buf.count) == need,
           let o = try? JSONSerialization.jsonObject(with: Data(String(cString: buf).utf8)) as? [String: Any] {
            installed = o
        }
        if !((LiveSettings.get("scenes/installed_looks") as? NSDictionary)?.isEqual(to: installed) ?? false) {
            LiveSettings.set("scenes/installed_looks", installed)
        }
        let settings = AppSettings()
        var ids: [String] = []
        if let seed = settings.installationSeed, seed.count == 32, !settings.proofs.isEmpty {
            var out = [CChar](repeating: 0, count: 16 * 1024)
            let proofs = settings.proofs
            seed.withUnsafeBytes { s in
                _ = ct_looks_proven(proofs, s.bindMemory(to: UInt8.self).baseAddress, &out, out.count)
            }
            out[out.count - 1] = 0
            ids = String(cString: out).split(separator: ",").map(String.init)
        }
        if (LiveSettings.get("looks/proven") as? [String]) != ids {
            LiveSettings.set("looks/proven", ids)
        }
        let needed = ct_looks_proofs_needed() != 0
        if (LiveSettings.get("looks/proofs_needed") as? Bool) != needed {
            LiveSettings.set("looks/proofs_needed", needed)
        }
    }

    private static func remove(_ id: String) {
        guard valid(id) else { return }
        _ = ct_look_remove(folder.path, id)
        sync()
    }

    /// Checks and installs a pack's bytes: nil when it went in, else why not (the desktop's words).
    private static func installBytes(_ data: Data, expect: String) -> (id: String?, error: String?) {
        var meta = [CChar](repeating: 0, count: 512 * 1024)
        var error = [CChar](repeating: 0, count: 512)
        let dir = folder.path
        let ok = data.withUnsafeBytes { b -> Int32 in
            let p = b.bindMemory(to: UInt8.self).baseAddress
            if expect.isEmpty {
                return ct_look_install(p, data.count, dir, nil, &meta, meta.count, &error, error.count)
            }
            return expect.withCString { ct_look_install(p, data.count, dir, $0, &meta, meta.count, &error, error.count) }
        }
        if ok == 0 {
            let why = String(cString: error)
            return (nil, why.isEmpty ? "It is not a look." : why)
        }
        let o = try? JSONSerialization.jsonObject(with: Data(String(cString: meta).utf8)) as? [String: Any]
        return (o?["id"] as? String ?? expect, nil)
    }

    /**
     * One of the project's looks (LiveScenes::InstallStore): bought on Ko-fi it comes as this
     * installation, any other with the supporter key; at most 40 MB, checked by the core.
     */
    private static func install(_ id: String, owned: Bool, done: @escaping ([String: Any]?) -> Void) {
        guard valid(id) else { return done(["ok": false, "error": "It is not a look."]) }
        let settings = AppSettings()
        let key = settings.validSupporterKey
        if !owned && key.isEmpty { return done(["ok": false, "needsKey": true]) }
        lock.lock()
        let fresh = busy.insert(id).inserted
        lock.unlock()
        guard fresh else { return done(["ok": false, "error": "It is being installed already."]) }
        let finish: ([String: Any]) -> Void = { r in
            lock.lock()
            busy.remove(id)
            lock.unlock()
            done(r)
        }
        let allowed = CharacterSet.alphanumerics.union(CharacterSet(charactersIn: "-_.~"))
        let enc = { (s: String) in s.addingPercentEncoding(withAllowedCharacters: allowed) ?? "" }
        let body = "v=1&action=get&id=\(enc(id))" + (owned ? "&owner=\(enc(settings.ownerToken))" : "&key=\(enc(key))")
        var request = URLRequest(url: URL(string: LooksWeb.looksURL)!, timeoutInterval: 120)
        request.httpMethod = "POST"
        request.setValue("ControlTogether-iOS", forHTTPHeaderField: "User-Agent")
        request.setValue("application/x-www-form-urlencoded", forHTTPHeaderField: "Content-Type")
        request.httpBody = Data(body.utf8)
        URLSession.shared.downloadTask(with: request) { location, response, error in
            let status = (response as? HTTPURLResponse)?.statusCode ?? 0
            guard let location, error == nil else {
                return finish(["ok": false, "status": 0, "error": error?.localizedDescription ?? "The looks server could not be reached."])
            }
            let size = (try? FileManager.default.attributesOfItem(atPath: location.path)[.size] as? Int) ?? 0
            if status != 200 {
                let text = size <= 64 * 1024 ? (try? String(contentsOf: location, encoding: .utf8)) ?? "" : ""
                return finish(["ok": false, "status": status, "text": text])
            }
            // A pack is at most 40 MB: whatever is larger is not one
            guard size > 0, size <= maxPack, let data = try? Data(contentsOf: location) else {
                return finish(["ok": false, "status": 0, "error": "The pack is too large."])
            }
            let r = installBytes(data, expect: id)
            if let why = r.error { return finish(["ok": false, "error": why]) }
            sync()
            finish(["ok": true])
        }.resume()
    }

    /// Install a look…: the pack picked ("own:<name>", a copy of the app's own), checked and installed, the copy gone.
    private static func installFile(_ ref: String) -> [String: Any] {
        let name = String(ref.dropFirst(4))
        guard ref.hasPrefix("own:"), LivePageFiles.safe(name) else { return ["ok": false, "error": "The file could not be opened."] }
        let url = LivePageFiles.ownFolder.appendingPathComponent(name)
        defer { try? FileManager.default.removeItem(at: url) }
        let size = (try? FileManager.default.attributesOfItem(atPath: url.path)[.size] as? Int) ?? -1
        if size < 0 { return ["ok": false, "error": "The file could not be opened."] }
        if size > maxPack { return ["ok": false, "error": "This file is too large to be a pack."] }
        guard let data = try? Data(contentsOf: url) else { return ["ok": false, "error": "The file could not be opened."] }
        let r = installBytes(data, expect: "")
        if let why = r.error { return ["ok": false, "error": why] }
        sync()
        return ["ok": true, "id": r.id ?? ""]
    }

    /// A look's picture as the app keeps it (/look/-preview/<id>), for the start screen's "New this week"; nil without.
    static func previewImage(_ id: String) -> UIImage? {
        guard valid(id), let f = previewFile(id), let data = try? Data(contentsOf: f) else { return nil }
        return UIImage(data: data)
    }

    private static func previewFile(_ id: String) -> URL? {
        let names = (try? FileManager.default.contentsOfDirectory(atPath: previews.path)) ?? []
        guard let name = names.filter({ $0.hasPrefix("\(id)-v") }).sorted().last else { return nil }
        return previews.appendingPathComponent(name)
    }

    /// The server's picture of a look, kept by its version for /look/-preview/<id>.
    private static func preview(_ id: String, version: Int, done: @escaping (Bool) -> Void) {
        guard valid(id) else { return done(false) }
        let f = previews.appendingPathComponent("\(id)-v\(max(1, version))")
        if FileManager.default.fileExists(atPath: f.path) { return done(true) }
        let q = id.addingPercentEncoding(withAllowedCharacters: .alphanumerics) ?? id
        request("\(LooksWeb.looksURL)?v=1&preview=\(q)", body: "", most: 4 * 1024 * 1024) { status, data, _ in
            guard status == 200, isPicture(data) else { return done(false) }
            for name in (try? FileManager.default.contentsOfDirectory(atPath: previews.path)) ?? [] where name.hasPrefix("\(id)-v") {
                try? FileManager.default.removeItem(at: previews.appendingPathComponent(name))
            }
            try? data.write(to: f)
            done(true)
        }
    }

    /// A controller skin's file, as the Controller skins page gets it (LooksWeb's skinFile).
    /** A piece of a look's music (New this week's speaker, looknotice.js lookMusic), from the looks server. */
    private static func music(_ id: String, done: @escaping ([String: Any]?) -> Void) {
        guard !id.isEmpty, id.count <= 40, id.allSatisfy({ ($0.isLetter && $0.isLowercase) || $0.isNumber || $0 == "-" }) else { return done(["ok": false]) }
        let q = id.addingPercentEncoding(withAllowedCharacters: .alphanumerics) ?? id
        request("\(LooksWeb.looksURL)?v=1&preview=\(q)&show=music", body: "", most: 4 * 1024 * 1024) { status, data, _ in
            guard status == 200, data.count >= 4 else { return done(["ok": false]) }
            done(["ok": true, "data": data.base64EncodedString()])
        }
    }

    private static func skinFile(_ id: String, version: Int, done: @escaping ([String: Any]?) -> Void) {
        guard !id.isEmpty, id.allSatisfy({ $0.isLetter || $0.isNumber || $0 == "-" }) else { return done(["ok": false]) }
        let file = AppSettings().skinFile(id, version: version)
        if let data = try? Data(contentsOf: file), AppSettings.skinOK(data) {
            return done(["ok": true, "data": data.base64EncodedString()])
        }
        let q = id.addingPercentEncoding(withAllowedCharacters: .alphanumerics) ?? id
        request("\(LooksWeb.looksURL)?v=1&skin=\(q)", body: "", most: 8 * 1024 * 1024) { status, data, _ in
            guard status == 200, AppSettings.skinOK(data) else { return done(["ok": false]) }
            let dir = file.deletingLastPathComponent()
            for name in (try? FileManager.default.contentsOfDirectory(atPath: dir.path)) ?? [] where name.hasPrefix("\(id)-v") {
                try? FileManager.default.removeItem(at: dir.appendingPathComponent(name))
            }
            try? data.write(to: file)
            done(["ok": true, "data": data.base64EncodedString()])
        }
    }

    // ---- the supporter's proof

    /// A request for the supporter's proof is under way.
    private static var proofAsking = false

    /**
     * The supporter's proof (docs/supporters.md): while the supporter key is valid, the looks server's
     * proof "supporter:project" for this installation, which a guest's Hello carries for the heart next
     * to its name instead of the key (Session): the key opens the project's relay, room links and looks,
     * and a host is just another player. The key goes to the looks server only. Asked for at the start,
     * whenever the app comes back and when the key is set, at most every 6 hours for the same key.
     */
    static func refreshSupporterProof() {
        work.async {
            let settings = AppSettings()
            let key = settings.validSupporterKey.trimmingCharacters(in: .whitespacesAndNewlines)
            guard !key.isEmpty else { return }
            // Which key was asked for last, as its hash: the key itself is kept in one place only
            let mark = SHA256.hash(data: Data(key.utf8)).map { String(format: "%02x", $0) }.joined()
            let d = UserDefaults.standard
            let now = Date().timeIntervalSince1970
            guard d.string(forKey: "supporter_proof_key") != mark || now - d.double(forKey: "supporter_proof_at") >= 6 * 3600 else { return }
            let inst = settings.installationPublic
            guard !inst.isEmpty else { return }
            lock.lock()
            let free = !proofAsking
            proofAsking = true
            lock.unlock()
            guard free else { return }
            let allowed = CharacterSet.alphanumerics.union(CharacterSet(charactersIn: "-_.~"))
            let enc = { (s: String) in s.addingPercentEncoding(withAllowedCharacters: allowed) ?? "" }
            let body = "v=1&action=proof&owner=\(enc(settings.ownerToken))&inst=\(enc(inst))&key=\(enc(key))"
            request(LooksWeb.looksURL, body: body, most: 1024 * 1024) { status, data, error in
                defer {
                    lock.lock()
                    proofAsking = false
                    lock.unlock()
                }
                // Not reached: again when the app comes back. Any answer: not again for 6 hours (the server counts the requests)
                guard status != 0 else { return AppLog.warn("The looks server could not be reached for the supporter's proof: \(error)") }
                d.set(now, forKey: "supporter_proof_at")
                d.set(mark, forKey: "supporter_proof_key")
                guard status == 200, let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any], o["ok"] as? Bool == true else {
                    return AppLog.warn("The looks server gave no supporter's proof (\(status))")
                }
                if let why = o["supporter"] as? String { AppLog.warn("The looks server gave no supporter's proof: \(why)") }
                let lines = (o["proofs"] as? [String] ?? []).filter { $0.hasPrefix("psrpt-o1.") && $0.count <= 400 }
                guard !lines.isEmpty else { return }
                // On the main thread, as the Controller skins page's proofs: neither drops what the other kept
                DispatchQueue.main.async {
                    settings.keepProofs(lines.joined(separator: "\n"))
                    work.async { sync() }
                }
            }
        }
    }

    // ---- the looks server

    /// GET (or POST with a body) to the looks server only: status, at most `most` bytes, and what went wrong.
    private static func request(_ address: String, body: String, most: Int, done: @escaping (Int, Data, String) -> Void) {
        guard address.hasPrefix(LooksWeb.looksURL), let url = URL(string: address) else { return done(0, Data(), "") }
        var r = URLRequest(url: url, timeoutInterval: 20)
        r.setValue("ControlTogether-iOS", forHTTPHeaderField: "User-Agent")
        if !body.isEmpty {
            r.httpMethod = "POST"
            r.setValue("application/x-www-form-urlencoded", forHTTPHeaderField: "Content-Type")
            r.httpBody = Data(body.utf8)
        }
        URLSession.shared.dataTask(with: r) { data, response, error in
            let status = (response as? HTTPURLResponse)?.statusCode ?? 0
            done(status, (data ?? Data()).prefix(most), error.map { $0.localizedDescription } ?? (status == 0 ? "The looks server could not be reached." : ""))
        }.resume()
    }

    private static func isPicture(_ d: Data) -> Bool {
        guard d.count > 12 else { return false }
        let b = [UInt8](d.prefix(12))
        return (b[0] == 0xFF && b[1] == 0xD8) || (b[0] == 0x89 && b[1] == 0x50) || (b[0] == 0x52 && b[8] == 0x57)
    }

    private static func pictureType(_ d: Data) -> String {
        let b = [UInt8](d.prefix(1))
        return b.first == 0x89 ? "image/png" : b.first == 0x52 ? "image/webp" : "image/jpeg"
    }
}
