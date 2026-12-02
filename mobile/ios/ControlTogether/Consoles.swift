// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Your PS5 or PS4: the consoles this app is registered with, the ones the network shows,
// registering with the console's PIN and the PSN account (Sony's own sign-in page, as the desktop
// app does it), and playing on one through the shared core (ct_finder, ct_console_*): the same
// picture and sound path as a friend's session.

import CTCore
import SwiftUI
import UIKit
import WebKit

struct FoundConsole: Identifiable, Equatable {
    var id: String { host }
    let host: String
    let name: String
    let ps5: Bool
    let target: Int32
    /// "ready", "standby" (resting) or "unknown".
    let state: String
    let consoleId: String
    let running: String
}

struct MyConsole: Codable, Identifiable, Equatable {
    var id: String { consoleId.isEmpty ? host : consoleId }
    let consoleId: String
    var host: String
    let name: String
    let ps5: Bool
    /// What ct_console_register gave ({"key","morning",...}).
    let registration: String

    var key: String {
        guard let data = registration.data(using: .utf8),
              let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any] else { return "" }
        return o["key"] as? String ?? ""
    }
}

/// Registered consoles, the PSN account id and the picture asked, kept in UserDefaults.
final class ConsoleStore {
    private let d = UserDefaults.standard

    var list: [MyConsole] {
        get { (try? JSONDecoder().decode([MyConsole].self, from: d.data(forKey: "consoles") ?? Data())) ?? [] }
        set { d.set(try? JSONEncoder().encode(newValue), forKey: "consoles") }
    }

    func keep(_ c: MyConsole) -> [MyConsole] {
        list = [c] + list.filter { $0.id != c.id && $0.host != c.host }
        return list
    }

    func forget(_ c: MyConsole) -> [MyConsole] {
        list = list.filter { $0 != c }
        return list
    }

    /// A console that moved to another address: the new one kept.
    func moved(id: String, host: String) {
        if list.contains(where: { $0.consoleId == id && $0.host != host }) {
            list = list.map { var c = $0; if c.consoleId == id { c.host = host }; return c }
        }
    }

    var accountId: String { get { d.string(forKey: "psn_account_id") ?? "" } set { d.set(newValue, forKey: "psn_account_id") } }
    var height: Int { let h = d.integer(forKey: "console_height"); return h == 0 ? 720 : h }
    var fps: Int { let f = d.integer(forKey: "console_fps"); return f == 0 ? 60 : f }
}

/// Looking for consoles on the network while it lives.
final class ConsoleFinder: ObservableObject {
    @Published private(set) var found: [String: FoundConsole] = [:]
    private var handle: OpaquePointer?

    init(address: String = "") {
        handle = ct_finder_new(address, { user, json in
            guard let user, let json, let data = String(cString: json).data(using: .utf8),
                  let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any] else { return }
            let finder = Unmanaged<ConsoleFinder>.fromOpaque(user).takeUnretainedValue()
            let c = FoundConsole(host: o["host"] as? String ?? "", name: o["name"] as? String ?? "", ps5: o["ps5"] as? Bool ?? true,
                                 target: Int32(o["target"] as? Int ?? 0), state: o["state"] as? String ?? "",
                                 consoleId: o["id"] as? String ?? "", running: o["running"] as? String ?? "")
            DispatchQueue.main.async { finder.found[c.host] = c }
        }, Unmanaged.passUnretained(self).toOpaque())
    }

    var works: Bool { handle != nil }

    func close() {
        guard let h = handle else { return }
        handle = nil
        DispatchQueue.global().async { ct_finder_free(h) }
    }

    deinit { if let h = handle { ct_finder_free(h) } }
}

/// The PSN account id through Sony's own sign-in page: its redirect's code becomes a token, which tells the id.
enum Psn {
    static let clientId = "ba495a24-818c-472b-b12d-ff231c1b5745"
    static let clientSecret = "mvaiZkRsAsI1IBkY"
    static let scope = "psn:clientapp referenceDataService:countryConfig.read pushNotification:webSocket.desktop.connect sessionManager:remotePlaySession.system.update"
    static let redirect = "https://remoteplay.dl.playstation.net/remoteplay/redirect"
    static let tokenURL = "https://auth.api.sonyentertainmentnetwork.com/2.0/oauth/token"
    static var loginURL: URL {
        let s = scope.addingPercentEncoding(withAllowedCharacters: .alphanumerics) ?? ""
        return URL(string: "https://auth.api.sonyentertainmentnetwork.com/2.0/oauth/authorize?service_entity=urn:service-entity:psn"
            + "&response_type=code&client_id=\(clientId)&redirect_uri=\(redirect)&scope=\(s)"
            + "&request_locale=en_US&ui=pr&service_logo=ps&layout_type=popup&smcid=remoteplay&prompt=always&PlatformPrivacyWs1=minimal&")!
    }

    struct Failure: LocalizedError {
        let errorDescription: String?
    }

    private static func call(_ url: String, body: String?) async throws -> [String: Any] {
        var r = URLRequest(url: URL(string: url)!, timeoutInterval: 15)
        r.setValue("Basic " + Data("\(clientId):\(clientSecret)".utf8).base64EncodedString(), forHTTPHeaderField: "Authorization")
        if let body {
            r.httpMethod = "POST"
            r.setValue("application/x-www-form-urlencoded", forHTTPHeaderField: "Content-Type")
            r.httpBody = Data(body.utf8)
        }
        let (data, response) = try await URLSession.shared.data(for: r)
        let status = (response as? HTTPURLResponse)?.statusCode ?? 0
        guard status < 400, let o = try JSONSerialization.jsonObject(with: data) as? [String: Any] else {
            throw Failure(errorDescription: "PlayStation Network said no (\(status)).")
        }
        return o
    }

    /// The account id (base64 of 8 bytes) for the code of the sign-in page's redirect.
    static func accountId(code: String) async throws -> String {
        let enc: (String) -> String = { $0.addingPercentEncoding(withAllowedCharacters: .alphanumerics) ?? $0 }
        let token = try await call(tokenURL, body: "grant_type=authorization_code&code=\(enc(code))&scope=\(enc(scope))&redirect_uri=\(enc(redirect))&")
        guard let access = token["access_token"] as? String else { throw Failure(errorDescription: "Signing in did not finish.") }
        let info = try await call("\(tokenURL)/\(access)", body: nil)
        guard let text = info["user_id"] as? String, let user = UInt64(text) else { throw Failure(errorDescription: "The account id could not be found.") }
        var bytes = [UInt8](repeating: 0, count: 8)
        for i in 0..<8 { bytes[i] = UInt8((user >> (8 * UInt64(i))) & 0xff) } // little-endian, as the console wants it
        return Data(bytes).base64EncodedString()
    }

    static func isAccountId(_ text: String) -> Bool {
        Data(base64Encoded: text.trimmingCharacters(in: .whitespaces))?.count == 8
    }
}

/// Playing on one's own console.
final class ConsoleSession: ObservableObject {
    enum State: Equatable {
        case connecting
        case playing
        case pin(incorrect: Bool)
        case ended(why: String, error: Bool)
    }

    @Published private(set) var state: State = .connecting
    @Published private(set) var stats: Stats?
    let console: MyConsole
    let video = VideoLayer()
    var onRumble: ((Int, Int) -> Void)?
    var volume: Float = 1 { didSet { audio.setVolumes(game: volume, voices: 1, music: 1) } }
    private let audio = AudioOut()
    private let height: Int32
    private let fps: Int32
    private let lock = NSLock()
    private var handle: OpaquePointer?
    private var closed = false

    init(console: MyConsole, height: Int, fps: Int) {
        self.console = console
        self.height = Int32(height)
        self.fps = Int32(fps)
        video.onNeedKeyframe = { [weak self] in self?.withHandle { ct_console_request_keyframe($0) } }
    }

    private func withHandle(_ f: (OpaquePointer) -> Void) {
        lock.lock()
        defer { lock.unlock() }
        if let h = handle, !closed { f(h) }
    }

    private func publish(_ change: @escaping (ConsoleSession) -> Void) {
        DispatchQueue.main.async { change(self) }
    }

    private static func of(_ user: UnsafeMutableRawPointer?) -> ConsoleSession {
        Unmanaged<ConsoleSession>.fromOpaque(user!).takeUnretainedValue()
    }

    func begin() {
        Thread.detachNewThread { [self] in
            var cb = ct_callbacks()
            cb.user = Unmanaged.passUnretained(self).toOpaque()
            cb.video_config = { user, codec, _, _, data, size in
                guard let data else { return }
                ConsoleSession.of(user).video.configure(codec: codec, data: Data(bytes: data, count: size))
            }
            cb.video_frame = { user, data, size, key, _ in
                guard let data else { return }
                ConsoleSession.of(user).video.frame(Data(bytes: data, count: size), key: key != 0)
            }
            cb.audio = { user, stream, pcm, frames, channels, rate in
                guard let pcm else { return }
                ConsoleSession.of(user).audio.play(stream: stream, pcm, frames: Int(frames), channels: Int(channels), rate: Double(rate))
            }
            cb.rumble = { user, left, right in ConsoleSession.of(user).publish { $0.onRumble?(Int(left), Int(right)) } }
            cb.console = { user, json in
                guard let json, let data = String(cString: json).data(using: .utf8),
                      let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any] else { return }
                let s = ConsoleSession.of(user)
                switch o["event"] as? String ?? "" {
                case "connected": s.publish { $0.state = .playing }
                case "pin": s.publish { $0.state = .pin(incorrect: o["incorrect"] as? Bool ?? false) }
                case "quit": s.publish { $0.state = .ended(why: o["reason"] as? String ?? "", error: o["error"] as? Bool ?? true) }
                default: break
                }
            }
            cb.ended = { user, reason in
                ConsoleSession.of(user).publish {
                    if case .ended = $0.state { return }
                    $0.state = .ended(why: reason == Int32(CT_END_REMOVED) ? "Someone else plays on it with Remote Play." : "The console is gone.", error: true)
                }
            }
            var error = [CChar](repeating: 0, count: 256)
            // H.265 where the console has it (a PS5): the same picture in less data
            let codec = Int32(console.ps5 ? CT_CODEC_H265 : CT_CODEC_H264)
            guard let h = ct_console_new(console.host, console.ps5 ? 1 : 0, console.registration, height, fps, codec, &cb, &error, error.count) else {
                let why = String(cString: error)
                publish { $0.state = .ended(why: why.isEmpty ? "The session could not start." : why, error: true) }
                return
            }
            lock.lock()
            if closed { lock.unlock(); ct_console_free(h); return }
            handle = h
            let ok = ct_console_start(h) != 0
            lock.unlock()
            if !ok { publish { $0.state = .ended(why: "The session could not start.", error: true) } }
            while true {
                Thread.sleep(forTimeInterval: 1)
                lock.lock()
                guard let h = handle, !closed else { lock.unlock(); return }
                var buf = [CChar](repeating: 0, count: 256)
                ct_console_stats_json(h, &buf, buf.count)
                lock.unlock()
                if let data = String(cString: buf).data(using: .utf8), let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any] {
                    let st = Stats(rtt: o["rtt"] as? Int ?? 0, fps: o["fps"] as? Double ?? 0, kbps: o["kbps"] as? Double ?? 0, lost: o["lost"] as? Int ?? 0)
                    publish { $0.stats = st }
                }
            }
        }
    }

    func setPad(_ p: PadState) {
        withHandle { h in
            var pad = ct_pad()
            pad.buttons = p.buttons
            pad.l2 = p.l2
            pad.r2 = p.r2
            pad.left_x = p.lx
            pad.left_y = p.ly
            pad.right_x = p.rx
            pad.right_y = p.ry
            ct_console_set_pad(h, &pad)
        }
    }

    func loginPin(_ pin: String) {
        withHandle { ct_console_login_pin($0, pin) }
        state = .connecting
    }

    func sleep() { withHandle { ct_console_sleep($0) } }

    func close() {
        lock.lock()
        guard !closed else { lock.unlock(); return }
        closed = true
        let h = handle
        handle = nil
        lock.unlock()
        DispatchQueue.global().async { [audio] in
            if let h { ct_console_free(h) }
            audio.stop()
        }
    }
}

// ------------------------------------------------------------------ views

/// Your PS5 or PS4, on the start page: looking on the network once asked (iOS asks first whether
/// the app may), the registered consoles always.
struct ConsolesSection: View {
    @EnvironmentObject var model: AppModel
    var body: some View {
        if let f = model.finder {
            Observed(finder: f)
        } else {
            ConsolesCard(found: [:], looking: false)
        }
    }

    private struct Observed: View {
        @ObservedObject var finder: ConsoleFinder
        var body: some View { ConsolesCard(found: finder.found, looking: true) }
    }
}

struct ConsolesCard: View {
    @EnvironmentObject var model: AppModel
    let found: [String: FoundConsole]
    let looking: Bool
    @State private var address = ""

    var body: some View {
        CtCard {
            Text("Your PS5 or PS4").font(Ct.font(17, .bold)).foregroundColor(Ct.text)
            Text("Play your own console here, as with Sony's Remote Play: at home, or away with it awake.")
                .font(Ct.font(14)).foregroundColor(Ct.textSoft).padding(.top, 4).padding(.bottom, 10)
            ForEach(model.myConsoles) { c in
                let seen = found.values.first { !c.consoleId.isEmpty && $0.consoleId == c.consoleId } ?? found[c.host]
                row(c.name.isEmpty ? (c.ps5 ? "PS5" : "PS4") : c.name,
                    seen?.state == "ready" ? (seen!.running.isEmpty ? "On" : "On · \(seen!.running)")
                        : seen?.state == "standby" ? "Resting" : "Not seen on this network · \(c.host)", c.ps5) {
                    if seen?.state == "standby" {
                        Button("Wake up") { model.wakeConsole(c) }.buttonStyle(CtButtonStyle(primary: false))
                    }
                    Button("Play") { model.playConsole(c) }.buttonStyle(CtButtonStyle())
                    Button("Forget") { model.forgetConsole(c) }.buttonStyle(CtButtonStyle(primary: false))
                }
            }
            ForEach(found.values.filter { f in !model.myConsoles.contains { ($0.consoleId == f.consoleId && !f.consoleId.isEmpty) || $0.host == f.host } }
                .sorted { $0.host < $1.host }) { f in
                row(f.name.isEmpty ? (f.ps5 ? "PS5" : "PS4") : f.name, "Found on this network · not registered here yet", f.ps5) {
                    Button("Register") { model.registering = f }.buttonStyle(CtButtonStyle())
                }
            }
            if !looking {
                Button("Look on this network") { model.startFinder(address: "") }.buttonStyle(CtButtonStyle(primary: model.myConsoles.isEmpty))
            } else if model.myConsoles.isEmpty && found.isEmpty {
                Text("Looking on this network… On iPhone and iPad a console is found more surely by its address.")
                    .font(Ct.font(12)).foregroundColor(Ct.textDim)
            }
            HStack(spacing: 8) {
                TextField("", text: $address, prompt: Text("Its address, such as 192.168.1.20").foregroundColor(Ct.textDim))
                    .font(Ct.font(14)).foregroundColor(Ct.text).keyboardType(.numbersAndPunctuation)
                    .textInputAutocapitalization(.never).autocorrectionDisabled()
                    .padding(.horizontal, 12).padding(.vertical, 10)
                    .background(RoundedRectangle(cornerRadius: 10).fill(Ct.field))
                    .overlay(RoundedRectangle(cornerRadius: 10).stroke(Ct.lineStrong, lineWidth: 1))
                Button("Look") { model.startFinder(address: address.trimmingCharacters(in: .whitespaces)) }
                    .buttonStyle(CtButtonStyle(primary: false)).disabled(address.trimmingCharacters(in: .whitespaces).isEmpty)
            }
            .padding(.top, 12)
        }
    }

    private func row<B: View>(_ name: String, _ line: String, _ ps5: Bool, @ViewBuilder buttons: () -> B) -> some View {
        VStack(alignment: .leading, spacing: 8) {
            HStack(spacing: 12) {
                Text(ps5 ? "PS5" : "PS4").font(Ct.font(12, .bold)).foregroundColor(Ct.headingSoft)
                    .frame(width: 42, height: 42).background(RoundedRectangle(cornerRadius: 12).fill(Ct.raised))
                VStack(alignment: .leading, spacing: 2) {
                    Text(name).font(Ct.font(15, .semibold)).foregroundColor(Ct.text)
                    Text(line).font(Ct.font(12)).foregroundColor(Ct.textDim)
                }
            }
            Flow(spacing: 6) { buttons() }.padding(.leading, 54)
        }
        .padding(.vertical, 6)
    }
}

/// Registering this app with a console: its eight digits and the PSN account that plays.
struct RegisterView: View {
    @EnvironmentObject var model: AppModel
    let console: FoundConsole
    @State private var pin = ""
    @State private var account = ""
    @State private var signingIn = false
    @State private var busy = false
    @State private var error = ""

    var body: some View {
        ZStack {
            Ct.ground.ignoresSafeArea()
            ScrollView {
                VStack(alignment: .leading, spacing: 12) {
                    Text("Register \(console.name.isEmpty ? "the console" : console.name)").font(Ct.font(24, .heavy)).foregroundColor(Ct.text)
                    Text("Once for this device. On the console: Settings › System › Remote Play › Pair device, then type the number it shows.")
                        .font(Ct.font(14)).foregroundColor(Ct.textSoft)
                    field("The console's number (8 digits)", text: $pin, keyboard: .numberPad)
                    Text("Your PlayStation Network account").font(Ct.font(15, .semibold)).foregroundColor(Ct.text).padding(.top, 6)
                    Text(account.isEmpty ? "The console wants to know who plays. Sign in once with PlayStation, or type the account id." : "Its id: \(account)")
                        .font(Ct.font(12)).foregroundColor(Ct.textDim)
                    Button(account.isEmpty ? "Sign in with PlayStation" : "Sign in again") { signingIn = true }
                        .buttonStyle(CtButtonStyle(primary: account.isEmpty))
                    field("Or the account id (such as aBcD1234eFg=)", text: $account, keyboard: .asciiCapable)
                    if !error.isEmpty { Text(error).font(Ct.font(14)).foregroundColor(Ct.bad) }
                    Flow(spacing: 8) {
                        Button(busy ? "Registering…" : "Register") { register() }
                            .buttonStyle(CtButtonStyle()).disabled(busy || pin.filter(\.isNumber).count != 8 || !Psn.isAccountId(account))
                        Button("Cancel") { model.registering = nil }.buttonStyle(CtButtonStyle(primary: false))
                    }
                    if busy { ProgressView().tint(Ct.focus) }
                }
                .padding(20)
                .frame(maxWidth: 720)
                .frame(maxWidth: .infinity)
            }
        }
        .onAppear { account = model.consoleStore.accountId }
        .sheet(isPresented: $signingIn) {
            PsnSignInView { result in
                signingIn = false
                switch result {
                case .success(let id):
                    account = id
                    model.consoleStore.accountId = id
                    error = ""
                case .failure(let e):
                    error = e.localizedDescription
                }
            }
        }
    }

    private func field(_ prompt: String, text: Binding<String>, keyboard: UIKeyboardType) -> some View {
        TextField("", text: text, prompt: Text(prompt).foregroundColor(Ct.textDim))
            .font(Ct.font(16)).foregroundColor(Ct.text).keyboardType(keyboard)
            .textInputAutocapitalization(.never).autocorrectionDisabled()
            .padding(.horizontal, 12).padding(.vertical, 12)
            .background(RoundedRectangle(cornerRadius: 10).fill(Ct.field))
            .overlay(RoundedRectangle(cornerRadius: 10).stroke(Ct.lineStrong, lineWidth: 1))
    }

    private func register() {
        busy = true
        error = ""
        model.consoleStore.accountId = account
        let c = console
        let digits = pin.filter(\.isNumber)
        let id = account
        DispatchQueue.global().async {
            var out = [CChar](repeating: 0, count: 1024)
            var why = [CChar](repeating: 0, count: 256)
            let ok = ct_console_register(c.host, c.ps5 ? 1 : 0, c.target, id, digits, &out, out.count, &why, why.count) != 0
            let answer = String(cString: out)
            let reason = String(cString: why)
            DispatchQueue.main.async {
                busy = false
                guard ok else { error = reason; return }
                var name = c.name
                if let data = answer.data(using: .utf8), let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any],
                   let nick = o["nickname"] as? String, !nick.isEmpty { name = nick }
                model.keepConsole(MyConsole(consoleId: c.consoleId, host: c.host, name: name, ps5: c.ps5, registration: answer))
            }
        }
    }
}

/// Sony's own sign-in page; its redirect's code becomes the account id.
struct PsnSignInView: UIViewRepresentable {
    let done: (Result<String, Error>) -> Void

    func makeCoordinator() -> Coordinator { Coordinator(done: done) }

    func makeUIView(context: Context) -> WKWebView {
        let v = WKWebView(frame: .zero, configuration: WKWebViewConfiguration())
        v.navigationDelegate = context.coordinator
        v.load(URLRequest(url: Psn.loginURL))
        return v
    }

    func updateUIView(_ uiView: WKWebView, context: Context) {}

    final class Coordinator: NSObject, WKNavigationDelegate {
        let done: (Result<String, Error>) -> Void
        init(done: @escaping (Result<String, Error>) -> Void) { self.done = done }

        func webView(_ webView: WKWebView, decidePolicyFor action: WKNavigationAction, decisionHandler: @escaping (WKNavigationActionPolicy) -> Void) {
            guard let url = action.request.url, url.absoluteString.hasPrefix(Psn.redirect) else {
                decisionHandler(.allow)
                return
            }
            decisionHandler(.cancel)
            let code = URLComponents(url: url, resolvingAgainstBaseURL: false)?.queryItems?.first { $0.name == "code" }?.value ?? ""
            guard !code.isEmpty else { return done(.failure(Psn.Failure(errorDescription: "Signing in did not finish."))) }
            Task {
                do { let id = try await Psn.accountId(code: code); await MainActor.run { done(.success(id)) } }
                catch { await MainActor.run { done(.failure(error)) } }
            }
        }
    }
}

/// Playing on one's own console: the picture, the touch controls or a controller, a small menu.
struct ConsolePlayView: View {
    @EnvironmentObject var model: AppModel
    @ObservedObject var session: ConsoleSession
    @ObservedObject var pads: Pads
    @State private var menu = false
    @State private var touch = true
    @State private var showStats = false
    @State private var pin = ""

    var body: some View {
        ZStack {
            Color.black.ignoresSafeArea()
            VideoView(video: session.video).ignoresSafeArea()
            if session.state == .playing && touch && !pads.inUse {
                TouchControls(playstation: true) { model.setTouch($0) }.ignoresSafeArea()
                Button { menu = true } label: {
                    Image(systemName: "line.3.horizontal").font(.system(size: 18, weight: .semibold)).foregroundColor(.white)
                        .frame(width: 44, height: 44).background(Circle().fill(Color.white.opacity(0.12)))
                }
                .frame(maxHeight: .infinity, alignment: .top).padding(.top, 64)
            } else if session.state == .playing {
                Color.clear.contentShape(Rectangle()).onTapGesture { if !(touch && pads.touched()) { menu.toggle() } }
            }
            if showStats, let s = session.stats {
                Text(String(format: "%.0f fps · %d ms · %.1f Mbps", s.fps, s.rtt, s.kbps / 1000) + (s.lost > 0 ? " · \(s.lost) lost" : ""))
                    .font(.system(size: 12, weight: .medium)).foregroundColor(.white)
                    .padding(.horizontal, 8).padding(.vertical, 4)
                    .background(RoundedRectangle(cornerRadius: 8).fill(Color.black.opacity(0.55)))
                    .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .topLeading).padding(12)
            }
            switch session.state {
            case .connecting:
                centre {
                    ProgressView().tint(Ct.focus)
                    Text("Connecting to \(session.console.name.isEmpty ? "your console" : session.console.name)…")
                        .font(Ct.font(17, .semibold)).foregroundColor(Ct.text).padding(.top, 14)
                    Button("Cancel") { model.leaveConsole() }.buttonStyle(CtButtonStyle(primary: false)).padding(.top, 14)
                }
            case .pin(let incorrect):
                centre {
                    Text(incorrect ? "That was not the console's login PIN. Again:" : "The console asks for its login PIN.")
                        .font(Ct.font(17, .semibold)).foregroundColor(Ct.text)
                    SecureField("", text: $pin).keyboardType(.numberPad).font(Ct.font(20)).foregroundColor(Ct.text)
                        .padding(10).frame(maxWidth: 200).background(RoundedRectangle(cornerRadius: 10).fill(Ct.field)).padding(.top, 10)
                    Flow(spacing: 8) {
                        Button("OK") { session.loginPin(pin); pin = "" }.buttonStyle(CtButtonStyle()).disabled(pin.count != 4)
                        Button("Leave") { model.leaveConsole() }.buttonStyle(CtButtonStyle(primary: false))
                    }.padding(.top, 12)
                }
            case .ended(let why, let error):
                centre {
                    Text(error ? "The session ended" : "The session is over").font(Ct.font(22, .bold)).foregroundColor(Ct.text)
                    Text(why).font(Ct.font(14)).foregroundColor(Ct.textSoft).padding(.top, 6).padding(.bottom, 14)
                    Button("Back") { model.leaveConsole() }.buttonStyle(CtButtonStyle())
                }
            case .playing:
                EmptyView()
            }
            if menu && session.state == .playing {
                Color.black.opacity(0.45).ignoresSafeArea().onTapGesture { menu = false }
                VStack(alignment: .leading, spacing: 10) {
                    Text(session.console.name.isEmpty ? "Your console" : session.console.name).font(Ct.font(22, .bold)).foregroundColor(Ct.text)
                    Text("Your own \(session.console.ps5 ? "PS5" : "PS4")").font(Ct.font(14)).foregroundColor(Ct.textSoft)
                    Flow(spacing: 8) {
                        Button(touch ? "Hide touch" : "Touch controls") { touch.toggle() }.buttonStyle(CtButtonStyle(primary: false))
                        Button(showStats ? "Hide stats" : "Stats") { showStats.toggle() }.buttonStyle(CtButtonStyle(primary: false))
                    }
                    Flow(spacing: 8) {
                        Button("Back to the game") { menu = false }.buttonStyle(CtButtonStyle(primary: false))
                        Button("Put it to rest") { menu = false; session.sleep() }.buttonStyle(CtButtonStyle(primary: false))
                        Button("Leave") { model.leaveConsole() }.buttonStyle(CtButtonStyle(primary: false))
                    }
                }
                .padding(20)
                .frame(maxWidth: 440)
                .background(RoundedRectangle(cornerRadius: 22).fill(Ct.card))
                .padding(20)
            }
        }
        .statusBarHidden(true)
        .persistentSystemOverlays(.hidden)
    }

    private func centre<C: View>(@ViewBuilder _ content: () -> C) -> some View {
        ZStack {
            Ct.ground.opacity(0.92).ignoresSafeArea()
            VStack(spacing: 0) { content() }.padding(24).frame(maxWidth: 480)
        }
    }
}
