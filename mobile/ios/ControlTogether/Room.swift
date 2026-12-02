// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The room, as the desktop app's stream menu has it: the players with their pictures (a ring while
// they talk), one at a time with its clock, the picture choice and a game computer's modes, and the
// chat with answers, reactions, who has read it and link previews.

import CTCore
import SwiftUI
import UIKit

private let quickReactions = ["👍", "❤️", "😂", "😮", "😢", "🎉"]

struct AvatarView: View {
    let player: Player
    let blobs: [String: Data]
    var talking = false
    var size: CGFloat = 34

    var body: some View {
        ZStack {
            Circle().fill(player.host ? Ct.buttonFrom : Ct.raised)
            if let data = blobs[player.avatar], let image = UIImage(data: data) {
                Image(uiImage: image).resizable().scaledToFill()
            } else {
                Text(String(player.name.prefix(1)).uppercased()).font(Ct.font(14, .bold)).foregroundColor(.white)
            }
        }
        .frame(width: size, height: size)
        .clipShape(Circle())
        .overlay(Circle().stroke(talking ? Ct.focus : .clear, lineWidth: 2))
    }
}

struct PlayerRow: View {
    let player: Player
    let you: Bool
    @ObservedObject var session: Session

    var body: some View {
        HStack(spacing: 10) {
            AvatarView(player: player, blobs: session.blobs,
                       talking: session.speaking.contains(player.slot) && !session.mutedForMe.contains(player.slot))
            VStack(alignment: .leading, spacing: 1) {
                Text(player.name + (you ? " (you)" : "")).font(Ct.font(14, .semibold)).foregroundColor(Ct.text).lineLimit(1)
                Text(detail).font(Ct.font(12)).foregroundColor(Ct.textDim)
            }
            Spacer()
            if player.supporter { Text("♥").foregroundColor(Ct.brandTo) }
            if !you && player.media & 1 != 0 {
                let muted = session.mutedForMe.contains(player.slot)
                Button(muted ? "Hear" : "Mute") { session.muteForMe(player.slot, !muted) }
                    .buttonStyle(CtButtonStyle(primary: false))
            }
        }
        .padding(.vertical, 5)
    }

    private var detail: String {
        var parts: [String] = []
        if player.host { parts.append("Host") }
        if player.inControl { parts.append("Playing") } else if !player.host && !player.canControl { parts.append("Watching") }
        switch Int(player.controller) {
        case Int(CT_CONTROLLER_DUALSENSE): parts.append("DualSense")
        case Int(CT_CONTROLLER_DUALSHOCK4): parts.append("DualShock 4")
        case Int(CT_CONTROLLER_XBOX): parts.append("Xbox controller")
        case Int(CT_CONTROLLER_OTHER): parts.append("Controller")
        default: break
        }
        if (0...100).contains(player.battery) { parts.append("\(player.battery) %") } else if player.battery == 254 { parts.append("on a cable") }
        if player.media & 1 != 0 { parts.append(player.media & 2 != 0 ? "muted" : "voice") }
        if player.web { parts.append("Browser") }
        return parts.joined(separator: " · ")
    }
}

/// One at a time: whose turn it is and how long is left, over the game.
struct TurnBanner: View {
    let room: RoomState
    @State private var left = 0
    private let tick = Timer.publish(every: 1, on: .main, in: .common).autoconnect()

    var body: some View {
        if let c = room.control, room.mode == "turns", c.holder >= 0 {
            let mine = c.holder == room.you
            let clock = c.policy == "turns" && c.turnMs > 0 ? String(format: " · %d:%02d", left / 60000, left / 1000 % 60) : ""
            let who = room.players.first { $0.slot == c.holder }?.name ?? ""
            Text((mine ? "Your turn" : "\(who) plays") + clock + (!mine && c.next == room.you ? " · you're next" : "") + (c.paused ? " · paused" : ""))
                .font(Ct.font(15, .bold)).foregroundColor(.white)
                .padding(.horizontal, 14).padding(.vertical, 6)
                .background(Capsule().fill(mine ? Ct.buttonFrom.opacity(0.9) : Ct.popup.opacity(0.9)))
                .onAppear { left = c.leftMs }
                .onChange(of: c.leftMs) { left = $0 }
                .onReceive(tick) { _ in if !c.paused && left > 0 { left = max(0, left - 1000) } }
        }
    }
}

/// What a player may do in the menu: which picture, ending or passing on a turn, a game computer's modes.
struct RoomActions: View {
    let room: RoomState
    @ObservedObject var session: Session

    var body: some View {
        VStack(alignment: .leading, spacing: 8) {
            if let pic = room.picture {
                Text("PICTURE").font(Ct.font(12, .semibold)).foregroundColor(Ct.heading).padding(.top, 12)
                HStack(spacing: 6) {
                    ForEach([(0, "Auto"), (1, pic.originalHeight > 0 ? "Original \(pic.originalHeight)p" : "Original"),
                             (2, pic.smallerHeight > 0 ? "Smaller \(pic.smallerHeight)p" : "Smaller")], id: \.0) { choice, label in
                        Button(label) { session.setPicture(choice) }.buttonStyle(CtButtonStyle(primary: pic.choice == choice))
                    }
                }
            }
            if let c = room.control, c.holder == room.you, room.mode == "turns" {
                HStack(spacing: 6) {
                    if c.policy == "turns" { Button("End my turn") { session.endTurn() }.buttonStyle(CtButtonStyle(primary: false)) }
                    if c.mayPass {
                        ForEach(room.players.filter { $0.slot != room.you && ($0.canControl || $0.host) }.prefix(3)) { p in
                            Button("Pass to \(p.name)") { session.passControl(p.slot) }.buttonStyle(CtButtonStyle(primary: false))
                        }
                    }
                }.padding(.top, 12)
            }
            if room.gcModeForGuests != 0 {
                HStack(spacing: 6) {
                    Button("Game Mode") { session.switchMode(1) }.buttonStyle(CtButtonStyle(primary: room.gcModeForGuests == 1))
                    Button("Desktop Mode") { session.switchMode(2) }.buttonStyle(CtButtonStyle(primary: room.gcModeForGuests == 2))
                }.padding(.top, 12)
            }
        }
    }
}

struct ChatView: View {
    @ObservedObject var session: Session
    @State private var text = ""
    @State private var replyTo: ChatLine?
    @Environment(\.openURL) private var openURL

    private var you: Int { session.room?.you ?? -1 }
    private var shown: [ChatLine] { session.chat.filter { !session.marks.deleted.contains($0.seq) } }

    var body: some View {
        VStack(spacing: 0) {
            Text("Chat").font(Ct.font(17, .bold)).foregroundColor(Ct.text).frame(maxWidth: .infinity, alignment: .leading).padding(16)
            ScrollViewReader { reader in
                ScrollView {
                    LazyVStack(spacing: 10) {
                        ForEach(shown) { m in message(m).id(m.id) }
                    }
                    .padding(.horizontal, 16)
                }
                .onChange(of: shown.count) { _ in
                    if let last = shown.last { withAnimation { reader.scrollTo(last.id, anchor: .bottom) } }
                }
            }
            if let r = replyTo {
                HStack {
                    Text("↪ \(r.name): \(r.text)").font(Ct.font(12)).foregroundColor(Ct.textDim).lineLimit(1)
                    Spacer()
                    Button("✕") { replyTo = nil }.foregroundColor(Ct.textDim)
                }.padding(.horizontal, 16)
            }
            HStack(spacing: 8) {
                TextField("", text: $text, prompt: Text(replyTo == nil ? "Write something" : "Your answer").foregroundColor(Ct.textDim))
                    .font(Ct.font(15)).foregroundColor(Ct.text)
                    .submitLabel(.send).onSubmit(send)
                    .padding(12)
                    .background(RoundedRectangle(cornerRadius: 12).fill(Ct.field))
                    .overlay(RoundedRectangle(cornerRadius: 12).stroke(Ct.lineStrong, lineWidth: 1))
                Button("Send", action: send).buttonStyle(CtButtonStyle()).disabled(text.trimmingCharacters(in: .whitespaces).isEmpty)
            }
            .padding(16)
        }
        .background(Ct.card.ignoresSafeArea())
    }

    @ViewBuilder private func message(_ m: ChatLine) -> some View {
        let mine = m.own || m.slot == you
        VStack(alignment: mine ? .trailing : .leading, spacing: 3) {
            if !mine { Text(m.name).font(Ct.font(12, .semibold)).foregroundColor(Ct.headingSoft) }
            VStack(alignment: .leading, spacing: 4) {
                if m.reply != 0, let q = session.chat.first(where: { $0.seq == m.reply }) {
                    Text("↪ \(q.name): \(q.text)").font(Ct.font(12)).foregroundColor(Ct.textDim).lineLimit(1)
                }
                Text(m.text).font(Ct.font(16)).foregroundColor(Ct.text)
                if let e = m.embed {
                    VStack(alignment: .leading, spacing: 2) {
                        if let data = session.blobs[e.image], let image = UIImage(data: data) {
                            Image(uiImage: image).resizable().scaledToFill().frame(height: 120).clipped().cornerRadius(8)
                        }
                        if !e.site.isEmpty { Text(e.site).font(Ct.font(12)).foregroundColor(Ct.headingSoft) }
                        if !e.title.isEmpty { Text(e.title).font(Ct.font(14, .semibold)).foregroundColor(Ct.text).lineLimit(2) }
                        if !e.description.isEmpty { Text(e.description).font(Ct.font(12)).foregroundColor(Ct.textSoft).lineLimit(3) }
                    }
                    .padding(8).background(RoundedRectangle(cornerRadius: 10).fill(Color.black.opacity(0.25)))
                    .onTapGesture { if let url = URL(string: e.url) { openURL(url) } }
                }
            }
            .padding(.horizontal, 12).padding(.vertical, 7)
            .background(RoundedRectangle(cornerRadius: 14).fill(mine ? Ct.buttonFrom.opacity(0.55) : Ct.raised))
            .contextMenu {
                if m.seq != 0 {
                    ForEach(quickReactions, id: \.self) { emoji in
                        let given = session.marks.reactions[m.seq]?[emoji]?.contains(you) ?? false
                        Button((given ? "✓ " : "") + emoji) { session.react(m.seq, emoji, !given) }
                    }
                    Button("Reply") { replyTo = m }
                    if mine { Button("Delete for everybody", role: .destructive) { session.deleteMessage(m.seq) } }
                }
            }
            if let r = session.marks.reactions[m.seq], !r.isEmpty {
                HStack(spacing: 4) {
                    ForEach(r.keys.sorted(), id: \.self) { emoji in
                        let slots = r[emoji] ?? []
                        Text("\(emoji) \(slots.count)").font(Ct.font(12)).foregroundColor(Ct.text)
                            .padding(.horizontal, 8).padding(.vertical, 2)
                            .background(Capsule().fill(slots.contains(you) ? Ct.focus.opacity(0.25) : Ct.raised))
                            .onTapGesture { session.react(m.seq, emoji, !slots.contains(you)) }
                    }
                }
            }
            if mine, m.id == shown.last(where: { $0.own || $0.slot == you })?.id {
                let readers = session.marks.read.filter { $0.key != you && $0.value >= m.seq }.keys
                    .compactMap { slot in session.room?.players.first { $0.slot == slot }?.name }
                if !readers.isEmpty { Text("Read by " + readers.joined(separator: ", ")).font(Ct.font(12)).foregroundColor(Ct.textDim) }
            }
        }
        .frame(maxWidth: .infinity, alignment: mine ? .trailing : .leading)
    }

    private func send() {
        if let r = replyTo { session.reply(text, to: r.seq) } else { session.send(text) }
        text = ""
        replyTo = nil
    }
}
