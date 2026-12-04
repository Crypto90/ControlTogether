// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Going live on the screen, with the desktop's words (gui/src/qml/StreamMenuContent.qml,
// StreamView.qml, settings/StreamingPage.qml, settings/VoicePage.qml): Go live and Stop live in the
// session's menu with the line of how it goes, what is missing for a moment under the buttons,
// Scenes and Alerts as the desktop's dock has them, "Viewers see: …" at the top while a scene is up,
// and the entries in Settings. The stream's page lies behind the game, where WebKit keeps drawing it
// for the stream (LivePicture draws it into each picture); the live settings come over everything.

import SwiftUI

/// Behind everything (RootView's first): the stream's page while live, and what plays for the stream.
struct LiveLayer: View {
    @EnvironmentObject var model: AppModel
    @ObservedObject private var live = LiveStream.shared

    var body: some View {
        GeometryReader { geo in
            let w = min(geo.size.width, geo.size.height * 16 / 9)
            ZStack {
                if let stage = live.stage {
                    LivePageView(page: stage)
                        .frame(width: max(160, w), height: max(90, w * 9 / 16))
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
            // A page of Settings (SettingsWeb.swift) is shown there
            if let page = live.settingsPage, !live.settingsEmbedded {
                LivePageView(page: page)
                    .ignoresSafeArea(edges: .bottom)
                    .background(Ct.ground.ignoresSafeArea())
            }
        }
    }
}

/// Going live in the session's menu (a friend's session, one's own console or game computer, hosting it).
struct LiveMenuSection: View {
    @ObservedObject private var live = LiveStream.shared
    /// Closes the menu (a scene was chosen, the settings opened).
    var close: () -> Void = {}
    @State private var scenesOpen = false
    @State private var alertsOpen = false

    private var loggedIn: Bool { !LiveSettings.string("twitch/login").isEmpty }
    private var waiting: Int {
        let w = (live.alerts["waiting"] as? NSNumber)?.intValue ?? 0
        return w + (live.alerts["current"] is [String: Any] ? 1 : 0)
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 8) {
            if live.live || live.state == "failed" {
                HStack(spacing: 8) {
                    Circle().fill(live.state == "live" ? Ct.bad : Ct.wait).frame(width: 8, height: 8)
                    Text(line).font(Ct.font(13, .bold)).foregroundColor(live.state == "live" ? Ct.bad : Ct.wait).lineLimit(2)
                }
                .padding(.horizontal, 12).padding(.vertical, 6)
                .background(Capsule().fill((live.state == "live" ? Ct.bad : Ct.wait).opacity(0.14)))
            }
            Flow(spacing: 8) {
                Button(live.live ? "Stop live" : "Go live") {
                    if live.live { live.stop() } else { live.start() }
                }
                .buttonStyle(LiveButtonStyle(danger: live.live))
                .accessibilityHint("Streams what you see and hear to \(server)")
                if live.stage != nil {
                    Button("Scenes") { scenesOpen.toggle(); alertsOpen = false }
                        .buttonStyle(CtButtonStyle(primary: live.sceneShown != "game"))
                    if loggedIn {
                        Button(waiting > 0 ? "Alerts · \(waiting)" : "Alerts") { alertsOpen.toggle(); scenesOpen = false }
                            .buttonStyle(CtButtonStyle(primary: live.alerts["paused"] as? Bool ?? false))
                    }
                }
                Button("Live streaming") { close(); live.openSettings() }.buttonStyle(CtButtonStyle(primary: false))
            }
            if !live.problem.isEmpty {
                Text(live.problem).font(Ct.font(13, .bold)).foregroundColor(Color(hex: 0xFFC2D1))
                    .padding(.horizontal, 14).padding(.vertical, 8)
                    .background(RoundedRectangle(cornerRadius: 12).fill(Color(red: 14 / 255, green: 11 / 255, blue: 30 / 255).opacity(0.92)))
                    .overlay(RoundedRectangle(cornerRadius: 12).stroke(Color(red: 0.94, green: 0.27, blue: 0.43).opacity(0.55), lineWidth: 1))
            }
            if scenesOpen && live.stage != nil { scenesList }
            if alertsOpen && live.stage != nil { alertsList }
        }
        .padding(.top, 10)
    }

    private var server: String {
        LiveSettings.string("live/service") == "custom" ? LiveSettings.string("live/server") : "Twitch"
    }

    /// The desktop's badge: "LIVE 12:34 · 4.5 Mbps · 3 left out", "Going live…", …
    private var line: String {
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

    private var scenesList: some View {
        VStack(alignment: .leading, spacing: 2) {
            ForEach(LiveStream.scenes, id: \.id) { scene in
                entry(scene.id == "game" && live.talkOnly ? "Plain view" : scene.name, chosen: live.sceneChosen == scene.id) {
                    live.showScene(scene.id)
                    close()
                }
            }
            if live.sceneChosen == "lobby" {
                // The lobby's switch (the desktop's, in its head on the screen): the stream follows it
                Divider().background(Ct.line).padding(.vertical, 4)
                entry("Grid") { live.lobbyLayout("grid") }
                entry("Who talks") { live.lobbyLayout("talker") }
            }
            Divider().background(Ct.line).padding(.vertical, 4)
            entry("Start the countdown again") { live.restartCountdown() }
        }
        .padding(6)
        .background(RoundedRectangle(cornerRadius: 14).fill(Ct.popup))
        .overlay(RoundedRectangle(cornerRadius: 14).stroke(Ct.lineStrong, lineWidth: 1))
    }

    private var alertsList: some View {
        let paused = live.alerts["paused"] as? Bool ?? false
        let current = live.alerts["current"] is [String: Any]
        let actions = (live.alerts["actions"] as? [String: Any])?["enabled"] as? Bool ?? false
        return VStack(alignment: .leading, spacing: 2) {
            entry("Skip this alert", enabled: current) { live.alertCommand("skip") }
            entry("Clear all (\(waiting))", enabled: waiting > 0) { live.alertCommand("clear") }
            entry(paused ? "Show alerts again" : "Hold alerts for now") { live.alertCommand(paused ? "resume" : "pause") }
            if actions {
                entry("Stop viewer actions") { live.alertCommand("stopActions") }
            }
            Divider().background(Ct.line).padding(.vertical, 4)
            entry("Test an alert") { live.testAlert() }
        }
        .padding(6)
        .background(RoundedRectangle(cornerRadius: 14).fill(Ct.popup))
        .overlay(RoundedRectangle(cornerRadius: 14).stroke(Ct.lineStrong, lineWidth: 1))
    }

    private func entry(_ text: String, chosen: Bool = false, enabled: Bool = true, _ action: @escaping () -> Void) -> some View {
        Button(action: action) {
            HStack {
                Text(text).font(Ct.font(14, chosen ? .bold : .regular)).foregroundColor(enabled ? Ct.text : Ct.textDim)
                Spacer(minLength: 8)
                if chosen { Image(systemName: "checkmark").font(.system(size: 13, weight: .bold)).foregroundColor(Ct.focus) }
            }
            .padding(.horizontal, 10).padding(.vertical, 8)
            .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .disabled(!enabled)
    }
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

/// Go live (Stop live while live) in the top bar, beside Back to game.
struct GoLivePill: View {
    @ObservedObject private var live = LiveStream.shared
    var body: some View {
        let server = LiveSettings.string("live/service") == "custom" ? LiveSettings.string("live/server") : "Twitch"
        TopPill(text: live.live ? "Stop live" : "Go live", icon: "broadcast", danger: live.live,
                hint: "Streams what you see and hear to \(server)", id: "menu.live") {
            if live.live { live.stop() } else { live.start() }
        }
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

/// What is missing for going live, under the top bar for a moment.
struct LiveProblem: View {
    @ObservedObject private var live = LiveStream.shared
    var body: some View {
        if !live.problem.isEmpty {
            Text(live.problem).font(Ct.font(13, .bold)).foregroundColor(Color(hex: 0xFFC2D1))
                .padding(.horizontal, 14).padding(.vertical, 8)
                .background(RoundedRectangle(cornerRadius: 12).fill(Color(red: 14 / 255, green: 11 / 255, blue: 30 / 255).opacity(0.92)))
                .overlay(RoundedRectangle(cornerRadius: 12).stroke(Color(red: 0.94, green: 0.27, blue: 0.43).opacity(0.55), lineWidth: 1))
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

/// The desktop's pill: red while live ("danger"), quiet otherwise.
struct LiveButtonStyle: ButtonStyle {
    var danger = false
    func makeBody(configuration: Configuration) -> some View {
        HStack(spacing: 6) {
            Image(systemName: "dot.radiowaves.left.and.right").font(.system(size: 13, weight: .bold))
            configuration.label
        }
        .font(Ct.font(15, .bold))
        .foregroundColor(.white)
        .padding(.horizontal, 18)
        .padding(.vertical, 12)
        .background(Capsule().fill(danger ? AnyShapeStyle(Ct.bad) : AnyShapeStyle(Ct.cardHigh)))
        .overlay(Capsule().stroke(danger ? Color.clear : Ct.lineStrong, lineWidth: 1))
        .opacity(configuration.isPressed ? 0.8 : 1)
    }
}

/// In Settings: Live streaming (its six pages, livesettings.html). "When others go live › Leave me out of
/// their streams" is Voice & webcam's (GuestSettings.swift), one place for it as in the desktop's.
struct LiveSettingsGroups: View {
    var body: some View {
        VStack(alignment: .leading, spacing: 14) {
            group("Live streaming") {
                option("Live streaming", "Stream what you see and hear to Twitch, straight from this device, without OBS. Host and guests each go live on their own; everybody in the session sees who is live.") {
                    Button("Open") { LiveStream.shared.openSettings() }.buttonStyle(LiveSmallButton())
                }
            }
        }
    }

    private func group<Content: View>(_ title: String, @ViewBuilder _ content: () -> Content) -> some View {
        VStack(alignment: .leading, spacing: 0) {
            Text(title.uppercased()).font(Ct.font(12, .bold)).foregroundColor(Ct.heading).padding(.top, 8).padding(.bottom, 10)
            CtCard { content() }
        }
    }

    private func option<Control: View>(_ title: String, _ text: String, @ViewBuilder _ control: () -> Control) -> some View {
        VStack(alignment: .leading, spacing: 2) {
            Text(title).font(Ct.font(15, .semibold)).foregroundColor(Ct.text)
            Text(text).font(Ct.font(12)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true)
            control().padding(.top, 8)
        }
        .padding(.vertical, 6)
    }
}

private struct LiveSmallButton: ButtonStyle {
    func makeBody(configuration: Configuration) -> some View {
        configuration.label
            .font(Ct.font(14, .bold))
            .foregroundColor(.white)
            .padding(.horizontal, 14)
            .padding(.vertical, 8)
            .background(Capsule().fill(Ct.buttonGradient))
            .opacity(configuration.isPressed ? 0.8 : 1)
    }
}
