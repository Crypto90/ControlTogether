// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// This week's look (web/looknotice.html, the desktop's WeeklyLookNotice.qml and LiveScenes' look of
// the week), as on Android (LooksNotice.kt): the page stays loaded while the app runs, a dot in the
// window while hidden (a page out of every window may have its timers stopped); it fetches the
// project's list 20 seconds after the start and every 6 hours, installs a supporter's new looks by
// themselves and says when a notice waits. The app lays it over the start screen once the notice
// may show: no session, no other question, the intro or another page; checked every 2 seconds.

import CTCore
import Combine
import SwiftUI
import UIKit
import WebKit

final class LooksNotice: NSObject, ObservableObject, WKScriptMessageHandler {
    static let shared = LooksNotice()

    /// A notice waits for the start screen.
    @Published private(set) var wanted = false
    /// The notice is up, over the start screen.
    @Published private(set) var showing = false
    /// This week's look for the start screen's "New this week" (looknotice.js tellWeek): nil for none.
    @Published private(set) var week: WeekLook?
    /// See it: Settings › Stream scenes at Look.
    var onSeeIt: (() -> Void)?
    /// Your name and picture, for the showcase (connect()).
    var me: () -> (String, Data?) = { ("", nil) }
    private let files = LivePageFiles()
    private var ready = false
    private var observer: NSObjectProtocol?

    lazy var view: WKWebView = {
        let config = WKWebViewConfiguration()
        config.setURLSchemeHandler(files, forURLScheme: "ctapp")
        config.userContentController.add(self, name: "ct")
        config.websiteDataStore = .default()
        let v = WKWebView(frame: CGRect(x: 0, y: 0, width: 1, height: 1), configuration: config)
        v.isOpaque = false
        v.backgroundColor = .clear
        v.scrollView.backgroundColor = .clear
        v.scrollView.isScrollEnabled = false
        v.scrollView.contentInsetAdjustmentBehavior = .never
        v.load(URLRequest(url: URL(string: "ctapp://app/looknotice.html")!))
        return v
    }()

    override init() {
        super.init()
        // Every change of the live settings, wherever it was made
        observer = NotificationCenter.default.addObserver(forName: LiveSettings.didChange, object: nil, queue: .main) { [weak self] _ in
            self?.pushSettings()
        }
    }

    private func js(_ code: String) {
        if ready { view.evaluateJavaScript(code) }
    }

    private func pushSettings() {
        if ready { view.evaluateJavaScript("ctLive.settings(\(liveJson(LiveSettings.all())))") }
    }

    /// "New this week" on the start screen: this week's look's window, at any time.
    func openWeek() {
        guard ready, !showing else { return }
        showing = true
        view.evaluateJavaScript("ctLive.lookWeekOpen()")
    }

    /// The start screen is free: the notice shows.
    func open() {
        showing = true
        view.evaluateJavaScript("ctLive.lookNoticeOpen()")
    }

    /// The app's own wishes for the looks, and where See it and Redeem a code lead (RootView).
    static func connect(_ model: AppModel) {
        LiveLooks.inSession = { [weak model] in
            guard let model else { return false }
            return model.session != nil || model.consoleSession != nil || model.hostShare != nil
        }
        LiveLooks.heldKinds = { [weak model] in
            guard let model, model.pads.kind != Int32(CT_CONTROLLER_NONE) else { return [] }
            return [Int(model.pads.kind)]
        }
        LiveLooks.openSkins = { [weak model] in
            LiveStream.shared.closeSettings()
            model?.openLooks()
            model?.looks?.showAtReady = "Bought on Ko-fi"
        }
        // Your name and picture for the showcase (looknotice.js asks with "me")
        shared.me = { [weak model] in (model?.name ?? "", model?.avatar) }
        shared.onSeeIt = {
            LiveStream.shared.openSettings()
            LiveStream.shared.settingsPage?.js("location.hash='#looks'")
        }
    }

    func userContentController(_ controller: WKUserContentController, didReceive message: WKScriptMessage) {
        guard let m = message.body as? [String: Any], let type = m["type"] as? String else { return }
        switch type {
        case "ready":
            ready = true
            pushSettings()
        case "set":
            guard let key = m["key"] as? String, !key.isEmpty else { return }
            LiveSettings.set(key, m["value"])
        case "look-notice-want":
            wanted = !(m["id"] as? String ?? "").isEmpty
        case "look-week":
            let id = m["id"] as? String ?? ""
            let picture = (m["preview"] as? Bool ?? false) ? LiveLooks.previewImage(id) : nil
            let skin = (m["skin"] as? String).flatMap { Data(base64Encoded: $0) }.flatMap { UIImage(data: $0) }
            week = id.isEmpty ? nil : WeekLook(id: id, name: m["name"] as? String ?? "", accent: m["accent"] as? String ?? "",
                                               noticed: m["noticed"] as? Bool ?? true, picture: picture, skin: skin)
        // The showcase: your name and picture, the looks' own nameplates, the look's premium emotes and
        // entrance to be seen (their files fetched and checked here, as for a session's display)
        case "me":
            let (name, avatar) = me()
            let picture = avatar.map { "data:image/jpeg;base64," + $0.base64EncodedString() } ?? ""
            js("ctLive.me(\(liveJson(["name": name.isEmpty ? "Player" : name, "avatar": picture])))")
        case "plates":
            guard let url = URL(string: LooksWeb.looksURL + "?v=1") else { break }
            URLSession.shared.dataTask(with: url) { [weak self] data, _, _ in
                guard let data, data.count <= 1024 * 1024, let text = String(data: data, encoding: .utf8) else { return }
                DispatchQueue.main.async { self?.js("ctLive.plates(\(jsQuote(text)))") }
            }.resume()
        case "emotePackWanted":
            if let pack = m["pack"] as? String {
                Emotes.wantPack(pack) { [weak self] data in self?.js("ctLive.emotePack(\(jsQuote(data.base64EncodedString())))") }
            }
        case "entranceWanted":
            if let entrance = m["entrance"] as? String {
                Entrances.want(entrance) { [weak self] data in self?.js("ctLive.entrance(\(jsQuote(data.base64EncodedString())))") }
            }
        case "look-notice-close":
            showing = false
        case "look-see":
            showing = false
            onSeeIt?()
        default:
            if type.hasPrefix("look") {
                _ = LiveLooks.handle(m) { [weak self] code in self?.view.evaluateJavaScript(code) }
            }
        }
    }
}

/// This week's look for the start screen's "New this week" (the desktop's WeekBanner.qml).
struct WeekLook: Equatable {
    let id: String
    let name: String
    /// "#rrggbb", or "" for the app's own colour.
    let accent: String
    /// Its window was seen here: the light rests.
    let noticed: Bool
    /// Its picture as the app keeps it, nil before it came; its controller skin at rest, nil without.
    let picture: UIImage?
    let skin: UIImage?

    var color: Color {
        let hex = accent.hasPrefix("#") ? String(accent.dropFirst()) : accent
        guard hex.count == 6, let v = UInt32(hex, radix: 16) else { return Ct.focus }
        return Color(hex: v)
    }
}

private struct LooksNoticeWeb: UIViewRepresentable {
    let view: WKWebView
    func makeUIView(context: Context) -> WKWebView {
        view.removeFromSuperview()
        return view
    }
    func updateUIView(_ uiView: WKWebView, context: Context) {}
}

/// This week's look's page: a dot while hidden, over everything while its notice shows.
struct LooksNoticeLayer: View {
    @ObservedObject private var notice = LooksNotice.shared
    /// The start screen with nothing over it, read at each check.
    let allowed: () -> Bool
    private let tick = Timer.publish(every: 2, on: .main, in: .common).autoconnect()

    var body: some View {
        GeometryReader { geo in
            LooksNoticeWeb(view: notice.view)
                .frame(width: notice.showing ? geo.size.width : 1, height: notice.showing ? geo.size.height : 1)
                .opacity(notice.showing ? 1 : 0.01)
        }
        .allowsHitTesting(notice.showing)
        .ignoresSafeArea()
        // As the desktop's Main.qml: every 2 seconds, while a notice waits, whether it may show now
        .onReceive(tick) { _ in
            if notice.wanted && !notice.showing && allowed() { notice.open() }
        }
    }
}
