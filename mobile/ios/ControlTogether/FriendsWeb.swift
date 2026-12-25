// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Friends, chats, groups, plans and statuses: the page's friends panel (web/friends.html, packed
// into the app) in one web view that lives as long as the app, so that counts and messages keep
// coming. Its requests to the friends server go through here, without a page's Origin, as the
// desktop app's do.

import CTCore
import SwiftUI
import UIKit
import WebKit

final class FriendsWeb: NSObject, WKScriptMessageHandler, WKURLSchemeHandler, WKNavigationDelegate, UIDocumentPickerDelegate,
                        UIAdaptivePresentationControllerDelegate {
    var onJoin: ((String) -> Void)?
    var onCount: ((Int) -> Void)?
    var onEvent: ((String) -> Void)?
    var onClose: (() -> Void)?
    var onReady: (() -> Void)?
    /// Open the gift: (code, message id); redeem it on the Controller skins page and answer with giftOpened().
    var onGift: ((String, String) -> Void)?
    /// Where an opened gift is used (Controller skins).
    var onGiftUse: (() -> Void)?
    /// This installation's owner token for the looks server (its linked Ko-fi purchases, docs/kofi-link.md).
    var ownerToken: (() -> String)?
    /// This installation's key (its seed), which signs Bring your friends' vouch (ct_vouch_sign).
    var installationSeed: (() -> Data?)?
    private static let page = URL(string: "ctapp://app/friends.html")!
    private(set) var ready = false
    private(set) var secure = false

    lazy var view: WKWebView = {
        let config = WKWebViewConfiguration()
        config.setURLSchemeHandler(self, forURLScheme: "ctapp")
        config.userContentController.add(self, name: "ct")
        config.websiteDataStore = .default()
        // No panel shows it most of the time: its timers and messages go on all the same (iOS 16: rest())
        if #available(iOS 17.0, *) { config.preferences.inactiveSchedulingPolicy = .none }
        let v = WKWebView(frame: .zero, configuration: config)
        v.isOpaque = false
        v.backgroundColor = UIColor(red: 0x0C / 255, green: 0x0A / 255, blue: 0x1D / 255, alpha: 1)
        v.scrollView.contentInsetAdjustmentBehavior = .never
        v.navigationDelegate = self
        v.load(URLRequest(url: FriendsWeb.page))
        return v
    }()

    func start() {
        rest()
        if #unavailable(iOS 17.0) {
            // No window yet as the app starts, or another one later
            front = NotificationCenter.default.addObserver(forName: UIApplication.didBecomeActiveNotification, object: nil, queue: .main) { [weak self] _ in self?.rest() }
        }
        // While the app is in the background, iOS's look goes through this page (FriendsNotify)
        FriendsNotify.shared.live = self
    }

    private var front: NSObjectProtocol?
    /// Where it waits: nothing to see, to touch or to be read out.
    private lazy var corner: UIView = {
        let c = UIView(frame: CGRect(x: 0, y: 0, width: 1, height: 1))
        c.clipsToBounds = true
        c.isUserInteractionEnabled = false
        c.accessibilityElementsHidden = true
        return c
    }()

    /// No panel shows the page. iOS 16 stops a web view that is in no window: there it waits in a corner of the window,
    /// a point large and behind everything, until a panel takes it again.
    func rest() {
        let v = view
        if #available(iOS 17.0, *) { return }
        guard v.window == nil, let window = LivePage.topController()?.view.window else { return }
        window.insertSubview(corner, at: 0)
        v.removeFromSuperview()
        v.frame = corner.bounds
        corner.addSubview(v)
    }

    /// A look at the inboxes now (FriendsNotify, in the background): what came comes as events;
    /// `done` once it is through, false if the page did not answer in time. Awaited, so that WebKit
    /// keeps the page's process going in the background meanwhile.
    func check(timeout: TimeInterval, done: @escaping (Bool) -> Void) {
        guard ready else { return done(false) }
        let once = Once()
        let finish = { (ok: Bool) in if once.first() { done(ok) } }
        // The Objective-C call: the Swift one (with a Result) is in WebKit's Swift library
        // (libswiftWebKit), which the simulator's iOS did not have, so the app did not even start
        view.__callAsyncJavaScript("await ctFriends.check(); return true", arguments: [:], inFrame: nil, in: .page) { _, error in
            finish(error == nil)
        }
        DispatchQueue.main.asyncAfter(deadline: .now() + timeout) { finish(false) }
    }

    func show(chat: String = "") { js("ctFriends.show(\(quote(chat)))") }
    /// Settings › Friends & chats: the panel's settings alone, as a page of Settings (SettingsWeb.swift); false: as before.
    func settings(_ on: Bool) {
        inSettings = on
        js("ctFriends.settings(\(on))")
    }
    private var inSettings = false
    func showLink(_ link: String) { js("ctFriends.showLink(\(quote(link)))") }
    func setProfile(name: String, avatar: Data?) {
        js("ctFriends.setProfile(\(quote(name)), \(quote(avatar?.base64EncodedString() ?? "")))")
    }
    /// One's controller as friends see it next to the name (AppSettings.ownPad), or none.
    func setPad(_ pad: PadLook?) { js("ctFriends.setPad(\(pad?.jsonText ?? "null"))") }
    /// One's nameplate as friends see it round the picture and in the name ("" for none).
    func setPlate(_ id: String) { js("ctFriends.setPlate(\"\(id.filter { ("a"..."z").contains($0) || $0 == "-" })\")") }
    /// Bring your friends: some time in a session with these players (their names).
    func played(_ names: [String], ms: Int) {
        let list = (try? JSONSerialization.data(withJSONObject: names)).flatMap { String(data: $0, encoding: .utf8) } ?? "[]"
        js("ctFriends.played(\(list), \(ms))")
    }
    /// In a friend's session (the game's name, or empty), or in none (nil).
    func setPlaying(_ game: String?) { js("ctFriends.setPlaying(\(game.map { quote($0) } ?? "null"))") }
    /// What we do, as the status says it ("Playing Astro Bot on PS5"), "" for nothing.
    func setActivity(_ text: String) { js("ctFriends.setActivity(\(quote(text)))") }
    /// Hosting: the session's card as friends see it (HostShare.friendsCard), or nil when it ends.
    func setHosting(_ card: [String: Any]?) {
        let json = card.flatMap { try? JSONSerialization.data(withJSONObject: $0) }.map { String(decoding: $0, as: UTF8.self) } ?? "null"
        js("ctFriends.setHosting(\(json))")
    }

    /// What the app says before the page is up waits for it (opening Friends at the start, the profile).
    private var waiting: [String] = []
    /// Counts the page's starts: an answer to one that is gone is not for the next, which numbers its requests anew.
    private var pages = 0

    private func js(_ code: String) {
        DispatchQueue.main.async { [self] in
            if ready { view.evaluateJavaScript(code) } else { waiting.append(code) }
        }
    }

    private func quote(_ s: String) -> String {
        let data = (try? JSONSerialization.data(withJSONObject: [s])) ?? Data("[\"\"]".utf8)
        let text = String(data: data, encoding: .utf8) ?? "[\"\"]"
        return String(text.dropFirst().dropLast())
    }

    // ---- the panel's messages

    func userContentController(_ controller: WKUserContentController, didReceive message: WKScriptMessage) {
        guard let m = message.body as? [String: Any], let type = m["type"] as? String else { return }
        switch type {
        case "ready":
            ready = true
            waiting.forEach { view.evaluateJavaScript($0) }
            waiting.removeAll()
            secure = m["secure"] as? Bool ?? false
            NSLog("ControlTogether friends: ready, secure context %@", secure ? "yes" : "no")
            onReady?()
        case "fetch":
            forward(id: m["id"] as? Int ?? 0, url: m["url"] as? String ?? "", body: m["body"] as? String ?? "",
                    get: (m["method"] as? String) == "GET", binary: m["binary"] as? Bool ?? false)
        case "gift":
            onGift?(m["code"] as? String ?? "", m["id"] as? String ?? "")
        case "giftuse":
            onGiftUse?()
        case "plateArtWanted":
            // What decorates a nameplate's ring (a friend's, a gift's, the shop's): its file, checked here (Plates)
            Plates.wanted(m) { [weak self] data in
                guard let self else { return }
                self.js("ctFriends.plateArt && ctFriends.plateArt(\(self.quote(data)))")
            }
        case "identity":
            js("ctIdentityDone(\(m["id"] as? Int ?? 0), \(quote(ownerToken?() ?? "")))")
        case "vouch":
            // Bring your friends: only an invite code is signed (ct_vouch_sign checks it)
            var inst = [CChar](repeating: 0, count: 64), sig = [CChar](repeating: 0, count: 128)
            var ok: Int32 = 0
            if let seed = installationSeed?(), seed.count == 32 {
                ok = seed.withUnsafeBytes { ct_vouch_sign($0.bindMemory(to: UInt8.self).baseAddress, m["r"] as? String ?? "", &inst, inst.count, &sig, sig.count) }
            }
            js("ctVouchDone(\(m["id"] as? Int ?? 0), \(quote(ok != 0 ? String(cString: inst) : "")), \(quote(ok != 0 ? String(cString: sig) : "")))")
        case "open":
            // A link outside (Ko-fi, to buy a gift): https only
            if let s = m["url"] as? String, s.hasPrefix("https://"), let url = URL(string: s) {
                UIApplication.shared.open(url)
            }
        case "join":
            let invite = (m["invite"] as? String).flatMap { $0.isEmpty ? nil : $0 } ?? (m["web"] as? String ?? "")
            onJoin?(invite)
        case "count":
            if let on = m["on"] as? Bool { FriendsNotify.shared.friendsOn(on) }
            onCount?(m["news"] as? Int ?? 0)
        case "event":
            // Not in front: iOS's notification instead of the notice on the screen
            if FriendsNotify.shared.fromPage(m) { break }
            let name = m["name"] as? String ?? ""
            switch m["kind"] as? String ?? "" {
            case "request": onEvent?("\(name) would like to be your friend")
            case "hosting": onEvent?("\(name) is hosting" + ((m["title"] as? String).map { $0.isEmpty ? "" : ": \($0)" } ?? ""))
            default: onEvent?("\(name): \(m["text"] as? String ?? "")")
            }
        case "save-file":
            saveFile(id: m["id"] as? Int ?? 0, name: m["name"] as? String ?? "", text: m["text"] as? String ?? "")
        case "close":
            onClose?()
        default:
            break
        }
    }

    /// What redeeming a gift's code said (LooksWeb.redeem): its card shows it, and its giver hears it was opened.
    func giftOpened(id: String, ok: Bool, note: String) {
        js("ctFriends.giftOpened(\(quote(id)), \(ok), \(quote(note)))")
    }

    // ---- A backup of the friends (Friends & chats › Backup): the system's window to save the file, which the page
    // calls saved only once iOS says so. Restoring needs nothing here: the web view chooses files by itself

    /// The page's number for the backup being saved, and the folder its file waits in.
    private var backup: (id: Int, folder: URL)?

    private func saveFile(id: Int, name: String, text: String) {
        backupDone("cancelled")
        let folder = FileManager.default.temporaryDirectory.appendingPathComponent("backup-\(UUID().uuidString)", isDirectory: true)
        let file = folder.appendingPathComponent((name as NSString).lastPathComponent)
        backup = (id, folder)
        guard (try? FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)) != nil,
              (try? Data(text.utf8).write(to: file)) != nil, let top = LivePage.topController() else { return backupDone("failed") }
        let picker = UIDocumentPickerViewController(forExporting: [file], asCopy: true)
        picker.delegate = self
        picker.presentationController?.delegate = self
        top.present(picker, animated: true) { [weak self] in self?.js("ctFileSaved(\(id), \"open\")") }
    }

    /// The page hears how it went, once; the file's copy here goes.
    private func backupDone(_ state: String) {
        guard let b = backup else { return }
        backup = nil
        try? FileManager.default.removeItem(at: b.folder)
        js("ctFileSaved(\(b.id), \"\(state)\")")
    }

    func documentPicker(_ controller: UIDocumentPickerViewController, didPickDocumentsAt urls: [URL]) {
        backupDone(urls.isEmpty ? "failed" : "saved")
    }

    func documentPickerWasCancelled(_ controller: UIDocumentPickerViewController) { backupDone("cancelled") }

    /// The window swiped down: closed too.
    func presentationControllerDidDismiss(_ presentationController: UIPresentationController) { backupDone("cancelled") }

    /// One request to the friends server (or the looks server, for gifts): a form, as the page's client
    /// writes it, or a GET; binary: the bytes as base64 too (a look's preview, a skin's file).
    private func forward(id: Int, url: String, body: String, get: Bool = false, binary: Bool = false) {
        guard url.hasPrefix("https://"), let u = URL(string: url) else {
            js("ctFetchDone(\(id), 0, \"\", \"\")")
            return
        }
        var request = URLRequest(url: u, timeoutInterval: 15)
        request.httpMethod = get ? "GET" : "POST"
        request.setValue("ControlTogether-iOS", forHTTPHeaderField: "User-Agent")
        if !get {
            request.setValue("application/x-www-form-urlencoded", forHTTPHeaderField: "Content-Type")
            request.httpBody = Data(body.utf8)
        }
        let page = pages
        URLSession.shared.dataTask(with: request) { [weak self] data, response, _ in
            guard let self else { return }
            let status = (response as? HTTPURLResponse)?.statusCode ?? 0
            let bytes = data ?? Data()
            let ok = (200..<300).contains(status)
            let base64 = binary && ok && bytes.count <= 2 * 1024 * 1024 ? bytes.base64EncodedString() : ""
            let text = binary && ok ? "" : String(data: bytes.prefix(512 * 1024), encoding: .utf8) ?? ""
            let answer = "ctFetchDone(\(id), \(status), \(self.quote(text)), \(self.quote(base64)))"
            DispatchQueue.main.async { if self.pages == page { self.js(answer) } }
        }.resume()
    }

    // ---- the page's files, from the app

    func webView(_ webView: WKWebView, start task: WKURLSchemeTask) {
        guard let url = task.request.url, let root = Bundle.main.url(forResource: "web", withExtension: nil) else {
            task.didFailWithError(URLError(.fileDoesNotExist))
            return
        }
        let path = url.path.isEmpty || url.path == "/" ? "/friends.html" : url.path
        let file = root.appendingPathComponent(String(path.dropFirst())).standardizedFileURL
        guard file.path.hasPrefix(root.standardizedFileURL.path), let data = try? Data(contentsOf: file) else {
            task.didFailWithError(URLError(.fileDoesNotExist))
            return
        }
        let types = ["html": "text/html", "js": "text/javascript", "css": "text/css", "svg": "image/svg+xml",
                     "png": "image/png", "jpg": "image/jpeg", "woff2": "font/woff2", "ttf": "font/ttf", "json": "application/json"]
        let mime = types[file.pathExtension.lowercased()] ?? "application/octet-stream"
        let response = HTTPURLResponse(url: url, statusCode: 200, httpVersion: "HTTP/1.1",
                                       headerFields: ["Content-Type": mime, "Content-Length": String(data.count)])!
        task.didReceive(response)
        task.didReceive(data)
        task.didFinish()
    }

    func webView(_ webView: WKWebView, stop task: WKURLSchemeTask) {}

    /// A link in a chat opens outside, never in here.
    func webView(_ webView: WKWebView, decidePolicyFor action: WKNavigationAction, decisionHandler: @escaping (WKNavigationActionPolicy) -> Void) {
        if let url = action.request.url, url.scheme != "ctapp" {
            UIApplication.shared.open(url)
            decisionHandler(.cancel)
        } else {
            decisionHandler(.allow)
        }
    }

    /// iOS ended the page's process (memory, a crash): the page starts again, and onReady tells it what the app knows.
    /// Settings' page of it is there again; an open panel closes, as on Android.
    func webViewWebContentProcessDidTerminate(_ webView: WKWebView) {
        NSLog("ControlTogether friends: iOS ended the page's process, it starts again")
        ready = false
        pages += 1
        if inSettings { waiting.append("ctFriends.settings(true)") } else { onClose?() }
        // A moment later: ended again and again, it does not start in a row
        DispatchQueue.main.asyncAfter(deadline: .now() + 1) { [weak self] in self?.view.load(URLRequest(url: FriendsWeb.page)) }
    }
}

/// The web view on screen: the whole screen at the start, beside the game on a wide screen in a session.
struct FriendsView: UIViewRepresentable {
    let web: FriendsWeb
    func makeUIView(context: Context) -> WKWebView {
        web.view.removeFromSuperview()
        return web.view
    }
    func updateUIView(_ uiView: WKWebView, context: Context) {}
    func makeCoordinator() -> FriendsWeb { web }
    /// The panel closed: the page goes on out of sight, unless another place (Settings) has it by now.
    static func dismantleUIView(_ uiView: WKWebView, coordinator: FriendsWeb) {
        // Once it is out of the window
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.3) { coordinator.rest() }
    }
}

/**
 Friends, chats, groups and plans, as the desktop's panel (FriendsPanel.qml): at the right, 460 wide, over whatever
 is open (the start page, a friend's session, one's own console, hosting), the rest dimmed; a tap there, the panel's ×
 or Escape close it. Under 720 wide (an iPhone, a narrow Split View) it fills the screen. A keyboard's arrows move
 through its buttons and fields (web/js/friendsapp.js).
 */
struct FriendsPanelLayer: View {
    let web: FriendsWeb
    let close: () -> Void
    @State private var shown = false

    var body: some View {
        GeometryReader { geo in
            let side = geo.size.width >= 720
            ZStack(alignment: .trailing) {
                if side {
                    Color(red: 4 / 255, green: 3 / 255, blue: 12 / 255).opacity(0.55).ignoresSafeArea()
                        .opacity(shown ? 1 : 0)
                        .onTapGesture(perform: close)
                }
                FriendsView(web: web)
                    .frame(width: side ? 460 : geo.size.width)
                    .background(Ct.ground.ignoresSafeArea())
                    // The desktop's fine line along its left edge
                    .overlay(alignment: .leading) { if side { Rectangle().fill(Ct.lineStrong).frame(width: 1).ignoresSafeArea() } }
                    .ignoresSafeArea(edges: .bottom)
                    .offset(x: shown || !side ? 0 : 115)
                    .opacity(shown || !side ? 1 : 0.4)
            }
            .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .trailing)
        }
        .onAppear { withAnimation(.easeOut(duration: 0.18)) { shown = true } }
    }
}
