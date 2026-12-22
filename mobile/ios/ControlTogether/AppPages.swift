// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The page's parts in the app beside Friends: the display on the game picture (web/hud.html) and
// Controller skins (web/looks.html), each in a web view of its own, served from the app's files.

import CTCore
import SwiftUI
import UIKit
import WebKit

/// The page's files from the app (build/web), at ctapp://app/…: a secure context, as Friends'.
final class AppPageFiles: NSObject, WKURLSchemeHandler {
    func webView(_ webView: WKWebView, start task: WKURLSchemeTask) {
        guard let url = task.request.url, let root = Bundle.main.url(forResource: "web", withExtension: nil) else {
            task.didFailWithError(URLError(.fileDoesNotExist))
            return
        }
        let path = url.path.isEmpty || url.path == "/" ? "/hud.html" : url.path
        var file = root.appendingPathComponent(String(path.dropFirst())).standardizedFileURL
        // A kept clip's file, for its trim page (Clips.swift)
        let clip = path.hasPrefix("/clips/") && path.hasSuffix(".ctclip")
        if clip { file = Clips.file(file.deletingPathExtension().lastPathComponent) }
        guard clip || file.path.hasPrefix(root.standardizedFileURL.path), let data = try? Data(contentsOf: file, options: .mappedIfSafe) else {
            task.didFailWithError(URLError(.fileDoesNotExist))
            return
        }
        let types = ["html": "text/html", "js": "text/javascript", "css": "text/css", "svg": "image/svg+xml",
                     "png": "image/png", "jpg": "image/jpeg", "webp": "image/webp", "woff2": "font/woff2", "ttf": "font/ttf",
                     "json": "application/json", "mp3": "audio/mpeg"]
        let mime = types[file.pathExtension.lowercased()] ?? "application/octet-stream"
        let response = HTTPURLResponse(url: url, statusCode: 200, httpVersion: "HTTP/1.1",
                                       headerFields: ["Content-Type": mime, "Content-Length": String(data.count)])!
        task.didReceive(response)
        task.didReceive(data)
        task.didFinish()
    }

    func webView(_ webView: WKWebView, stop task: WKURLSchemeTask) {}
}

extension Notification.Name {
    /// One's look was chosen anew on Controller skins (LooksWeb's setLook): friends see it next to the name.
    static let ctLookChanged = Notification.Name("ctLookChanged")
    /// Your style's emote pack or the wheel switched (LooksWeb's setEmotePack, setEmoteWheel): a session running takes them.
    static let ctEmotesChanged = Notification.Name("ctEmotesChanged")
    /// A page's link to another page of Settings (object: its key), as the desktop's openPage.
    static let ctSettingsGo = Notification.Name("ctSettingsGo")
}

/// A string as a JavaScript string's text, quotes included (for the pages' calls; KeysWeb's too).
func jsQuote(_ s: String) -> String {
    let data = (try? JSONSerialization.data(withJSONObject: [s])) ?? Data("[\"\"]".utf8)
    let text = String(data: data, encoding: .utf8) ?? "[\"\"]"
    return String(text.dropFirst().dropLast())
}

/// A page of the app's in a web view of its own, its messages to `handler` (as "ct"); KeysWeb's too.
func makeView(_ handler: WKScriptMessageHandler, files: AppPageFiles, page: String, clear: Bool) -> WKWebView {
    let config = WKWebViewConfiguration()
    config.setURLSchemeHandler(files, forURLScheme: "ctapp")
    config.userContentController.add(handler, name: "ct")
    config.websiteDataStore = .default()
    // The display plays the emotes' sounds the others send, without a tap first
    if page == "hud.html" { config.mediaTypesRequiringUserActionForPlayback = [] }
    let v = WKWebView(frame: .zero, configuration: config)
    v.isOpaque = false
    v.backgroundColor = clear ? .clear : UIColor(red: 0x0C / 255, green: 0x0A / 255, blue: 0x1D / 255, alpha: 1)
    v.scrollView.backgroundColor = v.backgroundColor
    v.scrollView.contentInsetAdjustmentBehavior = clear ? .never : .automatic
    if clear { v.scrollView.isScrollEnabled = false }
    v.load(URLRequest(url: URL(string: "ctapp://app/\(page)")!))
    return v
}

// ------------------------------------------------------------------ the display on the game picture

/// web/hud.html over the game picture: touches go through it, unless it is being arranged.
final class HudWeb: NSObject, WKScriptMessageHandler, DisplayFeed, ObservableObject {
    @Published private(set) var touching = false
    /// Something of the app's is in front (its menu, Settings): touches go to that, even while the lobby shows.
    @Published private(set) var stepped = false
    var onWant: ((Bool) -> Void)?
    /// A tap on the Just talk lobby's room: the session's menu, please.
    var onMenu: (() -> Void)?
    /// An emote chosen in the display's picker (ctHud.react): to send; the picker's or the wheel's pack chosen: to keep.
    var onEmote: ((String, Int) -> Void)?
    var onEmotePack: ((String) -> Void)?
    private let files = AppPageFiles()
    private var ready = false
    private var waiting: [String] = []
    lazy var view: WKWebView = makeView(self, files: files, page: "hud.html", clear: true)

    func start() { _ = view }

    /// Scripts sent to the page that it has not run yet: while it is behind, pictures and inputs wait their turn out.
    private var behind = 0

    private func run(_ code: String) {
        behind += 1
        view.evaluateJavaScript(code) { [weak self] _, _ in self?.behind -= 1 }
    }

    private func js(_ code: String, queue: Bool = true) {
        DispatchQueue.main.async { [self] in
            if ready { run(code) } else if queue { waiting.append(code) }
        }
    }

    /// A webcam's picture or everybody's inputs: the next one replaces it, so it is left out while the page has not
    /// caught up (8 pictures a second and dozens of inputs could put "the menu is open" seconds behind).
    private func latest(_ code: String) {
        DispatchQueue.main.async { [self] in
            if ready && behind < 3 { run(code) }
        }
    }

    // From the session (its threads)
    func state(_ json: String) { js("ctHud.state(\(jsQuote(json)))") }
    func inputs(_ json: String) { latest("ctHud.inputs(\(json))") }
    func blob(_ hash: String, _ data: Data, skin: Bool) {
        js("ctHud.blob(\(jsQuote(hash)), \(jsQuote(data.base64EncodedString())), \(skin))")
    }
    func cam(_ slot: Int, _ jpeg: Data) { latest("ctHud.cam(\(slot), \(jsQuote(jpeg.base64EncodedString())))") }
    func emote(_ json: String) {
        if json.contains("\"wheel\"") {
            // The controller's wheel: the newest only (it comes with each press while it plays)
            latest("ctHud.emoteWheel && ctHud.emoteWheel(\(json))")
        } else if json.contains("\"chosen\"") {
            if let data = json.data(using: .utf8), let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any],
               let pack = o["chosen"] as? String, !pack.isEmpty {
                DispatchQueue.main.async { [weak self] in self?.onEmotePack?(pack) }
            }
        } else {
            js("ctHud.emote && ctHud.emote(\(json))")
        }
    }
    /// The companion beside this device (AppCompanion.swift): what it shows of the display, and its presses there.
    func companion(_ m: [String: Any]) { js("ctHud.companion && ctHud.companion(\(liveJson(m)))") }
    /// The stream menu's React: the picker on the display ({owned, packId, controller}).
    func react(_ json: String) { js("ctHud.react && ctHud.react(\(json))") }

    // From the app
    func talking(_ slots: Set<Int>) { js("ctHud.talking([\(slots.map(String.init).joined(separator: ","))])") }
    func chat(slot: Int, name: String, text: String) {
        js("ctHud.chat({slot: \(slot), name: \(jsQuote(name)), text: \(jsQuote(text))})")
    }
    /// Something of the app's is in front (its menu, chat, Friends, Settings): the display steps back.
    func away(_ on: Bool) {
        if stepped != on { stepped = on }
        // At once, in the frame the app's menu comes in (the page's own step back follows): not while it takes touches
        // (the Just talk lobby, arranging, its options), which stay where they are
        DispatchQueue.main.async { [self] in view.isHidden = on && !touching }
        js("ctHud.away(\(on))")
    }
    func options() { js("ctHud.options()") }
    /// The controller on the screen is shown: the display keeps inside the middle it leaves free (points); nil: the whole picture.
    func insets(_ edges: [CGFloat]?) {
        let e = edges ?? [0, 0, 0, 0, 0, 0]
        js("ctHud.insets && ctHud.insets(\(e[0]), \(e[1]), \(e[2]), \(e[3]), \(e.count > 4 ? e[4] : 0), \(e.count > 5 ? e[5] : 0))")
    }
    /// What Settings › Overlays set meanwhile (OverlayOptionsWeb, the same storage).
    func reload() { js("ctHud.reload && ctHud.reload()") }
    /// Overlays › Arrange: drag what is on the game picture into place.
    func arrange() { js("ctHud.arrange()") }
    func clear() { js("ctHud.clear()") }
    /// This player is live: players who asked to be left out of streams show NOT IN STREAM.
    func live(_ on: Bool) { js("ctHud.live(\(on))") }
    /// The others' controller presses (Settings › Sound & Wi-Fi): on, and how loud, 0...100.
    func pressSounds(_ on: Bool, volume: Int) { js("ctHud.pressSounds && ctHud.pressSounds(\(on), \(volume))") }
    /// Just talk: the lobby (on) or the plain view; `note` says how the menu opens.
    func lobby(_ on: Bool, note: String) { js("ctHud.lobby(\(on), \(jsQuote(note)))") }

    /// Gone with its session: the page lets go of this object.
    func close() {
        view.configuration.userContentController.removeScriptMessageHandler(forName: "ct")
        view.removeFromSuperview()
    }

    func userContentController(_ controller: WKUserContentController, didReceive message: WKScriptMessage) {
        guard let m = message.body as? [String: Any], let type = m["type"] as? String else { return }
        switch type {
        case "ready":
            ready = true
            waiting.forEach { view.evaluateJavaScript($0) }
            waiting.removeAll()
        case "want":
            onWant?(m["inputs"] as? Bool ?? false)
        case "menu":
            onMenu?()
        case "emote":
            onEmote?(m["pack"] as? String ?? "free", (m["index"] as? NSNumber)?.intValue ?? 0)
        case "emotePack":
            if let pack = m["pack"] as? String { onEmotePack?(pack) }
        case "emoteGet":
            let pack = m["pack"] as? String ?? ""
            if Emotes.earned.contains(pack) {
                Emotes.bringFriends?()
            } else if let open = LiveLooks.openShop {
                DispatchQueue.main.async { open("", "emotes:" + pack) }
            } else if let url = Emotes.shop(pack) {
                UIApplication.shared.open(url)
            }
        case "emoteShop":
            // The picker's More: the app's shop, on its emote packs (docs/shop.md)
            let pack = m["pack"] as? String ?? ""
            DispatchQueue.main.async { LiveLooks.openShop?(pack.isEmpty ? "emotes" : "", pack.isEmpty ? "" : "emotes:" + pack) }
        case "companion": AppCompanion.shared.fromHud(m)
        case "companion-picture": AppCompanion.shared.picture("emotes", m["name"] as? String ?? "", m["data"] as? String ?? "")
        case "companion-done": AppCompanion.shared.done((m["press"] as? NSNumber)?.uint64Value ?? 0, m["error"] as? String ?? "")
        case "entranceWanted":
            // A premium entrance's drawings and sound: its file, checked here, handed to the display
            if let entrance = m["entrance"] as? String {
                Entrances.want(entrance) { [weak self] data in self?.js("ctHud.entrance(\(jsQuote(data.base64EncodedString())))") }
            }
        case "emotePackWanted":
            // A premium pack's pictures and sounds: its file, checked here, handed to the display
            if let pack = m["pack"] as? String {
                Emotes.wantPack(pack) { [weak self] data in self?.js("ctHud.emotePack(\(jsQuote(data.base64EncodedString())))") }
            }
        case "plates":
            // A nameplate in the session the page does not know yet: the looks server's list, its text to the page
            Plates.wantList { [weak self] text in self?.js("ctHud.plates(\(jsQuote(text)))") }
        case "plateArtWanted":
            // What decorates a nameplate's ring: its file, checked here, handed to the display
            Plates.wanted(m) { [weak self] data in self?.js("ctHud.plateArt && ctHud.plateArt(\(jsQuote(data)))") }
        case "touch":
            touching = m["on"] as? Bool ?? false
        case "pressPcm":
            // While live: the others' controller presses as heard here, into the stream's mix (CT_LIVE_PRESSES)
            guard let text = m["pcm"] as? String, let data = Data(base64Encoded: text), data.count >= 4 else { break }
            let rate = (m["rate"] as? NSNumber)?.int32Value ?? 48000
            var pcm = [Int16](repeating: 0, count: data.count / 2)
            _ = pcm.withUnsafeMutableBytes { data.copyBytes(to: $0) }
            for i in pcm.indices { pcm[i] = Int16(littleEndian: pcm[i]) }
            pcm.withUnsafeBufferPointer { ct_live_pcm(Int32(CT_LIVE_PRESSES), 0, $0.baseAddress, pcm.count / 2, 2, rate) }
        default:
            break
        }
    }
}

struct HudView: UIViewRepresentable {
    @ObservedObject var web: HudWeb
    func makeUIView(context: Context) -> WKWebView {
        web.view.removeFromSuperview()
        return web.view
    }
    func updateUIView(_ uiView: WKWebView, context: Context) {}
}

// ------------------------------------------------------------------ Controller skins

/// web/looks.html: what needs keys and files is done here, as on Android (LooksWeb.kt).
final class LooksWeb: NSObject, WKScriptMessageHandler {
    static let looksURL = "https://gamernova.net/api/psrpt_looks.php"
    var onClose: (() -> Void)?
    /// A group to show once the page is up (the tests' way to the skins' list).
    var showAtReady: String?
    /// A code to redeem once the page is up (a friend's gift).
    private var redeemAtReady: String?
    /// What redeeming a code with redeem() said: whether it worked, and the page's words.
    var onRedeemed: ((Bool, String) -> Void)?
    private let files = AppPageFiles()
    private let settings: AppSettings
    private var ready = false
    /// A page of the app's Settings (SettingsWeb.swift): its own title and Done give way to Settings'.
    private let inSettings: Bool
    /// Which of the page's parts: "skins" (Controller skins) or "style" (Your style: nameplate, entrance, emotes).
    private let part: String
    lazy var view: WKWebView = makeView(self, files: files, page: "looks.html?part=\(part)" + (inSettings ? "&in=settings" : ""), clear: false)

    init(settings: AppSettings, inSettings: Bool = false, part: String = "skins") {
        self.settings = settings
        self.inSettings = inSettings
        self.part = part == "style" ? "style" : "skins"
    }

    func close() {
        view.configuration.userContentController.removeScriptMessageHandler(forName: "ct")
        view.removeFromSuperview()
    }

    /// Redeems a code as one typed under Bought on Ko-fi (a friend's gift), now or once the page is up.
    func redeem(_ code: String) {
        if ready { view.evaluateJavaScript("ctLooks.redeem(\(jsQuote(code)))") } else { redeemAtReady = code }
    }

    /// The shop for oneself (web/js/shopview.js), at once or as soon as the page is there.
    private var shopAtReady: (String, String)?
    func shop(_ only: String, _ what: String) {
        if ready { view.evaluateJavaScript("ctLooks.shop(\(jsQuote(only)), \(jsQuote(what)))") } else { shopAtReady = (only, what) }
    }

    /// What the controller in hand does, for the stage.
    func pad(_ p: PadState, kind: Int32) {
        guard ready else { return }
        view.evaluateJavaScript("ctLooks.pad({buttons: \(p.buttons), l2: \(p.l2), r2: \(p.r2), lx: \(p.lx), ly: \(p.ly), rx: \(p.rx), ry: \(p.ry)}); ctLooks.held(\(kind))")
    }

    private func answer(_ id: Int, _ result: [String: Any]?) {
        let text: String
        if let result, let data = try? JSONSerialization.data(withJSONObject: result), let s = String(data: data, encoding: .utf8) {
            text = s
        } else {
            text = "null"
        }
        DispatchQueue.main.async { self.view.evaluateJavaScript("ctLooksDone(\(id), \(text))") }
    }

    func userContentController(_ controller: WKUserContentController, didReceive message: WKScriptMessage) {
        guard let m = message.body as? [String: Any], let type = m["type"] as? String else { return }
        switch type {
        case "ready":
            ready = true
            if let part = showAtReady { view.evaluateJavaScript("ctLooks.show(\(jsQuote(part)))") }
            if let s = shopAtReady { view.evaluateJavaScript("ctLooks.shop(\(jsQuote(s.0)), \(jsQuote(s.1)))") }
            shopAtReady = nil
            if let code = redeemAtReady { view.evaluateJavaScript("ctLooks.redeem(\(jsQuote(code)))") }
            redeemAtReady = nil
        case "close": onClose?()
        case "call":
            let id = m["id"] as? Int ?? 0
            let args = m["args"] as? [String: Any] ?? [:]
            call(m["name"] as? String ?? "", args) { [weak self] in self?.answer(id, $0) }
        case "plateArtWanted":
            // What decorates a nameplate's ring (one's own, the shop's): its file, checked here (Plates)
            Plates.wanted(m) { [weak self] data in self?.view.evaluateJavaScript("ctLooks.plateArt && ctLooks.plateArt(\(jsQuote(data)))") }
        default: break
        }
    }

    private func call(_ name: String, _ a: [String: Any], done: @escaping ([String: Any]?) -> Void) {
        switch name {
        case "identity":
            done(["owner": settings.ownerToken, "inst": settings.installationPublic])
        case "me":
            // Your name and picture, for the shop's nameplates, whole sets and entrances (as LiveLooks' look-me)
            let (name, avatar) = LiveLooks.me()
            done(["name": name, "avatar": avatar.map { "data:image/jpeg;base64," + $0.base64EncodedString() } ?? ""])
        case "fetch":
            // binary: a look's preview for the shop (web/js/shopview.js), as base64
            let binary = a["binary"] as? Bool ?? false
            fetch(a["url"] as? String ?? "", body: a["body"] as? String ?? "") { status, data in
                if binary {
                    done(["status": status, "base64": data.prefix(2 * 1024 * 1024).base64EncodedString()])
                } else {
                    done(["status": status, "text": String(data: data.prefix(1024 * 1024), encoding: .utf8) ?? ""])
                }
            }
        case "skinFile":
            skinFile(a["id"] as? String ?? "", version: a["version"] as? Int ?? 0, done: done)
        case "checkSupporter":
            done(AppSettings.checkSupporter(a["key"] as? String ?? ""))
        case "setLook":
            let skin = a["skin"] as? String ?? ""
            settings.lookKind = skin.isEmpty ? (a["kind"] as? Int ?? 0) : Int(CT_LOOK_SKIN)
            settings.lookColour = a["colour"] as? String ?? ""
            settings.lookColourDs4 = a["colourDs4"] as? String ?? ""
            settings.lookColourXb = a["colourXb"] as? String ?? ""
            settings.lookSkin = skin
            settings.lookSkinVersion = a["version"] as? Int ?? 0
            settings.shape = a["shape"] as? String ?? ""
            settings.supporterKey = a["supporterKey"] as? String ?? ""
            // A new key: its supporter's proof at once, for the heart in the next session
            LiveLooks.refreshSupporterProof()
            // Friends see the controller next to the name (AppModel tells them)
            DispatchQueue.main.async { NotificationCenter.default.post(name: .ctLookChanged, object: nil) }
            done(["ok": true])
        case "setPlate":
            settings.plate = String((a["id"] as? String ?? "").filter { ("a"..."z").contains($0) || $0 == "-" }.prefix(32))
            // Friends see it round the picture and in the name (AppModel tells them)
            DispatchQueue.main.async { NotificationCenter.default.post(name: .ctLookChanged, object: nil) }
            done(["ok": true])
        case "setEntrance":
            // From the next session on; "" for Pop in (Settings.ownEntrance() checks that it is one's own)
            settings.entrance = String((a["id"] as? String ?? "").filter { ("a"..."z").contains($0) || ("0"..."9").contains($0) || $0 == "-" }.prefix(32))
            done(["ok": true])
        case "emoteSettings":
            // Your style's Emotes: the packs one may send (by the proofs kept here), the one the keys and the wheel send
            // from, and the wheel on or off
            let packs = Emotes.packs(proofs: settings.proofs, seed: settings.installationSeed)
            done(["packs": packs, "pack": settings.emotePack, "wheel": settings.emoteWheel])
        case "emotePackFile":
            // A premium emote pack's pictures, motion and sounds: its file, fetched, checked and kept (Emotes), as the display's
            Emotes.wantPack(a["id"] as? String ?? "") { data in done(["ok": true, "data": data.base64EncodedString()]) }
        case "setEmotePack":
            let id = String((a["id"] as? String ?? "").filter { ("a"..."z").contains($0) || ("0"..."9").contains($0) || $0 == "-" }.prefix(32))
            settings.emotePack = id.isEmpty ? "free" : id
            DispatchQueue.main.async { NotificationCenter.default.post(name: .ctEmotesChanged, object: nil) }
            done(["ok": true])
        case "setEmoteWheel":
            settings.emoteWheel = a["on"] as? Bool ?? true
            DispatchQueue.main.async { NotificationCenter.default.post(name: .ctEmotesChanged, object: nil) }
            done(["ok": true])
        case "openSettings":
            // A link to another page of Settings (Controller skins' "Your style", and back)
            let page = String((a["page"] as? String ?? "").filter { ("a"..."z").contains($0) }.prefix(24))
            DispatchQueue.main.async { NotificationCenter.default.post(name: .ctSettingsGo, object: page) }
            done(["ok": true])
        case "entranceFile":
            // A premium entrance's drawings and sound for the stage: its file, fetched, checked and kept (Entrances)
            Entrances.want(a["id"] as? String ?? "") { data in done(["ok": true, "data": data.base64EncodedString()]) }
        case "setProofs":
            // With those kept: an answer the page got without the supporter key (a code redeemed) brings no supporter's proof
            let lines = (a["proofs"] as? [String] ?? []).filter { $0.hasPrefix("psrpt-o1.") }
            if !lines.isEmpty { settings.keepProofs(lines.joined(separator: "\n")) }
            done(["ok": true])
        case "redeemed":
            let ok = a["ok"] as? Bool ?? false
            let note = a["note"] as? String ?? ""
            DispatchQueue.main.async { [weak self] in self?.onRedeemed?(ok, note) }
            done(["ok": true])
        case "open":
            if let s = a["url"] as? String, s.hasPrefix("https://"), let url = URL(string: s) {
                DispatchQueue.main.async { UIApplication.shared.open(url) }
            }
            done(["ok": true])
        default:
            done(nil)
        }
    }

    /// To the looks server only: POST with a body, GET without; no page's Origin.
    private func fetch(_ address: String, body: String, done: @escaping (Int, Data) -> Void) {
        guard address.hasPrefix(Self.looksURL), let url = URL(string: address) else { return done(0, Data()) }
        var request = URLRequest(url: url, timeoutInterval: 20)
        request.setValue("ControlTogether-iOS", forHTTPHeaderField: "User-Agent")
        if !body.isEmpty {
            request.httpMethod = "POST"
            request.setValue("application/x-www-form-urlencoded", forHTTPHeaderField: "Content-Type")
            request.httpBody = Data(body.utf8)
        }
        URLSession.shared.dataTask(with: request) { data, response, _ in
            done((response as? HTTPURLResponse)?.statusCode ?? 0, data ?? Data())
        }.resume()
    }

    /// A skin's file: kept by its version, fetched when new, and only when it is the project's.
    private func skinFile(_ id: String, version: Int, done: @escaping ([String: Any]?) -> Void) {
        guard !id.isEmpty, id.allSatisfy({ $0.isLetter || $0.isNumber || $0 == "-" }) else { return done(["ok": false]) }
        let file = settings.skinFile(id, version: version)
        if let data = try? Data(contentsOf: file), AppSettings.skinOK(data) {
            return done(["ok": true, "data": data.base64EncodedString()])
        }
        let q = id.addingPercentEncoding(withAllowedCharacters: .alphanumerics) ?? id
        fetch("\(Self.looksURL)?v=1&skin=\(q)", body: "") { [settings] status, data in
            guard status == 200, AppSettings.skinOK(data) else { return done(["ok": false]) }
            let dir = file.deletingLastPathComponent()
            if let old = try? FileManager.default.contentsOfDirectory(atPath: dir.path) {
                for name in old where name.hasPrefix("\(id)-v") { try? FileManager.default.removeItem(at: dir.appendingPathComponent(name)) }
            }
            try? data.write(to: file)
            _ = settings
            done(["ok": true, "data": data.base64EncodedString()])
        }
    }
}

struct LooksView: UIViewRepresentable {
    let web: LooksWeb
    func makeUIView(context: Context) -> WKWebView {
        web.view.removeFromSuperview()
        return web.view
    }
    func updateUIView(_ uiView: WKWebView, context: Context) {}
}

// ------------------------------------------------------------------ Settings › Overlays

/// The display's options alone (web/hud.html?in=settings), as a page of Settings (SettingsWeb.swift), as the
/// desktop's page has them. They are kept where the display on the game picture reads them (the page's
/// storage); a session's display takes them at once (HudWeb.reload, the storage event).
final class OverlayOptionsWeb: NSObject, WKScriptMessageHandler {
    private let files = AppPageFiles()
    lazy var view: WKWebView = makeView(self, files: files, page: "hud.html?in=settings", clear: false)

    func close() {
        view.configuration.userContentController.removeScriptMessageHandler(forName: "ct")
        view.removeFromSuperview()
    }

    func userContentController(_ controller: WKUserContentController, didReceive message: WKScriptMessage) {}
}
