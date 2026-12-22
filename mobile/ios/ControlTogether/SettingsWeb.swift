// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The pages of Settings whose content is one of the app's own web pages, shown as pages of Settings, as
// the desktop's Settings has them: under Settings' heading, beside its sidebar, with its search. Going
// live (web/livesettings.html: Live streaming, Stream scenes, Browser sources, Twitch, Alerts, Viewer
// actions, Twitch elements, one page for the seven), Controller skins (looks.html), Keyboard & mouse (keys.html), Friends &
// chats (friends.html, the Friends panel's settings), Overlays (hud.html, the display's options) and Companion
// (companionsettings.html). Each is asked for with ?in=settings (web/js/insettings.js): its own title, Done and tabs give way to
// Settings'. The app makes them (AppModel.settingsWeb), as on Android (ui/SettingsWeb.kt).

import SwiftUI
import WebKit

/// One of them, shown: its web view, and what lets it go once the page is left.
final class SettingsWeb {
    let view: WKWebView
    let release: () -> Void
    init(view: WKWebView, release: @escaping () -> Void) {
        self.view = view
        self.release = release
    }
}

/// The going-live pages and the part of livesettings.html each is (its hash).
let liveSettingsPages: [String: String] = [
    "live": "streaming", "scenes": "scenes", "sources": "sources", "twitch": "twitch", "chat": "chat",
    "alerts": "alerts", "actions": "actions", "elements": "elements",
]

/// Settings' pages that are web pages.
let settingsWebPages: Set<String> = Set(liveSettingsPages.keys).union(["skins", "style", "keyboard", "friends", "overlays", "companion"])

/// Made once Settings opens and let go as it closes: the going-live page, which its eight pages share (a page
/// of the eight to another only changes its hash). The others are made each time their page shows.
final class SettingsWebHolder: ObservableObject {
    private var live: SettingsWeb?

    func live(_ key: String, make: (String) -> SettingsWeb?) -> SettingsWeb? {
        if let live { return live }
        live = make(key)
        return live
    }

    func release() {
        live?.release()
        live = nil
    }
}

/// A web page as a page of Settings: the heading (only the title where the screen is short), then the page down to the bottom.
struct SettingsWebPage: View {
    @EnvironmentObject var model: AppModel
    @Environment(\.ctScreen) private var screen
    let def: SettingsPageDef
    let holder: SettingsWebHolder
    let start: CGFloat
    let gutter: CGFloat
    @State private var web: SettingsWeb?

    var body: some View {
        VStack(alignment: .leading, spacing: screen.short ? 8 : 12) {
            SettingsHeading(title: def.title, text: screen.short ? "" : def.text, short: screen.short)
            if let web {
                SettingsWebView(view: web.view)
                    .frame(maxWidth: .infinity, maxHeight: .infinity)
            } else {
                Spacer()
            }
        }
        .frame(maxWidth: 920, maxHeight: .infinity, alignment: .topLeading)
        .padding(.leading, start).padding(.trailing, gutter).padding(.top, screen.short ? 12 : 18)
        .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .topLeading)
        .onAppear {
            guard web == nil else { return }
            if let hash = liveSettingsPages[def.key] {
                web = holder.live(def.key) { model.settingsWeb($0) }
                // The going-live page made for another of the seven: on to this one
                LiveStream.shared.settingsPage?.js("location.hash='#\(hash)'")
            } else {
                web = model.settingsWeb(def.key)
            }
        }
        .onDisappear {
            if liveSettingsPages[def.key] == nil { web?.release() }
            web = nil
        }
    }
}

/// The page's web view in Settings: Settings' ground and its glow show through (the page's own ground is clear in Settings).
struct SettingsWebView: UIViewRepresentable {
    let view: WKWebView
    func makeUIView(context: Context) -> WKWebView {
        view.removeFromSuperview()
        view.isOpaque = false
        view.backgroundColor = .clear
        view.scrollView.backgroundColor = .clear
        return view
    }
    func updateUIView(_ uiView: WKWebView, context: Context) {}
}
