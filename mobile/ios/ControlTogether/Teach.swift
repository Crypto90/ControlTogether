// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Teaching a controller its buttons, as the desktop app's (settings/ControllersPage.qml's pop-up,
// then ControllerMappingDialog.qml): first the controller is picked by pressing one of its buttons;
// then for each PlayStation button, the one or two buttons of the controller that do it. Tap one,
// then press the controller's button; "Save the buttons" at the top right keeps it for this model of
// controller, Back leaves it as it was. "Also the sticks and L2 / R2" lets the sticks be taught too.
// The Reset flow (press a button of the controller that gets its own buttons back) is
// ResetTeachView, as the desktop's Reset… asks.
//
// While a page of these is open every button of the controllers comes here as it is (Pads.onRaw),
// before any mapping; nothing of it goes anywhere else.

import CTCore
import GameController
import QuartzCore
import SwiftUI

/// The PlayStation buttons in the desktop's order, named as its Teach dialog names them.
private let teachButtons: [(target: UInt32, name: String)] = [
    (UInt32(CT_BUTTON_CROSS), "Cross"), (UInt32(CT_BUTTON_CIRCLE), "Circle"), (UInt32(CT_BUTTON_SQUARE), "Square"),
    (UInt32(CT_BUTTON_TRIANGLE), "Triangle"),
    (UInt32(CT_BUTTON_DPAD_LEFT), "D-pad left"), (UInt32(CT_BUTTON_DPAD_RIGHT), "D-pad right"),
    (UInt32(CT_BUTTON_DPAD_UP), "D-pad up"), (UInt32(CT_BUTTON_DPAD_DOWN), "D-pad down"),
    (UInt32(CT_BUTTON_L1), "L1"), (UInt32(CT_BUTTON_R1), "R1"), (UInt32(CT_BUTTON_L3), "L3"), (UInt32(CT_BUTTON_R3), "R3"),
    (UInt32(CT_BUTTON_OPTIONS), "Options"), (UInt32(CT_BUTTON_SHARE), "Create / Share"), (UInt32(CT_BUTTON_TOUCHPAD), "Touchpad"),
    (UInt32(CT_BUTTON_PS), "PS button"),
    (Pads.targetL2, "L2"), (Pads.targetR2, "R2"),
    (Pads.targetLeftX, "Left stick X"), (Pads.targetLeftY, "Left stick Y"),
    (Pads.targetRightX, "Right stick X"), (Pads.targetRightY, "Right stick Y"),
    (Pads.targetMic, "Mic button"),
]

/// The desktop's colour for "Waiting for a button…".
private let waitingText = Color(hex: 0xFBD98C)

struct TeachView: View {
    @StateObject private var t: Teaching
    private let onClose: () -> Void

    init(pads: Pads, onClose: @escaping () -> Void) {
        _t = StateObject(wrappedValue: Teaching(pads: pads))
        self.onClose = onClose
    }

    var body: some View {
        GeometryReader { geo in
            ZStack {
                LinearGradient(colors: [Ct.ground, Ct.field], startPoint: .top, endPoint: .bottom).ignoresSafeArea()
                VStack(spacing: 0) {
                    titleBar(wide: geo.size.width >= 640)
                    if t.controller != nil {
                        ScrollView {
                            content(width: min(geo.size.width - 2 * gutter(geo.size.width), 980))
                                .padding(.horizontal, gutter(geo.size.width))
                                .padding(.vertical, 24)
                                .frame(maxWidth: .infinity)
                        }
                    } else {
                        Spacer()
                    }
                }
                if t.controller == nil {
                    TeachPopup(icon: "gamecontroller", title: "Press a button on the controller",
                               text: "Any button on the controller you want to teach. Then you show it which button is which.",
                               waiting: true, button: "Cancel", onButton: onClose)
                } else if let ask = t.asking {
                    let name = teachButtons[ask.index].name
                    TeachPopup(icon: "gamecontroller", kicker: "Controller buttons",
                               title: ask.which == 0 ? "Press the button for \(name)" : "Press a second button for \(name)",
                               text: "Press the button on your \(t.typeName.isEmpty ? "controller" : t.typeName) that should be \(name), or cancel.",
                               waiting: true, button: "Cancel", onButton: { t.asking = nil }, onOutside: { t.asking = nil })
                }
            }
        }
        .onAppear { t.start() }
        .onDisappear { t.stop() }
    }

    private func gutter(_ width: CGFloat) -> CGFloat { width < 600 ? 16 : 32 }

    /// Back, the controller's type, what the page is, and the one thing it is for.
    private func titleBar(wide: Bool) -> some View {
        VStack(spacing: 0) {
            HStack(spacing: 14) {
                Button(action: onClose) {
                    Image(systemName: "chevron.left").font(.system(size: 17, weight: .bold)).foregroundColor(Ct.text)
                        .frame(width: 40, height: 40).background(Circle().fill(Color.white.opacity(0.06)))
                }
                .accessibilityLabel("Back")
                VStack(alignment: .leading, spacing: 1) {
                    Text(t.typeName.isEmpty ? "Teach a controller its buttons" : t.typeName)
                        .font(Ct.font(22, .heavy)).foregroundColor(Ct.text).lineLimit(1)
                    if !wide && !t.typeName.isEmpty {
                        Text("Teach a controller its buttons").font(Ct.font(13)).foregroundColor(Ct.textSoft).lineLimit(1)
                    }
                }
                .layoutPriority(1)
                if wide && !t.typeName.isEmpty {
                    Text("Teach a controller its buttons").font(Ct.font(13)).foregroundColor(Ct.textSoft).lineLimit(1)
                }
                Spacer(minLength: 0)
                if t.controller != nil {
                    Button("Save the buttons") {
                        t.save()
                        onClose()
                    }
                    .buttonStyle(TeachPill(primary: true))
                    .disabled(!t.altered)
                }
            }
            .padding(.horizontal, wide ? 32 : 16)
            .frame(height: 64)
            Rectangle().fill(Color.white.opacity(0.06)).frame(height: 1)
        }
    }

    private func content(width: CGFloat) -> some View {
        VStack(alignment: .leading, spacing: 18) {
            section("Controller", nil) {
                HStack(alignment: .center, spacing: 12) {
                    VStack(alignment: .leading, spacing: 2) {
                        Text("Also the sticks and L2 / R2").font(Ct.font(15, .semibold)).foregroundColor(Ct.text)
                        Text("Teaches the sticks and the analogue triggers as well.").font(Ct.font(12)).foregroundColor(Ct.textDim)
                            .fixedSize(horizontal: false, vertical: true)
                    }
                    Spacer(minLength: 8)
                    Toggle("", isOn: $t.sticks).labelsHidden().tint(Ct.buttonFrom)
                        .accessibilityLabel("Also the sticks and L2 / R2")
                }
            }
            section("Buttons", "Tap a button, then press the one on your controller that should do it. A second one is optional. Save at the top right.") {
                let columns = width >= 900 ? 3 : width >= 560 ? 2 : 1
                LazyVGrid(columns: Array(repeating: GridItem(.flexible(), spacing: 10), count: columns), spacing: 8) {
                    ForEach(teachButtons.indices, id: \.self) { i in
                        tile(i)
                    }
                }
                .padding(.top, 16)
                .padding(.bottom, 14)
            }
        }
        .frame(width: max(0, width), alignment: .leading)
    }

    private func section<Content: View>(_ title: String, _ text: String?, @ViewBuilder _ body: () -> Content) -> some View {
        VStack(alignment: .leading, spacing: 0) {
            Text(title.uppercased()).font(Ct.font(12, .bold)).foregroundColor(Ct.heading).padding(.bottom, 10)
            CtCard {
                if let text {
                    Text(text).font(Ct.font(13)).foregroundColor(Ct.textSoft).fixedSize(horizontal: false, vertical: true)
                }
                body()
            }
        }
    }

    /// One PlayStation button: its name, and the one or two of the controller's that do it.
    private func tile(_ i: Int) -> some View {
        let b = teachButtons[i]
        let sources = t.table[b.target] ?? []
        return HStack(spacing: 6) {
            Text(b.name).font(Ct.font(14, .bold)).foregroundColor(Ct.text).lineLimit(1).truncationMode(.tail)
                .frame(maxWidth: .infinity, alignment: .leading)
            slot(i, which: 0, source: sources.first)
            slot(i, which: 1, source: sources.count > 1 ? sources[1] : nil)
        }
        .padding(.leading, 14)
        .padding(.trailing, 8)
        .frame(height: 50)
        .background(RoundedRectangle(cornerRadius: 12).fill(Color.white.opacity(0.03)))
        .overlay(RoundedRectangle(cornerRadius: 12).stroke(Ct.line, lineWidth: 1))
    }

    private func slot(_ i: Int, which: Int, source: String?) -> some View {
        let name = teachButtons[i].name
        let label = source.map { t.sourceName($0) }
        return Button {
            t.ask(i, which: which)
        } label: {
            ZStack {
                if let label {
                    Text(label).font(Ct.font(13, .heavy)).foregroundColor(Ct.text).lineLimit(1).truncationMode(.tail)
                        .padding(.horizontal, 4)
                } else {
                    HStack(spacing: 4) {
                        if which == 1 { Image(systemName: "plus").font(.system(size: 11, weight: .bold)).foregroundColor(Ct.textDim) }
                        Text(which == 0 ? "Not set" : "Add").font(Ct.font(12, .bold)).foregroundColor(Ct.textDim)
                    }
                }
            }
            .frame(minWidth: 76, minHeight: 34)
            .background(RoundedRectangle(cornerRadius: 10).fill(label != nil ? Ct.field : Color.clear))
            .overlay(RoundedRectangle(cornerRadius: 10).stroke(Color.white.opacity(label != nil ? 0.14 : 0.09), lineWidth: 1))
            .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .accessibilityLabel(which == 0 ? "\(name): \(label ?? "not set")" : "\(name), second button: \(label ?? "none")")
    }
}

/**
 The desktop's Reset…: the controller whose button is pressed gets back the buttons it came with;
 then it says whether it had been taught. Shown over the page that opens it.
 */
struct ResetTeachView: View {
    @StateObject private var r: Resetting
    private let onClose: () -> Void

    init(pads: Pads, onClose: @escaping () -> Void) {
        _r = StateObject(wrappedValue: Resetting(pads: pads))
        self.onClose = onClose
    }

    var body: some View {
        Group {
            switch r.result {
            case .none:
                TeachPopup(icon: "gamecontroller", title: "Press a button on the controller",
                           text: "Any button on the controller that should get back the buttons it came with.",
                           waiting: true, button: "Cancel", onButton: onClose)
            case .some(true):
                TeachPopup(icon: "checkmark", tone: .done, title: "Its buttons are back",
                           text: "The controller has the buttons it came with again.",
                           waiting: false, button: "OK", onButton: { if r.settled { onClose() } })
            case .some(false):
                TeachPopup(icon: "info", tone: .info, title: "Nothing to reset",
                           text: "This controller was never taught here: it has the buttons it came with.",
                           waiting: false, button: "OK", onButton: { if r.settled { onClose() } })
            }
        }
        .onAppear { r.start() }
        .onDisappear { r.stop() }
    }
}

// ---------------------------------------------------------------- the pop-up

/// The desktop's capture pop-up: an icon, a title and a line, "Waiting for a button…" and one button.
private struct TeachPopup: View {
    enum Tone { case ask, done, info }

    let icon: String
    var tone: Tone = .ask
    var kicker: String?
    let title: String
    let text: String
    let waiting: Bool
    let button: String
    let onButton: () -> Void
    /// A tap beside it (the slot's pop-up closes so, as the desktop's); nil: it stays.
    var onOutside: (() -> Void)?
    @State private var dim = false

    var body: some View {
        ZStack {
            Color(red: 5 / 255, green: 5 / 255, blue: 20 / 255).opacity(0.62).ignoresSafeArea()
                .contentShape(Rectangle())
                .onTapGesture { onOutside?() }
            VStack(alignment: .leading, spacing: 16) {
                HStack(alignment: .top, spacing: 14) {
                    RoundedRectangle(cornerRadius: 14).fill(iconGround).frame(width: 48, height: 48)
                        .overlay(Image(systemName: tone == .info ? "info.circle" : icon)
                            .font(.system(size: 22, weight: .semibold)).foregroundColor(iconColour))
                    VStack(alignment: .leading, spacing: 6) {
                        if let kicker {
                            Text(kicker.uppercased()).font(Ct.font(12, .bold)).foregroundColor(Ct.heading)
                        }
                        Text(title).font(Ct.font(18, .heavy)).foregroundColor(Ct.text).fixedSize(horizontal: false, vertical: true)
                        Text(text).font(Ct.font(14)).foregroundColor(Ct.textSoft).lineSpacing(2).fixedSize(horizontal: false, vertical: true)
                    }
                }
                HStack(spacing: 8) {
                    if waiting {
                        Circle().fill(Ct.wait).frame(width: 8, height: 8).opacity(dim ? 0.25 : 1)
                            .animation(.easeInOut(duration: 0.65).repeatForever(autoreverses: true), value: dim)
                            .onAppear { dim = true }
                        Text("Waiting for a button…").font(Ct.font(13, .bold)).foregroundColor(waitingText)
                    }
                    Spacer(minLength: 0)
                    Button(button, action: onButton).buttonStyle(TeachPill(primary: !waiting))
                }
            }
            .padding(24)
            .frame(maxWidth: 460)
            .background(RoundedRectangle(cornerRadius: 20).fill(Ct.popup))
            .overlay(RoundedRectangle(cornerRadius: 20).stroke(Ct.lineStrong, lineWidth: 1))
            .padding(.horizontal, 16)
        }
    }

    private var iconGround: Color {
        switch tone {
        case .done: return Color(red: 52 / 255, green: 211 / 255, blue: 153 / 255).opacity(0.14)
        default: return Color(red: 140 / 255, green: 82 / 255, blue: 1).opacity(0.16)
        }
    }

    private var iconColour: Color {
        switch tone {
        case .done: return Color(hex: 0x9FF0CC)
        default: return Color(hex: 0xCDB6FF)
        }
    }
}

/// A small pill as the app's: filled for the one thing, quiet for the rest.
private struct TeachPill: ButtonStyle {
    var primary = true
    @Environment(\.isEnabled) private var enabled

    func makeBody(configuration: Configuration) -> some View {
        configuration.label
            .font(Ct.font(14, .bold))
            .foregroundColor(enabled ? .white : Ct.textDim)
            .padding(.horizontal, 14)
            .padding(.vertical, 8)
            .background(Capsule().fill(primary && enabled ? AnyShapeStyle(Ct.buttonGradient) : AnyShapeStyle(Ct.cardHigh)))
            .overlay(Capsule().stroke(primary && enabled ? Color.clear : Ct.lineStrong, lineWidth: 1))
            .opacity(configuration.isPressed ? 0.8 : 1)
    }
}

// ---------------------------------------------------------------- the teaching under way

/// Which slot is being taught: the button's place in the list, and its first (0) or second (1) one.
private struct Ask: Equatable {
    let index: Int
    let which: Int
}

/**
 The controller being taught, its table as changed here (each PlayStation button to the one or two
 of its sources that do it), and the slot waiting for a button. Main thread.
 */
private final class Teaching: ObservableObject {
    @Published private(set) var controller: GCController?
    @Published private(set) var table: [UInt32: [String]] = [:]
    @Published private(set) var altered = false
    @Published var asking: Ask?
    /// Also the sticks and L2 / R2: off each time the page opens, as on the desktop.
    @Published var sticks = false {
        didSet { pads.teachSticks = sticks }
    }

    private let pads: Pads
    /// The table as it was when the controller was picked: "Save the buttons" only for a change.
    private var applied: [UInt32: [String]] = [:]
    /// Right after the controller was picked its button is still on its way: nothing counts for a moment.
    private var settleUntil: CFTimeInterval = 0

    init(pads: Pads) {
        self.pads = pads
    }

    /// The controller's type, as the desktop's title shows it.
    var typeName: String {
        guard let c = controller else { return "" }
        if let v = c.vendorName, !v.isEmpty { return v }
        return c.productCategory
    }

    func start() {
        sticks = false
        pads.teachSticks = false
        settleUntil = CACurrentMediaTime() + 0.3
        pads.onRaw = { [weak self] c, source, down in self?.raw(c, source, down) }
    }

    func stop() {
        pads.onRaw = nil
        pads.teachSticks = false
    }

    func sourceName(_ source: String) -> String { pads.sourceName(controller, source) }

    private func raw(_ c: GCController, _ source: String, _ down: Bool) {
        guard down else { return }
        let now = CACurrentMediaTime()
        guard now >= settleUntil else { return }
        guard let current = controller else {
            // The first button picks the controller; its buttons come after it
            controller = c
            table = pads.teachTable(c)
            applied = table
            altered = false
            settleUntil = now + 0.3
            return
        }
        guard c === current, let ask = asking else { return }
        teach(teachButtons[ask.index].target, source: source, which: ask.which)
        asking = nil
    }

    func ask(_ index: Int, which: Int) {
        asking = Ask(index: index, which: which)
    }

    /**
     The source does this PlayStation button from now on, as its first or second one, and nothing
     else: the button it did before lets go of it, and the one in that slot before lets go too.
     */
    private func teach(_ target: UInt32, source: String, which: Int) {
        if table[target]?.contains(source) == true { return }
        for (t, list) in table where list.contains(source) {
            let rest = list.filter { $0 != source }
            table[t] = rest.isEmpty ? nil : rest
        }
        var list = table[target] ?? []
        if list.count > which { list.remove(at: which) }
        if which == 0 { list.insert(source, at: 0) } else { list.append(source) }
        table[target] = Array(list.prefix(2))
        altered = table != applied
    }

    func save() {
        guard let c = controller else { return }
        pads.saveTeach(c, table)
    }
}

/// The desktop's Reset…: waits for a button, then gives that controller its own buttons back.
private final class Resetting: ObservableObject {
    /// nil while waiting; then whether it had been taught.
    @Published private(set) var result: Bool?
    /// A moment after the result shows, OK counts (a press still going through is not an answer).
    @Published private(set) var settled = false
    private let pads: Pads
    private var settleUntil: CFTimeInterval = 0

    init(pads: Pads) {
        self.pads = pads
    }

    func start() {
        settleUntil = CACurrentMediaTime() + 0.3
        pads.onRaw = { [weak self] c, _, down in self?.raw(c, down) }
    }

    func stop() {
        pads.onRaw = nil
    }

    private func raw(_ c: GCController, _ down: Bool) {
        guard down, result == nil, CACurrentMediaTime() >= settleUntil else { return }
        result = pads.resetTeach(c)
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.5) { [weak self] in self?.settled = true }
    }
}
