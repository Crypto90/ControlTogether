// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Your game night (docs/supporters.md "Your game night"), as the desktop's and the page's (web/js/gamenight.js): while
// a friend's session or sharing from here runs, its best moments by coplay's rule (the core's ct_night_*), each with a
// picture of the game; when the evening was a good one (as the card after it counts: half an hour or more with
// somebody) its pictures to keep or to share: the evening, the evening in numbers, its best three moments, and the
// others under More moments, drawn by the page (PadPictures.card). The card after a good session offers them ("See
// your game night"), else a note on the start page. Everything stays on the device until it is saved or shared. One
// night for the evening: Join again goes on with it. SupportNotice says when a session starts and ends.
//
// The picture of a moment: the screen's own layer decodes the game, so a key frame is asked for at a moment and
// decoded on its own (Session.still), at most one every 20 seconds (moments close together share it). It shows the
// moment a little after it, where the desktop and the page take it from just before.

import CTCore
import SwiftUI
import UIKit

/// A moment of the evening with its picture (JPEG) and its words ("Nova lost it").
struct NightMoment: Equatable {
    let kind: String
    let minute: Int
    let words: String
    let jpeg: Data
}

/// A good evening's pictures to offer: everybody (oneself added when shown), the moments, the numbers, the game.
struct NightPending: Equatable {
    let minutes: Int
    let people: [SupportPerson]
    let moments: [NightMoment]
    /// The evening in numbers as ctPad.card takes them (JSON), or nil.
    let numbers: String?
    let gameJpeg: Data?
    let game: String
    let console: String
    let when: Date
}

final class GameNight: ObservableObject {
    static let shared = GameNight()
    /// The sheet's and the note's layer for the controller (PadFocus): as the card's.
    static let padLayer = SupportNotice.padLayer

    /// The note on the start page while it is up; the sheet while it is up.
    @Published private(set) var note: NightPending?
    @Published var sheet: NightPending?
    /// A good evening's pictures, waiting for the start page (or taken by the card after it).
    private(set) var waiting: NightPending?

    private var night: OpaquePointer?
    private var timer: Timer?
    /// The friend's session that sends everybody's inputs for the night (its presses), while it does.
    private weak var inputsFrom: Session?
    private var step: ((OpaquePointer) -> (id: UInt32, lead: UInt32))?
    private var still: ((@escaping (CGImage?) -> Void) -> Void)?
    private var frames: [UInt32: Data] = [:]
    /// Moments close together share one picture: those asked for within 20 seconds, and the picture once it came.
    private var window: (at: Date, ids: [UInt32], jpeg: Data?)?
    private var gameJpeg: Data?
    private var gameAsked = Date.distantPast
    private var startedAt = Date()
    private var lastPrune = Date.distantPast
    private var game = ""
    private var console = ""

    // ---- while it runs (SupportNotice's watch and left)

    /// A friend's session: stepped from when it plays (SupportNotice's watch of its phase: resume, pause).
    func watch(guest s: Session) {
        begin(step: { [weak s] n in s?.nightStep(n) ?? (0, 0) }, still: { [weak s] done in
            if let s { s.still(done) } else { done(nil) }
        }, now: false)
        // Everybody's inputs from the start, for as long as the night runs (as the page's and the desktop's)
        if inputsFrom !== s { inputsFrom?.nightInputs(false) }
        inputsFrom = s
        s.nightInputs(true)
        game = ""
        // A console's kind is not in the room here: PC and Xbox are, a PlayStation stays unnamed
        if let room = s.room { console = room.talkOnly ? "" : room.source == 1 ? "PC" : room.source == 2 ? "Xbox" : "" }
    }

    func watch(host h: HostShare) {
        begin(step: { [weak h] n in h?.nightStep(n) ?? (0, 0) }, still: { [weak h] done in
            if let h { h.still(done) } else { done(nil) }
        })
        (game, console) = h.nightGame
    }

    private func begin(step: @escaping (OpaquePointer) -> (id: UInt32, lead: UInt32), still: @escaping (@escaping (CGImage?) -> Void) -> Void,
                       now: Bool = true) {
        if night == nil {
            night = ct_night_new()
            startedAt = Date()
            gameAsked = Date()
        }
        self.step = step
        self.still = still
        timer?.invalidate()
        timer = nil
        if now { resume() }
    }

    /// The session stopped for now (its end screen; Join again may come): the night waits.
    func pause() {
        timer?.invalidate()
        timer = nil
    }

    /// The session plays (again): the night goes on with it.
    func resume() {
        guard night != nil, step != nil, timer == nil else { return }
        timer = Timer.scheduledTimer(withTimeInterval: 0.5, repeats: true) { [weak self] _ in self?.tick() }
    }

    private func tick() {
        guard let n = night, let step else { return }
        let (id, _) = step(n)
        if id != 0 { keep(id) }
        let now = Date()
        // The evening's own picture: a minute in, then every five minutes
        if (gameJpeg == nil && now.timeIntervalSince(startedAt) >= 60) || now.timeIntervalSince(gameAsked) >= 300 {
            gameAsked = now
            still?({ [weak self] image in
                guard let j = image.flatMap(Self.jpeg) else { return }
                DispatchQueue.main.async { self?.gameJpeg = j }
            })
        }
        if now.timeIntervalSince(lastPrune) >= 2 {
            lastPrune = now
            prune()
        }
    }

    private func keep(_ id: UInt32) {
        let now = Date()
        if var w = window, now.timeIntervalSince(w.at) < 20 {
            w.ids.append(id)
            if let j = w.jpeg { frames[id] = j }
            window = w
            return
        }
        window = (now, [id], nil)
        still?({ [weak self] image in
            guard let j = image.flatMap(Self.jpeg) else { return }
            DispatchQueue.main.async {
                guard let self else { return }
                if let w = self.window, w.ids.contains(id) {
                    self.window?.jpeg = j
                    // Every moment of the window so far, those that came while the picture was on its way too
                    (self.window?.ids ?? w.ids).forEach { self.frames[$0] = j }
                } else { self.frames[id] = j }
            }
        })
    }

    /// Pictures of moments no longer kept go.
    private func prune() {
        guard let n = night else { return }
        var buf = [CChar](repeating: 0, count: 512)
        ct_night_kept(n, &buf, buf.count)
        guard let data = String(cString: buf).data(using: .utf8), let ids = try? JSONSerialization.jsonObject(with: data) as? [Int] else { return }
        let keep = Set(ids.map { UInt32($0) })
        frames = frames.filter { keep.contains($0.key) }
    }

    /// A picture, at most 960 wide, as JPEG.
    private static func jpeg(_ image: CGImage) -> Data? {
        let w = CGFloat(image.width), h = CGFloat(image.height)
        guard w > 0, h > 0 else { return nil }
        let scale = min(1, 960 / w)
        let size = CGSize(width: (w * scale).rounded(), height: (h * scale).rounded())
        let format = UIGraphicsImageRendererFormat()
        format.scale = 1
        let small = UIGraphicsImageRenderer(size: size, format: format).image { _ in UIImage(cgImage: image).draw(in: CGRect(origin: .zero, size: size)) }
        return small.jpegData(compressionQuality: 0.86)
    }

    /**
     * The evening is over: its pictures wait where it was a good one (`visit`: half an hour or more with somebody, as
     * the card counts), else nothing. The night is let go of either way.
     */
    func end(_ visit: SupportVisit?) {
        timer?.invalidate()
        timer = nil
        inputsFrom?.nightInputs(false)
        inputsFrom = nil
        guard let n = night else { return }
        night = nil
        let size = ct_night_end(n, nil, 0) + 1
        var buf = [CChar](repeating: 0, count: size)
        ct_night_end(n, &buf, size)
        ct_night_free(n)
        let o = String(cString: buf).data(using: .utf8).flatMap { try? JSONSerialization.jsonObject(with: $0) as? [String: Any] }
        // The last round: the latest picture there is
        let latest = window?.jpeg ?? gameJpeg
        if let last = o?["last"] as? Int, last != 0, let latest { frames[UInt32(last)] = latest }
        defer {
            frames = [:]
            window = nil
            gameJpeg = nil
        }
        guard let visit, visit.minutes >= SupportNotice.minimumMinutes, !visit.people.isEmpty, let o else { return }
        var moments: [NightMoment] = []
        for m in o["moments"] as? [[String: Any]] ?? [] {
            guard let id = m["id"] as? Int, let jpeg = frames[UInt32(id)] else { continue }
            moments.append(NightMoment(kind: m["kind"] as? String ?? "", minute: m["minute"] as? Int ?? 0, words: m["words"] as? String ?? "", jpeg: jpeg))
        }
        let numbers = (o["numbers"] as? [String: Any]).flatMap { try? JSONSerialization.data(withJSONObject: $0) }.flatMap { String(data: $0, encoding: .utf8) }
        waiting = NightPending(minutes: visit.minutes, people: visit.people, moments: moments, numbers: numbers, gameJpeg: gameJpeg ?? latest,
                               game: game, console: console, when: Date())
    }

    // ---- shown (GameNightLayer, the card's "See your game night")

    /// The card after a good session shows: it takes the evening's pictures (its button), the note does not come.
    func takeForCard() -> NightPending? {
        defer { waiting = nil }
        return waiting
    }

    /// Back to waiting (the card closed without its game night): the note offers it still.
    func putBack(_ p: NightPending) {
        if sheet == nil { waiting = p }
    }

    func showNote() {
        guard let p = waiting, note == nil, sheet == nil else { return }
        waiting = nil
        note = p
        DispatchQueue.main.asyncAfter(deadline: .now() + 60) { [weak self] in
            if self?.note == p { self?.note = nil }
        }
    }

    func open(_ p: NightPending) {
        note = nil
        sheet = p
    }

    func closeNote() { note = nil }

    /// The tests' sheet (--page gamenight): made-up friends, moments and numbers, as the page's demo has them.
    func showTest() {
        func frame(_ top: UIColor, _ bottom: UIColor, _ sun: UIColor) -> Data {
            let size = CGSize(width: 960, height: 540)
            let format = UIGraphicsImageRendererFormat()
            format.scale = 1
            return UIGraphicsImageRenderer(size: size, format: format).image { c in
                let g = CGGradient(colorsSpace: CGColorSpaceCreateDeviceRGB(), colors: [top.cgColor, bottom.cgColor] as CFArray, locations: [0, 1])!
                c.cgContext.drawLinearGradient(g, start: .zero, end: CGPoint(x: 0, y: 540), options: [])
                sun.setFill()
                c.cgContext.fillEllipse(in: CGRect(x: 570, y: 180, width: 140, height: 140))
                UIColor(red: 0.16, green: 0.09, blue: 0.22, alpha: 1).setFill()
                let hills = UIBezierPath()
                hills.move(to: CGPoint(x: 0, y: 400)); hills.addLine(to: CGPoint(x: 180, y: 300)); hills.addLine(to: CGPoint(x: 360, y: 390))
                hills.addLine(to: CGPoint(x: 560, y: 280)); hills.addLine(to: CGPoint(x: 760, y: 380)); hills.addLine(to: CGPoint(x: 960, y: 320))
                hills.addLine(to: CGPoint(x: 960, y: 540)); hills.addLine(to: CGPoint(x: 0, y: 540)); hills.close()
                hills.fill()
            }.jpegData(compressionQuality: 0.86) ?? Data()
        }
        let c = { (hex: Int) in UIColor(red: CGFloat(hex >> 16 & 255) / 255, green: CGFloat(hex >> 8 & 255) / 255, blue: CGFloat(hex & 255) / 255, alpha: 1) }
        var curve: [Int] = []
        for m in 0..<102 {
            var v = Int(22 + 18 * sin(Double(m) / 7))
            if (70...74).contains(m) { v += 55 }
            if (36...40).contains(m) { v += 40 }
            curve.append(max(0, min(100, v)))
        }
        var players: [[String: Any]] = []
        for (i, p) in [("Alex", 3100), ("Nova", 2700), ("Leo", 1900), ("Mia", 2300)].enumerated() {
            let talk: Int = p.1 * 1000
            let loudest: Double = 0.6 + 0.1 * Double(i)
            players.append(["id": i + 1, "name": p.0, "talkMs": talk, "presses": 2400 + 300 * i, "emotes": 3 + i, "loudest": loudest])
        }
        let numbers: [String: Any] = ["lengthMs": 102 * 60000, "curve": curve, "laughs": 7, "longestQuietMs": 41000, "players": players]
        let json = (try? JSONSerialization.data(withJSONObject: numbers)).flatMap { String(data: $0, encoding: .utf8) }
        sheet = NightPending(
            minutes: 102,
            people: [
                SupportPerson(name: "Nova", pad: PadLook.colour("PS5 (cosmic red)", own: "", shape: "ds")),
                SupportPerson(name: "Leo", pad: PadLook.colour("PS5 (starlight blue)", own: "Xbox (electric volt)", shape: "xb")),
                SupportPerson(name: "Mia", pad: PadLook.colour("PS5 (nova pink)", own: "PS4 (gold)", shape: "ds4")),
            ],
            moments: [
                NightMoment(kind: "laugh", minute: 72, words: "Everybody laughed", jpeg: frame(c(0xF2A65A), c(0x8C3B5E), c(0xFFE9B0))),
                NightMoment(kind: "rush", minute: 38, words: "The wildest minute", jpeg: frame(c(0x2B2F77), c(0x6A4C93), c(0xFFD166))),
                NightMoment(kind: "cheer", minute: 95, words: "Everybody cheered", jpeg: frame(c(0x0F4C5C), c(0x5F0F40), c(0xFB8B24))),
                NightMoment(kind: "lostIt", minute: 21, words: "Nova lost it", jpeg: frame(c(0x3D348B), c(0xE76F51), c(0xF7B801))),
            ],
            numbers: json, gameJpeg: frame(c(0x1B1D4D), c(0xB5577F), c(0xFFE3A3)), game: "Hollow Crown", console: "PS5", when: Date())
    }

    // ---- what ctPad.card takes (web/js/padpicture.js)

    /// The night: oneself first, with one's name, picture and controller (a skin's file from the app), then everybody.
    static func cardNight(_ p: NightPending, name: String, picture: Data?, pad: PadLook?, skin: Data?, plate: String = "") -> String {
        func person(_ name: String, _ picture: Data?, _ pad: PadLook?, _ skin: Data?, _ plate: String) -> [String: Any] {
            var o: [String: Any] = ["name": name, "avatar": picture?.base64EncodedString() ?? "", "skin": skin?.base64EncodedString() ?? "",
                                    "plate": plate]
            if let pad, let d = pad.jsonText.data(using: .utf8), let j = try? JSONSerialization.jsonObject(with: d) { o["pad"] = j }
            return o
        }
        let people = [person(name, picture, pad, skin, plate)] + p.people.map { person($0.name, $0.picture, $0.pad, $0.skin, $0.plate) }
        let o: [String: Any] = ["minutes": p.minutes, "game": p.game, "console": p.console, "when": Int(p.when.timeIntervalSince1970 * 1000),
                                "frame": p.gameJpeg?.base64EncodedString() ?? "", "people": people]
        return (try? JSONSerialization.data(withJSONObject: o)).flatMap { String(data: $0, encoding: .utf8) } ?? "{}"
    }

    static func cardMoment(_ m: NightMoment, rank: Int) -> String {
        let o: [String: Any] = ["kind": m.kind, "minute": m.minute, "rank": rank, "words": m.words, "frame": m.jpeg.base64EncodedString()]
        return (try? JSONSerialization.data(withJSONObject: o)).flatMap { String(data: $0, encoding: .utf8) } ?? "null"
    }

    /// "In numbers": the numbers, and the best three as stars on its curve.
    static func cardNumbers(_ p: NightPending) -> String? {
        guard let n = p.numbers, let d = n.data(using: .utf8), let numbers = try? JSONSerialization.jsonObject(with: d) else { return nil }
        let stars = p.moments.prefix(3).map { ["kind": $0.kind, "minute": $0.minute] as [String: Any] }
        return (try? JSONSerialization.data(withJSONObject: ["numbers": numbers, "stars": stars])).flatMap { String(data: $0, encoding: .utf8) }
    }
}

// ---- the note and the sheet

/// The note on the start page while one waits (every 1.5 s, whether it may show now), and the sheet over everything.
struct GameNightLayer: View {
    @EnvironmentObject var model: AppModel
    @ObservedObject private var night = GameNight.shared
    @ObservedObject private var notice = SupportNotice.shared
    /// The start page with nothing over it, read at each check.
    let allowed: () -> Bool
    @State private var tick = Timer.publish(every: 1.5, on: .main, in: .common).autoconnect()

    var body: some View {
        ZStack {
            Color.clear.frame(width: 0, height: 0)
                .onReceive(tick) { _ in
                    // The card after a good session first (it offers the pictures itself)
                    if night.note == nil && night.sheet == nil && notice.waiting == nil && !notice.up && allowed() { night.showNote() }
                }
            if let p = night.note {
                VStack {
                    Spacer()
                    GameNightNote(onOpen: { night.open(p) }, onClose: { night.closeNote() })
                        .frame(maxWidth: 560)
                        .padding(16)
                }
                .transition(.move(edge: .bottom).combined(with: .opacity))
            }
            if let p = night.sheet {
                GameNightSheet(pending: p, night: GameNight.cardNight(p, name: model.nightName, picture: model.nightPicture,
                                                                     pad: model.nightPad, skin: model.nightSkin,
                                                                     plate: model.settings.ownPlate())) { night.sheet = nil }
            }
        }
        .animation(.easeOut(duration: 0.3), value: night.note)
    }
}

/// "Your game night is ready", Open and a cross, as the page's note.
private struct GameNightNote: View {
    let onOpen: () -> Void
    let onClose: () -> Void

    var body: some View {
        HStack(spacing: 12) {
            VStack(alignment: .leading, spacing: 2) {
                Text("Your game night is ready").font(Ct.font(15, .bold)).foregroundColor(Ct.text)
                Text("Pictures of the evening and its best moments, to keep or to share").font(Ct.font(12)).foregroundColor(Ct.textSoft)
                    .fixedSize(horizontal: false, vertical: true)
            }
            Spacer(minLength: 0)
            Button("Open", action: onOpen).buttonStyle(CtButtonStyle(primary: true, h: 16, v: 8))
                .padFocus("night.open", layer: GameNight.padLayer, radius: 999, onOpen)
            Button(action: onClose) {
                CtIcon(name: "close", color: Ct.textSoft).frame(width: 16, height: 16).padding(10)
            }
            .accessibilityLabel("Close")
            .padFocus("night.close", layer: GameNight.padLayer, radius: 999, onClose)
        }
        .padding(.leading, 18).padding(.trailing, 8).padding(.vertical, 10)
        .background(RoundedRectangle(cornerRadius: 18, style: .continuous).fill(Ct.cardHigh))
        .overlay(RoundedRectangle(cornerRadius: 18, style: .continuous).stroke(Color(red: 140 / 255, green: 82 / 255, blue: 1).opacity(0.4), lineWidth: 1))
        .shadow(color: .black.opacity(0.5), radius: 20, y: 12)
    }
}

/// One picture to pick: its words, and what ctPad.card draws (nil: the evening's card).
private struct NightCard {
    let words: String
    let moment: String?
}

/**
 * "Your game night", as the page's openGameNight(): the evening's pictures side by side to pick from (the evening, in
 * numbers, the best three; More moments: the others in the evening's order). Share… gives the picked one to the share
 * sheet, Save to Photos; Not now and the × close.
 */
struct GameNightSheet: View {
    let pending: NightPending
    let night: String
    let close: () -> Void
    @State private var chosen = 0
    @State private var showMore = false
    @State private var pngs: [Int: Data] = [:]
    @State private var saved = ""

    private var first: [NightCard] {
        var list = [NightCard(words: "The evening", moment: nil)]
        if let n = GameNight.cardNumbers(pending) { list.append(NightCard(words: "In numbers", moment: n)) }
        for (i, m) in pending.moments.prefix(3).enumerated() { list.append(NightCard(words: m.words, moment: GameNight.cardMoment(m, rank: i + 1))) }
        return list
    }

    private var more: [NightCard] {
        pending.moments.dropFirst(3).sorted { $0.minute < $1.minute }.enumerated().map { i, m in
            NightCard(words: m.words, moment: GameNight.cardMoment(m, rank: 4 + i))
        }
    }

    var body: some View {
        let cards = showMore ? first + more : first
        let best = min(3, pending.moments.count)
        CtDialogLayer(spec: spec, padLayer: GameNight.padLayer) {
            VStack(alignment: .leading, spacing: 12) {
                Text(best > 0 ? "Pick a picture to keep or to share: the evening, its numbers, or one of its \(best == 1 ? "best moment" : "\(best) best moments")."
                     : "A picture of the evening, to keep or to share.")
                    .font(Ct.font(15)).foregroundColor(Ct.textSoft).fixedSize(horizontal: false, vertical: true)
                ScrollView(.horizontal, showsIndicators: false) {
                    HStack(alignment: .top, spacing: 10) {
                        ForEach(Array(cards.enumerated()), id: \.offset) { i, card in
                            NightTile(words: card.words, png: pngs[i], picked: chosen == i, id: "night.card.\(i)") { chosen = i }
                                .onAppear { draw(i, card) }
                        }
                    }
                    .padding(.vertical, 4)
                }
                if !more.isEmpty && !showMore {
                    Button("More moments (\(more.count))") { showMore = true }
                        .buttonStyle(CtButtonStyle(primary: false, h: 16, v: 8))
                        .padFocus("night.more", layer: GameNight.padLayer, radius: 999) { showMore = true }
                }
                if !saved.isEmpty { Text(saved).font(Ct.font(12)).foregroundColor(Ct.textSoft) }
            }
        }
    }

    private var spec: DialogSpec {
        let who = SupportWords.names(pending.people)
        var s = DialogSpec(title: "Your game night", kind: .app,
                           kicker: who.isEmpty ? SupportWords.duration(pending.minutes) : "\(SupportWords.duration(pending.minutes)) with \(who)",
                           size: .wide,
                           primary: "Share…", onPrimary: { share() },
                           secondary: "Save", onSecondary: { save() })
        s.tertiary = "Not now"
        s.onTertiary = close
        s.onDismiss = close
        s.cancelIsSecondary = false
        s.secondaryGlyph = false
        s.bodyBesideBadge = false
        s.kickerColor = Color(hex: 0xCDB6FF)
        s.glow = Color(red: 140 / 255, green: 82 / 255, blue: 1).opacity(0.26)
        s.kickerLines = 2
        return s
    }

    private func draw(_ i: Int, _ card: NightCard) {
        guard pngs[i] == nil else { return }
        PadPictures.shared.card(night: night, moment: card.moment) { png in
            if let png { pngs[i] = png }
        }
    }

    private func share() {
        guard let png = pngs[chosen], let image = UIImage(data: png) else { return }
        let vc = UIActivityViewController(activityItems: [image, "Our game night · controltogether.com"], applicationActivities: nil)
        guard let top = UIApplication.shared.connectedScenes.compactMap({ ($0 as? UIWindowScene)?.keyWindow }).first?.rootViewController else { return }
        var shown = top
        while let p = shown.presentedViewController { shown = p }
        vc.popoverPresentationController?.sourceView = shown.view
        vc.popoverPresentationController?.sourceRect = CGRect(x: shown.view.bounds.midX, y: shown.view.bounds.midY, width: 0, height: 0)
        shown.present(vc, animated: true)
    }

    private func save() {
        guard let png = pngs[chosen], let image = UIImage(data: png) else { return }
        UIImageWriteToSavedPhotosAlbum(image, nil, nil, nil)
        saved = "Saved in Photos"
    }
}

/// One picture: 4:5, its words under it; a white edge on the one picked, the focus colour's where the controller is.
private struct NightTile: View {
    let words: String
    let png: Data?
    let picked: Bool
    let id: String
    let action: () -> Void
    @ObservedObject private var focus = PadFocus.shared

    var body: some View {
        let lit = focus.focused == id
        Button(action: action) {
            VStack(spacing: 6) {
                ZStack {
                    RoundedRectangle(cornerRadius: 14, style: .continuous).fill(Ct.raised)
                    if let png, let image = UIImage(data: png) {
                        Image(uiImage: image).resizable().scaledToFill()
                    } else {
                        Text("…").font(Ct.font(18)).foregroundColor(Ct.textDim)
                    }
                }
                .frame(width: 132, height: 165)
                .clipShape(RoundedRectangle(cornerRadius: 14, style: .continuous))
                .overlay(RoundedRectangle(cornerRadius: 14, style: .continuous).stroke(lit ? Ct.focus : picked ? Color.white : Color.white.opacity(0.08), lineWidth: lit ? 3 : picked ? 2 : 1))
                Text(words).font(Ct.font(12.5, picked ? .bold : .semibold)).foregroundColor(picked ? Ct.text : Ct.textSoft)
                    .multilineTextAlignment(.center).lineLimit(2).frame(width: 132)
            }
        }
        .buttonStyle(.plain)
        .accessibilityLabel(words)
        .padFocus(id, layer: GameNight.padLayer, radius: 14, action)
    }
}

extension AppModel {
    /// Oneself on the game night's cards: the name, the picture, the controller (a skin with its own file).
    var nightName: String { name.isEmpty ? "You" : name }
    var nightPicture: Data? { avatar }
    var nightPad: PadLook? { settings.ownPad() }
    var nightSkin: Data? {
        let look = settings.ownLook()
        return Int(look.kind) == Int(CT_LOOK_SKIN) ? look.skin : nil
    }
}
