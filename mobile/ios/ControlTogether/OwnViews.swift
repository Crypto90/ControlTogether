// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// One's own console and game computer, as the desktop app shows them (and the Android app's
// OwnPlay.kt and OwnSettings.kt): Settings › Stream quality, the console microphone and the hidden
// consoles; in the session's menu the microphone, a game computer's modes, Steam's Big Picture and
// games, sleep, restart and shut down; what a game computer shares.

import CTCore
import SwiftUI

/// A smaller button of the app's, for choices within a card (as Settings' own).
struct OwnSmallButton: ButtonStyle {
    var primary = true
    @Environment(\.isEnabled) private var enabled
    func makeBody(configuration: Configuration) -> some View {
        configuration.label
            .font(Ct.font(14, .bold))
            .foregroundColor(enabled ? .white : Ct.textDim)
            .padding(.horizontal, 14)
            .padding(.vertical, 8)
            .background(Capsule().fill(primary && enabled ? AnyShapeStyle(Ct.buttonGradient) : AnyShapeStyle(Ct.cardHigh)))
            .overlay(Capsule().stroke(primary && enabled ? Color.clear : Ct.lineStrong, lineWidth: 1))
            .opacity(configuration.isPressed ? 0.8 : 1)
    }
}

// ------------------------------------------------------------------ Settings

/// Stream quality, game computers, the console microphone and the hidden consoles, as groups of the settings page.
struct OwnSettingsGroups: View {
    @EnvironmentObject var model: AppModel
    @State private var ps5 = true
    /// Read anew after each change (and after Back to the defaults).
    @State private var version = 0
    @State private var resetting = false
    @State private var gcHeight = 1080
    @State private var gcFps = 60
    @State private var gcKbps = 0
    @State private var gcCodec = 0
    @State private var gcHdr = true
    @State private var gcMatch = false
    @State private var micAtStart = false

    private var own: OwnSettings { model.own }
    private var kind: String { ps5 ? "PS5" : "PS4" }

    var body: some View {
        VStack(alignment: .leading, spacing: 14) {
            group("Stream quality") {
                Text("What your consoles and game computers send you. Each kind of console keeps its own values, for at home and away; game computers have theirs below.")
                    .font(Ct.font(12)).foregroundColor(Ct.textSoft).fixedSize(horizontal: false, vertical: true)
                option("Values for", "The kind of console the values below are for.") {
                    choices(["PS5", "PS4"], ps5 ? 0 : 1) { ps5 = $0 == 0 }
                }
                VStack(alignment: .leading, spacing: 0) {
                    option("Resolution", ps5 ? "1080p: PS5 and PS4 Pro" : "1080p only on a PS4 Pro") {
                        homeAway { home in
                            choices(OwnSettings.names, own.resolution(kind, home: home) - 1) { own.setResolution(kind, home: home, $0 + 1); version += 1 }
                        }
                    }
                    option("Frame rate", "Pictures per second") {
                        homeAway { home in
                            choices(["30 fps", "60 fps"], own.fps(kind, home: home) >= 60 ? 1 : 0) { own.setFps(kind, home: home, ($0 + 1) * 30); version += 1 }
                        }
                    }
                    option("Bitrate", "More is sharper, needs a steadier line") {
                        homeAway { home in
                            let res = own.resolution(kind, home: home)
                            let standard = OwnSettings.standardMbps[res - 1]
                            let now = own.bitrate(kind, home: home)
                            mbps(now > 0 ? now / 1000 : standard, note: "\(OwnSettings.names[res - 1]) alone: \(standard)") {
                                own.setBitrate(kind, home: home, $0 * 1000)
                                version += 1
                            }
                        }
                    }
                    // The PS4 always sends H.264
                    if ps5 {
                        option("Video codec", Hdr.supported ? "HDR is Settings › Picture › HDR, with H.265." : "H.265 gives the same picture in less data.") {
                            homeAway { home in
                                choices(["H.264", "H.265"], own.codec(home: home)) { own.setCodec(home: home, $0); version += 1 }
                            }
                        }
                    }
                }
                .id(version * 2 + (ps5 ? 1 : 0))
                Text("Friends who join get what the console sends you. A shaky picture for everybody? Lower the bitrate for Away first. A browser's connection slows down when packets get lost: if the picture stutters for a friend in a web browser, try 720p and 6 to 8 Mbit/s.")
                    .font(Ct.font(12)).foregroundColor(Ct.textSoft).fixedSize(horizontal: false, vertical: true).padding(.top, 8)
                Button("Back to the defaults") { resetting = true }.buttonStyle(OwnSmallButton(primary: false)).padding(.top, 10)
            }
            .alert("Back to the defaults?", isPresented: $resetting) {
                Button("Back to the defaults", role: .destructive) { own.resetDefaults(kind); version += 1 }
                Button("Cancel", role: .cancel) {}
            } message: {
                Text(ps5 ? "The PS5 values for at home and away go back to the defaults." : "The PS4 values for at home and away go back to the defaults.")
            }

            group("Game computers") {
                option("Picture", "Its height; the width follows the shape of what the game computer shares.") {
                    choices(["720p", "1080p", "1440p", "4K"], OwnSettings.gcHeights.firstIndex(of: gcHeight) ?? 1) {
                        gcHeight = OwnSettings.gcHeights[$0]
                        own.gcHeight = gcHeight
                    }
                }
                option("Frame rate", "Pictures per second. 120 wants a game, a graphics card and a network there that keep up.") {
                    choices(["30 fps", "60 fps", "120 fps"], OwnSettings.gcRates.firstIndex(of: gcFps) ?? 1) {
                        gcFps = OwnSettings.gcRates[$0]
                        own.gcFps = gcFps
                    }
                }
                let auto = own.gcAuto()
                option("Bit rate", gcKbps <= 0
                       ? "Adapts to the network as you play: about \(auto.start) Mbit/s at first, up to \(auto.max) for this picture, at most \(min(auto.max, 40)) while friends are there."
                       : "Stays at what you choose, up to 100 Mbit/s; at most 40 while friends are there, as each gets a copy.") {
                    VStack(alignment: .leading, spacing: 8) {
                        // Fixed starts where Auto would start
                        choices(["Auto", "Fixed"], gcKbps > 0 ? 1 : 0) {
                            gcKbps = $0 == 0 ? 0 : auto.start * 1000
                            own.gcBitrate = gcKbps
                        }
                        if gcKbps > 0 {
                            mbps(gcKbps / 1000) { gcKbps = $0 * 1000; own.gcBitrate = gcKbps }
                        }
                    }
                }
                option("Video codec", gcCodec == 2 ? "HEVC where its graphics card encodes it: sharper than H.264 at the same bit rate."
                       : gcCodec == 1 ? "H.264 always, as before: every computer and phone decodes it."
                       : "HEVC where both can, else H.264.") {
                    choices(["Automatic", "H.264", "HEVC"], gcCodec) { gcCodec = $0; own.gcCodec = $0 }
                }
                option("HDR", !Hdr.supported ? "This screen does not show HDR, so game computers send their picture without it."
                       : gcCodec == 1 ? "Needs HEVC or AV1."
                       : "HDR10 where its screen shows HDR and it captures it: a Mac with Apple silicon so far. Elsewhere the picture stays SDR.") {
                    Toggle("", isOn: Binding(get: { gcHdr && Hdr.supported }, set: { gcHdr = $0; own.gcHdr = $0 }))
                        .labelsHidden().tint(Ct.buttonFrom).disabled(!Hdr.supported || gcCodec == 1)
                }
                option("Match its screen to this one", "Its screen gets your picture's height and frame rate while you play, and goes back after. Not in Steam's Game Mode, where Steam sets the screen.") {
                    Toggle("", isOn: Binding(get: { gcMatch }, set: { gcMatch = $0; own.gcMatchScreen = $0 })).labelsHidden().tint(Ct.buttonFrom)
                }
            }

            group("Your consoles") {
                option("Console microphone on at the start", "The microphone the console or a game computer hears, not the voice chat.") {
                    Toggle("", isOn: Binding(get: { micAtStart }, set: { micAtStart = $0; own.micAtStart = $0 })).labelsHidden().tint(Ct.buttonFrom)
                }
                Text("On a game computer: the microphone button of the session's menu sends it there, as “ControlTogether microphone” for its games, Steam and Discord. On Linux and SteamOS; Windows and macOS have no such microphone without a driver for it.")
                    .font(Ct.font(12)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true).padding(.bottom, 6)
                option("Hidden from the start page", "Consoles on this network that are not yours.") {
                    VStack(alignment: .leading, spacing: 8) {
                        if model.hidden.isEmpty {
                            Text("None hidden. A console you hide on the start page shows up here, to show it again.").font(Ct.font(12)).foregroundColor(Ct.textSoft)
                        }
                        ForEach(model.hidden) { h in
                            HStack {
                                VStack(alignment: .leading, spacing: 2) {
                                    Text(h.name.isEmpty ? "Console" : h.name).font(Ct.font(15, .semibold)).foregroundColor(Ct.text)
                                    Text("\(h.ps5 ? "PS5" : "PS4") · not registered").font(Ct.font(12)).foregroundColor(Ct.textDim)
                                }
                                Spacer()
                                Button("Show again") { model.showConsole(h.id) }.buttonStyle(OwnSmallButton(primary: false))
                            }
                        }
                    }
                }
            }
        }
        .onAppear {
            // Starts on the PS4 when all consoles here are PS4s
            ps5 = model.myConsoles.isEmpty || model.myConsoles.contains { $0.ps5 }
            gcHeight = own.gcHeight
            gcFps = own.gcFps
            gcKbps = own.gcBitrate
            gcCodec = own.gcCodec
            gcHdr = own.gcHdr
            gcMatch = own.gcMatchScreen
            micAtStart = own.micAtStart
        }
    }

    private func group<Content: View>(_ title: String, @ViewBuilder _ content: () -> Content) -> some View {
        VStack(alignment: .leading, spacing: 0) {
            Text(title.uppercased()).font(Ct.font(12, .bold)).foregroundColor(Ct.heading).padding(.top, 8).padding(.bottom, 10)
            CtCard { content() }
        }
    }

    /// One option: a clear title, a line that explains it, and its control.
    private func option<Control: View>(_ title: String, _ text: String, @ViewBuilder _ control: () -> Control) -> some View {
        VStack(alignment: .leading, spacing: 2) {
            Text(title).font(Ct.font(15, .semibold)).foregroundColor(Ct.text)
            Text(text).font(Ct.font(12)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true)
            control().padding(.top, 8)
        }
        .padding(.vertical, 6)
    }

    private func choices(_ labels: [String], _ chosen: Int, _ choose: @escaping (Int) -> Void) -> some View {
        Flow(spacing: 6) {
            ForEach(Array(labels.enumerated()), id: \.offset) { i, label in
                Button(label) { choose(i) }.buttonStyle(OwnSmallButton(primary: chosen == i))
            }
        }
    }

    /// At home and Away, one under the other, as the desktop's table when it is narrow.
    private func homeAway<Content: View>(@ViewBuilder _ content: @escaping (Bool) -> Content) -> some View {
        VStack(alignment: .leading, spacing: 8) {
            ForEach([true, false], id: \.self) { home in
                Text(home ? "At home · same network as the console" : "Away · over the internet, also through PSN")
                    .font(Ct.font(12, .semibold)).foregroundColor(home ? Color(hex: 0x9EF7FF) : Color(hex: 0xCDB6FF))
                content(home)
            }
        }
    }

    /// In Mbit/s, 2 to 100, as the desktop's slider.
    private func mbps(_ value: Int, note: String = "", _ save: @escaping (Int) -> Void) -> some View {
        MbpsSlider(start: value, note: note, save: save)
    }
}

private struct MbpsSlider: View {
    let start: Int
    let note: String
    let save: (Int) -> Void
    @State private var value: Double = 0

    var body: some View {
        HStack(spacing: 12) {
            Slider(value: $value, in: 2...100, step: 1) { editing in if !editing { save(Int(value.rounded())) } }.tint(Ct.buttonFrom)
            VStack(alignment: .leading, spacing: 1) {
                Text("\(Int(value.rounded())) Mbit/s").font(Ct.font(14, .bold)).foregroundColor(Ct.text)
                if !note.isEmpty { Text(note).font(Ct.font(11)).foregroundColor(Ct.textDim) }
            }
            .frame(width: 100, alignment: .leading)
        }
        .onAppear { value = Double(start) }
    }
}

// ------------------------------------------------------------------ the session's menu

/// A question the menu asks before it does it.
enum OwnAsk: Identifiable {
    case mode(toDesktop: Bool)
    case power(Int32)
    var id: String {
        switch self {
        case .mode(let d): return "mode\(d)"
        case .power(let a): return "power\(a)"
        }
    }
}

/**
 The rest of the session's menu for one's own console or game computer, as the desktop's stream
 menu has it: its microphone; a SteamOS game computer's Game Mode and Desktop Mode; Big Picture,
 Steam's games, sleep, restart and shut down.
 */
struct OwnMenuExtras: View {
    @ObservedObject var session: ConsoleSession
    let close: () -> Void
    let games: () -> Void
    let ask: (OwnAsk) -> Void

    var body: some View {
        let there = session.name
        let canLaunch = session.isComputer && session.gcFeatures & UInt32(CT_GC_FEATURE_LAUNCH) != 0
        let canPower = session.isComputer && session.gcFeatures & UInt32(CT_GC_FEATURE_POWER) != 0
        Flow(spacing: 8) {
            // The console's own microphone; a game computer's "ControlTogether microphone" where it has one
            if !session.isComputer || session.takesMic {
                Button(session.isComputer ? (session.mic ? "Microphone on \(there): on" : "Microphone on \(there): off")
                       : (session.mic ? "Console mic on" : "Console mic off")) { session.setMic(!session.mic) }
                    .buttonStyle(CtButtonStyle(primary: false))
            }
            // A SteamOS game computer: to Desktop Mode and back (not while it switches; while its desktop waits for a choice, back to Game Mode)
            if session.isComputer && session.gcMode > 0 {
                Button(session.gcMode == 1 ? "Desktop Mode" : "Game Mode") { ask(.mode(toDesktop: session.gcMode == 1)) }
                    .buttonStyle(CtButtonStyle(primary: false)).disabled(!(session.gcSwitching == 0 || session.gcSwitching == 3))
            }
        }
        if canLaunch || canPower {
            Text("Game computer").font(Ct.font(15, .semibold)).foregroundColor(Ct.text).padding(.top, 4)
            Flow(spacing: 8) {
                if canLaunch {
                    Button("Start Big Picture") { session.launch(0); close() }.buttonStyle(CtButtonStyle(primary: false))
                    Button("Start a game…") { games() }.buttonStyle(CtButtonStyle(primary: false))
                }
                if canPower {
                    Button("Sleep") { ask(.power(1)) }.buttonStyle(CtButtonStyle(primary: false))
                    Button("Restart") { ask(.power(2)) }.buttonStyle(CtButtonStyle(primary: false))
                    Button("Shut down") { ask(.power(3)) }.buttonStyle(CtButtonStyle(primary: false))
                }
            }
        }
    }
}

extension View {
    /// The desktop's questions for switching modes and for sleep, restart and shut down (GameComputerModeDialog, GameComputerPowerDialog).
    func ownAsk(_ ask: Binding<OwnAsk?>, session: ConsoleSession, wakes: Bool, friends: Bool) -> some View {
        let there = session.name
        let friendsLine = friends ? "\n\nYour friends leave the room with the session." : ""
        let a = ask.wrappedValue
        let title: String
        let text: String
        let yes: String
        switch a {
        case .mode(let toDesktop):
            title = toDesktop ? "Switch \(there) to Desktop Mode?" : "Switch \(there) to Game Mode?"
            text = toDesktop ? "Steam closes on \(there), and with it the game that runs there. You stay connected: the desktop comes in a few seconds.\n\nThe first time, somebody at \(there) chooses on its screen what to share; it remembers it after that."
                : "The desktop closes on \(there), with the programs open there, and Steam starts in Game Mode. You stay connected: the game screen comes in a few seconds."
            yes = toDesktop ? "Switch to Desktop Mode" : "Switch to Game Mode"
        case .power(let action):
            title = action == 1 ? "Put \(there) to sleep?" : action == 2 ? "Restart \(there)?" : "Shut down \(there)?"
            text = (action == 1
                    ? (wakes ? "The session ends, and \(there) sleeps. Play on it again and the app wakes it."
                       : "The session ends, and \(there) sleeps. Wake it there to play again: it was not set up to wake over the network (controltogether-host wake).")
                    : action == 2
                    ? "The session ends, and \(there) restarts. Programs open there are closed, so what is not saved there is lost. Play on it again in a minute or two."
                    : "The session ends, and \(there) shuts down. Programs open there are closed, so what is not saved there is lost. Somebody there switches it on again.") + friendsLine
            yes = action == 1 ? "Sleep" : action == 2 ? "Restart" : "Shut down"
        case nil:
            title = ""
            text = ""
            yes = ""
        }
        return alert(title, isPresented: Binding(get: { ask.wrappedValue != nil }, set: { if !$0 { ask.wrappedValue = nil } })) {
            Button(yes, role: { if case .power(3) = a { return ButtonRole.destructive }; return nil }()) {
                switch a {
                case .mode(let toDesktop): session.switchMode(toDesktop ? 2 : 1)
                case .power(let action): if action == 1 { session.sleep() } else { session.power(action) }
                case nil: break
                }
                ask.wrappedValue = nil
            }
            Button("Cancel", role: .cancel) { ask.wrappedValue = nil }
        } message: {
            Text(text)
        }
    }
}

/// Over the game while a game computer switches modes, in the desktop's words (StreamView): the session stays, the picture comes back.
struct OwnSwitchingOverlay: View {
    @ObservedObject var session: ConsoleSession
    let menu: () -> Void

    var body: some View {
        if session.gcSwitching != 0 && session.state == .playing {
            let there = session.name
            let (title, text): (String, String) = {
                switch session.gcSwitching {
                case 1: return ("Switching to Desktop Mode", "\(there) changes modes. You stay connected: the picture comes back in a moment.")
                case 2: return ("Switching to Game Mode", "\(there) changes modes. You stay connected: the picture comes back in a moment.")
                case 3: return ("Choose what to share", "\(there) is in Desktop Mode and asks on its own screen what to share. Somebody there chooses once; it remembers it.")
                case 5: return ("Reconnecting to \(there)", "The connection to \(there) dropped. The picture comes back as soon as it answers, within a minute.")
                default: return ("Switching modes", "\(there) changes modes. You stay connected: the picture comes back in a moment.")
                }
            }()
            ZStack {
                Ct.ground.opacity(0.92).ignoresSafeArea()
                VStack(spacing: 0) {
                    ProgressView().tint(Ct.focus)
                    Text(title).font(Ct.font(17, .semibold)).foregroundColor(Ct.text).padding(.top, 14)
                    Text(text).font(Ct.font(14)).foregroundColor(Ct.textSoft).multilineTextAlignment(.center).padding(.top, 6)
                    Button("Menu") { menu() }.buttonStyle(CtButtonStyle(primary: false)).padding(.top, 14)
                }
                .padding(24).frame(maxWidth: 480)
            }
        }
    }
}

/// A notice from one's own game computer (it cannot restart now, a game did not start), for a few seconds.
struct OwnNotice: View {
    @ObservedObject var session: ConsoleSession

    var body: some View {
        if !session.notice.isEmpty {
            Text(session.notice).font(Ct.font(14)).foregroundColor(Ct.text).lineLimit(3)
                .padding(.horizontal, 14).padding(.vertical, 8)
                .background(RoundedRectangle(cornerRadius: 12).fill(Ct.popup))
                .overlay(RoundedRectangle(cornerRadius: 12).stroke(Ct.lineStrong, lineWidth: 1))
                .frame(maxWidth: 520).frame(maxHeight: .infinity, alignment: .top).padding(.top, 14)
                .onTapGesture { session.notice = "" }
                .task(id: session.notice) {
                    try? await Task.sleep(nanoseconds: 6_000_000_000)
                    session.notice = ""
                }
        }
    }
}

/// Starting a game on one's own game computer, as the desktop's (GameComputerGamesDialog): Steam's games installed there, a field to find one, and Big Picture.
struct GcGamesSheet: View {
    @ObservedObject var session: ConsoleSession
    let close: () -> Void
    @State private var filter = ""

    var body: some View {
        let list = session.games ?? []
        let f = filter.trimmingCharacters(in: .whitespaces).lowercased()
        let shown = f.isEmpty ? list : list.filter { $0.name.lowercased().contains(f) }
        VStack(alignment: .leading, spacing: 10) {
            Text("Start a game on \(session.name)").font(Ct.font(22, .bold)).foregroundColor(Ct.text)
            Text(session.games == nil ? "Asking Steam there for its games…"
                 : !session.gamesProblem.isEmpty ? session.gamesProblem
                 : "Steam starts the game there; it comes up in your picture in a moment.")
                .font(Ct.font(14)).foregroundColor(Ct.textSoft)
            if list.count > 8 {
                TextField("", text: $filter, prompt: Text("Find a game").foregroundColor(Ct.textDim))
                    .font(Ct.font(15)).foregroundColor(Ct.text).textInputAutocapitalization(.never).autocorrectionDisabled()
                    .padding(10).background(RoundedRectangle(cornerRadius: 10).fill(Ct.field))
            }
            if session.games == nil { ProgressView().tint(Ct.focus) }
            ScrollView {
                LazyVStack(alignment: .leading, spacing: 2) {
                    ForEach(Array(shown.enumerated()), id: \.offset) { _, g in
                        Button { session.launch(g.appid); close() } label: {
                            Text(g.name).font(Ct.font(15, .semibold)).foregroundColor(Ct.text)
                                .frame(maxWidth: .infinity, alignment: .leading).padding(.vertical, 10).padding(.horizontal, 10)
                        }
                    }
                    if session.games != nil && !list.isEmpty && shown.isEmpty {
                        Text("No game there is called like that.").font(Ct.font(13)).foregroundColor(Ct.textSoft)
                    }
                }
            }
            Flow(spacing: 8) {
                Button("Big Picture") { session.launch(0); close() }.buttonStyle(CtButtonStyle())
                Button("Cancel") { close() }.buttonStyle(CtButtonStyle(primary: false))
            }
        }
        .padding(20)
        .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .topLeading)
        .background(Ct.card.ignoresSafeArea())
        .onAppear { session.listGames() }
    }
}

/// What a game computer shares, as the desktop's (GameComputerShareDialog): its whole screen, as a console does, or one of its windows or screens.
struct GcShareView: View {
    @EnvironmentObject var model: AppModel
    let computer: MyGameComputer
    @State private var targets: [[String: Any]]?
    @State private var error = ""
    @State private var choice = -1

    var body: some View {
        let name = computer.name.isEmpty ? "the game computer" : computer.name
        ZStack {
            Ct.ground.ignoresSafeArea()
            VStack(alignment: .leading, spacing: 10) {
                Text("What \(name) shares").font(Ct.font(24, .heavy)).foregroundColor(Ct.text)
                Text("A game computer shares its whole screen, as a console does: whatever runs there, Steam Big Picture or a game in full screen. Or one window or screen of it.")
                    .font(Ct.font(14)).foregroundColor(Ct.textSoft).fixedSize(horizontal: false, vertical: true)
                ScrollView {
                    VStack(alignment: .leading, spacing: 4) {
                        row("Its whole screen (as a console)", "", choice < 0) { choice = -1 }
                        if let targets {
                            ForEach(Array(targets.enumerated()), id: \.offset) { i, t in
                                row(((t["title"] as? String).flatMap { $0.isEmpty ? nil : $0 } ?? (t["app"] as? String).flatMap { $0.isEmpty ? nil : $0 } ?? "Window")
                                    + ((t["game"] as? Bool ?? false) ? "  ·  game" : ""), line(t), choice == i) { choice = i }
                            }
                        } else {
                            ProgressView().tint(Ct.focus).padding(12)
                        }
                    }
                }
                Text(error.isEmpty ? "A window of your choice follows it when it moves. It has to be open when you start." : error)
                    .font(Ct.font(12)).foregroundColor(error.isEmpty ? Ct.textDim : Ct.bad)
                Flow(spacing: 8) {
                    Button("Save") {
                        if choice < 0 { model.own.setGcTarget(computer.id, "") }
                        else if let t = targets?[choice], let data = try? JSONSerialization.data(withJSONObject: t),
                                let text = String(data: data, encoding: .utf8) { model.own.setGcTarget(computer.id, text) }
                        model.sharesFor = nil
                    }
                    .buttonStyle(CtButtonStyle()).disabled(!(choice < 0 || choice < (targets?.count ?? 0)))
                    Button("Cancel") { model.sharesFor = nil }.buttonStyle(CtButtonStyle(primary: false))
                }
            }
            .padding(20)
            .frame(maxWidth: 720)
        }
        .onAppear(perform: load)
    }

    private func load() {
        let g = computer
        let appId = model.gcStore.appId
        let now = model.own.gcTarget(g.id)
        DispatchQueue.global().async {
            var out = [CChar](repeating: 0, count: 32768)
            var why = [CChar](repeating: 0, count: 256)
            let ok = ct_gc_targets(g.address, appId, g.pairing, 3000, &out, out.count, &why, why.count) != 0
            let list = ok ? ((try? JSONSerialization.jsonObject(with: Data(String(cString: out).utf8))) as? [[String: Any]] ?? []) : []
            let reason = ok ? "" : String(cString: why)
            // What it shares now, if it still has it
            var chosen = -1
            if let data = now.data(using: .utf8), let o = (try? JSONSerialization.jsonObject(with: data)) as? [String: Any],
               let kind = o["kind"] as? String, !kind.isEmpty {
                chosen = list.firstIndex {
                    ($0["kind"] as? String) == kind && (($0["handle"] as? String) == (o["handle"] as? String)
                        || (kind == "window" && !(($0["app"] as? String) ?? "").isEmpty && ($0["app"] as? String) == (o["app"] as? String)))
                } ?? -1
            }
            DispatchQueue.main.async {
                targets = list
                error = reason
                choice = chosen
            }
        }
    }

    private func line(_ t: [String: Any]) -> String {
        switch t["kind"] as? String ?? "" {
        case "screen": return "Whole screen · \(t["width"] as? Int ?? 0) × \(t["height"] as? Int ?? 0)"
        case "node": return "Steam's Game Mode picture, without asking"
        case "virtual": return "An extra screen made for the picture, at its size · what you move onto it, or everything when its TV is off"
        case "portal": return "This desktop asks on its own screen once what to share, then remembers it"
        case "test": return "Moving test picture and a beep, for trying it out"
        default: return (t["xbox"] as? Bool ?? false) ? "Xbox app · Remote Play or cloud gaming" : (t["app"] as? String ?? "")
        }
    }

    private func row(_ title: String, _ line: String, _ chosen: Bool, _ choose: @escaping () -> Void) -> some View {
        Button(action: choose) {
            HStack(alignment: .top, spacing: 10) {
                Image(systemName: chosen ? "largecircle.fill.circle" : "circle").foregroundColor(chosen ? Ct.focus : Ct.textDim)
                VStack(alignment: .leading, spacing: 2) {
                    Text(title).font(Ct.font(15, .semibold)).foregroundColor(Ct.text)
                    if !line.isEmpty { Text(line).font(Ct.font(12)).foregroundColor(Ct.textDim) }
                }
                Spacer()
            }
            .padding(.vertical, 6)
        }
    }
}
