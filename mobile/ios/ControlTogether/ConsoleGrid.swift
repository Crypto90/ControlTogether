// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Your consoles on the start page, as the desktop's (gui/src/qml/MainView.qml) and the Android app's
// (ConsoleGrid.kt): the PS5s and PS4s, the game computers and this device as cards with their
// drawings (ConsoleArt.swift), two side by side on an iPad, one under the other on an iPhone; Add
// console (by its address, and PSN away from home) opens over the page. Host… asks what to share
// (HostChooser): one's console or game computer plays first and its sharing page opens once it
// does; this device shares its own screen and sound.

import SwiftUI
import UIKit

/// One card of Your consoles: its drawing, name, state at a glance, how it is reached, what it does.
private struct GridEntry: Identifiable {
    enum Kind { case item, empty, device }
    let id: String
    var kind = Kind.item
    var art = ""
    var light = ""
    var seen = true
    var glow = Color.clear
    var title = ""
    /// Its states: the words and their dot's colour (no dot: the game it plays).
    var chips: [(text: String, dot: Color?)] = []
    var line = ""
    var main: (text: String, go: () -> Void)?
    /// Play itself (the light button), else the quiet one (Wake up & play, Register, Pair).
    var mainIsPlay = false
    var more: [(text: String, go: () -> Void)] = []
}

/// The start page looks for consoles by itself once it was asked to (iOS asks first whether the app may).
enum StartPageLooks {
    static let key = "start_page_looks"
    static var asked: Bool { UserDefaults.standard.bool(forKey: key) }
    static func ask(_ model: AppModel, address: String = "") {
        UserDefaults.standard.set(true, forKey: key)
        model.startFinder(address: address)
    }
}

/// What the network shows now: the consoles and game computers found while the app looks (nothing while it does not).
struct FoundWatch<Content: View>: View {
    let finder: ConsoleFinder?
    let gcFinder: GameComputerFinder?
    let content: ([String: FoundConsole], [String: FoundGameComputer]) -> Content

    var body: some View {
        if let f = finder {
            Consoles(finder: f, gcFinder: gcFinder, content: content)
        } else {
            Computers(found: [:], gcFinder: gcFinder, content: content)
        }
    }

    private struct Consoles: View {
        @ObservedObject var finder: ConsoleFinder
        let gcFinder: GameComputerFinder?
        let content: ([String: FoundConsole], [String: FoundGameComputer]) -> Content
        var body: some View { Computers(found: finder.found, gcFinder: gcFinder, content: content) }
    }

    private struct Computers: View {
        let found: [String: FoundConsole]
        let gcFinder: GameComputerFinder?
        let content: ([String: FoundConsole], [String: FoundGameComputer]) -> Content
        var body: some View {
            if let g = gcFinder {
                Watched(found: found, gcFinder: g, content: content)
            } else {
                content(found, [:])
            }
        }
    }

    private struct Watched: View {
        let found: [String: FoundConsole]
        @ObservedObject var gcFinder: GameComputerFinder
        let content: ([String: FoundConsole], [String: FoundGameComputer]) -> Content
        var body: some View { content(found, gcFinder.found) }
    }
}

/// Your consoles, with what the network shows now.
struct ConsoleGridSection: View {
    @EnvironmentObject var model: AppModel
    let narrow: Bool
    let add: () -> Void
    let shareDevice: () -> Void

    var body: some View {
        FoundWatch(finder: model.finder, gcFinder: model.gcFinder) { found, computers in
            ConsoleGrid(found: found, foundComputers: computers, looking: model.finder != nil, narrow: narrow,
                        add: add, shareDevice: shareDevice)
        }
    }
}

struct ConsoleGrid: View {
    @EnvironmentObject var model: AppModel
    /// Away from home: the registered consoles PSN reaches (Play via PSN for one not on this network).
    @ObservedObject private var away = PsnAway.shared
    @ObservedObject private var streamer = Streamer.shared
    let found: [String: FoundConsole]
    let foundComputers: [String: FoundGameComputer]
    let looking: Bool
    /// An iPhone: one card under the other, each with its buttons under it.
    let narrow: Bool
    let add: () -> Void
    let shareDevice: () -> Void
    /// A console on this network that is not one's own, asked whether to hide it.
    @State private var hiding: FoundConsole?
    @State private var forgetting: MyGameComputer?
    /// A console's login PIN, being saved (its card's PIN).
    @State private var pinFor: MyConsole?

    var body: some View {
        let rows = cardRows
        VStack(alignment: .leading, spacing: 0) {
            header
                .alert("Hide this console?", isPresented: Binding(get: { hiding != nil }, set: { if !$0 { hiding = nil } })) {
                    Button("Hide") { if let f = hiding { model.hideConsole(f) }; hiding = nil }
                    Button("Cancel", role: .cancel) { hiding = nil }
                } message: {
                    Text("You can show it again under Settings › Your consoles › Hidden from the start page.")
                }
            if narrow {
                searching.padding(.bottom, 12)
            }
            // The cards, two side by side: the consoles and computers, "no console yet", this device. Each
            // what it is in a row with its buttons on the right, as the desktop's, where every card has the
            // room for it; else all with their buttons under them (always on an iPhone)
            Group {
                if narrow {
                    grid(rows, row: false)
                } else {
                    ViewThatFits(in: .horizontal) {
                        grid(rows, row: true)
                        grid(rows, row: false)
                    }
                }
            }
            .alert(forgetting.map { "Forget \($0.name.isEmpty ? "the game computer" : $0.name)?" } ?? "",
                   isPresented: Binding(get: { forgetting != nil }, set: { if !$0 { forgetting = nil } })) {
                Button("Forget", role: .destructive) { if let g = forgetting { model.forgetComputer(g) }; forgetting = nil }
                Button("Cancel", role: .cancel) { forgetting = nil }
            } message: {
                Text("To play on it again, pair it again with the PIN it shows.")
            }
            // This device set up for sharing, waiting for iOS's window: under its card
            DeviceAsking(share: model.deviceShare, top: narrow ? 12 : 20)
        }
        .onAppear { away.update() }
        .onChange(of: away.signedIn) { _ in away.update() }
        .sheet(item: $pinFor) { c in
            ConsolePinView(console: c) { pinFor = nil }.environmentObject(model)
        }
    }

    private func grid(_ rows: [[GridEntry]], row: Bool) -> some View {
        VStack(spacing: narrow ? 12 : 20) {
            ForEach(rows.indices, id: \.self) { i in
                if narrow {
                    card(rows[i][0], row: false)
                } else {
                    Columns(spacing: 20) {
                        ForEach(rows[i]) { e in card(e, row: row) }
                    }
                }
            }
        }
    }

    private var header: some View {
        HStack(spacing: 0) {
            Text("Your consoles").font(Ct.font(22, .heavy)).foregroundColor(Ct.text).lineLimit(1)
            let count = model.myConsoles.count + model.myComputers.count
            if count > 0 {
                Text("\(count)").font(Ct.font(12, .semibold)).foregroundColor(Ct.text)
                    .padding(.horizontal, 10).padding(.vertical, 3)
                    .background(Capsule().fill(Ct.raised))
                    .padding(.leading, 10)
            }
            Spacer(minLength: 10)
            // As the desktop's: the app looks for consoles on this network while the start page is open
            if !narrow {
                searching.padding(.trailing, 10)
            }
            Button { add() } label: { IconLabel(text: narrow ? "Add" : "Add console", icon: "plus") }
                .buttonStyle(CtButtonStyle(primary: false, h: narrow ? 14 : 18, v: narrow ? 8 : 10))
                .fixedSize()
        }
        .padding(.bottom, 16)
    }

    /// Searching this network, as the desktop's; before iOS was asked once, the button that asks.
    @ViewBuilder private var searching: some View {
        if looking {
            HStack(spacing: 8) {
                Circle().fill(Ct.good).frame(width: 8, height: 8)
                Text("Searching this network").font(Ct.font(14, .bold)).foregroundColor(Ct.good).lineLimit(1)
            }
            .padding(.horizontal, 14).padding(.vertical, 8)
            .background(Capsule().fill(Ct.good.opacity(0.1)))
            .overlay(Capsule().stroke(Ct.good.opacity(0.35), lineWidth: 1))
            .fixedSize()
        } else {
            Button("Look on this network") { StartPageLooks.ask(model) }
                .buttonStyle(CtButtonStyle(primary: false, h: 14, v: 8))
                .fixedSize()
        }
    }

    // ---- the cards

    /// The cards in their rows (two side by side, one on an iPhone): the consoles and computers, "no console yet", this device.
    private var cardRows: [[GridEntry]] {
        var all = entries
        if all.isEmpty { all.append(GridEntry(id: "empty", kind: .empty)) }
        all.append(GridEntry(id: "device", kind: .device))
        let per = narrow ? 1 : 2
        return stride(from: 0, to: all.count, by: per).map { Array(all[$0..<min($0 + per, all.count)]) }
    }

    private var entries: [GridEntry] {
        let m = model
        let hide = streamer.on
        let ps = Color(hex: 0x7C5CFF)
        let pc = Color(hex: 0x00A7FF)
        var list: [GridEntry] = []
        for c in m.myConsoles {
            list.append(consoleEntry(c, m, hide: hide, glow: ps))
        }
        let others = found.values
            .filter { f in !m.myConsoles.contains { ($0.consoleId == f.consoleId && !f.consoleId.isEmpty) || $0.host == f.host } }
            .filter { f in !m.hidden.contains { $0.id == OwnSettings.hiddenId(f) } }
            .sorted { $0.host < $1.host }
        for f in others {
            // Signed in to PSN and PSN knows it: it registers by itself
            let auto = away.registerDuid(for: f) != nil
            var chip: (text: String, dot: Color?) = (text: "Not registered yet", dot: Ct.textDim)
            if auto { chip = (text: "Registers by itself", dot: Ct.good) }
            list.append(GridEntry(
                id: "f" + f.consoleId + f.host, art: f.ps5 ? "console-ps5" : "console-ps4", light: f.state == "standby" ? "standby" : "on",
                seen: true, glow: ps, title: f.name.isEmpty ? (f.ps5 ? "PS5" : "PS4") : f.name, chips: [chip],
                line: [hide ? "address hidden" : f.host, "on this network"].joined(separator: "  ·  "),
                main: (text: "Register", go: { m.registering = f }), mainIsPlay: false,
                more: [(text: "Hide", go: { hiding = f })]))
        }
        for g in m.myComputers {
            list.append(computerEntry(g, m, hide: hide, glow: pc))
        }
        for f in foundComputers.values.filter({ f in !m.myComputers.contains { $0.id == f.id } }).sorted(by: { $0.name < $1.name }) {
            list.append(GridEntry(
                id: "p" + f.id, art: "gc-" + (f.kind.isEmpty ? "tower" : f.kind), light: f.busy ? "standby" : "on", seen: true, glow: pc,
                title: f.name.isEmpty ? "Game computer" : f.name, chips: [(text: "Not paired yet", dot: Ct.textDim)],
                line: ["Game computer", hide ? "address hidden" : f.address].joined(separator: "  ·  "),
                main: (text: "Pair", go: { m.pairingComputer = f }), mainIsPlay: false))
        }
        return list
    }

    private func consoleEntry(_ c: MyConsole, _ m: AppModel, hide: Bool, glow: Color) -> GridEntry {
        let seen = found.values.first { !c.consoleId.isEmpty && $0.consoleId == c.consoleId } ?? found[c.host]
        // Not on this network and PSN reaches it: away from home (on the network it plays directly)
        let reachable = seen == nil && away.duid(for: c) != nil
        let resting = seen?.state == "standby"
        var chips: [(text: String, dot: Color?)] = []
        if seen?.state == "ready" {
            chips.append((text: "On", dot: Ct.good))
        } else if resting {
            chips.append((text: "Rest mode", dot: Ct.wait))
        } else if reachable {
            chips.append((text: "Through PSN", dot: Ct.headingSoft))
        } else {
            chips.append((text: "Not seen here", dot: Ct.textDim))
        }
        if let game = seen?.running, !game.isEmpty {
            chips.append((text: game, dot: nil))
        }
        chips.append((text: "Registered", dot: Ct.heading))
        let reached = seen != nil ? "on this network" : reachable ? "away from home" : ""
        let main: (text: String, go: () -> Void)
        if reachable {
            main = (text: "Play via PSN", go: { m.playConsole(c, away: true) })
        } else if resting {
            // Resting: woken first, played once it is up (the desktop's Wake up & play)
            main = (text: "Wake up & play", go: { m.playConsole(c) })
        } else {
            main = (text: "Play", go: { m.playConsole(c) })
        }
        var more: [(text: String, go: () -> Void)] = []
        // Not seen here: woken at its address, as the desktop's Wake
        if seen == nil { more.append((text: "Wake", go: { m.wakeConsole(c) })) }
        if reachable { more.append((text: "Play here", go: { m.playConsole(c) })) }
        // Its login PIN, as the desktop's card (Delete: Settings › Your consoles)
        more.append((text: "PIN", go: { pinFor = c }))
        return GridEntry(
            id: "c" + c.consoleId + c.host, art: c.ps5 ? "console-ps5" : "console-ps4", light: resting ? "standby" : "on",
            seen: seen != nil || reachable, glow: glow, title: c.name.isEmpty ? (c.ps5 ? "PS5" : "PS4") : c.name, chips: chips,
            line: [hide ? "address hidden" : c.host, reached].filter { !$0.isEmpty }.joined(separator: "  ·  "),
            main: main, mainIsPlay: !resting, more: more)
    }

    private func computerEntry(_ g: MyGameComputer, _ m: AppModel, hide: Bool, glow: Color) -> GridEntry {
        let seen = foundComputers[g.id]
        // Not found, and it said which adapters wake it: asleep, Play wakes it first
        let asleep = seen == nil && !m.own.gcWake(g.id).isEmpty
        let outdated = seen.map { olderThanApp($0.version) } ?? false
        var chips: [(text: String, dot: Color?)] = []
        // The desktop's badges: Ready, "%1 plays" or In use, Asleep, Not found; the game it runs; Update available or Paired
        if asleep {
            chips.append((text: "Asleep", dot: Ct.wait))
        } else if let s = seen {
            if s.busy {
                chips.append((text: s.busyWith.isEmpty ? "In use" : "\(s.busyWith) plays", dot: Ct.wait))
            } else {
                chips.append((text: "Ready", dot: Ct.good))
            }
        } else {
            chips.append((text: "Not found", dot: Ct.textDim))
        }
        if let game = seen?.game, !game.isEmpty {
            chips.append((text: game, dot: nil))
        }
        if outdated {
            chips.append((text: "Update available", dot: Ct.headingSoft))
        } else {
            chips.append((text: "Paired", dot: Ct.heading))
        }
        var more: [(text: String, go: () -> Void)] = []
        if outdated { more.append((text: "Update", go: { m.updateComputer(g) })) }
        more.append((text: "What it shares…", go: { m.sharesFor = g }))
        more.append((text: "Forget", go: { forgetting = g }))
        let light = seen == nil ? "off" : seen?.busy == true ? "standby" : "on"
        return GridEntry(
            id: "g" + g.id, art: "gc-" + (g.kind.isEmpty ? "tower" : g.kind), light: light, seen: seen != nil || asleep, glow: glow,
            title: g.name.isEmpty ? "Game computer" : g.name, chips: chips,
            line: ["Game computer", hide ? "address hidden" : g.address].joined(separator: "  ·  "),
            main: (text: asleep ? "Wake up & play" : "Play", go: { m.playComputer(g) }), mainIsPlay: !asleep, more: more)
    }

    @ViewBuilder private func card(_ e: GridEntry, row: Bool) -> some View {
        switch e.kind {
        case .device:
            DeviceCard(share: model.deviceShare, narrow: narrow, row: row, start: shareDevice)
        case .empty:
            // No console yet: what shows up by itself, and Add console
            CardFrame(narrow: narrow, row: row, info: AnyView(
                VStack(alignment: .leading, spacing: 0) {
                    Text("No console yet").font(Ct.font(narrow ? 18 : 20, .heavy)).foregroundColor(Ct.text)
                    Text(looking
                         ? "Looking on this network… A PS5 or PS4 resting or switched off with Remote Play allowed shows up here too, and a game computer running ControlTogether's host service."
                         : "Look on this network, or add your console by its address. A PS5 or PS4 resting or switched off with Remote Play allowed shows up here too, and a game computer running ControlTogether's host service.")
                        .font(Ct.font(14)).foregroundColor(Ct.textDim).lineSpacing(3)
                        .fixedSize(horizontal: false, vertical: true)
                        .frame(idealWidth: 240, maxWidth: .infinity, alignment: .leading)
                        .padding(.top, 6)
                }),
                main: AnyView(Button("Add console") { add() }.buttonStyle(CtButtonStyle(primary: false))))
        case .item:
            CardFrame(narrow: narrow, row: row,
                      lead: AnyView(ArtTile(glow: e.glow, narrow: narrow, seen: e.seen) { ConsoleArtView(name: e.art, light: e.light) }),
                      info: AnyView(info(e)),
                      main: e.main.map { m in mainButton(m.text, play: e.mainIsPlay, go: m.go) },
                      more: e.more)
        }
    }

    private func info(_ e: GridEntry) -> some View {
        VStack(alignment: .leading, spacing: 0) {
            Text(e.title).font(Ct.font(narrow ? 18 : 20, .heavy)).foregroundColor(Ct.text).lineLimit(1)
            Flow(spacing: 6) {
                ForEach(Array(e.chips.prefix(narrow ? 2 : 3)).indices, id: \.self) { i in
                    let chip = e.chips[i]
                    StateChip(text: chip.text, dot: chip.dot)
                }
            }
            .padding(.top, 8)
            if !e.line.isEmpty {
                Text(e.line).font(Ct.font(14)).foregroundColor(Ct.textDim).lineLimit(1).padding(.top, 8)
            }
        }
    }

    /// Play as the desktop's light button, with its play icon; Wake up & play (its power icon), Register and Pair quiet.
    private func mainButton(_ text: String, play: Bool, go: @escaping () -> Void) -> AnyView {
        if play {
            return AnyView(Button(action: go) { IconLabel(text: text, icon: "play", color: Color(hex: 0x1B1340)) }
                .buttonStyle(SolidButtonStyle(fill: Color(hex: 0xF1EEFF), h: 26, v: 12)))
        }
        return AnyView(Button(action: go) { IconLabel(text: text, icon: text.hasPrefix("Wake") ? "power" : nil) }
            .buttonStyle(CtButtonStyle(primary: false, h: 20, v: 12)))
    }
}

/**
 A card of Your consoles: what it is in a row, its buttons on the right as the desktop's (its main
 button on top, the others in a row under it), or under it (on an iPhone, and where the cards are too
 narrow for that).
 */
private struct CardFrame: View {
    let narrow: Bool
    /// Its buttons on the right (else under it).
    let row: Bool
    var lead: AnyView?
    let info: AnyView
    var main: AnyView?
    var more: [(text: String, go: () -> Void)] = []

    var body: some View {
        Group {
            if row {
                inRow
            } else {
                stacked(pad: narrow ? 16 : 20, gap: narrow ? 12 : 18)
            }
        }
        .frame(maxWidth: .infinity, maxHeight: narrow ? nil : .infinity, alignment: .leading)
        .background(RoundedRectangle(cornerRadius: 22, style: .continuous).fill(Ct.card))
        .overlay(RoundedRectangle(cornerRadius: 22, style: .continuous).stroke(Ct.line, lineWidth: 1))
    }

    private var inRow: some View {
        HStack(spacing: 0) {
            if let lead = lead {
                lead.padding(.trailing, 18)
            }
            info.frame(maxWidth: .infinity, alignment: .leading).padding(.trailing, 12)
            VStack(alignment: .trailing, spacing: 8) {
                if let main = main { main }
                if !more.isEmpty {
                    HStack(spacing: 6) { moreButtons }
                }
            }
            .fixedSize()
        }
        .padding(.horizontal, 20).padding(.vertical, 18)
    }

    private func stacked(pad: CGFloat, gap: CGFloat) -> some View {
        VStack(alignment: .leading, spacing: 0) {
            HStack(spacing: gap) {
                if let lead = lead { lead }
                info.frame(maxWidth: .infinity, alignment: .leading)
            }
            if main != nil || !more.isEmpty {
                ButtonFlow(spacing: 8) {
                    if let main = main { main }
                    moreButtons
                }
                .padding(.top, 12)
            }
        }
        .padding(pad)
    }

    private var moreButtons: some View {
        ForEach(more.indices, id: \.self) { i in
            Button(more[i].text, action: more[i].go).buttonStyle(CtButtonStyle(primary: false, h: 14, v: 8))
        }
    }
}

/// This device: its own screen and sound shared with friends, as a card beside one's consoles.
private struct DeviceCard: View {
    @ObservedObject var share: DeviceShare
    let narrow: Bool
    let row: Bool
    let start: () -> Void

    var body: some View {
        CardFrame(narrow: narrow, row: row,
                  lead: AnyView(ArtTile(glow: Color(hex: 0x00A7FF), narrow: narrow, seen: true) { DeviceArt() }),
                  info: AnyView(info),
                  main: share.host != nil ? nil : AnyView(Button("Share") { start() }
                      .buttonStyle(CtButtonStyle(primary: false)).disabled(!share.possible)))
    }

    private var info: some View {
        VStack(alignment: .leading, spacing: 0) {
            Text("This device").font(Ct.font(narrow ? 18 : 20, .heavy)).foregroundColor(Ct.text)
            if share.host != nil {
                // Its room is at the top of the start page while it is shared (DeviceSharingPanel)
                StateChip(text: "Shared now", dot: Ct.good).padding(.top, 8)
            }
            Text("Share its screen and sound: friends watch what you play here and talk with you, in the app or a web browser.")
                .font(Ct.font(14)).foregroundColor(Ct.textDim).lineSpacing(3)
                .fixedSize(horizontal: false, vertical: true)
                .frame(idealWidth: 240, maxWidth: .infinity, alignment: .leading)
                .padding(.top, 6)
            if !share.problem.isEmpty && share.host == nil {
                Text(share.problem).font(Ct.font(13)).foregroundColor(Ct.bad)
                    .fixedSize(horizontal: false, vertical: true)
                    .frame(idealWidth: 240, maxWidth: .infinity, alignment: .leading)
                    .padding(.top, 6)
            }
            if !share.possible {
                Text("This copy of the app is signed without its app group, so it cannot share its screen.")
                    .font(Ct.font(12)).foregroundColor(Ct.textDim)
                    .fixedSize(horizontal: false, vertical: true)
                    .frame(idealWidth: 240, maxWidth: .infinity, alignment: .leading)
                    .padding(.top, 6)
            }
        }
    }

}

/**
 This device set up for sharing, waiting for iOS's window, under the cards: iOS's own button that
 starts the broadcast (only it can), pressed for the user a moment after it is made. Once, outside
 the cards, which are laid out twice to see which way fits.
 */
private struct DeviceAsking: View {
    @ObservedObject var share: DeviceShare
    let top: CGFloat

    var body: some View {
        if share.asking && share.host == nil {
            HStack(spacing: 14) {
                BroadcastPicker(tap: share.pickerTap)
                    .frame(width: 44, height: 44)
                    .background(Circle().fill(Ct.cardHigh))
                    .overlay(Circle().stroke(Ct.lineStrong, lineWidth: 1))
                Text("This device: in iOS's window, choose Start Broadcast. If it did not open, press the round button.")
                    .font(Ct.font(14)).foregroundColor(Ct.textSoft).fixedSize(horizontal: false, vertical: true)
                    .frame(maxWidth: .infinity, alignment: .leading)
            }
            .padding(.horizontal, 16).padding(.vertical, 12)
            .background(RoundedRectangle(cornerRadius: 18, style: .continuous).fill(Ct.card))
            .overlay(RoundedRectangle(cornerRadius: 18, style: .continuous).stroke(Ct.focus.opacity(0.5), lineWidth: 1))
            .padding(.top, top)
        }
    }
}

/// Two cards side by side, each half the width and both as tall as the taller one; as wide as twice the wider one wants.
private struct Columns: Layout {
    var spacing: CGFloat = 20

    func sizeThatFits(proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) -> CGSize {
        if let width = proposal.width {
            let column = (width - spacing) / 2
            let height = subviews.map { $0.sizeThatFits(ProposedViewSize(width: column, height: nil)).height }.max() ?? 0
            return CGSize(width: width, height: height)
        }
        let ideal = subviews.map { $0.sizeThatFits(.unspecified) }
        let column = ideal.map(\.width).max() ?? 0
        return CGSize(width: column * 2 + spacing, height: ideal.map(\.height).max() ?? 0)
    }

    func placeSubviews(in bounds: CGRect, proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) {
        let column = (bounds.width - spacing) / 2
        for (i, v) in subviews.enumerated() {
            v.place(at: CGPoint(x: bounds.minX + CGFloat(i) * (column + spacing), y: bounds.minY),
                    proposal: ProposedViewSize(width: column, height: bounds.height))
        }
    }
}

/// A card's buttons in rows, as many as fit, each row's buttons centred on one line.
private struct ButtonFlow: Layout {
    var spacing: CGFloat = 8

    private func rows(_ width: CGFloat, _ subviews: Subviews) -> [[(index: Int, size: CGSize)]] {
        var rows: [[(index: Int, size: CGSize)]] = [[]]
        var x: CGFloat = 0
        for (i, v) in subviews.enumerated() {
            let s = v.sizeThatFits(.unspecified)
            if x > 0 && x + s.width > width {
                rows.append([])
                x = 0
            }
            rows[rows.count - 1].append((index: i, size: s))
            x += s.width + spacing
        }
        return rows
    }

    func sizeThatFits(proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) -> CGSize {
        let width = proposal.width ?? .infinity
        let all = rows(width, subviews)
        let widest = all.map { r in r.map(\.size.width).reduce(0, +) + spacing * CGFloat(max(0, r.count - 1)) }.max() ?? 0
        let height = all.map { r in r.map(\.size.height).max() ?? 0 }.reduce(0, +) + spacing * CGFloat(max(0, all.count - 1))
        return CGSize(width: min(widest, width), height: height)
    }

    func placeSubviews(in bounds: CGRect, proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) {
        var y = bounds.minY
        for r in rows(bounds.width, subviews) {
            let tallest = r.map(\.size.height).max() ?? 0
            var x = bounds.minX
            for item in r {
                subviews[item.index].place(at: CGPoint(x: x, y: y + (tallest - item.size.height) / 2), proposal: ProposedViewSize(item.size))
                x += item.size.width + spacing
            }
            y += tallest + spacing
        }
    }
}

/// The drawing on its soft glow, as the desktop's card.
private struct ArtTile<Art: View>: View {
    let glow: Color
    let narrow: Bool
    let seen: Bool
    @ViewBuilder let art: () -> Art

    var body: some View {
        let height: CGFloat = narrow ? 78 : 104
        ZStack {
            RadialGradient(colors: [glow.opacity(0.32), glow.opacity(0)], center: .center, startRadius: 0, endRadius: height * 0.62)
            art().padding(.horizontal, 8).padding(.vertical, 14)
        }
        .frame(width: narrow ? 96 : 128, height: height)
        .opacity(seen ? 1 : 0.45)
    }
}

/// A state at a glance: a coloured dot and its words (no dot: the game it plays).
private struct StateChip: View {
    let text: String
    let dot: Color?

    var body: some View {
        HStack(spacing: 6) {
            if let d = dot {
                Circle().fill(d).frame(width: 7, height: 7)
            }
            Text(text).font(Ct.font(12, .semibold)).kerning(0.6).foregroundColor(dot ?? Ct.text).lineLimit(1)
                .frame(maxWidth: 180, alignment: .leading)
        }
        .padding(.horizontal, 10).padding(.vertical, 4)
        .background(Capsule().fill(dot.map { $0.opacity(0.12) } ?? Ct.raised))
        .fixedSize()
    }
}

/// A desktop drawing (ConsoleArt.swift): its light under its body, fitted into the space.
struct ConsoleArtView: View {
    let name: String
    /// "on", "standby" or "off" (one without "off" shows its standby light).
    let light: String

    var body: some View {
        GeometryReader { g in
            if let art = ConsoleArtData.drawings[name] ?? ConsoleArtData.drawings["gc-tower"] {
                let k = min(g.size.width / art.width, g.size.height / art.height)
                let t = CGAffineTransform(a: k, b: 0, c: 0, d: k,
                                          tx: (g.size.width - art.width * k) / 2, ty: (g.size.height - art.height * k) / 2)
                ZStack {
                    if let l = art.lights[light] ?? art.lights["standby"] ?? art.lights["on"] {
                        l.path.applying(t).fill(Color(hex: l.color))
                    }
                    art.body.applying(t).fill(Color.black, style: FillStyle(eoFill: art.evenOdd))
                }
            }
        }
        .accessibilityHidden(true)
    }
}

/// This device, drawn as the others: an iPad lying, an iPhone standing, its screen lit.
struct DeviceArt: View {
    var body: some View {
        GeometryReader { g in
            let w = g.size.width
            let h = g.size.height
            let phone = UIDevice.current.userInterfaceIdiom == .phone
            let bodyH = h * (phone ? 0.96 : 0.86)
            let bodyW = phone ? bodyH * 0.5 : w * 0.66
            let left = (w - bodyW) / 2
            let top = (h - bodyH) / 2
            let inset = phone ? bodyW * 0.08 : bodyW * 0.06
            let screen = CGRect(x: left + inset, y: top + bodyH * (phone ? 0.05 : 0.08), width: bodyW - 2 * inset,
                                height: bodyH * (phone ? 0.9 : 0.84))
            let outer = CGRect(x: left, y: top, width: bodyW, height: bodyH)
            let corner = phone ? bodyW * 0.2 : bodyH * 0.08
            ZStack {
                Path { p in p.addRoundedRect(in: screen, cornerSize: CGSize(width: 4, height: 4)) }
                    .fill(Color(hex: 0x00A7FF))
                Path { p in
                    p.addRoundedRect(in: outer, cornerSize: CGSize(width: corner, height: corner))
                    p.addRoundedRect(in: screen, cornerSize: CGSize(width: 4, height: 4))
                }
                .fill(Color.black, style: FillStyle(eoFill: true))
            }
        }
        .accessibilityHidden(true)
    }
}

/// Add console, over the start page: by its address, and PSN away from home.
struct AddConsoleParts: View {
    @EnvironmentObject var model: AppModel
    @ObservedObject private var away = PsnAway.shared
    let done: () -> Void
    @State private var address = ""
    @State private var signingIn = false
    @State private var signInError = ""

    var body: some View {
        VStack(alignment: .leading, spacing: 0) {
            Text("A PS5 or PS4 on this network shows up by itself, resting or switched off with Remote Play allowed too. Not showing up? Look for it at its address. Registered here, it plays from anywhere through PSN.")
                .font(Ct.font(14)).foregroundColor(Ct.textSoft).lineSpacing(3).fixedSize(horizontal: false, vertical: true)
            HStack(spacing: 8) {
                TextField("", text: $address, prompt: Text("Its address, such as 192.168.1.20").foregroundColor(Ct.textDim))
                    .font(Ct.font(14)).foregroundColor(Ct.text).keyboardType(.numbersAndPunctuation)
                    .textInputAutocapitalization(.never).autocorrectionDisabled()
                    .submitLabel(.go).onSubmit { look() }
                    .padding(.horizontal, 12).padding(.vertical, 10)
                    .background(RoundedRectangle(cornerRadius: 10).fill(Ct.field))
                    .overlay(RoundedRectangle(cornerRadius: 10).stroke(Ct.lineStrong, lineWidth: 1))
                Button("Look") { look() }
                    .buttonStyle(CtButtonStyle(primary: false, h: 14, v: 10))
                    .disabled(address.trimmingCharacters(in: .whitespaces).isEmpty)
            }
            .padding(.top, 12)
            // Away from home: signed in to PSN or not (the desktop's Settings › Away from home (PSN))
            if !model.myConsoles.isEmpty || away.signedIn {
                Text("Away from home").font(Ct.font(14, .semibold)).foregroundColor(Ct.text).padding(.top, 16)
                Text(away.signedIn ? "Signed in to PSN. A console registered here that is not on this network plays through PSN: Play via PSN."
                        : "Play the consoles registered here from anywhere, through PSN. Sign in once with the PlayStation account that plays on them.")
                    .font(Ct.font(12)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true).padding(.top, 2)
                let problem = signInError.isEmpty ? away.note : signInError
                if !problem.isEmpty {
                    Text(problem).font(Ct.font(12)).foregroundColor(Ct.bad).fixedSize(horizontal: false, vertical: true).padding(.top, 4)
                }
                Flow(spacing: 8) {
                    if away.signedIn {
                        Button("Sign out of PSN") { signInError = ""; away.signOut() }
                            .buttonStyle(CtButtonStyle(primary: false, h: 14, v: 8))
                    } else {
                        Button("Sign in with PlayStation") { signInError = ""; signingIn = true }
                            .buttonStyle(CtButtonStyle(primary: false, h: 14, v: 8))
                    }
                }
                .padding(.top, 8)
            }
        }
        .onAppear { away.update() }
        .onChange(of: away.signedIn) { _ in away.update() }
        .sheet(isPresented: $signingIn) {
            PsnSignInView { result in
                signingIn = false
                if case .failure(let e) = result { signInError = e.localizedDescription }
            }
        }
    }

    private func look() {
        let a = address.trimmingCharacters(in: .whitespaces)
        guard !a.isEmpty else { return }
        StartPageLooks.ask(model, address: a)
        done()
    }
}

/**
 Host… on the start page: what to share, as the desktop's Host page starts. One's console or game
 computer plays here first and its sharing page opens once it does (its room and invites); this
 device shares its own screen and sound.
 */
struct HostChooser: View {
    @EnvironmentObject var model: AppModel
    @ObservedObject private var away = PsnAway.shared
    @ObservedObject var share: DeviceShare
    let found: [String: FoundConsole]
    let foundComputers: [String: FoundGameComputer]
    let device: () -> Void
    let close: () -> Void

    var body: some View {
        HomeSheet(title: "Host", close: close) {
            Text("Choose what your friends play with you. Your console or game computer starts here first, then you set up your room and send your invites.")
                .font(Ct.font(14)).foregroundColor(Ct.textSoft).lineSpacing(3).fixedSize(horizontal: false, vertical: true)
                .padding(.bottom, 14)
            ForEach(model.myConsoles) { c in consoleChoice(c) }
            ForEach(model.myComputers) { g in computerChoice(g) }
            if model.myConsoles.isEmpty && model.myComputers.isEmpty {
                Text("No console or game computer here yet: they show up on the start page under Your consoles.")
                    .font(Ct.font(12)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true).padding(.bottom, 10)
            }
            ChoiceRow(art: AnyView(DeviceArt()), title: "This device",
                      line: share.host != nil ? "Shared now: its room is on the start page"
                          : !share.possible ? "This copy of the app is signed without its app group, so it cannot share its screen."
                          : "Its own screen and sound: friends watch what you play here and talk with you",
                      button: "Share this device", enabled: share.possible && share.host == nil, go: device)
        }
    }

    private func consoleChoice(_ c: MyConsole) -> some View {
        let seen = found.values.first { !c.consoleId.isEmpty && $0.consoleId == c.consoleId } ?? found[c.host]
        let reachable = seen == nil && away.duid(for: c) != nil
        let resting = seen?.state == "standby"
        let line: String
        if let s = seen, s.state == "ready" {
            line = s.running.isEmpty ? "On" : "On · \(s.running)"
        } else if resting {
            line = "Rest mode: woken first"
        } else if reachable {
            line = "Through PSN, away from home"
        } else {
            line = "Not seen on this network"
        }
        let m = model
        let close = self.close
        return ChoiceRow(art: AnyView(ConsoleArtView(name: c.ps5 ? "console-ps5" : "console-ps4", light: resting ? "standby" : "on")),
                         title: c.name.isEmpty ? (c.ps5 ? "PS5" : "PS4") : c.name, line: line,
                         button: resting ? "Wake up & share" : "Play & share") {
            close()
            m.playConsole(c, away: reachable)
            // Its sharing page once it plays (ConsolePlayView); nothing if it could not start
            m.shareWhenPlaying = m.consoleSession != nil
        }
    }

    private func computerChoice(_ g: MyGameComputer) -> some View {
        let seen = foundComputers[g.id]
        let asleep = seen == nil && !model.own.gcWake(g.id).isEmpty
        let line: String
        if asleep {
            line = "Asleep: woken first"
        } else if let s = seen {
            line = s.busy ? (s.busyWith.isEmpty ? "In use" : "\(s.busyWith) plays") : "Ready"
        } else {
            line = "Not found"
        }
        let m = model
        let close = self.close
        return ChoiceRow(art: AnyView(ConsoleArtView(name: "gc-" + (g.kind.isEmpty ? "tower" : g.kind),
                                                     light: seen == nil ? "off" : seen?.busy == true ? "standby" : "on")),
                         title: g.name.isEmpty ? "Game computer" : g.name, line: line,
                         button: asleep ? "Wake up & share" : "Play & share") {
            close()
            m.playComputer(g)
            m.shareWhenPlaying = m.consoleSession != nil
        }
    }
}

/// One choice of Host…: its drawing, what it is and its state, its button (under it where the row is too narrow).
private struct ChoiceRow: View {
    let art: AnyView
    let title: String
    let line: String
    let button: String
    var enabled = true
    let go: () -> Void

    var body: some View {
        ViewThatFits(in: .horizontal) {
            HStack(spacing: 0) {
                tile
                words.padding(.leading, 14).padding(.trailing, 12)
                action
            }
            VStack(alignment: .leading, spacing: 10) {
                HStack(spacing: 14) {
                    tile
                    words
                }
                action
            }
        }
        .padding(.horizontal, 16).padding(.vertical, 12)
        .frame(maxWidth: .infinity, alignment: .leading)
        .background(RoundedRectangle(cornerRadius: 18, style: .continuous).fill(Ct.card))
        .overlay(RoundedRectangle(cornerRadius: 18, style: .continuous).stroke(Ct.line, lineWidth: 1))
        .padding(.bottom, 10)
    }

    private var tile: some View {
        art.padding(6).frame(width: 92, height: 60)
    }

    private var words: some View {
        VStack(alignment: .leading, spacing: 2) {
            Text(title).font(Ct.font(17, .bold)).foregroundColor(Ct.text).lineLimit(1)
            Text(line).font(Ct.font(12)).foregroundColor(Ct.textDim).lineLimit(2).fixedSize(horizontal: false, vertical: true)
        }
        .frame(idealWidth: 220, maxWidth: .infinity, alignment: .leading)
    }

    private var action: some View {
        Button(button, action: go)
            .buttonStyle(CtButtonStyle(h: 18, v: 10))
            .disabled(!enabled)
            .opacity(enabled ? 1 : 0.5)
            .fixedSize()
    }
}
