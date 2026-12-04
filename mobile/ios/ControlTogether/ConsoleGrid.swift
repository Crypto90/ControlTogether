// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Your consoles on the start page, as the desktop's (gui/src/qml/MainView.qml) and the Android app's
// (ConsoleGrid.kt): the PS5s and PS4s, the game computers and this device as cards with their
// drawings (ConsoleArt.swift), one column, two from 1100 wide; Add console (by its address, and PSN
// away from home) opens over the page. A tap anywhere on a card does its main thing; its PIN, Update
// and "…" (Wake, What it shares…, Hide, Delete, Forget) beside it. Under them the desktop's "While
// playing" strip. Host… asks what to share (HostChooser): one's console or game computer plays first
// and its sharing page opens once it does; this device shares its own screen and sound.

import GameController
import SwiftUI
import UIKit

/// The look of a card's main button, as the desktop's PageButton kinds.
private enum MainKind { case light, ghost, primary }

/// A small label for what something is, in the desktop's tones (controls/Badge.qml): with a dot for a state.
private struct Badge {
    let text: String
    let tone: String
    var dot = true
}

private let tones: [String: (fill: Color, ink: Color, dot: Color)] = [
    "good": (Color(red: 52 / 255, green: 211 / 255, blue: 153 / 255).opacity(0.12), Color(hex: 0x9FF0CC), Color(hex: 0x34D399)),
    "wait": (Color(red: 245 / 255, green: 185 / 255, blue: 66 / 255).opacity(0.12), Color(hex: 0xFBD98C), Color(hex: 0xF5B942)),
    "brand": (Color(red: 140 / 255, green: 82 / 255, blue: 1).opacity(0.14), Color(hex: 0xCDB6FF), Color(hex: 0xA77BFF)),
    "neutral": (Color.white.opacity(0.08), Color(hex: 0xE7E4FA), Color(hex: 0xE7E4FA)),
    "play": (Color(red: 0, green: 242 / 255, blue: 1).opacity(0.11), Color(hex: 0x9EF7FF), Color(hex: 0x00F2FF)),
    "bad": (Color(red: 240 / 255, green: 70 / 255, blue: 110 / 255).opacity(0.14), Color(hex: 0xFFC2D1), Color(hex: 0xF0466E)),
]

private let glowOn = Color(red: 140 / 255, green: 82 / 255, blue: 1).opacity(0.45)
private let glowRest = Color(red: 245 / 255, green: 185 / 255, blue: 66 / 255).opacity(0.16)
private let glowOff = Color.white.opacity(0.06)

/// An entry of a card's "…" menu: its words, the controller's button the desktop shows for it, what it does.
private struct MenuEntry {
    let text: String
    var glyph: String? = nil
    var danger = false
    let go: () -> Void
}

/// One card of Your consoles: its drawing, name, state at a glance, how it is reached, what it does.
private struct GridEntry: Identifiable {
    enum Kind { case item, empty, device }
    let id: String
    var kind = Kind.item
    var art = ""
    var light = ""
    var glow = Color.clear
    var dim = false
    var title = ""
    var badges: [Badge] = []
    var line = ""
    var main: (text: String, go: () -> Void)?
    var mainKind = MainKind.light
    var mainIcon: String?
    var update: (() -> Void)?
    var pin: (() -> Void)?
    var menu: [MenuEntry] = []
}

/// The desktop's names of a game computer's kinds (Main.qml's gameComputerKindName).
private func kindName(_ kind: String) -> String {
    switch kind {
    case "steamdeck": return "Steam Deck"
    case "steammachine": return "Steam Machine"
    case "minipc": return "Mini PC"
    case "laptop": return "Laptop"
    case "macmini": return "Mac"
    case "macbook": return "MacBook"
    case "tower": return "PC"
    default: return "Computer"
    }
}

/// The start page looks for consoles by itself once it was asked to (iOS asks first whether the app may).
enum StartPageLooks {
    static let key = "start_page_looks"
    static var asked: Bool { UserDefaults.standard.bool(forKey: key) }
    static func ask(_ model: AppModel, address: String = "") {
        UserDefaults.standard.set(true, forKey: key)
        NetworkSearch.on = true
        model.startFinder(address: address)
    }
}

/// The tests' way in (--page, mobile.yml): a question of Your consoles, or a console's PIN, open at once.
enum GridTest {
    static var page = ""
    static func take() -> String { defer { page = "" }; return page }
}

/// Looking for consoles on this network, on or off, as the desktop's discovery (its pill on the start page): kept.
enum NetworkSearch {
    static var on: Bool {
        get { !UserDefaults.standard.bool(forKey: "search_off") }
        set { UserDefaults.standard.set(!newValue, forKey: "search_off") }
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
    @Environment(\.ctScreen) private var screen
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
    @State private var deleting: MyConsole?
    @State private var howTo = false
    /// The tests' made-up consoles (GridTest "cards").
    @State private var demo = false
    /// A console's login PIN, being saved (its card's PIN).
    @State private var pinFor: MyConsole?

    var body: some View {
        let list = entries
        let per = narrow ? 1 : screen.cardColumns
        // The desktop's compact card under 520 (a smaller drawing, the main button as wide as its words)
        let compact = (min(screen.width, 1280) - screen.side * 2 - 18 * CGFloat(per - 1)) / CGFloat(per) < 520
        VStack(alignment: .leading, spacing: 0) {
            header(count: list.count)
                .ctDialog(item: hiding) { f in
                    .question("Hide this console?", "You can show it again under Settings › Your consoles › Hidden from the start page.",
                              yes: "Hide", kind: .neutral, kicker: "Your consoles", icon: "eye",
                              onYes: { model.hideConsole(f); hiding = nil }, onNo: { hiding = nil })
                }
            if narrow {
                searchPill.padding(.bottom, 12)
            }
            // The cards: the consoles and computers, "no console yet" while there is none, this device last
            VStack(spacing: narrow ? 12 : 18) {
                let cards = list + (list.isEmpty ? [GridEntry(id: "empty", kind: .empty)] : []) + [GridEntry(id: "device", kind: .device)]
                ForEach(Array(stride(from: 0, to: cards.count, by: per)), id: \.self) { i in
                    let row = Array(cards[i..<min(i + per, cards.count)])
                    if per == 1 {
                        card(row[0], compact: compact)
                    } else {
                        Columns(spacing: 18) {
                            ForEach(row) { e in card(e, compact: compact) }
                            if row.count < per { Color.clear }
                        }
                    }
                }
            }
            .ctDialog(item: forgetting) { g in
                .question("Forget \(g.name.isEmpty ? "the game computer" : g.name)?", "To play on it again, pair it again with the PIN it shows.",
                          yes: "Forget", danger: true, kicker: "Game computer", icon: "monitor",
                          onYes: { model.forgetComputer(g); forgetting = nil }, onNo: { forgetting = nil })
            }
            .ctDialog(item: deleting) { c in
                .question("Delete \(c.name.isEmpty ? (c.ps5 ? "PS5" : "PS4") : c.name)?", "To play it again, you register it again.",
                          yes: "Delete", danger: true, kicker: "Your consoles",
                          onYes: {
                              if model.own.startRightAway == OwnSettings.consoleKey(c) { model.own.startRightAway = "" }
                              model.forgetConsole(c)
                              deleting = nil
                          }, onNo: { deleting = nil })
            }
            .ctDialog(isPresented: howTo) { GameComputerHowTo.spec { howTo = false } }
            // This device set up for sharing, waiting for iOS's window: under its card
            DeviceAsking(share: model.deviceShare, top: narrow ? 12 : 20)
            WhilePlaying().padding(.top, narrow ? 4 : 8)
        }
        .onAppear {
            away.update()
            // The tests' way in (GridTest): a moment after the app opened its page
            DispatchQueue.main.asyncAfter(deadline: .now() + 0.6) {
                switch GridTest.take() {
                case "howto": howTo = true
                case "forget": forgetting = MyGameComputer(id: "test", address: "192.0.2.1", name: "Steam Deck", kind: "steamdeck", pairing: "")
                case "pin": pinFor = MyConsole(consoleId: "", host: "192.168.1.20", name: "PS5 Living Room", ps5: true, registration: "{}")
                case "cards": demo = true
                default: break
                }
            }
        }
        .onChange(of: away.signedIn) { _ in away.update() }
        .sheet(item: $pinFor) { c in
            ConsolePinView(console: c) { pinFor = nil }.environmentObject(model)
        }
    }

    private func header(count: Int) -> some View {
        HStack(spacing: 0) {
            Text("Your consoles").font(Ct.font(20, .heavy)).foregroundColor(Ct.text).lineLimit(1)
            // The desktop counts the consoles it shows
            if count > 0 {
                Text("\(count)").font(Ct.font(12, .bold)).foregroundColor(tones["neutral"]!.ink)
                    .padding(.horizontal, 10).padding(.vertical, 3)
                    .background(Capsule().fill(tones["neutral"]!.fill))
                    .padding(.leading, 10)
            }
            Spacer(minLength: 10)
            if !narrow {
                searchPill.padding(.trailing, 10)
            }
            Button { add() } label: { IconLabel(text: narrow ? "Add" : "Add console", icon: "plus") }
                .buttonStyle(CtButtonStyle(primary: false, h: narrow ? 14 : 18, v: narrow ? 8 : 10))
                .fixedSize()
        }
        .padding(.bottom, 14)
    }

    /// Looking on this network, on or off, as the desktop's pill (iOS asks first whether the app may, the first time).
    private var searchPill: some View {
        SearchPill(on: looking) {
            if looking {
                NetworkSearch.on = false
                model.stopFinder()
            } else {
                StartPageLooks.ask(model)
            }
        }
    }

    // ---- the cards

    // The tests' cards (GridTest "cards"): the desktop's picture's consoles, made up (a PS5 at rest, a PS4 playing, a Steam Deck)
    private var consoles: [MyConsole] {
        demo ? [MyConsole(consoleId: "demo5", host: "192.168.1.20", name: "PS5 Living Room", ps5: true, registration: "{}"),
                MyConsole(consoleId: "demo4", host: "192.168.1.27", name: "PS4 Bedroom", ps5: false, registration: "{}")] : model.myConsoles
    }
    private var seenConsoles: [String: FoundConsole] {
        demo ? ["192.168.1.20": FoundConsole(host: "192.168.1.20", name: "PS5 Living Room", ps5: true, target: 1000100, state: "standby", consoleId: "demo5", running: ""),
                "192.168.1.27": FoundConsole(host: "192.168.1.27", name: "PS4 Bedroom", ps5: false, target: 1000, state: "ready", consoleId: "demo4", running: "Hollow Crown")] : found
    }
    private var computers: [MyGameComputer] {
        demo ? [MyGameComputer(id: "demodeck", address: "192.168.1.31", name: "Steam Deck", kind: "steamdeck", pairing: "")] : model.myComputers
    }
    private var seenComputers: [String: FoundGameComputer] {
        demo ? ["demodeck": FoundGameComputer(id: "demodeck", address: "192.168.1.31", name: "Steam Deck", game: "", busy: false, kind: "steamdeck")] : foundComputers
    }

    private var entries: [GridEntry] {
        let m = model
        let hide = streamer.on
        var list: [GridEntry] = []
        for c in consoles {
            list.append(consoleEntry(c, m, hide: hide))
        }
        let others = seenConsoles.values
            .filter { f in !consoles.contains { ($0.consoleId == f.consoleId && !f.consoleId.isEmpty) || $0.host == f.host } }
            .filter { f in !m.hidden.contains { $0.id == OwnSettings.hiddenId(f) } }
            .sorted { $0.host < $1.host }
        for f in others {
            // Signed in to PSN and PSN knows it: it registers by itself
            let auto = away.registerDuid(for: f) != nil
            var badges: [Badge] = []
            if f.state == "ready" { badges.append(Badge(text: "On", tone: "good")) } else if f.state == "standby" { badges.append(Badge(text: "Rest mode", tone: "wait")) }
            badges.append(auto ? Badge(text: "Automatic registration available", tone: "play") : Badge(text: "Not registered yet", tone: "bad"))
            list.append(GridEntry(
                id: "f" + f.consoleId + f.host, art: f.ps5 ? "console-ps5" : "console-ps4", light: f.state == "standby" ? "standby" : "on",
                glow: f.state == "ready" ? glowOn : f.state == "standby" ? glowRest : glowOff,
                title: f.name.isEmpty ? (f.ps5 ? "PlayStation 5" : "PlayStation 4") : f.name, badges: badges,
                line: [hide ? "Address hidden" : f.host, "on this network", (!f.consoleId.isEmpty && !hide) ? "ID \(f.consoleId)" : ""]
                    .filter { !$0.isEmpty }.joined(separator: "  ·  "),
                main: (text: "Register", go: { m.registering = f }), mainKind: .primary,
                menu: [MenuEntry(text: "Hide", glyph: "box") { hiding = f }]))
        }
        for g in computers {
            list.append(computerEntry(g, m, hide: hide))
        }
        for f in seenComputers.values.filter({ f in !computers.contains { $0.id == f.id } }).sorted(by: { $0.name < $1.name }) {
            list.append(GridEntry(
                id: "p" + f.id, art: "gc-" + (f.kind.isEmpty ? "tower" : f.kind), light: f.busy ? "standby" : "on",
                glow: f.busy ? glowRest : glowOn,
                title: f.name.isEmpty ? "Game computer" : f.name,
                badges: [f.busy ? Badge(text: f.busyWith.isEmpty ? "In use" : "\(f.busyWith) plays", tone: "wait") : Badge(text: "Ready", tone: "good"),
                         Badge(text: "Not paired yet", tone: "bad")],
                line: ["\(kindName(f.kind)) · game computer", hide ? "Address hidden" : f.address].joined(separator: "  ·  "),
                main: (text: "Pair", go: { m.pairingComputer = f }), mainKind: .primary))
        }
        return list
    }

    private func consoleEntry(_ c: MyConsole, _ m: AppModel, hide: Bool) -> GridEntry {
        let seen = seenConsoles.values.first { !c.consoleId.isEmpty && $0.consoleId == c.consoleId } ?? seenConsoles[c.host]
        // Not on this network and PSN reaches it: away from home (on the network it plays directly)
        let reachable = seen == nil && away.duid(for: c) != nil
        let resting = seen?.state == "standby"
        let on = seen?.state == "ready"
        var badges: [Badge] = []
        if on {
            badges.append(Badge(text: "On", tone: "good"))
        } else if resting {
            badges.append(Badge(text: "Rest mode", tone: "wait"))
        } else if reachable {
            badges.append(Badge(text: "Through PSN", tone: "play"))
        } else {
            badges.append(Badge(text: "Not seen here", tone: "neutral"))
        }
        if let game = seen?.running, !game.isEmpty {
            badges.append(Badge(text: game, tone: "neutral", dot: false))
        }
        badges.append(Badge(text: "Registered", tone: "brand"))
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
        var menu: [MenuEntry] = []
        // Not seen here: woken at its address, as the desktop's Wake
        if seen == nil { menu.append(MenuEntry(text: "Wake", glyph: "pyramid") { m.wakeConsole(c) }) }
        if reachable { menu.append(MenuEntry(text: "Play here") { m.playConsole(c) }) }
        menu.append(MenuEntry(text: "Delete", glyph: "box", danger: true) { deleting = c })
        return GridEntry(
            id: "c" + c.consoleId + c.host, art: c.ps5 ? "console-ps5" : "console-ps4", light: resting ? "standby" : "on",
            glow: on ? glowOn : resting ? glowRest : glowOff, dim: seen == nil && !reachable,
            title: c.name.isEmpty ? (c.ps5 ? "PlayStation 5" : "PlayStation 4") : c.name, badges: badges,
            line: [hide ? "Address hidden" : c.host, reached, (!c.consoleId.isEmpty && !hide) ? "ID \(c.consoleId)" : ""]
                .filter { !$0.isEmpty }.joined(separator: "  ·  "),
            main: main, mainKind: resting ? .ghost : .light, mainIcon: reachable ? "globe" : resting ? "power" : "play",
            pin: { pinFor = c }, menu: menu)
    }

    private func computerEntry(_ g: MyGameComputer, _ m: AppModel, hide: Bool) -> GridEntry {
        let seen = seenComputers[g.id]
        // Not found, and it said which adapters wake it: asleep, Play wakes it first
        let asleep = seen == nil && !m.own.gcWake(g.id).isEmpty
        let outdated = seen.map { olderThanApp($0.version) } ?? false
        var badges: [Badge] = []
        // The desktop's badges: Ready, "%1 plays" or In use, Asleep, Not found; the game it runs; Paired; Update available
        if asleep {
            badges.append(Badge(text: "Asleep", tone: "wait"))
        } else if let s = seen {
            badges.append(s.busy ? Badge(text: s.busyWith.isEmpty ? "In use" : "\(s.busyWith) plays", tone: "wait") : Badge(text: "Ready", tone: "good"))
        } else {
            badges.append(Badge(text: "Not found", tone: "neutral"))
        }
        if let game = seen?.game, !game.isEmpty {
            badges.append(Badge(text: game, tone: "neutral", dot: false))
        }
        badges.append(Badge(text: "Paired", tone: "brand"))
        if outdated { badges.append(Badge(text: "Update available", tone: "wait")) }
        let light = seen == nil ? "off" : seen?.busy == true ? "standby" : "on"
        return GridEntry(
            id: "g" + g.id, art: "gc-" + (g.kind.isEmpty ? "tower" : g.kind), light: light,
            glow: seen != nil && seen?.busy != true ? glowOn : (seen?.busy == true || asleep) ? glowRest : glowOff,
            dim: seen == nil && !asleep,
            title: g.name.isEmpty ? "Game computer" : g.name, badges: badges,
            line: ["\(kindName(g.kind)) · game computer", hide ? "Address hidden" : g.address].joined(separator: "  ·  "),
            main: (text: asleep ? "Wake up & play" : "Play", go: { m.playComputer(g) }), mainKind: asleep ? .ghost : .light,
            mainIcon: asleep ? "power" : "play",
            update: outdated ? { m.updateComputer(g) } : nil,
            menu: [MenuEntry(text: "What it shares…") { m.sharesFor = g },
                   MenuEntry(text: "Forget", glyph: "box", danger: true) { forgetting = g }])
    }

    @ViewBuilder private func card(_ e: GridEntry, compact: Bool) -> some View {
        switch e.kind {
        case .device:
            DeviceCard(share: model.deviceShare, narrow: narrow, start: shareDevice)
        case .empty:
            EmptyCard(narrow: narrow, looking: looking, add: add, search: { StartPageLooks.ask(model) }, howTo: { howTo = true })
        case .item:
            ConsoleCard(entry: e, narrow: narrow, compact: compact)
        }
    }
}

/**
 A card of Your consoles as the desktop's: the drawing on its light, the name, the badges and how it is reached, the
 main button with PIN, Update and "…" beside it; a tap anywhere does the main thing. On an iPhone its buttons under it.
 */
private struct ConsoleCard: View {
    let entry: GridEntry
    let narrow: Bool
    let compact: Bool
    @ObservedObject private var pads = PadGlyphWatch.shared

    var body: some View {
        let e = entry
        CardShell {
            if narrow {
                VStack(alignment: .leading, spacing: 12) {
                    HStack(spacing: 12) {
                        art
                        info
                    }
                    HStack(spacing: 8) {
                        mainButton
                        Spacer(minLength: 0)
                        smalls
                    }
                }
                .padding(16)
            } else {
                HStack(spacing: 0) {
                    art.padding(.trailing, compact ? 14 : 18)
                    info.frame(maxWidth: .infinity, alignment: .leading)
                    // What to do with it: one big main action, the rest small under it
                    VStack(alignment: .trailing, spacing: 8) {
                        mainButton
                        HStack(spacing: 6) { smalls }
                    }
                    .padding(.leading, 14)
                    .fixedSize()
                }
                .padding(.horizontal, 20).padding(.vertical, 18)
            }
        }
        // A tap anywhere on it does its main thing, as a click on the desktop's card
        .contentShape(RoundedRectangle(cornerRadius: 22, style: .continuous))
        .onTapGesture { e.main?.go() }
        .accessibilityAction(named: Text(e.main?.text ?? "")) { e.main?.go() }
    }

    private var art: some View {
        ArtTile(glow: entry.glow, width: narrow ? 80 : compact ? 88 : 104, height: narrow ? 84 : compact ? 100 : 124) {
            ConsoleArtView(name: entry.art, light: entry.light)
        }
        .opacity(entry.dim ? 0.55 : 1)
    }

    private var info: some View {
        VStack(alignment: .leading, spacing: 8) {
            Text(entry.title).font(Ct.font(narrow ? 18 : 20, .heavy)).foregroundColor(Ct.text).lineLimit(1)
            Flow(spacing: 6) {
                ForEach(Array(entry.badges.prefix(narrow ? 3 : 4).enumerated()), id: \.offset) { _, b in BadgeView(badge: b) }
            }
            Text(entry.line).font(Ct.font(13)).foregroundColor(Ct.textDim).lineLimit(1)
        }
    }

    @ViewBuilder private var mainButton: some View {
        if let m = entry.main {
            Button(action: m.go) {
                HStack(spacing: 9) {
                    if let icon = entry.mainIcon {
                        CtIcon(name: icon, color: entry.mainKind == .light ? Color(hex: 0x1B1340) : .white).frame(width: 17, height: 17)
                    }
                    Text(m.text).font(Ct.font(15, .heavy)).lineLimit(1)
                }
                .foregroundColor(entry.mainKind == .light ? Color(hex: 0x1B1340) : .white)
                .padding(.horizontal, 22).frame(minWidth: narrow || compact ? 0 : 150, minHeight: 46)
                .background(
                    ZStack {
                        switch entry.mainKind {
                        case .light: Capsule().fill(Color(hex: 0xF1EEFF))
                        case .ghost: Capsule().fill(Color.white.opacity(0.06)).overlay(Capsule().stroke(Color.white.opacity(0.16), lineWidth: 1))
                        case .primary: Capsule().fill(Ct.buttonGradient)
                        }
                    }
                )
                .contentShape(Capsule())
            }
            .buttonStyle(PressStyle())
            .fixedSize()
        }
    }

    @ViewBuilder private var smalls: some View {
        if let update = entry.update {
            Button("Update", action: update).buttonStyle(SmallPillStyle())
        }
        if let pin = entry.pin {
            Button("PIN", action: pin).buttonStyle(SmallPillStyle())
        }
        if !entry.menu.isEmpty {
            Menu {
                ForEach(Array(entry.menu.enumerated()), id: \.offset) { _, m in
                    Button(role: m.danger ? .destructive : nil, action: m.go) { Text(m.text) }
                }
            } label: {
                CtIcon(name: "more", color: Ct.textSoft).frame(width: 18, height: 18)
                    .frame(width: 36, height: 36)
                    .background(Circle().fill(Color.white.opacity(0.06)))
                    .overlay(Circle().stroke(Color.white.opacity(0.13), lineWidth: 1))
                    .contentShape(Circle())
            }
            .accessibilityLabel("More")
        }
    }
}

/// A pressed button a little lighter and smaller, as the app's others.
private struct PressStyle: ButtonStyle {
    func makeBody(configuration: Configuration) -> some View {
        configuration.label.opacity(configuration.isPressed ? 0.85 : 1).scaleEffect(configuration.isPressed ? 0.98 : 1)
    }
}

/// A card's small button (PIN, Update), as the desktop's.
private struct SmallPillStyle: ButtonStyle {
    func makeBody(configuration: Configuration) -> some View {
        configuration.label
            .font(Ct.font(13, .heavy)).foregroundColor(Ct.text).lineLimit(1)
            .padding(.horizontal, 14).frame(height: 36)
            .background(Capsule().fill(Color.white.opacity(configuration.isPressed ? 0.14 : 0.06)))
            .overlay(Capsule().stroke(Color.white.opacity(0.13), lineWidth: 1))
            .fixedSize()
    }
}

/// The card itself: its ground and fine edge, a little lighter under a pointer (iPad).
private struct CardShell<Content: View>: View {
    @ViewBuilder var content: Content
    @State private var hovered = false

    var body: some View {
        content
            .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .leading)
            .background(RoundedRectangle(cornerRadius: 22, style: .continuous).fill(hovered ? Ct.raised : Ct.card))
            .overlay(RoundedRectangle(cornerRadius: 22, style: .continuous).stroke(Ct.line, lineWidth: 1))
            .onHover { hovered = $0 }
    }
}

/// A badge in the desktop's tones.
private struct BadgeView: View {
    let badge: Badge
    var body: some View {
        let t = tones[badge.tone] ?? tones["neutral"]!
        HStack(spacing: 6) {
            if badge.dot { Circle().fill(t.dot).frame(width: 7, height: 7) }
            Text(badge.text).font(Ct.font(12, .bold)).foregroundColor(t.ink).lineLimit(1).frame(maxWidth: 190, alignment: .leading)
        }
        .padding(.horizontal, 10).frame(height: 24)
        .background(Capsule().fill(t.fill))
        .fixedSize()
    }
}

/// Looking for consoles on this network, on or off, as the desktop's pill: green with its dot pulsing while it looks.
private struct SearchPill: View {
    let on: Bool
    let toggle: () -> Void
    @State private var pulse = false

    var body: some View {
        let tint = on ? Ct.good : Ct.textDim
        Button(action: toggle) {
            HStack(spacing: 8) {
                Circle().fill(tint).frame(width: 8, height: 8).opacity(on && pulse ? 0.35 : 1)
                Text(on ? "Searching this network" : "Search is off").font(Ct.font(13, .bold))
                    .foregroundColor(on ? Color(hex: 0xD7FBE9) : Ct.textSoft).lineLimit(1)
            }
            .padding(.horizontal, 14).frame(height: 36)
            .background(Capsule().fill(tint.opacity(0.09)))
            .overlay(Capsule().stroke(tint.opacity(on ? 0.45 : 0.3), lineWidth: 1))
            .contentShape(Capsule())
        }
        .buttonStyle(PressStyle())
        .fixedSize()
        .onAppear { withAnimation(.easeInOut(duration: 0.9).repeatForever(autoreverses: true)) { pulse = true } }
    }
}

/// This device: its own screen and sound shared with friends, as a card beside one's consoles.
private struct DeviceCard: View {
    @ObservedObject var share: DeviceShare
    let narrow: Bool
    let start: () -> Void

    var body: some View {
        CardShell {
            if narrow {
                VStack(alignment: .leading, spacing: 12) {
                    HStack(spacing: 12) {
                        ArtTile(glow: Color(hex: 0x00A7FF).opacity(0.3), width: 80, height: 84) { DeviceArt() }
                        info
                    }
                    button
                }
                .padding(16)
            } else {
                HStack(spacing: 0) {
                    ArtTile(glow: Color(hex: 0x00A7FF).opacity(0.3), width: 104, height: 124) { DeviceArt() }.padding(.trailing, 18)
                    info.frame(maxWidth: .infinity, alignment: .leading)
                    button.padding(.leading, 14)
                }
                .padding(.horizontal, 20).padding(.vertical, 18)
            }
        }
    }

    @ViewBuilder private var button: some View {
        if share.host == nil {
            Button(action: start) {
                IconLabel(text: "Share", icon: "broadcast")
                    .font(Ct.font(15, .heavy)).foregroundColor(.white)
                    .padding(.horizontal, 22).frame(minWidth: narrow ? 0 : 120, minHeight: 46)
                    .background(Capsule().fill(Color.white.opacity(0.06)).overlay(Capsule().stroke(Color.white.opacity(0.16), lineWidth: 1)))
                    .contentShape(Capsule())
            }
            .buttonStyle(PressStyle())
            .disabled(!share.possible)
            .fixedSize()
        }
    }

    private var info: some View {
        VStack(alignment: .leading, spacing: 0) {
            Text("This device").font(Ct.font(narrow ? 18 : 20, .heavy)).foregroundColor(Ct.text)
            if share.host != nil {
                // Its room is at the top of the start page while it is shared (DeviceSharingPanel)
                BadgeView(badge: Badge(text: "Shared now", tone: "good")).padding(.top, 8)
            }
            Text("Share its screen and sound: friends watch what you play here and talk with you, in the app or a web browser.")
                .font(Ct.font(13)).foregroundColor(Ct.textDim).lineSpacing(3)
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
 No console yet, as the desktop's: looking for it, what shows up by itself, Add a console by address, Search this network
 (while the search is off), Play on your Steam Deck or PC, and the line for those without a console.
 */
private struct EmptyCard: View {
    let narrow: Bool
    let looking: Bool
    let add: () -> Void
    let search: () -> Void
    let howTo: () -> Void
    @State private var lookedLong = false

    var body: some View {
        VStack(alignment: .leading, spacing: 10) {
            HStack(spacing: 12) {
                if looking && !lookedLong { ProgressView().tint(Color(hex: 0x8C52FF)) }
                Text(looking ? "Looking for your PlayStation…" : "No consoles yet").font(Ct.font(narrow ? 18 : 20, .heavy)).foregroundColor(Ct.text)
            }
            Text("Switch your PS5 or PS4 on (rest mode is fine) and make sure it is on the same network as this device. It shows up here by itself, and so does a computer with controltogether-host (a game computer). Somewhere else? Add it by its address.")
                .font(Ct.font(14)).foregroundColor(Ct.textSoft).lineSpacing(3).fixedSize(horizontal: false, vertical: true)
            Flow(spacing: 10) {
                Button(action: add) { IconLabel(text: "Add a console by address", icon: "plus") }
                    .buttonStyle(CtButtonStyle(primary: true, h: 18, v: 11))
                if !looking {
                    Button(action: search) { IconLabel(text: "Search this network", icon: "search") }
                        .buttonStyle(CtButtonStyle(primary: false, h: 18, v: 11))
                }
                Button(action: howTo) { IconLabel(text: "Play on your Steam Deck or PC", icon: "console") }
                    .buttonStyle(CtButtonStyle(primary: false, h: 18, v: 11))
            }
            .padding(.top, 6)
            Text("No console of your own? Join a friend's with Join, above.").font(Ct.font(13)).foregroundColor(Ct.textDim).padding(.top, 6)
        }
        .padding(.horizontal, narrow ? 18 : 24).padding(.vertical, 22)
        .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .leading)
        .background(RoundedRectangle(cornerRadius: 22, style: .continuous).fill(Ct.card))
        .overlay(RoundedRectangle(cornerRadius: 22, style: .continuous).stroke(Ct.line, lineWidth: 1))
        .task(id: looking) {
            lookedLong = false
            guard looking else { return }
            try? await Task.sleep(nanoseconds: 20_000_000_000)
            lookedLong = true
        }
    }
}

/// How a Steam Deck or PC becomes a game computer, in the desktop's box (Main.qml's showGameComputerHowTo).
private enum GameComputerHowTo {
    static let command = "curl -fsSL https://github.com/Crypto90/ControlTogether/releases/latest/download/install-controltogether-host.sh | bash"

    static func spec(close: @escaping () -> Void) -> DialogSpec {
        DialogSpec(
            title: "Play on your Steam Deck or PC",
            text: "Play its games from here, like a console's, also with friends: make your Steam Deck or PC a game computer.",
            kind: .neutral, kicker: "Game computer", icon: "monitor", size: .wide,
            primary: "Copy the command", onPrimary: { UIPasteboard.general.string = command; close() },
            secondary: "Done", onSecondary: close, onDismiss: close, cancelIsSecondary: false, bodyBesideBadge: false,
            pieces: AnyView(pieces))
    }

    /// The steps, and the one command for SteamOS and Linux in a box, as the desktop's ModalSteps and CommandBox.
    private static var pieces: some View {
        VStack(alignment: .leading, spacing: 10) {
            ForEach(Array([
                "Open ControlTogether on your Steam Deck or PC (on a Steam Deck: in Desktop Mode).",
                "Settings › Game computer: switch on Use this computer as a game computer.",
                "It shows up here by itself. Choose Pair, and type the PIN it shows.",
            ].enumerated()), id: \.offset) { i, step in
                HStack(alignment: .top, spacing: 12) {
                    Text("\(i + 1)").font(Ct.font(12, .heavy)).foregroundColor(Color(hex: 0xCDB6FF))
                        .frame(width: 24, height: 24).background(Circle().fill(Color(red: 140 / 255, green: 82 / 255, blue: 1).opacity(0.22)))
                    Text(step).font(Ct.font(15)).foregroundColor(Ct.textSoft).fixedSize(horizontal: false, vertical: true).padding(.top, 2)
                }
            }
            Text("NO APP THERE? STEAMOS AND LINUX").font(Ct.font(12, .heavy)).tracking(1.1).foregroundColor(Ct.textDim).padding(.top, 6)
            Text(command).font(.system(size: 13, design: .monospaced)).foregroundColor(Ct.text).fixedSize(horizontal: false, vertical: true)
                .textSelection(.enabled)
                .padding(.horizontal, 14).padding(.vertical, 12)
                .frame(maxWidth: .infinity, alignment: .leading)
                .background(RoundedRectangle(cornerRadius: 12).fill(Ct.field))
                .overlay(RoundedRectangle(cornerRadius: 12).stroke(Ct.lineStrong, lineWidth: 1))
            Text("In a terminal (on a Steam Deck: Konsole). On Windows and a Mac, install the app there: the game computer comes with it.")
                .font(Ct.font(13)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true)
        }
    }
}

/// The keys worth knowing during a game, as the desktop's "While playing" strip: what opens the stream menu here.
private struct WhilePlaying: View {
    @ObservedObject private var pads = PadGlyphWatch.shared

    var body: some View {
        let combo = pads.glyphs != nil && PlaySettings.menuCombo ? PlaySettings.menuButtons.filter { (1...16).contains($0) } : []
        let keyboard = GCKeyboard.coalesced != nil
        Flow(spacing: 18) {
            Text("While playing").font(Ct.font(13, .heavy)).foregroundColor(Ct.textSoft).frame(height: 30)
            // What opens the stream menu here: the controller's buttons held together, a tap, ⌘O with a keyboard
            entry("Menu") {
                if !combo.isEmpty, let glyphs = pads.glyphs {
                    ForEach(Array(combo.enumerated()), id: \.offset) { i, b in
                        if i > 0 { Text("+").font(Ct.font(13)).foregroundColor(Ct.textDim) }
                        padKey(b, glyphs)
                    }
                    Text("or").font(Ct.font(13)).foregroundColor(Ct.textDim)
                }
                Keycap(text: "Tap the game")
                if keyboard {
                    Text("or").font(Ct.font(13)).foregroundColor(Ct.textDim)
                    Keycap(text: "⌘O")
                }
            }
            if keyboard { entry("Chat") { Keycap(text: "⌘T") } }
        }
        .padding(.horizontal, 18).padding(.vertical, 12)
        .frame(maxWidth: .infinity, alignment: .leading)
        .background(RoundedRectangle(cornerRadius: 16, style: .continuous).fill(Color.white.opacity(0.03)))
        .overlay(RoundedRectangle(cornerRadius: 16, style: .continuous).stroke(Color.white.opacity(0.09), lineWidth: 1))
    }

    private func entry<K: View>(_ label: String, @ViewBuilder keys: () -> K) -> some View {
        HStack(spacing: 6) {
            keys()
            Text(label).font(Ct.font(13)).foregroundColor(Ct.textSoft).padding(.leading, 2)
        }
        .frame(height: 30)
    }

    @ViewBuilder private func padKey(_ index: Int, _ glyphs: PadGlyphs) -> some View {
        switch index {
        case 1: PadGlyph(name: "cross", glyphs: glyphs, size: 22)
        case 2: PadGlyph(name: "moon", glyphs: glyphs, size: 22)
        case 3: PadGlyph(name: "box", glyphs: glyphs, size: 22)
        case 4: PadGlyph(name: "pyramid", glyphs: glyphs, size: 22)
        case 9, 10, 11, 12: ShoulderGlyph(name: ["l1", "r1", "l3", "r3"][index - 9], size: 22)
        default: Keycap(text: index < PadButtons.caps.count ? PadButtons.caps[index] : "?")
        }
    }
}

/// A key as the desktop's Keycap: a dark cap with its edge.
private struct Keycap: View {
    let text: String
    var body: some View {
        Text(text).font(Ct.font(12, .bold)).foregroundColor(Ct.text).lineLimit(1)
            .padding(.horizontal, 8).padding(.vertical, 3)
            .background(RoundedRectangle(cornerRadius: 6).fill(Color(hex: 0x221D3E)).padding(.bottom, 2))
            .background(RoundedRectangle(cornerRadius: 7).fill(Color(hex: 0x39325E)).padding(-1))
            .fixedSize()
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

/// The drawing on its soft light, as the desktop's card: the light a little under its middle.
private struct ArtTile<Art: View>: View {
    let glow: Color
    let width: CGFloat
    let height: CGFloat
    @ViewBuilder let art: () -> Art

    var body: some View {
        ZStack {
            let r = (width * width / 4 + height * height * 0.3025).squareRoot()
            RadialGradient(stops: [.init(color: glow, location: 0), .init(color: glow.opacity(0), location: 0.68)],
                           center: UnitPoint(x: 0.5, y: 0.55), startRadius: 0, endRadius: r)
            art().padding(10)
        }
        .frame(width: width, height: height)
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
            PsnSignInPage(close: { signingIn = false }) { result in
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
