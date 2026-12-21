// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The session's chat as the desktop's (gui/src/qml/RoomChat.qml, ChatBubble.qml, ChatComposer.qml,
// EmojiPicker.qml), the same as the Android app's (ui/RoomChat.kt): a panel at the side with "Chat"
// and how many are here; one's own messages at the right in the brand's colour, the others' at the
// left with their picture and name at the start of a run, the time under each; the message it
// answers above it, a link's preview, the reactions, the pictures of who has read up to it; a message
// that mentions you is marked. A long press (Cross on the controller) opens the quick reactions
// (❤️ 😂 👍 😮 😢 🔥 and + for all of them), Reply and Delete.

import SwiftUI
import UIKit

/// The reactions offered at a long press, the desktop's quick ones.
private let quickReactions = ["❤️", "😂", "👍", "😮", "😢", "🔥"]

/// The emoji to choose from, by groups (the desktop's EmojiPicker.qml, the same lists).
let emojiGroups: [(icon: String, list: String)] = [
    ("😀", "😀 😃 😄 😁 😆 😅 😂 🤣 🙂 🙃 😉 😊 😇 🥰 😍 🤩 😘 😋 😛 😜 🤪 🤗 🤭 🤫 🤔 🤐 🤨 😐 😑 😶 😏 😒 🙄 😬 😌 😔 😪 😴 😷 🤒 🥵 🥶 🥴 😵 🤯 🤠 🥳 😎 🤓 🧐 😕 😟 🙁 😮 😯 😲 😳 🥺 😦 😨 😰 😥 😢 😭 😱 😖 😣 😞 😓 😩 😫 🥱 😤 😡 😠 🤬 😈 💀 ☠️ 💩 🤡 👻 👽 🤖"),
    ("👍", "👍 👎 👌 🤌 🤏 ✌️ 🤞 🤟 🤘 🤙 👈 👉 👆 👇 ☝️ 👋 🤚 🖐️ ✋ 👏 🙌 👐 🤲 🙏 ✍️ 💪 🦾 🫡 🤝 👀 🧠 🫶"),
    ("❤️", "❤️ 🧡 💛 💚 💙 💜 🖤 🤍 🤎 💔 ❤️‍🔥 💕 💞 💓 💗 💖 💘 💝 💯 💢 💥 💫 💦 💨 💤 ✨ ⭐ 🌟 🔥 ⚡ 🌈"),
    ("🎮", "🎮 🕹️ 👾 🏆 🥇 🥈 🥉 🏅 🎯 🎲 ♟️ 🧩 🎉 🎊 🎁 🎈 🍕 🍔 🍟 🌮 🍿 🍩 🍪 🍺 🍻 🥤 ☕ 🚗 🏎️ 🚀 ✈️ 🛸 ⚔️ 🛡️ 🏹 🔫 💣 🗡️ 🪓 💰 💎 🔑 🗺️"),
    ("✅", "✅ ❌ ❓ ❗ ‼️ ⁉️ ⚠️ 🚫 ⛔ 🔴 🟠 🟡 🟢 🔵 🟣 ⚫ ⚪ ⬆️ ⬇️ ⬅️ ➡️ 🔄 ⏸️ ▶️ ⏩ ⏪ 🆗 🆒 🆕 🆙 🔝 💬 💭 🗯️ 📢 🔔 🎵 🎶 ⏰ ⌛"),
]

/// Whether a message mentions this player ("@" and their name), as the desktop marks it.
func mentions(_ text: String, name: String) -> Bool {
    guard !name.isEmpty else { return false }
    let pattern = "(^|\\s)@" + NSRegularExpression.escapedPattern(for: name) + "(?![\\p{L}\\p{N}_])"
    guard let re = try? NSRegularExpression(pattern: pattern, options: [.caseInsensitive]) else { return false }
    return re.firstMatch(in: text, range: NSRange(text.startIndex..., in: text)) != nil
}

/// One emoji to press, reached with the controller too (in a list: its layer).
struct EmojiKey: View {
    let emoji: String
    var chosen = false
    var size: CGFloat = 40
    var fontSize: CGFloat = 22
    let id: String
    var layer = SmPopups.layer
    let action: () -> Void

    var body: some View {
        Button(action: action) {
            Text(emoji).font(.system(size: fontSize))
                .frame(width: size, height: size)
                .background(RoundedRectangle(cornerRadius: 10).fill(chosen ? Sm.brand.opacity(0.28) : Color.clear))
                .contentShape(Rectangle())
        }
        .buttonStyle(SmPress())
        .padFocus(id, layer: layer, radius: 10, action)
    }
}

/// All emoji, by groups: for writing, and for reacting to a message (`once`: one pick closes it).
struct EmojiPickerView: View {
    var once = false
    let pick: (String) -> Void
    @State private var group = 0

    var body: some View {
        VStack(alignment: .leading, spacing: 4) {
            HStack(spacing: 4) {
                ForEach(Array(emojiGroups.enumerated()), id: \.offset) { i, g in
                    EmojiKey(emoji: g.icon, chosen: group == i, size: 36, fontSize: 19, id: "emoji.group.\(i)") { group = i }
                }
            }
            ScrollView {
                LazyVGrid(columns: Array(repeating: GridItem(.fixed(40), spacing: 2), count: 7), spacing: 2) {
                    ForEach(Array(emojiGroups[group].list.split(separator: " ").enumerated()), id: \.offset) { i, e in
                        EmojiKey(emoji: String(e), id: "emoji.\(group).\(i)") {
                            if once { SmPopups.shared.close() }
                            pick(String(e))
                        }
                    }
                }
            }
            .frame(width: 7 * 42, height: 220)
        }
    }
}

/**
 The field to write in, as the desktop's: the emoji at its left (all of them in a list), a rounded
 field ("Message everybody…"), Send at its right; :shortcode: and @name suggestions above it.
 */
struct ChatInputBar: View {
    let placeholder: String
    var compact = false
    var names: [String] = []
    var enabled = true
    let id: String
    let send: (String) -> Void
    @State private var text = ""
    @State private var emojiFrame = CGRect.zero
    @FocusState private var focused: Bool

    var body: some View {
        let hint = LinkPreview.suggestions(text)
        let query = mentionQuery
        let fits = query.map { q in Array(Set(names.filter { !$0.isEmpty && $0.lowercased().hasPrefix(q.lowercased()) })).sorted().prefix(6) } ?? []
        VStack(alignment: .leading, spacing: 6) {
            if !hint.codes.isEmpty {
                ScrollView(.horizontal, showsIndicators: false) {
                    HStack(spacing: 6) {
                        ForEach(hint.codes, id: \.self) { c in
                            Button { text = LinkPreview.choose(text, query: hint.query, emoji: c.emoji) } label: {
                                HStack(spacing: 5) {
                                    Text(c.emoji).font(.system(size: 16))
                                    Text(c.code).font(Ct.font(12, .semibold)).foregroundColor(Ct.textSoft)
                                }
                                .padding(.horizontal, 10).padding(.vertical, 5)
                                .background(Capsule().fill(Ct.raised))
                                .overlay(Capsule().stroke(Ct.lineStrong, lineWidth: 1))
                            }
                            .buttonStyle(.plain)
                        }
                    }
                }
            }
            if !fits.isEmpty {
                ScrollView(.horizontal, showsIndicators: false) {
                    HStack(spacing: 6) {
                        ForEach(Array(fits), id: \.self) { n in
                            PanelPill(text: "@\(n)", height: 30, id: "\(id).mention.\(n)") { mention(n) }
                        }
                    }
                }
            }
            HStack(spacing: 8) {
                if !compact {
                    EmojiKey(emoji: "😊", size: 44, fontSize: 22, id: "\(id).emoji", layer: 0) {
                        SmPopups.shared.show(from: emojiFrame, above: true, returnTo: "\(id).emoji") {
                            EmojiPickerView { e in text += e }
                        }
                    }
                    .globalFrame($emojiFrame)
                    .accessibilityLabel("Emoji")
                    // Closed (the host turned the chat off for us): nothing to write with
                    .disabled(!enabled)
                    .opacity(enabled ? 1 : 0.4)
                }
                TextField("", text: $text, prompt: Text(placeholder).foregroundColor(Ct.textDim))
                    .focused($focused)
                    .font(Ct.font(compact ? 13 : 14)).foregroundColor(Ct.text)
                    .submitLabel(.send).onSubmit(go)
                    .disabled(!enabled)
                    .padding(.horizontal, 12)
                    .frame(height: compact ? 40 : 44)
                    .background(RoundedRectangle(cornerRadius: 12).fill(Ct.field))
                    .overlay(RoundedRectangle(cornerRadius: 12).stroke(focused ? Ct.focus : Color.white.opacity(0.10), lineWidth: focused ? 2 : 1))
                    .onChange(of: text) { v in if v.count > 400 { text = String(v.prefix(400)) } }
                    .onChange(of: enabled) { on in
                        if !on {
                            text = ""
                            focused = false
                        }
                    }
                    .accessibilityLabel("Message to everybody")
                    .padFocus("\(id).field", radius: 12) { if enabled { focused = true } }
                let can = enabled && !text.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty
                Button(action: go) {
                    CtIcon(name: "send", color: can ? .white : Ct.textDim).frame(width: compact ? 15 : 18, height: compact ? 15 : 18)
                        .frame(width: compact ? 36 : 44, height: compact ? 36 : 44)
                        .background(RoundedRectangle(cornerRadius: compact ? 9 : 12).fill(can ? Ct.buttonFrom : Color.white.opacity(0.08)))
                }
                .buttonStyle(SmPress())
                .disabled(!can)
                .accessibilityLabel("Send")
                .padFocus("\(id).send", radius: compact ? 9 : 12, go)
            }
        }
    }

    /// The "@name" being typed at the end, without the "@"; nil while none is.
    private var mentionQuery: String? {
        guard let re = try? NSRegularExpression(pattern: "(^|\\s)@([\\p{L}\\p{N}_.-]{0,24})$"),
              let m = re.firstMatch(in: text, range: NSRange(text.startIndex..., in: text)),
              let r = Range(m.range(at: 2), in: text) else { return nil }
        return String(text[r])
    }

    private func mention(_ name: String) {
        guard let q = mentionQuery else { return }
        text = String(text.dropLast(q.count)) + name + " "
    }

    private func go() {
        let t = text.trimmingCharacters(in: .whitespacesAndNewlines)
        guard enabled, !t.isEmpty else { return }
        send(t)
        text = ""
    }
}

/// The chat of a room we joined or host (ChatSource), in its panel.
struct RoomChatView<Source: ChatSource>: View {
    @ObservedObject var source: Source
    var onClose: (() -> Void)?
    @State private var replyTo: ChatLine?
    /// Settings › Chat: Preview links I post.
    @AppStorage("chat_previews") private var previews = true
    @ObservedObject private var focus = PadFocus.shared

    private var you: Int { source.chatYou }
    private var players: [Player] { source.chatPlayers }

    var body: some View {
        let lines = source.chatLines
        let marks = source.chatMarks
        let myName = players.first { $0.slot == you }?.name ?? ""
        VStack(spacing: 0) {
            HStack(spacing: 10) {
                VStack(alignment: .leading, spacing: 1) {
                    Text("Chat").font(Ct.font(22, .heavy)).foregroundColor(Ct.text)
                    Text(players.isEmpty ? "Everybody who joins can read along"
                         : players.count == 1 ? "1 player in this session" : "\(players.count) players in this session")
                        .font(Ct.font(12)).foregroundColor(Ct.textSoft)
                }
                Spacer(minLength: 0)
                if let onClose {
                    CtIconButton(icon: "close", label: "Close", size: 44, action: onClose)
                        .keyboardShortcut(.cancelAction)
                        .padFocus("chat.close", radius: 14, onClose)
                }
            }
            .padding(.leading, 20).padding(.trailing, 12).padding(.vertical, 12)
            Rectangle().fill(Ct.line).frame(height: 1)
            ScrollViewReader { proxy in
                ScrollView {
                    LazyVStack(spacing: 0) {
                        ForEach(Array(lines.enumerated()), id: \.element.id) { i, m in
                            let before = i > 0 ? lines[i - 1] : nil
                            let mine = m.own || m.slot == you
                            let first = before == nil || before!.slot != m.slot || (m.time > 0 && before!.time > 0 && m.time - before!.time > 5 * 60_000)
                            ChatBubbleView(
                                m: m, mine: mine, first: first, writer: players.first(where: { $0.slot == m.slot }), pictures: source.chatPictures, you: you,
                                deleted: marks.deleted.contains(m.seq),
                                quote: m.reply != 0 ? lines.first(where: { $0.seq == m.reply }) : nil,
                                quoteGone: marks.deleted.contains(m.reply),
                                reactions: marks.reactions[m.seq] ?? [:],
                                readers: readers(lines, marks)[m.seq] ?? [],
                                mentionsMe: !mine && mentions(m.text, name: myName),
                                react: { e, on in source.chatReact(m.seq, e, on) },
                                reply: { replyTo = m },
                                delete: { source.chatDelete(m.seq) },
                                toQuote: { if let q = lines.first(where: { $0.seq == m.reply }) { withAnimation { proxy.scrollTo(q.id, anchor: .center) } } }
                            )
                            .id(m.id)
                        }
                        ForEach(source.chatPending) { p in
                            VStack(alignment: .trailing, spacing: 4) {
                                Text(p.text).font(Ct.font(14)).foregroundColor(Ct.text)
                                Text("Sending…").font(Ct.font(11)).foregroundColor(Ct.textDim)
                            }
                            .padding(.horizontal, 12).padding(.vertical, 8)
                            .background(RoundedRectangle(cornerRadius: 16).fill(Sm.brand.opacity(0.30)))
                            .overlay(RoundedRectangle(cornerRadius: 16).stroke(Sm.brand.opacity(0.45), lineWidth: 1))
                            .opacity(0.6)
                            .frame(maxWidth: .infinity, alignment: .trailing)
                            .padding(.top, 3).padding(.trailing, 6)
                            .id("pending-\(p.id)")
                        }
                    }
                    .padding(.horizontal, 10).padding(.vertical, 8)
                }
                .overlay {
                    if lines.isEmpty && source.chatPending.isEmpty {
                        VStack(spacing: 4) {
                            Text("No messages yet").font(Ct.font(15, .bold)).foregroundColor(Ct.text)
                            Text("Say hi! Links get a preview, and :fire: or :) turn into emoji.").font(Ct.font(13)).foregroundColor(Ct.textDim)
                                .multilineTextAlignment(.center)
                        }
                        .padding(24)
                        .allowsHitTesting(false)
                    }
                }
                .onAppear { scrollDown(proxy, lines) }
                .onChange(of: lines.count + source.chatPending.count) { _ in scrollDown(proxy, lines) }
                .onChange(of: focus.focused) { id in
                    guard let id, id.hasPrefix("chat.msg.") else { return }
                    let seq = String(id.dropFirst("chat.msg.".count))
                    if let m = lines.first(where: { "\($0.seq)" == seq }) { withAnimation(.easeOut(duration: 0.2)) { proxy.scrollTo(m.id) } }
                }
            }
            Rectangle().fill(Ct.line).frame(height: 1)
            VStack(alignment: .leading, spacing: 8) {
                if let r = replyTo {
                    HStack(spacing: 8) {
                        CtIcon(name: "reply", color: Sm.soft).frame(width: 15, height: 15)
                        VStack(alignment: .leading, spacing: 1) {
                            Text("Replying to \(r.own || r.slot == you ? "yourself" : r.name)").font(Ct.font(12, .bold)).foregroundColor(Sm.soft)
                            Text(r.text).font(Ct.font(12)).foregroundColor(Ct.textSoft).lineLimit(1)
                        }
                        Spacer(minLength: 0)
                        CtIconButton(icon: "close", label: "Don't reply", size: 34) { replyTo = nil }
                            .padFocus("chat.noreply", radius: 14) { replyTo = nil }
                    }
                    .padding(.leading, 10).padding(.trailing, 4).padding(.vertical, 4)
                    .background(RoundedRectangle(cornerRadius: 10).fill(Color.white.opacity(0.05)))
                }
                // The host turned the chat off for us: the field says so, closed
                let closed = source.chatClosed
                ChatInputBar(placeholder: !closed.isEmpty ? closed : players.count > 1 || players.isEmpty ? "Message everybody…" : "Chat works once somebody joins",
                             names: players.filter { $0.slot != you }.map(\.name), enabled: closed.isEmpty, id: "chat.big") { text in
                    source.chatSay(text, reply: replyTo?.seq ?? 0, previews: previews)
                    replyTo = nil
                }
            }
            .padding(12)
        }
        // Read, as everybody sees, while it is open
        .onAppear { if let last = lines.last { source.chatRead(last.seq) } }
        .onChange(of: lines.count) { _ in if let last = source.chatLines.last { source.chatRead(last.seq) } }
    }

    private func scrollDown(_ proxy: ScrollViewProxy, _ lines: [ChatLine]) {
        if let p = source.chatPending.last { proxy.scrollTo("pending-\(p.id)", anchor: .bottom) }
        else if let last = lines.last { proxy.scrollTo(last.id, anchor: .bottom) }
    }

    /// Whoever read up to a message and no further: their pictures under it.
    private func readers(_ lines: [ChatLine], _ marks: Marks) -> [Int: [Player]] {
        var out: [Int: [Player]] = [:]
        for (slot, seq) in marks.read where slot != you {
            guard let p = players.first(where: { $0.slot == slot }),
                  let at = lines.last(where: { $0.seq >= 1 && $0.seq <= seq && !marks.deleted.contains($0.seq) }) else { continue }
            out[at.seq, default: []].append(p)
        }
        return out
    }
}

/// The chat as a panel at the side of the game: 400 wide and the whole height on an iPad or a wide screen, the whole screen on an iPhone upright.
struct ChatSidePanel<Source: ChatSource>: View {
    @ObservedObject var source: Source
    let onClose: () -> Void
    @Environment(\.ctScreen) private var screen

    var body: some View {
        ZStack(alignment: .trailing) {
            Color.black.opacity(0.001).ignoresSafeArea().onTapGesture { onClose() }
            if screen.narrow {
                RoomChatView(source: source, onClose: onClose)
                    .background(Ct.card.ignoresSafeArea())
            } else {
                RoomChatView(source: source, onClose: onClose)
                    .background(RoundedRectangle(cornerRadius: 22).fill(Ct.card))
                    .overlay(RoundedRectangle(cornerRadius: 22).stroke(Sm.brand.opacity(0.45), lineWidth: 1))
                    .clipShape(RoundedRectangle(cornerRadius: 22))
                    .frame(width: 400)
                    .frame(maxHeight: .infinity)
                    .padding(12)
            }
        }
        .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .trailing)
        .transition(.move(edge: .trailing))
        .onAppear {
            PadFocus.shared.setBack(0) { onClose() }
            // With the controller: on the field, where A starts writing (the desktop's chat focuses its field)
            if PadFocus.shared.active { DispatchQueue.main.asyncAfter(deadline: .now() + 0.1) { PadFocus.shared.focus("chat.big.field") } }
        }
        .onDisappear { SmPopups.shared.close() }
    }
}

/// One message, as the desktop's ChatBubble.
private struct ChatBubbleView: View {
    let m: ChatLine
    let mine: Bool
    let first: Bool
    let writer: Player?
    let pictures: [String: Data]
    let you: Int
    let deleted: Bool
    let quote: ChatLine?
    let quoteGone: Bool
    let reactions: [String: [Int]]
    let readers: [Player]
    let mentionsMe: Bool
    let react: (String, Bool) -> Void
    let reply: () -> Void
    let delete: () -> Void
    let toQuote: () -> Void
    @State private var frame = CGRect.zero

    var body: some View {
        HStack(alignment: .top, spacing: 8) {
            if mine { Spacer(minLength: 40) } else {
                ZStack {
                    if first, let writer { AvatarView(player: writer, blobs: pictures, size: 30) }
                }
                .frame(width: 30, height: 30)
                .padding(.top, first ? 18 : 0)
                .padding(.leading, 2)
            }
            VStack(alignment: mine ? .trailing : .leading, spacing: 4) {
                if !mine && first {
                    HStack(spacing: 6) {
                        Text(m.name.isEmpty ? "Player \(m.slot + 1)" : m.name).font(Ct.font(12, .bold)).foregroundColor(Sm.slot(m.slot))
                        if writer?.host == true {
                            Text("HOST").font(Ct.font(8, .bold)).foregroundColor(.white).padding(.horizontal, 5).frame(height: 14)
                                .background(Capsule().fill(Sm.brand.opacity(0.8)))
                        }
                    }
                }
                bubble
                if !deleted && !reactions.isEmpty {
                    HStack(spacing: 4) {
                        ForEach(reactions.keys.sorted(), id: \.self) { e in
                            let slots = reactions[e] ?? []
                            let on = slots.contains(you)
                            Button { react(e, !on) } label: {
                                HStack(spacing: 4) {
                                    Text(e).font(.system(size: 13))
                                    Text("\(slots.count)").font(Ct.font(12, .bold)).foregroundColor(Ct.text)
                                }
                                .padding(.horizontal, 8).frame(height: 26)
                                .background(Capsule().fill(on ? Sm.brand.opacity(0.25) : Color.white.opacity(0.06)))
                                .overlay(Capsule().stroke(on ? Color(hex: 0xB18CFF).opacity(0.7) : Ct.line, lineWidth: 1))
                            }
                            .buttonStyle(SmPress())
                            .padFocus("chat.react.\(m.seq).\(e)") { react(e, !on) }
                        }
                    }
                }
                if !readers.isEmpty {
                    HStack(spacing: -4) {
                        ForEach(readers.prefix(6)) { p in AvatarView(player: p, blobs: pictures, size: 16) }
                    }
                }
            }
            if !mine { Spacer(minLength: 40) }
        }
        .padding(.top, first ? 8 : 3)
        .padding(.trailing, mine ? 4 : 0)
    }

    private var bubble: some View {
        let fill: Color = deleted ? Color.white.opacity(0.03) : mine ? Sm.brand.opacity(0.30) : mentionsMe ? Sm.brand.opacity(0.16) : Ct.cardHigh
        let edge: Color = deleted ? Ct.line : mentionsMe ? Color(hex: 0xB18CFF).opacity(0.85) : mine ? Sm.brand.opacity(0.45) : Ct.line
        return VStack(alignment: .leading, spacing: 6) {
            if deleted {
                Text("Message deleted").font(Ct.font(13).italic()).foregroundColor(Ct.textDim)
            } else {
                if let q = quote {
                    Button(action: toQuote) {
                        HStack(spacing: 7) {
                            RoundedRectangle(cornerRadius: 1.5).fill(Sm.slot(q.slot)).frame(width: 3, height: 30)
                            VStack(alignment: .leading, spacing: 1) {
                                Text(q.name.isEmpty ? "Player \(q.slot + 1)" : q.name).font(Ct.font(11, .bold)).foregroundColor(Sm.slot(q.slot)).lineLimit(1)
                                Text(quoteGone ? "Deleted message" : q.text).font(quoteGone ? Ct.font(12).italic() : Ct.font(12))
                                    .foregroundColor(Ct.text.opacity(0.75)).lineLimit(1)
                            }
                        }
                        .padding(.leading, 4).padding(.trailing, 8).padding(.vertical, 5)
                        .background(RoundedRectangle(cornerRadius: 8).fill(Color.white.opacity(0.06)))
                    }
                    .buttonStyle(.plain)
                }
                if !m.text.isEmpty { Text(m.text).font(Ct.font(14)).foregroundColor(Ct.text).fixedSize(horizontal: false, vertical: true) }
                if let e = m.embed, !(e.title.isEmpty && e.description.isEmpty && e.image.isEmpty) {
                    EmbedCard(embed: e, pictures: pictures, compact: true)
                }
                if m.time > 0 {
                    Text(Self.clock.string(from: Date(timeIntervalSince1970: Double(m.time) / 1000)))
                        .font(Ct.font(11)).foregroundColor(Ct.textDim)
                        .frame(maxWidth: mine ? .infinity : nil, alignment: .trailing)
                }
            }
        }
        .padding(.horizontal, 12).padding(.vertical, 8)
        .frame(maxWidth: 300, alignment: .leading)
        .fixedSize(horizontal: true, vertical: false)
        .background(RoundedRectangle(cornerRadius: 16).fill(fill))
        .overlay(RoundedRectangle(cornerRadius: 16).stroke(edge, lineWidth: mentionsMe && !deleted ? 1.5 : 1))
        .contentShape(RoundedRectangle(cornerRadius: 16))
        .globalFrame($frame)
        .onLongPressGesture { open() }
        .padFocus("chat.msg.\(m.seq)", radius: 16) { open() }
    }

    /// A time as this device says times (21:38, or 9:38 PM).
    private static let clock: DateFormatter = {
        let f = DateFormatter()
        f.dateStyle = .none
        f.timeStyle = .short
        return f
    }()

    /// The quick reactions, Reply and Delete, over the message.
    private func open() {
        guard !deleted, m.seq != 0 else { return }
        let anchor = frame
        let seq = m.seq
        SmPopups.shared.show(from: anchor, above: true, returnTo: "chat.msg.\(seq)") {
            HStack(spacing: 2) {
                ForEach(quickReactions, id: \.self) { e in
                    let on = (reactions[e] ?? []).contains(you)
                    EmojiKey(emoji: e, chosen: on, id: "quick.\(e)") {
                        SmPopups.shared.close()
                        react(e, !on)
                    }
                }
                EmojiKey(emoji: "+", fontSize: 20, id: "quick.more") {
                    SmPopups.shared.show(from: anchor, above: true, returnTo: "chat.msg.\(seq)") {
                        EmojiPickerView(once: true) { e in react(e, !(reactions[e] ?? []).contains(you)) }
                    }
                }
                .accessibilityLabel("More reactions")
            }
            SmMenuLine()
            SmEntry(text: "Reply", icon: "reply", id: "msg.reply", action: reply)
            if mine { SmEntry(text: "Delete", icon: "trash", danger: true, id: "msg.delete", action: delete) }
        }
    }
}
