// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The card after a good session, as the desktop's (gui/src/qml/SupportNotice.qml, Main.qml's supportNotice)
// and the page's (web/js/supportnotice.js): half an hour or more with somebody, as a guest or sharing to
// friends, at most once in 30 days for the whole app (not each setting set: "support_notice_shown" belongs
// to the installation, SettingSets.installation) and never to a supporter. Who played and for how long,
// that ControlTogether is free, and the ways to help side by side, each its own colour: a supporter, a
// controller skin, a gift for a friend; or Ko-fi once. It waits for the start page with nothing over it
// (not the session's own end screen, another question, the looks notice or a page), checked every 1.5 s.
//
// Who was there is gathered while the session runs (its list goes with it): AppModel.join and leave, the
// session's phase (its time runs from when it plays; Join again goes on with it), startSharing, startTalk
// and stopSharing, and this device's sharing (DeviceShare.host).

import Combine
import SwiftUI
import UIKit

/// Somebody who was in the session: their name and picture (as the room had it), and their controller as last seen
/// (PadLook, with a skin's file from the session), drawn in front of the picture; kept after it.
struct SupportPerson: Equatable {
    let name: String
    var picture: Data?
    var pad: PadLook?
    var skin: Data?
    /// Their nameplate on the evening's cards, "" for none.
    var plate = ""
}

/// A session over: how long it lasted and the others in it.
struct SupportVisit: Equatable {
    let minutes: Int
    let people: [SupportPerson]
}

/// How long a session lasted and who was in it, gathered while it runs.
final class SupportTally {
    private var startedAt: Date?
    /// It ended (the session's end screen): its time stops there, until it plays again (Join again).
    private var stoppedAt: Date?
    private var people: [SupportPerson] = []

    var running: Bool { startedAt != nil }
    /// Playing now (started, not stopped), and the others' names as the session lists them now (Bring your friends).
    var playing: Bool { startedAt != nil && stoppedAt == nil }
    private(set) var namesNow: [String] = []

    /// It plays (again): the time runs from the first time.
    func start(_ now: Date = Date()) {
        if startedAt == nil { startedAt = now }
        stoppedAt = nil
    }

    func stop(_ now: Date = Date()) {
        if startedAt != nil && stoppedAt == nil { stoppedAt = now }
    }

    /// The others as the session lists them now; each name once, a picture that came later added, their controller
    /// as last seen (a skin once its file is here: `skinFile` by its hash).
    func see(_ players: [Player], pictures: [String: Data], skinFile: (String) -> Data? = { _ in nil }) {
        namesNow = players.map { $0.name }.filter { !$0.isEmpty }
        for p in players where !p.name.isEmpty {
            let picture = p.avatar.isEmpty ? nil : pictures[p.avatar]
            let i: Int
            if let at = people.firstIndex(where: { $0.name == p.name }) {
                i = at
                if people[i].picture == nil, let picture { people[i].picture = picture }
            } else {
                people.append(SupportPerson(name: p.name, picture: picture))
                i = people.count - 1
            }
            if !p.plate.isEmpty { people[i].plate = p.plate }
            guard let pad = p.pad else { continue }
            let skin = pad.isSkin ? skinFile(p.skinHash) : nil
            if pad.isSkin && skin == nil { continue }
            people[i].pad = pad
            people[i].skin = skin
        }
    }

    /// The session over: its minutes and people (nil when it never played); the tally starts again empty.
    func end(_ now: Date = Date()) -> SupportVisit? {
        namesNow = []
        let from = startedAt
        let until = stoppedAt ?? now
        let seen = people
        startedAt = nil
        stoppedAt = nil
        people = []
        guard let from else { return nil }
        return SupportVisit(minutes: max(0, Int(until.timeIntervalSince(from) / 60)), people: seen)
    }
}

/// The card's words, as the desktop's and the page's.
enum SupportWords {
    private static func names(of people: [SupportPerson]) -> [String] { people.map(\.name).filter { !$0.isEmpty } }

    /// "Nova", "Nova and Leo", "Nova, Leo and Mia", "Nova, Leo, Mia and 3 others"; "" without names.
    static func names(_ people: [SupportPerson]) -> String {
        let n = names(of: people)
        if n.isEmpty { return "" }
        if n.count > 4 { return "\(n.prefix(3).joined(separator: ", ")) and \(n.count - 3) others" }
        if n.count == 1 { return n[0] }
        return "\(n.dropLast().joined(separator: ", ")) and \(n[n.count - 1])"
    }

    /// The gift, for whom was there: the first three by name.
    static func giftLine(_ people: [SupportPerson]) -> String {
        let n = names(of: people)
        if n.isEmpty { return "A skin or a look for a friend" }
        if n.count == 1 { return "A skin or a look for \(n[0])" }
        let k = min(n.count, 3)
        return "A skin or a look for \(n.prefix(k - 1).joined(separator: ", ")) or \(n[k - 1])"
    }

    /// "1 h 42 min", "35 min".
    static func duration(_ minutes: Int) -> String {
        minutes >= 60 ? "\(minutes / 60) h \(minutes % 60) min" : "\(max(1, minutes)) min"
    }

    static func kicker(_ visit: SupportVisit) -> String {
        let who = names(visit.people)
        return who.isEmpty ? duration(visit.minutes) : "\(duration(visit.minutes)) with \(who)"
    }
}

/// The sessions' tallies, the card that waits for the start page, and the card while it is up.
final class SupportNotice: ObservableObject {
    static let shared = SupportNotice()
    /// When the card last showed (seconds since 1970); the installation's, not a setting set's.
    static let shownKey = "support_notice_shown"
    static let minimumMinutes = 30
    static let every: TimeInterval = 30 * 24 * 3600
    static let kofi = URL(string: "https://ko-fi.com/crypto90")!
    /// The controller's layer of the card (PadFocus): over the start page, under the boxes over everything (8).
    static let padLayer = 7

    /// The card, while it is up.
    @Published private(set) var showing: SupportVisit?
    /// The evening's pictures the card offers ("See your game night"), taken when it shows.
    @Published private(set) var night: NightPending?
    var up: Bool { showing != nil }
    /// A good session's card, waiting for the start page.
    private(set) var waiting: SupportVisit?
    /// The start page has a page of its own over it (Join, Host, …; HomeView says so).
    var startPageCovered = false
    /// The tests' card (--page support): shown whenever it was last.
    private var test = false

    /// Bring your friends: every half minute of a session, who else is in it (AppModel hands it to the friends page).
    var onPlayed: (([String], Int) -> Void)?
    private lazy var playedTimer: Timer = Timer.scheduledTimer(withTimeInterval: 30, repeats: true) { [weak self] _ in
        guard let self else { return }
        for t in [self.guest, self.host, self.device] where t.playing && !t.namesNow.isEmpty {
            self.onPlayed?(t.namesNow, 30000)
        }
    }

    private let settings = AppSettings()
    private let guest = SupportTally()
    private let host = SupportTally()
    private let device = SupportTally()
    private var guestWatch: [AnyCancellable] = []
    private var hostWatch: AnyCancellable?
    private var deviceWatch: AnyCancellable?
    private var devicePlayers: AnyCancellable?

    private var supporter: Bool { !settings.validSupporterKey.isEmpty }

    /// Not in the last 30 days, never to a supporter.
    private func due(_ now: Date = Date()) -> Bool {
        if supporter { return false }
        let last = UserDefaults.standard.double(forKey: Self.shownKey)
        return last <= 0 || now.timeIntervalSince1970 - last >= Self.every
    }

    /// A session over: its card waits for the start page where it was long enough with somebody.
    private func ended(_ visit: SupportVisit?) {
        guard let visit, visit.minutes >= Self.minimumMinutes, !visit.people.isEmpty, due() else { return }
        waiting = visit
    }

    // ---- a friend's session (AppModel.join, leave)

    /// Joined: the time runs from when it plays, the others as its room lists them (their pictures as they come).
    func watch(guest s: Session) {
        _ = playedTimer
        // Your game night: its moments while it runs (GameNight.swift)
        GameNight.shared.watch(guest: s)
        guestWatch = [
            s.$phase.sink { [weak self] p in
                guard let self else { return }
                switch p {
                case .playing:
                    self.guest.start()
                    GameNight.shared.resume()
                case .ended, .failed:
                    self.guest.stop()
                    GameNight.shared.pause()
                default: break
                }
            },
            s.$room.combineLatest(s.$blobs).sink { [weak self, weak s] room, blobs in
                guard let self, let room else { return }
                self.guest.see(room.players.filter { $0.slot != room.you }, pictures: blobs) { s?.skinFile($0) }
            },
        ]
    }

    /// Left (Back, Leave, the host ended it, removed); Join again (`rejoining`) goes on with the same time and people.
    func guestLeft(rejoining: Bool = false) {
        guestWatch = []
        if rejoining {
            GameNight.shared.pause()
            return
        }
        let visit = guest.end()
        GameNight.shared.end(visit)
        ended(visit)
    }

    // ---- sharing to friends (AppModel.startSharing, startTalk, stopSharing)

    func watch(host h: HostShare) {
        _ = playedTimer
        host.start()
        GameNight.shared.watch(host: h)
        hostWatch = h.$players.combineLatest(h.$pictures).sink { [weak self, weak h] players, pictures in
            self?.host.see(players.filter { !$0.host }, pictures: pictures) { h?.skinFile($0) }
        }
    }

    func hostLeft() {
        hostWatch = nil
        let visit = host.end()
        GameNight.shared.end(visit)
        ended(visit)
    }

    /// This device's screen shared (the broadcast extension's room, DeviceShare.host): from when it runs until it ends.
    func watch(device d: DeviceShare) {
        deviceWatch = d.$host.sink { [weak self] h in
            guard let self else { return }
            if let h {
                guard !self.device.running else { return }
                self.device.start()
                self.devicePlayers = h.$players.combineLatest(h.$pictures).sink { [weak self, weak h] players, pictures in
                    self?.device.see(players.filter { !$0.host }, pictures: pictures) { h?.skinFile($0) }
                }
            } else if self.device.running {
                self.devicePlayers = nil
                self.ended(self.device.end())
            }
        }
    }

    // ---- the card

    /// The start page is free (SupportNoticeLayer): the card shows, and counts as shown from now.
    func show() {
        guard let visit = waiting, showing == nil else { return }
        waiting = nil
        guard test || due() else { return }
        if !test { UserDefaults.standard.set(Date().timeIntervalSince1970, forKey: Self.shownKey) }
        test = false
        night = GameNight.shared.takeForCard()
        showing = visit
    }

    /// Closed: the evening's pictures it did not open go back to waiting (the note offers them).
    func close() {
        showing = nil
        if let n = night { GameNight.shared.putBack(n) }
        night = nil
    }

    /// "See your game night": the card closes, the sheet opens.
    func openNight() {
        guard let n = night else { return }
        night = nil
        showing = nil
        GameNight.shared.open(n)
    }

    /// The tests' card (--page support): three made-up friends, 1 h 42 min, each with their controller (free colours on the
    /// three shapes; a skin needs a file from a session).
    func showTest() {
        test = true
        waiting = SupportVisit(minutes: 102, people: [
            SupportPerson(name: "Nova", pad: PadLook.colour("PS5 (cosmic red)", own: "", shape: "ds")),
            SupportPerson(name: "Leo", pad: PadLook.colour("PS5 (starlight blue)", own: "Xbox (electric volt)", shape: "xb")),
            SupportPerson(name: "Mia", pad: PadLook.colour("PS5 (nova pink)", own: "PS4 (gold)", shape: "ds4")),
        ])
    }
}

extension AppModel {
    /// The start page with nothing over it and the app in front: no session (nor its end screen), shared room, page,
    /// question or the looks notice; read at each check of SupportNoticeLayer.
    var startPageFree: Bool {
        if session != nil || consoleSession != nil || hostShare != nil || deviceShare.host != nil || deviceShare.asking || queueWait != nil { return false }
        if settingsOpen || looks != nil || keysWeb != nil || clipsWeb != nil || introOpen || friendsOpen || switchAsk { return false }
        if registering != nil || pairingComputer != nil || sharesFor != nil || ownInfo != nil { return false }
        if LiveStream.shared.settingsPage != nil || LooksNotice.shared.showing || !DialogCenter.shared.items.isEmpty { return false }
        return !SupportNotice.shared.startPageCovered && UIApplication.shared.applicationState == .active
    }
}

/// Where a way to help leads.
enum SupportWay: CaseIterable {
    case supporter, skins, gift

    var icon: String { self == .supporter ? "heart" : self == .skins ? "gamepad" : "gift" }
    var title: String { self == .supporter ? "Supporter" : self == .skins ? "A controller skin" : "A gift" }
    /// Each its own colour, the same size: none is the one to pick.
    var tint: Color {
        switch self {
        case .supporter: return Color(red: 1, green: 107 / 255, blue: 140 / 255)
        case .skins: return Color(red: 140 / 255, green: 82 / 255, blue: 1)
        case .gift: return Color(red: 1, green: 184 / 255, blue: 77 / 255)
        }
    }
    var ink: Color { self == .supporter ? Color(hex: 0xFFB3C4) : self == .skins ? Color(hex: 0xCDB6FF) : Color(hex: 0xFFD59A) }
    var padId: String { "support.\(self)" }

    func line(_ people: [SupportPerson]) -> String {
        switch self {
        case .supporter: return "4 € a month, everything included"
        case .skins: return "From 3 €, yours for good"
        case .gift: return SupportWords.giftLine(people)
        }
    }
}

/// The card over the start page while it is up; every 1.5 s, while one waits, whether it may show now.
struct SupportNoticeLayer: View {
    @EnvironmentObject var model: AppModel
    @ObservedObject private var notice = SupportNotice.shared
    @Environment(\.openURL) private var openURL
    /// The start page with nothing over it, read at each check.
    let allowed: () -> Bool
    // Kept once (a new one with each drawing of RootView would start its 1.5 s again)
    @State private var tick = Timer.publish(every: 1.5, on: .main, in: .common).autoconnect()

    var body: some View {
        ZStack {
            Color.clear.frame(width: 0, height: 0)
                .onReceive(tick) { _ in
                    if notice.waiting != nil && notice.showing == nil && allowed() { notice.show() }
                }
            if let visit = notice.showing {
                CtDialogLayer(spec: spec(visit), padLayer: SupportNotice.padLayer) {
                    SupportCardBody(visit: visit, go: go, night: openNight)
                }
            }
        }
    }

    /// "See your game night" where the card has the evening's pictures.
    private var openNight: (() -> Void)? {
        guard notice.night != nil else { return nil }
        return { notice.openNight() }
    }

    private func spec(_ visit: SupportVisit) -> DialogSpec {
        var s = DialogSpec(title: "Hope you had a good time together", kind: .app, kicker: SupportWords.kicker(visit), size: .medium,
                           primary: "Open Ko-fi", onPrimary: { go(.supporter) },
                           secondary: "Not now", onSecondary: { notice.close() })
        s.bodyBesideBadge = false
        s.kickerColor = Color(hex: 0xFFB3C4)
        s.glow = Color(red: 1, green: 0.42, blue: 0.55).opacity(0.26)
        s.kickerLines = 2
        return s
    }

    /// One of the ways chosen: the card closes and its place opens (Ko-fi, Settings › Controller skins, Friends).
    private func go(_ way: SupportWay) {
        notice.close()
        switch way {
        case .supporter: openURL(SupportNotice.kofi)
        case .skins: model.openSettings(at: "skins")
        case .gift: model.openFriends()
        }
    }
}

/// The card's body: who was there, that it is free, the ways to help.
private struct SupportCardBody: View {
    let visit: SupportVisit
    let go: (SupportWay) -> Void
    /// The evening's pictures (GameNight.swift) where there are some: "See your game night" under the ways.
    var night: (() -> Void)? = nil
    @Environment(\.ctScreen) private var screen

    var body: some View {
        // The card's inner width as DialogCard reckons it (medium, never wider than the screen less 16 a side): the
        // ways side by side where each gets 126 or more, else one under the other (an iPhone upright)
        let inner = max(260, min(DialogSize.medium.width, screen.width - 32)) - 48
        let row = inner >= 3 * 126 + 2 * 10
        VStack(alignment: .leading, spacing: 14) {
            // Who was there: their pictures side by side, a little over each other; with their controllers (the page's
            // .support-who), a little apart, each one's controller in front of their picture
            if !visit.people.isEmpty {
                let pads = visit.people.prefix(5).contains { $0.pad != nil }
                HStack(spacing: pads ? 30 : -10) {
                    ForEach(Array(visit.people.prefix(5).enumerated()), id: \.offset) { _, p in
                        SupportFace(person: p)
                            .overlay(alignment: .bottomTrailing) {
                                if pads { PadImage(pad: p.pad, width: 38, tilt: -10, skin: p.skin, shadow: 3).offset(x: 20, y: 8) }
                            }
                    }
                }
                // (the controllers reach 8 into the space under the row: the card keeps its height on a short screen)
            }
            Text("Free and without ads, and it stays that way. Every bit of support keeps it going, once or every month:")
                .font(Ct.font(15)).foregroundColor(Ct.textSoft).lineSpacing(4).fixedSize(horizontal: false, vertical: true)
            if row {
                HStack(alignment: .top, spacing: 10) {
                    ForEach(SupportWay.allCases, id: \.self) { way in
                        SupportWayTile(way: way, line: way.line(visit.people), row: true) { go(way) }
                    }
                }
                .fixedSize(horizontal: false, vertical: true) // the same height, the tallest one's
            } else {
                VStack(spacing: 8) {
                    ForEach(SupportWay.allCases, id: \.self) { way in
                        SupportWayTile(way: way, line: way.line(visit.people), row: false) { go(way) }
                    }
                }
            }
            // The evening's pictures, as the page's card offers them
            if let night {
                Button("See your game night", action: night)
                    .buttonStyle(CtButtonStyle(primary: false, h: 16, v: 8))
                    .padFocus("support.night", layer: SupportNotice.padLayer, radius: 999, night)
            }
        }
    }
}

/// A picture of somebody who was there, as the room draws them (AvatarView): theirs, or their first letter; a ring in
/// the card's colour, so that the next one sits a little over it.
private struct SupportFace: View {
    let person: SupportPerson
    var size: CGFloat = 44

    var body: some View {
        let ring: CGFloat = 3
        ZStack {
            Circle().fill(Ct.raised)
            if let data = person.picture, let image = UIImage(others: data) {
                Image(uiImage: image).resizable().scaledToFill()
            } else {
                Text(String(person.name.prefix(1)).uppercased()).font(Ct.font(16, .bold)).foregroundColor(.white)
            }
        }
        .frame(width: size - 2 * ring, height: size - 2 * ring)
        .clipShape(Circle())
        .padding(ring)
        .background(Circle().fill(Ct.card))
        .accessibilityLabel(person.name)
    }
}

/// One way to help: its icon in a circle of its colour, the title and its line; brighter while pressed or lit by the
/// controller (PadFocus, with the desktop's ring).
private struct SupportWayTile: View {
    let way: SupportWay
    let line: String
    /// Side by side (the icon over the words), or one under the other (the icon at the left).
    let row: Bool
    let action: () -> Void
    @ObservedObject private var focus = PadFocus.shared

    var body: some View {
        Button(action: action) {
            if row {
                VStack(alignment: .leading, spacing: 6) {
                    icon
                    title
                    words.lineLimit(3)
                }
                .padding(14)
                .frame(maxWidth: .infinity, minHeight: 128, maxHeight: .infinity, alignment: .topLeading)
            } else {
                HStack(spacing: 12) {
                    icon
                    VStack(alignment: .leading, spacing: 2) {
                        title
                        words.lineLimit(2)
                    }
                    Spacer(minLength: 0)
                }
                .padding(.horizontal, 14).padding(.vertical, 12)
                .frame(maxWidth: .infinity, alignment: .leading)
            }
        }
        .buttonStyle(SupportTileStyle(tint: way.tint, lit: focus.focused == way.padId))
        .padFocus(way.padId, layer: SupportNotice.padLayer, radius: 16, action)
    }

    private var icon: some View {
        ZStack {
            Circle().fill(way.tint.opacity(0.2))
            CtIcon(name: way.icon, color: way.ink).frame(width: 18, height: 18)
        }
        .frame(width: 34, height: 34)
    }

    private var title: some View {
        Text(way.title).font(Ct.font(14, .bold)).foregroundColor(Ct.text).lineLimit(1).minimumScaleFactor(0.85)
    }

    private var words: some View {
        Text(line).font(Ct.font(12)).foregroundColor(Ct.textSoft).lineSpacing(2).fixedSize(horizontal: false, vertical: true)
    }
}

/// A tile's ground and edge in its own colour; brighter while pressed or lit.
private struct SupportTileStyle: ButtonStyle {
    let tint: Color
    let lit: Bool

    func makeBody(configuration: Configuration) -> some View {
        let shape = RoundedRectangle(cornerRadius: 16, style: .continuous)
        let bright = configuration.isPressed || lit
        return configuration.label
            .background(shape.fill(tint.opacity(bright ? 0.17 : 0.09)))
            .overlay(shape.stroke(tint.opacity(bright ? 0.55 : 0.28), lineWidth: 1))
            .contentShape(shape)
    }
}
