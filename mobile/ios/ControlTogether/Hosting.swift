// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Sharing one's own console or game computer with friends from this iPhone or iPad (ct_host_*):
// the desktop app's Host page in short. iOS lets it run while the app is open.

import CTCore
import SwiftUI
import UIKit

struct Knock: Identifiable, Equatable {
    let id: String
    let name: String
}

final class HostShare: ObservableObject {
    @Published private(set) var invite = ""
    @Published private(set) var problem = ""
    @Published private(set) var mode = "together"
    @Published private(set) var locked = false
    @Published private(set) var players: [Player] = []
    @Published private(set) var pending: [Knock] = []
    @Published private(set) var chat: [ChatLine] = []
    private var handle: OpaquePointer?

    init(name: String, avatar: Data?, maxGuests: Int) {
        var cb = ct_callbacks()
        cb.user = Unmanaged.passUnretained(self).toOpaque()
        cb.http_post = { _, answer, url, body, timeout in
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
            payload.withUnsafeBytes { raw in ct_http_answer(answer, status, raw.bindMemory(to: CChar.self).baseAddress, payload.count) }
            return 1
        }
        cb.state = { user, json in
            guard let user, let json, let data = String(cString: json).data(using: .utf8),
                  let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any] else { return }
            let h = Unmanaged<HostShare>.fromOpaque(user).takeUnretainedValue()
            let players = (o["players"] as? [[String: Any]] ?? []).map { p in
                Player(slot: p["slot"] as? Int ?? 0, name: p["name"] as? String ?? "", host: p["host"] as? Bool ?? false,
                       inControl: p["inControl"] as? Bool ?? false, canControl: p["canControl"] as? Bool ?? false,
                       controller: p["controller"] as? Int ?? 0, web: p["web"] as? Bool ?? false, supporter: false, mayWake: false,
                       battery: p["battery"] as? Int ?? 255, media: p["media"] as? Int ?? 0, avatar: "")
            }
            let pending = (o["pending"] as? [[String: Any]] ?? []).map { Knock(id: $0["id"] as? String ?? "", name: $0["name"] as? String ?? "") }
            let mode = o["mode"] as? String ?? "together"
            let locked = o["locked"] as? Bool ?? false
            DispatchQueue.main.async {
                h.players = players
                h.pending = pending
                h.mode = mode
                h.locked = locked
            }
        }
        cb.chat = { user, json in
            guard let user, let json, let data = String(cString: json).data(using: .utf8),
                  let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any] else { return }
            let h = Unmanaged<HostShare>.fromOpaque(user).takeUnretainedValue()
            let line = ChatLine(seq: o["seq"] as? Int ?? 0, up: 0, slot: o["slot"] as? Int ?? 0, name: o["name"] as? String ?? "",
                                text: o["text"] as? String ?? "", own: o["own"] as? Bool ?? false, history: false)
            DispatchQueue.main.async { h.chat = (h.chat.filter { $0.seq != line.seq } + [line]).suffix(200).map { $0 } }
        }
        var error = [CChar](repeating: 0, count: 256)
        let a = avatar ?? Data()
        handle = a.withUnsafeBytes {
            ct_host_new(name, a.isEmpty ? nil : $0.bindMemory(to: UInt8.self).baseAddress, a.count, Int32(maxGuests), 0, &cb, &error, error.count)
        }
    }

    /// Starts sharing what `session` plays; the invite comes into `invite`.
    func start(_ session: ConsoleSession) {
        guard let h = handle else { problem = "Sharing could not start here."; return }
        let address = Self.localAddress()
        DispatchQueue.global().async { [weak self] in
            var invite = [CChar](repeating: 0, count: 2048)
            var why = [CChar](repeating: 0, count: 256)
            let ok = ct_host_start(h, address, &invite, invite.count, &why, why.count) != 0
            let text = String(cString: invite)
            let reason = String(cString: why)
            DispatchQueue.main.async {
                guard let self else { return }
                if ok {
                    self.invite = Rooms.shown(text)
                    session.shareWith(h)
                } else {
                    self.problem = reason.isEmpty ? "Sharing could not start here." : reason
                }
            }
        }
    }

    func setMode(_ m: Int32) { if let h = handle { ct_host_set_mode(h, m) } }
    func admit(_ k: Knock, _ allow: Bool) { if let h = handle { ct_host_admit(h, k.id, allow ? 1 : 0) } }
    func kick(_ slot: Int) { if let h = handle { ct_host_kick(h, Int32(slot)) } }
    func lock(_ on: Bool) { if let h = handle { ct_host_lock(h, on ? 1 : 0) } }
    func say(_ text: String) { if let h = handle, !text.isEmpty { _ = ct_host_chat(h, text) } }

    func close() {
        guard let h = handle else { return }
        handle = nil
        DispatchQueue.global().async { ct_host_free(h) }
    }

    /// This device's address on its Wi-Fi, for friends at home; the meeting point finds it for the rest.
    static func localAddress() -> String {
        var address = ""
        var list: UnsafeMutablePointer<ifaddrs>?
        guard getifaddrs(&list) == 0, let first = list else { return "" }
        defer { freeifaddrs(list) }
        var p: UnsafeMutablePointer<ifaddrs>? = first
        while let i = p {
            let name = String(cString: i.pointee.ifa_name)
            if let sa = i.pointee.ifa_addr, sa.pointee.sa_family == UInt8(AF_INET), name == "en0" {
                var host = [CChar](repeating: 0, count: Int(NI_MAXHOST))
                if getnameinfo(sa, socklen_t(sa.pointee.sa_len), &host, socklen_t(host.count), nil, 0, NI_NUMERICHOST) == 0 {
                    address = String(cString: host)
                }
            }
            p = i.pointee.ifa_next
        }
        return address
    }
}

/// The sharing panel: the invite to send, who is here, who knocks, how everybody plays, the chat.
struct HostPanel: View {
    @ObservedObject var host: HostShare
    let stop: () -> Void
    let close: () -> Void
    @State private var text = ""

    var body: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 10) {
                Text("Sharing with friends").font(Ct.font(22, .bold)).foregroundColor(Ct.text)
                if !host.problem.isEmpty {
                    Text(host.problem).font(Ct.font(14)).foregroundColor(Ct.bad)
                } else if host.invite.isEmpty {
                    Text("Getting the invite ready…").font(Ct.font(14)).foregroundColor(Ct.textSoft)
                } else {
                    Text("Send them this invite: they join with the app, here or on a computer.").font(Ct.font(14)).foregroundColor(Ct.textSoft)
                    Text(host.invite).font(Ct.font(12)).foregroundColor(Ct.text).lineLimit(2)
                        .padding(10).frame(maxWidth: .infinity, alignment: .leading).background(RoundedRectangle(cornerRadius: 10).fill(Ct.field))
                    Flow(spacing: 8) {
                        ShareLink(item: host.invite) { Text("Share") }.buttonStyle(CtButtonStyle())
                        Button("Copy") { UIPasteboard.general.string = host.invite }.buttonStyle(CtButtonStyle(primary: false))
                    }
                }
                Text("HOW EVERYBODY PLAYS").font(Ct.font(12, .bold)).foregroundColor(Ct.heading).padding(.top, 8)
                Flow(spacing: 6) {
                    ForEach([(Int32(0), "together", "Together"), (1, "turns", "One at a time"), (2, "host", "Only me")], id: \.1) { m in
                        Button(m.2) { host.setMode(m.0) }.buttonStyle(CtButtonStyle(primary: host.mode == m.1))
                    }
                }
                Text("WHO IS HERE").font(Ct.font(12, .bold)).foregroundColor(Ct.heading).padding(.top, 8)
                ForEach(host.players) { p in
                    HStack {
                        VStack(alignment: .leading, spacing: 2) {
                            Text(p.name + (p.host ? " (you)" : "")).font(Ct.font(15, .semibold)).foregroundColor(Ct.text)
                            Text(p.inControl ? "Plays now" : p.canControl ? "Plays" : "Watches").font(Ct.font(12)).foregroundColor(Ct.textDim)
                        }
                        Spacer()
                        if !p.host { Button("Remove") { host.kick(p.slot) }.buttonStyle(CtButtonStyle(primary: false)) }
                    }
                }
                ForEach(host.pending) { k in
                    HStack {
                        Text("\(k.name) would like to join").font(Ct.font(15, .semibold)).foregroundColor(Ct.text)
                        Spacer()
                        Button("Let in") { host.admit(k, true) }.buttonStyle(CtButtonStyle())
                        Button("No") { host.admit(k, false) }.buttonStyle(CtButtonStyle(primary: false))
                    }
                }
                Text("CHAT").font(Ct.font(12, .bold)).foregroundColor(Ct.heading).padding(.top, 8)
                ForEach(host.chat.suffix(6)) { m in
                    Text("\(m.name): \(m.text)").font(Ct.font(13)).foregroundColor(Ct.textSoft)
                }
                TextField("", text: $text, prompt: Text("Say something").foregroundColor(Ct.textDim))
                    .font(Ct.font(14)).foregroundColor(Ct.text).padding(10).background(RoundedRectangle(cornerRadius: 10).fill(Ct.field))
                    .onSubmit { host.say(text); text = "" }
                Flow(spacing: 8) {
                    Button(host.locked ? "Open again" : "Close the room") { host.lock(!host.locked) }.buttonStyle(CtButtonStyle(primary: false))
                    Button("Stop sharing") { stop() }.buttonStyle(CtButtonStyle(primary: false))
                    Button("Back to the game") { close() }.buttonStyle(CtButtonStyle())
                }
                .padding(.top, 8)
            }
            .padding(20)
        }
        .frame(maxWidth: 520, maxHeight: 640)
        .background(RoundedRectangle(cornerRadius: 22).fill(Ct.card))
        .padding(16)
    }
}
