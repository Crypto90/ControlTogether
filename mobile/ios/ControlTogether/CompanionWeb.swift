// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Settings › Companion (web/companionsettings.html, SettingsWeb.swift): the switch, the code to scan, who may do
// what and the devices let in, as the desktop's page. The code works only while the page is on the screen.

import UIKit
import WebKit

final class CompanionWeb: NSObject, WKScriptMessageHandler {
    private let files = AppPageFiles()
    private var ready = false
    private var on = true
    private(set) lazy var view: WKWebView = makeView(self, files: files, page: "companionsettings.html?in=settings", clear: false)

    override init() {
        super.init()
        _ = view
        AppCompanion.shared.setPage(self)
    }

    private func js(_ code: String) {
        if ready { view.evaluateJavaScript(code) }
    }

    func state(_ json: String) { js("ctCompanion.state(\(jsQuote(json)))") }

    /// On the screen, or the app is not: the code lives only that long.
    func shown(_ on: Bool) {
        self.on = on
        js("ctCompanion.shown(\(on))")
        // Its scripts rest with the app: said here too, not only by the page
        if !on { AppCompanion.shared.say(["do": "pairing", "on": false]) }
    }

    func close() {
        shown(false)
        view.configuration.userContentController.removeScriptMessageHandler(forName: "ct")
        view.removeFromSuperview()
        AppCompanion.shared.setPage(nil)
    }

    func userContentController(_ controller: WKUserContentController, didReceive message: WKScriptMessage) {
        guard let m = message.body as? [String: Any], let type = m["type"] as? String else { return }
        switch type {
        case "ready":
            ready = true
            js("ctCompanion.streamer(\(Streamer.shared.on))")
            state(AppCompanion.shared.stateJson)
            js("ctCompanion.shown(\(on))")
        case "companion":
            // Its switches as true and false, whatever the bridge made of them
            var said = m
            if m["on"] != nil { said["on"] = m["on"] as? Bool ?? false }
            AppCompanion.shared.say(said)
        case "copy":
            UIPasteboard.general.string = m["text"] as? String ?? ""
        case "share":
            share(m["text"] as? String ?? "")
        default:
            break
        }
    }

    private func share(_ text: String) {
        let vc = UIActivityViewController(activityItems: [text], applicationActivities: nil)
        guard let top = UIApplication.shared.connectedScenes.compactMap({ ($0 as? UIWindowScene)?.keyWindow }).first?.rootViewController else { return }
        var shown = top
        while let p = shown.presentedViewController { shown = p }
        vc.popoverPresentationController?.sourceView = shown.view
        vc.popoverPresentationController?.sourceRect = CGRect(x: shown.view.bounds.midX, y: shown.view.bounds.midY, width: 0, height: 0)
        shown.present(vc, animated: true)
    }
}
