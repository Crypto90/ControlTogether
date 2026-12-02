// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// One visit to a friend's session through the shared core (mobile/core/include/ctmobile.h): it
// joins on a thread of its own, hands the picture to the display layer and the sound to the
// speaker, takes the controller, and publishes what happens for the views.

import CTCore
import Foundation

struct Player: Identifiable, Equatable {
    var id: Int { slot }
    let slot: Int
    let name: String
    let host: Bool
    let inControl: Bool
    let canControl: Bool
    let controller: Int
    let web: Bool
    let supporter: Bool
    let mayWake: Bool
}

struct RoomState: Equatable {
    let you: Int
    let mode: String
    let width: Int
    let height: Int
    let source: Int
    let asleep: Bool
    let players: [Player]

    var me: Player? { players.first { $0.slot == you } }
    var hostName: String { players.first { $0.host }?.name ?? "" }

    static func parse(_ json: String) -> RoomState? {
        guard let data = json.data(using: .utf8),
              let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any] else { return nil }
        let list = o["players"] as? [[String: Any]] ?? []
        return RoomState(
            you: o["you"] as? Int ?? 0,
            mode: o["mode"] as? String ?? "",
            width: o["width"] as? Int ?? 0,
            height: o["height"] as? Int ?? 0,
            source: o["source"] as? Int ?? 0,
            asleep: o["asleep"] as? Bool ?? false,
            players: list.map { p in
                Player(
                    slot: p["slot"] as? Int ?? 0, name: p["name"] as? String ?? "",
                    host: p["host"] as? Bool ?? false, inControl: p["inControl"] as? Bool ?? false,
                    canControl: p["canControl"] as? Bool ?? false, controller: p["controller"] as? Int ?? 0,
                    web: p["web"] as? Bool ?? false, supporter: p["supporter"] as? Bool ?? false,
                    mayWake: p["mayWake"] as? Bool ?? false)
            })
    }
}

struct ChatLine: Identifiable, Equatable {
    var id: String { "\(seq)-\(up)" }
    let seq: Int
    let up: Int
    let slot: Int
    let name: String
    let text: String
    let own: Bool
    let history: Bool
}

struct Stats: Equatable {
    let rtt: Int
    let fps: Double
    let kbps: Double
    let lost: Int
}

enum Phase: Equatable {
    case connecting, waiting, playing
    case failed(String)
    case ended(Int32)
}

struct PadState: Equatable {
    var buttons: UInt32 = 0
    var l2: UInt8 = 0
    var r2: UInt8 = 0
    var lx: Int16 = 0
    var ly: Int16 = 0
    var rx: Int16 = 0
    var ry: Int16 = 0

    /// Two sources together (a controller and the touch controls): both count.
    func merged(_ o: PadState) -> PadState {
        func bigger(_ a: Int16, _ b: Int16) -> Int16 { abs(Int(a)) >= abs(Int(b)) ? a : b }
        return PadState(buttons: buttons | o.buttons, l2: max(l2, o.l2), r2: max(r2, o.r2),
                        lx: bigger(lx, o.lx), ly: bigger(ly, o.ly), rx: bigger(rx, o.rx), ry: bigger(ry, o.ry))
    }
}

final class Session: ObservableObject {
    @Published private(set) var phase: Phase = .connecting
    @Published private(set) var room: RoomState?
    @Published private(set) var chat: [ChatLine] = []
    @Published private(set) var stats: Stats?
    @Published private(set) var talking = false
    @Published private(set) var muted = false

    let video = VideoLayer()
    private let audio = AudioOut()
    private let invite: String
    private let name: String
    private let playerId: UInt64
    private var controller: Int32
    private let lock = NSLock()
    private var handle: OpaquePointer?
    private var started = false
    private var connecting = false
    private var closed = false

    init(invite: String, name: String, playerId: UInt64, controller: Int32) {
        self.invite = invite
        self.name = name
        self.playerId = playerId
        self.controller = controller
        video.onNeedKeyframe = { [weak self] in self?.requestKeyframe() }
        audio.onMic = { [weak self] pcm, frames, rate in
            self?.withHandle { ct_session_mic($0, pcm, frames, Int32(rate)) }
        }
    }

    /// The voice chat: our microphone on or off (iOS asks for it the first time).
    func talk(_ on: Bool) {
        withHandle { ct_session_set_mic($0, on ? 1 : 0, muted ? 1 : 0) }
        talking = on
        audio.microphone(on)
    }

    func mute(_ on: Bool) {
        muted = on
        withHandle { ct_session_set_mic($0, talking ? 1 : 0, on ? 1 : 0) }
    }

    func begin() {
        Thread.detachNewThread { [self] in
            var cb = ct_callbacks()
            cb.user = Unmanaged.passUnretained(self).toOpaque()
            cb.http_post = { user, answer, url, body, timeout in
                guard let url = url.flatMap({ URL(string: String(cString: $0)) }) else { return 0 }
                var request = URLRequest(url: url, timeoutInterval: TimeInterval(timeout) / 1000)
                request.httpMethod = "POST"
                request.setValue("application/x-www-form-urlencoded", forHTTPHeaderField: "Content-Type")
                request.httpBody = body.map { Data(String(cString: $0).utf8) }
                let done = DispatchSemaphore(value: 0)
                var status: Int32 = -1
                var payload = Data()
                URLSession.shared.dataTask(with: request) { data, response, _ in
                    if let r = response as? HTTPURLResponse {
                        status = Int32(r.statusCode)
                        payload = (data ?? Data()).prefix(64 * 1024)
                    }
                    done.signal()
                }.resume()
                done.wait()
                if status < 0 { return 0 }
                payload.withUnsafeBytes { raw in
                    ct_http_answer(answer, status, raw.bindMemory(to: CChar.self).baseAddress, payload.count)
                }
                return 1
            }
            cb.waiting = { user in Session.of(user).publish { $0.phase = .waiting } }
            cb.state = { user, json in
                guard let json, let state = RoomState.parse(String(cString: json)) else { return }
                Session.of(user).publish { $0.room = state }
            }
            cb.video_config = { user, codec, _, _, data, size in
                guard let data else { return }
                Session.of(user).video.configure(codec: codec, data: Data(bytes: data, count: size))
            }
            cb.video_frame = { user, data, size, key, _ in
                guard let data else { return }
                Session.of(user).video.frame(Data(bytes: data, count: size), key: key != 0)
            }
            cb.audio = { user, stream, pcm, frames, channels, rate in
                guard let pcm else { return }
                Session.of(user).audio.play(stream: stream, pcm, frames: Int(frames), channels: Int(channels), rate: Double(rate))
            }
            cb.chat = { user, json in
                guard let json else { return }
                Session.of(user).addChat(String(cString: json))
            }
            cb.ended = { user, reason in Session.of(user).publish { $0.phase = .ended(reason) } }

            var error = [CChar](repeating: 0, count: 256)
            let h = ct_session_new(invite, name, playerId, controller, &cb, &error, error.count)
            guard let h else {
                let why = String(cString: error)
                publish { $0.phase = .failed(why.isEmpty ? "This is not an invite." : why) }
                return
            }
            lock.lock()
            if closed { lock.unlock(); ct_session_free(h); return }
            handle = h
            connecting = true
            lock.unlock()

            let ok = ct_session_connect(h, &error, error.count) != 0
            lock.lock()
            connecting = false
            if closed { lock.unlock(); ct_session_free(h); audio.stop(); return }
            if !ok {
                lock.unlock()
                let why = String(cString: error)
                publish { $0.phase = .failed(why.isEmpty ? "The host could not be reached." : why) }
                return
            }
            ct_session_start(h)
            started = true
            lock.unlock()
            publish { $0.phase = .playing }

            // The numbers for the statistics, once a second
            var buf = [CChar](repeating: 0, count: 512)
            while true {
                Thread.sleep(forTimeInterval: 1)
                lock.lock()
                guard !closed, let h = handle else { lock.unlock(); return }
                ct_session_stats_json(h, &buf, buf.count)
                lock.unlock()
                if let data = String(cString: buf).data(using: .utf8),
                   let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any] {
                    let s = Stats(rtt: o["rtt"] as? Int ?? 0, fps: o["fps"] as? Double ?? 0,
                                  kbps: o["kbps"] as? Double ?? 0, lost: o["lost"] as? Int ?? 0)
                    publish { $0.stats = s }
                }
            }
        }
    }

    private static func of(_ user: UnsafeMutableRawPointer?) -> Session {
        Unmanaged<Session>.fromOpaque(user!).takeUnretainedValue()
    }

    private func publish(_ change: @escaping (Session) -> Void) {
        DispatchQueue.main.async { change(self) }
    }

    private func addChat(_ json: String) {
        guard let data = json.data(using: .utf8),
              let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any] else { return }
        let line = ChatLine(seq: o["seq"] as? Int ?? 0, up: o["up"] as? Int ?? 0, slot: o["slot"] as? Int ?? 0,
                            name: o["name"] as? String ?? "", text: o["text"] as? String ?? "",
                            own: o["own"] as? Bool ?? false, history: o["history"] as? Bool ?? false)
        publish { s in
            var list = s.chat.filter { !($0.seq == line.seq && line.seq != 0) }
            list.append(line)
            s.chat = Array(list.sorted { $0.seq < $1.seq }.suffix(200))
        }
    }

    private func withHandle(_ body: (OpaquePointer) -> Void) {
        lock.lock()
        defer { lock.unlock() }
        if started, !closed, let h = handle { body(h) }
    }

    func setPad(_ p: PadState) {
        withHandle { h in
            var pad = ct_pad(buttons: p.buttons, l2: p.l2, r2: p.r2, left_x: p.lx, left_y: p.ly, right_x: p.rx, right_y: p.ry)
            ct_session_set_pad(h, &pad)
        }
    }

    func setController(_ kind: Int32) {
        controller = kind
        withHandle { ct_session_set_controller($0, kind) }
    }

    func send(_ text: String) {
        let t = text.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !t.isEmpty else { return }
        withHandle { _ = ct_session_chat($0, t) }
    }

    func read(_ seq: Int) { withHandle { ct_session_chat_read($0, UInt32(seq)) } }
    func wake() { withHandle { ct_session_wake($0) } }
    func requestKeyframe() { withHandle { ct_session_request_keyframe($0) } }

    /// Leaves: says goodbye to the host off the main thread.
    func close() {
        lock.lock()
        if closed { lock.unlock(); return }
        closed = true
        let h = handle
        handle = nil
        if let h { ct_session_cancel(h) }
        let joining = connecting
        lock.unlock()
        if joining { return } // the joining thread frees it once connect has returned
        DispatchQueue.global().async { [audio] in
            if let h { ct_session_free(h) }
            audio.stop()
        }
    }
}
