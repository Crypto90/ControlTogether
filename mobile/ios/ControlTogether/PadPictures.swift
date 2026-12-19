// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// A player's controller in their look (docs/friends.md "Their controller"), as a friend's profile, a
// public room and the card after a good session name it (the page's web/js/friends/pad.js), and its
// picture for the app's own screens: drawn by the page (web/padpicture.html, js/padpicture.js) in a
// web view without a window, as the page and the desktop draw it, into a PNG kept while the app runs.

import CTCore
import SwiftUI
import UIKit
import WebKit

/// {kind "skin", id, shape} or {kind "colour", colour, own, shape}; made only through skin(), colour() and of().
struct PadLook: Hashable {
    let kind: String
    let id: String
    let colour: String
    let own: String
    let shape: String

    var isSkin: Bool { kind == "skin" }

    /// The id a player's skin from a session goes by here: its file is drawn, never looked up by it.
    static let sessionSkin = "session"

    var json: [String: Any] {
        if isSkin { return ["kind": "skin", "id": id, "shape": shape] }
        var o: [String: Any] = ["kind": "colour", "colour": colour, "shape": shape]
        if !own.isEmpty { o["own"] = own }
        return o
    }

    var jsonText: String {
        (try? JSONSerialization.data(withJSONObject: json, options: [.sortedKeys])).map { String(decoding: $0, as: UTF8.self) } ?? "null"
    }

    private static func matches(_ s: String, _ pattern: String) -> Bool {
        s.range(of: pattern, options: .regularExpression) != nil
    }

    private static func shapeOf(_ s: String) -> String { s == "ds4" || s == "xb" ? s : "ds" }

    static func skin(_ id: String, shape: String) -> PadLook? {
        matches(id, "^[a-z0-9][a-z0-9-]{0,39}$") ? PadLook(kind: "skin", id: id, colour: "", own: "", shape: shapeOf(shape)) : nil
    }

    static func colour(_ colour: String, own: String, shape: String) -> PadLook? {
        guard matches(colour, "^PS5( \\([a-z0-9 ]{1,30}\\))?$") else { return nil }
        let sh = shapeOf(shape)
        let mine = (sh == "xb" && matches(own, "^Xbox( \\([a-z0-9 ]{1,30}\\))?$")) || (sh == "ds4" && matches(own, "^PS4( \\([a-z0-9 ]{1,30}\\))?$")) ? own : ""
        return PadLook(kind: "colour", id: "", colour: colour, own: mine, shape: sh)
    }

    /// What a profile or the list says, checked as the page's padOf(); nil for none and anything else.
    static func of(_ o: Any?) -> PadLook? {
        guard let o = o as? [String: Any] else { return nil }
        switch o["kind"] as? String {
        case "skin": return skin(o["id"] as? String ?? "", shape: o["shape"] as? String ?? "")
        case "colour": return colour(o["colour"] as? String ?? "", own: o["own"] as? String ?? "", shape: o["shape"] as? String ?? "")
        default: return nil
        }
    }

    /**
     * A player's look as a session's state has it ({kind, colour, colourDs4, colourXb, skin}), on the
     * shape of the controller they hold (coplay's ControllerKind: 2 Xbox, 4 DualShock 4, else the PS5
     * one); a skin by its file's hash (PadPictures draws the file from the session).
     */
    static func ofPlayer(_ look: Any?, controller: Int) -> PadLook? {
        guard let l = look as? [String: Any] else { return nil }
        let shape = controller == 2 ? "xb" : controller == 4 ? "ds4" : "ds"
        switch l["kind"] as? Int ?? 0 {
        case Int(CT_LOOK_COLOUR), Int(CT_LOOK_COLOURS):
            return colour(l["colour"] as? String ?? "",
                          own: shape == "xb" ? l["colourXb"] as? String ?? "" : shape == "ds4" ? l["colourDs4"] as? String ?? "" : "", shape: shape)
        case Int(CT_LOOK_SKIN):
            return (l["skin"] as? String ?? "").isEmpty ? nil : PadLook(kind: "skin", id: sessionSkin, colour: "", own: "", shape: shape)
        default:
            return nil
        }
    }
}

/// The pictures, made one at a time by the page in a web view without a window; on the main thread.
final class PadPictures: NSObject, WKScriptMessageHandler {
    static let shared = PadPictures()

    private let files = AppPageFiles()
    private var view: WKWebView?
    private var ready = false
    private var seq = 0
    private let pictures = NSCache<NSString, UIImage>()
    /// Skins' files from the looks server, by id, while the app runs (a public room's host's).
    private var fetched: [String: Data] = [:]
    private var asked: [String: String] = [:]
    private var waiting: [String: [(UIImage?) -> Void]] = [:]
    private var beforeReady: [String] = []
    /// The game night's cards asked for (ctPad.card), by id: each gets its PNG, or nil.
    private var cards: [String: (Data?) -> Void] = [:]
    /// Pictures in their nameplates asked for (ctPad.plate), by id, with their keys.
    private var plates: [String: (String, (UIImage?) -> Void)] = [:]
    private var idle: DispatchWorkItem?

    private func key(_ pad: PadLook, _ width: Int, _ skin: Data?) -> String {
        "\(pad.jsonText)|\(width)|\(skin?.hashValue ?? 0)"
    }

    /**
     * The picture of `pad`, `width` pixels wide (its own height), or nil for none. A skin is drawn from
     * `skin` (a player's file from the session), else from the one kept here, else from the looks server.
     */
    func picture(_ pad: PadLook, width: Int, skin: Data? = nil, done: @escaping (UIImage?) -> Void) {
        if pad.isSkin && skin == nil {
            if pad.id == PadLook.sessionSkin { return done(nil) }
            skinFile(pad.id) { [weak self] file in
                guard let self, let file else { return done(nil) }
                self.picture(pad, width: width, skin: file, done: done)
            }
            return
        }
        let k = key(pad, width, skin)
        if let image = pictures.object(forKey: k as NSString) { return done(image) }
        if waiting[k] != nil {
            waiting[k]?.append(done)
            return
        }
        waiting[k] = [done]
        seq += 1
        let id = String(seq)
        asked[id] = k
        let call = "ctPad.draw(\(jsQuote(id)), \(pad.jsonText), \(width), \(jsQuote(skin?.base64EncodedString() ?? "")))"
        start()
        if ready { view?.evaluateJavaScript(call) } else { beforeReady.append(call) }
        // Gone when nobody asked for two minutes; what waits too long gets none
        idle?.cancel()
        let stop = DispatchWorkItem { [weak self] in self?.stop() }
        idle = stop
        DispatchQueue.main.asyncAfter(deadline: .now() + 120, execute: stop)
        DispatchQueue.main.asyncAfter(deadline: .now() + 15) { [weak self] in
            guard let self, let list = self.waiting.removeValue(forKey: k) else { return }
            list.forEach { $0(nil) }
        }
    }

    /**
     * A picture of the game night (GameNight.swift), 1080 x 1350, as the page draws it (js/recap.js through
     * ctPad.card): `night` {minutes, game, console, when, frame, people}; `moment` nil for the evening's card,
     * {numbers, stars} for "In numbers", else a moment {kind, minute, rank, words, frame}. Its PNG, or nil.
     */
    func card(night: String, moment: String?, done: @escaping (Data?) -> Void) {
        seq += 1
        let id = "c\(seq)"
        cards[id] = done
        let call = "ctPad.card(\(jsQuote(id)), \(night), \(moment ?? "null"))"
        start()
        if ready { view?.evaluateJavaScript(call) } else { beforeReady.append(call) }
        idle?.cancel()
        let stop = DispatchWorkItem { [weak self] in self?.stop() }
        idle = stop
        DispatchQueue.main.asyncAfter(deadline: .now() + 120, execute: stop)
        DispatchQueue.main.asyncAfter(deadline: .now() + 30) { [weak self] in self?.cards.removeValue(forKey: id)?(nil) }
    }

    /**
     * A picture in its nameplate, still, as friends see one round it (You play as): `avatar` (a JPEG, nil for the
     * initial of `name` on the brand's colours), `size` the picture's diameter in pixels; the ring's room round it
     * (nameplates.js ROOM, 4.2 times). Nil without a nameplate the page knows.
     */
    func plate(_ plateId: String, avatar: Data?, name: String, size: Int, done: @escaping (UIImage?) -> Void) {
        guard !plateId.isEmpty else { return done(nil) }
        let k = "plate|\(plateId)|\(size)|\(name.prefix(1))|\(avatar?.hashValue ?? 0)"
        if let image = pictures.object(forKey: k as NSString) { return done(image) }
        seq += 1
        let id = "p\(seq)"
        plates[id] = (k, done)
        let call = "ctPad.plate(\(jsQuote(id)), \(jsQuote(plateId)), \(jsQuote(avatar?.base64EncodedString() ?? "")), \(jsQuote(name)), \(size))"
        start()
        if ready { view?.evaluateJavaScript(call) } else { beforeReady.append(call) }
        idle?.cancel()
        let stop = DispatchWorkItem { [weak self] in self?.stop() }
        idle = stop
        DispatchQueue.main.asyncAfter(deadline: .now() + 120, execute: stop)
        DispatchQueue.main.asyncAfter(deadline: .now() + 20) { [weak self] in self?.plates.removeValue(forKey: id)?.1(nil) }
    }

    /// A skin's file: kept here (any version, the newest), or from the looks server (checked).
    private func skinFile(_ id: String, done: @escaping (Data?) -> Void) {
        if let f = fetched[id] { return done(f) }
        let dir = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0].appendingPathComponent("skins")
        let kept = ((try? FileManager.default.contentsOfDirectory(atPath: dir.path)) ?? [])
            .filter { $0.hasPrefix("\(id)-v") && $0.hasSuffix(".psrptskin") }
            .sorted { (Int($0.dropFirst(id.count + 2).dropLast(10)) ?? 0) > (Int($1.dropFirst(id.count + 2).dropLast(10)) ?? 0) }
        for name in kept {
            if let data = try? Data(contentsOf: dir.appendingPathComponent(name)), AppSettings.skinOK(data) { return done(data) }
        }
        let q = id.addingPercentEncoding(withAllowedCharacters: .alphanumerics) ?? id
        guard let url = URL(string: "\(LooksWeb.looksURL)?v=1&skin=\(q)") else { return done(nil) }
        var request = URLRequest(url: url, timeoutInterval: 15)
        request.setValue("ControlTogether-iOS", forHTTPHeaderField: "User-Agent")
        URLSession.shared.dataTask(with: request) { [weak self] data, response, _ in
            let ok = (response as? HTTPURLResponse)?.statusCode == 200
            let file = ok ? data.flatMap { $0.count <= 64 * 1024 && AppSettings.skinOK($0) ? $0 : nil } : nil
            DispatchQueue.main.async {
                if let file { self?.fetched[id] = file }
                done(file)
            }
        }.resume()
    }

    private func start() {
        guard view == nil else { return }
        ready = false
        let config = WKWebViewConfiguration()
        config.setURLSchemeHandler(files, forURLScheme: "ctapp")
        config.userContentController.add(self, name: "ct")
        config.websiteDataStore = .nonPersistent()
        // Never on the screen; a size of its own so that the page lays the controller out
        let v = WKWebView(frame: CGRect(x: 0, y: 0, width: 1024, height: 1024), configuration: config)
        v.isOpaque = false
        view = v
        v.load(URLRequest(url: URL(string: "ctapp://app/padpicture.html")!))
    }

    private func stop() {
        if let v = view {
            v.stopLoading()
            v.configuration.userContentController.removeScriptMessageHandler(forName: "ct")
        }
        view = nil
        ready = false
        beforeReady.removeAll()
        asked.removeAll()
        let all = waiting.values.flatMap { $0 }
        waiting.removeAll()
        all.forEach { $0(nil) }
        let asking = Array(cards.values)
        cards.removeAll()
        asking.forEach { $0(nil) }
        let framed = Array(plates.values)
        plates.removeAll()
        framed.forEach { $0.1(nil) }
    }

    func userContentController(_ controller: WKUserContentController, didReceive message: WKScriptMessage) {
        guard let m = message.body as? [String: Any], let type = m["type"] as? String else { return }
        switch type {
        case "ready":
            ready = true
            beforeReady.forEach { view?.evaluateJavaScript($0) }
            beforeReady.removeAll()
        case "plates":
            // The game night's card: the nameplates (the looks server's list), for the page to draw the people's frames
            Plates.wantList { [weak self] text in self?.view?.evaluateJavaScript("ctPad.plates(\(jsQuote(text)))") }
        case "plateArtWanted":
            // ... and what decorates their rings: their files, checked here (Plates)
            Plates.wanted(m) { [weak self] data in self?.view?.evaluateJavaScript("ctPad.plateArt(\(jsQuote(data)))") }
        case "plate":
            guard let (k, done) = plates.removeValue(forKey: m["id"] as? String ?? "") else { return }
            let png = m["png"] as? String ?? ""
            // At the screen's scale: `size` was in pixels
            let image = Data(base64Encoded: png).flatMap { UIImage(data: $0, scale: UIScreen.main.scale) }
            if let image { pictures.setObject(image, forKey: k as NSString) }
            done(image)
        case "card":
            let png = m["png"] as? String ?? ""
            cards.removeValue(forKey: m["id"] as? String ?? "")?(png.isEmpty ? nil : Data(base64Encoded: png))
        case "pad":
            guard let k = asked.removeValue(forKey: m["id"] as? String ?? "") else { return }
            let png = m["png"] as? String ?? ""
            // A picture at the screen's scale: `width` was in pixels
            let image = Data(base64Encoded: png).flatMap { UIImage(data: $0, scale: UIScreen.main.scale) }
            if let image { pictures.setObject(image, forKey: k as NSString) }
            waiting.removeValue(forKey: k)?.forEach { $0(image) }
        default:
            break
        }
    }
}

/**
 * A player's controller, `width` points wide (its own height), once its picture is there; nothing
 * meanwhile or without one; tilted by `tilt` degrees, with a soft shadow under it as on the page.
 * `skin`: a player's skin file from the session.
 */
struct PadImage: View {
    let pad: PadLook?
    let width: CGFloat
    var tilt: Double = 0
    var skin: Data? = nil
    var shadow: CGFloat = 4
    @State private var image: UIImage?
    @State private var shownFor: String = ""

    var body: some View {
        let want = pad.map { "\($0.jsonText)|\(width)|\(skin?.hashValue ?? 0)" } ?? ""
        Group {
            if let image, shownFor == want {
                Image(uiImage: image)
                    .resizable()
                    .scaledToFit()
                    .frame(width: width)
                    .shadow(color: .black.opacity(0.5), radius: shadow, x: 0, y: shadow)
                    .rotationEffect(.degrees(tilt))
            }
        }
        .onAppear { load(want) }
        .onChange(of: want) { load($0) }
        .accessibilityHidden(true)
    }

    private func load(_ want: String) {
        guard let pad else {
            image = nil
            return
        }
        let px = Int((width * UIScreen.main.scale).rounded())
        PadPictures.shared.picture(pad, width: px, skin: skin) { got in
            image = got
            shownFor = want
        }
    }
}

/**
 * One's own controller and nameplate as friends see them (You play as), kept current by the app's model (at the
 * start, and as one's look changes), so the start page's header follows at once.
 */
final class OwnStyle: ObservableObject {
    static let shared = OwnStyle()
    /// A skin's file comes from where PadPictures keeps it (or the looks server): no file here.
    @Published var pad: PadLook?
    @Published var plate = ""

    func refresh(_ settings: AppSettings) {
        pad = settings.ownPad()
        plate = settings.ownPlate()
    }
}

/**
 * A picture in its nameplate (PadPictures.plate): `size` the picture's diameter in points; the ring stands round
 * it, over what is around (the picture itself is in it too). Nothing until it is drawn, or without a nameplate.
 */
struct PlateImage: View {
    let plateId: String
    let avatar: Data?
    let name: String
    let size: CGFloat
    @State private var image: UIImage?
    @State private var shownFor = ""

    var body: some View {
        let want = "\(plateId)|\(size)|\(name.prefix(1))|\(avatar?.hashValue ?? 0)"
        Group {
            if let image, shownFor == want, !plateId.isEmpty {
                Image(uiImage: image)
                    .resizable()
                    .scaledToFit()
                    .frame(width: size * 4.2, height: size * 4.2)
            }
        }
        .frame(width: size, height: size)
        .onAppear { load(want) }
        .onChange(of: want) { load($0) }
        .accessibilityHidden(true)
        .allowsHitTesting(false)
    }

    private func load(_ want: String) {
        guard !plateId.isEmpty else {
            image = nil
            return
        }
        let px = Int((size * UIScreen.main.scale).rounded())
        PadPictures.shared.plate(plateId, avatar: avatar, name: name, size: px) { got in
            image = got
            shownFor = want
        }
    }
}
