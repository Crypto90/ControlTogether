// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// What the session settings show over the game (SessionSettings.swift): the stop question of
// Closing the stream, one's own console's Reconnect by itself, On this device's note, and the
// controller's way around the session's menu (iOS moves no focus with a controller by itself).

import SwiftUI

// ==================================================================== the controller in the menu

/**
 The session's menu (a friend's, PlayView; one's own console's, ConsolePlayView) moved around with
 the controller as on the desktop: the D-pad or the left stick go from button to button, Cross
 presses, Circle goes back (AppModel.focusInput). Buttons take part with padFocus; a box over the
 menu (the stop question) is a layer above it.
 */
final class PadFocus: ObservableObject {
    static let shared = PadFocus()
    @Published private(set) var focused: String?
    private struct Item {
        var frame: CGRect
        var layer: Int
        var action: () -> Void
    }
    private var items: [String: Item] = [:]
    private var backs: [Int: () -> Void] = [:]

    func register(_ id: String, layer: Int, frame: CGRect, action: @escaping () -> Void) {
        items[id] = Item(frame: frame, layer: layer, action: action)
    }

    func unregister(_ id: String) {
        items[id] = nil
        if focused == id { focused = nil }
    }

    /// What Circle does on a layer (nil: nothing).
    func setBack(_ layer: Int, _ f: (() -> Void)?) { backs[layer] = f }

    private var top: Int { items.values.map(\.layer).max() ?? 0 }
    private var shown: [(id: String, frame: CGRect)] {
        let t = top
        return items.filter { $0.value.layer == t }.map { (id: $0.key, frame: $0.value.frame) }
    }

    /// The first button (top left) lit.
    func focusFirst() {
        focused = shown.min { a, b in abs(a.frame.minY - b.frame.minY) > 4 ? a.frame.minY < b.frame.minY : a.frame.minX < b.frame.minX }?.id
    }

    func clear() { focused = nil }

    /// That button lit (a box's primary answer, as the desktop's ring starts there; the stream menu's Back to game), if it is shown.
    func focus(_ id: String) {
        if items[id] != nil { focused = id } else { focusFirst() }
    }

    /// The controller is moving around now (something is lit).
    var active: Bool { focused != nil }

    /// To the nearest button that way (dx, dy: -1, 0 or 1).
    func move(_ dx: CGFloat, _ dy: CGFloat) {
        let list = shown
        guard let id = focused, let cur = list.first(where: { $0.id == id }) else { focusFirst(); return }
        var best: (id: String, score: CGFloat)?
        for item in list where item.id != cur.id {
            let ox = item.frame.midX - cur.frame.midX, oy = item.frame.midY - cur.frame.midY
            let along = ox * dx + oy * dy
            guard along > 4 else { continue }
            let score = along + (abs(ox * dy) + abs(oy * dx)) * 2
            if best == nil || score < best!.score { best = (item.id, score) }
        }
        if let best { focused = best.id }
    }

    func press() {
        guard let id = focused, let item = items[id], item.layer == top else { return }
        item.action()
    }

    func back() { backs[top]?() }
}

/// What a button does as it is drawn now (its words and what it captures change while it stays).
private final class PadAction {
    var run: () -> Void = {}
}

private struct PadFocusable: ViewModifier {
    let id: String
    let layer: Int
    /// The ring's corners: a pill's (nil) or a rounded box's.
    var radius: CGFloat? = nil
    let action: () -> Void
    @ObservedObject private var focus = PadFocus.shared
    @State private var latest = PadAction()

    func body(content: Content) -> some View {
        // A press with the controller does what a tap does now, not what it did when the button appeared
        latest.run = action
        let latest = self.latest
        let lit = focus.focused == id
        return content
            // PadFocusScroll keeps the lit one in sight by it
            .id(id)
            .overlay {
                if let radius {
                    RoundedRectangle(cornerRadius: radius + 4).stroke(Ct.focus, lineWidth: 2).padding(-4).opacity(lit ? 1 : 0).allowsHitTesting(false)
                } else {
                    Capsule().stroke(Ct.focus, lineWidth: 2.5).padding(-4).opacity(lit ? 1 : 0).allowsHitTesting(false)
                }
            }
            .background(GeometryReader { g in
                Color.clear
                    .onAppear { focus.register(id, layer: layer, frame: g.frame(in: .global)) { latest.run() } }
                    .onChange(of: g.frame(in: .global)) { focus.register(id, layer: layer, frame: $0) { latest.run() } }
            })
            .onDisappear { focus.unregister(id) }
    }
}

extension View {
    /// The controller reaches this button in the stream menu (PadFocus); `id` stays the same while its words change.
    func padFocus(_ id: String, layer: Int = 0, _ action: @escaping () -> Void) -> some View {
        modifier(PadFocusable(id: id, layer: layer, action: action))
    }

    /// The same with a rounded box's ring (`radius`: the control's own corners), as the desktop's focus ring.
    func padFocus(_ id: String, layer: Int = 0, radius: CGFloat, _ action: @escaping () -> Void) -> some View {
        modifier(PadFocusable(id: id, layer: layer, radius: radius, action: action))
    }
}

/// The app's button (`small`: the settings' smaller one), reached with the controller too.
struct PadButton: View {
    let title: String
    var primary = true
    var small = false
    let id: String
    var layer = 0
    let action: () -> Void

    init(_ title: String, primary: Bool = true, small: Bool = false, id: String, layer: Int = 0, action: @escaping () -> Void) {
        self.title = title
        self.primary = primary
        self.small = small
        self.id = id
        self.layer = layer
        self.action = action
    }

    var body: some View {
        Group {
            if small {
                Button(title, action: action).buttonStyle(SmallButton(primary: primary))
            } else {
                Button(title, action: action).buttonStyle(CtButtonStyle(primary: primary))
            }
        }
        .padFocus(id, layer: layer, action)
    }
}

/// A scrolling menu the controller moves around in (PadFocus): the lit button is kept in sight.
struct PadFocusScroll<Content: View>: View {
    @ObservedObject private var focus = PadFocus.shared
    private let content: Content

    init(@ViewBuilder content: () -> Content) {
        self.content = content()
    }

    var body: some View {
        ScrollViewReader { proxy in
            ScrollView { content }
                .onChange(of: focus.focused) { id in
                    guard let id else { return }
                    withAnimation(.easeOut(duration: 0.2)) { proxy.scrollTo(id) }
                }
        }
    }
}

// ==================================================================== Closing the stream

/**
 Closing the stream with Ask me (General › When a session ends): one's own console, or as a guest
 the host's where the host lets us decide (its Last one out may rest it). The desktop's
 SessionStopDialog: the session ends either way; Back keeps playing.
 */
struct StopAsk: Equatable {
    let guest: Bool
    let alone: Bool
    let hostName: String
    let consoleName: String
}

struct StopDialog: View {
    let ask: StopAsk
    let rest: () -> Void
    let leave: () -> Void
    let keepPlaying: () -> Void

    var body: some View {
        let host = ask.hostName
        let others = ask.guest && !ask.alone
        // In the desktop's box: the moon, the kicker, its words; the ×, Escape and Circle keep playing (Circle gives no answer here)
        CtDialogLayer(spec: DialogSpec(
            title: ask.guest ? (host.isEmpty ? "Put the host’s console into rest mode?" : "Put \(host)’s console into rest mode?")
                : "Put \(ask.consoleName) into rest mode?",
            text: !ask.guest ? "The session ends either way. In rest mode the console uses little power, and this app wakes it the next time you play."
                : ask.alone ? "You’re the last one here. Rest mode ends the session for \(host.isEmpty ? "the host" : host) too."
                : "That ends the session for everybody in the room. Just leave, and the others play on without you.",
            kind: others ? .warning : .question,
            kicker: ask.guest ? (host.isEmpty ? "Leaving the room" : "Leaving \(host)’s room") : "Ending the session",
            icon: "moon",
            primary: "Rest mode", onPrimary: rest,
            secondary: others ? "Just leave" : "Leave it on", onSecondary: leave,
            danger: others, onDismiss: keepPlaying, cancelIsSecondary: false, secondaryGlyph: false
        ), padLayer: 1)
    }
}

/// One's own console's Reconnect by itself: what it waits for, and Cancel (a guest's is the core's, PlayView's), as the
/// desktop's banner at the top of the game (StreamView's reconnectBanner).
struct ReconnectNote: View {
    let text: String
    let button: String
    let stop: () -> Void
    var body: some View {
        HStack(spacing: 10) {
            DotPulse()
            Text(text).font(Ct.font(14)).foregroundColor(.white).lineLimit(2)
            Button(button, action: stop)
                .font(Ct.font(13, .bold)).foregroundColor(.white)
                .padding(.horizontal, 12).frame(height: 28)
                .background(Capsule().fill(Color.white.opacity(0.12)))
                .buttonStyle(.plain)
                .keyboardShortcut(.cancelAction)
                .padding(.leading, 6)
        }
        .padding(.leading, 16).padding(.trailing, 8).frame(minHeight: 44)
        .background(Capsule().fill(Color(red: 0.04, green: 0.04, blue: 0.08).opacity(0.88)))
        .overlay(Capsule().stroke(Color.white.opacity(0.18), lineWidth: 1))
        .padding(.horizontal, 16)
        .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .top)
        .padding(.top, 20)
    }
}

/// The desktop's three dots that light one after the other (Connect.DotPulse): something is under way.
struct DotPulse: View {
    var color: Color = Ct.focus
    var body: some View {
        TimelineView(.animation) { t in
            let phase = (t.date.timeIntervalSinceReferenceDate / 1.2).truncatingRemainder(dividingBy: 1) * 3
            HStack(spacing: 5) {
                ForEach(0..<3, id: \.self) { i in
                    let d = (phase - Double(i) + 3).truncatingRemainder(dividingBy: 3)
                    let lit = d < 1 ? 1 - d * 0.6 : 0.35
                    Circle().fill(color).frame(width: 7, height: 7).opacity(lit).scaleEffect(0.8 + 0.2 * lit)
                }
            }
        }
    }
}

/**
 General › While streaming › On this device off, on one's own console or game computer: what it means
 here, over the black where the picture would be.
 */
struct PictureOffNote: View {
    let shared: Bool
    @ObservedObject private var settings = PlaySettings.shared

    init(shared: Bool) { self.shared = shared }

    var body: some View {
        let _ = settings.version
        let noPicture = PlaySettings.noPicture, noSound = PlaySettings.noSound
        if noPicture {
            ZStack {
                Color.black.ignoresSafeArea()
                VStack(spacing: 8) {
                    Text((noSound ? "The game is on your TV. This device sends your controller." : "The picture is switched off for this device.")
                         + (shared ? "\nFriends who join still get picture and sound." : ""))
                        .font(Ct.font(17, .semibold)).foregroundColor(Ct.text).multilineTextAlignment(.center)
                    Text("To get picture and sound back, switch them on under Settings › While streaming before you play.")
                        .font(Ct.font(12)).foregroundColor(Ct.textDim).multilineTextAlignment(.center)
                }
                .padding(24)
                .frame(maxWidth: 480)
            }
            .allowsHitTesting(false)
        } else if noSound {
            // Only the sound: a small note at the top, as the desktop's
            Text("Sound is switched off for this device").font(Ct.font(14, .semibold)).foregroundColor(.white)
                .padding(.horizontal, 14).padding(.vertical, 7)
                .background(Capsule().fill(Ct.card.opacity(0.9)))
                .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .top).padding(.top, 14)
                .allowsHitTesting(false)
        }
    }
}

/// Over everything (RootView): the stop question, one's own console's Reconnect by itself.
struct SessionOverlays: View {
    @EnvironmentObject var model: AppModel

    var body: some View {
        if let note = model.reconnectNote {
            ReconnectNote(text: note, button: "Cancel") { model.leaveConsole() }
        }
        if let ask = model.stopAsk {
            StopDialog(ask: ask, rest: { model.stopAnswered(rest: true) }, leave: { model.stopAnswered(rest: false) },
                       keepPlaying: { model.stopAsk = nil })
        }
    }
}
