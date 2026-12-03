// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The room, as the desktop app's stream menu has it: the players with their pictures (a ring while
// they talk) and their tags (LIVE, MUTED), one at a time with its clock, a game computer's modes,
// and the chat with answers, reactions, who has read it and link previews.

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

/// The tags on the players, as the desktop's tiles: LIVE while they stream the room, MUTED.
private let liveRed = Color(hex: 0xE91916)
private let mutedRed = Color(hex: 0xD93A61)

/**
 A player in the room: picture, name, what they do, their controller and its battery; LIVE and MUTED
 (MUTED HERE when muted just for us) as the desktop's tiles; mute them just for us.
 */
struct PlayerRow: View {
    let player: Player
    let you: Bool
    @ObservedObject var session: Session

    var body: some View {
        let mutedHere = !you && session.mutedForMe.contains(player.slot)
        let muted = player.silenced || (player.media & 1 != 0 && player.media & 2 != 0)
        HStack(spacing: 10) {
            AvatarView(player: player, blobs: session.blobs,
                       talking: session.speaking.contains(player.slot) && !session.mutedForMe.contains(player.slot))
            VStack(alignment: .leading, spacing: 1) {
                HStack(spacing: 6) {
                    Text(player.name + (you ? " (you)" : "")).font(Ct.font(14, .semibold)).foregroundColor(Ct.text).lineLimit(1)
                    if player.live { tag("LIVE", liveRed) }
                    if mutedHere { tag("MUTED HERE", mutedRed) } else if muted { tag("MUTED", mutedRed) }
                }
                Text(detail).font(Ct.font(12)).foregroundColor(Ct.textDim)
            }
            Spacer()
            if player.supporter { Text("♥").foregroundColor(Ct.brandTo) }
            if !you && player.media & 1 != 0 {
                Button(mutedHere ? "Hear" : "Mute") { session.muteForMe(player.slot, !mutedHere) }
                    .buttonStyle(CtButtonStyle(primary: false))
            }
        }
        .padding(.vertical, 5)
    }

    /// A small tag beside the name.
    private func tag(_ text: String, _ colour: Color) -> some View {
        Text(text).font(Ct.font(10, .heavy)).foregroundColor(.white).lineLimit(1).fixedSize()
            .padding(.horizontal, 5).padding(.vertical, 1)
            .background(RoundedRectangle(cornerRadius: 4).fill(colour))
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
        if player.silenced { parts.append("muted by the host") } else if player.media & 1 != 0 { parts.append(player.media & 2 != 0 ? "muted" : "voice") }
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

/**
 What a player may do in the menu, as the desktop's stream menu: ending or passing on a turn, and a
 game computer's Game Mode or desktop where the host lets guests (the picture's choice is in the
 menu's Picture).
 */
struct RoomActions: View {
    let room: RoomState
    @ObservedObject var session: Session

    var body: some View {
        VStack(alignment: .leading, spacing: 8) {
            if let c = room.control, c.holder == room.you, room.mode == "turns" {
                Flow(spacing: 6) {
                    if c.policy == "turns" { Button("End my turn") { session.endTurn() }.buttonStyle(CtButtonStyle(primary: false)) }
                    if c.mayPass {
                        ForEach(room.players.filter { $0.slot != room.you && ($0.canControl || $0.host) }.prefix(3)) { p in
                            Button("Pass to \(p.name)") { session.passControl(p.slot) }.buttonStyle(CtButtonStyle(primary: false))
                        }
                    }
                }.padding(.top, 12)
            }
            if room.gcModeForGuests != 0 {
                Flow(spacing: 6) {
                    Button("Game Mode") { session.switchMode(1) }.buttonStyle(CtButtonStyle(primary: room.gcModeForGuests == 1))
                    Button("Desktop Mode") { session.switchMode(2) }.buttonStyle(CtButtonStyle(primary: room.gcModeForGuests == 2))
                }.padding(.top, 12)
            }
        }
    }
}

/// The room's chat: a session we joined, or one we host (ChatSource).
struct ChatView<Source: ChatSource>: View {
    @ObservedObject var session: Source
    @State private var text = ""
    @State private var replyTo: ChatLine?
    /// Settings › Chat: Preview links I post.
    @AppStorage("chat_previews") private var previews = true

    private var you: Int { session.chatYou }
    private var shown: [ChatLine] { session.chatLines.filter { !session.chatMarks.deleted.contains($0.seq) } }

    var body: some View {
        VStack(spacing: 0) {
            Text("Chat").font(Ct.font(17, .bold)).foregroundColor(Ct.text).frame(maxWidth: .infinity, alignment: .leading).padding(16)
            ScrollViewReader { reader in
                ScrollView {
                    LazyVStack(spacing: 10) {
                        ForEach(shown) { m in message(m).id(m.id) }
                        // Ours on their way: their preview being made, or the host not there yet
                        ForEach(session.chatPending) { p in
                            VStack(alignment: .trailing, spacing: 2) {
                                Text(p.text).font(Ct.font(16)).foregroundColor(Ct.text)
                                    .padding(.horizontal, 12).padding(.vertical, 7)
                                    .background(RoundedRectangle(cornerRadius: 14).fill(Ct.buttonFrom.opacity(0.3)))
                                Text("Sending…").font(Ct.font(11)).foregroundColor(Ct.textDim)
                            }
                            .opacity(0.7)
                            .frame(maxWidth: .infinity, alignment: .trailing)
                            .id("pending-\(p.id)")
                        }
                    }
                    .padding(.horizontal, 16)
                }
                .onChange(of: shown.count + session.chatPending.count) { _ in
                    if let p = session.chatPending.last { withAnimation { reader.scrollTo("pending-\(p.id)", anchor: .bottom) } }
                    else if let last = shown.last { withAnimation { reader.scrollTo(last.id, anchor: .bottom) } }
                }
            }
            if let r = replyTo {
                HStack {
                    Text("↪ \(r.name): \(r.text)").font(Ct.font(12)).foregroundColor(Ct.textDim).lineLimit(1)
                    Spacer()
                    Button("✕") { replyTo = nil }.foregroundColor(Ct.textDim)
                }.padding(.horizontal, 16)
            }
            ChatComposer(text: $text, prompt: replyTo == nil ? "Write something" : "Your answer", send: send)
                .padding(16)
        }
        .background(Ct.card.ignoresSafeArea())
    }

    @ViewBuilder private func message(_ m: ChatLine) -> some View {
        let mine = m.own || m.slot == you
        VStack(alignment: mine ? .trailing : .leading, spacing: 3) {
            if !mine { Text(m.name).font(Ct.font(12, .semibold)).foregroundColor(Ct.headingSoft) }
            VStack(alignment: .leading, spacing: 4) {
                if m.reply != 0, let q = session.chatLines.first(where: { $0.seq == m.reply }) {
                    Text("↪ \(q.name): \(q.text)").font(Ct.font(12)).foregroundColor(Ct.textDim).lineLimit(1)
                }
                Text(m.text).font(Ct.font(16)).foregroundColor(Ct.text)
                if let e = m.embed { EmbedCard(embed: e, pictures: session.chatPictures) }
            }
            .padding(.horizontal, 12).padding(.vertical, 7)
            .background(RoundedRectangle(cornerRadius: 14).fill(mine ? Ct.buttonFrom.opacity(0.55) : Ct.raised))
            .contextMenu {
                if m.seq != 0 {
                    ForEach(quickReactions, id: \.self) { emoji in
                        let given = session.chatMarks.reactions[m.seq]?[emoji]?.contains(you) ?? false
                        Button((given ? "✓ " : "") + emoji) { session.chatReact(m.seq, emoji, !given) }
                    }
                    Button("Reply") { replyTo = m }
                    if mine { Button("Delete for everybody", role: .destructive) { session.chatDelete(m.seq) } }
                }
            }
            if let r = session.chatMarks.reactions[m.seq], !r.isEmpty {
                HStack(spacing: 4) {
                    ForEach(r.keys.sorted(), id: \.self) { emoji in
                        let slots = r[emoji] ?? []
                        Text("\(emoji) \(slots.count)").font(Ct.font(12)).foregroundColor(Ct.text)
                            .padding(.horizontal, 8).padding(.vertical, 2)
                            .background(Capsule().fill(slots.contains(you) ? Ct.focus.opacity(0.25) : Ct.raised))
                            .onTapGesture { session.chatReact(m.seq, emoji, !slots.contains(you)) }
                    }
                }
            }
            if mine, m.id == shown.last(where: { $0.own || $0.slot == you })?.id {
                let readers = session.chatMarks.read.filter { $0.key != you && $0.value >= m.seq }.keys
                    .compactMap { slot in session.chatPlayers.first { $0.slot == slot }?.name }
                if !readers.isEmpty { Text("Read by " + readers.joined(separator: ", ")).font(Ct.font(12)).foregroundColor(Ct.textDim) }
            }
        }
        .frame(maxWidth: .infinity, alignment: mine ? .trailing : .leading)
    }

    private func send() {
        guard !text.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty else { return }
        session.chatSay(text, reply: replyTo?.seq ?? 0, previews: previews)
        text = ""
        replyTo = nil
    }
}
