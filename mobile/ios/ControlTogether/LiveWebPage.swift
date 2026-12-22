// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// One browser source as it runs (docs/live-streaming.md): any web page at its own size in a web view, clear where the
// page is, as the desktop's gui/src/qml/scenes/WebPage.qml and WebPageEngine.qml. It never takes a touch, has nobody
// to ask (no permissions, dialogs, windows, files or downloads), and reaches nothing of the app: the one thing the app
// hears of it are the messages of web/js/live/pagesound.js, put into every frame before the page's own scripts (its
// sound; the core takes them apart, ctlive.h). Its address can hold a secret: it is never logged.

import UIKit
import WebKit

final class LiveWebPage: NSObject, WKNavigationDelegate, WKUIDelegate, WKScriptMessageHandler {
    let id: String
    let view: WKWebView
    /// "loading", "ready" or "failed", and why, in words.
    private(set) var state = "loading"
    private(set) var note = ""
    /// Why some of its sound cannot be had: "site" or "speech" (pagesound.js).
    private(set) var deaf = ""
    private(set) var title = ""
    /// How it goes or what it is called has changed.
    var onChange: (() -> Void)?
    /// A piece of its sound, as pagesound.js wrote it.
    var onSound: ((String) -> Void)?

    private var address = ""
    private var size = (width: 0, height: 0)
    private let density: CGFloat
    private var tries = 0
    private var later: Timer?
    private var titled: NSKeyValueObservation?
    private var notAPage = false

    /// A store of their own, not the app's; before iOS 17 there is none that can be kept, so it lasts until the app quits.
    private static let store: WKWebsiteDataStore = {
        if #available(iOS 17.0, *) { return WKWebsiteDataStore(forIdentifier: UUID(uuidString: "5F1C0E54-3B1B-4C2C-9B38-0E1E57A8C7D1")!) }
        return .nonPersistent()
    }()

    private static let scripts: String = ["pagephone", "pagesound"].map { name in
        LivePageFiles.bundleWeb.flatMap { try? String(contentsOf: $0.appendingPathComponent("js/live/\(name).js"), encoding: .utf8) } ?? ""
    }.joined(separator: "\n")

    /// `density`: the screen's pixels in a point. One of the page's pixels is one of the screen's.
    init(id: String, density: CGFloat) {
        self.id = id
        self.density = density
        let config = WKWebViewConfiguration()
        config.websiteDataStore = LiveWebPage.store
        config.mediaTypesRequiringUserActionForPlayback = []
        config.allowsInlineMediaPlayback = true
        config.allowsPictureInPictureMediaPlayback = false
        config.allowsAirPlayForMediaPlayback = false
        // Its own words about a phone's screen are taken as pagephone.js puts them
        config.defaultWebpagePreferences.preferredContentMode = .mobile
        view = WKWebView(frame: .zero, configuration: config)
        // Pages for a stream are made for a computer: the browser an iPad says it is
        let system = UIDevice.current.systemVersion.split(separator: ".").prefix(2).joined(separator: ".")
        view.customUserAgent = "Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/\(system) Safari/605.1.15"
        super.init()
        config.userContentController.add(self, name: "ctpage")
        view.isOpaque = false
        view.backgroundColor = .clear
        view.scrollView.backgroundColor = .clear
        view.scrollView.isScrollEnabled = false
        view.scrollView.contentInsetAdjustmentBehavior = .never
        view.isUserInteractionEnabled = false
        view.accessibilityElementsHidden = true
        view.allowsLinkPreview = false
        view.navigationDelegate = self
        view.uiDelegate = self
        titled = view.observe(\.title) { [weak self] v, _ in
            guard let self, let t = v.title, t != self.title else { return }
            self.title = t
            self.onChange?()
        }
    }

    /// The page and its size; another address is opened at once, another size only lays it out anew.
    func show(_ address: String, width: Int, height: Int) {
        if size != (width, height) {
            size = (width, height)
            view.bounds = CGRect(x: 0, y: 0, width: CGFloat(width) / density, height: CGFloat(height) / density)
            let call = "window.__ctPage && window.__ctPage(\(width), \(1 / Double(density)))"
            let scripts = view.configuration.userContentController
            scripts.removeAllUserScripts()
            scripts.addUserScript(WKUserScript(source: LiveWebPage.scripts + "\n" + call, injectionTime: .atDocumentStart, forMainFrameOnly: false))
            view.evaluateJavaScript(call)
        }
        guard address != self.address else { return }
        self.address = address
        tries = 0
        deaf = ""
        open()
    }

    private func open() {
        later?.invalidate()
        later = nil
        view.stopLoading()
        guard let url = URL(string: address) else { return tell("failed", "") }
        view.load(URLRequest(url: url))
    }

    /// Load again: from its server, not from what is kept of it.
    func again() {
        tries = 0
        deaf = ""
        if state == "ready", view.url?.scheme?.hasPrefix("http") == true {
            view.reloadFromOrigin()
        } else {
            open()
        }
        onChange?()
    }

    func close() {
        later?.invalidate()
        later = nil
        titled = nil
        onChange = nil
        onSound = nil
        view.navigationDelegate = nil
        view.uiDelegate = nil
        view.configuration.userContentController.removeScriptMessageHandler(forName: "ctpage")
        view.stopLoading()
        view.removeFromSuperview()
    }

    private func tell(_ state: String, _ note: String) {
        self.state = state
        self.note = note
        if state == "ready" { tries = 0 }
        if state == "failed" {
            // The network was away, or its server not up yet
            later?.invalidate()
            later = Timer.scheduledTimer(withTimeInterval: LiveSources.again(after: tries), repeats: false) { [weak self] _ in
                self?.tries += 1
                self?.open()
            }
        }
        onChange?()
    }

    // ---- its sound

    func userContentController(_ controller: WKUserContentController, didReceive message: WKScriptMessage) {
        // Those of the frames inside come through the page itself; anything else it says is its own business
        guard message.frameInfo.isMainFrame, let text = message.body as? String, text.hasPrefix("ctpage1|"), text.utf8.count < 100_000 else { return }
        if text.hasPrefix("ctpage1|d|") {
            let why = text.hasSuffix("|speech") ? "speech" : "site"
            guard deaf.isEmpty else { return }
            deaf = why
            onChange?()
        } else {
            onSound?(text)
        }
    }

    // ---- how its loading goes

    func webView(_ webView: WKWebView, didStartProvisionalNavigation navigation: WKNavigation!) {
        notAPage = false
        tell("loading", "")
    }

    func webView(_ webView: WKWebView, didFinish navigation: WKNavigation!) { tell("ready", "") }

    func webView(_ webView: WKWebView, didFailProvisionalNavigation navigation: WKNavigation!, withError error: Error) { failed(error) }
    func webView(_ webView: WKWebView, didFail navigation: WKNavigation!, withError error: Error) { failed(error) }

    private func failed(_ error: Error) {
        // Another address or Load again took its place
        if (error as NSError).domain == NSURLErrorDomain && (error as NSError).code == NSURLErrorCancelled { return }
        var words = notAPage ? "not a web page" : error.localizedDescription
        while words.hasSuffix(".") { words.removeLast() }
        tell("failed", words)
    }

    func webViewWebContentProcessDidTerminate(_ webView: WKWebView) { tell("failed", "The page crashed") }

    // ---- where it may go: web pages, here

    func webView(_ webView: WKWebView, decidePolicyFor action: WKNavigationAction, decisionHandler: @escaping (WKNavigationActionPolicy) -> Void) {
        let ok = action.targetFrame != nil && !action.shouldPerformDownload && LiveSources.mayOpen(action.request.url?.absoluteString ?? "")
        decisionHandler(ok ? .allow : .cancel)
    }

    func webView(_ webView: WKWebView, decidePolicyFor response: WKNavigationResponse, decisionHandler: @escaping (WKNavigationResponsePolicy) -> Void) {
        if response.isForMainFrame && !response.canShowMIMEType { notAPage = true }
        decisionHandler(response.canShowMIMEType ? .allow : .cancel)
    }

    /// A server's own certificate as the system judges it; no names and passwords.
    func webView(_ webView: WKWebView, didReceive challenge: URLAuthenticationChallenge,
                 completionHandler: @escaping (URLSession.AuthChallengeDisposition, URLCredential?) -> Void) {
        let server = challenge.protectionSpace.authenticationMethod == NSURLAuthenticationMethodServerTrust
        completionHandler(server ? .performDefaultHandling : .rejectProtectionSpace, nil)
    }

    // A page in a stream has nobody to ask (its alert(), confirm() and prompt() come back unanswered by themselves)

    func webView(_ webView: WKWebView, createWebViewWith configuration: WKWebViewConfiguration, for action: WKNavigationAction,
                 windowFeatures: WKWindowFeatures) -> WKWebView? { nil }

    func webView(_ webView: WKWebView, requestMediaCapturePermissionFor origin: WKSecurityOrigin, initiatedByFrame frame: WKFrameInfo,
                 type: WKMediaCaptureType, decisionHandler: @escaping (WKPermissionDecision) -> Void) { decisionHandler(.deny) }

    func webView(_ webView: WKWebView, requestDeviceOrientationAndMotionPermissionFor origin: WKSecurityOrigin, initiatedByFrame frame: WKFrameInfo,
                 decisionHandler: @escaping (WKPermissionDecision) -> Void) { decisionHandler(.deny) }
}
