// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Host a session, as the desktop's one page (gui/src/qml/HostDialog.qml) and the Android app's
// (ui/HostPage.kt): what to share (one's consoles and game computers, those the network shows and that still
// have to be set up, which the page's button does first, This device, Just talk), who can
// join (Private or Public room, its title and language, who gets in, the live picture in the list), the
// players (room size, who controls), the switches and the relay; at the right from 900 pt your room as
// the list shows it and the invites; at the bottom what is about to start, Cancel and Start (Wake up &
// start). Start plays the console or game computer and shares it with these settings, shares this
// device, or starts a session without a game: no second page.

import CTCore
import SwiftUI
import UIKit

/// What the Host page starts: one's console (through PSN where it is away), game computer, this device, no game, or what plays
/// already; and what the network shows and still has to be set up once (registered, or paired), which the page opens itself.
enum HostSource: Equatable {
    case console(MyConsole, away: Bool)
    case computer(MyGameComputer)
    case device
    case talk
    /// One's console or game computer plays already (Share with friends from its menu): Start shares it.
    case playing
    /// Found in the network, not set up yet.
    case setUp(FoundConsole)
    case pair(FoundGameComputer)
}

/// One's console or game computer that plays already: its name, "ps5", "ps4" or "pc", a game computer's drawing, what it plays.
struct HostPlaying {
    let name: String
    let kind: String
    var drawing = ""
    var running = ""
    var titleId = ""
}

/// One source on the Host page, as the desktop's cards say each one's state.
struct HostSourceCard: Identifiable {
    let id: String
    let source: HostSource
    let title: String
    let line: String
    let lineColor: Color
    let art: AnyView
    /// Rests or sleeps: Start wakes it ("Wake up & start").
    var wakes = false
    /// The room list's words for what it runs on: "ps5", "ps4", "pc" or "".
    var kind = ""
    var running = ""
    var titleId = ""
    var enabled = true

    /// Only found so far: it is set up first.
    var settingUp: Bool {
        switch source {
        case .setUp, .pair: return true
        default: return false
        }
    }
    /// One's own console or game computer, ready to be shared.
    var own: Bool {
        switch source {
        case .console, .computer: return true
        default: return false
        }
    }
}

/// The Host page's choices that hold for the next time too (the rest are the settings').
private enum HostPageKeep {
    static let d = UserDefaults.standard
    /// Room size: the people in it, the host too (2 to 8, 16 with a relay).
    static var roomSize: Int { get { d.object(forKey: "host_room_size") as? Int ?? 8 } set { d.set(newValue, forKey: "host_room_size") } }
    /// Who controls: 0 Together, 1 One at a time, 2 Only me, 3 Each their own.
    static var mode: Int { get { d.integer(forKey: "host_mode") } set { d.set(newValue, forKey: "host_mode") } }
    /// What was hosted last ("device", "talk", a console's or game computer's key), chosen again first.
    static var source: String { get { d.string(forKey: "host_source") ?? "" } set { d.set(newValue, forKey: "host_source") } }
}

/// The tests' way to the Host page with consoles on it (the simulator's pictures).
enum HostTest {
    static var demo: Bool { CommandLine.arguments.contains("--demo-consoles") || unset }
    /// A PS5 and a Steam Deck found in the network, neither set up yet.
    static var unset: Bool { CommandLine.arguments.contains("--demo-found") }
    /// A public room, its title and language, as the desktop's picture has them.
    static var publicRoom: Bool { CommandLine.arguments.contains("--demo-public") }
    static let consoles = unset ? [] : [
        MyConsole(consoleId: "demo-ps5", host: "192.168.1.20", name: "PS5 Living Room", ps5: true, registration: "{}"),
        MyConsole(consoleId: "demo-ps4", host: "192.168.1.21", name: "PS4 Bedroom", ps5: false, registration: "{}"),
    ]
    static let found = unset ? [
        "192.168.1.20": FoundConsole(host: "192.168.1.20", name: "PS5 Living Room", ps5: true, target: 0, state: "ready", consoleId: "demo-ps5", running: ""),
    ] : [
        "192.168.1.20": FoundConsole(host: "192.168.1.20", name: "PS5 Living Room", ps5: true, target: 0, state: "standby", consoleId: "demo-ps5", running: ""),
        "192.168.1.21": FoundConsole(host: "192.168.1.21", name: "PS4 Bedroom", ps5: false, target: 0, state: "ready", consoleId: "demo-ps4", running: "Hollow Crown"),
    ]
    static let computers = unset ? [] : [MyGameComputer(id: "demo-gc", address: "192.168.1.30", name: "Steam Deck", kind: "steamdeck", pairing: "")]
    static var foundComputers: [String: FoundGameComputer] {
        var g = FoundGameComputer(id: "demo-gc", address: "192.168.1.30", name: "Steam Deck", game: "", busy: false)
        g.kind = "steamdeck"
        return ["demo-gc": g]
    }
}

/// The room as ct_host_set_room takes it.
func hostRoomJson(console: String, gameComputer: Bool, listed: Bool, title: String, game: String, lang: String, titleId: String = "") -> String {
    let o: [String: Any] = [
        "public": listed,
        "title": title.trimmingCharacters(in: .whitespacesAndNewlines),
        "game": game.trimmingCharacters(in: .whitespacesAndNewlines),
        "lang": lang,
        "titleId": titleId,
        "console": console,
        "gc": gameComputer,
    ]
    guard let data = try? JSONSerialization.data(withJSONObject: o) else { return "{}" }
    return String(decoding: data, as: UTF8.self)
}

struct HostPage: View {
    @EnvironmentObject var model: AppModel
    /// What plays already, when Share with friends opened the page from its menu: only it.
    var playing: HostPlaying?
    /// Where it starts: "device" for This device (its card on the start page).
    var startAt = ""
    /// Only This device (sharing it from a shortcut).
    var onlyDevice = false
    /**
     * While hosting (the room panel's Change…): only what to share, as the desktop's page in its switching way; the
     * room, its players and its invites stay. Not This device: its room lives in the broadcast, not in the app.
     */
    var switching = false
    let start: (HostSource, ShareChoice) -> Void
    let close: () -> Void
    /// "Try it with another device…" (TryPage.swift); nil where it cannot be.
    var tryIt: (() -> Void)?

    var body: some View {
        FoundWatch(finder: model.finder, gcFinder: model.gcFinder) { found, computers in
            HostPageBody(found: HostTest.demo ? HostTest.found : found, foundComputers: HostTest.demo ? HostTest.foundComputers : computers,
                         playing: playing, startAt: startAt, onlyDevice: onlyDevice, switching: switching, start: start, close: close,
                         tryIt: tryIt)
        }
    }
}

private struct HostPageBody: View {
    @EnvironmentObject var model: AppModel
    @Environment(\.ctScreen) private var screen
    @ObservedObject private var away = PsnAway.shared
    @ObservedObject private var streamer = Streamer.shared
    let found: [String: FoundConsole]
    let foundComputers: [String: FoundGameComputer]
    let playing: HostPlaying?
    let startAt: String
    let onlyDevice: Bool
    let switching: Bool
    let start: (HostSource, ShareChoice) -> Void
    let close: () -> Void
    let tryIt: (() -> Void)?

    @State private var chosenKey = ""
    /// Chosen by hand: what shows up in the network later changes nothing any more.
    @State private var picked = false
    @State private var loaded = false
    @State private var publicRoom = false
    @State private var title = ""
    @State private var gameName = ""
    @State private var lang = ""
    @State private var preview = true
    /// 0 Join and play, 1 Join as viewers, 2 Ask to join (ct_host_new's policy).
    @State private var policy = 2
    @State private var mode = 0
    @State private var web = true
    @State private var keyMouse = false
    @State private var maySleep = false
    @State private var keepAsleep = false
    @State private var onTv = PlaySettings.noPicture
    @State private var relay = 0
    @State private var roomSize = 8

    private let controlNames = ["Together", "One at a time", "Only me", "Each their own"]
    private let doorNames = [2: "Ask to join", 1: "Join as viewers", 0: "Join and play"]

    // ---- the cards

    private var cards: [HostSourceCard] {
        let ps = Color(hex: 0x7C5CFF), pc = Color(hex: 0x00A7FF)
        let awake = Color(hex: 0x9FF0CC), resting = Color(hex: 0xFBD98C)
        if let p = playing {
            let art = p.kind == "pc" ? "gc-" + (p.drawing.isEmpty ? "tower" : p.drawing) : p.kind == "ps4" ? "console-ps4" : "console-ps5"
            return [HostSourceCard(id: "playing", source: .playing, title: p.name,
                                   line: p.running.isEmpty ? "Plays now: Start shares it with these settings" : "Plays now · \(p.running)",
                                   lineColor: awake, art: AnyView(HostArt(glow: p.kind == "pc" ? pc : ps) { ConsoleArtView(name: art, light: "on") }),
                                   kind: p.kind, running: p.running, titleId: p.titleId)]
        }
        let device = HostSourceCard(id: "device", source: .device, title: "This device",
                                    line: model.deviceShare.host != nil ? "Shared now: its room is on the start page"
                                        : !model.deviceShare.possible ? "This copy of the app is signed without its app group, so it cannot share its screen."
                                        : "Its own screen and sound: friends watch what you play here and talk with you",
                                    lineColor: Ct.textSoft, art: AnyView(HostArt(glow: pc) { DeviceArt() }),
                                    enabled: model.deviceShare.possible && model.deviceShare.host == nil)
        if onlyDevice { return [device] }
        var out: [HostSourceCard] = []
        for c in HostTest.demo ? HostTest.consoles : model.myConsoles {
            let seen = found.values.first { !c.consoleId.isEmpty && $0.consoleId == c.consoleId } ?? found[c.host]
            let psn = seen == nil && away.duid(for: c) != nil
            let rest = seen?.state == "standby"
            let ready = seen?.state == "ready"
            let line = rest ? "Rest mode · woken up when you start"
                : ready && !(seen?.running ?? "").isEmpty ? "On · running \(seen!.running)"
                : ready ? "Ready." : psn ? "Over the internet (PSN)." : "Not seen on this network"
            out.append(HostSourceCard(id: "c" + c.consoleId + c.host, source: .console(c, away: psn), title: c.name.isEmpty ? (c.ps5 ? "PS5" : "PS4") : c.name,
                                      line: line, lineColor: rest ? resting : ready ? awake : Ct.textSoft,
                                      art: AnyView(HostArt(glow: ps, dim: seen == nil && !psn) {
                                          ConsoleArtView(name: c.ps5 ? "console-ps5" : "console-ps4", light: rest ? "standby" : "on")
                                      }),
                                      wakes: rest, kind: c.ps5 ? "ps5" : "ps4", running: seen?.running ?? "", titleId: seen?.titleId ?? ""))
        }
        for g in HostTest.demo ? HostTest.computers : model.myComputers {
            let seen = foundComputers[g.id]
            let asleep = seen == nil && !model.own.gcWake(g.id).isEmpty
            let line: String
            if asleep { line = "Game computer · asleep, woken up when you start" }
            else if let s = seen {
                line = s.busy ? (s.busyWith.isEmpty ? "In use by another app" : "\(s.busyWith) plays on it now")
                    : s.game.isEmpty ? "Game computer · ready" : "Game computer · running \(s.game)"
            } else { line = "Game computer · not found right now" }
            out.append(HostSourceCard(id: "g" + g.id, source: .computer(g), title: g.name.isEmpty ? "Game computer" : g.name, line: line,
                                      lineColor: asleep ? resting : seen != nil && seen?.busy == false ? awake : Ct.textSoft,
                                      art: AnyView(HostArt(glow: pc, dim: seen == nil && !asleep) {
                                          ConsoleArtView(name: "gc-" + (g.kind.isEmpty ? "tower" : g.kind), light: seen == nil ? "off" : seen?.busy == true ? "standby" : "on")
                                      }),
                                      wakes: asleep, kind: "pc", running: seen?.game ?? ""))
        }
        if !switching { out += foundCards }
        // Switching: This device's room is the broadcast's own, so the room in the app cannot become it
        if !switching { out.append(device) }
        out.append(HostSourceCard(id: "talk", source: .talk, title: "Just talk", line: "Voice, webcams and chat, no game: to meet before playing",
                                  lineColor: Ct.textSoft, art: AnyView(IconTile(icon: "chat").frame(width: 56, height: 44))))
        return out
    }

    /**
     After them what the app found in the network and that still has to be set up once (a console registered, a game
     computer paired): the button at the foot of the page does that, and comes back here. Each has the same key as once it is
     one's own, so that it stays the chosen one. Not those hidden from the start page.
     */
    private var foundCards: [HostSourceCard] {
        let mine = HostTest.demo ? HostTest.consoles : model.myConsoles
        let computers = HostTest.demo ? HostTest.computers : model.myComputers
        let awake = Color(hex: 0x9FF0CC)
        let consoles = found.values
            .filter { f in !mine.contains { ($0.consoleId == f.consoleId && !f.consoleId.isEmpty) || $0.host == f.host } }
            .filter { f in !model.hidden.contains { $0.id == OwnSettings.hiddenId(f) } }
            .sorted { $0.host < $1.host }
        let others = foundComputers.values.filter { f in !computers.contains { $0.id == f.id } }.sorted { $0.name < $1.name }
        var out: [HostSourceCard] = []
        for f in consoles {
            let art = AnyView(HostArt(glow: Color(hex: 0x7C5CFF)) {
                ConsoleArtView(name: f.ps5 ? "console-ps5" : "console-ps4", light: f.state == "standby" ? "standby" : "on")
            })
            out.append(HostSourceCard(id: "c" + f.consoleId + f.host, source: .setUp(f), title: f.name.isEmpty ? (f.ps5 ? "PS5" : "PS4") : f.name,
                                      line: "Found in your network · set it up once, then start", lineColor: awake, art: art, kind: f.ps5 ? "ps5" : "ps4"))
        }
        for f in others {
            let art = AnyView(HostArt(glow: Color(hex: 0x00A7FF)) {
                ConsoleArtView(name: "gc-" + (f.kind.isEmpty ? "tower" : f.kind), light: f.busy ? "standby" : "on")
            })
            out.append(HostSourceCard(id: "g" + f.id, source: .pair(f), title: f.name.isEmpty ? "Game computer" : f.name,
                                      line: "Found in your network · pair it once, then start", lineColor: awake, art: art, kind: "pc"))
        }
        return out
    }

    var body: some View {
        let cards = self.cards
        let chosen = cards.first { $0.id == chosenKey } ?? cards[0]
        let talk = chosen.source == .talk
        let device = chosen.source == .device
        let game = !talk && !device
        let gc = chosen.kind == "pc"
        let most = relay != 0 ? 16 : 8
        let size = min(most, max(2, roomSize))
        let door = device && policy == 0 ? 1 : policy
        let shownMode = mode == 3 && !gc ? 0 : mode
        let roomsOn = !(AppOptions.roomsUrl ?? "").isEmpty && model.settings.meet
        let hostName = model.name.isEmpty ? "Host" : model.name
        let roomTitle = title.replacingOccurrences(of: "\\s+", with: " ", options: .regularExpression).trimmingCharacters(in: .whitespaces)
        let shownTitle = roomTitle.isEmpty ? "\(hostName)'s room" : roomTitle
        let canStart = chosen.enabled && (switching || chosen.settingUp || !(publicRoom && !roomsOn))
        let summary: [String] = (publicRoom ? ["Public room “\(shownTitle)”"] + (lang.isEmpty ? [] : [languageName(lang)]) : ["Private session"])
            + ["\(size) players", talk ? "Just talk" : device ? "Only me" : controlNames[shownMode]]

        PageFrame(title: switching ? "Share something else" : "Host a session", back: close, bar: {
            TitleRow(title: switching ? "Share something else" : "Host a session", back: close) {
                Spacer(minLength: 8)
                hostingAs(hostName, showName: screen.width >= 520)
            }
        }, footer: AnyView(startBar(switching ? "The room and everybody in it stay. Your friends see the new picture as soon as it comes."
                                    : summary.joined(separator: "  ·  "), chosen, canStart) { go(chosen, size: size, door: door, mode: shownMode) })) {
            GeometryReader { geo in
                let gutter = pageGutter(screen)
                let inner = max(0, min(geo.size.width - gutter * 2, 1336))
                let wide = screen.twoColumns
                let side = wide ? min(440, max(360, inner * 0.3)) : inner
                let main = wide ? inner - side - 24 : inner
                ScrollView {
                    Group {
                        if switching {
                            // Only what to share: the room's parts stay as they are
                            switchList(cards, chosen, main: inner)
                        } else if wide {
                            HStack(alignment: .top, spacing: 24) {
                                left(cards, chosen, main: main, talk: talk, device: device, game: game, gc: gc, size: size, most: most, door: door,
                                     mode: shownMode, roomsOn: roomsOn, hostName: hostName)
                                    .frame(width: main)
                                right(chosen, title: shownTitle, hostName: hostName, game: game, talk: talk, device: device, size: size, door: door, mode: shownMode)
                                    .frame(width: side)
                            }
                        } else {
                            VStack(spacing: 18) {
                                left(cards, chosen, main: main, talk: talk, device: device, game: game, gc: gc, size: size, most: most, door: door,
                                     mode: shownMode, roomsOn: roomsOn, hostName: hostName)
                                right(chosen, title: shownTitle, hostName: hostName, game: game, talk: talk, device: device, size: size, door: door, mode: shownMode)
                            }
                        }
                    }
                    .frame(width: inner)
                    .frame(maxWidth: .infinity)
                    .padding(.top, screen.short ? 12 : 20).padding(.bottom, 28)
                }
            }
        }
        .onAppear { load(cards) }
        // What the network shows comes a moment after the page
        .onChange(of: cards.map(\.id)) { _ in if loaded && !picked { chosenKey = firstChoice(self.cards) } }
        .onChange(of: chosenKey) { _ in
            if let c = self.cards.first(where: { $0.id == chosenKey }), !c.running.isEmpty { gameName = c.running }
        }
    }

    // ---- the left column: console, who can join, players

    @ViewBuilder
    /// The switching way's only part: what can be shared instead.
    private func switchList(_ cards: [HostSourceCard], _ chosen: HostSourceCard, main: CGFloat) -> some View {
        VStack(alignment: .leading, spacing: 8) {
            SectionLabel(text: "Console")
            PageGrid(items: cards, columns: max(1, min(cards.count, Int((main + 10) / 270)))) { c in
                ChoiceCard(title: c.title, subtitle: c.line, chosen: c.id == chosen.id, subtitleColor: c.lineColor, tick: true, enabled: c.enabled,
                           subtitleLines: screen.short ? 2 : nil,
                           action: { chosenKey = c.id; picked = true }) { c.art }
            }
            Text("This device's screen cannot take the room's place here: on an iPhone or iPad its room lives in the screen broadcast.")
                .font(Ct.font(12)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true)
        }
    }

    private func left(_ cards: [HostSourceCard], _ chosen: HostSourceCard, main: CGFloat, talk: Bool, device: Bool, game: Bool, gc: Bool, size: Int,
                      most: Int, door: Int, mode: Int, roomsOn: Bool, hostName: String) -> some View {
        VStack(alignment: .leading, spacing: 18) {
            VStack(alignment: .leading, spacing: 8) {
                SectionLabel(text: "Console")
                if playing == nil && !onlyDevice && !cards.contains(where: { $0.own || $0.settingUp }) {
                    Text("No console found yet. Switch your PS5 or PS4 on, in the same network as this device: it shows up here by itself. Or share this device.")
                        .font(Ct.font(14)).foregroundColor(Color(hex: 0xFBD98C)).fixedSize(horizontal: false, vertical: true)
                    // The app has not looked yet (iOS asks first whether it may), or the search is switched off
                    if model.finder == nil {
                        Button { StartPageLooks.ask(model) } label: { IconLabel(text: "Search this network", icon: "search") }
                            .buttonStyle(PillButtonStyle(kind: "ghost", small: true)).padding(.bottom, 4)
                    }
                }
                PageGrid(items: cards, columns: max(1, min(cards.count, Int((main + 10) / 270)))) { c in
                    ChoiceCard(title: c.title, subtitle: c.line, chosen: c.id == chosen.id, subtitleColor: c.lineColor, tick: true, enabled: c.enabled,
                               subtitleLines: screen.short ? 2 : nil,
                               action: { chosenKey = c.id; picked = true }) { c.art }
                }
            }
            VStack(alignment: .leading, spacing: 8) {
                SectionLabel(text: "Who can join")
                PageGrid(items: [false, true], columns: main >= 540 ? 2 : 1) { pub in
                    if pub {
                        ChoiceCard(title: "Public room", subtitle: "Listed for everybody under Join", chosen: publicRoom, action: { publicRoom = true }) {
                            IconTile(icon: "globe", tint: Ct.heading.opacity(0.18), color: Color(hex: 0xB9BFFF))
                        }
                    } else {
                        ChoiceCard(title: "Private", subtitle: "Only friends I send my invite to", chosen: !publicRoom, action: { publicRoom = false }) {
                            IconTile(icon: "lock")
                        }
                    }
                }
                PageCard {
                    VStack(alignment: .leading, spacing: 12) {
                        if publicRoom {
                            if !roomsOn {
                                NoteBox(text: (AppOptions.roomsUrl ?? "").isEmpty ? "Public rooms are switched off in Settings › Network & invites."
                                        : "A public room needs the meeting point, which is switched off in Settings › Network & invites.", tone: .wait)
                            }
                            PageGrid(items: [0, 1], columns: main >= 560 ? 2 : 1, spacing: 12) { i in
                                VStack(alignment: .leading, spacing: 0) {
                                    if i == 0 {
                                        FieldLabel(text: "Title")
                                        PageField(placeholder: "\(hostName)'s room", text: $title)
                                            .onChange(of: title) { v in if v.count > 60 { title = String(v.prefix(60)) } }
                                    } else {
                                        FieldLabel(text: "Language")
                                        ChoiceField(label: "Language", items: [("", "Any language")] + roomLanguages, chosen: lang) { lang = $0 }
                                    }
                                }
                            }
                            if game {
                                VStack(alignment: .leading, spacing: 0) {
                                    FieldLabel(text: "Game")
                                    PageField(placeholder: "What you play", text: $gameName)
                                }
                            }
                        }
                        doors(main: main, device: device, game: game, door: door, mode: mode)
                        if publicRoom && roomsOn && !talk {
                            // A picture of the game now and then; none in streamer mode
                            PageToggleRow(title: "Live picture in the list",
                                          subtitle: streamer.on ? "Off while streamer mode is on."
                                            : game && onTv ? "Needs the picture on this device: “I play on the TV” is on."
                                            : "A small picture of your game every 45 seconds, so that people see what you play.",
                                          on: Binding(get: { preview && !streamer.on }, set: { preview = $0 }), icon: "monitor", enabled: !streamer.on)
                        }
                        if publicRoom && roomsOn {
                            HStack(alignment: .top, spacing: 8) {
                                CtIcon(name: "shield", color: Ct.headingSoft).frame(width: 16, height: 16).padding(.top, 1)
                                Text("Players connect to your device directly and so learn its internet address; in a public room, anybody who reads the list. Your private invites stay private.")
                                    .font(Ct.font(13)).foregroundColor(Ct.textSoft).fixedSize(horizontal: false, vertical: true)
                            }
                        }
                    }
                }
            }
            VStack(alignment: .leading, spacing: 8) {
                SectionLabel(text: "Players")
                let sizeCard = PageCard(padding: 14) {
                    HStack {
                        Text("Room size").font(Ct.font(14, .heavy)).foregroundColor(Ct.text).lineLimit(1)
                        Spacer(minLength: 6)
                        RoomStepper(value: size, from: 2, to: most) { roomSize = $0 }
                    }
                    Text(size - 1 == 1 ? "You and 1 friend" : "You and up to \(size - 1) friends").font(Ct.font(12)).foregroundColor(Ct.textDim).padding(.top, 2)
                }
                let controlCard = PageCard(padding: 14) {
                    Text("Who controls").font(Ct.font(14, .heavy)).foregroundColor(Ct.text)
                    Segmented(items: Array(controlNames.prefix(gc ? 4 : 3)), chosen: mode) { self.mode = $0 }.padding(.top, 6)
                    Text(mode == 1 ? "Whoever moves takes over; the others rest." : mode == 2 ? "Your friends watch."
                         : mode == 3 ? "Every player is a player of their own: you 1, your friends 2, 3 and 4. For games with local multiplayer."
                         : "Everybody's buttons count at the same time.")
                        .font(Ct.font(12)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true).padding(.top, 6)
                }
                // Who controls a game: there is none in Just talk, and on this device only you can press
                if main >= 600 && game {
                    HStack(alignment: .top, spacing: 12) {
                        sizeCard.frame(width: 230)
                        controlCard
                    }
                    .fixedSize(horizontal: false, vertical: true)
                } else {
                    sizeCard
                    if game { controlCard }
                }
                let toggles = toggleItems(game: game, gc: gc)
                PageGrid(items: toggles, columns: max(1, min(3, toggles.count, Int((main + 10) / 270)))) { t in toggleRow(t) }
                relayCard
            }
        }
    }

    /// Who gets in, as the desktop's three cards (no Join and play for this device: nobody else can press on it).
    private func doors(main: CGFloat, device: Bool, game: Bool, door: Int, mode: Int) -> some View {
        let items: [(Int, String, String)] = [(2, "door", "You approve each player first"), (1, "eye", "They play once you allow it")]
            + (device ? [] : [(0, "people", "No approval, they play right away")])
        return VStack(alignment: .leading, spacing: 0) {
            FieldLabel(text: "Who gets in")
            PageGrid(items: items, columns: main >= 600 ? items.count : 1, spacing: 8) { item in
                ChoiceCard(title: doorNames[item.0] ?? "", subtitle: item.2, chosen: door == item.0, compact: true, action: { policy = item.0 }) {
                    CtIcon(name: item.1, color: door == item.0 ? Color(hex: 0xCDB6FF) : Ct.textSoft).frame(width: 18, height: 18)
                }
            }
            // "Only me" leaves nobody else at the controller, whatever the door says
            if game && mode == 2 {
                Text("While only you control (Who controls: Only me), everybody watches either way.").font(Ct.font(12)).foregroundColor(Ct.textDim)
                    .padding(.top, 6)
            }
        }
    }

    private enum ToggleItem { case web, keyMouse, maySleep, keepAsleep, onTv }

    private func toggleItems(game: Bool, gc: Bool) -> [ToggleItem] {
        var t: [ToggleItem] = [.web]
        if gc { t.append(.keyMouse) }
        if game { t.append(.maySleep) }
        // Only one's own console sleeps and wakes from here
        if game && !gc { t.append(.keepAsleep) }
        if game { t.append(.onTv) }
        return t
    }

    @ViewBuilder
    private func toggleRow(_ t: ToggleItem) -> some View {
        switch t {
        case .web: PageToggleRow(title: "Browsers allowed", subtitle: "Friends without the app", on: $web, icon: "browser")
        case .keyMouse:
            PageToggleRow(title: "Mouse and keyboard", subtitle: keyMouse ? "Friends you allow use theirs in the game: the mouse one at a time, keys together."
                          : "Off: friends play with controllers only", on: $keyMouse, icon: "monitor")
        case .maySleep: PageToggleRow(title: "Last one out may rest it", subtitle: "For lending it while you’re out", on: $maySleep, icon: "moon")
        case .keepAsleep: PageToggleRow(title: "Room stays while it sleeps", subtitle: "Friends can wake the console", on: $keepAsleep, icon: "power")
        case .onTv: PageToggleRow(title: "I play on the TV", subtitle: "No picture or sound here", on: $onTv, icon: "tv")
        }
    }

    /// The relay, as the desktop's card: off, the project's for supporters, or one's own; the key and the link are in Settings › Hosting.
    private var relayCard: some View {
        let offered = ct_relay_offered() != 0
        let modes = offered ? [0, 1, 2] : [0, 2]
        let names = [0: "Off", 1: "The project's relay", 2: "Your own relay"]
        let s = model.settings
        let note: String = relay == 1 ? (!s.validSupporterKey.isEmpty || !s.hostAccessKey.isEmpty
                                           ? "♥ With your \(s.hostAccessKey.isEmpty ? "supporter key" : "access key"). If the relay does not take it, friends join this device directly."
                                           : "Needs your supporter key or an access key, under Settings › Hosting.")
            : relay == 2 ? (s.hostRelayLink.isEmpty ? "Paste your relay's link (controltogether-relay://…) under Settings › Hosting." : "Friends join through your relay.")
            : ""
        return PageCard(padding: 14) {
            Text("Relay").font(Ct.font(14, .heavy)).foregroundColor(Ct.text)
            Text(relay == 1 ? "For supporters of the project: its server sends the game to every friend, so this device sends it only once, and a room holds up to 16 players, you included."
                 : relay == 2 ? "A server of yours sends the game to every friend, so this device sends it only once, and a room holds up to 16 players, you included."
                 : "Friends join this device directly, and its upload carries them all. A relay helps when it cannot.")
                .font(Ct.font(12)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true).padding(.top, 2).padding(.bottom, 8)
            Segmented(items: modes.map { names[$0] ?? "" }, chosen: max(0, modes.firstIndex(of: relay) ?? 0)) { relay = modes[$0] }
            if !note.isEmpty {
                Text(note).font(Ct.font(12)).foregroundColor(note.hasPrefix("♥") || (relay == 2 && !s.hostRelayLink.isEmpty) ? Ct.headingSoft : Color(hex: 0xFBD98C))
                    .fixedSize(horizontal: false, vertical: true).padding(.top, 8)
            }
        }
    }

    // ---- the right column: the room in the list, the invites

    @ViewBuilder
    private func right(_ chosen: HostSourceCard, title: String, hostName: String, game: Bool, talk: Bool, device: Bool, size: Int, door: Int, mode: Int) -> some View {
        VStack(alignment: .leading, spacing: 16) {
            if publicRoom {
                VStack(alignment: .leading, spacing: 8) {
                    SectionLabel(text: "Your room in the list")
                    preview(title: title, host: hostName, game: game ? gameName.trimmingCharacters(in: .whitespaces) : "",
                            badges: roomBadges(kind: game ? chosen.kind : "", size: size, control: talk ? "Just talk" : device ? "Only me" : controlNames[mode],
                                               door: doorNames[door] ?? ""))
                    Text("The list shows the title, the language, the game and how many play, and with the live picture on a small picture of your game. It names no address: players find you through the meeting point. A public room has an invite of its own, which changes when the room closes, so that strangers cannot come back later; your private invite does not lead into it. While playing, the menu shows who knocks, and lets you close the room to newcomers and remove and block a player.")
                        .font(Ct.font(12)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true)
                }
            }
            invites
            // The way a friend comes, tried alone first (TryPage.swift)
            if let tryIt {
                Button(action: tryIt) { IconLabel(text: "Try it with another device…", icon: "gamepad") }
                    .buttonStyle(PillButtonStyle(kind: "ghost", small: true))
            }
        }
    }

    /// The room's labels in the list: what it runs on, how many play, the language, how it is played, how one gets in, browsers.
    private func roomBadges(kind: String, size: Int, control: String, door: String) -> [(String, BadgeTone)] {
        var out: [(String, BadgeTone)] = []
        if !consoleName(kind).isEmpty { out.append((consoleName(kind), .system)) }
        out.append(("1 / \(size) players", .neutral))
        out.append((lang.isEmpty ? "Any language" : languageName(lang), .neutral))
        out.append((control, .play))
        out.append((door, .door))
        if web { out.append(("Browsers welcome", .web)) }
        return out
    }

    /// Your room in the list, as the desktop's dashed preview.
    private func preview(title: String, host: String, game: String, badges: [(String, BadgeTone)]) -> some View {
        HStack(alignment: .top, spacing: 14) {
            LetterTile(text: game.isEmpty ? title : game, size: 64)
            VStack(alignment: .leading, spacing: 2) {
                HStack(spacing: 0) {
                    Text(title).font(Ct.font(15, .heavy)).foregroundColor(Ct.text).lineLimit(1)
                    if !model.settings.validSupporterKey.isEmpty { Text(" ♥").font(Ct.font(14, .bold)).foregroundColor(Color(hex: 0xFF8A87)) }
                }
                Text(game.isEmpty ? "Hosted by \(host)" : "\(host) plays \(game)").font(Ct.font(12)).foregroundColor(Ct.textSoft).lineLimit(1)
                Flow(spacing: 6) {
                    ForEach(Array(badges.enumerated()), id: \.offset) { _, b in Badge(text: b.0, tone: b.1, small: false) }
                }
                .padding(.top, 6)
            }
            .frame(maxWidth: .infinity, alignment: .leading)
        }
        .padding(14)
        .background(RoundedRectangle(cornerRadius: 18, style: .continuous).fill(Ct.ground))
        .overlay(RoundedRectangle(cornerRadius: 18, style: .continuous).stroke(Ct.heading.opacity(0.55), style: StrokeStyle(lineWidth: 1, dash: [4, 3])))
    }

    /// The invites, as the desktop's card has them in its order, the link everybody can open first and those for the app only
    /// last, named as in the room's menu: they come once sharing starts (a new key for every session).
    private var invites: some View {
        let meet = model.settings.meet
        var rows: [(String, Color, String)] = []
        if web && meet { rows.append(("Your link", Ct.good, "Opens in any browser, on a phone too: nothing to install. Friends with the app can open it there.")) }
        if meet { rows.append(("Room code", Ct.wait, "To say out loud: friends type it at play.controltogether.com or under Join in the app. It works while you host.")) }
        rows.append((relay != 0 ? "For the app, at home or elsewhere" : "For the app, over the internet", Color(hex: 0xA77BFF),
                     relay != 0 ? "For friends anywhere, also at home: they join through the relay."
                        : meet ? "For friends anywhere. With most routers they get in by themselves, through the meeting point."
                        : "For friends anywhere. The UDP port has to reach this device: forward it in your router."))
        if relay == 0 { rows.append(("For the app, in the same network", Ct.focus, "For friends in your home network or in the same VPN. Works right away.")) }
        return PageCard {
            SectionLabel(text: "Invites")
            Text(publicRoom ? "Players find your room in the list. To send friends straight to it, copy its invite once it runs: it is new for every public session."
                 : "Your invites come as you start, each to copy or share from the room's menu while you play. They are new for every session.")
                .font(Ct.font(13)).foregroundColor(Ct.textSoft).fixedSize(horizontal: false, vertical: true).padding(.top, 4).padding(.bottom, 4)
            ForEach(Array(rows.enumerated()), id: \.offset) { _, r in
                HStack(alignment: .top, spacing: 12) {
                    Circle().fill(r.1).frame(width: 9, height: 9).padding(.top, 6)
                    VStack(alignment: .leading, spacing: 2) {
                        HStack {
                            Text(r.0).font(Ct.font(15, .heavy)).foregroundColor(Ct.text)
                            Spacer(minLength: 6)
                            Text("When you start").font(Ct.font(12, .semibold)).foregroundColor(Ct.textDim)
                        }
                        Text(r.2).font(Ct.font(13)).foregroundColor(Ct.textSoft).fixedSize(horizontal: false, vertical: true)
                    }
                }
                .padding(12)
                .background(RoundedRectangle(cornerRadius: 14, style: .continuous).fill(Color.white.opacity(0.03)))
                .padding(.top, 10)
            }
        }
    }

    /// Hosting as Alex, with your picture.
    private func hostingAs(_ name: String, showName: Bool) -> some View {
        HStack(spacing: 10) {
            ZStack {
                Circle().fill(Ct.raised)
                if let data = model.avatar, let image = UIImage(data: data) {
                    Image(uiImage: image).resizable().scaledToFill()
                } else {
                    Text(String(name.prefix(1)).uppercased()).font(Ct.font(13, .bold)).foregroundColor(Ct.text)
                }
            }
            .frame(width: 28, height: 28).clipShape(Circle())
            if showName {
                (Text("Hosting as ").foregroundColor(Ct.textSoft) + Text(name).foregroundColor(Ct.text).bold())
                    .font(Ct.font(13)).lineLimit(1).frame(maxWidth: 220, alignment: .leading)
            }
        }
    }

    /// What the button at the foot of the page does with the chosen one: set it up, wake it, start it, or share it instead.
    private func startWords(_ chosen: HostSourceCard) -> String {
        if switching { return chosen.wakes ? "Wake up & share it instead" : "Share it instead" }
        switch chosen.source {
        case .setUp(let f): return f.ps5 ? "Set up this PS5" : "Set up this PS4"
        case .pair: return "Pair it"
        default: return chosen.wakes ? "Wake up & start" : "Start"
        }
    }

    /// What is about to start, Cancel and Start, as the desktop's bar at the bottom; narrow: the line above the buttons.
    private func startBar(_ summary: String, _ chosen: HostSourceCard, _ enabled: Bool, go: @escaping () -> Void) -> some View {
        let narrow = screen.width < 640
        let buttons = HStack(spacing: 14) {
            Button("Cancel", action: close).buttonStyle(PillButtonStyle(kind: "ghost"))
            Button(action: go) {
                IconLabel(text: startWords(chosen), icon: chosen.settingUp ? "link" : chosen.wakes ? "power" : "play")
            }
                .buttonStyle(PillButtonStyle(kind: "brand")).disabled(!enabled)
        }
        let line = Text(summary).font(Ct.font(14)).foregroundColor(Ct.textSoft).lineLimit(1)
        return Group {
            if narrow {
                VStack(alignment: .trailing, spacing: 10) {
                    if !screen.short { line.frame(maxWidth: .infinity, alignment: .leading) }
                    buttons
                }
            } else {
                HStack(spacing: 14) {
                    line.frame(maxWidth: .infinity, alignment: .leading)
                    buttons
                }
            }
        }
        .padding(.horizontal, pageGutter(screen)).padding(.vertical, screen.short ? 8 : 14)
    }

    // ---- starting

    /// What is chosen until one chooses: what was hosted last, else one's first console or game computer, else the first one
    /// the network shows, to be set up; This device only when there is nothing of them.
    private func firstChoice(_ cards: [HostSourceCard]) -> String {
        if playing != nil { return "playing" }
        if onlyDevice { return "device" }
        if !startAt.isEmpty { return startAt }
        if cards.contains(where: { $0.id == HostPageKeep.source }) { return HostPageKeep.source }
        return (cards.first { $0.own } ?? cards.first { $0.settingUp })?.id ?? "device"
    }

    private func load(_ cards: [HostSourceCard]) {
        guard !loaded else { return }
        loaded = true
        let s = model.settings
        chosenKey = firstChoice(cards)
        publicRoom = s.sharePublic || HostTest.publicRoom
        title = HostTest.publicRoom ? "Late night boss practice" : s.shareTitle
        lang = HostTest.publicRoom ? "en" : s.shareLang
        let first = cards.first { $0.id == chosenKey }
        gameName = (first?.running ?? "").isEmpty ? s.shareGame : first!.running
        preview = s.sharePreview
        policy = s.sharePolicy
        mode = HostPageKeep.mode
        web = s.hostWeb
        keyMouse = s.hostKeyMouse
        maySleep = s.hostMaySleep
        keepAsleep = s.hostKeepRoomAsleep
        relay = s.hostRelay == 1 && ct_relay_offered() == 0 ? 0 : s.hostRelay
        roomSize = HostPageKeep.roomSize
    }

    private func go(_ chosen: HostSourceCard, size: Int, door: Int, mode: Int) {
        let talk = chosen.source == .talk
        let device = chosen.source == .device
        let game = !talk && !device
        guard chosen.enabled else { return }
        // Registering or pairing opens over this page and comes back to it, with that console ready
        switch chosen.source {
        case .setUp(let f):
            picked = true
            model.registering = f
            return
        case .pair(let f):
            picked = true
            model.pairingComputer = f
            return
        default: break
        }
        // Switching: only the source; the room's settings stay as they are
        if switching {
            start(chosen.source, ShareChoice(policy: door, isPublic: publicRoom, room: "", preview: preview && !talk, gameComputer: chosen.kind == "pc",
                                             maxGuests: size - 1, mode: game ? mode : 0, talk: talk))
            return
        }
        let s = model.settings
        s.sharePublic = publicRoom
        s.shareTitle = title
        if game { s.shareGame = gameName }
        s.shareLang = lang
        s.sharePreview = preview
        if device { s.shareDevicePolicy = door } else { s.sharePolicy = door }
        s.hostWeb = web
        s.hostRelay = relay
        HostPageKeep.roomSize = size
        if game { HostPageKeep.mode = mode }
        if playing == nil && !onlyDevice { HostPageKeep.source = chosen.id }
        if game {
            s.hostKeyMouse = keyMouse
            s.hostMaySleep = maySleep
            s.hostKeepRoomAsleep = keepAsleep
            PlaySettings.noPicture = onTv
            PlaySettings.noSound = onTv
        }
        let id = game && gameName.trimmingCharacters(in: .whitespaces) == chosen.running.trimmingCharacters(in: .whitespaces) ? chosen.titleId : ""
        let room = hostRoomJson(console: game ? chosen.kind : "", gameComputer: chosen.kind == "pc", listed: publicRoom, title: title,
                                game: game ? gameName : "", lang: lang, titleId: id)
        start(chosen.source, ShareChoice(policy: door, isPublic: publicRoom, room: room, preview: preview && !talk, gameComputer: chosen.kind == "pc",
                                         maxGuests: size - 1, mode: game ? mode : 0, talk: talk))
    }
}

/// A drawing on its soft glow, small, as the start page's cards have them.
private struct HostArt<Art: View>: View {
    let glow: Color
    var dim = false
    @ViewBuilder var art: Art
    var body: some View {
        ZStack {
            RadialGradient(colors: [glow.opacity(0.38), glow.opacity(0)], center: .center, startRadius: 0, endRadius: 31)
            art.padding(.horizontal, 4).padding(.vertical, 6)
        }
        .frame(width: 56, height: 44)
        .opacity(dim ? 0.5 : 1)
    }
}

/**
 Share with friends from what plays already (its menu), or This device from a shortcut: the Host page
 with only that one, which starts sharing it with the page's settings.
 */
struct ShareSetupView: View {
    @EnvironmentObject var model: AppModel
    let kind: ShareKind
    let start: (ShareChoice) -> Void
    let cancel: () -> Void
    /// What one's console says it plays, and its title id (for the game's picture in the list).
    var playing = ""
    var titleId = ""

    var body: some View {
        if kind == .device {
            HostPage(onlyDevice: true, start: { _, choice in start(choice) }, close: cancel)
        } else {
            let s = model.consoleSession
            let pc = kind == .gameComputer
            HostPage(playing: HostPlaying(name: s?.name ?? (pc ? "Game computer" : "Console"),
                                          kind: pc ? "pc" : kind == .console(ps5: false) ? "ps4" : "ps5",
                                          drawing: model.playingComputer?.kind ?? "", running: playing, titleId: titleId),
                     start: { _, choice in start(choice) }, close: cancel)
        }
    }
}
