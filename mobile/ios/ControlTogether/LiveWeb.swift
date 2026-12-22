// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The live pages in web views (web/js/live/bridge.js says how they and the app talk):
// live.html, the stream's picture over the game, while the player is live; livesettings.html, the
// settings of the desktop's eight pages (and livechat.html, the viewers' chat beside the game). They are served from the app's files at ctapp://app/, the
// same address as the display on the game picture (hud.html), so that the stream's display is laid
// out as the one on screen. Requests to Twitch go through here without a page's Origin, only to
// Twitch's own servers; secrets go to the keychain and never come back, except the Twitch login to
// the page that asks for it.

import CTCore
import SwiftUI
import UIKit
import UniformTypeIdentifiers
import WebKit

/// The pages' files: the app's (build/web) and what bridge.js lists besides them.
final class LivePageFiles: NSObject, WKURLSchemeHandler {
    static let types = ["html": "text/html", "js": "text/javascript", "css": "text/css", "svg": "image/svg+xml",
                        "png": "image/png", "jpg": "image/jpeg", "jpeg": "image/jpeg", "webp": "image/webp",
                        "woff2": "font/woff2", "ttf": "font/ttf", "otf": "font/otf", "json": "application/json",
                        "flac": "audio/flac", "mp3": "audio/mpeg", "ogg": "audio/ogg", "opus": "audio/ogg", "wav": "audio/wav"]

    /// A name a page may ask for: [A-Za-z0-9._-], 1 to 80 characters, never "..".
    static func safe(_ name: String) -> Bool {
        guard !name.isEmpty, name.count <= 80, !name.contains("..") else { return false }
        return name.unicodeScalars.allSatisfy { CharacterSet.alphanumerics.contains($0) && $0.isASCII || "._-".unicodeScalars.contains($0) }
    }

    /// Where the player's own files are kept (Application Support/live-own).
    static var ownFolder: URL {
        let base = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0]
        let dir = base.appendingPathComponent("live-own", isDirectory: true)
        try? FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true)
        return dir
    }

    static var bundleWeb: URL? { Bundle.main.url(forResource: "web", withExtension: nil) }

    /// The file behind one of the pages' addresses, or nil.
    static func resolve(_ path: String) -> (data: Data, mime: String)? {
        func mime(_ url: URL) -> String { types[url.pathExtension.lowercased()] ?? "application/octet-stream" }
        if path.hasPrefix("/look/") || path.hasPrefix("/scene/look/") {
            return LiveLooks.serve(path)
        }
        if path.hasPrefix("/own/") {
            let name = String(path.dropFirst(5))
            guard safe(name) else { return nil }
            let url = ownFolder.appendingPathComponent(name)
            guard let data = try? Data(contentsOf: url) else { return nil }
            return (data, mime(url))
        }
        guard let root = bundleWeb else { return nil }
        var relative = String(path.dropFirst())
        if path.hasPrefix("/twitch/") && path.hasSuffix(".svg") {
            let name = String(path.dropFirst(8))
            guard safe(name) else { return nil }
            relative = "live/obs/twitch/" + name
        } else if path == "/scene/logo.svg" {
            relative = "img/logo.svg"
        } else if path.hasPrefix("/sounds/") {
            let name = String(path.dropFirst(8))
            guard safe(name) else { return nil }
            relative = "live/sounds/" + name
        }
        if relative.isEmpty { relative = "livesettings.html" }
        let file = root.appendingPathComponent(relative).standardizedFileURL
        guard file.path.hasPrefix(root.standardizedFileURL.path), let data = try? Data(contentsOf: file) else { return nil }
        return (data, mime(file))
    }

    func webView(_ webView: WKWebView, start task: WKURLSchemeTask) {
        guard let url = task.request.url, let found = LivePageFiles.resolve(url.path.isEmpty ? "/" : url.path) else {
            task.didFailWithError(URLError(.fileDoesNotExist))
            return
        }
        let response = HTTPURLResponse(url: url, statusCode: 200, httpVersion: "HTTP/1.1",
                                       headerFields: ["Content-Type": found.mime, "Content-Length": String(found.data.count),
                                                      "Cache-Control": "no-store"])!
        task.didReceive(response)
        task.didReceive(found.data)
        task.didFinish()
    }

    func webView(_ webView: WKWebView, stop task: WKURLSchemeTask) {}
}

func liveQuote(_ s: String) -> String {
    let data = (try? JSONSerialization.data(withJSONObject: [s])) ?? Data("[\"\"]".utf8)
    let text = String(data: data, encoding: .utf8) ?? "[\"\"]"
    return String(text.dropFirst().dropLast())
}

func liveJson(_ o: Any) -> String {
    guard JSONSerialization.isValidJSONObject(o), let data = try? JSONSerialization.data(withJSONObject: o) else { return "null" }
    return String(data: data, encoding: .utf8) ?? "null"
}

/// A value of a page's message as JavaScript again, a word or a number too.
func liveScript(_ v: Any?) -> String {
    guard let v, !(v is NSNull), JSONSerialization.isValidJSONObject([v]), let data = try? JSONSerialization.data(withJSONObject: v, options: .fragmentsAllowed) else { return "null" }
    return String(data: data, encoding: .utf8) ?? "null"
}

/// One live page in its web view.
final class LivePage: NSObject, WKScriptMessageHandler, WKNavigationDelegate, UIDocumentPickerDelegate {
    /// `alerts`: a picture's alerts alone, over its web pages (LiveWebPages.swift); `chat`: the viewers' chat beside the game.
    enum Kind { case stage, settings, alerts, chat }
    let kind: Kind
    /// A message the app itself handles (LiveStream), after the bridge's own ones.
    var onMessage: (([String: Any]) -> Void)?
    private let files = LivePageFiles()
    private(set) var ready = false
    private var waiting: [String] = []
    private var pickId = 0

    lazy var view: WKWebView = {
        let config = WKWebViewConfiguration()
        config.setURLSchemeHandler(files, forURLScheme: "ctapp")
        config.userContentController.add(self, name: "ct")
        config.websiteDataStore = .default()
        config.mediaTypesRequiringUserActionForPlayback = []
        config.allowsInlineMediaPlayback = true
        let upright = shape == .upright
        let v = WKWebView(frame: CGRect(x: 0, y: 0, width: upright ? 360 : 640, height: upright ? 640 : 360), configuration: config)
        let clear = kind == .stage || kind == .alerts
        v.isOpaque = false
        v.backgroundColor = clear ? .clear : UIColor(red: 0x0C / 255, green: 0x0A / 255, blue: 0x1D / 255, alpha: 1)
        v.scrollView.backgroundColor = v.backgroundColor
        v.scrollView.contentInsetAdjustmentBehavior = clear ? .never : .automatic
        if clear {
            v.scrollView.isScrollEnabled = false
            v.isUserInteractionEnabled = false
        }
        v.navigationDelegate = self
        // A page of the app's Settings (SettingsWeb.swift): its own title, Done and tabs give way to Settings'
        let asks = (inSettings ? ["in=settings"] : []) + (clear && upright ? ["shape=upright"] : []) + (kind == .stage && follows ? ["follow=1"] : [])
        let query = asks.isEmpty ? "" : "?" + asks.joined(separator: "&")
        let at = openAt.isEmpty ? "" : "#" + openAt
        let file = kind == .stage ? "live.html" : kind == .alerts ? "livealertslayer.html" : kind == .chat ? "livechat.html" : "livesettings.html"
        v.load(URLRequest(url: URL(string: "ctapp://app/\(file)\(query)\(at)")!))
        return v
    }()
    private let inSettings: Bool
    /// The part it opens at (#streaming, #alerts, …).
    private let openAt: String

    /// A stage: the upright picture's page; the second of a stream that has both, which draws what the other says.
    let shape: LiveShape
    /// Its picture's size in pixels (LiveLayer shows the page as large).
    var pixels = CGSize(width: 1280, height: 720)
    private let follows: Bool

    init(_ kind: Kind, shape: LiveShape = .wide, follows: Bool = false, inSettings: Bool = false, hash: String = "") {
        self.kind = kind
        self.shape = shape
        self.follows = follows
        self.inSettings = inSettings
        self.openAt = hash
        super.init()
        LiveSettings.listen(self)
    }

    /// Gone: the page lets go of this object.
    func close() {
        view.configuration.userContentController.removeScriptMessageHandler(forName: "ct")
        view.stopLoading()
        view.removeFromSuperview()
    }

    /// Runs `code` in the page once it is up (queued until then, unless `queue` is false).
    func js(_ code: String, queue: Bool = true) {
        let run = { [self] in
            if ready { view.evaluateJavaScript(code) } else if queue { waiting.append(code) }
        }
        if Thread.isMainThread { run() } else { DispatchQueue.main.async(execute: run) }
    }

    /// ctLive.<name>(args…) with arguments already in JavaScript.
    func call(_ name: String, _ args: String..., queue: Bool = true) {
        js("ctLive.\(name)(\(args.joined(separator: ",")))", queue: queue)
    }

    func settings(_ all: [String: Any]) { call("settings", liveJson(all)) }

    // ---- the page's messages

    func userContentController(_ controller: WKUserContentController, didReceive message: WKScriptMessage) {
        guard let m = message.body as? [String: Any], let type = m["type"] as? String else { return }
        if type.hasPrefix("look") && LiveLooks.handle(m, reply: { [weak self] code in self?.js(code) }) { return }
        switch type {
        case "ready":
            ready = true
            settings(LiveSettings.all())
            waiting.forEach { view.evaluateJavaScript($0) }
            waiting.removeAll()
            onMessage?(m)
        case "set":
            guard let key = m["key"] as? String else { return }
            LiveSettings.set(key, m["value"])
        case "secret":
            let name = m["name"] as? String ?? ""
            let value = m["value"] as? String ?? ""
            DispatchQueue.global().async { LiveSettings.saveSecret(name, value) }
        case "secret-get":
            guard (m["name"] as? String) == "twitch" else { return }
            DispatchQueue.global().async { [weak self] in
                let text = LiveSettings.secret("twitch")
                let json = (text.data(using: .utf8).flatMap { try? JSONSerialization.jsonObject(with: $0) }).map(liveJson) ?? "null"
                self?.call("twitchToken", json)
            }
        case "http":
            forward(m)
        case "qr":
            let id = m["id"] as? Int ?? 0
            let text = m["text"] as? String ?? ""
            var out = [CChar](repeating: 0, count: 64 * 1024)
            let n = ct_qr_svg(text, &out, out.count)
            call("qr", String(id), liveQuote(n > 0 ? String(cString: out) : ""))
        case "open":
            open(m["url"] as? String ?? "")
        case "pick":
            pick(id: m["id"] as? Int ?? 0, kind: m["kind"] as? String ?? "")
        default:
            onMessage?(m)
        }
    }

    /// One request to Twitch's servers for the page, without its Origin.
    private func forward(_ m: [String: Any]) {
        let id = m["id"] as? Int ?? 0
        let address = m["url"] as? String ?? ""
        guard let url = URL(string: address), url.scheme == "https",
              url.host == "id.twitch.tv" || url.host == "api.twitch.tv" else {
            call("http", String(id), "0", liveQuote(""))
            return
        }
        var request = URLRequest(url: url, timeoutInterval: 20)
        request.httpMethod = (m["method"] as? String ?? "GET").uppercased()
        for (k, v) in m["headers"] as? [String: Any] ?? [:] {
            let lower = k.lowercased()
            if lower == "origin" || lower == "referer" || lower == "cookie" { continue }
            request.setValue("\(v)", forHTTPHeaderField: k)
        }
        if let body = m["body"] as? String, !body.isEmpty, request.httpMethod != "GET" {
            request.httpBody = Data(body.utf8)
        }
        let config = URLSessionConfiguration.ephemeral
        config.httpCookieAcceptPolicy = .never
        config.httpShouldSetCookies = false
        URLSession(configuration: config).dataTask(with: request) { [weak self] data, response, _ in
            let status = (response as? HTTPURLResponse)?.statusCode ?? 0
            let text = data.flatMap { String(data: $0, encoding: .utf8) } ?? ""
            self?.call("http", String(id), String(status), liveQuote(text))
        }.resume()
    }

    /// Twitch's pages (logging in at twitch.tv/activate, the dashboard), YouTube Studio, TikTok's LIVE page, TikNova and Ko-fi, in the browser.
    private func open(_ address: String) {
        guard let url = URL(string: address), url.scheme == "https", let host = url.host?.lowercased() else { return }
        let allowed = host == "twitch.tv" || host.hasSuffix(".twitch.tv") || host == "ko-fi.com" || host.hasSuffix(".ko-fi.com")
            || host == "studio.youtube.com" || address == LivePlaces.tiktokPage || address == LivePlaces.tiknova
        guard allowed else { return }
        DispatchQueue.main.async { UIApplication.shared.open(url) }
    }

    // ---- the system's file picker: the file is copied into the app's own storage

    private func pick(id: Int, kind: String) {
        pickId = id
        let types: [UTType]
        switch kind {
        case "sound", "music": types = [.audio]
        default: types = [.data]
        }
        let picker = UIDocumentPickerViewController(forOpeningContentTypes: types, asCopy: true)
        picker.delegate = self
        picker.allowsMultipleSelection = false
        guard let top = LivePage.topController() else {
            call("picked", String(id), "null")
            return
        }
        top.present(picker, animated: true)
    }

    static func topController() -> UIViewController? {
        let scenes = UIApplication.shared.connectedScenes.compactMap { $0 as? UIWindowScene }
        var top = scenes.flatMap { $0.windows }.first { $0.isKeyWindow }?.rootViewController
        while let next = top?.presentedViewController { top = next }
        return top
    }

    func documentPicker(_ controller: UIDocumentPickerViewController, didPickDocumentsAt urls: [URL]) {
        let id = pickId
        guard let url = urls.first else { call("picked", String(id), "null"); return }
        let shown = url.lastPathComponent
        // A name of our own: letters, digits, . _ -, and not one that is there already
        var base = String(shown.unicodeScalars.map { CharacterSet.alphanumerics.contains($0) && $0.isASCII || "._-".unicodeScalars.contains($0) ? Character($0) : "-" })
        base = String(base.drop(while: { $0 == "." }).suffix(60))
        if base.isEmpty { base = "file" }
        var name = base
        var n = 1
        let folder = LivePageFiles.ownFolder
        while FileManager.default.fileExists(atPath: folder.appendingPathComponent(name).path) {
            n += 1
            name = "\(n)-\(base)"
        }
        do {
            try FileManager.default.copyItem(at: url, to: folder.appendingPathComponent(name))
            call("picked", String(id), liveJson(["ref": "own:\(name)", "name": shown]))
        } catch {
            call("picked", String(id), "null")
        }
    }

    func documentPickerWasCancelled(_ controller: UIDocumentPickerViewController) {
        call("picked", String(pickId), "null")
    }

    // ---- the page itself

    func webView(_ webView: WKWebView, decidePolicyFor action: WKNavigationAction, decisionHandler: @escaping (WKNavigationActionPolicy) -> Void) {
        // Only the app's own files; a link out goes nowhere here
        decisionHandler(action.request.url?.scheme == "ctapp" || action.request.url?.scheme == "about" ? .allow : .cancel)
    }

    func webViewWebContentProcessDidTerminate(_ webView: WKWebView) {
        // Its drawing process gave up (memory): the page starts again
        ready = false
        webView.reload()
    }
}

/// A live page in SwiftUI (the settings over everything; the stage behind the game).
struct LivePageView: UIViewRepresentable {
    let page: LivePage
    func makeUIView(context: Context) -> WKWebView {
        page.view.removeFromSuperview()
        return page.view
    }
    func updateUIView(_ uiView: WKWebView, context: Context) {}
}
