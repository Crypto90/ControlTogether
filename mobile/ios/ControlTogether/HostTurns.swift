// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// While hosting from this device, as the desktop's: who controls and who plays when one plays at a
// time (gui/src/qml/WhoPlays.qml), each their own controller on a game computer, its modes for
// friends, each guest's statistics (a line under their name, every number at a tap), the chat as
// the guests have it (ChatSource), the supporter's room link (in the panel and in Settings), and
// joining through a room link.

import CTCore
import SwiftUI
import UIKit

// MARK: - what the host's state says

/// One at a time: who plays and where the turns stand, as the host has it (the state's "control").
struct HostControl: Equatable {
    /// "pickup" Whoever picks up, "host" You decide, "turns" Taking turns.
    var policy = "pickup"
    var holder = -1
    var next = -1
    var turnMs = 0
    var leftMs = 0
    /// When the state came, for the clock between states.
    var at = Date()
    var paused = false
    var mayPass = false
    var skipAbsent = false
    var hostTakesTurns = true
    var order: [Int] = []

    init() {}

    init(_ c: [String: Any]?) {
        guard let c else { return }
        policy = c["policy"] as? String ?? "pickup"
        holder = c["holder"] as? Int ?? -1
        next = c["next"] as? Int ?? -1
        turnMs = c["turnMs"] as? Int ?? 0
        leftMs = c["leftMs"] as? Int ?? 0
        paused = c["paused"] as? Bool ?? false
        mayPass = c["mayPass"] as? Bool ?? false
        skipAbsent = c["skipAbsent"] as? Bool ?? false
        hostTakesTurns = c["hostTakesTurns"] as? Bool ?? true
        order = c["order"] as? [Int] ?? []
    }

    var policyIndex: Int { policy == "host" ? 1 : policy == "turns" ? 2 : 0 }

    /// What is left of the turn now, in ms.
    func leftNow(_ now: Date = Date()) -> Int {
        guard turnMs > 0 else { return 0 }
        if paused { return leftMs }
        return max(0, leftMs - Int(now.timeIntervalSince(at) * 1000))
    }
}

/// A game computer while it is shared: its mode (1 Game Mode, 2 Desktop Mode, 0 none), whether it switches, Steam's menus.
struct HostGc: Equatable {
    var mode = 0
    var switching = 0
    var steamMenu = false
    var guestsSwitchModes = false
}

/// One guest's connection, as the desktop's statistics of its guests (ct_host_guest_stats_json).
struct GuestStat: Identifiable, Equatable {
    var id: Int { slot }
    let slot: Int
    let name: String
    let route: Int
    let routeWord: String
    let video: Bool
    let reports: Bool
    let rtt, jitter, fps, shown, frameMs, worstMs, mbps, loss, decode: Double
    let lost, dropped, fellBehind: Int
    /// 0 unknown, 1 good, 2 so-so, 3 bad.
    let health: Int
    let line: String
    let note: String
    let frameTimes: [Double]

    static func parseAll(_ json: String) -> [GuestStat] {
        guard let data = json.data(using: .utf8), let list = try? JSONSerialization.jsonObject(with: data) as? [[String: Any]] else { return [] }
        func d(_ o: [String: Any], _ k: String) -> Double { (o[k] as? NSNumber)?.doubleValue ?? -1 }
        return list.map { o in
            GuestStat(slot: o["slot"] as? Int ?? 0, name: o["name"] as? String ?? "", route: o["route"] as? Int ?? 0,
                      routeWord: o["routeWord"] as? String ?? "", video: o["video"] as? Bool ?? false, reports: o["reports"] as? Bool ?? false,
                      rtt: d(o, "rtt"), jitter: d(o, "jitter"), fps: d(o, "fps"), shown: d(o, "shown"), frameMs: d(o, "frameMs"),
                      worstMs: d(o, "worstMs"), mbps: d(o, "mbps"), loss: d(o, "loss"), decode: d(o, "decode"),
                      lost: Int(d(o, "lost")), dropped: Int(d(o, "dropped")), fellBehind: o["fellBehind"] as? Int ?? 0,
                      health: o["health"] as? Int ?? 0, line: o["line"] as? String ?? "", note: o["note"] as? String ?? "",
                      frameTimes: (o["frameTimes"] as? [NSNumber] ?? []).map(\.doubleValue))
        }
    }
}

// MARK: - what the host chose, for the next sharing too

extension AppSettings {
    private var store: UserDefaults { UserDefaults.standard }

    /// Who plays when one plays at a time: 0 Whoever picks up, 1 You decide, 2 Taking turns.
    var turnPolicy: Int { get { store.integer(forKey: "turn_policy") } set { store.set(newValue, forKey: "turn_policy") } }
    var turnMayPass: Bool { get { store.bool(forKey: "turn_may_pass") } set { store.set(newValue, forKey: "turn_may_pass") } }
    /// Minutes a turn; 0 no clock.
    var turnMinutes: Int {
        get { store.object(forKey: "turn_minutes") == nil ? 10 : store.integer(forKey: "turn_minutes") }
        set { store.set(newValue, forKey: "turn_minutes") }
    }
    var turnHostTakes: Bool {
        get { store.object(forKey: "turn_host_takes") == nil ? true : store.bool(forKey: "turn_host_takes") }
        set { store.set(newValue, forKey: "turn_host_takes") }
    }
    var turnSkipAbsent: Bool {
        get { store.object(forKey: "turn_skip_absent") == nil ? true : store.bool(forKey: "turn_skip_absent") }
        set { store.set(newValue, forKey: "turn_skip_absent") }
    }
    /// Stream statistics: your guests too (a line for each, or a card each in Detailed), as the desktop's; on at first.
    var guestStatsOn: Bool {
        get { store.object(forKey: "stream_stats_guests") == nil ? true : store.bool(forKey: "stream_stats_guests") }
        set { store.set(newValue, forKey: "stream_stats_guests") }
    }
    /// Mode switch for guests (a SteamOS game computer).
    var guestsSwitchModes: Bool { get { store.bool(forKey: "guests_switch_modes") } set { store.set(newValue, forKey: "guests_switch_modes") } }
    /// What each guest's line shows (CT_GUEST_* bits).
    var guestItems: Int {
        get { store.object(forKey: "guest_stats_items") == nil ? Int(CT_GUEST_DEFAULT) : store.integer(forKey: "guest_stats_items") }
        set { store.set(newValue, forKey: "guest_stats_items") }
    }
    /// The supporter's room link: its name (small letters), and as its owner writes it ("" for the name itself).
    var roomLinkName: String { get { store.string(forKey: "room_link_name") ?? "" } set { store.set(newValue, forKey: "room_link_name") } }
    var roomLinkSpelling: String { get { store.string(forKey: "room_link_spelling") ?? "" } set { store.set(newValue, forKey: "room_link_spelling") } }

    /// The items of a guest's line with the desktop's words: (bit, title, explaining line).
    static let guestChoices: [(bit: Int, title: String, text: String)] = {
        let need = ct_guest_stats_items(nil, 0)
        var out = [CChar](repeating: 0, count: max(need, 2))
        _ = ct_guest_stats_items(&out, out.count)
        guard let data = String(cString: out).data(using: .utf8),
              let list = try? JSONSerialization.jsonObject(with: data) as? [[String: Any]] else { return [] }
        return list.map { (bit: $0["bit"] as? Int ?? 0, title: $0["title"] as? String ?? "", text: $0["text"] as? String ?? "") }
    }()
}

// MARK: - the supporter's room link

/// A supporter's room link (docs/supporters.md): where it leads, and whether a name is free (gui/src/supporterlinks.cpp).
enum RoomLinks {
    private static func sized(_ f: (UnsafeMutablePointer<CChar>?, Int) -> Int) -> String {
        let need = f(nil, 0)
        var out = [CChar](repeating: 0, count: max(need, 2))
        _ = f(&out, out.count)
        return String(cString: out)
    }

    /// The room link's name in a text ("" for none), as the desktop and the page read one.
    static func nameIn(_ text: String) -> String { sized { ct_room_link_name(text, $0, $1) } }
    static func url(_ name: String) -> String { sized { ct_room_link_url(name, $0, $1) } }
    static var server: String { sized { ct_room_links_server($0, $1) } }

    /// Where a room link leads now: a session's invite, or its streamer's viewer queue (docs/viewer-queue.md).
    enum Target: Equatable {
        case invite(String)
        /// The queue's id (16 hex): in line first, the room with a ticket when it is our turn.
        case queue(String)
    }

    /**
     Where a room link leads now: while its streamer's viewer queue is on, the links server answers with the queue and
     without the room's invite (as the page's resolveRoomLink and the desktop's). Throws with the desktop's words when it
     leads nowhere.
     */
    static func lookup(name: String) async throws -> Target {
        var parts = URLComponents(string: server)
        parts?.queryItems = [URLQueryItem(name: "v", value: "1"), URLQueryItem(name: "name", value: name)]
        guard let address = parts?.url else { throw Rooms.Failure("The room link could not be looked up.") }
        var request = URLRequest(url: address, timeoutInterval: 10)
        request.setValue("ControlTogether-iOS", forHTTPHeaderField: "User-Agent")
        let o: [String: Any]
        do {
            let (data, _) = try await URLSession.shared.data(for: request)
            o = (try? JSONSerialization.jsonObject(with: data) as? [String: Any]) ?? [:]
        } catch {
            throw Rooms.Failure("The room link could not be looked up. Check your connection and try again.")
        }
        guard o["ok"] as? Bool == true else {
            switch o["error"] as? String ?? "" {
            case "no such room link": throw Rooms.Failure("There is no room link \"\(name)\".")
            case "the support behind this room link has ended": throw Rooms.Failure("The room link \"\(name)\" is not in use any more.")
            default: throw Rooms.Failure("The room link could not be looked up.")
            }
        }
        if let queue = o["queue"] as? String, ViewerQueues.isId(queue) { return .queue(queue) }
        guard o["live"] as? Bool == true, let invite = o["invite"] as? String, !invite.isEmpty else {
            throw Rooms.Failure("Nobody hosts on the room link \"\(name)\" right now. Try again when they have started.")
        }
        return .invite(invite)
    }

    /// Whether the name is free for this supporter key or already its own: "free", "yours", "taken", or why not.
    static func check(name: String, key: String) async -> String {
        guard let address = URL(string: server) else { return "The room links could not be reached." }
        var request = URLRequest(url: address, timeoutInterval: 10)
        request.httpMethod = "POST"
        request.setValue("application/x-www-form-urlencoded", forHTTPHeaderField: "Content-Type")
        request.setValue("ControlTogether-iOS", forHTTPHeaderField: "User-Agent")
        var form = URLComponents()
        form.queryItems = [URLQueryItem(name: "v", value: "1"), URLQueryItem(name: "action", value: "check"),
                           URLQueryItem(name: "name", value: name), URLQueryItem(name: "key", value: key)]
        // A "+" in a key is a letter, not a space
        request.httpBody = (form.percentEncodedQuery ?? "").replacingOccurrences(of: "+", with: "%2B").data(using: .utf8)
        guard let answer = try? await URLSession.shared.data(for: request),
              let o = try? JSONSerialization.jsonObject(with: answer.0) as? [String: Any] else {
            return "The room links could not be reached. Check your connection and try again."
        }
        guard o["ok"] as? Bool == true else { return (o["error"] as? String).flatMap { $0.isEmpty ? nil : $0 } ?? "The room links did not answer." }
        return o["yours"] as? Bool == true ? "yours" : o["free"] as? Bool == true ? "free" : "taken"
    }
}

// MARK: - the chat as its view shows it: a session we joined, or one we host

protocol ChatSource: ObservableObject {
    var chatLines: [ChatLine] { get }
    var chatMarks: Marks { get }
    /// Pictures by hash: link previews' (and players').
    var chatPictures: [String: Data] { get }
    var chatPending: [PendingChat] { get }
    /// Our slot (the host's is 0), and who is here, for the names of who read it.
    var chatYou: Int { get }
    var chatPlayers: [Player] { get }
    func chatSay(_ text: String, reply: Int, previews: Bool)
    func chatReact(_ seq: Int, _ emoji: String, _ on: Bool)
    func chatDelete(_ seq: Int)
    func chatRead(_ seq: Int)
    /// Why we may not write in the chat now (the field closed, saying it), "" while we may.
    var chatClosed: String { get }
}

extension ChatSource {
    var chatClosed: String { "" }
}

extension Session: ChatSource {
    var chatLines: [ChatLine] { chat }
    var chatMarks: Marks { marks }
    var chatPictures: [String: Data] { blobs }
    var chatPending: [PendingChat] { pending }
    var chatYou: Int { room?.you ?? -1 }
    var chatPlayers: [Player] { room?.players ?? [] }
    /// The host does not let us write (a streamer's viewer queue, or its player menu's Chat off for them).
    var chatClosed: String { room?.rights.chat == false ? "The host has turned the chat off for you" : "" }
    func chatSay(_ text: String, reply: Int, previews: Bool) { say(text, reply: reply, previews: previews) }
    func chatReact(_ seq: Int, _ emoji: String, _ on: Bool) { react(seq, emoji, on) }
    func chatDelete(_ seq: Int) { deleteMessage(seq) }
    func chatRead(_ seq: Int) { read(seq) }
}

extension HostShare: ChatSource {
    var chatLines: [ChatLine] { chat }
    var chatMarks: Marks { marks }
    var chatPictures: [String: Data] { pictures }
    var chatPending: [PendingChat] { pendingChat }
    var chatYou: Int { 0 }
    var chatPlayers: [Player] { players }
    func chatSay(_ text: String, reply: Int, previews: Bool) { say(text, reply: reply, previews: previews) }
    func chatReact(_ seq: Int, _ emoji: String, _ on: Bool) { react(seq, emoji, on) }
    func chatDelete(_ seq: Int) { deleteMessage(seq) }
    func chatRead(_ seq: Int) { read(seq) }
}

// MARK: - the sharing panel's parts

/// A smaller button, for choices within the panel.
private struct Choice: ButtonStyle {
    var primary = true
    @Environment(\.isEnabled) private var enabled
    func makeBody(configuration: Configuration) -> some View {
        configuration.label
            .font(Ct.font(14, .bold))
            .foregroundColor(enabled ? .white : Ct.textDim)
            .padding(.horizontal, 13)
            .padding(.vertical, 7)
            .background(Capsule().fill(primary && enabled ? AnyShapeStyle(Ct.buttonGradient) : AnyShapeStyle(Ct.cardHigh)))
            .overlay(Capsule().stroke(primary && enabled ? Color.clear : Ct.lineStrong, lineWidth: 1))
            .opacity(configuration.isPressed ? 0.8 : 1)
    }
}

/// An option: its icon, a clear title, the line that explains it, its switch (the desktop's C.ToggleRow).
private struct ToggleRow: View {
    var icon = ""
    let title: String
    let text: String
    let on: Bool
    let set: (Bool) -> Void
    var body: some View {
        HStack(alignment: .top, spacing: 12) {
            if !icon.isEmpty {
                Image(systemName: icon).font(.system(size: 15, weight: .semibold)).foregroundColor(Ct.headingSoft).frame(width: 22).padding(.top, 2)
            }
            VStack(alignment: .leading, spacing: 2) {
                Text(title).font(Ct.font(15, .semibold)).foregroundColor(Ct.text)
                Text(text).font(Ct.font(12)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true)
            }
            Spacer(minLength: 8)
            Toggle("", isOn: Binding(get: { on }, set: set)).labelsHidden().tint(Ct.buttonFrom)
        }
        .padding(.vertical, 4)
    }
}

private func label(_ text: String) -> some View {
    Text(text.uppercased()).font(Ct.font(11, .bold)).foregroundColor(Ct.headingSoft).padding(.top, 8)
}

private func hint(_ text: String) -> some View {
    Text(text).font(Ct.font(12)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true)
}

/// A clock as the desktop's: 4:05, or 1:02:03.
private func clock(_ ms: Int) -> String {
    let total = (ms + 999) / 1000
    let h = total / 3600, m = (total % 3600) / 60, s = total % 60
    return h > 0 ? String(format: "%d:%02d:%02d", h, m, s) : String(format: "%d:%02d", m, s)
}

/**
 * Who controls, as the desktop's room panel (PlayTogetherBar.qml) with its Who plays when one plays at
 * a time (WhoPlays.qml): Together, One at a time, Only me, and Each their own where the source takes
 * several controllers (a game computer); whoever picks up, the host deciding or taking turns; each
 * friend's player; PS and Share for guests; a game computer's modes for friends.
 */
struct HowEverybodyPlays: View {
    @ObservedObject var host: HostShare

    var body: some View {
        VStack(alignment: .leading, spacing: 10) {
            PanelLabel(text: "Who controls").padding(.top, 4)
            if host.device {
                PanelHint(text: "Your friends watch: on a phone, nobody can press in another app.")
            } else {
                SmSegmented(labels: modes.map(\.2), selected: modes.firstIndex { $0.1 == host.mode } ?? 0, id: "host.mode") { host.setMode(modes[$0].0) }
                PanelHint(text: host.mode == "turns" ? "One player at a time, the others rest."
                          : host.mode == "host" ? "Your friends watch."
                          : host.mode == "each" ? "Every player is a player of their own: you 1, your friends 2, 3 and 4."
                          : "Everybody's buttons count at the same time.")
                if host.mode == "turns" { WhoPlaysView(host: host) }
                if host.mode == "each" { eachTheirOwn }
                PanelSwitch(title: "PS and Share for guests", text: "Off: only you open the console's menu or capture", on: host.systemButtons,
                            icon: "lock", id: "host.system") { host.setSystemButtons($0) }
                if let gc = host.gc, gc.mode > 0 {
                    PanelSwitch(title: "Mode switch for guests",
                                text: "Off: only you switch \(host.sourceName.isEmpty ? "the game computer" : host.sourceName) between Game Mode and Desktop Mode, and only you use Steam's own menus there",
                                on: gc.guestsSwitchModes, id: "host.gcmodes") { host.setGuestsSwitchModes($0) }
                }
            }
        }
    }

    private var modes: [(Int32, String, String)] {
        var list: [(Int32, String, String)] = [(0, "together", "Together"), (1, "turns", "One at a time"), (2, "host", "Only me")]
        if host.eachOwn { list.append((3, "each", "Each their own")) }
        return list
    }

    /**
     * Each their own controller: you are player 1, every friend a player of their own (2 to 4), as the
     * desktop's player menu gives them (Player 2, Player 3, Player 4: whoever was it gets their old number).
     */
    @ViewBuilder private var eachTheirOwn: some View {
        ForEach(host.players.filter { !$0.host }) { p in
            let number = host.playerNumbers[p.slot] ?? 0
            VStack(alignment: .leading, spacing: 4) {
                Text(p.name + (number > 0 ? " · P\(number)" : "")).font(Ct.font(14, .bold)).foregroundColor(Ct.text).lineLimit(1)
                SmSegmented(labels: ["Player 2", "Player 3", "Player 4"], selected: [2, 3, 4].firstIndex(of: number) ?? -1, height: 36,
                            id: "host.each.\(p.slot)") { host.setPlayerNumber(p.slot, $0 + 2) }
            }
        }
    }
}

/// One at a time, for the host: who plays, and the turns with their clock, order and choices.
private struct WhoPlaysView: View {
    @ObservedObject var host: HostShare
    @State private var now = Date()
    private let tick = Timer.publish(every: 0.25, on: .main, in: .common).autoconnect()

    private func nameOf(_ slot: Int) -> String {
        if slot == 0 { return "You" }
        let n = host.players.first { $0.slot == slot }?.name ?? ""
        return n.isEmpty ? "Player \(slot + 1)" : n
    }

    private func possessive(_ slot: Int) -> String { slot == 0 ? "Your turn" : "\(nameOf(slot))'s turn" }

    var body: some View {
        let c = host.control
        VStack(alignment: .leading, spacing: 10) {
            PanelLabel(text: "Who plays").padding(.top, 4)
            SmSegmented(labels: ["Whoever picks up", "You decide", "Taking turns"], selected: c.policyIndex, id: "host.policy.turns") { host.setTurnPolicy($0) }
            PanelHint(text: ["Whoever moves takes over; the others rest.", "Only the player you pick plays. Pick somebody below, yourself too.",
                             "Everybody plays in turn, on a clock or until they pass it on."][c.policyIndex])
            if c.policyIndex == 1 {
                // Everybody who may play, the one who plays lit
                Flow(spacing: 6) {
                    ForEach(host.playable, id: \.self) { slot in
                        PanelPill(text: nameOf(slot), icon: c.holder == slot ? "gamepad" : nil, id: "host.give.\(slot)") { host.giveControl(slot) }
                    }
                }
                PanelSwitch(title: "They may pass it on", text: "The player can hand the controller to somebody else, or back to you",
                            on: c.mayPass, id: "host.maypass") { host.setMayPass($0) }
            }
            if c.policyIndex == 2 { turns(c) }
        }
        .onReceive(tick) { if host.control.turnMs > 0 && !host.control.paused { now = $0 } }
    }

    @ViewBuilder private func turns(_ c: HostControl) -> some View {
        let left = c.leftNow(now)
        VStack(alignment: .leading, spacing: 6) {
            HStack {
                Text(c.holder >= 0 ? possessive(c.holder) : "").font(Ct.font(17, .heavy)).foregroundColor(Ct.text).lineLimit(1)
                Spacer(minLength: 8)
                Text(c.turnMs > 0 ? clock(left) : "No clock").font(.system(size: 22, weight: .heavy, design: .monospaced))
                    .foregroundColor(c.paused ? Ct.wait : c.turnMs > 0 && left <= 30000 ? Ct.bad : Ct.focus)
            }
            Text(c.paused ? "Paused: the clock stands still." : c.next >= 0 ? "Next: \(nameOf(c.next))" : "Nobody else can play right now.")
                .font(Ct.font(12)).foregroundColor(Ct.textSoft)
            Flow(spacing: 8) {
                if c.turnMs > 0 {
                    PanelPill(text: c.paused ? "Go on" : "Pause", icon: c.paused ? "play" : "pause", id: "host.pause") { host.pauseTurns(!c.paused) }
                }
                if c.next >= 0 { PanelPill(text: "Next player", icon: "skip", id: "host.next") { host.nextTurn() } }
                if c.turnMs > 0 { PanelPill(text: "5 minutes", icon: "plus", id: "host.extend") { host.extendTurn(5) } }
            }
            .padding(.top, 4)
        }
        .padding(14)
        .background(RoundedRectangle(cornerRadius: 14).fill(Ct.buttonFrom.opacity(0.10)))
        .overlay(RoundedRectangle(cornerRadius: 14).stroke(Ct.buttonFrom.opacity(0.45), lineWidth: 1))
        PanelLabel(text: "Turn length").padding(.top, 4)
        let minutes = (c.turnMs + 30000) / 60000
        let lengths = [5, 10, 15, 30, 0]
        SmSegmented(labels: lengths.map { $0 == 0 ? "No clock" : "\($0) min" }, selected: lengths.firstIndex(of: minutes) ?? 0, id: "host.length") {
            host.setTurnMinutes(lengths[$0])
        }
        PanelHint(text: c.turnMs > 0 ? "Everybody sees the clock. The next player hears 30 seconds before."
                  : "A turn lasts until the player passes it on, or you go to the next one.")
        PanelLabel(text: "Order").padding(.top, 4)
        ForEach(Array(c.order.enumerated()), id: \.element) { i, slot in
            HStack(spacing: 6) {
                Text("\(i + 1).").font(Ct.font(14, .bold)).foregroundColor(Ct.textDim).frame(width: 24, alignment: .leading)
                Text(nameOf(slot)).font(Ct.font(14, c.holder == slot ? .heavy : .bold)).foregroundColor(c.holder == slot ? Ct.focus : Ct.text).lineLimit(1)
                Spacer(minLength: 4)
                SquareButton(icon: "chevron-down", label: "Earlier", enabled: i > 0, size: 36, flip: true, id: "host.earlier.\(slot)") {
                    host.moveInTurns(slot, -1)
                }
                SquareButton(icon: "chevron-down", label: "Later", enabled: i < c.order.count - 1, size: 36, id: "host.later.\(slot)") {
                    host.moveInTurns(slot, 1)
                }
                PanelPill(text: "Now", height: 36, id: "host.now.\(slot)") { if c.holder != slot { host.giveControl(slot) } }
                    .accessibilityLabel("\(possessive(slot)) now")
            }
        }
        PanelSwitch(title: "You take turns too", text: "Off: only your friends take turns, you watch", on: c.hostTakesTurns, id: "host.takes") {
            host.setHostTakesTurns($0)
        }
        PanelSwitch(title: "Skip who is away", text: "A turn passes on if its player presses nothing for a minute", on: c.skipAbsent, id: "host.skip") {
            host.setSkipAbsent($0)
        }
    }
}

// MARK: - each guest's statistics

/// The dot by a guest's name: green, amber or red; grey while nothing is known.
func healthColour(_ health: Int) -> Color {
    switch health {
    case 1: return Ct.good
    case 2: return Ct.wait
    case 3: return Ct.bad
    default: return Ct.textDim
    }
}

/// A guest's line, as the desktop's: a dot for how they do, then what Settings chooses; a tap shows every number.
struct GuestStatsLine: View {
    let stat: GuestStat?
    let tap: () -> Void
    var body: some View {
        if let s = stat {
            Button(action: tap) {
                HStack(spacing: 6) {
                    Circle().fill(healthColour(s.health)).frame(width: 8, height: 8)
                    Text(s.line).font(Ct.font(12)).foregroundColor(Ct.textSoft).lineLimit(1)
                }
            }
            .buttonStyle(.plain)
        }
    }
}

/// Every number of a guest, with its frame times, as the desktop's card of a guest (Detailed).
struct GuestStatsCard: View {
    let stat: GuestStat
    let close: () -> Void

    private func ms(_ v: Double) -> String { v < 0 ? "–" : (v < 9.95 ? String(format: "%.1f", v) : String(Int(v.rounded()))) + " ms" }
    private func fps(_ v: Double) -> String { v < 0 ? "–" : "\(Int(v.rounded())) fps" }
    private func tone(_ v: Double, _ wait: Double, _ bad: Double) -> Color { v < 0 ? Ct.text : v < wait ? Ct.good : v < bad ? Ct.wait : Ct.bad }

    var body: some View {
        let ratio = stat.frameMs > 0 && stat.worstMs >= 0 ? stat.worstMs / stat.frameMs : -1
        let browser = stat.route == 2 || stat.route == 3
        let cells: [(String, String, Color)] = [
            ("Round trip", ms(stat.rtt), tone(stat.rtt, 80, 150)), ("Jitter", ms(stat.jitter), tone(stat.jitter, 5, 12)),
            ("Frames in", fps(stat.fps), Ct.text), ("Shown", fps(stat.shown), Ct.text),
            ("Frame time", ms(stat.frameMs), Ct.text), ("Worst", ms(stat.worstMs), tone(ratio, 4, 8)),
            ("Bit rate", stat.mbps < 0 ? "–" : String(format: "%.1f Mbps", stat.mbps), Ct.text),
            ("Loss", stat.loss < 0 ? "–" : String(format: "%.1f%%", stat.loss), tone(stat.loss, 1, 3)),
            ("Lost", stat.lost < 0 ? "–" : "\(stat.lost)", stat.lost > 0 ? Ct.wait : Ct.text),
            ("Dropped", stat.dropped < 0 ? "–" : "\(stat.dropped)", stat.dropped > 0 ? Ct.wait : Ct.text),
            ("Decode", ms(stat.decode), Ct.text), ("Fell behind", browser ? "\(stat.fellBehind)" : "–", stat.fellBehind > 0 ? Ct.wait : Ct.text),
        ]
        ScrollView {
            VStack(alignment: .leading, spacing: 10) {
                HStack(spacing: 8) {
                    Circle().fill(healthColour(stat.health)).frame(width: 10, height: 10)
                    Text(stat.name).font(Ct.font(18, .bold)).foregroundColor(Ct.text).lineLimit(1)
                    Spacer()
                    Text(stat.routeWord).font(Ct.font(13)).foregroundColor(Ct.textDim)
                }
                LazyVGrid(columns: [GridItem(.flexible(), spacing: 14), GridItem(.flexible())], spacing: 8) {
                    ForEach(cells, id: \.0) { cell in
                        HStack {
                            Text(cell.0).font(Ct.font(12)).foregroundColor(Ct.textDim)
                            Spacer(minLength: 4)
                            Text(cell.1).font(Ct.font(14, .semibold)).foregroundColor(cell.2)
                        }
                    }
                }
                if !stat.note.isEmpty { hint(stat.note) }
                // Its frame times of the last seconds: a bar each, the usual one a quarter of the box high
                if stat.video && stat.reports && !stat.frameTimes.isEmpty {
                    let usual = stat.frameMs > 0 ? stat.frameMs : max(1, stat.frameTimes.reduce(0, +) / Double(stat.frameTimes.count))
                    let top = max(usual * 4, stat.frameTimes.max() ?? 0)
                    GeometryReader { geo in
                        let w = geo.size.width / CGFloat(stat.frameTimes.count)
                        HStack(alignment: .bottom, spacing: 0) {
                            ForEach(Array(stat.frameTimes.enumerated()), id: \.offset) { _, t in
                                Rectangle().fill(t >= usual * 4 ? Ct.bad : t >= usual * 1.5 ? Ct.wait : Ct.focus)
                                    .frame(width: max(1, w * 0.7), height: geo.size.height * CGFloat(min(1, t / top)))
                                    .frame(width: w, alignment: .center)
                            }
                        }
                        .frame(maxHeight: .infinity, alignment: .bottom)
                    }
                    .frame(height: 64)
                    .background(RoundedRectangle(cornerRadius: 8).fill(Ct.field))
                }
                Button("Close") { close() }.buttonStyle(CtButtonStyle()).padding(.top, 6)
            }
            .padding(20)
        }
        .background(Ct.card.ignoresSafeArea())
    }
}

// MARK: - the room link in the panel

/**
 * Supporters: one's room link, which leads to this session while it runs, as the desktop's panel has
 * it under the room code: a heart, the link, Room link to copy it (why it does not lead here comes as
 * a notice, as on the desktop).
 */
struct RoomLinkInPanel: View {
    @ObservedObject var host: HostShare
    @State private var copied = false
    var body: some View {
        if !host.roomLink.isEmpty {
            HStack(spacing: 8) {
                Text("♥").font(.system(size: 13)).foregroundColor(Color(hex: 0xFF8A87))
                Text(host.roomLink.replacingOccurrences(of: "https://", with: "")).font(Ct.font(12)).foregroundColor(Ct.textSoft)
                    .lineLimit(1).truncationMode(.middle)
                Spacer(minLength: 8)
                Button {
                    UIPasteboard.general.string = host.roomLink
                    copied = true
                    DispatchQueue.main.asyncAfter(deadline: .now() + 1.5) { copied = false }
                } label: { Label(copied ? "Copied" : "Room link", systemImage: copied ? "checkmark" : "link") }
                    .buttonStyle(Choice(primary: false))
                    .accessibilityLabel("Copy your room link")
            }
            .padding(.top, 4)
        }
    }
}

// MARK: - Settings

/// A group of Settings, as SettingsView draws them.
private struct SettingsGroup<Content: View>: View {
    let title: String
    /// The desktop's group note, beside the title ("With a supporter key").
    var note = ""
    @ViewBuilder var content: Content
    var body: some View {
        VStack(alignment: .leading, spacing: 0) {
            HStack {
                Text(title.uppercased()).font(Ct.font(12, .bold)).foregroundColor(Ct.heading)
                Spacer()
                if !note.isEmpty { Text(note).font(Ct.font(12)).foregroundColor(Ct.textDim) }
            }
            .padding(.top, 8).padding(.bottom, 10)
            CtCard { content }
        }
    }
}

/**
 * Settings › Stream statistics, for the host, as the desktop's: Your guests too (while statistics show),
 * and in Compact what each guest's line shows.
 */
struct GuestStatsOptions: View {
    let settings: AppSettings
    let level: Int
    @State private var guests = true
    @State private var items = Int(CT_GUEST_DEFAULT)

    var body: some View {
        VStack(alignment: .leading, spacing: 0) {
            if level > 0 {
                ToggleRow(title: "Your guests too", text: "While you host: a line for each guest, or in Detailed a card with every number and their frame times.",
                          on: guests) { on in
                    guests = on
                    settings.guestStatsOn = on
                }
                .padding(.vertical, 2)
            }
            if level == 1 && guests {
                Text("Each guest's line").font(Ct.font(15, .semibold)).foregroundColor(Ct.text).padding(.top, 6)
                Text("What it shows after the guest's name. A dot in front says how they do: green, amber or red.")
                    .font(Ct.font(12)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true).padding(.bottom, 4)
                ForEach(AppSettings.guestChoices, id: \.bit) { item in
                    ToggleRow(title: item.title, text: item.text, on: items & item.bit != 0) { on in
                        items = on ? (items | item.bit) : (items & ~item.bit)
                        settings.guestItems = items
                    }
                    .padding(.leading, 12)
                }
            }
        }
        .onAppear {
            guests = settings.guestStatsOn
            items = settings.guestItems
        }
    }
}

/**
 * Each guest over the game, under one's own statistics, as the desktop's Compact: a line each (a dot,
 * the name, what Settings chooses).
 */
struct GuestStatsOverlay: View {
    @ObservedObject var host: HostShare
    let settings: AppSettings
    @State private var stats: [GuestStat] = []
    private let tick = Timer.publish(every: 1, on: .main, in: .common).autoconnect()

    var body: some View {
        VStack(alignment: .leading, spacing: 4) {
            if settings.guestStatsOn {
                ForEach(stats) { s in
                    HStack(spacing: 6) {
                        Circle().fill(healthColour(s.health)).frame(width: 8, height: 8)
                        Text(s.name + " · " + s.line).font(.system(size: 12, weight: .medium)).foregroundColor(.white).lineLimit(1)
                    }
                    .padding(.horizontal, 8).padding(.vertical, 4)
                    .background(RoundedRectangle(cornerRadius: 8).fill(Color.black.opacity(0.55)))
                }
            }
        }
        .onAppear { stats = host.guestStats() }
        .onReceive(tick) { _ in stats = host.guestStats() }
    }
}

/**
 * Settings › Your room link, as the desktop's Settings › Supporter: a name of one's own for a link
 * that always leads to the session one hosts (play.controltogether.com/r/name).
 */
struct RoomLinkSettings: View {
    let settings: AppSettings
    @State private var typed = ""
    @State private var saved = ""
    /// "", "free", "yours", "taken", "busy", or what went wrong.
    @State private var state = ""
    @State private var copied = false

    private var valid: Bool { !settings.validSupporterKey.isEmpty }

    var body: some View {
        SettingsGroup(title: "Your room link", note: valid ? "" : "With a supporter key") {
            VStack(alignment: .leading, spacing: 2) {
                Text("Name").font(Ct.font(15, .semibold)).foregroundColor(Ct.text)
                Text(explanation).font(Ct.font(12)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true)
                // As the desktop's field: checked when its editing finishes (taken back when empty)
                TextField("", text: $typed, prompt: Text("YourName").foregroundColor(Ct.textDim))
                    .font(Ct.font(15)).foregroundColor(Ct.text).textInputAutocapitalization(.never).autocorrectionDisabled()
                    .submitLabel(.done)
                    .onSubmit { if state != "busy" { use() } }
                    .padding(.horizontal, 12).padding(.vertical, 10)
                    .background(RoundedRectangle(cornerRadius: 10).fill(Ct.field))
                    .overlay(RoundedRectangle(cornerRadius: 10).stroke(Ct.lineStrong, lineWidth: 1))
                    .onChange(of: typed) { v in
                        let clean = String(v.filter { $0.isASCII && ($0.isLetter || $0.isNumber || $0 == "-") }.prefix(24))
                        if clean != v { typed = clean }
                        state = ""
                    }
                    .disabled(!valid)
                    .padding(.top, 8)
            }
            .opacity(valid ? 1 : 0.6)
            if !saved.isEmpty {
                let link = RoomLinks.url(saved)
                HStack(alignment: .top, spacing: 12) {
                    VStack(alignment: .leading, spacing: 2) {
                        Text(link).font(Ct.font(14, .semibold)).foregroundColor(Ct.text).lineLimit(1)
                        Text("Leads to the session you host right now; while you host none, it says so.").font(Ct.font(12)).foregroundColor(Ct.textDim)
                            .fixedSize(horizontal: false, vertical: true)
                    }
                    Spacer(minLength: 8)
                    Button {
                        UIPasteboard.general.string = link
                        copied = true
                        DispatchQueue.main.asyncAfter(deadline: .now() + 1.5) { copied = false }
                    } label: { Label(copied ? "Copied" : "Copy", systemImage: copied ? "checkmark" : "doc.on.doc") }
                        .buttonStyle(Choice(primary: false))
                }
                .padding(.top, 12)
            }
        }
        .onAppear {
            saved = settings.roomLinkName
            typed = settings.roomLinkSpelling.isEmpty ? settings.roomLinkName : settings.roomLinkSpelling
        }
    }

    private var explanation: String {
        switch state {
        case "free": return "Yours now. Your app keeps it pointing at the session you host."
        case "yours": return "Already yours."
        case "taken": return "Somebody else has this name. Try another one."
        case "", "busy":
            return "3 to 24 of a–z, 0–9 and -, with capitals as you like them in your room's previews; the link itself is in small letters. Whoever has the link can join like with an invite; with Ask to join you let each one in."
        default: return state
        }
    }

    private func use() {
        let t = typed.trimmingCharacters(in: .whitespaces)
        let name = t.lowercased()
        if t.isEmpty {
            settings.roomLinkName = ""
            settings.roomLinkSpelling = ""
            saved = ""
            state = ""
            return
        }
        guard RoomLinks.nameIn("r/" + name) == name else {
            state = "3 to 24 of a–z, A–Z, 0–9 and -, starting and ending with a letter or digit."
            return
        }
        state = "busy"
        let key = settings.validSupporterKey
        Task { @MainActor in
            let answer = await RoomLinks.check(name: name, key: key)
            state = answer
            if answer == "free" || answer == "yours" {
                settings.roomLinkName = name
                settings.roomLinkSpelling = t != name ? t : ""
                saved = name
            }
        }
    }
}
