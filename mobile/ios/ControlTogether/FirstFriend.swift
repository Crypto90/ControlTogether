// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// For whoever hosts, as the desktop's card (gui/src/qml/FirstFriendCard.qml): while nobody is here yet, the link
// to send; and when a friend found the room but the two routers could not connect, what helps, the easiest first
// (coplay/reachhelp.h, in the core's words). Over one's own console or game computer while it plays here
// (FirstFriendLayer, in RootView), and over the running room's card on the start page (This device, Just talk). It
// takes taps, never the keys or the controller.

import SwiftUI
import UIKit

/// One step of what helps, or of what there is to do: its title and a line about it (the core's HelpStep).
struct HelpStep: Equatable {
    let title: String
    let text: String

    /// The steps of a state's JSON ([{"title","text"}]).
    static func list(_ value: Any?) -> [HelpStep] {
        (value as? [[String: Any]] ?? []).map { HelpStep(title: $0["title"] as? String ?? "", text: $0["text"] as? String ?? "") }
    }

    /// How a port is opened on the router, step by step.
    static let portGuide = URL(string: "https://github.com/Crypto90/ControlTogether/blob/main/docs/open-a-port.md")!
}

/// What the card says now: nobody is here yet, or a friend could not get in.
enum FirstFriendNews { case waiting, failed }

/// Over the game: whether the controller on the screen is shown (the card then keeps to what it leaves free).
enum FirstFriendPlace { case touch, free }

/// ConsolePlayView says whether the card may be over the game now (nil: something else is in front, or nothing plays).
struct FirstFriendSpot: ViewModifier {
    @EnvironmentObject var model: AppModel
    let place: FirstFriendPlace?

    func body(content: Content) -> some View {
        content
            .onAppear { model.friendCard = place }
            .onChange(of: place) { model.friendCard = $0 }
            .onDisappear { model.friendCard = nil }
    }
}

/// The card over the game. Above the display on the game picture (HudLayer), which would draw its webcams over it;
/// not while that is being arranged.
struct FirstFriendLayer: View {
    @ObservedObject var host: HostShare
    let place: FirstFriendPlace
    let hud: HudWeb?
    /// The room's panel in the stream menu, which has the steps too (where there is no room for them over the game).
    let openMenu: () -> Void

    var body: some View {
        if let hud {
            UnlessArranging(web: hud) { card }
        } else {
            card
        }
    }

    @ViewBuilder private var card: some View {
        if let news = host.firstFriend {
            GeometryReader { geo in
                let room = Self.room(geo.size, geo.safeAreaInsets, touch: place == .touch, knocking: host.knocked != nil)
                FirstFriendCard(host: host, news: news, most: room.size, openMenu: openMenu)
                    .frame(width: room.width, height: room.height, alignment: .topTrailing)
                    .offset(x: room.minX, y: room.minY)
            }
        }
    }

    /**
     Where the card may be, inside the safe area (`size`): without the controller on the screen at the top right, under
     the note that somebody knocks. With it (TouchControls.swift, whose measures these are, on the whole screen) under the
     menu button, between the D-pad and the face buttons and above the sticks; where that is too narrow for words (an
     iPhone upright), the strip between the menu button and the D-pad.
     */
    static func room(_ size: CGSize, _ safe: EdgeInsets, touch: Bool, knocking: Bool) -> CGRect {
        if !touch {
            let top: CGFloat = knocking ? 72 : 12
            return CGRect(x: 12, y: top, width: max(0, size.width - 24), height: max(0, size.height - top - 12))
        }
        let w = size.width + safe.leading + safe.trailing
        let h = size.height + safe.top + safe.bottom
        let u = min(1, min(w, h) / 380)
        let top: CGFloat = 64 + 44 + 8 // the menu button, with a little air
        let left = max(8, 168 * u - safe.leading)
        let right = min(size.width - 8, w - 174 * u - safe.leading)
        if right - left >= 300 {
            return CGRect(x: left, y: top, width: right - left, height: max(0, h - 158 * u - safe.top - top))
        }
        return CGRect(x: 8, y: top, width: max(0, size.width - 16), height: max(0, h * 0.42 - 72 * u - safe.top - top))
    }
}

/// Not while the display on the game picture is being arranged or shows its options: it takes the touches then.
private struct UnlessArranging<Content: View>: View {
    @ObservedObject var web: HudWeb
    @ViewBuilder let content: () -> Content
    var body: some View { if !web.touching { content() } }
}

/// On the start page, over the card of the room that runs there (This device, Just talk).
struct FirstFriendInline: View {
    @ObservedObject var host: HostShare
    var body: some View {
        if let news = host.firstFriend { FirstFriendCard(host: host, news: news) }
    }
}

struct FirstFriendCard: View {
    @ObservedObject var host: HostShare
    let news: FirstFriendNews
    /// The room it has over the game; nil on the start page, which scrolls.
    var most: CGSize?
    var openMenu: () -> Void = {}
    @ObservedObject private var streamer = Streamer.shared
    @Environment(\.openURL) private var openURL
    @State private var copied = false
    @State private var sharing = false

    /// As the desktop's; with less around it; the title, what to press and the line about the internet; or without that line
    /// (the menu has the rest).
    private enum Size { case full, short, line, small }

    var body: some View {
        Group {
            if let most {
                // The largest that fits between the buttons
                ViewThatFits(in: .vertical) {
                    card(.full).frame(width: min(470, most.width))
                    card(.short).frame(width: min(470, most.width))
                    if news == .waiting && host.reachGood != nil { card(.line).frame(width: min(470, most.width)) }
                    card(.small).frame(width: min(470, most.width))
                }
            } else {
                card(.full)
            }
        }
        .sheet(isPresented: $sharing) { ShareSheet(items: [host.friendLink]) }
        .onChange(of: news) { _ in copied = false }
    }

    private func card(_ size: Size) -> some View {
        let shape = RoundedRectangle(cornerRadius: tight(size) ? 16 : 22, style: .continuous)
        return VStack(alignment: .leading, spacing: size == .full ? 12 : size == .short ? 9 : 6) {
            head(size)
            if news == .failed { failed(size) } else { waiting(size) }
        }
        .padding(size == .full ? 18 : size == .short ? 14 : 10)
        .frame(maxWidth: .infinity, alignment: .leading)
        .background(shape.fill(Color(red: 13 / 255, green: 11 / 255, blue: 32 / 255).opacity(0.96)))
        .overlay(shape.stroke(news == .failed ? Ct.wait.opacity(0.55) : Ct.lineStrong, lineWidth: 1))
        // A tap beside its buttons stays with the card: the game under it gets nothing
        .contentShape(shape)
        .onTapGesture {}
    }

    private func tight(_ size: Size) -> Bool { size == .small || size == .line }

    private func head(_ size: Size) -> some View {
        let subtitle = news == .failed ? "They found your room, but your two routers could not connect. Try these, easiest first:"
            : host.talk ? "This goes when your first friend is here." : "Keep playing. This goes when your first friend is here."
        return HStack(alignment: .top, spacing: 12) {
            VStack(alignment: .leading, spacing: 3) {
                Text(news == .failed ? "A friend could not get in" : "Your room is open: send the link")
                    .font(Ct.font(size == .full ? 19 : 16, .heavy)).foregroundColor(Ct.text)
                    .lineLimit(tight(size) ? 1 : nil).minimumScaleFactor(tight(size) ? 0.8 : 1)
                    .fixedSize(horizontal: false, vertical: true)
                if size == .full || (size == .short && news == .failed) {
                    Text(subtitle).font(Ct.font(size == .full ? 14 : 13)).foregroundColor(Ct.textSoft)
                        .fixedSize(horizontal: false, vertical: true)
                }
            }
            .frame(maxWidth: .infinity, alignment: .leading)
            Button { host.closeFirstFriend(news) } label: {
                CtIcon(name: "close", color: Ct.textSoft).frame(width: 13, height: 13)
                    .frame(width: tight(size) ? 26 : 32, height: tight(size) ? 26 : 32)
                    .background(Circle().fill(Color.white.opacity(0.06)))
                    .contentShape(Circle())
            }
            .buttonStyle(.plain)
            .accessibilityLabel("Close")
        }
    }

    // ---- nobody is here yet

    @ViewBuilder private func waiting(_ size: Size) -> some View {
        if tight(size) {
            // The code where it still fits beside them, as plain figures if need be; the menu has it too
            ViewThatFits(in: .horizontal) {
                HStack(spacing: 8) {
                    linkButtons
                    if !host.code.isEmpty { RoomCodeTiles(code: host.code, size: 11) }
                }
                HStack(spacing: 10) {
                    linkButtons
                    if !host.code.isEmpty {
                        Text(Streamer.hideCode(host.code)).font(Ct.font(12, .heavy).monospacedDigit()).foregroundColor(Ct.text).lineLimit(1).fixedSize()
                    }
                }
                HStack(spacing: 8) { linkButtons }
            }
            if size == .line, let good = host.reachGood { reach(good, small: true) }
        } else {
            Flow(spacing: 10) {
                linkButtons
                if !host.code.isEmpty {
                    HStack(spacing: 10) {
                        Text("or the code").font(Ct.font(13)).foregroundColor(Ct.textSoft).fixedSize()
                        RoomCodeTiles(code: host.code)
                    }
                    .frame(height: 34)
                }
            }
            if let good = host.reachGood { reach(good) }
        }
    }

    @ViewBuilder private var linkButtons: some View {
        Button { copy(host.friendLink) } label: {
            IconLabel(text: copied ? "Copied" : host.webLink.isEmpty ? "Copy invite" : "Copy link", icon: copied ? "check" : "copy")
        }
        .buttonStyle(PillButtonStyle(kind: "primary", small: true))
        .disabled(host.friendLink.isEmpty)
        Button { sharing = true } label: { IconLabel(text: "Share…", icon: "forward") }
            .buttonStyle(PillButtonStyle(kind: "ghost", small: true))
            .disabled(host.friendLink.isEmpty)
    }

    /// Whether friends over the internet get in, as far as the app can tell.
    private func reach(_ good: Bool, small: Bool = false) -> some View {
        HStack(alignment: .firstTextBaseline, spacing: 8) {
            Circle().fill(good ? Ct.good : Ct.wait).frame(width: 8, height: 8)
            Text(good ? "Friends over the internet can get in"
                 : "Some friends over the internet may not get in: " + (most == nil ? "the lines below say why" : "the stream menu says why"))
                .font(Ct.font(small ? 12 : 13, .bold)).foregroundColor(good ? Color(hex: 0x9FF0CC) : Color(hex: 0xFBD98C))
                .fixedSize(horizontal: false, vertical: true)
        }
    }

    // ---- one could not get in

    @ViewBuilder private func failed(_ size: Size) -> some View {
        if size == .small {
            HStack(spacing: 8) {
                // Both on one line, on the smallest screens too
                Button(action: openMenu) { Text("What helps").lineLimit(1).minimumScaleFactor(0.8) }
                    .buttonStyle(PillButtonStyle(kind: "ghost", small: true))
                messageButton("Copy a message")
            }
        } else {
            ForEach(Array(host.helpSteps.enumerated()), id: \.offset) { i, step in
                HelpStepRow(number: i + 1, step: step, amber: true)
            }
            Flow(spacing: 10) {
                messageButton("Copy a message for them")
                // Not where a port cannot help (no address of one's own on the internet)
                if host.helpSteps.count > 2 {
                    Button { openURL(HelpStep.portGuide) } label: { IconLabel(text: "How to open a port", trailing: "external") }
                        .buttonStyle(PillButtonStyle(kind: "ghost", small: true))
                }
            }
        }
    }

    private func messageButton(_ words: String) -> some View {
        Button { copy(host.helpMessage) } label: {
            IconLabel(text: copied ? "Copied" : words, icon: copied ? "check" : "copy").minimumScaleFactor(0.8)
        }
        .buttonStyle(PillButtonStyle(kind: "primary", small: true))
        .disabled(host.helpMessage.isEmpty)
    }

    private func copy(_ text: String) {
        UIPasteboard.general.string = text
        copied = true
        DispatchQueue.main.asyncAfter(deadline: .now() + 1.5) { copied = false }
    }
}

/// A step with its number in a circle: amber for what helps, the brand's colours for what there is to do.
struct HelpStepRow: View {
    let number: Int
    let step: HelpStep
    var amber = false

    var body: some View {
        HStack(alignment: .top, spacing: 12) {
            ZStack {
                Circle().fill(amber ? AnyShapeStyle(Ct.wait.opacity(0.16))
                              : AnyShapeStyle(LinearGradient(colors: [Color(hex: 0x8C52FF), Ct.brandTo], startPoint: .leading, endPoint: .trailing)))
                Text("\(number)").font(Ct.font(13, .heavy)).foregroundColor(amber ? Ct.wait : .white)
            }
            .frame(width: 26, height: 26)
            VStack(alignment: .leading, spacing: 1) {
                Text(step.title).font(Ct.font(14, .bold)).foregroundColor(Ct.text).fixedSize(horizontal: false, vertical: true)
                if !step.text.isEmpty {
                    Text(step.text).font(Ct.font(13)).foregroundColor(Ct.textSoft).fixedSize(horizontal: false, vertical: true)
                }
            }
            .padding(.top, step.text.isEmpty ? 4 : 0)
            .frame(maxWidth: .infinity, alignment: .leading)
        }
    }
}

/// A room code as three tiles of four digits, easy to read out loud, as the desktop's RoomCodeDigits; dots in streamer mode.
struct RoomCodeTiles: View {
    let code: String
    var size: CGFloat = 13
    @ObservedObject private var streamer = Streamer.shared

    var body: some View {
        let digits = Array(code.filter(\.isNumber))
        if digits.count == 12 {
            HStack(spacing: size * 0.4) {
                ForEach(0..<3, id: \.self) { i in
                    Text(streamer.on ? "••••" : String(digits[(i * 4)..<(i * 4 + 4)]))
                        .font(Ct.font(size, .heavy).monospacedDigit()).tracking(size * 0.12).foregroundColor(Ct.text)
                        .lineLimit(1).fixedSize()
                        .padding(.horizontal, size * 0.45).frame(height: size * 1.9)
                        .background(RoundedRectangle(cornerRadius: size * 0.57, style: .continuous).fill(Color(hex: 0x8C52FF).opacity(0.13)))
                        .overlay(RoundedRectangle(cornerRadius: size * 0.57, style: .continuous).stroke(Color(hex: 0xA77BFF).opacity(0.38), lineWidth: 1))
                }
            }
            .accessibilityElement(children: .ignore)
            .accessibilityLabel(streamer.on ? "Room code, hidden" : "Room code \(code)")
        }
    }
}

/// What helps a friend who could not get in, in the room's panel: each step in short, the message for them, how to open a port.
struct FriendOutHelp: View {
    @ObservedObject var host: HostShare
    @Environment(\.openURL) private var openURL
    @State private var copied = false

    var body: some View {
        VStack(alignment: .leading, spacing: 6) {
            Text("A friend could not get in. Try these, easiest first:").font(Ct.font(13, .bold)).foregroundColor(Color(hex: 0xFBD98C))
                .fixedSize(horizontal: false, vertical: true)
            ForEach(Array(host.helpSteps.enumerated()), id: \.offset) { i, step in
                (Text("\(i + 1). \(step.title) ").font(Ct.font(12, .bold)).foregroundColor(Ct.text)
                    + Text(step.text).font(Ct.font(12)).foregroundColor(Ct.textSoft))
                    .fixedSize(horizontal: false, vertical: true)
            }
            Flow(spacing: 8) {
                PanelPill(text: copied ? "Copied" : "Copy a message for them", icon: copied ? "check" : "copy", id: "host.helpmessage") {
                    UIPasteboard.general.string = host.helpMessage
                    copied = true
                    DispatchQueue.main.asyncAfter(deadline: .now() + 1.5) { copied = false }
                }
                if host.helpSteps.count > 2 {
                    PanelPill(text: "How to open a port", icon: "external", id: "host.helpport") { openURL(HelpStep.portGuide) }
                }
            }
        }
        .padding(12)
        .frame(maxWidth: .infinity, alignment: .leading)
        .background(RoundedRectangle(cornerRadius: 14).fill(Ct.wait.opacity(0.08)))
        .overlay(RoundedRectangle(cornerRadius: 14).stroke(Ct.wait.opacity(0.4), lineWidth: 1))
    }
}

/**
 The tests' pictures of the card over the game (mobile.yml): `--page friend-waiting` and `--page friend-failed` with the
 controller on the screen, with `-pad` behind them without it (one in hand). A made-up room over a made-up picture: no
 host and no network.
 */
struct FirstFriendTestView: View {
    static let wanted = GridTest.asked.hasPrefix("friend-")
    private static let failed = GridTest.asked.hasPrefix("friend-failed")
    private static let pad = GridTest.asked.hasSuffix("-pad")
    @StateObject private var host = HostShare(test: FirstFriendTestView.state)

    var body: some View {
        ZStack {
            LinearGradient(colors: [Color(hex: 0x1C2B4A), Color(hex: 0x3B5B52), Color(hex: 0x1A2420)], startPoint: .top, endPoint: .bottom).ignoresSafeArea()
            if !Self.pad {
                TouchControls(playstation: true) { _ in }.ignoresSafeArea()
                CtIconButton(icon: "more", label: "Menu", size: 44) {}
                    .frame(maxHeight: .infinity, alignment: .top).padding(.top, 64)
            }
            FirstFriendLayer(host: host, place: Self.pad ? .free : .touch, hud: nil, openMenu: {})
        }
    }

    private static var state: [String: Any] {
        let web = "https://play.controltogether.com/#AbCdEfGhIjKlMnOpQrStUv?n=Alex&c=ps5"
        var o: [String: Any] = [
            "players": [["slot": 0, "name": "Alex", "host": true] as [String: Any]],
            "invite": "controltogether://AbCdEfGhIjKlMnOpQrStUv", "web": web, "code": "1234 5678 9012", "meet": 2,
            "unreached": 0, "hadFriend": false,
        ]
        if failed {
            o["unreached"] = 1
            o["helpSteps"] = [
                ["title": "Are they on mobile data?", "text": "Home Wi-Fi usually works."],
                ["title": "Open two ports on your router", "text": "UDP 9410 and 9411 to this device. Your router did not do it by itself."],
                ["title": "Share through a relay", "text": "Then everybody gets in, whatever the routers do. The project's is for supporters."],
            ]
            o["helpMessage"] = "You found my room, but our two routers could not connect. If you are on mobile data, switch to your home Wi-Fi and open the link again: " + web
        }
        return o
    }
}
