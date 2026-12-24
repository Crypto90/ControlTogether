// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// A streamer's viewer queue (docs/viewer-queue.md), as the desktop app's and the page's: a streamer's
// viewers line up and play with them, in turns.
//
// The viewer: a room link whose answer has a queue, or a link with "#q=<16 hex>", opens a page that
// waits in line instead of joining (the page's web/js/queuewait.js and its card in app.js renderQueue(),
// the desktop's ViewerQueueGuest and the card in JoinDialog.qml): the place, the turn's sounds, and when
// it is our turn, into the room at once with the invite and the one-time ticket (Session, ct_session_set_ticket).
// The place is kept for as long as the app runs.
//
// The streamer: the room panel's Viewer queue row opens the queue's screen (the desktop's
// ViewerQueueWindow.qml), driven by the host state's "queue" and ct_host_queue_* (Hosting.swift).
//
// A guest runs the queue (docs/viewer-queue.md, from 1.4.2): the host lets a streaming friend in the room run its
// queue for their stream (the player menu). That guest's room panel has the same row and screen, driven by its
// session's state ("queue", with "remote" and "hostName") and ct_session_queue_* (Session.swift); the host's screen
// says who runs it, with Take it back. Both press through a QueueRunner.

import CTCore
import SwiftUI
import UIKit

// MARK: - the queue's links and its server

enum ViewerQueues {
    /// A queue's id: 16 small hex digits.
    static func isId(_ text: String) -> Bool {
        text.range(of: "^[0-9a-f]{16}$", options: .regularExpression) != nil
    }

    /// "#q=<16 hex>" in a link (the page's address for a streamer without a room link), as the page's queueInHash; "" for none.
    static func idIn(_ text: String) -> String {
        let t = text.trimmingCharacters(in: .whitespacesAndNewlines)
        guard let hash = t.firstIndex(of: "#") else { return "" }
        let after = String(t[hash...])
        guard let re = try? NSRegularExpression(pattern: "(?:^#|[#&])q=([0-9a-f]{16})(?:&|$)"),
              let m = re.firstMatch(in: after, range: NSRange(after.startIndex..., in: after)),
              let r = Range(m.range(at: 1), in: after) else { return "" }
        return String(after[r])
    }

    /// The queue server, next to the room links (psrpt_links.php → psrpt_queue.php), as the core finds it next to the meeting point.
    static var serverUrl: String {
        let links = RoomLinks.server
        let file = "psrpt_links.php"
        return links.hasSuffix(file) ? String(links.dropLast(file.count)) + "psrpt_queue.php" : "https://gamernova.net/api/psrpt_queue.php"
    }

    /// A form's body (application/x-www-form-urlencoded): everything but letters, digits and -._~ escaped.
    static func form(_ fields: [(String, String)]) -> String {
        let plain = CharacterSet(charactersIn: "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-._~")
        func escaped(_ s: String) -> String { s.addingPercentEncoding(withAllowedCharacters: plain) ?? "" }
        return fields.map { "\(escaped($0.0))=\(escaped($0.1))" }.joined(separator: "&")
    }

    /// JSON text of a few settings (for ct_host_queue_set).
    static func json(_ o: [String: Any]) -> String {
        (try? JSONSerialization.data(withJSONObject: o, options: [.sortedKeys])).map { String(decoding: $0, as: UTF8.self) } ?? "{}"
    }

    static func randomHex(_ bytes: Int) -> String {
        (0..<bytes).map { _ in String(format: "%02x", UInt8.random(in: 0...255)) }.joined()
    }
}

// MARK: - the viewer: a place in line

/**
 Our place in a streamer's queue, as the page's QueueWait (web/js/queuewait.js): gets in line on the queue server,
 asks for the place every few seconds, says when to play a sound (next, and our turn), and hands over the invite and
 the one-time ticket when it is our turn. Still asked while we play: the streamer's word says when the turn is over.
 On the main thread.
 */
final class QueueWait: ObservableObject {
    /// A viewer's states that end its waiting: the page says why, and nothing more is asked.
    static let overStates = ["missed", "done", "removed", "gone", "closed", "full"]

    /// What the waiting page shows.
    struct Now: Equatable {
        /// "joining", "wait", "next", "called", "playing", or one of `overStates`.
        var state = "joining"
        /// The code to type as "!join CODE" in the streamer's Twitch chat.
        var code = ""
        var place = 0
        var name = ""
        /// Our Twitch name is proven (the streamer's app read the code in its chat).
        var twitch = false
        /// That name can go for a new code (`askNewCode`): the queue server and the streamer's app know how.
        var newCode = false
        /// What we may use while playing: "mch", "-" for not (microphone, webcam, chat); "" not said yet.
        var rights = ""
        var host = ""
        var title = ""
        /// The streamer's Twitch channel, "" for none.
        var channel = ""
        var seats = 0
        var round = 0
        var endsMs = 0
        var count = 0
        var onlyTwitch = false
        /// The streamer's app reads "!join CODE" in its chat (a phone's does not: then no code is shown).
        var chat = true
        var playing: [String] = []
        var next: [String] = []
        var error = ""

        var over: Bool { QueueWait.overStates.contains(state) }

        private func right(_ at: Int, _ letter: Character) -> Bool {
            let r = Array(rights)
            return r.count > at && r[at] == letter
        }
        var mayMic: Bool { right(0, "m") }
        var mayCamera: Bool { right(1, "c") }
        var mayChat: Bool { right(2, "h") }
    }

    /// The queue's id, and the room link we came through ("" for a link with "#q=").
    let queue: String
    let link: String
    let name: String
    @Published private(set) var now = Now()
    /// Our turn: the invite and the one-time ticket to join with. False where it cannot be taken yet: said again with the
    /// next answer then.
    var onCalled: ((String, String) -> Bool)?
    /// A turn's sound (CT_SOUND_TURN_SOON, CT_SOUND_TURN_NOW).
    var onSound: ((Int32) -> Void)?

    private let entry: String
    private let token: String
    private var ready = false
    private var joined = false
    private var stopped = false
    private var asking = false
    private var called = ""
    /// New codes asked for: an answer to what was asked before one says nothing any more.
    private var codes = 0
    private var timer: DispatchWorkItem?

    /// Our places, for as long as the app runs: opening the same queue again keeps the place.
    private static var kept: [String: (entry: String, token: String)] = [:]

    init(queue: String, name: String, link: String) {
        self.queue = queue
        self.link = link
        self.name = String(name.trimmingCharacters(in: .whitespacesAndNewlines).prefix(32))
        if let k = QueueWait.kept[queue] {
            entry = k.entry
            token = k.token
        } else {
            let e = ViewerQueues.randomHex(8)
            let t = ViewerQueues.randomHex(16)
            entry = e
            token = t
            QueueWait.kept[queue] = (entry: e, token: t)
        }
    }

    /// Which sound a change of state asks for, as the page's soundFor.
    static func sound(_ before: String, _ now: String) -> Int32? {
        if now == before { return nil }
        if now == "called" { return Int32(CT_SOUND_TURN_NOW) }
        if now == "next" && before != "called" && before != "playing" { return Int32(CT_SOUND_TURN_SOON) }
        return nil
    }

    /// Gets in line (again: the same place), then asks for it until the waiting is over. `ready`: a controller is there.
    func start(ready: Bool) {
        self.ready = ready
        join()
    }

    func setReady(_ on: Bool) { ready = on }

    /// Something the app has to say on the page (an invite it does not know).
    func say(_ problem: String) {
        var n = now
        n.error = problem
        now = n
    }

    /// Leaves the line (or forgets a waiting that is over).
    func leave() {
        let wasOn = !stopped
        stop()
        forget()
        // A waiting that is over is not in line any more; else the place goes now (or by itself a minute later)
        if wasOn { post("leave", []) { _ in } }
    }

    /// Asks no more (the page has gone).
    func stop() {
        stopped = true
        timer?.cancel()
        timer = nil
    }

    // ---- the queue server

    private func post(_ action: String, _ extra: [(String, String)], done: @escaping ([String: Any]?) -> Void) {
        guard let url = URL(string: ViewerQueues.serverUrl) else { return done(nil) }
        var request = URLRequest(url: url, cachePolicy: .reloadIgnoringLocalCacheData, timeoutInterval: 10)
        request.httpMethod = "POST"
        request.httpShouldHandleCookies = false
        request.setValue("application/x-www-form-urlencoded", forHTTPHeaderField: "Content-Type")
        request.setValue("ControlTogether-iOS", forHTTPHeaderField: "User-Agent")
        let fields = [("v", "1"), ("action", action), ("queue", queue), ("entry", entry), ("token", token)] + extra
        request.httpBody = Data(ViewerQueues.form(fields).utf8)
        URLSession.shared.dataTask(with: request) { data, _, _ in
            let o = data.flatMap { try? JSONSerialization.jsonObject(with: $0) as? [String: Any] }
            DispatchQueue.main.async { done(o) }
        }.resume()
    }

    private func change(_ next: Now) {
        let before = now.state
        now = next
        if let s = QueueWait.sound(before, next.state) { onSound?(s) }
    }

    private func schedule(_ seconds: Double) {
        guard !stopped else { return }
        timer?.cancel()
        let w = DispatchWorkItem { [weak self] in
            guard let self else { return }
            self.timer = nil
            if self.joined { self.poll() } else { self.join() }
        }
        timer = w
        DispatchQueue.main.asyncAfter(deadline: .now() + seconds, execute: w)
    }

    private func unreachable() {
        var n = now
        n.error = "The queue cannot be reached right now. Trying again…"
        change(n)
        schedule(5)
    }

    private func join() {
        guard !stopped, !asking else { return }
        asking = true
        post("join", [("name", name), ("kind", "phone"), ("ready", ready ? "1" : "0")]) { [weak self] a in
            guard let self else { return }
            self.asking = false
            guard !self.stopped else { return }
            guard let a else { return self.unreachable() }
            guard a["ok"] as? Bool == true else { return self.over(a) }
            self.joined = true
            var n = self.now
            n.state = "wait"
            n.code = a["code"] as? String ?? ""
            n.error = ""
            self.change(n)
            self.poll()
        }
    }

    /// The name from the chat on our place is not ours: a new code to type, and the place stays (`Now.newCode`).
    func askNewCode() {
        guard !stopped, now.newCode else { return }
        codes += 1
        var n = now
        n.newCode = false
        change(n)
        post("code", []) { [weak self] a in
            guard let self, !self.stopped, let a, a["ok"] as? Bool == true, let code = a["code"] as? String, !code.isEmpty else { return }
            self.codes += 1
            var n = self.now
            n.code = code
            n.twitch = false
            n.name = self.name
            n.error = ""
            self.change(n)
        }
    }

    private func poll() {
        guard !stopped, !asking else { return }
        asking = true
        let asked = codes
        post("poll", [("ready", ready ? "1" : "0")]) { [weak self] a in
            guard let self else { return }
            self.asking = false
            guard !self.stopped else { return }
            guard asked == self.codes else { return self.schedule(1) }
            guard let a else { return self.unreachable() }
            guard a["ok"] as? Bool == true else {
                // Not in line any more while we have been called or played: the turn is over
                if a["code"] as? String == "out" && (self.now.state == "playing" || self.now.state == "called") {
                    return self.over(["code": "done"])
                }
                return self.over(a)
            }
            self.answer(a)
        }
    }

    private func answer(_ a: [String: Any]) {
        let you = a["you"] as? [String: Any] ?? [:]
        let about = a["queue"] as? [String: Any] ?? [:]
        let line = a["line"] as? [String: Any] ?? [:]
        let state = you["state"] as? String ?? "wait"
        var n = Now()
        n.state = state
        n.code = you["code"] as? String ?? now.code
        n.place = you["place"] as? Int ?? 0
        n.name = you["name"] as? String ?? name
        n.twitch = you["twitch"] as? Bool ?? false
        n.newCode = you["new_code"] as? Bool ?? false
        n.rights = you["rights"] as? String ?? ""
        n.host = about["host"] as? String ?? ""
        n.title = about["title"] as? String ?? ""
        n.channel = about["twitch"] as? String ?? ""
        n.seats = about["seats"] as? Int ?? 1
        n.round = about["round"] as? Int ?? 0
        n.endsMs = about["ends"] as? Int ?? 0
        n.count = about["count"] as? Int ?? 0
        n.onlyTwitch = about["only_twitch"] as? Bool ?? false
        // The streamer's app reads "!join CODE" in its chat (older ones did not say: they do)
        n.chat = about["chat"] as? Bool ?? true
        n.playing = (line["playing"] as? [Any] ?? []).compactMap { $0 as? String }
        n.next = (line["next"] as? [Any] ?? []).compactMap { $0 as? String }
        change(n)
        if n.over {
            stopped = true
            forget()
            return
        }
        if state == "called", let ticket = you["ticket"] as? String, let invite = you["invite"] as? String,
           !ticket.isEmpty, !invite.isEmpty, ticket != called {
            if onCalled?(invite, ticket) ?? true { called = ticket }
        }
        let every = min(15, max(1, Double(a["poll"] as? Int ?? 3000) / 1000))
        schedule(state == "next" || state == "called" ? min(every, 2) : every)
    }

    /// The waiting is over (gone, closed to newcomers, full, out of line), or the server asks us to wait.
    private func over(_ a: [String: Any]) {
        let code = a["code"] as? String ?? "gone"
        if code == "rate_limited" {
            var n = now
            n.error = "Too many tries from here: once more in a minute."
            change(n)
            schedule(60)
            return
        }
        stopped = true
        forget()
        var n = now
        let state = code == "out" ? "removed" : code
        n.state = QueueWait.overStates.contains(state) ? state : "gone"
        n.error = a["error"] as? String ?? ""
        change(n)
    }

    private func forget() {
        QueueWait.kept.removeValue(forKey: queue)
    }
}

// MARK: - the viewer's page while waiting

/**
 Waiting in a streamer's line, as the page's card (app.js renderQueue) and the desktop's (JoinDialog.qml): the code to
 type in the streamer's chat, our place, who plays and who is next, what we may use while playing, Leave the line.
 */
struct QueueWaitPage: View {
    @EnvironmentObject var model: AppModel
    @ObservedObject var wait: QueueWait
    @Environment(\.ctScreen) private var screen
    @State private var copied = false

    var body: some View {
        PageFrame(title: "In line", back: { model.leaveQueue() }, bar: {
            TitleRow(title: "In line", back: { model.leaveQueue() })
        }) {
            ScrollView {
                card
                    .frame(maxWidth: 600)
                    .padding(.horizontal, pageGutter(screen))
                    .padding(.top, screen.short ? 12 : 24).padding(.bottom, 24)
                    .frame(maxWidth: .infinity)
            }
        }
    }

    private var title: String {
        let q = wait.now
        let host = q.host.isEmpty ? "the streamer" : q.host
        switch q.state {
        case "called": return "Your turn: joining…"
        case "next": return "You're next"
        case "playing": return "You're playing"
        case "missed": return "You missed your turn"
        case "done": return "Your turn is over. Thanks for playing!"
        case "removed": return "You're no longer in line"
        case "closed": return "Nobody new gets in line right now"
        case "gone": return "This queue has ended"
        case "full": return "The line is full"
        default: return q.place > 0 ? "You're number \(q.place) in \(host)'s line" : "Getting in line…"
        }
    }

    private var card: some View {
        let q = wait.now
        let host = q.host.isEmpty ? "the streamer" : q.host
        return PageCard(padding: 20) {
            HStack(alignment: .top, spacing: 14) {
                // The door, as the page's card
                RoundedRectangle(cornerRadius: 14, style: .continuous).fill(Sm.brand.opacity(0.2))
                    .overlay(CtIcon(name: "door", color: Sm.soft).frame(width: 24, height: 24))
                    .frame(width: 52, height: 52)
                VStack(alignment: .leading, spacing: 4) {
                    Text(q.channel.isEmpty ? host : "\(host) · live on Twitch").font(Ct.font(13, .bold)).foregroundColor(Ct.headingSoft)
                        .lineLimit(1)
                    Text(title).font(Ct.font(21, .heavy)).foregroundColor(Ct.text).fixedSize(horizontal: false, vertical: true)
                    if !q.over && q.seats > 0 {
                        Text([q.title, "\(q.seats == 1 ? "1 viewer plays" : "\(q.seats) viewers play") in each round", "\(q.count) in line"]
                            .filter { !$0.isEmpty }.joined(separator: " · "))
                            .font(Ct.font(13)).foregroundColor(Ct.textSoft).fixedSize(horizontal: false, vertical: true)
                    }
                }
                .frame(maxWidth: .infinity, alignment: .leading)
            }
            if !q.over {
                // The code proves the name in the chat (Twitch, YouTube, TikTok): shown until the streamer's app heard it
                if !q.twitch && !q.code.isEmpty && q.chat {
                    codeStep(q, host).padding(.top, 16)
                } else if q.twitch {
                    note("In line as \(q.name), proven in the chat.").padding(.top, 14)
                    if q.newCode {
                        PadButton("Not you? Get a new code", primary: false, small: true, id: "queue.newcode") { wait.askNewCode() }
                            .padding(.top, 10)
                    }
                }
                if !q.playing.isEmpty || !q.next.isEmpty {
                    Text("Playing: \(q.playing.isEmpty ? "–" : q.playing.joined(separator: ", "))   ·   Next: \(q.next.isEmpty ? "–" : q.next.joined(separator: ", "))")
                        .font(Ct.font(13, .semibold)).foregroundColor(Ct.textSoft).fixedSize(horizontal: false, vertical: true)
                        .padding(.top, 14)
                }
                if !q.rights.isEmpty {
                    note("While you play: microphone \(q.mayMic ? "on" : "off"), webcam \(q.mayCamera ? "on" : "off"), chat \(q.mayChat ? "on" : "off").")
                        .padding(.top, 10)
                }
                note("Keep the app open: you hear a sound when you're next, and it joins by itself when it's your turn.").padding(.top, 6)
                if !q.error.isEmpty { NoteBox(text: q.error, tone: .wait).padding(.top, 14) }
            }
            HStack {
                Spacer(minLength: 0)
                PadButton(q.over ? "OK" : "Leave the line", primary: q.over, id: "queue.leave") { model.leaveQueue() }
            }
            .padding(.top, 18)
        }
    }

    /// "Type this in Alex's chat": the code with Copy, and why.
    private func codeStep(_ q: QueueWait.Now, _ host: String) -> some View {
        VStack(alignment: .leading, spacing: 10) {
            Text("Type this in \(host)'s chat").font(Ct.font(14, .heavy)).foregroundColor(Ct.text)
            HStack(spacing: 10) {
                Text("!join \(q.code)").font(.system(size: 22, weight: .black, design: .monospaced)).foregroundColor(Ct.text)
                    .lineLimit(1).minimumScaleFactor(0.7)
                    .padding(.horizontal, 16).frame(height: 48)
                    .background(RoundedRectangle(cornerRadius: 12).fill(Ct.field))
                    .overlay(RoundedRectangle(cornerRadius: 12).stroke(Color(hex: 0xB79BFF).opacity(0.6), lineWidth: 1.5))
                Button(copied ? "Copied" : "Copy") {
                    UIPasteboard.general.string = "!join \(q.code)"
                    copied = true
                    DispatchQueue.main.asyncAfter(deadline: .now() + 1.5) { copied = false }
                }
                .buttonStyle(PillButtonStyle(kind: "primary", small: true))
                .padFocus("queue.copy", radius: 17) {
                    UIPasteboard.general.string = "!join \(q.code)"
                    copied = true
                    DispatchQueue.main.asyncAfter(deadline: .now() + 1.5) { copied = false }
                }
            }
            note(q.onlyTwitch
                 ? "Only viewers with a name from the chat get a turn here. The code shows the queue which name is yours, so nobody can take your place."
                 : "The code shows the queue which name in the chat is yours, so nobody can take your place. Without it you wait as \"\(q.name.isEmpty ? "Viewer" : q.name)\".")
        }
        .padding(14)
        .frame(maxWidth: .infinity, alignment: .leading)
        .background(RoundedRectangle(cornerRadius: 14).fill(Sm.brand.opacity(0.07)))
        .overlay(RoundedRectangle(cornerRadius: 14).stroke(Sm.brand.opacity(0.35), lineWidth: 1))
    }

    private func note(_ text: String) -> some View {
        Text(text).font(Ct.font(13)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true)
            .frame(maxWidth: .infinity, alignment: .leading)
    }
}

// MARK: - the streamer: what the host's state says

/// One viewer in the streamer's queue (an entry of the state's queue "playing" or "line").
struct QueueViewer: Identifiable, Equatable {
    let id: String
    let name: String
    let kind: String
    let ready: Bool
    let twitch: Bool
    let sub: Bool
    let vip: Bool
    let mod: Bool
    /// "wait", "next", "called", "playing", "missed", "done", "removed".
    let state: String
    let place: Int
    let slot: Int
    let away: Bool
    let mic: Bool
    let camera: Bool
    let chat: Bool
    let ownMic: Bool
    let ownCamera: Bool
    let ownChat: Bool

    init(_ o: [String: Any]) {
        id = o["id"] as? String ?? ""
        name = o["name"] as? String ?? ""
        kind = o["kind"] as? String ?? ""
        ready = o["ready"] as? Bool ?? false
        twitch = o["twitch"] as? Bool ?? false
        sub = o["sub"] as? Bool ?? false
        vip = o["vip"] as? Bool ?? false
        mod = o["mod"] as? Bool ?? false
        state = o["state"] as? String ?? ""
        place = o["place"] as? Int ?? 0
        slot = o["slot"] as? Int ?? 0
        away = o["away"] as? Bool ?? false
        mic = o["mic"] as? Bool ?? false
        camera = o["camera"] as? Bool ?? false
        chat = o["chat"] as? Bool ?? false
        ownMic = o["ownMic"] as? Bool ?? false
        ownCamera = o["ownCamera"] as? Bool ?? false
        ownChat = o["ownChat"] as? Bool ?? false
    }
}

/// The streamer's viewer queue as the host's state says it ("queue", the desktop's ViewerQueueHost::State()).
struct HostQueue: Equatable {
    /// The state had one (a core that knows the queue).
    var known = false
    var on = false
    var id = ""
    /// The room link while it leads here, else the page's …/#q=<id>; "" while off without a room link.
    var link = ""
    var roomLink = false
    var error = ""
    var seats = 1
    var turnMinutes = 0
    var subscribersFirst = true
    var skipAbsent = true
    /// Only who proved a name in the chat ("!join CODE").
    var twitchOnly = false
    var open = true
    var mic = false
    var camera = false
    var chat = true
    var round = 0
    var roundStartedAgo = 0
    var roundLeft = 0
    var playing: [QueueViewer] = []
    var line: [QueueViewer] = []
    /// On only with a relay; why not.
    var allowed = false
    var why = ""
    var seatsMost = 1
    /// When it came (systemUptime): the round's clock counts from here.
    var receivedAt: TimeInterval = 0
    /// A guest runs it for their stream (the host's state): its slot (0 nobody, the host itself) and name.
    var managerSlot = 0
    var managerName = ""
    /// We are that guest: the host's queue as the host told us (the guest's state), and the host's name.
    var remote = false
    var hostName = ""
    /// How many wait (the line the guest gets is cut to 100); -1 where not said: the line's own count.
    var lineCount = -1
    /// The round has a clock (roundLeft counts down); where not said, while roundLeft is above 0.
    var timed = false
    /// Whose Twitch chat is read for "!join" (its login), "" none.
    var chatOf = ""

    /// How many wait in line.
    var waiting: Int { lineCount >= 0 ? lineCount : line.count }

    init() {}

    init(_ o: [String: Any]) {
        known = true
        on = o["on"] as? Bool ?? false
        id = o["id"] as? String ?? ""
        link = o["link"] as? String ?? ""
        roomLink = o["roomLink"] as? Bool ?? false
        error = o["error"] as? String ?? ""
        seats = max(1, o["seats"] as? Int ?? 1)
        turnMinutes = o["turnMinutes"] as? Int ?? 0
        subscribersFirst = o["subscribersFirst"] as? Bool ?? true
        skipAbsent = o["skipAbsent"] as? Bool ?? true
        twitchOnly = o["twitchOnly"] as? Bool ?? false
        open = o["open"] as? Bool ?? true
        mic = o["mic"] as? Bool ?? false
        camera = o["camera"] as? Bool ?? false
        chat = o["chat"] as? Bool ?? true
        round = o["round"] as? Int ?? 0
        roundStartedAgo = o["roundStartedAgo"] as? Int ?? 0
        roundLeft = o["roundLeft"] as? Int ?? 0
        playing = (o["playing"] as? [[String: Any]] ?? []).map { QueueViewer($0) }
        line = (o["line"] as? [[String: Any]] ?? []).map { QueueViewer($0) }
        allowed = o["allowed"] as? Bool ?? false
        why = o["why"] as? String ?? ""
        seatsMost = max(1, o["seatsMost"] as? Int ?? 1)
        receivedAt = ProcessInfo.processInfo.systemUptime
        managerSlot = o["managerSlot"] as? Int ?? 0
        managerName = o["managerName"] as? String ?? ""
        remote = o["remote"] as? Bool ?? false
        hostName = o["hostName"] as? String ?? ""
        lineCount = o["lineCount"] as? Int ?? -1
        timed = o["timed"] as? Bool ?? (roundLeft > 0)
        chatOf = o["chatOf"] as? String ?? ""
    }

    /// Before the core says it (a core without the queue): the settings as kept.
    static func saved(_ s: AppSettings) -> HostQueue {
        var q = HostQueue()
        q.seats = s.queueSeats
        q.turnMinutes = s.queueTurnMinutes
        q.subscribersFirst = s.queueSubscribersFirst
        q.skipAbsent = s.queueSkipAbsent
        q.twitchOnly = s.queueTwitchOnly
        q.mic = s.queueMic
        q.camera = s.queueCamera
        q.chat = s.queueChat
        return q
    }

    /// What the stream's scenes show of it (web/js/live/scenes.js): when this changes, they are told again.
    var forScenes: String {
        [on ? "on" : "off", link, String(seats), playing.map(\.name).joined(separator: "\n"), line.map(\.name).joined(separator: "\n"), managerName]
            .joined(separator: "\u{1}")
    }

    /// The room panel's line (the desktop's PlayTogetherBar.qml): `remote` for the guest that runs the host's queue.
    func rowText(remote: Bool) -> String {
        if on {
            return managerName.isEmpty || remote ? "On · \(playing.count) playing, \(waiting) in line"
                : "\(managerName) runs it · \(playing.count) playing, \(waiting) in line"
        }
        if remote { return "\(hostName.isEmpty ? "The host" : hostName) lets you run their queue for your stream" }
        return managerName.isEmpty ? "Your viewers line up and play with you, in turns" : "\(managerName) runs it for their stream"
    }
}

/**
 Who presses the queue's keys on its screen: the host itself (HostShare, ct_host_queue_*), or a guest the host lets run
 its queue for their stream (Session, ct_session_queue_*: the host does them with its own queue).
 */
protocol QueueRunner: ObservableObject {
    /// The queue as its screen shows it.
    var queue: HostQueue { get }
    /// The guest's side: the host's queue, in the host's room.
    var runsQueueRemotely: Bool { get }
    func queueOn(_ on: Bool)
    func queueSet(_ change: [String: Any])
    func queueRoundOver()
    func queueKeepRound()
    func queueRemove(_ entry: String)
    func queueOwn(_ entry: String, _ which: Int, _ on: Bool)
    /// The host takes it back from the guest that runs it (nothing for the guest).
    func queueTakeBack()
}

extension HostShare: QueueRunner {
    var runsQueueRemotely: Bool { false }
    func queueTakeBack() { queueManager(0) }
}

extension HostShare {
    /// The state's "queue", for the queue's screen and (as it is) for the stream's scenes.
    func applyQueue(_ o: [String: Any]?) {
        queueState = o ?? [:]
        let q = o.map { HostQueue($0) } ?? HostQueue()
        // A guest runs it and changed how it works: kept for the next time, as the host's own changes (the desktop's too)
        if q.known && q.managerSlot != 0 { keepManagersChoices(q) }
        if q != queue { queue = q }
    }
}

// MARK: - the streamer's choices, kept for the next time

extension AppSettings {
    private var queueDefaults: UserDefaults { .standard }

    /// Viewers at once (1 to the room's free places).
    var queueSeats: Int {
        get { queueDefaults.object(forKey: "queue_seats") == nil ? 1 : max(1, queueDefaults.integer(forKey: "queue_seats")) }
        set { queueDefaults.set(newValue, forKey: "queue_seats") }
    }
    /// A turn lasts: 5, 15, 30 minutes, or 0 for no limit.
    var queueTurnMinutes: Int {
        get { queueDefaults.integer(forKey: "queue_turn_minutes") }
        set { queueDefaults.set(newValue, forKey: "queue_turn_minutes") }
    }
    var queueSkipAbsent: Bool {
        get { queueDefaults.object(forKey: "queue_skip_absent") == nil ? true : queueDefaults.bool(forKey: "queue_skip_absent") }
        set { queueDefaults.set(newValue, forKey: "queue_skip_absent") }
    }
    /// Subscribers, VIPs and moderators go ahead; only who proved a name in the chat gets a turn.
    var queueSubscribersFirst: Bool {
        get { queueDefaults.object(forKey: "queue_subscribers_first") == nil ? true : queueDefaults.bool(forKey: "queue_subscribers_first") }
        set { queueDefaults.set(newValue, forKey: "queue_subscribers_first") }
    }
    var queueTwitchOnly: Bool {
        get { queueDefaults.bool(forKey: "queue_twitch_only") }
        set { queueDefaults.set(newValue, forKey: "queue_twitch_only") }
    }
    /// For everybody from the queue: microphone, webcam, chat.
    var queueMic: Bool {
        get { queueDefaults.bool(forKey: "queue_mic") }
        set { queueDefaults.set(newValue, forKey: "queue_mic") }
    }
    var queueCamera: Bool {
        get { queueDefaults.bool(forKey: "queue_camera") }
        set { queueDefaults.set(newValue, forKey: "queue_camera") }
    }
    var queueChat: Bool {
        get { queueDefaults.object(forKey: "queue_chat") == nil ? true : queueDefaults.bool(forKey: "queue_chat") }
        set { queueDefaults.set(newValue, forKey: "queue_chat") }
    }

    /// All of it for ct_host_queue_set, before the queue goes on.
    var queueJson: String {
        ViewerQueues.json(["seats": queueSeats, "turnMinutes": queueTurnMinutes, "subscribersFirst": queueSubscribersFirst, "skipAbsent": queueSkipAbsent,
                           "twitchOnly": queueTwitchOnly, "open": true, "mic": queueMic, "camera": queueCamera, "chat": queueChat])
    }

    /// A change on the queue's screen, kept for the next time ("open" is for this time only, as the desktop's).
    func keepQueue(_ change: [String: Any]) {
        if let v = change["seats"] as? Int { queueSeats = v }
        if let v = change["turnMinutes"] as? Int { queueTurnMinutes = v }
        if let v = change["skipAbsent"] as? Bool { queueSkipAbsent = v }
        if let v = change["subscribersFirst"] as? Bool { queueSubscribersFirst = v }
        if let v = change["twitchOnly"] as? Bool { queueTwitchOnly = v }
        if let v = change["mic"] as? Bool { queueMic = v }
        if let v = change["camera"] as? Bool { queueCamera = v }
        if let v = change["chat"] as? Bool { queueChat = v }
    }
}

// MARK: - the streamer: the room panel's row and the queue's screen

/// The room panel's Viewer queue: how it stands, and Open (the desktop's row in PlayTogetherBar.qml).
struct ViewerQueueRow: View {
    @ObservedObject var host: HostShare
    @State private var open = false

    var body: some View {
        let q = host.queue
        PanelRow(title: "Viewer queue", text: q.rowText(remote: false), textColor: q.on ? Ct.good : Ct.textSoft) {
            PanelPill(text: "Open", icon: "people", id: "host.queue") { open = true }
        }
        .sheet(isPresented: $open) {
            ViewerQueueSheet(host: host) { open = false }.presentationDetents([.large])
        }
    }
}

/**
 The guest the host lets run its viewer queue for their stream: the room panel's row (while it does) and the same
 screen as the host's, closed when the host takes it back or we leave.
 */
struct GuestQueueRow: View {
    @ObservedObject var session: Session
    @State private var open = false

    var body: some View {
        let runs = session.runsQueue
        Group {
            if runs {
                let q = session.queue
                PanelRow(title: "Viewer queue", text: q.rowText(remote: true), textColor: q.on ? Ct.good : Ct.textSoft) {
                    PanelPill(text: "Open", icon: "people", id: "play.queue") { open = true }
                }
            }
        }
        .sheet(isPresented: $open) {
            ViewerQueueSheet(host: session) { open = false }.presentationDetents([.large])
        }
        .onChange(of: runs) { on in if !on { open = false } }
    }
}

/**
 The streamer's viewer queue, as the desktop's window (ViewerQueueWindow.qml): the relay note, On, the link with
 Copy, what everybody from the queue may use, who plays now with Round over and Keep them a round, who waits with
 each one's microphone, webcam and chat and a cross, and how the turns go. For the guest that runs the host's queue
 the same, in the host's words ("in Mika's room"); for the host while a guest runs it, who does, and Take it back.
 */
struct ViewerQueueSheet<Runner: QueueRunner>: View {
    @ObservedObject var host: Runner
    let close: () -> Void
    @State private var copied = false

    /// The state's queue, or the settings as kept where the core says nothing of one (the host's own only).
    private var q: HostQueue { host.queue.known || host.runsQueueRemotely ? host.queue : HostQueue.saved(AppSettings()) }
    /// We run the host's queue for our stream; the host's name.
    private var remote: Bool { host.runsQueueRemotely }
    private var hostName: String { q.hostName.isEmpty ? "the host" : q.hostName }

    var body: some View {
        ZStack {
            Ct.ground.ignoresSafeArea()
            VStack(alignment: .leading, spacing: 14) {
                header
                relayNote
                managerBanner
                ScrollView {
                    VStack(alignment: .leading, spacing: 14) {
                        linkPart
                        everybody
                        if q.on {
                            playingNow
                            inLine
                        }
                        turns
                    }
                    .padding(.bottom, 24)
                }
            }
            .padding(.horizontal, 20).padding(.top, 20)
            .frame(maxWidth: 680)
        }
    }

    // ---- the head

    private var header: some View {
        HStack(spacing: 12) {
            RoundedRectangle(cornerRadius: 12).fill(Sm.brand.opacity(0.18))
                .overlay(CtIcon(name: "people", color: Sm.soft).frame(width: 20, height: 20))
                .frame(width: 40, height: 40)
            VStack(alignment: .leading, spacing: 0) {
                Text("Viewer queue").font(Ct.font(20, .heavy)).foregroundColor(Ct.text)
                Text(remote ? "Your viewers line up and play in \(hostName)'s room, in turns." : "Your viewers line up and play with you, in turns.")
                    .font(Ct.font(12)).foregroundColor(Ct.textSoft).lineLimit(2)
            }
            .frame(maxWidth: .infinity, alignment: .leading)
            Text(q.on ? "On" : "Off").font(Ct.font(14, .heavy)).foregroundColor(Ct.text)
            let can = q.allowed || q.on
            Button { host.queueOn(!q.on) } label: { SmSwitchLook(on: q.on).opacity(can ? 1 : 0.45) }
                .buttonStyle(SmPress())
                .disabled(!can)
                .accessibilityLabel("Viewer queue on")
                .accessibilityValue(q.on ? "On" : "Off")
                .padFocus("queue.on", radius: 13) { if can { host.queueOn(!q.on) } }
            CtIconButton(icon: "close", label: "Close", size: 40, action: close)
        }
    }

    /// Through a relay, or why not.
    @ViewBuilder private var relayNote: some View {
        let relay = remote ? "Through \(hostName)'s relay: nobody in the queue learns an address." : "Through your relay: nobody in the queue learns your address."
        let text = !q.error.isEmpty ? q.error : q.allowed ? relay : q.why
        if !text.isEmpty { NoteBox(text: text, tone: q.allowed && q.error.isEmpty ? .good : .wait) }
    }

    /// A guest runs it for their stream: the host may still press everything, and take it back.
    @ViewBuilder private var managerBanner: some View {
        if !remote && !q.managerName.isEmpty {
            HStack(spacing: 10) {
                Text("\(q.managerName) runs the queue from their app: the card is on their stream, \"!join\" works in their chat. You can still change everything here.")
                    .font(Ct.font(13, .semibold)).foregroundColor(Color(hex: 0xD9CBFF)).fixedSize(horizontal: false, vertical: true)
                    .frame(maxWidth: .infinity, alignment: .leading)
                PanelPill(text: "Take it back", icon: "people", height: 34, id: "queue.takeback") { host.queueTakeBack() }
            }
            .padding(.horizontal, 12).padding(.vertical, 9)
            .background(RoundedRectangle(cornerRadius: 12).fill(Sm.brand.opacity(0.08)))
            .overlay(RoundedRectangle(cornerRadius: 12).stroke(Sm.brand.opacity(0.4), lineWidth: 1))
        }
    }

    // ---- the way in

    private var linkPart: some View {
        VStack(alignment: .leading, spacing: 8) {
            SectionLabel(text: "Your link")
            HStack(spacing: 8) {
                Text(q.link.isEmpty ? "Turn the queue on to get its link" : q.link)
                    .font(.system(size: 13, weight: .bold, design: .monospaced)).foregroundColor(q.link.isEmpty ? Ct.textDim : Color(hex: 0xE4DCFF))
                    .lineLimit(1).truncationMode(.middle)
                    .padding(.horizontal, 12).frame(maxWidth: .infinity, minHeight: 38, alignment: .leading)
                    .background(RoundedRectangle(cornerRadius: 10).fill(Ct.field))
                    .overlay(RoundedRectangle(cornerRadius: 10).stroke(Ct.lineStrong, lineWidth: 1))
                PanelPill(text: copied ? "Copied" : "Copy", icon: copied ? "check" : "copy", height: 38, id: "queue.copy") {
                    guard !q.link.isEmpty else { return }
                    UIPasteboard.general.string = q.link
                    copied = true
                    DispatchQueue.main.asyncAfter(deadline: .now() + 1.5) { copied = false }
                }
                .disabled(q.link.isEmpty)
                .opacity(q.link.isEmpty ? 0.45 : 1)
            }
            PanelHint(text: q.roomLink ? "Your room link leads to the queue while it is on; the stream shows it with a QR code for phones."
                      : "Without a room link of your own (a membership) the link is a long one; the stream shows it with a QR code for phones.")
            PanelHint(text: "Viewers type !join and the code their page shows in your chat while you are live: that proves their name.")
        }
    }

    /// What each one from the queue gets: a change here goes to all at once.
    private var everybody: some View {
        HStack(spacing: 10) {
            VStack(alignment: .leading, spacing: 1) {
                Text("For everybody from the queue").font(Ct.font(14, .heavy)).foregroundColor(Ct.text)
                Text("What each one gets; a change here goes to all at once. In the lists, a tap changes it for one.")
                    .font(Ct.font(12)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true)
            }
            .frame(maxWidth: .infinity, alignment: .leading)
            everybodySwitch("Mic", key: "mic", on: q.mic)
            everybodySwitch("Webcam", key: "camera", on: q.camera)
            everybodySwitch("Chat", key: "chat", on: q.chat)
        }
        .padding(.horizontal, 14).padding(.vertical, 10)
        .background(RoundedRectangle(cornerRadius: 14).fill(Color.white.opacity(0.025)))
        .overlay(RoundedRectangle(cornerRadius: 14).stroke(Ct.line, lineWidth: 1))
    }

    private func everybodySwitch(_ title: String, key: String, on: Bool) -> some View {
        Button { host.queueSet([key: !on]) } label: {
            VStack(spacing: 3) {
                Text(title).font(Ct.font(11, .bold)).foregroundColor(Ct.textDim)
                SmSwitchLook(on: on)
            }
            .contentShape(Rectangle())
        }
        .buttonStyle(SmPress())
        .accessibilityLabel(title)
        .accessibilityValue(on ? "On" : "Off")
        .padFocus("queue.all.\(key)", radius: 13) { host.queueSet([key: !on]) }
    }

    // ---- who plays

    private var playingNow: some View {
        VStack(alignment: .leading, spacing: 8) {
            TimelineView(.periodic(from: .now, by: 1)) { _ in
                Text("Playing now" + roundText).font(Ct.font(14, .heavy)).foregroundColor(Ct.text)
                    .fixedSize(horizontal: false, vertical: true)
            }
            if q.playing.isEmpty {
                Text(q.line.isEmpty ? "Nobody yet. As soon as somebody is in line, they are called." : "Calling the first ones…")
                    .font(Ct.font(13)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true)
            }
            ForEach(q.playing) { e in QueueViewerRow(host: host, e: e, numbered: false) }
            Flow(spacing: 10) {
                Button { host.queueRoundOver() } label: {
                    IconLabel(text: q.line.isEmpty ? "Round over" : "Round over: next \(min(q.seats, q.waiting))", icon: "skip")
                }
                .buttonStyle(PillButtonStyle(kind: "brand"))
                .disabled(q.line.isEmpty && q.playing.isEmpty)
                .padFocus("queue.roundover", radius: 22) { if !(q.line.isEmpty && q.playing.isEmpty) { host.queueRoundOver() } }
                PanelPill(text: "Keep them a round", icon: "clock", height: 34, id: "queue.keepround") {
                    if !q.playing.isEmpty { host.queueKeepRound() }
                }
                .disabled(q.playing.isEmpty)
                .opacity(q.playing.isEmpty ? 0.45 : 1)
            }
            .padding(.top, 4)
        }
        .padding(12)
        .frame(maxWidth: .infinity, alignment: .leading)
        .background(RoundedRectangle(cornerRadius: 16).fill(Sm.brand.opacity(0.06)))
        .overlay(RoundedRectangle(cornerRadius: 16).stroke(Sm.brand.opacity(0.4), lineWidth: 1))
    }

    /// "  ·  Round 2, 4:12 left" or "  ·  Round 2, for 6 min"; the clock goes on between states.
    private var roundText: String {
        guard q.round > 0 else { return "" }
        let gone = Int((ProcessInfo.processInfo.systemUptime - q.receivedAt) * 1000)
        if q.timed {
            let s = max(0, Int((Double(q.roundLeft - gone) / 1000).rounded(.up)))
            return "  ·  Round \(q.round), \(s / 60):\(String(format: "%02d", s % 60)) left"
        }
        let m = max(0, q.roundStartedAgo + gone) / 60000
        return "  ·  Round \(q.round), for " + (m < 1 ? "less than a minute" : m == 1 ? "1 min" : "\(m) min")
    }

    // ---- who waits

    private var inLine: some View {
        VStack(alignment: .leading, spacing: 8) {
            Text("In line  ·  \(q.waiting)" + (q.subscribersFirst ? " · subscribers and VIPs first" : "")).font(Ct.font(14, .heavy)).foregroundColor(Ct.text)
            if q.line.isEmpty {
                Text("Nobody waits. Put the link on your stream.").font(Ct.font(13)).foregroundColor(Ct.textDim)
                    .fixedSize(horizontal: false, vertical: true)
            }
            ForEach(q.line) { e in QueueViewerRow(host: host, e: e, numbered: true) }
        }
        .padding(12)
        .frame(maxWidth: .infinity, alignment: .leading)
        .background(RoundedRectangle(cornerRadius: 16).fill(Color.white.opacity(0.025)))
        .overlay(RoundedRectangle(cornerRadius: 16).stroke(Ct.line, lineWidth: 1))
    }

    // ---- how it works

    private var turns: some View {
        let lengths = [5, 15, 30, 0]
        let most = max(1, q.seatsMost)
        let seats = min(q.seats, most)
        return VStack(alignment: .leading, spacing: 12) {
            SectionLabel(text: "Turns")
            PanelRow(title: "Viewers at once",
                     text: seats > 4 ? "Many games only see 4 controllers. On a console, everybody plays on the one controller."
                         : "How many play with you in one round; on a console they share your one controller.") {
                HStack(spacing: 8) {
                    SquareButton(icon: "minus", label: "Fewer", enabled: seats > 1, id: "queue.fewer") { host.queueSet(["seats": seats - 1]) }
                    Text("\(seats)").font(Ct.font(18, .heavy)).foregroundColor(Ct.text).frame(minWidth: 22)
                    SquareButton(icon: "plus", label: "More", enabled: seats < most, id: "queue.more") { host.queueSet(["seats": seats + 1]) }
                }
            }
            VStack(alignment: .leading, spacing: 6) {
                Text("A turn lasts").font(Ct.font(15, .heavy)).foregroundColor(Ct.text)
                SmSegmented(labels: ["5 min", "15 min", "30 min", "No limit"], selected: lengths.firstIndex(of: q.turnMinutes) ?? 0, height: 40,
                            id: "queue.turn") { host.queueSet(["turnMinutes": lengths[$0]]) }
                PanelHint(text: q.turnMinutes == 0 ? "No limit: until you press Round over, for whole rounds of a game."
                          : "The round ends by itself; Round over ends it sooner.")
            }
            PanelSwitch(title: "Subscribers first", text: "Subscribers, VIPs and moderators go ahead of the others",
                        on: q.subscribersFirst, id: "queue.subscribers") { host.queueSet(["subscribersFirst": $0]) }
            PanelSwitch(title: "Skip who isn't there", text: "Who does not come in within a minute of being called loses the turn",
                        on: q.skipAbsent, id: "queue.skip") { host.queueSet(["skipAbsent": $0]) }
            PanelSwitch(title: "Only with a name from the chat",
                        text: q.twitchOnly ? "Only who typed !join and their code in your chat is called" : "Off: a name typed on the page gets a turn too",
                        on: q.twitchOnly, id: "queue.named") { host.queueSet(["twitchOnly": $0]) }
            if q.on {
                PanelSwitch(title: "Newcomers may get in line", text: q.open ? "Switch off to let only who waits play" : "Closed: nobody new gets in line",
                            on: q.open, id: "queue.open") { host.queueSet(["open": $0]) }
            }
        }
    }
}

/// One viewer: their place, their letter, their name and badges, what they are doing, their three rights, and out.
private struct QueueViewerRow<Runner: QueueRunner>: View {
    @ObservedObject var host: Runner
    let e: QueueViewer
    let numbered: Bool

    var body: some View {
        HStack(spacing: 8) {
            if numbered {
                Text(e.place > 0 ? "\(e.place)" : "").font(Ct.font(13, .heavy)).foregroundColor(Ct.textDim).frame(width: 22)
            }
            // Their letter on a colour of their name's, as the desktop's
            let first = e.name.unicodeScalars.first.map { Double($0.value) } ?? 63
            Circle().fill(Color(hue: (first * 37).truncatingRemainder(dividingBy: 360) / 360, saturation: 0.57, brightness: 0.87))
                .overlay(Text(e.name.isEmpty ? "?" : String(e.name.prefix(1)).uppercased()).font(Ct.font(14, .black)).foregroundColor(Color(hex: 0x120E26)))
                .frame(width: 32, height: 32)
            VStack(alignment: .leading, spacing: 1) {
                HStack(spacing: 6) {
                    Text(e.name).font(Ct.font(14, .heavy)).foregroundColor(Ct.text).lineLimit(1)
                    // Only a Twitch name the streamer's app proved has these (a phone's never reads its chat)
                    ForEach([e.sub ? "SUB" : "", e.vip ? "VIP" : "", e.mod ? "MOD" : ""].filter { !$0.isEmpty }, id: \.self) { b in
                        Text(b).font(Ct.font(10, .black)).foregroundColor(b == "VIP" ? Color(hex: 0xFFC3DF) : Color(hex: 0xD9C4FF))
                            .padding(.horizontal, 6).frame(height: 17)
                            .background(RoundedRectangle(cornerRadius: 5).fill(b == "VIP" ? Ct.brandTo.opacity(0.22) : Color(hex: 0xA970FF).opacity(0.24)))
                    }
                }
                Text(about).font(Ct.font(12, .semibold)).lineLimit(1)
                    .foregroundColor(e.state == "playing" && e.away ? Ct.wait : e.ready || e.state == "playing" ? Color(hex: 0x9CE9C8) : Color(hex: 0xF3CF86))
            }
            .frame(maxWidth: .infinity, alignment: .leading)
            QueueRight(allowed: e.mic, own: e.ownMic, icon: "mic", tip: "Microphone for \(e.name)", id: "queue.\(e.id).mic") { host.queueOwn(e.id, 0, !e.mic) }
            QueueRight(allowed: e.camera, own: e.ownCamera, icon: "camera", tip: "Webcam for \(e.name)", id: "queue.\(e.id).camera") {
                host.queueOwn(e.id, 1, !e.camera)
            }
            QueueRight(allowed: e.chat, own: e.ownChat, icon: "chat", tip: "Chat for \(e.name)", id: "queue.\(e.id).chat") { host.queueOwn(e.id, 2, !e.chat) }
            SquareButton(icon: "close", label: numbered ? "Take \(e.name) out of the line" : "End \(e.name)'s turn", size: 34, id: "queue.\(e.id).out") {
                host.queueRemove(e.id)
            }
        }
    }

    /// "Controller ready · phone" and the like, under the name.
    private var about: String {
        let how = e.kind == "phone" ? "phone" : e.kind == "app" ? "app" : "browser"
        if e.state == "called" { return "Called, coming in · \(how)" }
        if e.state == "playing" { return e.away ? "Connection lost, may come back" : "Plays · \(how)" }
        return (e.ready ? "Controller ready" : "No controller yet") + " · " + how
    }
}

/// A right of one viewer: lit when allowed, struck through when not, an amber ring and dot when changed for this one.
private struct QueueRight: View {
    let allowed: Bool
    let own: Bool
    let icon: String
    let tip: String
    let id: String
    let action: () -> Void

    var body: some View {
        Button(action: action) {
            ZStack {
                RoundedRectangle(cornerRadius: 10).fill(allowed ? Sm.brand.opacity(0.26) : Color.white.opacity(0.04))
                CtIcon(name: icon, color: allowed ? Color(hex: 0xE4D8FF) : Color(hex: 0x6D6790)).frame(width: 17, height: 17)
                if !allowed {
                    Capsule().fill(Color(hex: 0x8D87B0)).frame(width: 22, height: 2).rotationEffect(.degrees(-45))
                }
            }
            .frame(width: 44, height: 34)
            .overlay(RoundedRectangle(cornerRadius: 10).stroke(own ? Ct.wait : Color.clear, lineWidth: 1.5))
            .overlay(alignment: .topTrailing) {
                if own { Circle().fill(Ct.wait).frame(width: 8, height: 8).offset(x: 3, y: -3) }
            }
            .contentShape(Rectangle())
        }
        .buttonStyle(SmPress())
        .accessibilityLabel(tip)
        .accessibilityValue(allowed ? "On" : "Off")
        .padFocus(id, radius: 10, action)
    }
}
