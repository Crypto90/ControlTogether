// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Going live from the stream menu, under its button, as the desktop's LivePanel.qml (and the Android
// app's ui/LivePanel.kt): every place of Settings › Live streaming with what it does right now, on and off
// one by one (also while live: the others go on), a new key pasted where one stopped working, and while live
// what viewers get of each picture, here instead of in a window of its own.

import SwiftUI

/// The panel in the stream menu: open or not.
final class LivePanelState: ObservableObject {
    static let shared = LivePanelState()
    /// The controller's layer of it (PadFocus), over the menu's and under its lists (SmPopups).
    static let layer = 1
    @Published private(set) var open = false

    func toggle() { if open { close() } else { show() } }

    /// With the menu: it opens by itself when a place of the running stream needs something, as the desktop's.
    func menuOpened() {
        let live = LiveStream.shared
        if live.live && live.placesNow.values.contains(where: \.dead) { show() }
    }

    func menuClosed() {
        open = false
        PadFocus.shared.setBack(LivePanelState.layer, nil)
    }

    private func show() {
        // The controller starts at Go live (or at Settings, while there is no place)
        let byPad = PadFocus.shared.active
        open = true
        PadFocus.shared.setBack(LivePanelState.layer) { [weak self] in self?.close() }
        if byPad { DispatchQueue.main.asyncAfter(deadline: .now() + 0.08) { PadFocus.shared.focus(LiveStream.shared.places.isEmpty ? "golive.settings" : "golive.go") } }
    }

    private func close() {
        let byPad = PadFocus.shared.active
        menuClosed()
        if byPad { DispatchQueue.main.asyncAfter(deadline: .now() + 0.08) { PadFocus.shared.focus("menu.live") } }
    }
}

/// Where it goes in the menu: under the ways out.
struct LivePanel: View {
    @ObservedObject private var panel = LivePanelState.shared
    @Environment(\.ctScreen) private var screen

    var body: some View {
        VStack(spacing: 0) {
            if panel.open {
                if screen.menuWide {
                    ViewThatFits(in: .vertical) {
                        LivePanelContent().padding(18)
                        PadFocusScroll { LivePanelContent().padding(18) }
                    }
                    .frame(maxWidth: 440, maxHeight: 600, alignment: .top)
                    .fixedSize(horizontal: false, vertical: true)
                    .modifier(LivePanelGround())
                } else {
                    LivePanelContent().padding(14).modifier(LivePanelGround())
                }
            }
        }
        .onAppear { panel.menuOpened() }
        .onDisappear { panel.menuClosed() }
    }
}

private struct LivePanelGround: ViewModifier {
    func body(content: Content) -> some View {
        content
            .background(RoundedRectangle(cornerRadius: 22).fill(Color(red: 14 / 255, green: 11 / 255, blue: 30 / 255).opacity(0.97)))
            .clipShape(RoundedRectangle(cornerRadius: 22))
            .overlay(RoundedRectangle(cornerRadius: 22).stroke(Ct.lineStrong, lineWidth: 1))
    }
}

struct LivePanelContent: View {
    @ObservedObject private var live = LiveStream.shared

    var body: some View {
        let places = live.places, on = places.filter(\.on)
        let onAir = on.filter { live.placesNow[$0.id]?.state == "live" }.count
        let to = LivePlaces.whereTo(places)
        VStack(alignment: .leading, spacing: 10) {
            HStack(spacing: 10) {
                Text(LivePlaces.title(state: live.state, live: live.live, on: on.count, onAir: onAir, to: to))
                    .font(Ct.font(18, .heavy)).foregroundColor(Ct.text).lineLimit(1).frame(maxWidth: .infinity, alignment: .leading)
                if live.live && onAir > 0 {
                    Text(LivePlaces.time((live.stats["seconds"] as? NSNumber)?.intValue ?? 0)).font(Ct.font(13)).foregroundColor(Ct.textDim)
                }
            }
            if places.isEmpty {
                Text("Say once where your stream goes: Twitch, YouTube, TikTok or another service, one or several at the same time.")
                    .font(Ct.font(14)).foregroundColor(Ct.textSoft).fixedSize(horizontal: false, vertical: true)
            }
            ForEach(places) { p in
                LivePlaceRow(place: p, now: live.live && p.on ? live.placesNow[p.id] : nil, live: live.live, keyAt: live.keys[p.id], onAir: onAir)
            }
            if live.live && live.stage != nil { LiveViewersChat() }
            if live.live { LivePreviews(there: Set(on.map(\.shape))) }
            if !live.problem.isEmpty {
                Text(live.problem).font(Ct.font(13, .bold)).foregroundColor(Sm.dangerText).fixedSize(horizontal: false, vertical: true)
            }
            HStack(spacing: 8) {
                LivePanelButton(text: "Settings", kind: places.isEmpty ? .primary : .ghost, small: false, id: "golive.settings") { live.openSettings() }
                Spacer(minLength: 0)
                if !places.isEmpty {
                    LivePanelButton(text: !live.live ? "Go live" : on.count > 1 ? "Stop all" : "Stop live", kind: live.live ? .danger : .primary, small: false,
                                    icon: "broadcast", enabled: live.live || !on.isEmpty, hint: live.live ? "" : "Streams what you see and hear to \(to)",
                                    id: "golive.go") {
                        if live.live { live.stop() } else { live.start() }
                    }
                }
            }
            .padding(.top, 2)
        }
        .frame(maxWidth: .infinity, alignment: .leading)
    }
}

/// One place: its picture's shape, what it does or needs, and what can be done about it.
private struct LivePlaceRow: View {
    let place: LivePlace
    let now: LivePlaceNow?
    let live: Bool
    let keyAt: Double?
    let onAir: Int
    /// What was wrong with what was pasted, for a moment.
    @State private var note = ""
    @State private var noted = 0

    var body: some View {
        let keySaved = keyAt != nil, dead = now?.dead == true
        let needs = LivePlaces.missing(place, keySaved: keySaved)
        let warns = dead || (place.on && !needs.isEmpty)
        let needsKey = LivePlaces.needsKey(place, now, live: live, keySaved: keySaved)
        // TikTok may want a new key for every stream: one from another day is said, and its page is a press away
        let tiktok = place.service == "tiktok"
        let oldKey = LivePlaces.oldKey(place, live: live, keySaved: keySaved, keyAt: keyAt ?? 0)
        HStack(spacing: 0) {
            let upright = place.shape == .upright
            RoundedRectangle(cornerRadius: 4).fill(place.on ? Ct.brandFrom.opacity(0.35) : Color.clear)
                .overlay(RoundedRectangle(cornerRadius: 4).strokeBorder(place.on ? Ct.nameFrom : Ct.textDim, lineWidth: 2))
                .frame(width: upright ? 16 : 28, height: upright ? 28 : 16).frame(width: 28)
                .accessibilityHidden(true)
            VStack(alignment: .leading, spacing: 2) {
                Text(place.name).font(Ct.font(15, .heavy)).foregroundColor(Ct.text).lineLimit(1)
                Text(note.isEmpty ? LivePlaces.line(place, now, needs: needs, onAir: onAir, oldKey: oldKey) : note).font(Ct.font(13)).lineLimit(4)
                    .foregroundColor(note.isEmpty && now?.state == "live" ? Ct.good : warns || !note.isEmpty ? Ct.wait : Ct.textDim)
                    .fixedSize(horizontal: false, vertical: true)
                if tiktok && (needsKey || oldKey) { LivePageLink(text: "Get it on TikTok", url: LivePlaces.tiktokPage, id: "golive.\(place.id).page") }
            }
            .frame(maxWidth: .infinity, alignment: .leading)
            .padding(.leading, 14).padding(.trailing, 10)
            if needsKey || oldKey {
                // TikTok gives a URL and a key: whichever was copied
                LivePanelButton(text: tiktok ? "Paste" : keySaved ? "Paste new key" : "Paste key", kind: needsKey ? .primary : .ghost,
                                hint: "The stream key you copied, for \(place.name)", id: "golive.\(place.id).paste") {
                    say(LiveStream.shared.paste(place.id, tiktok ? "any" : "key"))
                }
            } else if live {
                let does = dead ? "Try again" : place.on ? "Stop" : "Start"
                LivePanelButton(text: does, says: "\(does) \(place.name)", id: "golive.\(place.id).does") {
                    if dead { LiveStream.shared.retry(place.id) } else { LiveStream.shared.setPlaceOn(place.id, !place.on) }
                }
            }
            if !live {
                let turn = { LiveStream.shared.setPlaceOn(place.id, !place.on) }
                Button(action: turn) { SmSwitchLook(on: place.on).contentShape(Rectangle()) }
                    .buttonStyle(SmPress())
                    .accessibilityLabel("Stream to \(place.name)").accessibilityValue(place.on ? "On" : "Off")
                    .padFocus("golive.\(place.id).on", layer: LivePanelState.layer, turn)
                    .padding(.leading, 8)
            }
        }
        .padding(.leading, 14).padding(.trailing, 12).padding(.vertical, 10)
        .frame(minHeight: 60)
        .background(RoundedRectangle(cornerRadius: 16).fill(warns ? Ct.wait.opacity(0.08) : Color.white.opacity(0.04)))
        .overlay(RoundedRectangle(cornerRadius: 16).stroke(warns ? Ct.wait.opacity(0.6) : Ct.line, lineWidth: 1))
    }

    private func say(_ text: String) {
        note = text
        noted += 1
        let mine = noted
        DispatchQueue.main.asyncAfter(deadline: .now() + 8) { if noted == mine { note = "" } }
    }
}

/// The chat of every place in one, beside the game (LiveStream.openChat).
private struct LiveViewersChat: View {
    @ObservedObject private var live = LiveStream.shared

    var body: some View {
        let open = live.chatPage != nil
        HStack(spacing: 8) {
            VStack(alignment: .leading, spacing: 0) {
                Text("Chat").font(Ct.font(14, .heavy)).foregroundColor(Ct.text)
                Text("What viewers write, beside the game").font(Ct.font(12)).foregroundColor(Ct.textDim)
            }
            .frame(maxWidth: .infinity, alignment: .leading)
            LivePanelButton(text: open ? "Close" : "Open", kind: open ? .light : .ghost, icon: "chat", says: open ? "Close the chat" : "Open the chat",
                            id: "golive.chat") { if open { live.closeChat() } else { live.openChat() } }
        }
        .padding(.top, 2)
    }
}

/// What viewers get of each picture, drawn here while one is chosen.
private struct LivePreviews: View {
    /// The pictures the places take.
    let there: Set<LiveShape>
    @State private var chosen: LiveShape?
    @State private var picture: CGImage?

    var body: some View {
        let shown = chosen.flatMap { there.contains($0) ? $0 : nil }
        VStack(spacing: 10) {
            HStack(spacing: 8) {
                VStack(alignment: .leading, spacing: 0) {
                    Text("Preview").font(Ct.font(14, .heavy)).foregroundColor(Ct.text)
                    Text("What viewers get").font(Ct.font(12)).foregroundColor(Ct.textDim)
                }
                .frame(maxWidth: .infinity, alignment: .leading)
                ForEach(LiveShape.allCases.filter(there.contains), id: \.self) { shape in
                    let name = shape == .upright ? "Upright" : "Wide"
                    LivePanelButton(text: name, kind: shown == shape ? .light : .ghost, says: "Preview of the \(name.lowercased()) stream",
                                    id: "golive.preview.\(shape.rawValue)") { chosen = shown == shape ? nil : shape }
                }
            }
            if let shown {
                let upright = shown == .upright
                ZStack {
                    Color.black
                    if let picture { Image(decorative: picture, scale: 1).resizable().scaledToFit() }
                }
                .aspectRatio(upright ? 9 / 16 : 16 / 9, contentMode: .fit)
                .frame(height: upright ? 360 : nil)
                .clipShape(RoundedRectangle(cornerRadius: 10))
                .overlay(RoundedRectangle(cornerRadius: 10).stroke(Ct.lineStrong, lineWidth: 1))
                .accessibilityElement().accessibilityLabel("What viewers get")
                .task(id: shown) {
                    picture = nil
                    while !Task.isCancelled {
                        let next: CGImage? = await withCheckedContinuation { done in LiveStream.shared.preview(shown) { done.resume(returning: $0) } }
                        if Task.isCancelled { break }
                        if let next { picture = next }
                        try? await Task.sleep(nanoseconds: 80_000_000)
                    }
                }
            }
        }
        .padding(.top, 2)
    }
}

/// A page of a service, in the browser.
private struct LivePageLink: View {
    let text: String
    let url: String
    let id: String

    var body: some View {
        let open = { if let url = URL(string: url) { UIApplication.shared.open(url) } }
        Button(action: open) {
            HStack(spacing: 6) {
                Text(text).font(Ct.font(13, .bold)).foregroundColor(Ct.headingSoft)
                CtIcon(name: "external", color: Ct.headingSoft).frame(width: 13, height: 13)
            }
            .padding(.vertical, 4).contentShape(Rectangle())
        }
        .buttonStyle(SmPress())
        .accessibilityAddTraits(.isLink)
        .padFocus(id, layer: LivePanelState.layer, radius: 6, open)
    }
}

/// The panel's buttons, the desktop's PillButton (small in the rows).
private struct LivePanelButton: View {
    enum Kind { case ghost, primary, danger, light }
    let text: String
    var kind = Kind.ghost
    var small = true
    var icon: String?
    var enabled = true
    var says: String?
    var hint = ""
    let id: String
    let action: () -> Void

    var body: some View {
        let ink = kind == .danger ? Sm.dangerText : kind == .light ? Sm.onLight : Ct.text
        let run = { if enabled { action() } }
        Button(action: run) {
            HStack(spacing: 8) {
                if let icon { CtIcon(name: icon, color: ink).frame(width: 17, height: 17) }
                Text(text).font(Ct.font(small ? 13 : 14, .heavy)).foregroundColor(ink).lineLimit(1).fixedSize()
            }
            .padding(.horizontal, small ? 14 : 18).frame(height: small ? 34 : 42)
            .background(Capsule().fill(ground))
            .overlay(Capsule().stroke(kind == .danger ? Ct.bad.opacity(0.55) : kind == .ghost ? Sm.edgeStrong : Color.clear, lineWidth: 1))
            .contentShape(Capsule())
        }
        .buttonStyle(SmPress())
        .disabled(!enabled)
        .opacity(enabled ? 1 : 0.45)
        .accessibilityLabel(says ?? text)
        .accessibilityHint(hint)
        .padFocus(id, layer: LivePanelState.layer, run)
    }

    private var ground: AnyShapeStyle {
        switch kind {
        case .primary: return AnyShapeStyle(Ct.buttonGradient)
        case .danger: return AnyShapeStyle(Ct.bad.opacity(0.16))
        case .light: return AnyShapeStyle(Ct.text)
        case .ghost: return AnyShapeStyle(Color.white.opacity(0.06))
        }
    }
}
