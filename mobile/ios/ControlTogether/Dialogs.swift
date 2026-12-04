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
        let width = max(260, min(spec.width, room.width - 32))
        let paragraphs = spec.text.components(separatedBy: "\n\n").map { $0.trimmingCharacters(in: .whitespacesAndNewlines) }.filter { !$0.isEmpty }
        let glyphs = pads.glyphs
        VStack(alignment: .leading, spacing: 0) {
            // ---- head: badge, small line and title, the ×
            HStack(alignment: .top, spacing: 14) {
                DialogBadge(kind: spec.kind, icon: spec.icon)
                VStack(alignment: .leading, spacing: 3) {
                    if !spec.kicker.isEmpty {
                        Text(spec.kicker.uppercased()).font(Ct.font(11, .heavy)).tracking(1.4).foregroundColor(kickerOf(spec.kind)).lineLimit(1)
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
            // ---- body: the text, then the pieces; scrolls when the screen is small
            if !paragraphs.isEmpty || Content.self != EmptyView.self {
                ScrollView(showsIndicators: true) {
                    VStack(alignment: .leading, spacing: 10) {
                        ForEach(Array(paragraphs.enumerated()), id: \.offset) { _, p in
                            Text(p).font(Ct.font(15)).foregroundColor(Ct.textSoft).lineSpacing(4).fixedSize(horizontal: false, vertical: true)
                        }
                        content
                    }
                    .frame(maxWidth: .infinity, alignment: .leading)
                }
                .fixedSizeWhenFits()
                .padding(.top, 14)
                .padding(.leading, 24 + (spec.bodyBesideBadge ? 60 : 0))
                .padding(.trailing, 24)
            }
            // ---- foot: a quiet answer on the left, the others on the right
            if spec.primary != nil || spec.secondary != nil || spec.tertiary != nil {
                HStack(spacing: 10) {
                    if let t = spec.tertiary {
                        Button(t, action: spec.onTertiary)
                            .buttonStyle(DialogAnswerStyle(kind: .text, glyph: "pyramid", glyphs: glyphs))
                            .padFocus(id + ".t", layer: padLayer, spec.onTertiary)
                    }
                    Spacer(minLength: 8)
                    if let n = spec.secondary {
                        Button(n, action: spec.onSecondary)
                            .buttonStyle(DialogAnswerStyle(kind: .secondary, glyph: spec.secondaryGlyph ? "moon" : nil, glyphs: glyphs))
                            .padFocus(id + ".s", layer: padLayer, spec.onSecondary)
                    }
                    if let y = spec.primary {
                        Button(y, action: { if spec.primaryEnabled { spec.onPrimary() } })
                            .buttonStyle(DialogAnswerStyle(kind: spec.isDanger ? .danger : .primary, glyph: "cross", glyphs: glyphs, enabled: spec.primaryEnabled))
                            .disabled(!spec.primaryEnabled)
                            .keyboardShortcut(.defaultAction)
                            .padFocus(id + ".p", layer: padLayer) { if spec.primaryEnabled { spec.onPrimary() } }
                    }
                }
                .padding(.top, 22)
                .padding(.horizontal, 24)
            }
        }
        .padding(.top, 24)
        .padding(.bottom, 20)
        .frame(width: width, alignment: .leading)
        .frame(maxHeight: room.height - 48)
        .background(
            ZStack(alignment: .topLeading) {
                LinearGradient(stops: [.init(color: cardTop, location: 0), .init(color: cardMid, location: 0.42), .init(color: cardBottom, location: 1)],
                               startPoint: .top, endPoint: .bottom)
                // The kind's light from behind the badge
                RadialGradient(colors: [glowOf(spec.kind), .clear], center: UnitPoint(x: 46 / width, y: 0), startRadius: 0, endRadius: 176)
                    .offset(y: 26)
            }
            .clipShape(RoundedRectangle(cornerRadius: 22, style: .continuous))
        )
        .overlay(RoundedRectangle(cornerRadius: 22, style: .continuous).stroke(Color.white.opacity(0.11), lineWidth: 1))
        .onAppear {
            // Circle cancels; the controller's ring starts on the primary answer, as the desktop's
            PadFocus.shared.setBack(padLayer) { spec.cancel() }
            DispatchQueue.main.async { PadFocus.shared.focus(spec.primary != nil && spec.primaryEnabled ? id + ".p" : spec.secondary != nil ? id + ".s" : id + ".t") }
        }
        .onDisappear { PadFocus.shared.setBack(padLayer, nil) }
    }
}

private extension View {
    /// A scroll view as high as what it holds while that fits, then scrolling.
    @ViewBuilder func fixedSizeWhenFits() -> some View {
        if #available(iOS 16.4, *) { self.scrollBounceBehavior(.basedOnSize).fixedSize(horizontal: false, vertical: true) } else { self.fixedSize(horizontal: false, vertical: true) }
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
        content
            .onAppear { if shown { DialogCenter.shared.show(id, spec()) } }
            .onChange(of: shown) { on in if on { DialogCenter.shared.show(id, spec()) } else { DialogCenter.shared.hide(id) } }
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
                    SecureField("", text: $pin, prompt: Text("4 digits").foregroundColor(Ct.textDim))
                } else {
                    TextField("", text: $pin, prompt: Text("4 digits").foregroundColor(Ct.textDim))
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
