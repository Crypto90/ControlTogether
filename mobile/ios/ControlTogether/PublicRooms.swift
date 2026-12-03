// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Public rooms and Recent sessions on the start page, as the desktop's Join page: each room with a
// picture of the game now (or its cover), who plays, how they play and who gets in; search, the
// language and console, the order, hiding full rooms and rooms that ask, only rooms on Twitch;
// Join, and Watch on Twitch. Recent sessions say whether their host shares now ("Open now", a quiet
// look at the meeting point), and can be removed from the list.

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

/// A picture from the list or Sony's image server, once it has come.
private struct NetImage: View {
    let url: String
    @State private var image: UIImage?
    var body: some View {
        Group {
            if let image { Image(uiImage: image).resizable().scaledToFill() } else { Color.clear }
        }
        .task(id: url) { image = url.isEmpty ? nil : await Rooms.picture(url) }
    }
}

private func consoleName(_ kind: String) -> String {
    ["ps5": "PS5", "ps4": "PS4", "pc": "PC", "xbox": "Xbox"][kind] ?? ""
}

private func languageName(_ code: String) -> String {
    ShareSetupView.languages.first { $0.0 == code }?.1 ?? code.uppercased()
}

/// Public rooms, as the desktop's: the list from the settings (one's own, or off), read again as
/// often as it asks while the start page is seen.
struct PublicRoomsSection: View {
    let join: (PublicRoom) -> Void
    @State private var all: [PublicRoom]?
    @State private var error = ""
    @State private var off = false
    @State private var loading = false
    @State private var updatedAt: Date?
    @State private var now = Date()
    @State private var refreshes = 0
    // The filters and the order
    @State private var search = ""
    @State private var language = ""
    @State private var system = ""
    /// 0 most players, 1 most free places, 2 newest, 3 open longest
    @State private var sort = 0
    @State private var hideFull = false
    @State private var openOnly = false
    @State private var twitchOnly = false

    init(join: @escaping (PublicRoom) -> Void) { self.join = join }

    private var shown: [PublicRoom] {
        let words = search.lowercased().split(whereSeparator: { $0.isWhitespace }).map(String.init)
        let list = (all ?? []).filter { r in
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

    var body: some View {
        let rooms = all ?? []
        let list = shown
        VStack(alignment: .leading, spacing: 10) {
            HStack {
                Text("PUBLIC ROOMS").font(Ct.font(12, .semibold)).foregroundColor(Ct.heading).kerning(0.6)
                Spacer()
                if !rooms.isEmpty {
                    Text(list.count == rooms.count ? (rooms.count == 1 ? "1 room" : "\(rooms.count) rooms") : "\(list.count) of \(rooms.count)")
                        .font(Ct.font(12)).foregroundColor(Ct.textDim)
                }
                Button(loading ? "Loading…" : "Refresh") { refreshes += 1 }
                    .buttonStyle(CtButtonStyle(primary: false)).disabled(loading || off)
            }
            .padding(.top, 8)
            Text("Sessions their hosts want to be found. Join one like with an invite: you connect to the host directly. Some rooms ask to join first; in others you join as a viewer or join and play.")
                .font(Ct.font(12)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true)
            if let at = updatedAt, !off {
                let minutes = Int(now.timeIntervalSince(at) / 60)
                Text(minutes < 1 ? "Updated just now" : "Updated \(minutes) min ago").font(Ct.font(11)).foregroundColor(Ct.textDim)
            }
            if !off && !rooms.isEmpty { filters }
            if off {
                Text("Public rooms are switched off in the settings (Network & invites).").font(Ct.font(14)).foregroundColor(Ct.textSoft)
            } else if all == nil && loading {
                ProgressView().tint(Ct.focus).frame(maxWidth: .infinity).padding(24)
            } else if !error.isEmpty {
                Text(error).font(Ct.font(14)).foregroundColor(Ct.textSoft)
            } else if rooms.isEmpty {
                Text("No public rooms right now. Host one yourself: choose Public when you share.").font(Ct.font(14)).foregroundColor(Ct.textSoft)
            } else if list.isEmpty {
                Text("No room matches. Try other words, another language, or show all rooms.").font(Ct.font(14)).foregroundColor(Ct.textSoft)
            }
            ForEach(list) { room in RoomCard(room: room, now: now) { join(room) } }
            if rooms.count > list.count {
                let hidden = rooms.count - list.count
                Button(hidden == 1 ? "1 room hidden by your filters · show all" : "\(hidden) rooms hidden by your filters · show all") {
                    search = ""; language = ""; system = ""; hideFull = false; openOnly = false; twitchOnly = false
                }
                .buttonStyle(CtButtonStyle(primary: false))
            }
        }
        .task(id: refreshes) {
            while !Task.isCancelled {
                await load()
                now = Date()
                try? await Task.sleep(nanoseconds: UInt64(Rooms.pollSeconds * 1_000_000_000))
            }
        }
    }

    private func load() async {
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

    private var filters: some View {
        VStack(alignment: .leading, spacing: 8) {
            TextField("", text: $search, prompt: Text("Title, game or host").foregroundColor(Ct.textDim))
                .font(Ct.font(15)).foregroundColor(Ct.text)
                .textInputAutocapitalization(.never).autocorrectionDisabled()
                .padding(12)
                .background(RoundedRectangle(cornerRadius: 12).fill(Ct.field))
                .overlay(RoundedRectangle(cornerRadius: 12).stroke(Ct.lineStrong, lineWidth: 1))
            Flow(spacing: 6) {
                Menu {
                    Button("All languages") { language = "" }
                    ForEach(ShareSetupView.languages, id: \.0) { l in Button(l.1) { language = l.0 } }
                } label: { chip((language.isEmpty ? "All languages" : languageName(language)) + " ▾", on: !language.isEmpty) }
                Menu {
                    Button("All consoles") { system = "" }
                    ForEach(["ps5", "ps4", "pc", "xbox"], id: \.self) { k in Button(consoleName(k)) { system = k } }
                } label: { chip((system.isEmpty ? "All consoles" : consoleName(system)) + " ▾", on: !system.isEmpty) }
                Menu {
                    ForEach(Array(["Most players", "Most free places", "Newest", "Open longest"].enumerated()), id: \.offset) { i, s in
                        Button(s) { sort = i }
                    }
                } label: { chip(["Most players", "Most free places", "Newest", "Open longest"][sort] + " ▾", on: false) }
                Button { hideFull.toggle() } label: { chip("Hide full rooms", on: hideFull) }
                Button { openOnly.toggle() } label: { chip("Hide rooms that ask to join", on: openOnly) }
                Button { twitchOnly.toggle() } label: { chip("Only rooms streaming on Twitch", on: twitchOnly) }
            }
        }
        .padding(.bottom, 4)
    }

    private func chip(_ text: String, on: Bool) -> some View {
        Text(text).font(Ct.font(13, .bold)).foregroundColor(.white)
            .padding(.horizontal, 12).padding(.vertical, 7)
            .background(Capsule().fill(on ? AnyShapeStyle(Ct.buttonGradient) : AnyShapeStyle(Ct.cardHigh)))
            .overlay(Capsule().stroke(on ? Color.clear : Ct.lineStrong, lineWidth: 1))
    }
}

private struct RoomCard: View {
    let room: PublicRoom
    let now: Date
    let join: () -> Void

    private var openFor: String {
        guard room.since > 0 else { return "" }
        let minutes = Swift.max(0, (Int(now.timeIntervalSince1970) - room.since) / 60)
        if minutes < 1 { return "just opened" }
        if minutes < 60 { return "open for \(minutes) min" }
        return minutes % 60 == 0 ? "open for \(minutes / 60) h" : "open for \(minutes / 60) h \(minutes % 60) min"
    }

    var body: some View {
        CtCard {
            HStack(alignment: .top, spacing: 12) {
                // The game as it is now, from the list; else its cover; else its first letter
                ZStack {
                    RoundedRectangle(cornerRadius: 14).fill(Ct.raised)
                    Text(String((room.game.isEmpty ? room.title : room.game).trimmingCharacters(in: .whitespaces).prefix(1)).uppercased())
                        .font(Ct.font(24, .heavy)).foregroundColor(.white)
                    NetImage(url: !room.picture.isEmpty ? room.picture : room.cover.isEmpty ? "" : room.cover + "?w=192")
                    if !room.picture.isEmpty {
                        VStack {
                            HStack {
                                Spacer()
                                if !room.cover.isEmpty {
                                    NetImage(url: room.cover + "?w=192").frame(width: 24, height: 24)
                                        .clipShape(RoundedRectangle(cornerRadius: 7))
                                        .overlay(RoundedRectangle(cornerRadius: 7).stroke(Color.white.opacity(0.75), lineWidth: 1.5))
                                }
                            }
                            Spacer()
                            HStack {
                                HStack(spacing: 4) {
                                    Circle().fill(Ct.bad).frame(width: 6, height: 6)
                                    Text("Live").font(Ct.font(10, .heavy)).foregroundColor(.white)
                                }
                                .padding(.horizontal, 6).padding(.vertical, 2)
                                .background(Capsule().fill(Color.black.opacity(0.62)))
                                Spacer()
                            }
                        }
                        .padding(5)
                    }
                }
                .frame(width: 112, height: 72)
                .clipShape(RoundedRectangle(cornerRadius: 14))
                .overlay(RoundedRectangle(cornerRadius: 14).stroke(Ct.line, lineWidth: 1))
                VStack(alignment: .leading, spacing: 3) {
                    HStack(spacing: 4) {
                        Text(room.title.isEmpty ? "\(room.host)'s room" : room.title).font(Ct.font(14, .semibold)).foregroundColor(Ct.text).lineLimit(1)
                        // Hosted by a supporter of the project
                        if room.supporter { Text("♥").font(Ct.font(14, .bold)).foregroundColor(Ct.brandTo) }
                    }
                    Text(room.game.isEmpty ? "Hosted by \(room.host)" : "\(room.host) plays \(room.game)")
                        .font(Ct.font(12)).foregroundColor(Ct.textSoft).lineLimit(1)
                    Flow(spacing: 6) {
                        if !room.console.isEmpty { Pill(text: consoleName(room.console)) }
                        if !room.lang.isEmpty { Pill(text: languageName(room.lang)) }
                        if !room.twitch.isEmpty { Pill(text: room.twitch.count > 1 ? "\(room.twitch.count) on Twitch" : "On Twitch", color: Color(hex: 0xB58CFF)) }
                        Pill(text: room.control == "turns" ? "One at a time" : room.control == "host" ? "Only me" : room.control == "each" ? "Each their own" : "Together",
                             color: Ct.focus)
                        Pill(text: room.policy == "ask" ? "Ask to join" : room.policy == "watch" ? "Join as viewers" : "Join and play",
                             color: room.policy == "open" ? Ct.good : Ct.wait)
                        if room.web { Pill(text: "Browsers welcome") }
                    }
                    .padding(.top, 3)
                    // Who plays: their pictures where they have one, else their initial
                    HStack(spacing: -6) {
                        ForEach(Array(room.initials.prefix(8).enumerated()), id: \.offset) { i, initial in
                            ZStack {
                                Circle().fill(Ct.raised)
                                Text(initial).font(Ct.font(11, .bold)).foregroundColor(.white)
                                NetImage(url: i < room.faces.count ? room.faces[i] : "")
                            }
                            .frame(width: 24, height: 24).clipShape(Circle())
                            .overlay(Circle().stroke(Ct.card, lineWidth: 1.5))
                        }
                        Text("\(room.players)/\(room.max) players").font(Ct.font(12, .semibold)).foregroundColor(Ct.textSoft).padding(.leading, 12)
                    }
                    .padding(.top, 4)
                    if !openFor.isEmpty { Text(openFor).font(Ct.font(11)).foregroundColor(Ct.textDim) }
                }
                Spacer(minLength: 0)
            }
            Flow(spacing: 8) {
                Button(room.full ? "Full" : "Join", action: join).buttonStyle(CtButtonStyle(primary: room.compatible && !room.full))
                    .disabled(room.full || !room.compatible)
                // Only channel names come from the list; the addresses are made here
                ForEach(Array(room.twitch.prefix(3)), id: \.self) { login in
                    if let url = URL(string: "https://www.twitch.tv/\(login)") {
                        Link(room.twitch.count > 1 ? "Watch \(login)" : "Watch on Twitch", destination: url).buttonStyle(CtButtonStyle(primary: false))
                    }
                }
            }
            .padding(.top, 10)
            if !room.compatible {
                Text("Needs another version of the app").font(Ct.font(12)).foregroundColor(Ct.textDim).padding(.top, 6)
            }
        }
    }
}

/// Recent sessions, as the desktop's: whether each host shares now, Join, Remove from this list.
struct RecentSessionsSection: View {
    @EnvironmentObject var model: AppModel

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
        VStack(alignment: .leading, spacing: 10) {
            Text("RECENT SESSIONS").font(Ct.font(12, .semibold)).foregroundColor(Ct.heading).kerning(0.6).padding(.top, 8)
            Text("The sessions you joined. An invite stays the same until its host makes a new one, so you can join again here. “Open now” means the host is sharing it right now.")
                .font(Ct.font(12)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true)
            ForEach(model.recent) { r in
                CtCard {
                    VStack(alignment: .leading, spacing: 2) {
                        Text(r.host.isEmpty ? "A friend's session" : r.host).font(Ct.font(14, .semibold)).foregroundColor(Ct.text)
                        Text(Self.joinedText(r.time)).font(Ct.font(12)).foregroundColor(Ct.textDim)
                        switch status[r.invite] {
                        case 2: Pill(text: "Open now", color: Ct.good).padding(.top, 6)
                        case 1: Pill(text: "Checking…", color: Ct.wait).padding(.top, 6)
                        case 3: Pill(text: "Not open right now", color: Ct.textDim).padding(.top, 6)
                        default: EmptyView()
                        }
                    }
                    Flow(spacing: 8) {
                        Button("Join") { model.join(r.invite) }.buttonStyle(CtButtonStyle(primary: status[r.invite] != 3))
                        Button { model.recent = Recent.forget(r.invite) } label: { Image(systemName: "xmark") }
                            .buttonStyle(CtButtonStyle(primary: false)).accessibilityLabel("Remove from this list")
                    }
                    .padding(.top, 10)
                }
            }
        }
        // Asked at the meeting point every 15 seconds while the start page is seen, unless it is off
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
