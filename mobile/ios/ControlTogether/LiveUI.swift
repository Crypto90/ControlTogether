// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Going live on the screen, with the desktop's words (gui/src/qml/StreamMenuContent.qml, StreamView.qml):
// Go live in the session's menu, which opens the panel with every place (LivePanel.swift), the line of
// how it goes, Scenes and Alerts as the desktop's dock has them, "Viewers see: …" at the top while a
// scene is up. The stream's pages lie behind the game, where WebKit keeps drawing them for the stream
// (LivePicture draws each into its picture); the live settings come over everything.

import SwiftUI

/// Behind everything (RootView's first): the stream's pictures while live, and what plays for the stream.
struct LiveLayer: View {
    @EnvironmentObject var model: AppModel
    @Environment(\.displayScale) private var displayScale
    @ObservedObject private var live = LiveStream.shared

    var body: some View {
        GeometryReader { geo in
            ZStack {
                // Browser sources the settings alone show
                LiveHostedView(view: LiveWebPages.shared.back)
                ForEach(live.boards, id: \.self) { board in
                    // As large as its picture in the screen's own pixels, though an upright one does not fit on a phone held
                    // across: LivePicture draws it pixel by pixel then, and nobody sees it here
                    LiveHostedView(view: board)
                        .frame(width: board.stage.pixels.width / displayScale, height: board.stage.pixels.height / displayScale)
                        .allowsHitTesting(false)
                        .accessibilityHidden(true)
                }
            }
            .frame(width: geo.size.width, height: geo.size.height)
            .onAppear { live.viewSize = geo.size }
            .onChange(of: geo.size) { live.viewSize = $0 }
        }
        .ignoresSafeArea()
        .onAppear { live.model = model }
        .onReceive(model.$session) { s in DispatchQueue.main.async { live.setGuest(s) } }
        .onReceive(model.$consoleSession) { c in DispatchQueue.main.async { live.setConsole(c) } }
        .onReceive(model.$hostShare) { h in DispatchQueue.main.async { live.setHost(h) } }
        .onReceive(model.$hud) { _ in DispatchQueue.main.async { live.hudChanged() } }
    }
}

/// Over everything: the note of what viewers see, and the live settings page.
struct LiveTopLayer: View {
    @ObservedObject private var live = LiveStream.shared

    var body: some View {
        ZStack {
            if live.stage != nil && live.sceneShown != "game" {
                let name = LiveStream.scenes.first { $0.id == live.sceneShown }?.name ?? live.sceneShown
                Text("Viewers see: \(name)")
                    .font(Ct.font(14, .bold)).foregroundColor(Color(hex: 0xFDE4A8))
                    .padding(.horizontal, 20).frame(height: 40)
                    .background(Capsule().fill(Color(red: 14 / 255, green: 11 / 255, blue: 30 / 255).opacity(0.88)))
                    .overlay(Capsule().stroke(Color(red: 245 / 255, green: 185 / 255, blue: 66 / 255).opacity(0.55), lineWidth: 1))
                    .frame(maxHeight: .infinity, alignment: .top).padding(.top, 16)
                    .allowsHitTesting(false)
            }
            LiveChatBeside()
            if live.testing {
                ScrollView { LivePanelContent().padding(14) }.background(Ct.ground.ignoresSafeArea())
            }
            // A page of Settings (SettingsWeb.swift) is shown there
            if let page = live.settingsPage, !live.settingsEmbedded {
                LivePageView(page: page)
                    .ignoresSafeArea(edges: .bottom)
                    .background(Ct.ground.ignoresSafeArea())
            }
        }
    }
}

/// The viewers' chat: the right side of a wide screen, the part under the game's picture of an upright one.
private struct LiveChatBeside: View {
    @ObservedObject private var live = LiveStream.shared
    @Environment(\.ctScreen) private var screen

    var body: some View {
        if let page = live.chatPage, !live.chatWaits {
            let across = screen.width > screen.height
            LivePageView(page: page)
                .id(ObjectIdentifier(page))
                .frame(width: across ? LiveChatRoom.width(screen) : nil)
                // Upright the game lies in the middle of the screen, as wide as it is
                .frame(maxHeight: across ? .infinity : max(320, screen.height / 2 - screen.width * 9 / 32))
                .background(Ct.ground.ignoresSafeArea())
                .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: across ? .trailing : .bottom)
        }
    }
}

/// How much of the screen's right side the viewers' chat has: the game, its display and the touch buttons keep to the
/// rest, so nothing of them is ever under it.
enum LiveChatRoom {
    static func width(_ screen: CtScreen) -> CGFloat { min(420, max(300, screen.width * 0.42)) }
}

private struct BesideLiveChat: ViewModifier {
    @ObservedObject private var live = LiveStream.shared
    @Environment(\.ctScreen) private var screen
    func body(content: Content) -> some View {
        content.padding(.trailing, live.chatPage != nil && !live.chatWaits && screen.width > screen.height ? LiveChatRoom.width(screen) : 0)
    }
}

extension View {
    /// Leaves the room of the viewers' chat free.
    func besideLiveChat() -> some View { modifier(BesideLiveChat()) }
}

// MARK: - going live in the stream menu (StreamMenu.swift), as the desktop's top bar and dock

/// The desktop's badge's words: "LIVE 12:34 · 4.5 Mbps · 3 left out", "Going live…", …
private func liveLine(_ live: LiveStream) -> String {
    let s = live.stats
    switch live.state {
    case "live":
        let secs = (s["seconds"] as? NSNumber)?.intValue ?? 0
        var parts = ["LIVE \(secs / 60):\(String(format: "%02d", secs % 60))",
                     String(format: "%.1f Mbps", Double((s["kbps"] as? NSNumber)?.intValue ?? 0) / 1000)]
        let dropped = (s["dropped"] as? NSNumber)?.intValue ?? 0
        if dropped > 0 { parts.append("\(dropped) left out") }
        return parts.joined(separator: " · ")
    case "connecting": return "Going live…"
    case "reconnecting": return "Live: connecting again…"
    default:
        let error = s["error"] as? String ?? ""
        return "Not live: \(error.isEmpty ? "the stream stopped" : error)"
    }
}

/// Go live in the top bar, beside Back to game: opens and closes the panel with every place (LivePanel).
struct GoLivePill: View {
    @ObservedObject private var live = LiveStream.shared
    @ObservedObject private var panel = LivePanelState.shared
    var body: some View {
        TopPill(text: !live.live ? "Go live" : live.state == "live" ? "Live" : "Going live…", icon: "broadcast", danger: live.live,
                hint: live.live ? "Every place you stream to, and Stop" : "Streams what you see and hear", id: "menu.live") { panel.toggle() }
    }
}

/// On air (red), on its way (amber), or why it stopped: in the connection pill.
struct LiveBadge: View {
    @ObservedObject private var live = LiveStream.shared
    var body: some View {
        if live.live || live.state == "failed" {
            SmBadge(text: liveLine(live), tone: live.state == "live" ? .bad : .wait, dot: true)
        }
    }
}

/**
 Scenes and Alerts in the dock, as the desktop's: what viewers see instead of the game (Starting
 soon, Be right back…), the lobby's layout; Twitch's alerts and a pause. Only while the stream's page is there.
 */
struct LiveDockMenus: View {
    @ObservedObject private var live = LiveStream.shared

    var body: some View {
        if live.stage != nil {
            DockMenu(icon: "broadcast", text: "Scenes", checked: live.sceneShown != "game", id: "dock.scenes") {
                ForEach(LiveStream.scenes, id: \.id) { scene in
                    SmEntry(text: scene.id == "game" && live.talkOnly ? "Plain view" : scene.name, chosen: live.sceneChosen == scene.id,
                            id: "scene.\(scene.id)") { live.showScene(scene.id) }
                }
                if live.sceneChosen == "lobby" {
                    SmMenuLine()
                    SmEntry(text: "Grid", id: "scene.grid") { live.lobbyLayout("grid") }
                    SmEntry(text: "Who talks", id: "scene.talker") { live.lobbyLayout("talker") }
                }
                SmMenuLine()
                SmEntry(text: "Start the countdown again", icon: "refresh", id: "scene.countdown") { live.restartCountdown() }
            }
            if !LiveSettings.string("twitch/login").isEmpty {
                let waiting = ((live.alerts["waiting"] as? NSNumber)?.intValue ?? 0) + (live.alerts["current"] is [String: Any] ? 1 : 0)
                let paused = live.alerts["paused"] as? Bool ?? false
                DockMenu(icon: "heart", text: waiting > 0 ? "Alerts · \(waiting)" : "Alerts", checked: paused, id: "dock.alerts") {
                    let current = live.alerts["current"] is [String: Any]
                    let actions = (live.alerts["actions"] as? [String: Any])?["enabled"] as? Bool ?? false
                    SmEntry(text: "Skip this alert", icon: "forward", enabled: current, id: "alerts.skip") { live.alertCommand("skip") }
                    SmEntry(text: "Clear all (\(waiting))", icon: "trash", enabled: waiting > 0, id: "alerts.clear") { live.alertCommand("clear") }
                    SmEntry(text: paused ? "Show alerts again" : "Hold alerts for now", icon: paused ? "play" : "moon", id: "alerts.pause") {
                        live.alertCommand(paused ? "resume" : "pause")
                    }
                    if actions { SmEntry(text: "Stop viewer actions", icon: "close", id: "alerts.actions") { live.alertCommand("stopActions") } }
                    SmMenuLine()
                    SmEntry(text: "Test an alert", icon: "heart", id: "alerts.test") { live.testAlert() }
                }
            }
        }
    }
}
