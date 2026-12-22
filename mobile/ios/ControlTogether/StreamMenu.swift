// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The stream menu as the desktop's (gui/src/qml/StreamMenuContent.qml with PlayTogetherBar.qml), one
// for every session: a friend's (PlayView), one's own console or game computer and sharing it
// (ConsolePlayView, HostRoom.swift), the same as the Android app's (ui/StreamMenu.kt). On a wide
// screen (CtScreen.menuWide) it frames the game: the top bar with the connection and the ways out,
// the room panel at the right, the dock at the bottom. Under that (an iPhone, Split View, any short
// screen) the desktop's narrow form: one panel at the side, the whole height, with the same parts.
// Each role shows only what it has. The controller moves around all of it (PadFocus).

import SwiftUI
import UIKit

/// The menu's own colours, the desktop's (StreamMenuContent.qml, PlayTogetherBar.qml).
enum Sm {
    static let scrim = Color(red: 6 / 255, green: 4 / 255, blue: 16 / 255)
    static let panel = Color(red: 16 / 255, green: 13 / 255, blue: 34 / 255).opacity(0.96)
    static let dock = Color(red: 14 / 255, green: 11 / 255, blue: 30 / 255).opacity(0.92)
    static let pill = Color(red: 14 / 255, green: 11 / 255, blue: 30 / 255).opacity(0.88)
    static let edge = Color.white.opacity(0.10)
    static let edgeStrong = Color.white.opacity(0.12)
    static let soft = Color(hex: 0xCDB6FF)
    static let dimText = Color(hex: 0xD9D5F2)
    static let dangerText = Color(hex: 0xFFC2D1)
    static let tile = Color(hex: 0x141126)
    static let onLight = Color(hex: 0x2A1366)
    static let track = Color(hex: 0x3A3458)
    static let brand = Color(hex: 0x8C52FF)
    static let purple = Color(red: 122 / 255, green: 60 / 255, blue: 245 / 255)

    /// One colour per place in the session, the same in the panel, the chat and on the game picture.
    private static let slots: [UInt32] = [0xB18CFF, 0x00F2FF, 0x34D399, 0xF472B6, 0xFBBF24, 0x60A5FA, 0xFB923C, 0xA3E635, 0xE879F9]
    static func slot(_ s: Int) -> Color { Color(hex: slots[((s % slots.count) + slots.count) % slots.count]) }

    /// The app's version, for the line over the dock.
    static var version: String { Bundle.main.infoDictionary?["CFBundleShortVersionString"] as? String ?? "" }
}

/// What else goes back to the game, on Back to game's cap: B on a controller, Esc on a keyboard.
func menuCap(padInUse: Bool) -> String? { padInUse ? "B" : nil }

/// Who makes this, quietly above the dock (the desktop's line).
func madeByLine() -> String { "ControlTogether \(Sm.version) · powered by GamerNova.net" }

/// A press that dims, for the menu's own controls.
struct SmPress: ButtonStyle {
    func makeBody(configuration: Configuration) -> some View {
        configuration.label.opacity(configuration.isPressed ? 0.75 : 1)
    }
}

extension View {
    /// Where this is on the screen, kept in `rect` (a list opens beside it).
    func globalFrame(_ rect: Binding<CGRect>) -> some View {
        background(GeometryReader { g in
            Color.clear
                .onAppear { rect.wrappedValue = g.frame(in: .global) }
                .onChange(of: g.frame(in: .global)) { rect.wrappedValue = $0 }
        })
    }
}

// MARK: - lists that open beside what opened them (the desktop's menus), reached with the controller too

/**
 The menus of the stream menu (the dock's, a player's, Invite, the chat's reactions): one at a time,
 drawn over everything by SmPopupHost (RootView), beside what opened it; the controller moves in it
 (PadFocus layer 2), Circle or a tap beside it closes it and the controller goes back to its opener.
 */
final class SmPopups: ObservableObject {
    static let shared = SmPopups()
    static let layer = 2

    struct Popup: Identifiable {
        let id = UUID()
        let anchor: CGRect
        let above: Bool
        let content: AnyView
        let returnTo: String?
        let onClose: (() -> Void)?
    }

    @Published private(set) var current: Popup?

    func show<V: View>(from anchor: CGRect, above: Bool = false, returnTo: String? = nil, onClose: (() -> Void)? = nil,
                       @ViewBuilder _ content: () -> V) {
        let byPad = PadFocus.shared.active
        current?.onClose?()
        current = Popup(anchor: anchor, above: above, content: AnyView(VStack(alignment: .leading, spacing: 0) { content() }), returnTo: returnTo,
                        onClose: onClose)
        PadFocus.shared.setBack(Self.layer) { [weak self] in self?.close() }
        if byPad { DispatchQueue.main.asyncAfter(deadline: .now() + 0.08) { PadFocus.shared.focusFirst() } }
    }

    func close() {
        guard let c = current else { return }
        let byPad = PadFocus.shared.active
        current = nil
        PadFocus.shared.setBack(Self.layer, nil)
        c.onClose?()
        if byPad, let back = c.returnTo { PadFocus.shared.focus(back) }
    }
}

/// Where the open list is drawn: over everything, beside what opened it, inside the screen.
struct SmPopupHost: View {
    @ObservedObject private var popups = SmPopups.shared

    var body: some View {
        GeometryReader { geo in
            if let p = popups.current {
                let origin = geo.frame(in: .global).origin
                ZStack(alignment: .topLeading) {
                    Color.black.opacity(0.001).contentShape(Rectangle()).onTapGesture { popups.close() }
                    PopupPlacement(anchor: p.anchor.offsetBy(dx: -origin.x, dy: -origin.y), above: p.above) {
                        p.content
                            .padding(6)
                            .background(RoundedRectangle(cornerRadius: 16).fill(Ct.popup))
                            .overlay(RoundedRectangle(cornerRadius: 16).stroke(Ct.lineStrong, lineWidth: 1))
                            .shadow(color: .black.opacity(0.45), radius: 18, y: 8)
                    }
                }
                .id(p.id)
            }
        }
        .ignoresSafeArea()
        .allowsHitTesting(popups.current != nil)
    }
}

/// Places a list beside its anchor (above it where asked and there is room), inside the screen.
private struct PopupPlacement: Layout {
    let anchor: CGRect
    let above: Bool

    func sizeThatFits(proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) -> CGSize {
        proposal.replacingUnspecifiedDimensions()
    }

    func placeSubviews(in bounds: CGRect, proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) {
        guard let v = subviews.first else { return }
        let ideal = v.sizeThatFits(.unspecified)
        let w = min(ideal.width, bounds.width - 16, 380)
        let h = min(v.sizeThatFits(ProposedViewSize(width: w, height: nil)).height, bounds.height - 16)
        let x = min(max(8, anchor.minX), bounds.width - w - 8)
        let roomAbove = anchor.minY - 8
        let roomBelow = bounds.height - anchor.maxY - 8
        let up = above ? (roomAbove >= h || roomAbove > roomBelow) : (roomBelow < h && roomAbove > roomBelow)
        let y = min(max(8, up ? anchor.minY - h - 6 : anchor.maxY + 6), bounds.height - h - 8)
        v.place(at: CGPoint(x: bounds.minX + x, y: bounds.minY + y), proposal: ProposedViewSize(width: w, height: h))
    }
}

/// A line of a menu: an icon, the text, a softer line under it, a tick for the one chosen; red for removing.
struct SmEntry: View {
    let text: String
    var detail = ""
    var icon: String?
    var chosen = false
    var danger = false
    var enabled = true
    /// A press closes the list first (no: it stays open, a choice among several).
    var closes = true
    let id: String
    let action: () -> Void

    var body: some View {
        Button(action: run) {
            HStack(spacing: 10) {
                if let icon {
                    CtIcon(name: icon, color: danger ? Color(hex: 0xFF8FA8) : chosen ? Sm.soft : Ct.textSoft).frame(width: 17, height: 17)
                }
                VStack(alignment: .leading, spacing: 1) {
                    HStack(spacing: 10) {
                        // A long one (an invite's) goes on in a second line on a narrow iPhone
                        Text(text).font(Ct.font(14, danger || chosen ? .bold : .semibold))
                            .foregroundColor(danger ? Color(hex: 0xFFB3C4) : Ct.text).lineLimit(2)
                            .fixedSize(horizontal: false, vertical: true)
                        if chosen { CtIcon(name: "check", color: Sm.soft).frame(width: 15, height: 15) }
                    }
                    if !detail.isEmpty {
                        Text(detail).font(Ct.font(12)).foregroundColor(Ct.textSoft).fixedSize(horizontal: false, vertical: true)
                    }
                }
                Spacer(minLength: 0)
            }
            .padding(.leading, 10).padding(.trailing, 16).padding(.vertical, 7)
            .frame(minWidth: 200, minHeight: detail.isEmpty ? 38 : 52, alignment: .leading)
            .frame(maxWidth: .infinity, alignment: .leading)
            .background(RoundedRectangle(cornerRadius: 10).fill(chosen ? Color.white.opacity(0.05) : Color.clear))
            .contentShape(Rectangle())
        }
        .buttonStyle(SmPress())
        .disabled(!enabled)
        .opacity(enabled ? 1 : 0.45)
        .padFocus(id, layer: SmPopups.layer, radius: 10, run)
    }

    private func run() {
        guard enabled else { return }
        if closes { SmPopups.shared.close() }
        action()
    }
}

struct SmMenuLine: View {
    var body: some View { Rectangle().fill(Ct.line).frame(height: 1).padding(.vertical, 4).padding(.horizontal, 6) }
}

// MARK: - the top bar

/// What the connection pill says: where, and whether it waits (amber, pulsing) or plays (green).
struct ConnectionInfo {
    let text: String
    var waiting = false
    /// The bit rate and the loss while connected; nil leaves them out.
    var mbps: Double?
    var loss: Double?
    /// Frames dropped here.
    var dropped = 0
}

/// A badge's tone, as the desktop's C.Badge: its ground, its text, its dot.
enum SmTone {
    case good, wait, neutral, play, bad
    var ground: Color {
        switch self {
        case .good: return Color(hex: 0x34D399).opacity(0.12)
        case .wait: return Color(hex: 0xF5B942).opacity(0.12)
        case .neutral: return Color.white.opacity(0.08)
        case .play: return Color(hex: 0x00F2FF).opacity(0.11)
        case .bad: return Color(hex: 0xF0466E).opacity(0.14)
        }
    }
    var text: Color {
        switch self {
        case .good: return Color(hex: 0x9FF0CC)
        case .wait: return Color(hex: 0xFBD98C)
        case .neutral: return Color(hex: 0xE7E4FA)
        case .play: return Color(hex: 0x9EF7FF)
        case .bad: return Color(hex: 0xFFC2D1)
        }
    }
    var dot: Color {
        switch self {
        case .good: return Ct.good
        case .wait: return Ct.wait
        case .neutral: return Color(hex: 0xE7E4FA)
        case .play: return Ct.focus
        case .bad: return Ct.bad
        }
    }
}

struct SmBadge: View {
    let text: String
    let tone: SmTone
    var dot = false
    var body: some View {
        HStack(spacing: 6) {
            if dot { Circle().fill(tone.dot).frame(width: 7, height: 7) }
            Text(text).font(Ct.font(12, .bold)).foregroundColor(tone.text).lineLimit(1).fixedSize()
        }
        .padding(.horizontal, 10).frame(height: 24)
        .background(Capsule().fill(tone.ground))
    }
}

/**
 The connection along the top, as the desktop's: a dot (green while it plays, amber pulsing while it
 connects), where, the bit rate, the loss, dropped frames, and going live.
 */
struct ConnectionPill: View {
    let info: ConnectionInfo
    var fill = false
    @State private var pulse = false

    var body: some View {
        Flow(spacing: 10) {
            ZStack {
                Circle().fill((info.waiting ? Ct.wait : Ct.good).opacity(0.18)).frame(width: 17, height: 17)
                Circle().fill(info.waiting ? Ct.wait : Ct.good).frame(width: 9, height: 9).opacity(info.waiting && pulse ? 0.3 : 1)
            }
            .frame(height: 24)
            Text(info.text).font(Ct.font(14, .heavy)).foregroundColor(Ct.text).lineLimit(1).frame(maxWidth: 260, alignment: .leading)
                .fixedSize(horizontal: true, vertical: false).frame(height: 24)
            if let m = info.mbps { SmBadge(text: String(format: "%.1f Mbps", m), tone: .play) }
            if let l = info.loss { SmBadge(text: String(format: "%.1f %% loss", l), tone: l >= 1 ? .bad : .neutral) }
            if info.dropped > 0 { SmBadge(text: "\(info.dropped) dropped", tone: .bad) }
            LiveBadge()
        }
        .padding(.leading, 14).padding(.trailing, 10).padding(.vertical, 10)
        .frame(maxWidth: fill ? .infinity : nil, minHeight: 44, alignment: .leading)
        .background(RoundedRectangle(cornerRadius: 22).fill(Sm.pill))
        .overlay(RoundedRectangle(cornerRadius: 22).stroke(Sm.edge, lineWidth: 1))
        .onAppear { withAnimation(.easeInOut(duration: 0.6).repeatForever(autoreverses: true)) { pulse = true } }
    }
}

/// A pill of the top bar: ghost (Go live), danger (End session, Leave, Stop live).
struct TopPill: View {
    let text: String
    var icon: String?
    var danger = false
    var hint = ""
    let id: String
    let action: () -> Void

    var body: some View {
        Button(action: action) {
            HStack(spacing: 8) {
                if let icon { CtIcon(name: icon, color: danger ? Sm.dangerText : Ct.text).frame(width: 17, height: 17) }
                Text(text).font(Ct.font(14, .heavy)).foregroundColor(danger ? Sm.dangerText : Ct.text).lineLimit(1).fixedSize()
            }
            .padding(.horizontal, 20).frame(height: 44)
            .background(Capsule().fill(danger ? Color(red: 0.94, green: 0.27, blue: 0.43).opacity(0.16) : Color.white.opacity(0.06)))
            .overlay(Capsule().stroke(danger ? Color(red: 0.94, green: 0.27, blue: 0.43).opacity(0.55) : Sm.edgeStrong, lineWidth: 1))
            .contentShape(Capsule())
        }
        .buttonStyle(SmPress())
        .accessibilityLabel(text)
        .accessibilityHint(hint)
        .padFocus(id, action)
    }
}

/// The white "Back to game", the first the controller is on; its cap says what else goes back (B on a controller).
struct BackToGame: View {
    let cap: String?
    let action: () -> Void

    var body: some View {
        Button(action: action) {
            HStack(spacing: 8) {
                Text("Back to game").font(Ct.font(14, .heavy)).foregroundColor(Sm.onLight).lineLimit(1).fixedSize()
                if let cap {
                    Text(cap).font(Ct.font(11, .heavy)).foregroundColor(Sm.onLight)
                        .padding(.horizontal, 7).frame(minWidth: 24, minHeight: 22)
                        .background(RoundedRectangle(cornerRadius: 7).fill(Color(red: 42 / 255, green: 19 / 255, blue: 102 / 255).opacity(0.12)))
                }
            }
            .padding(.leading, 18).padding(.trailing, cap == nil ? 18 : 10).frame(height: 44)
            .background(Capsule().fill(Ct.text))
            .contentShape(Capsule())
        }
        .buttonStyle(SmPress())
        .keyboardShortcut(.cancelAction)
        .padFocus("menu.back", action)
    }
}

// MARK: - the menu

/**
 The stream menu over the game: wide, the desktop's three pieces framing it; narrow, one panel at the
 side. `connection`, `exits` (Go live, before Back to game and the way out), `below` (Go live's
 panel, LivePanel), `panel` (the room) and `dock` (sound, picture, controller…) are each
 session's own. Opened with the controller or the keyboard, Back to game is lit first (the caller).
 */
struct StreamMenu<Exits: View, Below: View, Panel: View, DockContent: View>: View {
    let connection: ConnectionInfo
    let exitText: String
    let cap: String?
    let onClose: () -> Void
    let onExit: () -> Void
    @ViewBuilder let exits: () -> Exits
    @ViewBuilder let below: () -> Below
    @ViewBuilder let panel: () -> Panel
    @ViewBuilder let dock: () -> DockContent
    @Environment(\.ctScreen) private var screen

    var body: some View {
        ZStack {
            if screen.menuWide { wide } else { narrow }
        }
        // Circle closes it (what opens next, the chat, sets its own; a closed menu's is never called)
        .onAppear { PadFocus.shared.setBack(0) { onClose() } }
        .onDisappear { SmPopups.shared.close() }
    }

    private var exitRow: some View {
        Group {
            exits()
            BackToGame(cap: cap, action: onClose)
            TopPill(text: exitText, icon: "leave", danger: true, id: "menu.exit", action: onExit)
        }
    }

    private var wide: some View {
        GeometryReader { geo in
            let w = geo.size.width
            let panelW = min(420, max(368, w * 0.2875))
            let room = w - 32 - panelW - 16
            ZStack(alignment: .topLeading) {
                LinearGradient(stops: [.init(color: Sm.scrim.opacity(0.30), location: 0), .init(color: Sm.scrim.opacity(0.45), location: 0.55),
                                       .init(color: Sm.scrim.opacity(0.78), location: 1)], startPoint: .leading, endPoint: .trailing)
                    .ignoresSafeArea()
                    .onTapGesture { onClose() }
                // The top bar: the connection at the left, the ways out at the right (under it where both do not fit)
                VStack(alignment: .trailing, spacing: 8) {
                    ViewThatFits(in: .horizontal) {
                        HStack(alignment: .top, spacing: 10) {
                            ConnectionPill(info: connection)
                            Spacer(minLength: 0)
                            HStack(spacing: 10) { exitRow }
                        }
                        VStack(alignment: .leading, spacing: 8) {
                            ConnectionPill(info: connection)
                            HStack { Spacer(minLength: 0); Flow(spacing: 10) { exitRow } }
                        }
                    }
                    below()
                }
                .frame(width: room, alignment: .leading)
                .padding(16)
                // Over the dock: Go live's panel hangs from here
                .zIndex(1)
                // The room at the right, the whole height
                PadFocusScroll {
                    VStack(alignment: .leading, spacing: 10) { panel() }.padding(16)
                }
                .frame(width: panelW)
                .frame(maxHeight: .infinity)
                .background(RoundedRectangle(cornerRadius: 22).fill(Sm.panel))
                .overlay(RoundedRectangle(cornerRadius: 22).stroke(Sm.edge, lineWidth: 1))
                .clipShape(RoundedRectangle(cornerRadius: 22))
                .padding(16)
                .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .topTrailing)
                // Who makes this, and the dock at the bottom
                VStack(alignment: .leading, spacing: 8) {
                    Text(madeByLine()).font(Ct.font(12)).foregroundColor(Ct.textDim).lineLimit(1).padding(.leading, 6)
                    DockBar { dock() }.environment(\.dockOneLine, room >= 1300)
                }
                .frame(width: room, alignment: .leading)
                .padding(16)
                .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .bottomLeading)
            }
        }
    }

    private var narrow: some View {
        GeometryReader { geo in
            let w = geo.size.width
            let full = w < 600
            let panelW = full ? w : min(440, max(340, w * 0.62))
            ZStack(alignment: .trailing) {
                Sm.scrim.opacity(0.55).ignoresSafeArea().onTapGesture { onClose() }
                PadFocusScroll {
                    VStack(alignment: .leading, spacing: 10) {
                        ConnectionPill(info: connection, fill: true)
                        Flow(spacing: 8) { exitRow }
                        below()
                        Rectangle().fill(Ct.line).frame(height: 1)
                        panel()
                        Rectangle().fill(Ct.line).frame(height: 1)
                        DockBar(fill: true) { dock() }
                        Text(madeByLine()).font(Ct.font(12)).foregroundColor(Ct.textDim).padding(.leading, 4)
                    }
                    .padding(14)
                }
                .frame(width: panelW)
                .frame(maxHeight: .infinity)
                .background(Sm.panel.ignoresSafeArea())
                .overlay(alignment: .leading) { if !full { Rectangle().fill(Sm.edge).frame(width: 1).ignoresSafeArea() } }
            }
            .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .trailing)
        }
    }
}

/// The dock: a dark rounded bar with the controls in a row, wrapping where the screen is narrow.
struct DockBar<Content: View>: View {
    var fill = false
    @ViewBuilder let content: () -> Content
    var body: some View {
        Flow(spacing: 6) { content() }
            .padding(.horizontal, 10).padding(.vertical, 8)
            .frame(maxWidth: fill ? .infinity : nil, alignment: .leading)
            .background(RoundedRectangle(cornerRadius: 18).fill(Sm.dock))
            .overlay(RoundedRectangle(cornerRadius: 18).stroke(Sm.edge, lineWidth: 1))
    }
}

// MARK: - the dock's controls

/// A button of the dock (36 high): an icon, or an icon with a word; `checked` lights it; `chevron` says it opens a list.
struct DockButton: View {
    let icon: String?
    var text = ""
    var tip = ""
    var checked = false
    var chevron = false
    var enabled = true
    let id: String
    let action: () -> Void

    var body: some View {
        let words = !text.isEmpty
        Button(action: action) {
            HStack(spacing: 6) {
                if let icon {
                    CtIcon(name: icon, color: checked ? .white : words ? Sm.soft : Sm.dimText).frame(width: words ? 15 : 17, height: words ? 15 : 17)
                }
                if words { Text(text).font(Ct.font(13, .bold)).foregroundColor(Ct.text).lineLimit(1).fixedSize() }
                if chevron { CtIcon(name: "chevron-down", color: Ct.textSoft).frame(width: 14, height: 14) }
            }
            .padding(.horizontal, words ? 11 : 9)
            .frame(minWidth: 36, minHeight: 36, maxHeight: 36)
            .background(RoundedRectangle(cornerRadius: 10).fill(checked ? Sm.purple.opacity(0.35) : Color.white.opacity(words ? 0.05 : 0.07)))
            .overlay(RoundedRectangle(cornerRadius: 10).stroke(checked ? Color(red: 140 / 255, green: 82 / 255, blue: 1).opacity(0.7)
                                                               : words ? Sm.edgeStrong : Color.clear, lineWidth: 1))
            .contentShape(Rectangle())
        }
        .buttonStyle(SmPress())
        .disabled(!enabled)
        .opacity(enabled ? 1 : 0.45)
        .accessibilityLabel(tip.isEmpty ? text : tip)
        .padFocus(id, radius: 10) { if enabled { action() } }
    }
}

/// A dock button that opens its list above it (the desktop's menus of the dock).
struct DockMenu<Entries: View>: View {
    let icon: String?
    let text: String
    var checked = false
    var tip = ""
    let id: String
    @ViewBuilder let entries: () -> Entries
    @State private var frame = CGRect.zero

    var body: some View {
        DockButton(icon: icon, text: text, tip: tip, checked: checked, chevron: true, id: id) {
            SmPopups.shared.show(from: frame, above: true, returnTo: id) { entries() }
        }
        .globalFrame($frame)
    }
}

/// A thin upright line between the dock's groups.
/// The dock has room for all of it on one line (about 1300 wide): the thin lines between its groups show (as the desktop's).
private struct DockOneLineKey: EnvironmentKey { static let defaultValue = false }
extension EnvironmentValues {
    var dockOneLine: Bool {
        get { self[DockOneLineKey.self] }
        set { self[DockOneLineKey.self] = newValue }
    }
}

struct DockLine: View {
    @Environment(\.dockOneLine) private var oneLine
    var body: some View {
        if oneLine { Rectangle().fill(Color.white.opacity(0.12)).frame(width: 1, height: 26).frame(width: 3, height: 36) }
    }
}

/// A bar to drag (for a finger); the buttons beside it are for the controller.
struct DockSlider: View {
    let value: Double
    let range: ClosedRange<Double>
    var width: CGFloat = 88
    let set: (Double) -> Void
    var body: some View {
        // As the desktop's DockSlider: a 6 high track, the brand's gradient up to a white round handle
        GeometryReader { g in
            let span = max(range.upperBound - range.lowerBound, 0.0001)
            let frac = CGFloat(min(1, max(0, (value - range.lowerBound) / span)))
            let usable = max(g.size.width - 14, 1)
            ZStack(alignment: .leading) {
                Capsule().fill(Color.white.opacity(0.14)).frame(width: usable, height: 6).offset(x: 7)
                Capsule().fill(LinearGradient(colors: [Sm.brand, Ct.brandTo], startPoint: .leading, endPoint: .trailing))
                    .frame(width: usable * frac, height: 6).offset(x: 7)
                Circle().fill(Color.white).frame(width: 14, height: 14)
                    .overlay(Circle().stroke(Sm.brand, lineWidth: 2))
                    .offset(x: usable * frac)
            }
            .frame(height: 36)
            .contentShape(Rectangle())
            .gesture(DragGesture(minimumDistance: 0).onChanged { d in
                let f = Double(min(1, max(0, (d.location.x - 7) / usable)))
                set(range.lowerBound + f * span)
            })
        }
        .frame(width: width, height: 36)
    }
}

/// Words beside a dock group (80 %, 1.20 ×).
struct DockValue: View {
    let text: String
    var width: CGFloat?
    var body: some View {
        Text(text).font(Ct.font(13, .heavy)).foregroundColor(Ct.text).lineLimit(1).fixedSize()
            .frame(width: width, height: 36, alignment: .trailing)
    }
}

/**
 Two to five choices side by side, all on screen at once (the desktop's C.Segmented): the chosen one
 in the brand's purple. `fill`: as wide as the row.
 */
struct SmSegmented: View {
    let labels: [String]
    let selected: Int
    var height: CGFloat = 40
    var fill = true
    let id: String
    let onSelect: (Int) -> Void

    var body: some View {
        HStack(spacing: 2) {
            ForEach(Array(labels.enumerated()), id: \.offset) { i, label in
                let chosen = i == selected
                Button { onSelect(i) } label: {
                    Text(label).font(Ct.font(13, chosen ? .heavy : .bold)).foregroundColor(chosen ? .white : Sm.dimText)
                        .lineLimit(1).minimumScaleFactor(0.7)
                        .padding(.horizontal, fill ? 4 : 12)
                        .frame(maxWidth: fill ? .infinity : nil)
                        .frame(height: height - 6)
                        .background(RoundedRectangle(cornerRadius: 9).fill(chosen ? Ct.buttonFrom : Color.clear))
                        .contentShape(Rectangle())
                }
                .buttonStyle(SmPress())
                .accessibilityAddTraits(chosen ? .isSelected : [])
                .padFocus("\(id).\(i)", radius: 9) { onSelect(i) }
            }
        }
        .padding(3)
        .frame(maxWidth: fill ? .infinity : nil)
        .background(RoundedRectangle(cornerRadius: 12).fill(Ct.field))
        .overlay(RoundedRectangle(cornerRadius: 12).stroke(Ct.line, lineWidth: 1))
    }
}

// MARK: - the room panel's parts

/// A small heading of the panel: WHO GETS IN, PLAYERS.
struct PanelLabel: View {
    let text: String
    var body: some View {
        Text(text.uppercased()).font(Ct.font(11, .heavy)).foregroundColor(Ct.headingSoft).tracking(1.3)
    }
}

/// The panel's heading: the kind of room over its title, the line under it, buttons at the right.
struct PanelHeader<Trailing: View>: View {
    var kicker: String?
    var kickerIcon: String?
    let title: String
    let line: String
    @ViewBuilder var trailing: () -> Trailing

    var body: some View {
        HStack(alignment: .top, spacing: 10) {
            VStack(alignment: .leading, spacing: 2) {
                if let kicker {
                    HStack(spacing: 6) {
                        if let kickerIcon { CtIcon(name: kickerIcon, color: Ct.headingSoft).frame(width: 12, height: 12) }
                        PanelLabel(text: kicker)
                    }
                }
                Text(title).font(Ct.font(17, .heavy)).foregroundColor(Ct.text).lineLimit(1)
                if !line.isEmpty { Text(line).font(Ct.font(12)).foregroundColor(Ct.textSoft).fixedSize(horizontal: false, vertical: true) }
            }
            Spacer(minLength: 0)
            HStack(spacing: 8) { trailing() }
        }
    }
}

extension PanelHeader where Trailing == EmptyView {
    init(kicker: String? = nil, kickerIcon: String? = nil, title: String, line: String) {
        self.init(kicker: kicker, kickerIcon: kickerIcon, title: title, line: line) { EmptyView() }
    }
}

/// The desktop's switch: a purple track while on; drawn only, the card around it takes the press.
struct SmSwitchLook: View {
    let on: Bool
    var body: some View {
        Capsule().fill(on ? Ct.buttonFrom : Sm.track).frame(width: 46, height: 26)
            .overlay(alignment: on ? .trailing : .leading) {
                Circle().fill(on ? Color.white : Color(hex: 0xCFCBE6)).frame(width: 20, height: 20).padding(3)
            }
            .animation(.easeOut(duration: 0.12), value: on)
    }
}

/**
 An option that is on or off, as the desktop's panel shows it: a card with its title, the line that
 explains it and the switch; the whole card is one press.
 */
struct PanelSwitch: View {
    let title: String
    let text: String
    let on: Bool
    var icon: String?
    let id: String
    let set: (Bool) -> Void

    var body: some View {
        Button { set(!on) } label: {
            HStack(spacing: 12) {
                if let icon {
                    CtIcon(name: icon, color: Sm.soft).frame(width: 19, height: 19)
                        .frame(width: 40, height: 40).background(RoundedRectangle(cornerRadius: 12).fill(Color.white.opacity(0.06)))
                }
                VStack(alignment: .leading, spacing: 2) {
                    Text(title).font(Ct.font(15, .heavy)).foregroundColor(Ct.text)
                    Text(text).font(Ct.font(12)).foregroundColor(Ct.textSoft).fixedSize(horizontal: false, vertical: true)
                }
                Spacer(minLength: 8)
                SmSwitchLook(on: on)
            }
            .padding(.horizontal, 14).padding(.vertical, 12)
            .frame(maxWidth: .infinity, alignment: .leading)
            .background(RoundedRectangle(cornerRadius: 14).fill(Color.white.opacity(0.04)))
            .overlay(RoundedRectangle(cornerRadius: 14).stroke(Ct.line, lineWidth: 1))
            .contentShape(Rectangle())
        }
        .buttonStyle(SmPress())
        .accessibilityLabel(title)
        .accessibilityValue(on ? "On" : "Off")
        .padFocus(id, radius: 14) { set(!on) }
    }
}

/// A square button of the panel (the room size's − and +, the turns' order).
struct SquareButton: View {
    let icon: String
    let label: String
    var enabled = true
    var size: CGFloat = 40
    var flip = false
    let id: String
    let action: () -> Void

    var body: some View {
        Button(action: action) {
            CtIcon(name: icon, color: Ct.text).frame(width: 18, height: 18).scaleEffect(x: 1, y: flip ? -1 : 1)
                .frame(width: size, height: size)
                .background(RoundedRectangle(cornerRadius: 12).fill(Color.white.opacity(0.06)))
                .contentShape(Rectangle())
        }
        .buttonStyle(SmPress())
        .disabled(!enabled)
        .opacity(enabled ? 1 : 0.4)
        .accessibilityLabel(label)
        .padFocus(id, radius: 12) { if enabled { action() } }
    }
}

/// A title and its line at the left, something at the right (Room size and its stepper).
struct PanelRow<Trailing: View>: View {
    let title: String
    let text: String
    var textColor = Ct.textSoft
    @ViewBuilder let trailing: () -> Trailing

    var body: some View {
        HStack(spacing: 10) {
            VStack(alignment: .leading, spacing: 2) {
                Text(title).font(Ct.font(15, .heavy)).foregroundColor(Ct.text)
                if !text.isEmpty { Text(text).font(Ct.font(12)).foregroundColor(textColor).fixedSize(horizontal: false, vertical: true) }
            }
            Spacer(minLength: 8)
            trailing()
        }
    }
}

/// The line under a choice that says what it does.
struct PanelHint: View {
    let text: String
    var body: some View { Text(text).font(Ct.font(12)).foregroundColor(Ct.textSoft).fixedSize(horizontal: false, vertical: true) }
}

/// The line between the panel's parts.
struct PanelLine: View {
    var body: some View { Rectangle().fill(Ct.line).frame(height: 1).padding(.vertical, 2) }
}

/// How one's own switch stands (Mic muted: bad, Webcam on: good, Leave voice: dim).
enum SwitchTone { case plain, bad, good, dim }

/// One's own switch: an icon over a word (Mic on, Voices on, Webcam off, Leave voice).
struct OwnSwitch: View {
    let icon: String
    let text: String
    var tone: SwitchTone = .plain
    let id: String
    let action: () -> Void

    var body: some View {
        let fg: Color = tone == .bad ? Sm.dangerText : tone == .good ? Color(hex: 0xC9F7E3) : tone == .dim ? Sm.dimText : Ct.text
        let ground: Color = tone == .bad ? Ct.bad.opacity(0.16) : tone == .good ? Ct.good.opacity(0.16) : Color.white.opacity(tone == .dim ? 0.04 : 0.07)
        let edge: Color = tone == .bad ? Ct.bad.opacity(0.5) : tone == .good ? Ct.good.opacity(0.5) : Color.white.opacity(tone == .dim ? 0.10 : 0.12)
        Button(action: action) {
            VStack(spacing: 4) {
                CtIcon(name: icon, color: fg).frame(width: 18, height: 18)
                Text(text).font(Ct.font(11, .bold)).foregroundColor(fg).lineLimit(1).minimumScaleFactor(0.8)
            }
            .padding(.horizontal, 2)
            .frame(maxWidth: .infinity, minHeight: 54, maxHeight: 54)
            .background(RoundedRectangle(cornerRadius: 12).fill(ground))
            .overlay(RoundedRectangle(cornerRadius: 12).stroke(edge, lineWidth: 1))
            .contentShape(Rectangle())
        }
        .buttonStyle(SmPress())
        .padFocus(id, radius: 12, action)
    }
}

/// A small pill of the panel (Voice & webcam…, Friends, Music…, Invite, Open big).
struct PanelPill: View {
    let text: String
    var icon: String?
    var height: CGFloat = 32
    var danger = false
    let id: String
    let action: () -> Void

    var body: some View {
        Button(action: action) {
            HStack(spacing: 7) {
                if let icon { CtIcon(name: icon, color: danger ? Sm.dangerText : Ct.text).frame(width: 15, height: 15) }
                Text(text).font(Ct.font(13, .bold)).foregroundColor(danger ? Sm.dangerText : Ct.text).lineLimit(1)
            }
            .padding(.horizontal, 13).frame(height: height)
            .background(Capsule().fill(danger ? Ct.bad.opacity(0.16) : Color.white.opacity(0.06)))
            .overlay(Capsule().stroke(danger ? Ct.bad.opacity(0.55) : Sm.edgeStrong, lineWidth: 1))
            .contentShape(Capsule())
        }
        .buttonStyle(SmPress())
        .padFocus(id, action)
    }
}

/// A tag on a player's tile: HOST, WEB, LIVE, WATCHING, P2.
struct TileTag: View {
    let text: String
    let color: Color
    var body: some View {
        Text(text).font(Ct.font(9, .heavy)).tracking(0.6).foregroundColor(.white).lineLimit(1).fixedSize()
            .padding(.horizontal, 7).frame(height: 17)
            .background(Capsule().fill(color))
    }
}

/// Three bars that move while somebody talks.
struct SmTalkBars: View {
    var body: some View {
        TimelineView(.animation) { t in
            bars(phase: t.date.timeIntervalSinceReferenceDate / 0.9)
        }
    }

    private func bars(phase: Double) -> some View {
        HStack(alignment: .bottom, spacing: 2) {
            ForEach(0..<3, id: \.self) { i in
                RoundedRectangle(cornerRadius: 1.5).fill(Ct.good).frame(width: 3, height: Self.height(phase: phase, bar: i))
            }
        }
        .frame(width: 13, height: 12, alignment: .bottom)
    }

    /// A bar's height now: between 45 % and all of 12 points, each a little after the one before.
    private static func height(phase: Double, bar: Int) -> CGFloat {
        let wave: Double = sin(2.0 * Double.pi * (phase - Double(bar) * 0.29))
        let share: Double = 0.45 + 0.55 * (0.5 + 0.5 * wave)
        return CGFloat(12.0 * share)
    }
}

/// What a tile shows about one player; the session (a friend's, or the host's) fills it.
struct TileInfo: Identifiable {
    var id: Int { player.slot }
    let player: Player
    let you: Bool
    /// Their webcam's newest picture; nil without one.
    var cam: Data?
    var mirror = false
    var talking = false
    /// Plays now (their buttons reach the game), or only watches.
    var plays = true
    /// In the voice chat.
    var voice = false
    var muted = false
    var mutedHere = false
    /// Each their own controller: the player the game sees (P2).
    var number = 0
    var keyMouse = false
}

/**
 A player as the desktop's tile: their webcam, else their picture or initial; tags along the top;
 name, controller and voice along the bottom; framed green while they talk, purple while they hold
 the controller, lavender while their list is open. A press opens what can be done with them.
 */
struct PlayerTile: View {
    let info: TileInfo
    let pictures: [String: Data]
    var menuOpen = false
    let onTap: ((CGRect) -> Void)?
    @State private var frame = CGRect.zero

    var body: some View {
        let p = info.player
        let tile = ZStack(alignment: .topLeading) {
            RoundedRectangle(cornerRadius: 10).fill(Sm.tile)
            AvatarView(player: p, blobs: pictures, size: 40).frame(maxWidth: .infinity).padding(.top, 11)
            if let data = info.cam, let image = UIImage(others: data) {
                Image(uiImage: image).resizable().scaledToFill()
                    .scaleEffect(x: info.mirror ? -1 : 1, y: 1)
                    .frame(maxWidth: .infinity, maxHeight: .infinity).clipped()
                    .clipShape(RoundedRectangle(cornerRadius: 8)).padding(3)
            }
            HStack(spacing: 4) {
                if info.number > 0 { TileTag(text: "P\(info.number)", color: Color(red: 14 / 255, green: 165 / 255, blue: 233 / 255).opacity(0.92)) }
                if info.keyMouse { TileTag(text: "M+K", color: Color(red: 99 / 255, green: 102 / 255, blue: 241 / 255).opacity(0.92)) }
                if p.live { TileTag(text: "LIVE", color: Color(hex: 0xE91916)) }
                if p.host { TileTag(text: "HOST", color: Sm.purple.opacity(0.92)) }
                // Runs the host's viewer queue for their stream (docs/viewer-queue.md, "A guest runs the queue")
                if p.runsQueue {
                    TileTag(text: "QUEUE", color: Color(red: 167 / 255, green: 123 / 255, blue: 255 / 255).opacity(0.92))
                        .accessibilityLabel("Runs the viewer queue")
                }
                if p.supporter { TileTag(text: "♥", color: Color(red: 1, green: 94 / 255, blue: 91 / 255).opacity(0.92)) }
                if p.web { TileTag(text: "WEB", color: Color(red: 16 / 255, green: 140 / 255, blue: 98 / 255).opacity(0.92)) }
                if !info.plays { TileTag(text: "WATCHING", color: Color.black.opacity(0.65)) }
            }
            .padding(6)
            band
                .frame(maxHeight: .infinity, alignment: .bottom)
        }
        .frame(height: 88)
        .clipShape(RoundedRectangle(cornerRadius: 10))
        .overlay(RoundedRectangle(cornerRadius: 10).stroke(
            info.talking ? Ct.good : menuOpen ? Ct.headingSoft : p.inControl ? Sm.brand : Sm.edgeStrong,
            lineWidth: info.talking || menuOpen || p.inControl ? 2 : 1))
        .background(RoundedRectangle(cornerRadius: 14).stroke(Ct.good.opacity(info.talking ? 0.22 : 0), lineWidth: 4).padding(-4))
        .globalFrame($frame)
        if let onTap {
            Button { onTap(frame) } label: { tile.contentShape(Rectangle()) }
                .buttonStyle(SmPress())
                .accessibilityLabel(p.name + (info.you ? " (you)" : ""))
                .padFocus("tile.\(p.slot)", radius: 10) { onTap(frame) }
        } else {
            tile.accessibilityElement(children: .combine)
        }
    }

    /// Name and state along the bottom, rounded with the frame.
    private var band: some View {
        let p = info.player
        return HStack(spacing: 6) {
            Text((p.name.isEmpty ? "Player \(p.slot + 1)" : p.name) + (info.you ? " (you)" : ""))
                .font(Ct.font(12, .heavy)).foregroundColor(Ct.text).lineLimit(1)
            Spacer(minLength: 0)
            if !p.host {
                CtIcon(name: info.plays ? "gamepad" : "eye", color: info.plays ? Sm.soft : Ct.textSoft).frame(width: 14, height: 14)
                    .opacity(info.plays && p.controller == 0 ? 0.35 : 1)
            }
            if info.muted || info.mutedHere {
                Text(info.mutedHere && !info.muted ? "MUTED HERE" : "MUTED").font(Ct.font(9, .heavy)).tracking(0.5).foregroundColor(.white)
                    .lineLimit(1).fixedSize().padding(.horizontal, 6).frame(height: 15).background(Capsule().fill(Color(hex: 0xD93A61)))
            } else if info.voice && info.talking {
                SmTalkBars()
            } else if info.voice {
                Circle().fill(Color.white.opacity(0.35)).frame(width: 8, height: 8)
            }
        }
        .padding(.leading, 8).padding(.trailing, 7)
        .frame(height: 24)
        .background(Color.black.opacity(0.62))
    }
}

/// The players as the desktop's grid of tiles: two side by side in the panel, more where it is wide.
struct PlayerGrid: View {
    let tiles: [TileInfo]
    let pictures: [String: Data]
    var open: Int?
    let onTap: (TileInfo) -> ((CGRect) -> Void)?

    var body: some View {
        LazyVGrid(columns: [GridItem(.adaptive(minimum: 140), spacing: 8)], spacing: 8) {
            ForEach(tiles) { t in PlayerTile(info: t, pictures: pictures, menuOpen: open == t.player.slot, onTap: onTap(t)) }
        }
    }
}

/// The panel's chat: the last messages, newest at the bottom, the field, and Open big for the whole chat.
struct InlineChat: View {
    let lines: [ChatLine]
    let deleted: Set<Int>
    let pending: [PendingChat]
    let names: [String]
    /// Why we may not write now ("The host has turned the chat off for you"), "" while we may.
    var closed = ""
    let onOpenBig: () -> Void
    let onSend: (String) -> Void

    var body: some View {
        VStack(alignment: .leading, spacing: 8) {
            PanelLine()
            HStack(spacing: 8) {
                PanelLabel(text: "Chat")
                Spacer(minLength: 0)
                Text("⌘T").font(Ct.font(11)).foregroundColor(Ct.textDim)
                PanelPill(text: "Open big", icon: "chat", height: 30, id: "chat.big", action: onOpenBig)
            }
            let shown = Array(lines.filter { !deleted.contains($0.seq) }.suffix(8))
            if shown.isEmpty && pending.isEmpty {
                Text("No messages yet. Say hi!").font(Ct.font(12)).foregroundColor(Ct.textDim)
            }
            VStack(alignment: .leading, spacing: 4) {
                ForEach(shown) { m in
                    (Text(m.name.isEmpty ? "Player \(m.slot + 1)" : m.name).font(Ct.font(13, .bold)).foregroundColor(Sm.slot(m.slot))
                     + Text("  " + m.text).font(Ct.font(13)).foregroundColor(Color(hex: 0xE7E4FA)))
                        .fixedSize(horizontal: false, vertical: true)
                }
                ForEach(pending) { p in
                    Text(p.text).font(Ct.font(13)).foregroundColor(Color(hex: 0xE7E4FA)).opacity(0.55)
                }
            }
            ChatInputBar(placeholder: closed.isEmpty ? "Message everybody…" : closed, compact: true, names: names, enabled: closed.isEmpty,
                         id: "chat.inline", send: onSend)
        }
    }
}

// MARK: - the dock's groups that every session has

/// The game's volume: quieter, the bar, louder, how loud (0...100, kept in Settings).
struct VolumeGroup: View {
    let volume: Int
    let set: (Int) -> Void
    var body: some View {
        HStack(spacing: 4) {
            DockButton(icon: "minus", tip: "Quieter", enabled: volume > 0, id: "dock.quieter") { set(max(0, volume - 5)) }
            DockSlider(value: Double(volume), range: 0...100) { set(Int($0.rounded())) }
            DockButton(icon: "plus", tip: "Louder", enabled: volume < 100, id: "dock.louder") { set(min(100, volume + 5)) }
            DockValue(text: "\(volume) %", width: 46)
        }
    }
}

/// Fit, Zoom or Stretch, and how far it zooms while zooming.
struct PictureGroup: View {
    let fit: String
    let zoom: Double
    let setFit: (String) -> Void
    let setZoom: (Double) -> Void
    private let modes = ["fit", "zoom", "stretch"]

    var body: some View {
        SmSegmented(labels: ["Fit", "Zoom", "Stretch"], selected: modes.firstIndex(of: fit) ?? 0, height: 36, fill: false, id: "dock.fit") {
            setFit(modes[$0])
        }
        if fit == "zoom" {
            HStack(spacing: 6) {
                DockButton(icon: "minus", tip: "Zoom out", enabled: zoom > -1, id: "dock.zoomout") { setZoom(step(zoom - 0.1)) }
                DockSlider(value: zoom, range: -1...4) { setZoom(step($0)) }
                DockButton(icon: "plus", tip: "Zoom in", enabled: zoom < 4, id: "dock.zoomin") { setZoom(step(zoom + 0.1)) }
                DockValue(text: zoom <= -0.999 ? "No black bars" : String(format: "%.2f ×", zoom >= 0 ? zoom + 1 : zoom))
            }
        }
    }

    private func step(_ z: Double) -> Double { min(4, max(-1, (z * 100).rounded() / 100)) }
}

/// Quality (the renderer's preset), Placebo… for its own settings, and Smoother motion: how the picture is drawn.
struct QualityGroup: View {
    let onPlacebo: () -> Void
    @State private var preset = RenderSettings.preset
    @State private var smooth = RenderSettings.smooth

    var body: some View {
        let names = RenderSettings.presetNames
        DockMenu(icon: nil, text: names[min(max(preset, 1), names.count - 1)], tip: "Quality", id: "dock.quality") {
            ForEach(1..<names.count, id: \.self) { i in
                SmEntry(text: names[i], chosen: preset == i, id: "quality.\(i)") {
                    preset = i
                    RenderSettings.preset = i
                }
            }
        }
        if preset == RenderSettings.custom {
            DockButton(icon: nil, text: "Placebo…", id: "dock.placebo", action: onPlacebo)
        }
        DockMenu(icon: "motion", text: "Smoother motion", checked: smooth > 0, id: "dock.motion") {
            ForEach(Array([("Off", "Every picture as it comes, no delay"), ("Blend pictures", "Softer motion, almost no delay"),
                           ("Generate pictures (preview)", "Moves like 60 from 30, about half a picture later")].enumerated()), id: \.offset) { i, m in
                SmEntry(text: m.0, detail: m.1, chosen: smooth == i, id: "motion.\(i)") {
                    smooth = i
                    RenderSettings.smooth = i
                }
            }
        }
    }
}

/// The controller: how strongly it rumbles, and its settings pages (Controllers…, Keyboard & mouse…, Companion).
struct ControllerMenu: View {
    let settings: AppSettings
    let onControllers: () -> Void
    let onKeys: (() -> Void)?
    let onCompanion: () -> Void

    var body: some View {
        DockMenu(icon: "gamepad", text: "Controller", id: "dock.controller") {
            ForEach(Array(AppSettings.rumbleNames.enumerated()), id: \.offset) { i, n in
                SmEntry(text: i == 0 ? "Rumble off" : "Rumble \(n.lowercased())", chosen: settings.rumbleLevel == i, id: "rumble.\(i)") {
                    settings.rumbleLevel = i
                }
            }
            SmMenuLine()
            SmEntry(text: "Controllers…", icon: "gamepad", id: "controller.settings", action: onControllers)
            if let onKeys { SmEntry(text: "Keyboard & mouse…", icon: "keyboard", id: "controller.keys", action: onKeys) }
            // A phone or tablet beside the game that does what this menu does
            SmEntry(text: "Companion on another device…", icon: "tablet", id: "controller.companion", action: onCompanion)
        }
    }
}

/// What sits on the game picture: Arrange (drag it into place), Options… (what shows, here and in OBS) and web pages.
struct OverlaysMenu: View {
    let onArrange: (() -> Void)?
    let onOptions: () -> Void
    let onSources: () -> Void
    var body: some View {
        DockMenu(icon: "layers", text: "Overlays", id: "dock.overlays") {
            if let onArrange { SmEntry(text: "Arrange", icon: "layers", id: "overlays.arrange", action: onArrange) }
            SmEntry(text: "Options…", icon: "sliders", id: "overlays.options", action: onOptions)
            // Web pages in the stream, as in OBS
            SmEntry(text: "Browser sources…", icon: "browser", id: "overlays.sources", action: onSources)
        }
    }
}

/// The statistics while playing: off, compact, detailed, off.
struct StatsButton: View {
    let level: Int
    let step: () -> Void
    var body: some View {
        DockButton(icon: "stats", tip: level == 1 ? "Stream statistics: compact (next: detailed)"
                   : level == 2 ? "Stream statistics: detailed (next: off)" : "Stream statistics (next: compact)",
                   checked: level > 0, id: "dock.stats", action: step)
    }
}

/// A game computer's bit rate while playing, as the desktop's room panel has it: Auto (it adapts to the network)
/// or Fixed, 1 to 100 Mbit/s, taken at once and kept in Settings › Game computers for the next time.
struct GcBitrateMenu: View {
    @ObservedObject var session: ConsoleSession
    let own: OwnSettings
    @State private var kbps = -1
    @State private var held: Int?

    var body: some View {
        let now = kbps >= 0 ? kbps : own.gcBitrate
        DockMenu(icon: "wifi", text: now > 0 ? "\(now / 1000) Mbit/s" : "Bit rate: Auto", tip: "The game computer's bit rate", id: "dock.gcbitrate") {
            VStack(alignment: .leading, spacing: 8) {
                SmSegmented(labels: ["Auto", "Fixed"], selected: now > 0 ? 1 : 0, height: 36, fill: false, id: "gcbitrate.kind") { i in
                    let k = i == 0 ? 0 : max(1, Int(((session.stats?.kbps ?? 15000) / 1000).rounded())) * 1000
                    choose(k)
                }
                if now > 0 {
                    HStack(spacing: 8) {
                        DockSlider(value: Double((held ?? now) / 1000), range: 1...100, width: 160) { v in held = Int(v.rounded()) * 1000 }
                        DockValue(text: "\((held ?? now) / 1000) Mbit/s", width: 84)
                    }
                    .onChange(of: held) { v in
                        // Sent once the finger rests a moment
                        guard let v else { return }
                        DispatchQueue.main.asyncAfter(deadline: .now() + 0.5) { if held == v { choose(v); held = nil } }
                    }
                }
                Text(now > 0 ? "At most this, whatever the network does. Changes at once." : "As the network allows. Changes at once.")
                    .font(Ct.font(12)).foregroundColor(Ct.textDim)
            }
            .padding(.horizontal, 12).padding(.vertical, 8).frame(minWidth: 260, alignment: .leading)
        }
    }

    private func choose(_ k: Int) {
        kbps = k
        own.gcBitrate = k
        session.setBitrate(k)
    }
}
