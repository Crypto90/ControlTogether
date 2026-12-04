// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Keyboard & mouse (web/keys.html): the page's own dialog of that name, the desktop's settings page
// row by row, in a web view of its own as Controller skins'. What it sets is kept whole
// (AppSettings.keysJson) and handed to the app's keypad on each change (`onKeys`), so the keys and
// the mouse play as set at once, in a session too.

import SwiftUI
import WebKit

final class KeysWeb: NSObject, WKScriptMessageHandler {
    /// Each change, as the page's {type:'keys'} message (JSON).
    var onKeys: ((String) -> Void)?
    var onClose: (() -> Void)?
    private let files = AppPageFiles()
    private let settings: AppSettings
    /// "PS5", "PS4" or "Xbox": the controller its "Try it" picture shows.
    private let skin: String
    /// A page of the app's Settings (SettingsWeb.swift): its own title and Done give way to Settings'.
    private let inSettings: Bool
    lazy var view: WKWebView = makeView(self, files: files, page: inSettings ? "keys.html?in=settings" : "keys.html", clear: false)

    init(settings: AppSettings, skin: String, inSettings: Bool = false) {
        self.settings = settings
        self.skin = skin
        self.inSettings = inSettings
    }

    func close() {
        view.configuration.userContentController.removeScriptMessageHandler(forName: "ct")
        view.removeFromSuperview()
    }

    func userContentController(_ controller: WKUserContentController, didReceive message: WKScriptMessage) {
        guard let m = message.body as? [String: Any], let type = m["type"] as? String else { return }
        switch type {
        case "ready":
            // What was kept, or null: the page starts with the layout the app plays before anything is set
            let kept = settings.keysJson
            view.evaluateJavaScript("ctKeys.load(\(kept.isEmpty ? "null" : jsQuote(kept)), \(jsQuote(skin)))")
        case "keys":
            // The two switches as true and false, whatever the bridge made of them
            var keys = m
            keys["keyboard"] = m["keyboard"] as? Bool ?? true
            keys["mouseTouch"] = m["mouseTouch"] as? Bool ?? true
            guard JSONSerialization.isValidJSONObject(keys), let data = try? JSONSerialization.data(withJSONObject: keys),
                  let json = String(data: data, encoding: .utf8) else { return }
            settings.keysJson = json
            onKeys?(json)
        case "close":
            onClose?()
        default:
            break
        }
    }
}

/// The keys page filling the screen, over whatever is open.
struct KeysView: UIViewRepresentable {
    let web: KeysWeb
    func makeUIView(context: Context) -> WKWebView {
        web.view.removeFromSuperview()
        return web.view
    }
    func updateUIView(_ uiView: WKWebView, context: Context) {}
}
