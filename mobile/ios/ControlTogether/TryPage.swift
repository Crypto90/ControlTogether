// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// "Try it with another device", as the desktop's "Try it with your phone" (gui/src/qml/PhoneTryDialog.qml): the way a
// friend comes in, tried alone. A small room of its own with a test picture (ct_host_try, coplay/tryroom.h), which
// another phone or a computer joins in a web browser: a code to scan, then what has arrived so far, and in the end that
// it works, or what helps. What it says comes from the core, in the same words as on the desktop. Opened from the start
// page's empty card (ConsoleGrid.swift) and from the Host page (HostPage.swift); never beside a room or a session.

import CTCore
import SwiftUI
import UIKit

/// What has been seen so far: "Joined over the internet", "Picture and sound arrive".
struct TryCheck: Equatable {
    let text: String
    let done: Bool
}

/// How far the try is, as ct_host_try's state says it.
struct TryState: Equatable {
    /// The link to open on the other device, "" until the room is open; the same as a code (rows of modules, "0101…").
    var link = ""
    var qr: [String] = []
    /// "scan", "here", "works", "home", "failed" or "offline".
    var kind = "scan"
    var title = "Be your own first friend"
    var text = ""
    var steps: [HelpStep] = []
    var checks: [TryCheck] = []

    init() {}

    init(_ o: [String: Any]) {
        link = o["link"] as? String ?? ""
        qr = o["qr"] as? [String] ?? []
        kind = o["kind"] as? String ?? "scan"
        title = o["title"] as? String ?? ""
        text = o["text"] as? String ?? ""
        steps = HelpStep.list(o["steps"])
        checks = (o["checks"] as? [[String: Any]] ?? []).map { TryCheck(text: $0["text"] as? String ?? "", done: $0["done"] as? Bool ?? false) }
    }

    /// It works, over the internet or so far in the own network.
    var good: Bool { kind == "works" || kind == "home" }
    /// The code is there to scan, or has done its work (covered then).
    var showsCode: Bool { kind != "failed" && kind != "offline" }
    var codeDone: Bool { kind == "here" || kind == "works" }
}

extension AppModel {
    /// Whether it is offered: in a browser and through the meeting point, as friends come, and never beside a room or a session.
    var tryPossible: Bool {
        settings.meet && settings.hostWeb && session == nil && consoleSession == nil && hostShare == nil && deviceShare.host == nil && !deviceShare.asking
    }
}

/// One room to try with: the host in the core, set up as HostShare's. Its news come on the main thread.
private final class TryHost {
    /// One after the other: a room closed gives its ports back before the next one asks for them.
    private static let queue = DispatchQueue(label: "net.gamernova.controltogether.try")
    private let gate = NSLock()
    private var handle: OpaquePointer?
    private var starting = false
    var news: ((TryState) -> Void)?
    var failed: ((String) -> Void)?

    init(name: String, settings: AppSettings) {
        var cb = ct_callbacks()
        cb.user = Unmanaged.passUnretained(self).toOpaque()
        cb.http_post = HostNet.post
        cb.state = { user, json in
            guard let user, let json, let data = String(cString: json).data(using: .utf8),
                  let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any] else { return }
            let t = Unmanaged<TryHost>.fromOpaque(user).takeUnretainedValue()
            let state = TryState(o)
            DispatchQueue.main.async { t.news?(state) }
        }
        var error = [CChar](repeating: 0, count: 256)
        handle = ct_host_new(name, nil, 0, 2, 2, &cb, &error, error.count)
        guard let h = handle else { return }
        // Without the relay where its key is not taken, as a room
        _ = HostShare.wayIn(h, settings: settings)
        _ = ct_host_set_web(h, 1)
        let key = settings.validSupporterKey
        if !key.isEmpty { ct_host_set_supporter(h, key) }
    }

    func start() {
        gate.lock()
        guard let h = handle, !starting else {
            gate.unlock()
            failed?("This cannot be tried here.")
            return
        }
        starting = true
        gate.unlock()
        TryHost.queue.async { [self] in
            var why = [CChar](repeating: 0, count: 512)
            let ok = ct_host_try(h, &why, why.count) != 0
            let reason = HostShare.plain(String(cString: why))
            gate.lock()
            starting = false
            let gone = handle == nil
            if !ok { handle = nil }
            gate.unlock()
            // It could not open, or was closed while it did
            if gone || !ok { ct_host_free(h) }
            if !ok && !gone { DispatchQueue.main.async { self.failed?(reason.isEmpty ? "This cannot be tried here." : reason) } }
        }
    }

    func close() {
        gate.lock()
        let h = handle
        handle = nil
        let later = starting // freed where it starts, once it has
        gate.unlock()
        guard let h, !later else { return }
        // This stays alive until the core is gone: its callbacks point at it
        TryHost.queue.async {
            ct_host_free(h)
            withExtendedLifetime(self) {}
        }
    }
}

/// The try while its box is open: a room, its state, and a new room with a new link for Try again.
final class DeviceTry: ObservableObject {
    @Published private(set) var state = TryState()
    /// Why it cannot be tried right now, "" while it can.
    @Published private(set) var problem = ""
    private var room: TryHost?

    func start(name: String, settings: AppSettings) {
        guard room == nil else { return }
        problem = ""
        state = TryState()
        if let test = TryTest.state {
            state = test
            return
        }
        let r = TryHost(name: name, settings: settings)
        room = r
        // News of a room closed meanwhile are nobody's any more
        r.news = { [weak self, weak r] s in
            guard let self, let r, self.room === r else { return }
            self.state = s
        }
        r.failed = { [weak self, weak r] why in
            guard let self, let r, self.room === r else { return }
            self.room = nil
            self.problem = why
        }
        r.start()
    }

    func stop() {
        room?.close()
        room = nil
    }

    deinit { room?.close() }
}

/// The box over the start page or the Host page, in the desktop's look (Dialogs.swift).
struct TryPage: View {
    @EnvironmentObject var model: AppModel
    @Environment(\.ctScreen) private var screen
    @StateObject private var test = DeviceTry()
    @State private var copied = false
    @State private var sharing = false
    /// It works: on to the Host page.
    let host: () -> Void
    let close: () -> Void

    var body: some View {
        CtDialogLayer(spec: spec) { pieces }
            .onAppear {
                test.start(name: model.name, settings: model.settings)
                // The code has to stay on the screen while the other device is fetched
                UIApplication.shared.isIdleTimerDisabled = true
            }
            .onDisappear {
                test.stop()
                // A session that took the page's place keeps the screen on itself
                if model.session == nil && model.consoleSession == nil { UIApplication.shared.isIdleTimerDisabled = false }
            }
            // A room opened meanwhile (a shortcut, iOS's window): never both
            .onReceive(model.deviceShare.$host) { if $0 != nil { close() } }
            .onReceive(model.$hostShare) { if $0 != nil { close() } }
            .sheet(isPresented: $sharing) { ShareSheet(items: [test.state.link]) }
    }

    private var spec: DialogSpec {
        let s = test.state
        let fine = test.problem.isEmpty
        let good = fine && s.good
        let again = fine && s.kind == "failed"
        let works = fine && s.kind == "works"
        return DialogSpec(
            title: fine ? s.title : "This cannot be tried right now",
            kind: !fine || s.kind == "failed" || s.kind == "offline" ? .warning : good ? .done : .question,
            kicker: "Try it with another device", icon: good ? "check" : "gamepad", size: .wide,
            primary: works ? "Host a game…" : again ? "Try again" : nil,
            onPrimary: {
                if works {
                    host()
                } else if again {
                    // A new room with a new link: the one that failed has said all it can
                    test.stop()
                    test.start(name: model.name, settings: model.settings)
                }
            },
            secondary: good ? "Done" : "Close", onSecondary: close, onDismiss: close, bodyBesideBadge: false)
    }

    @ViewBuilder private var pieces: some View {
        if !test.problem.isEmpty {
            Text(test.problem).font(Ct.font(14)).foregroundColor(Ct.textSoft).lineSpacing(3).fixedSize(horizontal: false, vertical: true)
        } else if !test.state.showsCode {
            words
        } else if screen.width >= 520 {
            HStack(alignment: .top, spacing: 22) {
                code
                words
            }
        } else {
            // Narrow: the code above the words
            VStack(spacing: 16) {
                code
                words
            }
            .frame(maxWidth: .infinity)
        }
    }

    /// The code, and the link for a computer (or a phone without a camera at hand).
    private var code: some View {
        let s = test.state
        return VStack(spacing: 10) {
            QrCode(rows: s.qr).overlay {
                // In: the code has done its work. At home it is scanned once more, without Wi-Fi
                if s.codeDone {
                    RoundedRectangle(cornerRadius: 14, style: .continuous).fill(Color(red: 13 / 255, green: 11 / 255, blue: 32 / 255).opacity(0.88))
                    CtIcon(name: s.good ? "check" : "gamepad", color: s.good ? Ct.good : Ct.headingSoft).frame(width: 64, height: 64)
                }
            }
            if !s.codeDone {
                HStack(spacing: 8) {
                    Button { copyLink() } label: { IconLabel(text: copied ? "Copied" : "Copy the link", icon: copied ? "check" : "copy") }
                        .buttonStyle(PillButtonStyle(kind: "ghost", small: true))
                    Button { sharing = true } label: { Text("Share…") }
                        .buttonStyle(PillButtonStyle(kind: "ghost", small: true))
                }
                .fixedSize()
                .disabled(s.link.isEmpty)
            }
        }
    }

    private var words: some View {
        let s = test.state
        return VStack(alignment: .leading, spacing: 12) {
            if !s.text.isEmpty {
                Text(s.text).font(Ct.font(14)).foregroundColor(Ct.textSoft).lineSpacing(3).fixedSize(horizontal: false, vertical: true)
            }
            ForEach(Array(s.steps.enumerated()), id: \.offset) { i, step in HelpStepRow(number: i + 1, step: step) }
            ForEach(Array(s.checks.enumerated()), id: \.offset) { _, check in TryCheckRow(check: check) }
        }
        .frame(maxWidth: .infinity, alignment: .leading)
    }

    private func copyLink() {
        UIPasteboard.general.string = test.state.link
        copied = true
        DispatchQueue.main.asyncAfter(deadline: .now() + 1.5) { copied = false }
    }
}

/// One thing seen, with its tick, or still waited for.
private struct TryCheckRow: View {
    let check: TryCheck

    var body: some View {
        HStack(spacing: 10) {
            ZStack {
                if check.done {
                    Circle().fill(Color(hex: 0x1F9D6F))
                    CtIcon(name: "check").frame(width: 12, height: 12)
                } else {
                    Circle().stroke(Color.white.opacity(0.28), lineWidth: 2)
                }
            }
            .frame(width: 22, height: 22)
            Text(check.text).font(Ct.font(15, .bold)).foregroundColor(check.done ? Ct.text : Ct.textSoft)
                .fixedSize(horizontal: false, vertical: true)
        }
        .accessibilityElement(children: .combine)
        .accessibilityValue(check.done ? "Done" : "Not yet")
    }
}

/// A QR code from its rows of modules ("0101…"): dark on white, with the quiet margin a camera needs around it.
struct QrCode: View {
    let rows: [String]
    var size: CGFloat = 200

    var body: some View {
        ZStack {
            RoundedRectangle(cornerRadius: 14, style: .continuous).fill(Color.white)
            if rows.isEmpty {
                ProgressView().tint(Color(hex: 0x8C52FF))
            } else {
                Canvas { ctx, area in
                    // Whole pixels for each module: no seams, and even edges
                    let scale = ctx.environment.displayScale
                    let count = CGFloat(rows.count)
                    let cell = max(1 / scale, floor(min(area.width, area.height) / (count + 8) * scale) / scale)
                    let left = floor((area.width - cell * count) / 2 * scale) / scale
                    let top = floor((area.height - cell * count) / 2 * scale) / scale
                    var dark = Path()
                    for (y, row) in rows.enumerated() {
                        for (x, module) in row.enumerated() where module == "1" {
                            dark.addRect(CGRect(x: left + CGFloat(x) * cell, y: top + CGFloat(y) * cell, width: cell, height: cell))
                        }
                    }
                    ctx.fill(dark, with: .color(Color(hex: 0x15122B)))
                }
            }
        }
        .frame(width: size, height: size)
        .accessibilityElement(children: .ignore)
        .accessibilityLabel(rows.isEmpty ? "The code is on its way" : "Code to scan with the other device's camera")
    }
}

/// The tests' pictures of the box (mobile.yml): `--page try`, `--page try-works` and `--page try-failed`, with made-up
/// states and no network.
enum TryTest {
    static let state: TryState? = {
        guard GridTest.asked == "try" || GridTest.asked.hasPrefix("try-") else { return nil }
        var s = TryState()
        s.link = "https://play.controltogether.com/#AbCdEfGhIjKlMnOpQrStUv?n=Alex"
        s.qr = modules(45)
        switch GridTest.asked {
        case "try-works":
            s.kind = "works"
            s.title = "It works: your friends can get in"
            s.text = "Your other device saw the test picture, and its buttons arrived here. A friend comes in the same way."
            s.checks = [TryCheck(text: "Joined over the internet", done: true), TryCheck(text: "Picture and sound arrive", done: true),
                        TryCheck(text: "Its buttons arrive here", done: true)]
        case "try-failed":
            s.kind = "failed"
            s.title = "Your other device could not get in"
            s.text = "It found this device, but could not connect. Mobile networks are the hardest case: a friend at home often gets in all the same. What helps:"
            s.steps = [HelpStep(title: "Open two ports on your router", text: "UDP 9410 and 9411 to this device. Your router did not do it by itself."),
                       HelpStep(title: "Share through a relay", text: "Then everybody gets in, whatever the routers do. The project's is for supporters.")]
        default:
            s.text = "No game and no friend needed. A test picture runs here, and another phone or a computer of yours joins it as a friend would."
            s.steps = [HelpStep(title: "Take another phone and switch off its Wi-Fi", text: "Then it comes over the internet, like a friend."),
                       HelpStep(title: "Scan the code with its camera", text: "Or open the link on a computer."),
                       HelpStep(title: "Press Join, then any button on its screen", text: "")]
        }
        return s
    }()

    /// Something that looks like a code: the three corners, the rest made up (it leads nowhere).
    private static func modules(_ n: Int) -> [String] {
        func corner(_ x: Int, _ y: Int) -> Bool? {
            for (cx, cy) in [(0, 0), (n - 7, 0), (0, n - 7)] where x >= cx - 1 && x <= cx + 7 && y >= cy - 1 && y <= cy + 7 {
                let d = max(abs(x - cx - 3), abs(y - cy - 3))
                return d == 3 || d <= 1
            }
            return nil
        }
        return (0..<n).map { y in
            (0..<n).map { x in (corner(x, y) ?? ((x * 7 + y * 13 + x * y) % 5 < 2)) ? "1" : "0" }.joined()
        }
    }
}
