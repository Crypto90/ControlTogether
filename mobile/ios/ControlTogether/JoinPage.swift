// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Join, as the desktop's one page (gui/src/qml/JoinDialog.qml) and the Android app's (ui/JoinPage.kt):
// the invite or room code in the title bar like an address, with Paste and Join; who invites, as the
// link says; waiting for the host inside the page, with Cancel. Under it Find a room and You join as at
// the left from 900 pt, Recent sessions and the public rooms at the right; one under the other below
// 900. Join… opens it at the invite, Browse public rooms at the rooms (in the search). On an iPhone and
// a short window the filters fold away behind Filters.

import GameController
import SwiftUI
import UIKit

struct JoinPage: View {
    @EnvironmentObject var model: AppModel
    @Environment(\.ctScreen) private var screen
    /// Where it starts: at the invite, or at the public rooms (in the search).
    let atRooms: Bool
    /// What the field starts with (a link that came during a session).
    var startText = ""
    /// You join as › Change…: your name and picture.
    let changeProfile: () -> Void
    let close: () -> Void
    @State private var text = ""
    @State private var error = ""
    @State private var busy = false
    /// The room being joined from the list, for what is said while waiting.
    @State private var joiningTitle = ""
    @StateObject private var filters = RoomFilters()
    @StateObject private var list = RoomsList()
    @FocusState private var inviteFocused: Bool
    @FocusState private var searchFocused: Bool
    @ObservedObject private var streamer = Streamer.shared

    private var joining: JoinWait? { model.joinWait }

    var body: some View {
        let host = inviteHost(text)
        let inline = screen.width >= 760 || (screen.short && screen.width >= 600)
        PageFrame(title: "Join a session", back: close, bar: {
            if inline {
                TitleRow(title: "Join a session", back: close) { addressBar }
            } else {
                TitleRow(title: "Join a session", back: close)
                addressBar.padding(.top, 10)
            }
            // Who invites, as the link says (the page's invite card says the same): "Crypto90 invites you to play on a PS5"
            let waitHere = joining != nil && !(list.all ?? []).contains { $0.invite == joining?.invite }
            if !host.name.isEmpty && !waitHere { inviteFrom(host.name, host.console) }
            if waitHere, let j = joining {
                let who = joiningTitle.isEmpty ? host.name : joiningTitle
                NoteBox(text: !j.waiting ? "Looking for the host…"
                        : !joiningTitle.isEmpty ? "Waiting for the host of “\(joiningTitle)” to let you in…"
                        : !who.isEmpty ? "Waiting for \(who) to let you in…" : "Waiting for the host to let you in…",
                        tone: .wait, leading: { DotPulse(color: Ct.wait) },
                        trailing: { Button("Cancel") { model.cancelJoin() }.buttonStyle(PillButtonStyle(kind: "ghost", small: true)) })
                    .padding(.top, 10)
            }
            let why = error.isEmpty ? model.joinProblem : error
            if !why.isEmpty && joining == nil { NoteBox(text: why, tone: .bad).padding(.top, 10) }
        }) {
            GeometryReader { geo in
                let gutter = pageGutter(screen)
                let inner = max(0, min(geo.size.width - gutter * 2, 1336))
                let folded = screen.narrow || screen.short
                if screen.twoColumns {
                    // Find a room and You join as stay in view while the rooms scroll past (the desktop's sticky aside)
                    let aside = min(300, max(260, inner * 0.26))
                    HStack(alignment: .top, spacing: 24) {
                        ScrollView {
                            VStack(spacing: 14) {
                                FindRoomCard(filters: filters, folded: folded, searchFocus: $searchFocused)
                                youJoinAs
                            }
                            .padding(.top, 20).padding(.bottom, 24)
                        }
                        .frame(width: aside)
                        ScrollView {
                            rooms.padding(.top, 20).padding(.bottom, 24)
                        }
                    }
                    .frame(width: inner)
                    .frame(maxWidth: .infinity)
                } else {
                    ScrollView {
                        VStack(spacing: 24) {
                            // Side by side from 600 (and on a short screen from 520: the rooms come sooner)
                            if inner >= 600 || (screen.short && inner >= 520) {
                                HStack(alignment: .top, spacing: 14) {
                                    FindRoomCard(filters: filters, folded: folded, searchFocus: $searchFocused)
                                    youJoinAs
                                }
                            } else {
                                VStack(spacing: 14) {
                                    FindRoomCard(filters: filters, folded: folded, searchFocus: $searchFocused)
                                    youJoinAs
                                }
                            }
                            rooms
                        }
                        .frame(width: inner)
                        .frame(maxWidth: .infinity)
                        .padding(.top, screen.short ? 12 : 20).padding(.bottom, 24)
                    }
                }
            }
        }
        .onAppear {
            if text.isEmpty { text = startText.isEmpty ? JoinTest.text : startText }
            // A keyboard: the invite field (or the search) has the focus at once, as on the desktop
            if GCKeyboardThere.now { if atRooms { searchFocused = true } else { inviteFocused = true } }
        }
    }

    private var rooms: some View {
        VStack(alignment: .leading, spacing: 0) {
            RecentSessionsSection(joining: joining) { join($0) }
            PublicRoomsList(list: list, filters: filters, joining: joining, join: { r in join(r.invite, title: r.title.isEmpty ? "\(r.host)'s room" : r.title) },
                            cancel: { model.cancelJoin() })
        }
    }

    /// The invite field, as the desktop's: like an address bar, the link's icon in front, Paste and Join inside it.
    private var addressBar: some View {
        HStack(spacing: 10) {
            CtIcon(name: "link", color: Ct.headingSoft).frame(width: 18, height: 18)
            PageField(placeholder: "Paste an invite or room link, or type a room code", text: $text, height: 48, hidden: streamer.on, bare: true,
                      size: 15, submit: .go, go: { join(text) }, focus: $inviteFocused)
                .onChange(of: text) { _ in error = ""; model.joinProblem = "" }
            // While the field is empty (then Join has the room, as on the desktop)
            if text.isEmpty {
                Button("Paste") {
                    if let s = UIPasteboard.general.string?.trimmingCharacters(in: .whitespacesAndNewlines), !s.isEmpty { text = s }
                }
                .buttonStyle(PillButtonStyle(kind: "ghost", small: true))
            }
            Button(busy || joining != nil ? "Connecting…" : "Join") { join(text) }
                .buttonStyle(PillButtonStyle(kind: "primary"))
                .frame(height: 40)
                .disabled(busy || joining != nil || text.trimmingCharacters(in: .whitespaces).isEmpty)
        }
        .padding(.leading, 16).padding(.trailing, 6)
        .frame(height: 52)
        .background(RoundedRectangle(cornerRadius: 16, style: .continuous).fill(Ct.card))
        .overlay(RoundedRectangle(cornerRadius: 16, style: .continuous)
            .stroke(inviteFocused ? Ct.focus : Ct.heading.opacity(0.4), lineWidth: inviteFocused ? 2 : 1))
        .padding(4)
        .overlay(RoundedRectangle(cornerRadius: 20, style: .continuous).stroke(Ct.heading.opacity(0.08), lineWidth: 4))
    }

    /// "Alex invites you to play on a PS5", as the desktop's line under the invite.
    private func inviteFrom(_ name: String, _ console: String) -> some View {
        let whereWords = ["ps5": "on a PS5", "ps4": "on a PS4", "xbox": "on an Xbox", "pc": "on a computer"][console] ?? ""
        return HStack(spacing: 10) {
            ZStack {
                Circle().fill(LinearGradient(colors: [Color(hex: 0x8C52FF), Ct.brandTo], startPoint: .leading, endPoint: .trailing))
                Text(String(name.prefix(1)).uppercased()).font(Ct.font(14, .heavy)).foregroundColor(.white)
            }
            .frame(width: 30, height: 30)
            Text(whereWords.isEmpty ? "\(name) invites you to play" : "\(name) invites you to play \(whereWords)")
                .font(Ct.font(14, .bold)).foregroundColor(Ct.text).lineLimit(1)
        }
        .padding(.top, 10).padding(.leading, 4)
    }

    /// You join as, as the desktop's: your picture and name, Change…, With my controller only.
    private var youJoinAs: some View {
        PageCard {
            SectionLabel(text: "You join as")
            HStack(spacing: 12) {
                ZStack {
                    Circle().fill(Ct.raised)
                    if let data = model.avatar, let image = UIImage(data: data) {
                        Image(uiImage: image).resizable().scaledToFill()
                    } else {
                        Text(String(model.name.prefix(1)).uppercased()).font(Ct.font(17, .bold)).foregroundColor(Ct.text)
                    }
                }
                .frame(width: 44, height: 44).clipShape(Circle())
                Text(model.name.isEmpty ? "Player" : model.name).font(Ct.font(16, .heavy)).foregroundColor(Ct.text).lineLimit(1)
                    .frame(maxWidth: .infinity, alignment: .leading)
                Button("Change…", action: changeProfile).buttonStyle(PillButtonStyle(kind: "ghost", small: true))
            }
            .padding(.top, 12)
            ControllerOnlyRow()
        }
    }

    private func join(_ input: String, title: String = "") {
        let t = input.trimmingCharacters(in: .whitespacesAndNewlines)
        error = ""
        model.joinProblem = ""
        joiningTitle = title
        if t.isEmpty {
            error = "Paste the invite your friend sent you, or type the twelve digits of their room code."
        } else if !ViewerQueues.idIn(t).isEmpty {
            // A streamer's viewer queue without a room link: in line at once, on its own page
            model.openQueue(ViewerQueues.idIn(t), link: "")
            close()
        } else if Rooms.isRoomCode(t) {
            busy = true
            Task {
                do {
                    let invite = try await Rooms.resolve(code: t, base: AppOptions.roomsUrl ?? "")
                    busy = false
                    model.join(invite, fromPage: true)
                } catch {
                    busy = false
                    self.error = error.localizedDescription
                }
            }
        } else if !RoomLinks.nameIn(t).isEmpty {
            // A supporter's room link: where it leads right now (as the desktop's Join, before an invite)
            busy = true
            let name = RoomLinks.nameIn(t)
            Task {
                do {
                    let target = try await RoomLinks.lookup(name: name)
                    busy = false
                    switch target {
                    case .invite(let invite):
                        // Joined by the link, so that Recent sessions keep it (it leads to whatever its owner hosts then)
                        model.join(invite, remembered: t, fromPage: true)
                    case .queue(let id):
                        // Its streamer's viewer queue is on: in line first, on its own page
                        model.openQueue(id, link: t)
                        close()
                    }
                } catch {
                    busy = false
                    self.error = error.localizedDescription
                }
            }
        } else if Rooms.isInvite(t) {
            model.join(t, fromPage: true)
        } else {
            error = "That is neither an invite link nor a room code (twelve digits)."
        }
    }
}

/// With my controller only: the row is what one presses.
private struct ControllerOnlyRow: View {
    @State private var on = AppOptions.controllerOnly
    var body: some View {
        Button { on.toggle(); AppOptions.controllerOnly = on } label: {
            HStack(spacing: 12) {
                VStack(alignment: .leading, spacing: 2) {
                    Text("With my controller only").font(Ct.font(14, .heavy)).foregroundColor(Ct.text)
                    Text("No picture or sound: I sit in front of the same TV").font(Ct.font(12)).foregroundColor(Ct.textDim)
                        .fixedSize(horizontal: false, vertical: true)
                }
                .frame(maxWidth: .infinity, alignment: .leading)
                ToggleKnob(on: on)
            }
            .padding(.vertical, 6).padding(.horizontal, 4)
            .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .padding(.top, 12)
        .accessibilityValue(on ? "On" : "Off")
    }
}

/**
 Who invites, as the link says ("…#KEY?n=Crypto90&c=ps5", written by the host's app since 0.8.1; the
 desktop's JoinDialog hostOf and the page's web/js/meet.js read it the same way): a name and a console,
 or empty. Only ever shown as plain text.
 */
func inviteHost(_ text: String) -> (name: String, console: String) {
    let s = text.trimmingCharacters(in: .whitespacesAndNewlines)
    guard let hash = s.lastIndex(of: "#") else { return ("", "") }
    let after = s[s.index(after: hash)...]
    guard let start = after.firstIndex(where: { $0 == "?" || $0 == "&" }) else { return ("", "") }
    var name = ""
    var console = ""
    for part in after[after.index(after: start)...].split(separator: "&") {
        guard part.hasPrefix("n=") || part.hasPrefix("c=") else { continue }
        let raw = String(part.dropFirst(2))
        let value = raw.removingPercentEncoding ?? raw
        if part.hasPrefix("n=") {
            var words = value.replacingOccurrences(of: "[\\s\\u00a0\\u3000\\u2000-\\u200a]+", with: " ", options: .regularExpression)
            words = words.replacingOccurrences(of: "[\\u0000-\\u001f\\u007f-\\u009f\\u061c\\u200e\\u200f\\u202a-\\u202e\\u2066-\\u2069\\ufeff]",
                                               with: "", options: .regularExpression)
            words = words.replacingOccurrences(of: " +", with: " ", options: .regularExpression).trimmingCharacters(in: .whitespaces)
            name = String(String.UnicodeScalarView(words.unicodeScalars.prefix(32))).trimmingCharacters(in: .whitespaces)
        } else if ["ps5", "ps4", "pc", "xbox"].contains(value) {
            console = value
        }
    }
    return (name, console)
}

extension JoinTest {
    /// What the field shows at first (the invite's preview in the simulator's pictures).
    static var text: String {
        guard let i = CommandLine.arguments.firstIndex(of: "--join-text"), i + 1 < CommandLine.arguments.count else { return "" }
        return CommandLine.arguments[i + 1]
    }
}

/// A keyboard is there: the page's first field takes the focus at once, as on the desktop (without one the on-screen keyboard would cover the page).
enum GCKeyboardThere {
    static var now: Bool { GCKeyboard.coalesced != nil }
}
