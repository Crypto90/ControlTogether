// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The Join page's parts (JoinPage.swift), as the desktop's (gui/src/qml/JoinDialog.qml) and the
// Android app's (ui/PublicRooms.kt): finding a room (search, language, console, the order, hiding full
// rooms and rooms that ask, only rooms on Twitch), the list of public rooms with each room's picture
// of the game now (or its cover), who plays, how they play and who gets in, Join and Watch on Twitch;
// and Recent sessions, whether each host shares now ("Open now", a quiet look at the meeting point),
// Join, and Remove from this list.

import CTCore
import SwiftUI
import UIKit

extension Recent {
    /// Remove from this list.
    static func forget(_ invite: String) -> [Recent] {
        let list = load().filter { $0.invite != invite }
        UserDefaults.standard.set(try? JSONEncoder().encode(list), forKey: "recent")
        return list
    }
}

/// The languages a room can say it speaks (web/js/rooms.js, gui/src/coplayrooms.cpp): code, its own name.
let roomLanguages: [(String, String)] = [
    ("en", "English"), ("de", "Deutsch"), ("fr", "Français"), ("es", "Español"), ("it", "Italiano"),
    ("pt", "Português"), ("nl", "Nederlands"), ("pl", "Polski"), ("tr", "Türkçe"), ("ru", "Русский"),
    ("uk", "Українська"), ("cs", "Čeština"), ("sv", "Svenska"), ("da", "Dansk"), ("no", "Norsk"),
    ("fi", "Suomi"), ("hu", "Magyar"), ("ro", "Română"), ("el", "Ελληνικά"), ("ar", "العربية"),
    ("hi", "हिन्दी"), ("ja", "日本語"), ("ko", "한국어"), ("zh", "中文"),
]

/// A picture from the list or Sony's image server, once it has come (`ready`: it shows).
struct NetImage: View {
    let url: String
    var ready: ((Bool) -> Void)?
    @State private var image: UIImage?
    var body: some View {
        Group {
            if let image { Image(uiImage: image).resizable().scaledToFill() } else { Color.clear }
        }
        .task(id: url) {
            image = url.isEmpty ? nil : await Rooms.picture(url)
            ready?(image != nil)
        }
    }
}

func consoleName(_ kind: String) -> String {
    ["ps5": "PS5", "ps4": "PS4", "pc": "PC", "xbox": "Xbox"][kind] ?? ""
}

func languageName(_ code: String) -> String {
    roomLanguages.first { $0.0 == code }?.1 ?? code.uppercased()
}

/// How a room is played and how one gets in, in the words of the room list.
func controlWords(_ control: String) -> String {
    control == "turns" ? "One at a time" : control == "host" ? "Only me" : control == "each" ? "Each their own" : "Together"
}

func doorWords(_ policy: String) -> String {
    policy == "ask" ? "Ask to join" : policy == "watch" ? "Join as viewers" : "Join and play"
}

/// Joining one now: its invite, whether the host was found and it waits to be let in.
struct JoinWait: Equatable {
    let invite: String
    let waiting: Bool
    var still = false
    /// Until the host has answered; still: somebody else did, with its invite.
    var looking: String { still ? "Still looking for your host…" : "Looking for the host…" }
}

/// What the list shows: every filter and the order, as the desktop's Join page.
final class RoomFilters: ObservableObject {
    @Published var search = ""
    @Published var language = ""
    @Published var system = ""
    /// 0 most players, 1 most free places, 2 newest, 3 open longest
    @Published var sort = 0
    @Published var hideFull = false
    @Published var openOnly = false
    @Published var twitchOnly = false

    /// How many filters are on besides the search: for "Filters" where they fold away.
    var on: Int { [!language.isEmpty, !system.isEmpty, hideFull, openOnly, twitchOnly].filter { $0 }.count }

    func clear() {
        search = ""; language = ""; system = ""; hideFull = false; openOnly = false; twitchOnly = false
    }

    func shown(_ all: [PublicRoom]) -> [PublicRoom] {
        let words = search.lowercased().split(whereSeparator: { $0.isWhitespace }).map(String.init)
        let list = all.filter { r in
            if !language.isEmpty && !r.lang.isEmpty && r.lang != language { return false }
            if !system.isEmpty && r.console != system { return false }
            if hideFull && r.full { return false }
            if openOnly && r.policy == "ask" { return false }
            if twitchOnly && r.twitch.isEmpty { return false }
            let text = [r.title, r.game, r.host, languageName(r.lang), consoleName(r.console)].joined(separator: " ").lowercased()
            return words.allSatisfy { text.contains($0) }
        }
        let by: (PublicRoom, PublicRoom) -> Bool = {
            switch sort {
            case 1: return { ($0.max - $0.players) > ($1.max - $1.players) }
            case 2: return { $0.since > $1.since }
            case 3: return { $0.since < $1.since }
            default: return { $0.players > $1.players }
            }
        }()
        // Full rooms last, whatever the order; before them, and among them, supporters' rooms first
        return list.sorted { a, b in
            if a.full != b.full { return !a.full }
            if a.supporter != b.supporter { return a.supporter }
            return by(a, b)
        }
    }
}

/// The list of public rooms from the settings (one's own, or off), read again as often as the list asks while the page is seen.
final class RoomsList: ObservableObject {
    @Published var all: [PublicRoom]?
    @Published var error = ""
    @Published var off = false
    @Published var loading = false
    @Published var updatedAt: Date?
    @Published var now = Date()
    @Published var refreshes = 0

    @MainActor
    func load() async {
        if JoinTest.rooms {
            off = false; all = JoinTest.demoRooms(); error = ""; updatedAt = Date()
            return
        }
        guard let base = AppOptions.roomsUrl else {
            off = false; all = []; error = "The address of the public rooms is not valid."
            return
        }
        if base.isEmpty { off = true; all = []; error = ""; return }
        off = false
        loading = true
        do {
            all = try await Rooms.list(base: base)
            error = ""
            updatedAt = Date()
        } catch {
            self.error = "The list of public rooms could not be read: \(error.localizedDescription)"
        }
        loading = false
    }
}

/// Find a room, as the desktop's: the search, the language and console, the order, three switches. `folded`: all but the search behind Filters.
struct FindRoomCard: View {
    @ObservedObject var filters: RoomFilters
    let folded: Bool
    var searchFocus: FocusState<Bool>.Binding?
    @State private var open = false

    var body: some View {
        PageCard {
            HStack {
                SectionLabel(text: "Find a room")
                Spacer(minLength: 8)
                if folded {
                    Button { open.toggle() } label: {
                        IconLabel(text: open ? "Fewer filters" : filters.on > 0 ? "Filters · \(filters.on) on" : "Filters", icon: "sliders")
                    }
                    .buttonStyle(PillButtonStyle(kind: "ghost", small: true))
                }
            }
            PageField(placeholder: "Title, game or host", text: $filters.search, icon: "search", submit: .search, focus: searchFocus)
                .padding(.top, 12)
            if !folded || open {
                FieldLabel(text: "Language").padding(.top, 12)
                ChoiceField(label: "Language", items: [("", "All languages")] + roomLanguages, chosen: filters.language) { filters.language = $0 }
                FieldLabel(text: "Console").padding(.top, 12)
                ChoiceField(label: "Console", items: [("", "All consoles"), ("ps5", "PS5"), ("ps4", "PS4"), ("pc", "PC"), ("xbox", "Xbox")],
                            chosen: filters.system) { filters.system = $0 }
                FieldLabel(text: "Order").padding(.top, 12)
                ForEach(Array(["Most players", "Most free places", "Newest", "Open longest"].enumerated()), id: \.offset) { i, s in
                    RadioRow(text: s, chosen: filters.sort == i) { filters.sort = i }
                }
                Rectangle().fill(pageLine).frame(height: 1).padding(.vertical, 10)
                CheckRow(text: "Hide full rooms", on: $filters.hideFull)
                CheckRow(text: "Hide rooms that ask to join", on: $filters.openOnly)
                CheckRow(text: "Only rooms streaming on Twitch", on: $filters.twitchOnly)
            }
        }
    }
}

/// Public rooms, as the desktop's: their number, Refresh, what they are, the rooms; why none shows; "N rooms hidden by your filters · show all".
struct PublicRoomsList: View {
    @ObservedObject var list: RoomsList
    @ObservedObject var filters: RoomFilters
    let joining: JoinWait?
    let join: (PublicRoom) -> Void
    let cancel: () -> Void

    var body: some View {
        let rooms = list.all ?? []
        let shown = filters.shown(rooms)
        VStack(alignment: .leading, spacing: 10) {
            HStack(spacing: 0) {
                PageHeading(text: "Public rooms")
                if !rooms.isEmpty {
                    Text(shown.count == rooms.count ? (rooms.count == 1 ? "1 room" : "\(rooms.count) rooms") : "\(shown.count) of \(rooms.count)")
                        .font(Ct.font(13, .semibold)).foregroundColor(Ct.textSoft).padding(.leading, 14)
                }
                Spacer(minLength: 8)
                if let at = list.updatedAt, !list.off {
                    let minutes = Int(list.now.timeIntervalSince(at) / 60)
                    Text(list.loading ? "Loading…" : minutes < 1 ? "Updated just now" : "Updated \(minutes) min ago")
                        .font(Ct.font(12)).foregroundColor(Ct.textDim).padding(.trailing, 10).lineLimit(1)
                }
                CtIconButton(icon: "refresh", label: "Refresh", size: 40) { if !list.loading && !list.off { list.refreshes += 1 } }
            }
            Text("Sessions their hosts want to be found. Join one like with an invite: you connect to the host directly. Some rooms ask to join first; in others you join as a viewer or join and play.")
                .font(Ct.font(13)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true)
            if list.off {
                why("Public rooms are switched off in Settings › Network & invites.")
            } else if list.all == nil && list.loading {
                ProgressView().tint(Ct.focus).frame(maxWidth: .infinity).padding(24)
            } else if !list.error.isEmpty {
                why(list.error)
            } else if rooms.isEmpty {
                why("No public rooms right now. Host one yourself: choose Public on the Host page.")
            } else if shown.isEmpty {
                why("No room matches. Try other words, another language, or show all rooms.")
            }
            ForEach(shown) { room in
                RoomCard(room: room, now: list.now, joining: joining, join: { join(room) }, cancel: cancel)
            }
            if !rooms.isEmpty && rooms.count > shown.count {
                let hidden = rooms.count - shown.count
                Button(hidden == 1 ? "1 room hidden by your filters · show all" : "\(hidden) rooms hidden by your filters · show all") { filters.clear() }
                    .buttonStyle(PillButtonStyle(kind: "ghost", small: true))
                    .frame(maxWidth: .infinity)
            }
        }
        .task(id: list.refreshes) {
            while !Task.isCancelled {
                await list.load()
                list.now = Date()
                try? await Task.sleep(nanoseconds: UInt64(Rooms.pollSeconds * 1_000_000_000))
            }
        }
    }

    private func why(_ text: String) -> some View {
        Text(text).font(Ct.font(14)).foregroundColor(Ct.textSoft).fixedSize(horizontal: false, vertical: true).padding(.vertical, 8)
    }
}

/**
 A public room, as the desktop's card: the game now (or its cover, or its first letter), the title with
 the supporter's heart, who plays what, its labels; who is in and how many; Join, Watch on Twitch, or
 Full. Narrower than 540: who is in and the buttons under it. While it is the one being joined: what
 happens, and Cancel.
 */
private struct RoomCard: View {
    let room: PublicRoom
    let now: Date
    let joining: JoinWait?
    let join: () -> Void
    let cancel: () -> Void
    @State private var live = false
    @State private var width: CGFloat = 800

    private var here: Bool { joining?.invite == room.invite }

    private var openFor: String {
        guard room.since > 0 else { return "" }
        let minutes = Swift.max(0, (Int(now.timeIntervalSince1970) - room.since) / 60)
        if minutes < 1 { return "just opened" }
        if minutes < 60 { return "open for \(minutes) min" }
        return minutes % 60 == 0 ? "open for \(minutes / 60) h" : "open for \(minutes / 60) h \(minutes % 60) min"
    }

    var body: some View {
        let narrow = width < 540
        VStack(alignment: .leading, spacing: 10) {
            if narrow {
                HStack(alignment: .top, spacing: 14) { tile; about }
                HStack(alignment: .center) {
                    people(alignEnd: false)
                    Spacer(minLength: 8)
                    buttons
                }
            } else {
                HStack(alignment: .center, spacing: 14) {
                    tile
                    about
                    people(alignEnd: true).frame(width: 104, alignment: .trailing)
                    buttons
                }
            }
            if here, let j = joining { waiting(j) }
        }
        .padding(.leading, 12).padding(.trailing, 14).padding(.vertical, 12)
        .background(RoundedRectangle(cornerRadius: 18, style: .continuous).fill(here ? Color(hex: 0x1B1631) : Ct.card))
        .overlay(RoundedRectangle(cornerRadius: 18, style: .continuous).stroke(here ? Ct.wait.opacity(0.7) : pageLine, lineWidth: 1))
        .background(GeometryReader { g in Color.clear.onAppear { width = g.size.width }.onChange(of: g.size.width) { width = $0 } })
    }

    /// The game now (from the list), else its cover, else its first letter on the brand's gradient; the live one wider with its tag.
    private var tile: some View {
        ZStack {
            if !live {
                LetterTile(text: room.game.isEmpty ? room.title : room.game, size: 68)
                if !room.cover.isEmpty { NetImage(url: room.cover + "?w=192") }
            }
            if !room.picture.isEmpty { NetImage(url: room.picture) { live = $0 } }
            if live {
                VStack {
                    HStack {
                        Spacer()
                        if !room.cover.isEmpty {
                            NetImage(url: room.cover + "?w=192").frame(width: 26, height: 26)
                                .clipShape(RoundedRectangle(cornerRadius: 8))
                                .overlay(RoundedRectangle(cornerRadius: 8).stroke(Color.white.opacity(0.75), lineWidth: 1.5))
                        }
                    }
                    Spacer()
                    HStack {
                        HStack(spacing: 4) {
                            Circle().fill(Ct.bad).frame(width: 6, height: 6)
                            Text("Live").font(Ct.font(10, .heavy)).foregroundColor(.white)
                        }
                        .padding(.horizontal, 7).padding(.vertical, 2)
                        .background(Capsule().fill(Color.black.opacity(0.62)))
                        Spacer()
                    }
                }
                .padding(6)
            }
        }
        .frame(width: live ? 121 : 68, height: 68)
        .clipShape(RoundedRectangle(cornerRadius: 14, style: .continuous))
        // The host's controller in their look, in front of the cover's corner (as the page's .room-pad),
        // tucked in so that it stays clear of the room's words beside it
        .overlay(alignment: .bottomTrailing) {
            let narrow = width < 540
            PadImage(pad: room.pad, width: narrow ? 40 : 50, tilt: -9).offset(x: narrow ? 4 : 6, y: narrow ? 6 : 8)
        }
    }

    private var about: some View {
        VStack(alignment: .leading, spacing: 2) {
            HStack(spacing: 0) {
                Text(room.title.isEmpty ? "\(room.host)'s room" : room.title).font(Ct.font(16, .heavy)).foregroundColor(Ct.text).lineLimit(1)
                // Hosted by a supporter of the project
                if room.supporter { Text(" ♥").font(Ct.font(15, .bold)).foregroundColor(Color(hex: 0xFF8A87)) }
            }
            Text([room.game.isEmpty ? "Hosted by \(room.host)" : "\(room.host) plays \(room.game)", openFor].filter { !$0.isEmpty }.joined(separator: " · "))
                .font(Ct.font(13)).foregroundColor(Ct.textSoft).lineLimit(1)
            Flow(spacing: 5) {
                if !room.twitch.isEmpty { TwitchBadge(text: room.twitch.count > 1 ? "\(room.twitch.count) on Twitch" : "On Twitch") }
                if !room.console.isEmpty { Badge(text: consoleName(room.console), tone: .system) }
                if !room.lang.isEmpty { Badge(text: languageName(room.lang)) }
                Badge(text: controlWords(room.control), tone: .play)
                Badge(text: doorWords(room.policy), tone: .door)
                if room.web { Badge(text: "Browsers welcome", tone: .web) }
            }
            .padding(.top, 5)
        }
        .frame(maxWidth: .infinity, alignment: .leading)
    }

    /// Who is in: their pictures where they have one, else their initial; "3 / 5 players".
    private func people(alignEnd: Bool) -> some View {
        VStack(alignment: alignEnd ? .trailing : .leading, spacing: 4) {
            if !room.initials.isEmpty {
                HStack(spacing: -8) {
                    ForEach(Array(room.initials.prefix(6).enumerated()), id: \.offset) { i, initial in
                        ZStack {
                            Circle().fill(LinearGradient(colors: [Color(hex: 0x8C52FF), Ct.brandTo], startPoint: .topLeading, endPoint: .bottomTrailing))
                            Text(initial).font(Ct.font(initial.count > 1 ? 9 : 11, .heavy)).foregroundColor(.white)
                            NetImage(url: i < room.faces.count ? room.faces[i] : "")
                        }
                        .frame(width: 24, height: 24).clipShape(Circle())
                        .overlay(Circle().stroke(Ct.card, lineWidth: 2))
                    }
                }
            }
            HStack(alignment: .lastTextBaseline, spacing: 0) {
                Text("\(room.players) / \(room.max)").font(Ct.font(13, .heavy)).foregroundColor(room.full ? Ct.bad.opacity(0.9) : Ct.text)
                Text(" players").font(Ct.font(12)).foregroundColor(Ct.textDim)
            }
        }
    }

    private var buttons: some View {
        VStack(alignment: .trailing, spacing: 8) {
            let joinable = room.compatible && !room.full
            Button(room.full ? "Full" : here ? (joining?.waiting == true ? "Knocking…" : "Connecting…") : "Join", action: join)
                .buttonStyle(PillButtonStyle(kind: joinable ? "primary" : "ghost", minWidth: 104))
                .disabled(!joinable || joining != nil)
            // Only channel names come from the list; the addresses are made here
            ForEach(Array(room.twitch.prefix(3)), id: \.self) { login in
                if let url = URL(string: "https://www.twitch.tv/\(login)") {
                    Link(room.twitch.count > 1 ? "Watch \(login)" : "Watch on Twitch", destination: url)
                        .buttonStyle(PillButtonStyle(kind: "ghost", minWidth: 104))
                }
            }
            if !room.compatible {
                Text("Needs another version of the app").font(Ct.font(12)).foregroundColor(Ct.textDim)
                    .multilineTextAlignment(.trailing).frame(maxWidth: 160, alignment: .trailing)
            }
        }
        .fixedSize()
    }

    /// In the card being joined: looking for the host, or waiting to be let in, and Cancel.
    private func waiting(_ j: JoinWait) -> some View {
        HStack(spacing: 12) {
            DotPulse(color: Ct.wait)
            VStack(alignment: .leading, spacing: 2) {
                Text(j.waiting ? "Waiting for the host to let you in…" : j.looking).font(Ct.font(14, .heavy))
                    .foregroundColor(Color(hex: 0xFDE4A8))
                if j.waiting && !room.host.isEmpty {
                    Text("\(room.host) sees your name. You can keep looking around meanwhile.").font(Ct.font(12)).foregroundColor(Ct.textSoft)
                        .fixedSize(horizontal: false, vertical: true)
                }
            }
            .frame(maxWidth: .infinity, alignment: .leading)
            Button("Cancel", action: cancel).buttonStyle(PillButtonStyle(kind: "ghost", small: true))
        }
        .padding(.leading, 14).padding(.trailing, 10).padding(.vertical, 10)
        .background(RoundedRectangle(cornerRadius: 14, style: .continuous).fill(Ct.wait.opacity(0.1)))
        .overlay(RoundedRectangle(cornerRadius: 14, style: .continuous).stroke(Ct.wait.opacity(0.45), lineWidth: 1))
    }
}

/// Recent sessions, as the desktop's: whether each host shares now, Join, Remove from this list.
struct RecentSessionsSection: View {
    @EnvironmentObject var model: AppModel
    let joining: JoinWait?
    let join: (String) -> Void

    /// When a session was joined, in the desktop's words.
    static func joinedText(_ date: Date) -> String {
        let minutes = Int(Date().timeIntervalSince(date) / 60)
        if minutes < 1 { return "Joined just now" }
        if minutes < 60 { return "Joined \(minutes) min ago" }
        if minutes < 24 * 60 { return "Joined \(minutes / 60) h ago" }
        let days = minutes / (24 * 60)
        if days == 1 { return "Joined yesterday" }
        if days < 30 { return "Joined \(days) days ago" }
        return "Joined on " + DateFormatter.localizedString(from: date, dateStyle: .short, timeStyle: .none)
    }
    /// By invite: 1 checking, 2 open now, 3 not open right now.
    @State private var status: [String: Int] = [:]

    var body: some View {
        if !model.recent.isEmpty {
            VStack(alignment: .leading, spacing: 10) {
                PageHeading(text: "Recent sessions")
                Text("The sessions you joined. An invite stays the same until its host makes a new one, so you can join again here. “Open now” means the host is sharing it right now.")
                    .font(Ct.font(13)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true)
                ForEach(model.recent) { r in RecentCard(recent: r, status: status[r.invite] ?? 0, joining: joining, join: join) }
            }
            .padding(.bottom, 18)
            // Asked at the meeting point every 15 seconds while the page is seen, unless it is off
            .task(id: model.recent.map(\.invite).joined(separator: "\n") + (model.settings.meet ? "1" : "0")) {
                guard model.settings.meet else { status = [:]; return }
                while !Task.isCancelled {
                    for r in model.recent {
                        if status[r.invite] == nil { status[r.invite] = 1 }
                        let invite = r.invite
                        let look = await Task.detached { CoreHttp.recentLook(invite) }.value
                        status[r.invite] = look == 0 ? nil : look == 1 ? 2 : 3
                    }
                    try? await Task.sleep(nanoseconds: 15_000_000_000)
                }
            }
        }
    }
}

private struct RecentCard: View {
    @EnvironmentObject var model: AppModel
    let recent: Recent
    let status: Int
    let joining: JoinWait?
    let join: (String) -> Void
    @State private var width: CGFloat = 800

    var body: some View {
        let here = joining?.invite == recent.invite
        let name = recent.host.isEmpty ? "A friend's session" : recent.host
        let about = HStack(spacing: 14) {
            LetterTile(text: name, size: 56)
            VStack(alignment: .leading, spacing: 2) {
                Text(name).font(Ct.font(16, .heavy)).foregroundColor(Ct.text).lineLimit(1)
                Text(RecentSessionsSection.joinedText(recent.time)).font(Ct.font(13)).foregroundColor(Ct.textSoft).lineLimit(1)
                if status > 0 {
                    Badge(text: status == 2 ? "Open now" : status == 1 ? "Checking…" : "Not open right now",
                          tone: status == 2 ? .good : status == 1 ? .wait : .neutral, dot: true)
                        .padding(.top, 4)
                }
            }
            .frame(maxWidth: .infinity, alignment: .leading)
        }
        let buttons = HStack(spacing: 10) {
            // Also when nobody is seen: a host without a meeting point is only found by trying
            Button(here ? (joining?.waiting == true ? "Knocking…" : "Connecting…") : "Join") { join(recent.invite) }
                .buttonStyle(PillButtonStyle(kind: status == 3 ? "ghost" : "primary", minWidth: 104))
                .disabled(joining != nil)
            CtIconButton(icon: "close", label: "Remove from this list", size: 38) { if !here { model.recent = Recent.forget(recent.invite) } }
        }
        Group {
            if width < 540 {
                VStack(alignment: .trailing, spacing: 10) { about; buttons }
            } else {
                HStack(spacing: 14) { about; buttons }
            }
        }
        .padding(12)
        .background(RoundedRectangle(cornerRadius: 18, style: .continuous).fill(here ? Color(hex: 0x1B1631) : Ct.card))
        .overlay(RoundedRectangle(cornerRadius: 18, style: .continuous).stroke(here ? Ct.wait.opacity(0.7) : pageLine, lineWidth: 1))
        .background(GeometryReader { g in Color.clear.onAppear { width = g.size.width }.onChange(of: g.size.width) { width = $0 } })
    }
}

/// The tests' way to the Join page with rooms in it (the simulator's pictures): rooms as the desktop's pictures have them.
enum JoinTest {
    static var rooms: Bool { CommandLine.arguments.contains("--demo-rooms") }

    static func demoRooms() -> [PublicRoom] {
        let now = Int(Date().timeIntervalSince1970)
        func room(_ id: String, _ title: String, _ host: String, _ game: String, _ lang: String, _ players: Int, _ max: Int, _ policy: String,
                  _ control: String, _ console: String, _ web: Bool, _ minutes: Int, _ initials: [String], twitch: [String] = [], supporter: Bool = false,
                  pad: PadLook? = nil) -> PublicRoom {
            var r = PublicRoom(id: id, title: title, host: host, game: game, players: players, max: max, policy: policy, console: console,
                               invite: "controltogether://demo-\(id)", supporter: supporter)
            r.lang = lang
            r.control = control
            r.web = web
            r.since = now - minutes * 60
            r.initials = initials
            r.twitch = twitch
            r.pad = pad
            return r
        }
        return [
            room("a", "Late night boss practice", "Nova", "Hollow Crown", "en", 3, 5, "open", "all", "ps5", true, 42, ["N", "A", "M"], twitch: ["nova"], supporter: true,
                 pad: PadLook.colour("PS5 (cosmic red)", own: "", shape: "ds")),
            room("b", "Couch co-op on a Sunday", "Lena", "Wild Grove", "de", 3, 5, "watch", "turns", "xbox", true, 18, ["L", "J", "A"],
                 pad: PadLook.colour("PS5 (starlight blue)", own: "Xbox (electric volt)", shape: "xb")),
            room("c", "Speedrun practice", "Ravi", "Neon Runner", "en", 2, 4, "ask", "each", "pc", false, 9, ["R", "O"],
                 pad: PadLook.colour("PS5 (nova pink)", own: "PS4 (gold)", shape: "ds4")),
            room("d", "First playthrough, be kind", "Kenji", "Astral Drift", "en", 2, 4, "ask", "host", "ps5", false, 7, ["K", "S"]),
            room("e", "Story night, all welcome", "Mia", "Hollow Crown", "fr", 4, 4, "open", "all", "ps4", true, 64, ["M", "J", "P", "E"]),
        ]
    }
}
