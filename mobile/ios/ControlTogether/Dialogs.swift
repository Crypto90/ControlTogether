// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Every question, note and help over a page in one look, the desktop's (gui/src/qml/controls/ModalDialog.qml),
// as the Android app's ui/Dialogs.kt: a badge for its kind, a small line saying where it comes from (the
// kicker), the title, a body that scrolls when the screen is small, the answers named by what they do with the
// controller's buttons in front of them, and the × in the corner. Three widths (420, 500, 600, never wider than
// the screen less 16 a side); the primary answer red where it cannot be undone.
//
// - `.ctDialog(…)` on any view: the box over everything (DialogHost, at the top of RootView), from anywhere
//   (a card in a list too). Instead of the system's .alert, which is not the app's look.
// - CtDialogLayer: the same card as a layer of the view it is put in (the session's own questions over the game).
//
// Keys: Return gives the primary answer, Escape cancels; in a session the controller moves between the answers
// (PadFocus), Cross gives the lit one, Circle cancels.

import GameController
import SwiftUI

/// What a box is about: its badge's colour and icon, the light behind it, the kicker's colour.
enum DialogKind { case question, info, warning, danger, done, neutral, app }

/// The desktop's three widths: small 420 (a few words), medium 500, wide 600 (a long text, steps).
enum DialogSize {
    case small, medium, wide
    var width: CGFloat { self == .small ? 420 : self == .wide ? 600 : 500 }

    /// As the desktop's ConfirmDialog: wide for a long text, small without one.
    static func of(_ text: String) -> DialogSize { text.count > 260 ? .wide : text.isEmpty ? .small : .medium }
}

/// What a box shows and what its answers do: one value for the box over everything and the layer.
struct DialogSpec {
    var title: String
    var text: String = ""
    var kind: DialogKind = .question
    var kicker: String = ""
    /// One of the desktop's icons instead of the kind's.
    var icon: String? = nil
    var size: DialogSize? = nil
    var primary: String? = nil
    var onPrimary: () -> Void = {}
    var secondary: String? = nil
    var onSecondary: () -> Void = {}
    /// A quiet answer on the left (Triangle): "Remind me later".
    var tertiary: String? = nil
    var onTertiary: () -> Void = {}
    /// The primary answer cannot be undone: red (a danger box's always is).
    var danger = false
    /// Closed with the ×, Escape or Circle where that answers nothing.
    var onDismiss: () -> Void = {}
    /// Escape, Circle and the × give the secondary answer (Cancel); false: they only close (the secondary does more).
    var cancelIsSecondary = true
    var closeButton = true
    var primaryEnabled = true
    /// Circle shown on the secondary answer (where Circle gives it).
    var secondaryGlyph = true
    /// The body beside the badge under the title; false: across the card (steps, a field, a list).
    var bodyBesideBadge = true
    /// Pieces under the text (steps, a command), for a box asked for with .ctDialog.
    var pieces: AnyView? = nil
    /// The kicker's colour and the light behind the badge instead of the kind's (the card after a good session: pink).
    var kickerColor: Color? = nil
    var glow: Color? = nil
    /// Lines the kicker may take: a long one (who played) on a narrow phone.
    var kickerLines = 1

    var isDanger: Bool { danger || kind == .danger }
    var width: CGFloat { (size ?? DialogSize.of(text)).width }

    func cancel() {
        if cancelIsSecondary, secondary != nil { onSecondary() } else { onDismiss() }
    }

    /// A question, as the desktop's ConfirmDialog: Continue or what it does, and Cancel.
    static func question(_ title: String, _ text: String, yes: String, danger: Bool = false, no: String = "Cancel",
                         kind: DialogKind? = nil, kicker: String = "", icon: String? = nil,
                         onYes: @escaping () -> Void, onNo: @escaping () -> Void) -> DialogSpec {
        DialogSpec(title: title, text: text, kind: kind ?? (danger ? .danger : .question), kicker: kicker, icon: icon,
                   primary: yes, onPrimary: onYes, secondary: no, onSecondary: onNo, danger: danger, onDismiss: onNo)
    }

    /// A notice that stays until OK, as the desktop's info box.
    static func notice(_ title: String, _ text: String, kicker: String = "", kind: DialogKind = .info, icon: String? = nil,
                       onClose: @escaping () -> Void) -> DialogSpec {
        DialogSpec(title: title, text: text, kind: kind, kicker: kicker, icon: icon, primary: "OK", onPrimary: onClose, onDismiss: onClose)
    }
}

private let scrim = Color(red: 5 / 255, green: 5 / 255, blue: 20 / 255).opacity(0.66)
private let cardTop = Color(hex: 0x231D45)
private let cardMid = Color(hex: 0x1B1735)
private let cardBottom = Color(hex: 0x17132F)

private func glowOf(_ kind: DialogKind) -> Color {
    switch kind {
    case .danger: return Color(red: 240 / 255, green: 70 / 255, blue: 110 / 255).opacity(0.26)
    case .info: return Color(red: 124 / 255, green: 134 / 255, blue: 1).opacity(0.24)
    case .warning: return Color(red: 245 / 255, green: 185 / 255, blue: 66 / 255).opacity(0.20)
    case .done: return Color(red: 52 / 255, green: 211 / 255, blue: 153 / 255).opacity(0.20)
    default: return Color(red: 140 / 255, green: 82 / 255, blue: 1).opacity(0.28)
    }
}

private func kickerOf(_ kind: DialogKind) -> Color {
    switch kind {
    case .danger: return Color(hex: 0xFF8FA8)
    case .warning: return Ct.wait
    case .done: return Ct.good
    default: return Ct.headingSoft
    }
}

/// The badge of a box's kind, as the desktop's: the brand's gradient for a question, a tint with a fine edge for
/// the others, the app's icon for `.app`.
struct DialogBadge: View {
    let kind: DialogKind
    var icon: String? = nil
    var size: CGFloat = 46

    var body: some View {
        if kind == .app {
            Image("Logo").resizable().frame(width: size, height: size)
        } else {
            let shape = RoundedRectangle(cornerRadius: size * 15 / 46, style: .continuous)
            let (fill, edge, ink, name): (Color, Color, Color, String) = {
                switch kind {
                case .info: return (Color(red: 124 / 255, green: 134 / 255, blue: 1).opacity(0.16), Color(red: 124 / 255, green: 134 / 255, blue: 1).opacity(0.35), Ct.headingSoft, "info")
                case .danger: return (Color(red: 240 / 255, green: 70 / 255, blue: 110 / 255).opacity(0.15), Color(red: 240 / 255, green: 70 / 255, blue: 110 / 255).opacity(0.4), Color(hex: 0xFF7A98), "trash")
                case .warning: return (Color(red: 245 / 255, green: 185 / 255, blue: 66 / 255).opacity(0.14), Color(red: 245 / 255, green: 185 / 255, blue: 66 / 255).opacity(0.38), Ct.wait, "alert")
                case .done: return (Color(red: 52 / 255, green: 211 / 255, blue: 153 / 255).opacity(0.14), Color(red: 52 / 255, green: 211 / 255, blue: 153 / 255).opacity(0.38), Ct.good, "check")
                case .neutral: return (Color.white.opacity(0.07), Color.white.opacity(0.12), Color(hex: 0xE6E2FF), "help")
                default: return (.clear, .clear, .white, "help")
                }
            }()
            ZStack {
                if kind == .question {
                    shape.fill(LinearGradient(colors: [Color(hex: 0x8C52FF), Ct.brandTo], startPoint: .leading, endPoint: .trailing))
                } else {
                    shape.fill(fill)
                    shape.stroke(edge, lineWidth: 1)
                }
                CtIcon(name: icon ?? name, color: ink).frame(width: size * 22 / 46, height: size * 22 / 46)
            }
            .frame(width: size, height: size)
        }
    }
}

// MARK: - the controller's buttons

/// The controller's buttons as the desktop draws them (gui/res/buttons-ps.svg, buttons-deck.svg): PlayStation's shapes, or letters.
enum PadGlyphs { case playStation, letters }

/// Which buttons to show in front of answers: a PlayStation controller's shapes when one is connected, another
/// controller's letters (A, B, X, Y), none without one, as the desktop's (Main.qml's controllerButton).
final class PadGlyphWatch: ObservableObject {
    static let shared = PadGlyphWatch()
    @Published private(set) var glyphs: PadGlyphs?
    private var observers: [NSObjectProtocol] = []

    private init() {
        update()
        for name in [Notification.Name.GCControllerDidConnect, .GCControllerDidDisconnect] {
            observers.append(NotificationCenter.default.addObserver(forName: name, object: nil, queue: .main) { [weak self] _ in self?.update() })
        }
    }

    private func update() {
        let pads = GCController.controllers().filter { $0.extendedGamepad != nil }
        if pads.isEmpty { glyphs = nil; return }
        glyphs = pads.contains { $0.extendedGamepad is GCDualSenseGamepad || $0.extendedGamepad is GCDualShockGamepad } ? .playStation : .letters
    }
}

/// A controller button: "cross" (A), "moon" (circle, B), "box" (square, X), "pyramid" (triangle, Y), as the desktop's pictures.
struct PadGlyph: View {
    let name: String
    let glyphs: PadGlyphs
    var size: CGFloat = 26

    var body: some View {
        ZStack {
            Circle().fill(Color.white)
            if glyphs == .letters {
                Text(name == "cross" ? "A" : name == "moon" ? "B" : name == "box" ? "X" : "Y")
                    .font(Ct.font(size * 0.56, .heavy)).foregroundColor(.black).offset(y: -0.5)
            } else {
                Canvas { ctx, s in
                    // PlayStation's shapes in the desktop's own box of 135.47
                    let k = min(s.width, s.height) / 135.4667
                    func p(_ x: CGFloat, _ y: CGFloat) -> CGPoint { CGPoint(x: x * k, y: y * k) }
                    var path = Path()
                    var width: CGFloat = 12.7
                    switch name {
                    case "cross":
                        path.move(to: p(28.82, 28.82)); path.addLine(to: p(106.65, 106.65))
                        path.move(to: p(28.82, 106.65)); path.addLine(to: p(106.65, 28.82))
                    case "moon":
                        path.addEllipse(in: CGRect(x: (67.733 - 46.58) * k, y: (67.733 - 46.58) * k, width: 93.16 * k, height: 93.16 * k))
                    case "box":
                        path.addRect(CGRect(x: 31.34 * k, y: 31.34 * k, width: 72.79 * k, height: 72.79 * k))
                        width = 11.88
                    default:
                        path.move(to: p(107.10, 90.46)); path.addLine(to: p(28.37, 90.46)); path.addLine(to: p(67.733, 22.28)); path.closeSubpath()
                    }
                    ctx.stroke(path, with: .color(.black), style: StrokeStyle(lineWidth: width * k, lineCap: .butt, lineJoin: .miter))
                }
            }
        }
        .frame(width: size, height: size)
        .accessibilityHidden(true)
    }
}

/// L1, R1, L3 or R3 as the desktop draws them (gui/res/l1.svg …): a white shoulder tab, or a white stick, its name in the dark.
struct ShoulderGlyph: View {
    let name: String
    var size: CGFloat = 22

    var body: some View {
        let stick = name.hasSuffix("3")
        ZStack {
            if stick {
                Circle().fill(Color.white)
                Circle().stroke(Color.black.opacity(0.12), lineWidth: size * 0.05).padding(size * 0.14)
            } else {
                // The shoulder's tab: round at the bottom right, cut at the top left
                Path { p in
                    let w = size, h = size
                    p.move(to: CGPoint(x: w * 0.55, y: 0)); p.addLine(to: CGPoint(x: 0, y: h * 0.55)); p.addLine(to: CGPoint(x: w * 0.29, y: h * 0.84))
                    p.addCurve(to: CGPoint(x: w * 0.99, y: h * 0.84), control1: CGPoint(x: w * 0.5, y: h * 1.05), control2: CGPoint(x: w * 0.85, y: h * 1.05))
                    p.addCurve(to: CGPoint(x: w * 0.85, y: h * 0.29), control1: CGPoint(x: w * 1.07, y: h * 0.62), control2: CGPoint(x: w * 1.07, y: h * 0.38))
                    p.closeSubpath()
                }
                .fill(Color.white)
            }
            Text(name.uppercased()).font(Ct.font(size * 0.36, .heavy)).foregroundColor(.black)
                .offset(x: stick ? 0 : size * 0.06, y: stick ? 0 : size * 0.07)
        }
        .frame(width: size, height: size)
        .accessibilityHidden(true)
    }
}

// MARK: - the answers

/// "primary" (the gradient), "danger" (red: what cannot be undone), "secondary" or "text" (a quiet one).
enum AnswerKind { case primary, danger, secondary, text }

/// An answer of a box, as the desktop's ModalButton: the controller's button that gives it, then what it does.
struct DialogAnswerStyle: ButtonStyle {
    let kind: AnswerKind
    var glyph: String? = nil
    var glyphs: PadGlyphs? = nil
    var enabled = true

    func makeBody(configuration: Configuration) -> some View {
        let filled = kind == .primary || kind == .danger
        let showGlyph = glyph != nil && glyphs != nil
        return HStack(spacing: 9) {
            if let glyph, let glyphs {
                PadGlyph(name: glyph, glyphs: glyphs, size: kind == .text ? 22 : 26)
            }
            configuration.label
                .font(Ct.font(kind == .text ? 14 : 15, .heavy))
                .foregroundColor(kind == .text ? Ct.textSoft : Ct.text)
                .lineLimit(1)
                .fixedSize()
        }
        .padding(.horizontal, kind == .text ? 8 : showGlyph ? 14 : 18)
        .frame(height: kind == .text ? 40 : 44)
        .background(
            ZStack {
                switch kind {
                case .primary: Capsule().fill(Ct.buttonGradient)
                case .danger: Capsule().fill(LinearGradient(colors: [Ct.bad, Color(hex: 0xC92D5B)], startPoint: .leading, endPoint: .trailing))
                case .secondary: Capsule().fill(Color.white.opacity(0.06)).overlay(Capsule().stroke(Color.white.opacity(0.13), lineWidth: 1))
                case .text: Color.clear
                }
                // A thin light along the top edge of a filled button
                if filled {
                    GeometryReader { g in
                        Rectangle().fill(Color.white.opacity(0.18)).frame(width: max(0, g.size.width - g.size.height), height: 1)
                            .position(x: g.size.width / 2, y: 0.5)
                    }
                }
                Capsule().fill(Color.white.opacity(configuration.isPressed ? 0.14 : 0))
            }
        )
        .contentShape(Capsule())
        .opacity(enabled ? 1 : 0.55)
    }
}

// MARK: - the card

/// The card of a box: head (badge, kicker, title, ×), the body (the text, then `content`), the answers.
struct DialogCard<Content: View>: View {
    let spec: DialogSpec
    /// The room it may take (the screen's).
    let room: CGSize
    var padLayer = 5
    @ViewBuilder var content: Content
    @ObservedObject private var pads = PadGlyphWatch.shared
    @State private var id = UUID().uuidString

    var body: some View {
        // As high as head, body and answers measure while that fits on the screen; else the body scrolls between them
        ViewThatFits(in: .vertical) {
            card(scrolling: false).fixedSize(horizontal: false, vertical: true)
            card(scrolling: true).frame(maxHeight: max(200, room.height - 48))
        }
        .onAppear {
            // Circle cancels; the controller's ring starts on the primary answer, as the desktop's (with a controller in hand)
            PadFocus.shared.setBack(padLayer) { spec.cancel() }
            if PadGlyphWatch.shared.glyphs != nil {
                DispatchQueue.main.async { PadFocus.shared.focus(spec.primary != nil && spec.primaryEnabled ? id + ".p" : spec.secondary != nil ? id + ".s" : id + ".t") }
            }
        }
        .onDisappear { PadFocus.shared.setBack(padLayer, nil) }
    }

    private func card(scrolling: Bool) -> some View {
        let width = max(260, min(spec.width, room.width - 32))
        let paragraphs = spec.text.components(separatedBy: "\n\n").map { $0.trimmingCharacters(in: .whitespacesAndNewlines) }.filter { !$0.isEmpty }
        let glyphs = pads.glyphs
        return VStack(alignment: .leading, spacing: 0) {
            // ---- head: badge, small line and title, the ×
            HStack(alignment: .top, spacing: 14) {
                DialogBadge(kind: spec.kind, icon: spec.icon)
                VStack(alignment: .leading, spacing: 3) {
                    if !spec.kicker.isEmpty {
                        Text(spec.kicker.uppercased()).font(Ct.font(11, .heavy)).tracking(1.4).foregroundColor(spec.kickerColor ?? kickerOf(spec.kind))
                            .lineLimit(spec.kickerLines).fixedSize(horizontal: false, vertical: true)
                    }
                    Text(spec.title).font(Ct.font(19, .heavy)).foregroundColor(Ct.text).fixedSize(horizontal: false, vertical: true)
                }
                .padding(.top, 1)
                .frame(maxWidth: .infinity, alignment: .leading)
                if spec.closeButton {
                    Button(action: spec.cancel) {
                        CtIcon(name: "close", color: Ct.textSoft).frame(width: 14, height: 14)
                            .frame(width: 32, height: 32).background(Circle().fill(Color.white.opacity(0.06)))
                    }
                    .buttonStyle(.plain)
                    .accessibilityLabel("Close")
                    .offset(x: 6, y: -4)
                    .keyboardShortcut(.cancelAction)
                }
            }
            .padding(.horizontal, 24)
            // ---- body: the text, then the pieces
            if !paragraphs.isEmpty || Content.self != EmptyView.self || spec.pieces != nil {
                let body = VStack(alignment: .leading, spacing: 10) {
                    ForEach(Array(paragraphs.enumerated()), id: \.offset) { _, p in
                        Text(p).font(Ct.font(15)).foregroundColor(Ct.textSoft).lineSpacing(4).fixedSize(horizontal: false, vertical: true)
                    }
                    if let pieces = spec.pieces { pieces }
                    content
                }
                .frame(maxWidth: .infinity, alignment: .leading)
                Group {
                    if scrolling {
                        ScrollView(showsIndicators: true) { body }
                    } else {
                        body
                    }
                }
                .padding(.top, 14)
                .padding(.leading, 24 + (spec.bodyBesideBadge ? 60 : 0))
                .padding(.trailing, 24)
            }
            // ---- foot: a quiet answer on the left, the others on the right
            if spec.primary != nil || spec.secondary != nil || spec.tertiary != nil {
                // In one row where they fit, else one under the other at the right (a narrow phone)
                ViewThatFits(in: .horizontal) {
                    HStack(spacing: 10) {
                        tertiaryAnswer(glyphs)
                        Spacer(minLength: 8)
                        secondaryAnswer(glyphs)
                        primaryAnswer(glyphs)
                    }
                    VStack(alignment: .trailing, spacing: 10) {
                        primaryAnswer(glyphs)
                        secondaryAnswer(glyphs)
                        tertiaryAnswer(glyphs)
                    }
                    .frame(maxWidth: .infinity, alignment: .trailing)
                }
                .padding(.top, 22)
                .padding(.horizontal, 24)
            }
        }
        .padding(.top, 24)
        .padding(.bottom, 20)
        .frame(width: width, alignment: .leading)
        .background(
            ZStack(alignment: .topLeading) {
                LinearGradient(stops: [.init(color: cardTop, location: 0), .init(color: cardMid, location: 0.42), .init(color: cardBottom, location: 1)],
                               startPoint: .top, endPoint: .bottom)
                // The kind's light from behind the badge, centred at 46, 26 as the desktop's and Android's (moved down as a
                // whole, its top edge showed as a line across the card)
                GeometryReader { g in
                    RadialGradient(colors: [spec.glow ?? glowOf(spec.kind), .clear],
                                   center: UnitPoint(x: 46 / max(1, g.size.width), y: 26 / max(1, g.size.height)), startRadius: 0, endRadius: 176)
                }
            }
            .clipShape(RoundedRectangle(cornerRadius: 22, style: .continuous))
        )
        .overlay(RoundedRectangle(cornerRadius: 22, style: .continuous).stroke(Color.white.opacity(0.11), lineWidth: 1))
    }

    @ViewBuilder private func tertiaryAnswer(_ glyphs: PadGlyphs?) -> some View {
        if let t = spec.tertiary {
            Button(t, action: spec.onTertiary)
                .buttonStyle(DialogAnswerStyle(kind: .text, glyph: "pyramid", glyphs: glyphs))
                .padFocus(id + ".t", layer: padLayer, spec.onTertiary)
        }
    }

    @ViewBuilder private func secondaryAnswer(_ glyphs: PadGlyphs?) -> some View {
        if let n = spec.secondary {
            Button(n, action: spec.onSecondary)
                .buttonStyle(DialogAnswerStyle(kind: .secondary, glyph: spec.secondaryGlyph ? "moon" : nil, glyphs: glyphs))
                .padFocus(id + ".s", layer: padLayer, spec.onSecondary)
        }
    }

    @ViewBuilder private func primaryAnswer(_ glyphs: PadGlyphs?) -> some View {
        if let y = spec.primary {
            Button(y, action: { if spec.primaryEnabled { spec.onPrimary() } })
                .buttonStyle(DialogAnswerStyle(kind: spec.isDanger ? .danger : .primary, glyph: "cross", glyphs: glyphs, enabled: spec.primaryEnabled))
                .disabled(!spec.primaryEnabled)
                .keyboardShortcut(.defaultAction)
                .padFocus(id + ".p", layer: padLayer) { if spec.primaryEnabled { spec.onPrimary() } }
        }
    }
}

/// The box over the dimmed screen: the card, in a little scale and fade, as the desktop's. Only its answers, the ×,
/// Escape and Circle close it (a tap beside it might skip something).
struct CtDialogLayer<Content: View>: View {
    let spec: DialogSpec
    var padLayer = 5
    @ViewBuilder var content: Content
    @State private var shown = false

    var body: some View {
        GeometryReader { geo in
            ZStack {
                scrim.ignoresSafeArea().contentShape(Rectangle()).onTapGesture {}
                DialogCard(spec: spec, room: geo.size, padLayer: padLayer) { content }
                    .scaleEffect(shown ? 1 : 0.96)
                    .opacity(shown ? 1 : 0)
            }
            .frame(width: geo.size.width, height: geo.size.height)
        }
        .onAppear { withAnimation(.easeOut(duration: 0.18)) { shown = true } }
    }
}

extension CtDialogLayer where Content == EmptyView {
    init(spec: DialogSpec, padLayer: Int = 5) {
        self.init(spec: spec, padLayer: padLayer) { EmptyView() }
    }
}

// MARK: - the box over everything

/// The boxes asked for from anywhere (`.ctDialog`), shown by DialogHost over everything, the newest on top.
final class DialogCenter: ObservableObject {
    static let shared = DialogCenter()
    struct Item: Identifiable {
        let id: String
        var spec: DialogSpec
    }
    @Published private(set) var items: [Item] = []

    func show(_ id: String, _ spec: DialogSpec) {
        if let i = items.firstIndex(where: { $0.id == id }) { items[i].spec = spec } else { items.append(Item(id: id, spec: spec)) }
    }

    func hide(_ id: String) { items.removeAll { $0.id == id } }
}

/// At the top of RootView: the box asked for last, over everything.
struct DialogHost: View {
    @ObservedObject private var center = DialogCenter.shared

    var body: some View {
        if let top = center.items.last {
            CtDialogLayer(spec: top.spec, padLayer: 8).id(top.id)
        }
    }
}

private struct DialogPresenter: ViewModifier {
    let shown: Bool
    let spec: () -> DialogSpec
    @State private var id = UUID().uuidString

    func body(content: Content) -> some View {
        // The box's words made now, while it is shown: a view of its own registers them as it appears
        content.background {
            if shown { DialogRegistrar(id: id, spec: spec()) }
        }
    }
}

/// Shows its box over everything while it is there (DialogPresenter).
private struct DialogRegistrar: View {
    let id: String
    let spec: DialogSpec

    var body: some View {
        Color.clear.frame(width: 0, height: 0)
            .onAppear { DialogCenter.shared.show(id, spec) }
            .onDisappear { DialogCenter.shared.hide(id) }
    }
}

extension View {
    /// The app's box over everything while `isPresented` (instead of the system's .alert). Its answers close it
    /// by what they do: set `isPresented` false in them.
    func ctDialog(isPresented: Bool, _ spec: @escaping () -> DialogSpec) -> some View {
        modifier(DialogPresenter(shown: isPresented, spec: spec))
    }

    /// The same for a value: shown while it is there.
    func ctDialog<T>(item: T?, _ spec: @escaping (T) -> DialogSpec) -> some View {
        modifier(DialogPresenter(shown: item != nil, spec: { item.map(spec) ?? DialogSpec(title: "") }))
    }
}

// MARK: - the console's passcode

/**
 The console asks for the passcode of the user on it (its 4-digit login PIN) while connecting, as the desktop's
 SessionPinDialog: the digits go straight in, Log in, and Cancel or Escape stop connecting. `incorrect`: the last
 one was not it. A layer of the session's view (put it over the game).
 */
struct PasscodeDialog: View {
    let consoleName: String
    let incorrect: Bool
    let logIn: (String) -> Void
    let cancel: () -> Void
    @State private var pin = ""
    @FocusState private var typing: Bool

    var body: some View {
        let ok = pin.count == 4
        let go = { if ok { logIn(pin); pin = "" } }
        CtDialogLayer(spec: DialogSpec(
            title: incorrect ? "That was not the passcode" : "Type your passcode",
            text: incorrect ? "The console did not take it. Your user on the console has a 4-digit passcode: type it again."
                : "Your user on the console has a 4-digit passcode, and the console asks for it now.",
            kind: incorrect ? .warning : .neutral, kicker: consoleName.isEmpty ? "Your console" : consoleName, icon: "lock", size: .small,
            primary: "Log in", onPrimary: go, secondary: "Cancel", onSecondary: cancel, primaryEnabled: ok
        )) {
            Group {
                if Streamer.shared.on {
                    SecureField("", text: $pin, prompt: Text("4 digits").font(Ct.font(15, .semibold)).tracking(0).foregroundColor(Ct.textDim))
                } else {
                    TextField("", text: $pin, prompt: Text("4 digits").font(Ct.font(15, .semibold)).tracking(0).foregroundColor(Ct.textDim))
                }
            }
            .keyboardType(.numberPad)
            .textContentType(.oneTimeCode)
            .focused($typing)
            .onChange(of: pin) { v in
                let digits = String(v.filter(\.isNumber).prefix(4))
                if digits != v { pin = digits }
            }
            .onSubmit(go)
            .font(Ct.font(24, .heavy)).tracking(12).foregroundColor(Ct.text)
            .padding(.horizontal, 16).frame(height: 52)
            .background(RoundedRectangle(cornerRadius: 14).fill(Ct.field))
            .overlay(RoundedRectangle(cornerRadius: 14).stroke(typing ? Color(hex: 0x8C52FF) : Color.white.opacity(0.12), lineWidth: typing ? 2 : 1))
            Text("To skip this next time, save it with PIN on the console’s card under Your consoles.")
                .font(Ct.font(13)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true)
        }
        .onAppear { DispatchQueue.main.asyncAfter(deadline: .now() + 0.25) { typing = true } }
    }
}

// MARK: - a page over the start page

/**
 A page over the start page, as the desktop's DialogView (Register, Pair, Console PIN, What it shares, PSN): the dark
 ground with the settings' purple glow, a title bar with Back, the title, its line (from 640 wide) and at the right the
 one thing the page is for (`button`, the brand's pill; Return presses it, Escape goes back). The content scrolls under
 it, as wide as `width` at most and centred (an iPad), the screen's width on an iPhone.
 */
struct CtPage<Content: View>: View {
    let title: String
    var header = ""
    var button: String? = nil
    var buttonEnabled = true
    var width: CGFloat = 640
    /// The page scrolls itself (a list, a web page): its content gets the room under the bar as it is.
    var scrolls = true
    let back: () -> Void
    var press: () -> Void = {}
    @ViewBuilder var content: Content
    @Environment(\.ctScreen) private var screen
    @ObservedObject private var pads = PadGlyphWatch.shared

    var body: some View {
        VStack(spacing: 0) {
            // ---- the title bar
            HStack(spacing: 14) {
                CtIconButton(icon: "back", label: "Back", size: 40, action: back)
                    .keyboardShortcut(.cancelAction)
                Text(title).font(Ct.font(screen.narrow ? 19 : 22, .heavy)).foregroundColor(Ct.text).lineLimit(1)
                    .layoutPriority(1)
                if !header.isEmpty && screen.width >= 640 {
                    Text(header).font(Ct.font(13)).foregroundColor(Ct.textSoft).lineLimit(1)
                }
                Spacer(minLength: 0)
                if let button {
                    if pads.glyphs != nil && buttonEnabled { OptionsGlyph().frame(width: 26, height: 26) }
                    Button(button, action: press)
                        .buttonStyle(CtButtonStyle(primary: true, h: 18, v: 10))
                        .opacity(buttonEnabled ? 1 : 0.5)
                        .disabled(!buttonEnabled)
                        .keyboardShortcut(.defaultAction)
                        .fixedSize()
                }
            }
            .padding(.horizontal, screen.narrow ? 16 : 32)
            .frame(height: 64)
            .overlay(alignment: .bottom) { Rectangle().fill(Color.white.opacity(0.06)).frame(height: 1) }
            // ---- the page
            if scrolls {
                ScrollView {
                    VStack(alignment: .leading, spacing: 16) { content }
                        .frame(maxWidth: width)
                        .padding(.horizontal, screen.narrow ? 16 : 24)
                        .padding(.top, screen.short ? 16 : 28).padding(.bottom, 28)
                        .frame(maxWidth: .infinity)
                }
                .scrollDismissesKeyboard(.interactively)
            } else {
                VStack(alignment: .leading, spacing: 16) { content }
                    .frame(maxWidth: width)
                    .padding(.horizontal, screen.narrow ? 16 : 24)
                    .padding(.top, screen.short ? 12 : 20).padding(.bottom, 16)
                    .frame(maxWidth: .infinity, maxHeight: .infinity)
            }
        }
        .background(
            ZStack(alignment: .top) {
                Ct.ground
                // A soft purple glow from the top left corner, as on the settings window
                Ellipse()
                    .fill(RadialGradient(stops: [.init(color: Color(red: 140 / 255, green: 82 / 255, blue: 1).opacity(0.14), location: 0),
                                                 .init(color: .clear, location: 0.7)],
                                         center: .center, startRadius: 0, endRadius: 900))
                    .frame(width: 1800, height: 760)
                    .offset(x: -900, y: -380 - 38)
                    .frame(maxWidth: .infinity, alignment: .leading)
                    .allowsHitTesting(false)
            }
            .clipped()
            .ignoresSafeArea()
        )
    }
}

/// A card of a page, as the desktop's FormCard: a heading, a sentence that says what the form is for, the fields, and
/// maybe a note under them (where to find the value asked for).
struct FormCard<Content: View>: View {
    var title = ""
    var text = ""
    var footnote = ""
    @ViewBuilder var content: Content

    var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            if !title.isEmpty { Text(title).font(Ct.font(20, .heavy)).foregroundColor(Ct.text).fixedSize(horizontal: false, vertical: true) }
            if !text.isEmpty {
                Text(text).font(Ct.font(14)).foregroundColor(Ct.textSoft).lineSpacing(2).fixedSize(horizontal: false, vertical: true).padding(.bottom, 4)
            }
            content
            if !footnote.isEmpty {
                Text(footnote).font(Ct.font(13)).foregroundColor(Ct.textDim).lineSpacing(2).fixedSize(horizontal: false, vertical: true).padding(.top, 4)
            }
        }
        .padding(.horizontal, 24).padding(.vertical, 22)
        .frame(maxWidth: .infinity, alignment: .leading)
        .background(RoundedRectangle(cornerRadius: 20, style: .continuous).fill(Ct.card))
        .overlay(RoundedRectangle(cornerRadius: 20, style: .continuous).stroke(Ct.line, lineWidth: 1))
    }
}

/// A field's label in a FormCard, as the desktop's.
struct FormLabel: View {
    let text: String
    init(_ text: String) { self.text = text }
    var body: some View { Text(text).font(Ct.font(14, .bold)).foregroundColor(Ct.textSoft) }
}

/// A page's text field, as the desktop's: the field's ground, its brand edge while it is typed in.
struct FormField: View {
    let prompt: String
    @Binding var text: String
    var keyboard: UIKeyboardType = .default
    var big = false
    var secure = false
    var submit: () -> Void = {}
    @FocusState private var focused: Bool

    var body: some View {
        Group {
            if secure {
                SecureField("", text: $text, prompt: Text(prompt).font(Ct.font(15, .semibold)).tracking(0).foregroundColor(Ct.textDim))
            } else {
                TextField("", text: $text, prompt: Text(prompt).font(Ct.font(15, .semibold)).tracking(0).foregroundColor(Ct.textDim))
            }
        }
        .font(Ct.font(big ? 22 : 16, big ? .heavy : .regular)).tracking(big ? 6 : 0).foregroundColor(Ct.text)
        .keyboardType(keyboard).textInputAutocapitalization(.never).autocorrectionDisabled()
        .focused($focused)
        .onSubmit(submit)
        .padding(.horizontal, 16).frame(height: big ? 54 : 48)
        .background(RoundedRectangle(cornerRadius: 14).fill(Ct.field))
        .overlay(RoundedRectangle(cornerRadius: 14).stroke(focused ? Color(hex: 0x8C52FF) : Color.white.opacity(0.12), lineWidth: focused ? 2 : 1))
    }
}

/// The controller's Options button (three lines), as the desktop's options.svg in the title bar.
struct OptionsGlyph: View {
    var body: some View {
        ZStack {
            Circle().fill(Color.white)
            VStack(spacing: 2.6) {
                ForEach(0..<3, id: \.self) { _ in Capsule().fill(Color(hex: 0x1B1340)).frame(width: 10, height: 2) }
            }
        }
        .accessibilityHidden(true)
    }
}
