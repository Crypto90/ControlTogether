// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The parts of the Join and Host pages (JoinPage.swift, HostPage.swift) in the desktop's look
// (gui/src/qml/controls), as the Android app's (ui/HostJoinParts.kt): the page with its title bar
// (DialogView), the small capital headings (SectionLabel), the labels of a room (Badge), a choice as
// a card (HostDialog's ChoiceCard), a row that is on or off (ToggleRow), a few choices side by side
// (Segmented), the room's size (Stepper), a choice from a list (ComboBox), a field, radio buttons and
// check boxes, and the pill buttons (PillButton: primary, brand, ghost).

import SwiftUI
import UIKit

/// The desktop's line colour of the pages: a card's edge, a field's.
let pageLine = Color.white.opacity(0.08)

/// The page's margin at the sides: the desktop's 16 under 600, 32 from it (22 on a short screen).
func pageGutter(_ s: CtScreen) -> CGFloat { s.narrow ? 16 : s.short ? 22 : 32 }

/**
 A page as the desktop's (DialogView, JoinDialog): the whole screen, a soft glow from the top left,
 the title bar, what scrolls under it, a bar at the bottom. Back (and Escape on a keyboard) closes it.
 */
struct PageFrame<Bar: View, Content: View>: View {
    @Environment(\.ctScreen) private var screen
    let title: String
    let back: () -> Void
    @ViewBuilder var bar: Bar
    var footer: AnyView? = nil
    @ViewBuilder var content: Content

    var body: some View {
        VStack(spacing: 0) {
            VStack(alignment: .leading, spacing: 0) { bar }
                .padding(.horizontal, pageGutter(screen))
                .padding(.top, screen.short ? 6 : 12).padding(.bottom, screen.short ? 8 : 12)
            Rectangle().fill(Color.white.opacity(0.06)).frame(height: 1)
            content.frame(maxWidth: .infinity, maxHeight: .infinity)
            if let footer {
                Rectangle().fill(pageLine).frame(height: 1)
                footer.background(Ct.ground.opacity(0.92))
            }
        }
        .background(
            ZStack(alignment: .topLeading) {
                Ct.ground
                // The desktop's soft purple glow from the top left corner (an ellipse 900 wide, 400 high)
                Ellipse()
                    .fill(RadialGradient(colors: [Color(hex: 0x8C52FF).opacity(0.16), Color(hex: 0x8C52FF).opacity(0)],
                                         center: .center, startRadius: 0, endRadius: 630))
                    .frame(width: 1260, height: 560)
                    .offset(x: -630, y: -320)
            }
            .ignoresSafeArea()
        )
        .contentShape(Rectangle())
    }
}

/// Back and the title, as the desktop's title bar; what stands beside it (the invite field, Hosting as).
struct TitleRow<Trailing: View>: View {
    @Environment(\.ctScreen) private var screen
    let title: String
    let back: () -> Void
    @ViewBuilder var trailing: Trailing

    var body: some View {
        HStack(spacing: 14) {
            Button(action: back) {
                CtIcon(name: "back").frame(width: 21, height: 21)
                    .frame(width: screen.short ? 40 : 46, height: screen.short ? 40 : 46)
                    .background(RoundedRectangle(cornerRadius: 14, style: .continuous).fill(Color.white.opacity(0.05)))
                    .overlay(RoundedRectangle(cornerRadius: 14, style: .continuous).stroke(Color.white.opacity(0.09), lineWidth: 1))
                    .contentShape(RoundedRectangle(cornerRadius: 14))
            }
            .buttonStyle(.plain)
            .keyboardShortcut(.cancelAction)
            .accessibilityLabel("Back")
            Text(title).font(Ct.font(screen.short ? 19 : 22, .heavy)).foregroundColor(Ct.text).lineLimit(1)
                .layoutPriority(1)
            trailing
        }
        .frame(minHeight: screen.short ? 44 : 52)
    }
}

extension TitleRow where Trailing == EmptyView {
    init(title: String, back: @escaping () -> Void) {
        self.title = title
        self.back = back
        self.trailing = EmptyView()
    }
}

/// The small capital heading over a group, as the desktop's SectionLabel ("FIND A ROOM", "WHO CAN JOIN").
struct SectionLabel: View {
    let text: String
    var body: some View {
        Text(text.uppercased()).font(Ct.font(12, .heavy)).kerning(1.4).foregroundColor(Ct.headingSoft)
    }
}

/// A field's small title above it ("Language", "Title").
struct FieldLabel: View {
    let text: String
    var body: some View {
        Text(text).font(Ct.font(13, .bold)).foregroundColor(Ct.textSoft).padding(.bottom, 5)
    }
}

/// A card of a page: the desktop's C.Card.
struct PageCard<Content: View>: View {
    var padding: CGFloat = 16
    @ViewBuilder var content: Content
    var body: some View {
        VStack(alignment: .leading, spacing: 0) { content }
            .padding(padding)
            .frame(maxWidth: .infinity, alignment: .leading)
            .background(RoundedRectangle(cornerRadius: 18, style: .continuous).fill(Ct.card))
            .overlay(RoundedRectangle(cornerRadius: 18, style: .continuous).stroke(pageLine, lineWidth: 1))
    }
}

/// The labels on a room, as the desktop's Badge: its tone keeps its meaning everywhere.
enum BadgeTone {
    case good, wait, brand, neutral, play, door, web, system, bad

    /// Fill, words, dot (the desktop's Badge.qml).
    var colours: (Color, Color, Color) {
        switch self {
        case .good: return (Color(hex: 0x34D399).opacity(0x1F / 255), Color(hex: 0x9FF0CC), Color(hex: 0x34D399))
        case .wait: return (Color(hex: 0xF5B942).opacity(0x1F / 255), Color(hex: 0xFBD98C), Color(hex: 0xF5B942))
        case .brand: return (Color(hex: 0x8C52FF).opacity(0x24 / 255), Color(hex: 0xCDB6FF), Color(hex: 0xA77BFF))
        case .neutral: return (Color.white.opacity(0x14 / 255), Color(hex: 0xE7E4FA), Color(hex: 0xE7E4FA))
        case .play: return (Color(hex: 0x00F2FF).opacity(0x1C / 255), Color(hex: 0x9EF7FF), Color(hex: 0x00F2FF))
        case .door: return (Color(hex: 0x8C52FF).opacity(0x33 / 255), Color(hex: 0xD8C6FF), Color(hex: 0xA77BFF))
        case .web: return (Color(hex: 0x34D399).opacity(0x24 / 255), Color(hex: 0x9FF0CC), Color(hex: 0x34D399))
        case .system: return (Color(hex: 0x4F8CFF).opacity(0x24 / 255), Color(hex: 0xC4D8FF), Color(hex: 0x4F8CFF))
        case .bad: return (Color(hex: 0xF0466E).opacity(0x24 / 255), Color(hex: 0xFFC2D1), Color(hex: 0xF0466E))
        }
    }
}

struct Badge: View {
    let text: String
    var tone: BadgeTone = .neutral
    var dot = false
    var small = true

    var body: some View {
        let c = tone.colours
        HStack(spacing: 6) {
            if dot { Circle().fill(c.2).frame(width: 7, height: 7) }
            Text(text).font(Ct.font(small ? 11.5 : 12, .bold)).foregroundColor(c.1).lineLimit(1)
        }
        .padding(.horizontal, small ? 9 : 10)
        .frame(height: small ? 22 : 24)
        .background(Capsule().fill(c.0))
    }
}

/// On Twitch: the desktop's filled purple label with its white dot.
struct TwitchBadge: View {
    let text: String
    var body: some View {
        HStack(spacing: 6) {
            Circle().fill(Color.white).frame(width: 6, height: 6)
            Text(text).font(Ct.font(11.5, .heavy)).foregroundColor(.white).lineLimit(1)
        }
        .padding(.horizontal, 9).frame(height: 22)
        .background(Capsule().fill(Color(hex: 0x8C52FF)))
    }
}

/// A line icon on a small tinted square, as the desktop's IconTile.
struct IconTile: View {
    let icon: String
    var tint = Color.white.opacity(0.07)
    var color = Color(hex: 0xD9D5F2)
    var size: CGFloat = 34
    var body: some View {
        CtIcon(name: icon, color: color).frame(width: size * 0.53, height: size * 0.53)
            .frame(width: size, height: size)
            .background(RoundedRectangle(cornerRadius: 10, style: .continuous).fill(tint))
    }
}

/**
 A choice as a card, as the desktop's ChoiceCard: what stands in front, its title and a line about
 it, the round tick on the right for things (consoles); chosen in the brand's colour. `compact` for
 the choices inside a group (Who gets in).
 */
struct ChoiceCard<Leading: View>: View {
    let title: String
    let subtitle: String
    let chosen: Bool
    var subtitleColor = Ct.textSoft
    var tick = false
    var compact = false
    var enabled = true
    /// The line about it at most so many lines (a short screen: 2).
    var subtitleLines: Int?
    let action: () -> Void
    @ViewBuilder var leading: Leading

    var body: some View {
        let radius: CGFloat = compact ? 14 : 16
        Button(action: action) {
            HStack(spacing: compact ? 10 : 12) {
                leading
                VStack(alignment: .leading, spacing: 2) {
                    Text(title).font(Ct.font(compact ? 13 : 15, compact ? .bold : .heavy))
                        .foregroundColor(!enabled ? Ct.textDim : compact && !chosen ? Color(hex: 0xE7E4FA) : Ct.text)
                        .lineLimit(compact ? 2 : 1)
                    if !subtitle.isEmpty {
                        Text(subtitle).font(Ct.font(13)).foregroundColor(enabled ? subtitleColor : Ct.textDim)
                            .lineLimit(subtitleLines).fixedSize(horizontal: false, vertical: true)
                    }
                }
                .frame(maxWidth: .infinity, alignment: .leading)
                if tick {
                    ZStack {
                        Circle().fill(chosen ? Color(hex: 0x8C52FF) : Color.clear)
                        Circle().stroke(chosen ? Color(hex: 0x8C52FF) : Color.white.opacity(0.28), lineWidth: 2)
                        if chosen { CtIcon(name: "check").frame(width: 12, height: 12) }
                    }
                    .frame(width: 22, height: 22)
                }
            }
            .padding(.horizontal, compact ? 12 : 14).padding(.vertical, 8)
            .frame(maxWidth: .infinity, minHeight: compact ? 48 : 60, maxHeight: .infinity, alignment: .leading)
            .background(RoundedRectangle(cornerRadius: radius, style: .continuous)
                .fill(chosen ? Color(hex: 0x8C52FF).opacity(compact ? 0.16 : 0.14) : Color.white.opacity(0.04)))
            .overlay(RoundedRectangle(cornerRadius: radius, style: .continuous)
                .stroke(chosen ? Color(hex: 0x8C52FF) : Color.white.opacity(0.1), lineWidth: chosen || !compact ? 2 : 1))
            .contentShape(RoundedRectangle(cornerRadius: radius))
        }
        .buttonStyle(.plain)
        .disabled(!enabled)
        .accessibilityAddTraits(chosen ? .isSelected : [])
    }
}

/// On or off, as the desktop's Toggle: only drawn; the row it is in is what one presses.
struct ToggleKnob: View {
    let on: Bool
    var enabled = true
    var body: some View {
        ZStack(alignment: on ? .trailing : .leading) {
            Capsule().fill(!enabled ? Color(hex: 0x2A2640) : on ? Color(hex: 0x7A3CF5) : Color(hex: 0x3A3458))
            Circle().fill(enabled ? Color.white : Color(hex: 0x8F8AAD)).frame(width: 20, height: 20).padding(3)
        }
        .frame(width: 44, height: 26)
        .animation(.easeOut(duration: 0.12), value: on)
    }
}

/// A setting that is on or off as a row, as the desktop's ToggleRow: an icon, what it is, a line, the switch.
struct PageToggleRow: View {
    let title: String
    let subtitle: String
    @Binding var on: Bool
    var icon: String?
    var enabled = true

    var body: some View {
        Button { on.toggle() } label: {
            HStack(spacing: 12) {
                if let icon { IconTile(icon: icon, tint: Color(hex: 0x7C86FF).opacity(0.14), color: Ct.headingSoft) }
                VStack(alignment: .leading, spacing: 1) {
                    Text(title).font(Ct.font(14, .heavy)).foregroundColor(enabled ? Ct.text : Ct.textDim)
                    if !subtitle.isEmpty {
                        Text(subtitle).font(Ct.font(12)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true)
                    }
                }
                .frame(maxWidth: .infinity, alignment: .leading)
                ToggleKnob(on: on, enabled: enabled)
            }
            .padding(.leading, 12).padding(.trailing, 14).padding(.vertical, 10)
            .frame(maxWidth: .infinity, minHeight: 56, maxHeight: .infinity)
            .background(RoundedRectangle(cornerRadius: 14, style: .continuous).fill(Color.white.opacity(0.03)))
            .overlay(RoundedRectangle(cornerRadius: 14, style: .continuous).stroke(pageLine, lineWidth: 1))
            .contentShape(RoundedRectangle(cornerRadius: 14))
        }
        .buttonStyle(.plain)
        .disabled(!enabled)
        .accessibilityValue(on ? "On" : "Off")
    }
}

/// Two to four choices side by side, as the desktop's Segmented: the chosen one in the button's purple.
struct Segmented: View {
    let items: [String]
    let chosen: Int
    let pick: (Int) -> Void

    var body: some View {
        HStack(spacing: 2) {
            ForEach(Array(items.enumerated()), id: \.offset) { i, label in
                Button { pick(i) } label: {
                    Text(label).font(Ct.font(13, i == chosen ? .heavy : .bold))
                        .foregroundColor(i == chosen ? .white : Color(hex: 0xD9D5F2))
                        .multilineTextAlignment(.center).lineLimit(2).minimumScaleFactor(0.85)
                        .padding(.horizontal, 8).padding(.vertical, 6)
                        .frame(maxWidth: .infinity, minHeight: 38)
                        .background(RoundedRectangle(cornerRadius: 9, style: .continuous).fill(i == chosen ? Color(hex: 0x7A3CF5) : Color.clear))
                        .contentShape(Rectangle())
                }
                .buttonStyle(.plain)
                .accessibilityAddTraits(i == chosen ? .isSelected : [])
            }
        }
        .padding(3)
        .background(RoundedRectangle(cornerRadius: 12, style: .continuous).fill(Ct.field))
        .overlay(RoundedRectangle(cornerRadius: 12, style: .continuous).stroke(pageLine, lineWidth: 1))
    }
}

/// − the number +, as the desktop's Stepper (Room size).
struct RoomStepper: View {
    let value: Int
    let from: Int
    let to: Int
    let change: (Int) -> Void

    var body: some View {
        HStack(spacing: 0) {
            step("minus", "Fewer players", value > from) { change(value - 1) }
            Text("\(value)").font(Ct.font(18, .heavy)).foregroundColor(Ct.text).frame(minWidth: 34)
            step("plus", "More players", value < to) { change(value + 1) }
        }
    }

    private func step(_ icon: String, _ label: String, _ enabled: Bool, _ go: @escaping () -> Void) -> some View {
        Button(action: go) {
            CtIcon(name: icon, color: enabled ? Ct.text : Ct.textDim.opacity(0.5)).frame(width: 16, height: 16)
                .frame(width: 36, height: 36)
                .background(RoundedRectangle(cornerRadius: 10, style: .continuous).fill(Color.white.opacity(0.07)))
        }
        .buttonStyle(.plain)
        .disabled(!enabled)
        .accessibilityLabel(label)
    }
}

/// A choice from a list, as the desktop's ComboBox: the chosen one in a field with its arrow; the list opens from it.
struct ChoiceField: View {
    let label: String
    let items: [(String, String)]
    let chosen: String
    let pick: (String) -> Void

    var body: some View {
        Menu {
            ForEach(items, id: \.0) { item in
                Button { pick(item.0) } label: {
                    if item.0 == chosen { Label(item.1, systemImage: "checkmark") } else { Text(item.1) }
                }
            }
        } label: {
            HStack(spacing: 8) {
                Text(items.first { $0.0 == chosen }?.1 ?? items.first?.1 ?? "").font(Ct.font(14, .semibold)).foregroundColor(Ct.text)
                    .lineLimit(1).frame(maxWidth: .infinity, alignment: .leading)
                CtIcon(name: "chevron-down", color: Ct.textSoft).frame(width: 16, height: 16)
            }
            .padding(.leading, 12).padding(.trailing, 10)
            .frame(height: 44)
            .background(RoundedRectangle(cornerRadius: 12, style: .continuous).fill(Ct.field))
            .overlay(RoundedRectangle(cornerRadius: 12, style: .continuous).stroke(Ct.lineStrong, lineWidth: 1))
            .contentShape(Rectangle())
        }
        .accessibilityLabel(label)
    }
}

/// One of a few, with the desktop's round radio button; the chosen row tinted (Order).
struct RadioRow: View {
    let text: String
    let chosen: Bool
    let action: () -> Void
    var body: some View {
        Button(action: action) {
            HStack(spacing: 12) {
                ZStack {
                    Circle().stroke(chosen ? Color(hex: 0xA77BFF) : Color.white.opacity(0.3), lineWidth: 2)
                    if chosen { Circle().fill(Color(hex: 0xA77BFF)).frame(width: 10, height: 10) }
                }
                .frame(width: 20, height: 20)
                Text(text).font(Ct.font(14, .bold)).foregroundColor(Ct.text)
                Spacer(minLength: 0)
            }
            .padding(.horizontal, 12).frame(height: 42)
            .background(RoundedRectangle(cornerRadius: 10, style: .continuous).fill(chosen ? Color(hex: 0x8C52FF).opacity(0.16) : Color.clear))
            .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .accessibilityAddTraits(chosen ? .isSelected : [])
    }
}

/// On or off with the desktop's square check box, the words beside it (Hide full rooms).
struct CheckRow: View {
    let text: String
    @Binding var on: Bool
    var body: some View {
        Button { on.toggle() } label: {
            HStack(spacing: 12) {
                ZStack {
                    RoundedRectangle(cornerRadius: 5).fill(on ? Color(hex: 0x7A3CF5) : Color.clear)
                    RoundedRectangle(cornerRadius: 5).stroke(on ? Color(hex: 0x7A3CF5) : Color.white.opacity(0.3), lineWidth: 2)
                    if on { CtIcon(name: "check").frame(width: 13, height: 13) }
                }
                .frame(width: 20, height: 20)
                Text(text).font(Ct.font(14, .semibold)).foregroundColor(Ct.text)
                Spacer(minLength: 0)
            }
            .padding(.horizontal, 8).padding(.vertical, 6).frame(minHeight: 40)
            .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .accessibilityValue(on ? "On" : "Off")
    }
}

/// A field of the pages, as the desktop's: in the field's colour, its edge in the focus colour while one types, an icon in front.
struct PageField: View {
    let placeholder: String
    @Binding var text: String
    var icon: String?
    var height: CGFloat = 44
    var hidden = false
    var bare = false
    var size: CGFloat = 14
    var submit: SubmitLabel = .done
    var go: (() -> Void)?
    var focus: FocusState<Bool>.Binding?
    @FocusState private var own: Bool

    var body: some View {
        let focused = focus?.wrappedValue ?? own
        HStack(spacing: 10) {
            if let icon { CtIcon(name: icon, color: Ct.textSoft).frame(width: 16, height: 16) }
            Group {
                if hidden {
                    SecureField("", text: $text, prompt: Text(placeholder).foregroundColor(Ct.textDim))
                } else {
                    TextField("", text: $text, prompt: Text(placeholder).foregroundColor(Ct.textDim))
                }
            }
            .font(Ct.font(size, .semibold)).foregroundColor(Ct.text)
            .textInputAutocapitalization(.never).autocorrectionDisabled()
            .submitLabel(submit).onSubmit { go?() }
            .modifier(FieldFocus(focus: focus, own: $own))
        }
        .padding(.horizontal, bare ? 0 : 12)
        .frame(height: height)
        .background(bare ? nil : RoundedRectangle(cornerRadius: 12, style: .continuous).fill(Ct.field))
        .overlay(bare ? nil : RoundedRectangle(cornerRadius: 12, style: .continuous).stroke(focused ? Ct.focus : Ct.lineStrong, lineWidth: focused ? 2 : 1))
    }
}

/// The field's focus: the caller's (to move it there, to light up the bar around it), else its own.
private struct FieldFocus: ViewModifier {
    let focus: FocusState<Bool>.Binding?
    let own: FocusState<Bool>.Binding
    func body(content: Content) -> some View {
        if let focus { content.focused(focus) } else { content.focused(own) }
    }
}

/// The desktop's PillButton: primary the button's purple, brand the gradient, ghost the quiet one; 44 high, small 34.
struct PillButtonStyle: ButtonStyle {
    var kind = "primary"
    var small = false
    var minWidth: CGFloat = 0
    @Environment(\.isEnabled) private var enabled

    func makeBody(configuration: Configuration) -> some View {
        // Disabled: the desktop's (its own colours, faded)
        let fill: AnyShapeStyle = kind == "brand"
            ? AnyShapeStyle(LinearGradient(colors: [Ct.buttonFrom.opacity(enabled ? 1 : 0.45), Ct.buttonTo.opacity(enabled ? 1 : 0.45)],
                                           startPoint: .leading, endPoint: .trailing))
            : kind == "primary" ? AnyShapeStyle(Color(hex: 0x7A3CF5).opacity(enabled ? 1 : 0.45))
            : AnyShapeStyle(Color.clear)
        configuration.label
            .font(Ct.font(small ? 13 : 15, kind == "ghost" ? .bold : .heavy))
            .foregroundColor(enabled ? .white : kind == "ghost" ? Ct.textDim : Color.white.opacity(0.6))
            .lineLimit(1)
            .padding(.horizontal, small ? 13 : 20)
            .frame(minWidth: minWidth, minHeight: small ? 34 : 44)
            .background(Capsule().fill(fill))
            .overlay(Capsule().stroke(kind == "ghost" ? Color.white.opacity(0.12) : Color.clear, lineWidth: 1))
            .contentShape(Capsule())
            .opacity(configuration.isPressed ? 0.8 : 1)
            .scaleEffect(configuration.isPressed ? 0.98 : 1)
    }
}

/// A picture's stand-in, as the desktop's: the brand's gradient with the first letter.
struct LetterTile: View {
    let text: String
    var size: CGFloat = 56
    var radius: CGFloat = 14
    var body: some View {
        ZStack {
            RoundedRectangle(cornerRadius: radius, style: .continuous)
                .fill(LinearGradient(colors: [Color(hex: 0x8C52FF), Ct.brandTo], startPoint: .topLeading, endPoint: .bottomTrailing))
            Text(String(text.trimmingCharacters(in: .whitespaces).prefix(1)).uppercased().isEmpty ? "?" : String(text.trimmingCharacters(in: .whitespaces).prefix(1)).uppercased())
                .font(Ct.font(size * 0.41, .heavy)).foregroundColor(.white)
        }
        .frame(width: size, height: size)
    }
}

/// Three dots that pulse, as the desktop's DotPulse: something is under way.
struct DotPulse: View {
    var color = Ct.wait
    var body: some View {
        TimelineView(.animation) { t in
            let phase = t.date.timeIntervalSinceReferenceDate.truncatingRemainder(dividingBy: 1.2) / 0.4
            HStack(spacing: 4) {
                ForEach(0..<3) { i in
                    let d = (phase - Double(i) + 3).truncatingRemainder(dividingBy: 3)
                    Circle().fill(color.opacity(d < 1 ? 1 - d * 0.6 : 0.4)).frame(width: 7, height: 7)
                }
            }
        }
    }
}

/// A note in a tinted box with its dot (why something cannot be, what is going on): the desktop's.
struct NoteBox<Leading: View, Trailing: View>: View {
    let text: String
    let tone: BadgeTone
    @ViewBuilder var leading: Leading
    @ViewBuilder var trailing: Trailing

    var body: some View {
        let c = tone.colours
        HStack(spacing: 12) {
            leading
            Text(text).font(Ct.font(14, .bold)).foregroundColor(c.1).fixedSize(horizontal: false, vertical: true)
                .frame(maxWidth: .infinity, alignment: .leading)
            trailing
        }
        .padding(.leading, 14).padding(.trailing, 10).padding(.vertical, 10)
        .background(RoundedRectangle(cornerRadius: 14, style: .continuous).fill(c.2.opacity(0.1)))
        .overlay(RoundedRectangle(cornerRadius: 14, style: .continuous).stroke(c.2.opacity(0.45), lineWidth: 1))
    }
}

extension NoteBox where Leading == NoteDot, Trailing == EmptyView {
    init(text: String, tone: BadgeTone) {
        self.text = text
        self.tone = tone
        self.leading = NoteDot(color: tone.colours.2)
        self.trailing = EmptyView()
    }
}

struct NoteDot: View {
    let color: Color
    var body: some View { Circle().fill(color).frame(width: 8, height: 8) }
}

/// The page's headings at the right ("Recent sessions", "Public rooms"), as the desktop's 22 pt.
struct PageHeading: View {
    let text: String
    var body: some View {
        Text(text).font(Ct.font(22, .heavy)).foregroundColor(Ct.text).lineLimit(1)
    }
}

/// Items in rows of `columns`, each row as high as its highest (the desktop's GridLayout).
struct PageGrid<Item, Cell: View>: View {
    let items: [Item]
    let columns: Int
    var spacing: CGFloat = 10
    @ViewBuilder let cell: (Item) -> Cell

    var body: some View {
        let n = max(1, columns)
        VStack(spacing: spacing) {
            ForEach(Array(stride(from: 0, to: items.count, by: n)), id: \.self) { start in
                HStack(alignment: .top, spacing: spacing) {
                    ForEach(start..<min(start + n, items.count), id: \.self) { i in
                        cell(items[i]).frame(maxWidth: .infinity, maxHeight: .infinity)
                    }
                    ForEach(0..<(n - min(n, items.count - start)), id: \.self) { _ in Color.clear.frame(maxWidth: .infinity, maxHeight: 1) }
                }
                .fixedSize(horizontal: false, vertical: true)
            }
        }
    }
}
