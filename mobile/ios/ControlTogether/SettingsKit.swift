// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The parts of Settings, as the desktop's (gui/src/qml/controls) and the Android app's (ui/SettingsKit.kt):
// a page's heading (SettingsPage.qml), its groups (SettingsGroup.qml: a small capital heading, maybe a
// note beside it, the rows on one card with a thin line between two), a row (SettingsRow.qml: what it is
// and what it does on the left, its control on the right, under the text where the row is too narrow; a
// tap on the text switches its switch), and the controls: Toggle, Segmented, Dropdown, ValueSlider and a
// field. Every control shows the controller's focus (SettingsFocus) in the app's cyan.
//
// The search (Settings.swift) finds rows by their title, the line under it and their keywords: each row
// tells it about itself (SettingsCollect while it looks through every page), and the page shown can
// scroll to one and light it up (SettingsPageState).

import SwiftUI

/// The desktop's brand violet (Theme.qml's brandFrom), for Settings' tints.
let settingsBrand = Color(hex: 0x8C52FF)
private let rowLine = Color.white.opacity(0.06)
private let softText = Color(hex: 0xD9D5F2)

// ==================================================================== what the search and the page know

/// What the search knows of a row: what it is called and where it is.
struct SettingsHit: Identifiable, Hashable {
    let page: String
    let pageTitle: String
    let group: String
    let title: String
    let subtitle: String
    let words: String
    var id: String { page + "\u{0}" + title }

    init(page: String, pageTitle: String, group: String, title: String, subtitle: String, keywords: String) {
        self.page = page
        self.pageTitle = pageTitle
        self.group = group
        self.title = title
        self.subtitle = subtitle
        words = [title, subtitle, keywords, group, pageTitle].joined(separator: " ").lowercased()
    }
}

/// The search's look through every page (Settings.swift's collector): the rows put themselves in here and draw nothing.
final class SettingsCollect {
    var hits: [SettingsHit] = []
}

/// The page shown: which row is lit up (found by the search).
final class SettingsPageState: ObservableObject {
    @Published var flash = ""
}

private struct CollectKey: EnvironmentKey { static let defaultValue: SettingsCollect? = nil }
private struct PageKey: EnvironmentKey { static let defaultValue: SettingsPageDef? = nil }
private struct PageStateKey: EnvironmentKey { static let defaultValue: SettingsPageState? = nil }
private struct GroupKey: EnvironmentKey { static let defaultValue = "" }
private struct RowKey: EnvironmentKey { static let defaultValue = "" }

extension EnvironmentValues {
    var settingsCollect: SettingsCollect? { get { self[CollectKey.self] } set { self[CollectKey.self] = newValue } }
    var settingsPage: SettingsPageDef? { get { self[PageKey.self] } set { self[PageKey.self] = newValue } }
    var settingsPageState: SettingsPageState? { get { self[PageStateKey.self] } set { self[PageStateKey.self] = newValue } }
    var settingsGroup: String { get { self[GroupKey.self] } set { self[GroupKey.self] = newValue } }
    /// The row a control is in: the beginning of its name for the controller's focus.
    var settingsRow: String { get { self[RowKey.self] } set { self[RowKey.self] = newValue } }
}

// ==================================================================== the controller's focus

/**
 The controller in Settings, as the desktop's keys (iOS moves no focus with a game controller by
 itself): each control takes part with `settingsFocus`, the D-pad and the left stick go from one to the
 nearest that way, Cross presses, left and right change a slider or a choice; the sidebar is one stop
 whose up and down change the page. Settings.swift feeds it from the controller in hand.
 */
final class SettingsFocus: ObservableObject {
    static let shared = SettingsFocus()
    @Published var focused: String?
    struct Item {
        var frame: CGRect
        var press: () -> Void
        /// Left (-1) or right (+1) on it: true when it took it (a slider, a choice), else the focus moves.
        var adjust: ((Int) -> Bool)?
    }
    private(set) var items: [String: Item] = [:]

    func register(_ id: String, _ item: Item) { items[id] = item }
    func unregister(_ id: String) {
        items[id] = nil
        if focused == id { focused = nil }
    }

    /// The first one at the top left of what is on screen, or `id`.
    func focus(_ id: String?) { focused = id }

    func focusFirst(in area: CGRect? = nil) {
        let list = items.filter { area == nil || area!.intersects($0.value.frame) }
        focused = list.min { a, b in
            abs(a.value.frame.minY - b.value.frame.minY) > 4 ? a.value.frame.minY < b.value.frame.minY : a.value.frame.minX < b.value.frame.minX
        }?.key
    }

    /// To the nearest one that way (dx, dy: -1, 0 or 1); false when there is none.
    @discardableResult
    func move(_ dx: CGFloat, _ dy: CGFloat, except: Set<String> = []) -> Bool {
        guard let id = focused, let cur = items[id] else { focusFirst(); return focused != nil }
        var best: (id: String, score: CGFloat)?
        for (key, item) in items where key != id && !except.contains(key) {
            let ox = item.frame.midX - cur.frame.midX, oy = item.frame.midY - cur.frame.midY
            // Up and down by the edges (rows of different heights), sideways by the middles
            let along = dy != 0 ? (dy > 0 ? item.frame.minY - cur.frame.minY : cur.frame.minY - item.frame.minY) : ox * dx
            guard along > 4 else { continue }
            let score = along + (abs(ox * dy) + abs(oy * dx)) * 2
            if best == nil || score < best!.score { best = (key, score) }
        }
        if let best { focused = best.id; return true }
        return false
    }

    func press() {
        guard let id = focused, let item = items[id] else { return }
        item.press()
    }

    /// Left or right: the focused control's own (a slider steps, a choice changes) or a move.
    @discardableResult
    func sideways(_ dx: Int) -> Bool {
        if let id = focused, let a = items[id]?.adjust, a(dx) { return true }
        return move(CGFloat(dx), 0)
    }
}

private struct SettingsFocusable: ViewModifier {
    let id: String
    var shape: AnyShape
    let press: () -> Void
    let adjust: ((Int) -> Bool)?
    @ObservedObject private var focus = SettingsFocus.shared
    @Environment(\.settingsCollect) private var collect

    func body(content: Content) -> some View {
        if collect != nil {
            content
        } else {
            content
                .id(id)
                .overlay(shape.stroke(Ct.focus, lineWidth: 2).padding(-3).opacity(focus.focused == id ? 1 : 0).allowsHitTesting(false))
                .background(GeometryReader { g in
                    Color.clear
                        .onAppear { focus.register(id, .init(frame: g.frame(in: .global), press: press, adjust: adjust)) }
                        .onChange(of: g.frame(in: .global)) { focus.register(id, .init(frame: $0, press: press, adjust: adjust)) }
                })
                .onDisappear { focus.unregister(id) }
        }
    }
}

extension View {
    /// The controller reaches this control in Settings (SettingsFocus): Cross does `press`, left and right `adjust`.
    func settingsFocus<S: Shape>(_ id: String, shape: S, press: @escaping () -> Void, adjust: ((Int) -> Bool)? = nil) -> some View {
        modifier(SettingsFocusable(id: id, shape: AnyShape(shape), press: press, adjust: adjust))
    }
}

// ==================================================================== page, group, row

/// A page's heading and the line about it (SettingsPage.qml).
struct SettingsHeading: View {
    let title: String
    let text: String
    var short = false
    var body: some View {
        VStack(alignment: .leading, spacing: 4) {
            Text(title).font(Ct.font(short ? 21 : 24, .heavy)).foregroundColor(Ct.text)
            if !text.isEmpty {
                Text(text).font(Ct.font(14)).foregroundColor(Ct.textSoft).lineSpacing(2).fixedSize(horizontal: false, vertical: true)
            }
        }
        .frame(maxWidth: .infinity, alignment: .leading)
    }
}

/// The small capital heading over a group (SectionLabel.qml).
struct GroupLabel: View {
    let text: String
    var body: some View {
        Text(text.uppercased()).font(Ct.font(12, .heavy)).tracking(1.4).foregroundColor(Ct.headingSoft)
    }
}

/**
 A group of settings on a page: its small capital heading, a note beside it, and its rows on one card
 with a thin line between two of them (SRow draws the line over itself, but not over the first).
 */
struct SGroup<Content: View>: View {
    let title: String
    var note = ""
    let content: Content
    @Environment(\.settingsCollect) private var collect

    init(_ title: String, note: String = "", @ViewBuilder content: () -> Content) {
        self.title = title
        self.note = note
        self.content = content()
    }

    var body: some View {
        if collect != nil {
            VStack { content }.environment(\.settingsGroup, title)
        } else {
            VStack(alignment: .leading, spacing: 8) {
                if !title.isEmpty || !note.isEmpty {
                    Flow(spacing: 8) {
                        if !title.isEmpty { GroupLabel(text: title) }
                        if !note.isEmpty { Text(note).font(Ct.font(12)).foregroundColor(Ct.textDim) }
                    }
                }
                _VariadicView.Tree(RowsCard()) { content }
                    .environment(\.settingsGroup, title)
            }
            .frame(maxWidth: .infinity, alignment: .leading)
        }
    }
}

/// The group's card: its rows one under the other, a thin line between two.
private struct RowsCard: _VariadicView_MultiViewRoot {
    func body(children: _VariadicView.Children) -> some View {
        VStack(alignment: .leading, spacing: 0) {
            ForEach(Array(children.enumerated()), id: \.element.id) { i, child in
                if i > 0 { rowLine.frame(height: 1) }
                child
            }
        }
        .frame(maxWidth: .infinity, alignment: .leading)
        .background(RoundedRectangle(cornerRadius: 18).fill(Ct.card))
        .overlay(RoundedRectangle(cornerRadius: 18).stroke(Ct.line, lineWidth: 1))
        .clipShape(RoundedRectangle(cornerRadius: 18))
    }
}

/// Something on a group's card that is not a row (a note, a test, a list): with a row's margins.
struct SBlock<Content: View>: View {
    let content: Content
    @Environment(\.settingsCollect) private var collect
    init(@ViewBuilder content: () -> Content) { self.content = content() }
    var body: some View {
        if collect != nil {
            EmptyView()
        } else {
            content.padding(.horizontal, 18).padding(.vertical, 12).frame(maxWidth: .infinity, alignment: .leading)
        }
    }
}

/// A short note on a group's card (what counts from when).
struct SNote: View {
    let text: String
    var color: Color = Ct.headingSoft
    init(_ text: String, color: Color = Ct.headingSoft) {
        self.text = text
        self.color = color
    }
    var body: some View {
        SBlock { Text(text).font(Ct.font(12)).foregroundColor(color).fixedSize(horizontal: false, vertical: true) }
    }
}

/**
 One setting (SettingsRow.qml): its title and the line that explains it on the left, its control on
 the right; under the text where the row is too narrow for both (the text keeps `textMinimum`).
 `onTextTap`: a tap on the text does it too (a switch's row switches). `sub`: belongs to the row above,
 set in. `find` false: the search passes it by.
 */
struct SRow<Control: View>: View {
    let title: String
    var subtitle = ""
    var keywords = ""
    var enabled = true
    var sub = false
    var textMinimum: CGFloat = 240
    var titleColor: Color = Ct.text
    var subtitleColor: Color = Ct.textDim
    var find = true
    var onTextTap: (() -> Void)?
    let control: Control
    @Environment(\.settingsCollect) private var collect
    @Environment(\.settingsPage) private var page
    @Environment(\.settingsPageState) private var state
    @Environment(\.settingsGroup) private var group

    init(_ title: String, _ subtitle: String = "", keywords: String = "", enabled: Bool = true, sub: Bool = false, textMinimum: CGFloat = 240,
         titleColor: Color = Ct.text, subtitleColor: Color = Ct.textDim, find: Bool = true, onTextTap: (() -> Void)? = nil,
         @ViewBuilder control: () -> Control) {
        self.title = title
        self.subtitle = subtitle
        self.keywords = keywords
        self.enabled = enabled
        self.sub = sub
        self.textMinimum = textMinimum
        self.titleColor = titleColor
        self.subtitleColor = subtitleColor
        self.find = find
        self.onTextTap = onTextTap
        self.control = control()
    }

    var body: some View {
        if let collect {
            Color.clear.frame(width: 0, height: 0).onAppear {
                guard find, !title.isEmpty else { return }
                collect.hits.append(SettingsHit(page: page?.key ?? "", pageTitle: page?.title ?? "", group: group, title: title,
                                                subtitle: subtitle, keywords: keywords))
            }
        } else {
            RowFrame(title: title, sub: sub, enabled: enabled, state: state) {
                RowSplit(textMinimum: textMinimum) {
                    VStack(alignment: .leading, spacing: 2) {
                        if !title.isEmpty {
                            Text(title).font(Ct.font(15, .heavy)).foregroundColor(titleColor).fixedSize(horizontal: false, vertical: true)
                        }
                        if !subtitle.isEmpty {
                            Text(subtitle).font(Ct.font(13)).foregroundColor(subtitleColor).fixedSize(horizontal: false, vertical: true)
                        }
                    }
                    .frame(maxWidth: .infinity, alignment: .leading)
                    .contentShape(Rectangle())
                    .onTapGesture { if enabled { onTextTap?() } }
                    HStack(spacing: 8) { control }
                        .environment(\.settingsRow, (page?.key ?? "") + "/" + title)
                }
            }
        }
    }
}

extension SRow where Control == EmptyView {
    init(_ title: String, _ subtitle: String = "", keywords: String = "", enabled: Bool = true, sub: Bool = false,
         titleColor: Color = Ct.text, subtitleColor: Color = Ct.textDim, find: Bool = true) {
        self.init(title, subtitle, keywords: keywords, enabled: enabled, sub: sub, titleColor: titleColor, subtitleColor: subtitleColor, find: find) {
            EmptyView()
        }
    }
}

/**
 Something the search finds like a row, drawn as it is (the profile's picture and name, a test): its
 title, explaining line and keywords only for the search.
 */
struct SItem<Content: View>: View {
    let title: String
    var subtitle = ""
    var keywords = ""
    let content: Content
    @Environment(\.settingsCollect) private var collect
    @Environment(\.settingsPage) private var page
    @Environment(\.settingsPageState) private var state
    @Environment(\.settingsGroup) private var group

    init(_ title: String, _ subtitle: String = "", keywords: String = "", @ViewBuilder content: () -> Content) {
        self.title = title
        self.subtitle = subtitle
        self.keywords = keywords
        self.content = content()
    }

    var body: some View {
        if let collect {
            Color.clear.frame(width: 0, height: 0).onAppear {
                collect.hits.append(SettingsHit(page: page?.key ?? "", pageTitle: page?.title ?? "", group: group, title: title,
                                                subtitle: subtitle, keywords: keywords))
            }
        } else {
            content.frame(maxWidth: .infinity, alignment: .leading).id("row:" + title)
                .environment(\.settingsRow, (page?.key ?? "") + "/" + title)
        }
    }
}

/// What every row is: found by its title (the search scrolls to it), lit up when found, greyed out when not enabled.
private struct RowFrame<Content: View>: View {
    let title: String
    let sub: Bool
    let enabled: Bool
    let state: SettingsPageState?
    @ViewBuilder var content: Content
    var body: some View {
        if let state { Lit(title: title, sub: sub, enabled: enabled, state: state) { content } } else { framed(lit: false) }
    }

    private func framed(lit: Bool) -> some View {
        content
            .padding(.leading, sub ? 34 : 18).padding(.trailing, 18).padding(.vertical, 12)
            .opacity(enabled ? 1 : 0.5)
            .disabled(!enabled)
            .frame(maxWidth: .infinity, alignment: .leading)
    }
}

private struct Lit<Content: View>: View {
    let title: String
    let sub: Bool
    let enabled: Bool
    @ObservedObject var state: SettingsPageState
    @ViewBuilder var content: Content
    var body: some View {
        let lit = !title.isEmpty && state.flash == title
        content
            .padding(.leading, sub ? 34 : 18).padding(.trailing, 18).padding(.vertical, 12)
            .opacity(enabled ? 1 : 0.5)
            .disabled(!enabled)
            .frame(maxWidth: .infinity, alignment: .leading)
            .background(RoundedRectangle(cornerRadius: 14).fill(settingsBrand.opacity(lit ? 0.16 : 0)))
            .overlay(RoundedRectangle(cornerRadius: 14).stroke(settingsBrand.opacity(lit ? 1 : 0), lineWidth: 2))
            .animation(.easeOut(duration: lit ? 0.12 : 0.6), value: lit)
            .id("row:" + title)
    }
}

/// The text on the left and the control on the right, or the control under the text where the text would get less than `textMinimum`.
private struct RowSplit: Layout {
    let textMinimum: CGFloat

    private func plan(_ width: CGFloat, _ subviews: Subviews) -> (side: Bool, text: CGSize, control: CGSize) {
        let control = subviews.count > 1 ? subviews[1].sizeThatFits(ProposedViewSize(width: width, height: nil)) : .zero
        let side = control.width < 1 || width - control.width - 20 >= textMinimum
        let tw = side && control.width >= 1 ? max(0, width - control.width - 20) : width
        let text = subviews[0].sizeThatFits(ProposedViewSize(width: tw, height: nil))
        return (side, CGSize(width: tw, height: text.height), CGSize(width: min(control.width, width), height: control.height))
    }

    func sizeThatFits(proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) -> CGSize {
        let w = proposal.width ?? 600
        let p = plan(w, subviews)
        if p.side { return CGSize(width: w, height: max(p.text.height, p.control.height)) }
        return CGSize(width: w, height: p.text.height + (p.text.height > 0 && p.control.height > 0 ? 10 : 0) + p.control.height)
    }

    func placeSubviews(in bounds: CGRect, proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) {
        let p = plan(bounds.width, subviews)
        if p.side {
            let h = bounds.height
            subviews[0].place(at: CGPoint(x: bounds.minX, y: bounds.minY + (h - p.text.height) / 2), proposal: ProposedViewSize(p.text))
            if subviews.count > 1 {
                subviews[1].place(at: CGPoint(x: bounds.maxX - p.control.width, y: bounds.minY + (h - p.control.height) / 2),
                                  proposal: ProposedViewSize(p.control))
            }
        } else {
            subviews[0].place(at: CGPoint(x: bounds.minX, y: bounds.minY), proposal: ProposedViewSize(p.text))
            if subviews.count > 1 {
                subviews[1].place(at: CGPoint(x: bounds.minX, y: bounds.maxY - p.control.height), proposal: ProposedViewSize(p.control))
            }
        }
    }
}

// ==================================================================== rows with their control

/// A switch's row: the switch on the right, a tap on the text switches it too.
struct SToggle: View {
    let title: String
    var subtitle = ""
    let on: Bool
    var enabled = true
    var keywords = ""
    var sub = false
    let change: (Bool) -> Void

    init(_ title: String, _ subtitle: String = "", on: Bool, enabled: Bool = true, keywords: String = "", sub: Bool = false,
         change: @escaping (Bool) -> Void) {
        self.title = title
        self.subtitle = subtitle
        self.on = on
        self.enabled = enabled
        self.keywords = keywords
        self.sub = sub
        self.change = change
    }

    var body: some View {
        SRow(title, subtitle, keywords: keywords, enabled: enabled, sub: sub, onTextTap: { change(!on) }) {
            CtSwitch(on: on, label: title, change: change)
        }
    }
}

/// Two to four choices side by side (Segmented).
struct SChoice: View {
    let title: String
    var subtitle = ""
    let choices: [String]
    let chosen: Int
    var enabled = true
    var keywords = ""
    var sub = false
    var textMinimum: CGFloat = 200
    let choose: (Int) -> Void

    init(_ title: String, _ subtitle: String = "", choices: [String], chosen: Int, enabled: Bool = true, keywords: String = "",
         sub: Bool = false, textMinimum: CGFloat = 200, choose: @escaping (Int) -> Void) {
        self.title = title
        self.subtitle = subtitle
        self.choices = choices
        self.chosen = chosen
        self.enabled = enabled
        self.keywords = keywords
        self.sub = sub
        self.textMinimum = textMinimum
        self.choose = choose
    }

    var body: some View {
        SRow(title, subtitle, keywords: keywords, enabled: enabled, sub: sub, textMinimum: textMinimum) {
            CtSegmented(choices: choices, chosen: chosen, choose: choose)
        }
    }
}

/// A choice of many (Dropdown).
struct SDrop: View {
    let title: String
    var subtitle = ""
    let names: [String]
    let chosen: Int
    var shown: String?
    var enabled = true
    var keywords = ""
    var sub = false
    let pick: (Int) -> Void

    init(_ title: String, _ subtitle: String = "", names: [String], chosen: Int, shown: String? = nil, enabled: Bool = true, keywords: String = "",
         sub: Bool = false, pick: @escaping (Int) -> Void) {
        self.title = title
        self.subtitle = subtitle
        self.names = names
        self.chosen = chosen
        self.shown = shown
        self.enabled = enabled
        self.keywords = keywords
        self.sub = sub
        self.pick = pick
    }

    var body: some View {
        SRow(title, subtitle, keywords: keywords, enabled: enabled, sub: sub, textMinimum: 200) {
            CtDropdown(names: names, chosen: chosen, shown: shown, pick: pick)
        }
    }
}

/// An amount on a slider with its value beside it (ValueSlider); the controller's left and right move it a step.
struct SSlider: View {
    let title: String
    var subtitle = ""
    let value: Double
    let range: ClosedRange<Double>
    let step: Double
    let shown: String
    var enabled = true
    var keywords = ""
    var sub = false
    var valueWidth: CGFloat = 64
    var width: CGFloat = 260
    var textMinimum: CGFloat = 200
    var done: () -> Void = {}
    let change: (Double) -> Void

    init(_ title: String, _ subtitle: String = "", value: Double, range: ClosedRange<Double>, step: Double, shown: String, enabled: Bool = true,
         keywords: String = "", sub: Bool = false, valueWidth: CGFloat = 64, width: CGFloat = 260, textMinimum: CGFloat = 200,
         done: @escaping () -> Void = {}, change: @escaping (Double) -> Void) {
        self.title = title
        self.subtitle = subtitle
        self.value = value
        self.range = range
        self.step = step
        self.shown = shown
        self.enabled = enabled
        self.keywords = keywords
        self.sub = sub
        self.valueWidth = valueWidth
        self.width = width
        self.textMinimum = textMinimum
        self.done = done
        self.change = change
    }

    var body: some View {
        SRow(title, subtitle, keywords: keywords, enabled: enabled, sub: sub, textMinimum: textMinimum) {
            CtValueSlider(value: value, range: range, step: step, shown: shown, valueWidth: valueWidth, width: width, label: title, done: done,
                          change: change)
        }
    }
}

// ==================================================================== the controls

/// An on/off switch (Toggle.qml): 44 × 26, purple when on, the focus ring around it.
struct CtSwitch: View {
    let on: Bool
    var label = ""
    let change: (Bool) -> Void
    @Environment(\.settingsRow) private var row
    @Environment(\.isEnabled) private var enabled

    var body: some View {
        Toggle(label, isOn: Binding(get: { on }, set: change))
            .toggleStyle(CtToggleStyle())
            .labelsHidden()
            .accessibilityLabel(label)
            .settingsFocus(row + "#switch", shape: Capsule(), press: { if enabled { change(!on) } })
    }
}

/// The desktop's Toggle drawn for SwiftUI's own (VoiceOver reads it as a switch).
struct CtToggleStyle: ToggleStyle {
    func makeBody(configuration: Configuration) -> some View {
        ZStack(alignment: configuration.isOn ? .trailing : .leading) {
            Capsule().fill(configuration.isOn ? Ct.buttonFrom : Color(hex: 0x3A3458))
            Circle().fill(configuration.isOn ? Color.white : Color(hex: 0xCFCBE6)).frame(width: 20, height: 20).padding(3)
        }
        .frame(width: 44, height: 26)
        .animation(.easeOut(duration: 0.12), value: configuration.isOn)
        .contentShape(Rectangle().inset(by: -8))
        .onTapGesture { configuration.isOn.toggle() }
        .accessibilityElement()
        .accessibilityValue(configuration.isOn ? "On" : "Off")
        .accessibilityAddTraits(.isButton)
        .accessibilityAction { configuration.isOn.toggle() }
    }
}

/// Two or more choices, all on screen at once (Segmented.qml): one field, the chosen one solid purple. Wraps where it cannot fit.
struct CtSegmented: View {
    let choices: [String]
    let chosen: Int
    let choose: (Int) -> Void
    @Environment(\.settingsRow) private var row

    var body: some View {
        Flow(spacing: 2) {
            ForEach(Array(choices.enumerated()), id: \.offset) { i, label in
                Button { choose(i) } label: {
                    Text(label).font(Ct.font(13, i == chosen ? .heavy : .bold)).foregroundColor(i == chosen ? .white : softText).lineLimit(1)
                        .padding(.horizontal, 12).frame(minHeight: 34)
                        .background(RoundedRectangle(cornerRadius: 9).fill(i == chosen ? Ct.buttonFrom : Color.clear))
                        .contentShape(RoundedRectangle(cornerRadius: 9))
                }
                .buttonStyle(.plain)
                .accessibilityAddTraits(i == chosen ? .isSelected : [])
                .settingsFocus(row + "#" + label, shape: RoundedRectangle(cornerRadius: 9), press: { choose(i) })
            }
        }
        .padding(3)
        .background(RoundedRectangle(cornerRadius: 12).fill(Ct.field))
        .overlay(RoundedRectangle(cornerRadius: 12).stroke(Ct.line, lineWidth: 1))
    }
}

/**
 A choice of many (Dropdown.qml): the chosen one on a field with a chevron, as wide as its longest entry
 (never wider than there is room), iOS's menu under it when opened. The controller's left and right go
 through the entries.
 */
struct CtDropdown: View {
    let names: [String]
    let chosen: Int
    var shown: String?
    let pick: (Int) -> Void
    @Environment(\.settingsRow) private var row

    var body: some View {
        Menu {
            ForEach(Array(names.enumerated()), id: \.offset) { i, name in
                Button { pick(i) } label: {
                    if i == chosen { Label(name, systemImage: "checkmark") } else { Text(name) }
                }
            }
        } label: {
            HStack(spacing: 10) {
                // As wide as the longest entry: each one there, unseen, under the one shown
                ZStack(alignment: .leading) {
                    ForEach(Array(names.enumerated()), id: \.offset) { _, n in
                        Text(n).font(Ct.font(14, .semibold)).lineLimit(1).hidden()
                    }
                    Text(shown ?? (names.indices.contains(chosen) ? names[chosen] : "")).font(Ct.font(14, .semibold)).foregroundColor(Ct.text)
                        .lineLimit(1).truncationMode(.tail)
                }
                CtIcon(name: "chevron-down", color: Ct.textSoft).frame(width: 16, height: 16)
            }
            .padding(.leading, 12).padding(.trailing, 10)
            .frame(minHeight: 40)
            .background(RoundedRectangle(cornerRadius: 12).fill(Ct.field))
            .overlay(RoundedRectangle(cornerRadius: 12).stroke(Color.white.opacity(0.12), lineWidth: 1))
            .contentShape(RoundedRectangle(cornerRadius: 12))
        }
        .settingsFocus(row + "#dropdown", shape: RoundedRectangle(cornerRadius: 12), press: {
            // A controller has no way into iOS's menu: Cross steps to the next entry, left and right go either way
            if !names.isEmpty { pick((chosen + 1) % names.count) }
        }, adjust: { dx in
            let next = chosen + dx
            if names.indices.contains(next) { pick(next) }
            return true
        })
    }
}

/**
 An amount (ValueSlider.qml): a track with the brand's gradient, a round knob, the value beside it. A
 finger drags or taps it (a drag up or down still scrolls the page); the controller's left and right move
 it a `step`; `done` when a move ends (for settings kept only then).
 */
struct CtValueSlider: View {
    let value: Double
    let range: ClosedRange<Double>
    let step: Double
    var shown = ""
    var valueWidth: CGFloat = 64
    var width: CGFloat = 260
    var label = ""
    var done: () -> Void = {}
    let change: (Double) -> Void
    @Environment(\.settingsRow) private var row
    @Environment(\.isEnabled) private var enabled
    @State private var sideways: Bool?

    private func snapped(_ v: Double) -> Double {
        let s = step > 0 ? range.lowerBound + ((v - range.lowerBound) / step).rounded() * step : v
        return min(max(s, range.lowerBound), range.upperBound)
    }

    var body: some View {
        let span = range.upperBound - range.lowerBound
        let fraction = span > 0 ? min(max((value - range.lowerBound) / span, 0), 1) : 0
        HStack(spacing: 12) {
            GeometryReader { geo in
                let pad: CGFloat = 9
                let w = max(1, geo.size.width - 2 * pad)
                let x = pad + w * CGFloat(fraction)
                ZStack(alignment: .leading) {
                    Capsule().fill(Color.white.opacity(0.14)).frame(width: w, height: 6).offset(x: pad)
                    Capsule().fill(LinearGradient(colors: [settingsBrand, Ct.brandTo], startPoint: .leading, endPoint: .trailing))
                        .frame(width: w * CGFloat(fraction), height: 6).offset(x: pad)
                    Circle().fill(Color.white).frame(width: 18, height: 18)
                        .overlay(Circle().stroke(settingsBrand, lineWidth: 3))
                        .offset(x: x - 9)
                }
                .frame(height: geo.size.height)
                .contentShape(Rectangle())
                .simultaneousGesture(DragGesture(minimumDistance: 0).onChanged { g in
                    // Sideways moves it; a move up or down is the page's scroll
                    if sideways == nil, abs(g.translation.width) > 3 || abs(g.translation.height) > 3 {
                        sideways = abs(g.translation.width) >= abs(g.translation.height)
                    }
                    guard enabled, sideways == true else { return }
                    let f = min(max((g.location.x - pad) / w, 0), 1)
                    change(snapped(range.lowerBound + Double(f) * span))
                }.onEnded { g in
                    if enabled, sideways == nil {
                        // A tap: there
                        let f = min(max((g.location.x - pad) / w, 0), 1)
                        change(snapped(range.lowerBound + Double(f) * span))
                    }
                    sideways = nil
                    done()
                })
            }
            .frame(height: 32)
            .settingsFocus(row + "#slider", shape: Capsule(), press: {}, adjust: { dx in
                change(snapped(value + Double(dx) * step))
                done()
                return true
            })
            if !shown.isEmpty {
                Text(shown).font(Ct.font(13, .heavy)).foregroundColor(Ct.text).lineLimit(1).frame(width: valueWidth, alignment: .trailing)
            }
        }
        .frame(maxWidth: width)
        .accessibilityElement()
        .accessibilityLabel(label)
        .accessibilityValue(shown)
        .accessibilityAdjustableAction { direction in
            switch direction {
            case .increment: change(snapped(value + step)); done()
            case .decrement: change(snapped(value - step)); done()
            @unknown default: break
            }
        }
    }
}

/// A text field of the settings (the desktop's Field): kept as it is typed.
struct SField: View {
    let prompt: String
    @Binding var text: String
    var keyboard: UIKeyboardType = .default
    var width: CGFloat? = nil
    var submit: () -> Void = {}
    @Environment(\.settingsRow) private var row
    @FocusState private var typing: Bool

    init(_ prompt: String, text: Binding<String>, keyboard: UIKeyboardType = .default, width: CGFloat? = nil, submit: @escaping () -> Void = {}) {
        self.prompt = prompt
        _text = text
        self.keyboard = keyboard
        self.width = width
        self.submit = submit
    }

    var body: some View {
        TextField("", text: $text, prompt: Text(prompt).foregroundColor(Ct.textDim))
            .font(Ct.font(15)).foregroundColor(Ct.text)
            .textInputAutocapitalization(.never).autocorrectionDisabled().keyboardType(keyboard)
            .submitLabel(.done).onSubmit(submit)
            .focused($typing)
            .padding(.horizontal, 12).frame(minHeight: 42)
            .frame(width: width)
            .background(RoundedRectangle(cornerRadius: 12).fill(Ct.field))
            .overlay(RoundedRectangle(cornerRadius: 12).stroke(typing ? Ct.focus : Color.white.opacity(0.12), lineWidth: typing ? 2 : 1))
            .settingsFocus(row + "#field:" + prompt, shape: RoundedRectangle(cornerRadius: 12), press: { typing = true })
    }
}

/// A button of the settings (the desktop's PillButton), reached with the controller too.
struct SButton: View {
    let title: String
    var primary = false
    var icon: String?
    let action: () -> Void
    @Environment(\.settingsRow) private var row
    @Environment(\.isEnabled) private var enabled

    init(_ title: String, primary: Bool = false, icon: String? = nil, action: @escaping () -> Void) {
        self.title = title
        self.primary = primary
        self.icon = icon
        self.action = action
    }

    var body: some View {
        Button(action: action) { IconLabel(text: title, icon: icon, color: enabled ? .white : Ct.textDim) }
            .buttonStyle(SmallButton(primary: primary))
            .settingsFocus(row + "#" + title, shape: Capsule(), press: { if enabled { action() } })
    }
}

/// Another page of Settings, from a row on this one (the desktop's SettingsView.openPage).
private struct SettingsGoKey: EnvironmentKey {
    static let defaultValue: (String) -> Void = { _ in }
}

extension EnvironmentValues {
    var settingsGo: (String) -> Void {
        get { self[SettingsGoKey.self] }
        set { self[SettingsGoKey.self] = newValue }
    }
}
