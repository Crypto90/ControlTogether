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

/// A settings group as the settings page's own: its title, maybe a note, its card.
private func ownGroup<Content: View>(_ title: String, note: String = "", @ViewBuilder _ content: () -> Content) -> some View {
    VStack(alignment: .leading, spacing: 0) {
        Text(title.uppercased()).font(Ct.font(12, .bold)).foregroundColor(Ct.heading).padding(.top, 8).padding(.bottom, note.isEmpty ? 10 : 4)
        if !note.isEmpty {
            Text(note).font(Ct.font(12)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true).padding(.bottom, 10)
        }
        CtCard { content() }
    }
}

/// One option: a clear title, a line that explains it, and its control.
private func ownOption<Control: View>(_ title: String, _ text: String, @ViewBuilder _ control: () -> Control) -> some View {
    VStack(alignment: .leading, spacing: 2) {
        Text(title).font(Ct.font(15, .semibold)).foregroundColor(Ct.text)
        if !text.isEmpty { Text(text).font(Ct.font(12)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true) }
        control().padding(.top, 8)
    }
    .padding(.vertical, 6)
}

/// An option with a switch beside its words.
private func ownSwitchRow(_ title: String, _ text: String, _ on: Binding<Bool>, enabled: Bool = true) -> some View {
    HStack(alignment: .top, spacing: 12) {
        VStack(alignment: .leading, spacing: 2) {
            Text(title).font(Ct.font(15, .semibold)).foregroundColor(Ct.text)
            Text(text).font(Ct.font(12)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true)
        }
        Spacer(minLength: 8)
        Toggle("", isOn: on).labelsHidden().tint(Ct.buttonFrom).disabled(!enabled)
    }
    .padding(.vertical, 6)
}

private func ownChoices(_ labels: [String], _ chosen: Int, _ choose: @escaping (Int) -> Void) -> some View {
    Flow(spacing: 6) {
        ForEach(Array(labels.enumerated()), id: \.offset) { i, label in
            Button(label) { choose(i) }.buttonStyle(OwnSmallButton(primary: chosen == i))
        }
    }
}

/// The tile of a column, as the desktop's: a house on cyan for at home, the globe on violet for away.
private struct ColumnTile: View {
    let home: Bool
    var size: CGFloat = 24
    var body: some View {
        Image(systemName: home ? "house.fill" : "globe")
            .font(.system(size: size * 0.53, weight: .semibold))
            .foregroundColor(home ? Color(hex: 0x9EF7FF) : Color(hex: 0xCDB6FF))
            .frame(width: size, height: size)
            .background(RoundedRectangle(cornerRadius: size * 0.31)
                .fill(home ? Color(red: 0, green: 242 / 255, blue: 1).opacity(0.12) : Color(red: 140 / 255, green: 82 / 255, blue: 1).opacity(0.18)))
    }
}

/// Stream quality, as the desktop's page (after Picture): a PS5's or PS4's values for at home and away, then game computers'.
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

    private var own: OwnSettings { model.own }
    private var kind: String { ps5 ? "PS5" : "PS4" }

    var body: some View {
        VStack(alignment: .leading, spacing: 14) {
            ownGroup("Stream quality", note: "What your consoles and game computers send you. Each kind of console keeps its own values, for at home and away; game computers have theirs at the end.") {
                ownOption("Values for", "The kind of console the values below are for.") {
                    ownChoices(["PS5", "PS4"], ps5 ? 0 : 1) { ps5 = $0 == 0 }
                }
                // The heads of the two columns: its tile, its name, and where it applies
                VStack(alignment: .leading, spacing: 8) {
                    ForEach([true, false], id: \.self) { home in
                        HStack(spacing: 10) {
                            ColumnTile(home: home, size: 32)
                            VStack(alignment: .leading, spacing: 1) {
                                Text(home ? "At home" : "Away").font(Ct.font(15, .heavy)).foregroundColor(Ct.text)
                                Text(home ? "Same network as the console" : "Over the internet, also through PSN").font(Ct.font(12)).foregroundColor(Ct.textDim)
                            }
                        }
                    }
                }
                .padding(.vertical, 6)
                VStack(alignment: .leading, spacing: 0) {
                    ownOption("Resolution", ps5 ? "1080p: PS5 and PS4 Pro" : "1080p only on a PS4 Pro") {
                        homeAway { home in
                            ownChoices(OwnSettings.names, own.resolution(kind, home: home) - 1) { own.setResolution(kind, home: home, $0 + 1); version += 1 }
                        }
                    }
                    ownOption("Frame rate", "Pictures per second") {
                        homeAway { home in
                            ownChoices(["30 fps", "60 fps"], own.fps(kind, home: home) >= 60 ? 1 : 0) { own.setFps(kind, home: home, ($0 + 1) * 30); version += 1 }
                        }
                    }
                    ownOption("Bitrate", "More is sharper, needs a steadier line") {
                        homeAway { home in
                            let res = own.resolution(kind, home: home)
                            let standard = OwnSettings.standardMbps[res - 1]
                            let now = own.bitrate(kind, home: home)
                            MbpsSlider(start: now > 0 ? now / 1000 : standard, note: "\(OwnSettings.names[res - 1]) alone: \(standard)") {
                                own.setBitrate(kind, home: home, $0 * 1000)
                                version += 1
                            }
                        }
                    }
                    // The PS4 always sends H264. HDR is Settings › Picture › HDR here: a phone has no renderer to choose
                    if ps5 {
                        ownOption("Video codec", "HDR needs Picture › HDR, and H265") {
                            homeAway { home in
                                ownChoices(["H264", "H265"], own.codec(home: home)) { own.setCodec(home: home, $0); version += 1 }
                            }
                        }
                    }
                }
                .id(version * 2 + (ps5 ? 1 : 0))
            }
            .alert("Back to the defaults?", isPresented: $resetting) {
                Button("Back to the defaults", role: .destructive) { own.resetDefaults(kind); version += 1 }
                Button("Cancel", role: .cancel) {}
            } message: {
                Text(ps5 ? "The PS5 values for at home and away go back to the defaults." : "The PS4 values for at home and away go back to the defaults.")
            }
            VStack(alignment: .leading, spacing: 10) {
                Text("Friends who join get what the console sends you. A shaky picture for everybody? Lower the bitrate for Away first. A browser's connection slows down when packets get lost: if the picture stutters for a friend in a web browser, try 720p and 6 to 8 Mbit/s.")
                    .font(Ct.font(12)).foregroundColor(Ct.textSoft).fixedSize(horizontal: false, vertical: true)
                Button("Back to the defaults") { resetting = true }.buttonStyle(OwnSmallButton(primary: false))
            }

            ownGroup("Game computers") {
                ownOption("Picture", "Its height; the width follows the shape of what the game computer shares.") {
                    ownChoices(["720p", "1080p", "1440p", "4K"], OwnSettings.gcHeights.firstIndex(of: gcHeight) ?? 1) {
                        gcHeight = OwnSettings.gcHeights[$0]
                        own.gcHeight = gcHeight
                    }
                }
                ownOption("Frame rate", "Pictures per second. 120 wants a game, a graphics card and a network there that keep up.") {
                    ownChoices(["30 fps", "60 fps", "120 fps"], OwnSettings.gcRates.firstIndex(of: gcFps) ?? 1) {
                        gcFps = OwnSettings.gcRates[$0]
                        own.gcFps = gcFps
                    }
                }
                let auto = own.gcAuto()
                ownOption("Bit rate", gcKbps <= 0
                          ? "Adapts to the network as you play: about \(auto.start) Mbit/s at first, up to \(auto.max) for this picture, at most \(min(auto.max, 40)) while friends are there."
                          : "Stays at what you choose, up to 100 Mbit/s; at most 40 while friends are there, as each gets a copy.") {
                    VStack(alignment: .leading, spacing: 8) {
                        // Fixed starts where Auto would start
                        ownChoices(["Auto", "Fixed"], gcKbps > 0 ? 1 : 0) {
                            gcKbps = $0 == 0 ? 0 : auto.start * 1000
                            own.gcBitrate = gcKbps
                        }
                        if gcKbps > 0 {
                            MbpsSlider(start: gcKbps / 1000, note: "") { gcKbps = $0 * 1000; own.gcBitrate = gcKbps }
                        }
                    }
                }
                ownOption("Video codec", gcCodec == 3 ? "AV1 where its graphics card encodes it and this device decodes it. With friends in your room HEVC instead: their apps and browsers decode H.264 and HEVC."
                          : gcCodec == 2 ? "HEVC where its graphics card encodes it: sharper than H.264 at the same bit rate."
                          : gcCodec == 1 ? "H.264 always, as before: every computer and phone decodes it."
                          : "HEVC or AV1 where both can, else H.264. AV1 only while you play alone.") {
                    // 0 Automatic, 1 H.264, 2 HEVC, 3 AV1 (where this device does not decode it: HEVC instead, as the desktop's)
                    ownChoices(["Automatic", "H.264", "HEVC", "AV1"], gcCodec) { gcCodec = $0; own.gcCodec = $0 }
                }
                ownSwitchRow("HDR", !Hdr.supported ? "Needs a screen that shows HDR (Settings, Picture)."
                             : gcCodec == 1 ? "Needs HEVC or AV1."
                             : "HDR10 where its screen shows HDR and it captures it: a Mac with Apple silicon so far. Elsewhere the picture stays SDR.",
                             Binding(get: { gcHdr && Hdr.supported }, set: { gcHdr = $0; own.gcHdr = $0 }), enabled: Hdr.supported && gcCodec != 1)
                ownSwitchRow("Match its screen to this one", "Its screen gets your picture's height and frame rate while you play, and goes back after. Not in Steam's Game Mode, where Steam sets the screen.",
                             Binding(get: { gcMatch }, set: { gcMatch = $0; own.gcMatchScreen = $0 }))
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
        }
    }

    /// At home and Away, one under the other, each with its caption, as the desktop's table when it is narrow.
    private func homeAway<Content: View>(@ViewBuilder _ content: @escaping (Bool) -> Content) -> some View {
        VStack(alignment: .leading, spacing: 8) {
            ForEach([true, false], id: \.self) { home in
                HStack(spacing: 8) {
                    ColumnTile(home: home)
                    Text(home ? "At home" : "Away").font(Ct.font(13, .bold)).foregroundColor(Ct.textSoft)
                }
                content(home)
            }
        }
    }
}

/// In Sound, after Game sound's volume (the desktop's Sound & Wi-Fi › Game sound): the console microphone at the start, and where it goes on a game computer.
struct ConsoleMicRows: View {
    @EnvironmentObject var model: AppModel
    @State private var on = false

    var body: some View {
        VStack(alignment: .leading, spacing: 0) {
            ownSwitchRow("Console microphone on at the start", "The microphone the console or a game computer hears, not the voice chat.",
                         Binding(get: { on }, set: { on = $0; model.own.micAtStart = $0 }))
            VStack(alignment: .leading, spacing: 2) {
                Text("On a game computer").font(Ct.font(15, .semibold)).foregroundColor(Ct.text)
                Text("The microphone button of the stream sends it there, as “ControlTogether microphone” for its games, Steam and Discord. On Linux and SteamOS; Windows and macOS have no such microphone without a driver for it.")
                    .font(Ct.font(12)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true)
            }
            .padding(.leading, 16).padding(.vertical, 6)
        }
        .onAppear { on = model.own.micAtStart }
    }
}

/// Weak connection, as the desktop's (Sound & Wi-Fi): the note when the connection loses packets, the loss told to the console, a fresh picture after a failed repair.
struct WeakConnectionGroup: View {
    @EnvironmentObject var model: AppModel
    @State private var warn = 3.0
    @State private var loss = 5.0
    @State private var fresh = false

    var body: some View {
        ownGroup("Weak connection") {
            ownOption("Warn about weak Wi-Fi", "From this share of lost packets on.") {
                percent($warn) { model.own.wifiWarn = $0 }
            }
            ownOption("Loss told to the console", "At most this, so the console keeps the quality up.") {
                percent($loss) { model.own.lossReported = $0 }
            }
            ownSwitchRow("Fresh picture after a failed repair", "When error correction cannot fix the picture, asks the console for a key frame.",
                         Binding(get: { fresh }, set: { fresh = $0; model.own.freshPicture = $0 }))
        }
        .onAppear {
            warn = Double(model.own.wifiWarn)
            loss = Double(model.own.lossReported)
            fresh = model.own.freshPicture
        }
    }

    private func percent(_ value: Binding<Double>, _ save: @escaping (Int) -> Void) -> some View {
        HStack(spacing: 12) {
            Slider(value: value, in: 0...100, step: 1).tint(Ct.buttonFrom)
                .onChange(of: value.wrappedValue) { save(Int($0.rounded())) }
            Text("\(Int(value.wrappedValue.rounded())) %").font(Ct.font(14, .bold)).foregroundColor(Ct.headingSoft).frame(width: 52, alignment: .leading)
        }
    }
}

/// Your consoles (the desktop's settings page): the registered ones (Start right away, their login PIN, Delete) and the ones hidden from the start page.
struct YourConsolesGroup: View {
    @EnvironmentObject var model: AppModel
    @State private var rightAway = ""
    @State private var pinFor: MyConsole?
    @State private var deleting: MyConsole?

    var body: some View {
        ownGroup("Your consoles", note: "The consoles this app can play, and the ones you hid from the start page.") {
            Text("Registered").font(Ct.font(15, .semibold)).foregroundColor(Ct.text)
            Text("Start right away: plays that console as soon as the app opens").font(Ct.font(12)).foregroundColor(Ct.textDim).padding(.bottom, 6)
            if model.myConsoles.isEmpty {
                ownOption("No console registered yet", "Register one on the start page. Logged in to PSN, yours register by themselves.") { EmptyView() }
            }
            ForEach(model.myConsoles) { c in
                let key = OwnSettings.consoleKey(c)
                VStack(alignment: .leading, spacing: 6) {
                    Text(c.name.isEmpty ? "Console" : c.name).font(Ct.font(15, .semibold)).foregroundColor(Ct.text)
                    Text((c.ps5 ? "PS5" : "PS4") + (rightAway == key ? " · starts right away" : "")).font(Ct.font(12)).foregroundColor(Ct.textDim)
                    HStack(spacing: 8) {
                        Text("Start right away").font(Ct.font(13, .semibold)).foregroundColor(Ct.textSoft)
                        Toggle("", isOn: Binding(get: { rightAway == key }, set: { on in
                            rightAway = on ? key : ""
                            model.own.startRightAway = rightAway
                        })).labelsHidden().tint(Ct.buttonFrom)
                    }
                    Flow(spacing: 6) {
                        Button("PIN") { pinFor = c }.buttonStyle(OwnSmallButton(primary: false))
                        Button("Delete") { deleting = c }.buttonStyle(OwnSmallButton(primary: false))
                    }
                }
                .padding(.vertical, 6)
            }
            Text("Hidden from the start page").font(Ct.font(15, .semibold)).foregroundColor(Ct.text).padding(.top, 12)
            Text("consoles on this network that are not yours").font(Ct.font(12)).foregroundColor(Ct.textDim).padding(.bottom, 6)
            if model.hidden.isEmpty {
                ownOption("None hidden", "A console you hide on the start page shows up here, to show it again.") { EmptyView() }
            }
            ForEach(model.hidden) { h in
                HStack {
                    VStack(alignment: .leading, spacing: 2) {
                        Text(h.name.isEmpty ? "Console" : h.name).font(Ct.font(15, .semibold)).foregroundColor(Ct.textSoft)
                        Text("Not registered").font(Ct.font(12)).foregroundColor(Ct.textDim)
                    }
                    Spacer()
                    Button("Show again") { model.showConsole(h.id) }.buttonStyle(OwnSmallButton(primary: false))
                }
            }
        }
        .onAppear { rightAway = model.own.startRightAway }
        .alert(deleting.map { "Delete \($0.name.isEmpty ? "Console" : $0.name)?" } ?? "",
               isPresented: Binding(get: { deleting != nil }, set: { if !$0 { deleting = nil } })) {
            Button("Delete", role: .destructive) {
                if let c = deleting {
                    if model.own.startRightAway == OwnSettings.consoleKey(c) { model.own.startRightAway = ""; rightAway = "" }
                    model.forgetConsole(c)
                }
                deleting = nil
            }
            Button("Cancel", role: .cancel) { deleting = nil }
        } message: {
            Text("To play it again, you register it again.")
        }
        .sheet(item: $pinFor) { c in ConsolePinView(console: c) { pinFor = nil } }
    }
}

/// The passcode of the user on a console, saved so that the app enters it on connecting, as the desktop's (ConsolePinDialog).
struct ConsolePinView: View {
    @EnvironmentObject var model: AppModel
    let console: MyConsole
    let done: () -> Void
    @State private var pin = ""

    var body: some View {
        ZStack {
            Ct.ground.ignoresSafeArea()
            VStack(alignment: .leading, spacing: 10) {
                Text(console.name.isEmpty ? (console.ps5 ? "PS5" : "PS4") : console.name).font(Ct.font(12, .bold)).foregroundColor(Ct.headingSoft)
                Text("Console login PIN").font(Ct.font(24, .heavy)).foregroundColor(Ct.text)
                CtCard {
                    Text("Log in without typing").font(Ct.font(15, .semibold)).foregroundColor(Ct.text)
                    Text("If your user on the console is protected with a 4-digit passcode, the console asks for it every time you connect. Save it here and the app enters it for you.")
                        .font(Ct.font(14)).foregroundColor(Ct.textSoft).fixedSize(horizontal: false, vertical: true).padding(.top, 4).padding(.bottom, 10)
                    Text("Login PIN").font(Ct.font(13, .bold)).foregroundColor(Ct.textSoft)
                    TextField("", text: $pin, prompt: Text("4 digits").foregroundColor(Ct.textDim))
                        .font(Ct.font(18)).foregroundColor(Ct.text).keyboardType(.numberPad)
                        .padding(12).background(RoundedRectangle(cornerRadius: 10).fill(Ct.field))
                        .overlay(RoundedRectangle(cornerRadius: 10).stroke(Ct.lineStrong, lineWidth: 1))
                        .onChange(of: pin) { pin = String($0.filter(\.isNumber).prefix(4)) }
                    Text("This is the passcode of your PlayStation user, not the 8-digit number used to register the console.")
                        .font(Ct.font(12)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true).padding(.top, 8)
                }
                Flow(spacing: 8) {
                    Button("Save") { model.own.setConsolePin(console, pin); done() }.buttonStyle(CtButtonStyle()).disabled(pin.count != 4)
                    Button("Cancel") { done() }.buttonStyle(CtButtonStyle(primary: false))
                }
                Spacer()
            }
            .padding(20)
            .frame(maxWidth: 720)
        }
        .onAppear { pin = model.own.consolePin(console) }
    }
}

/// The connection loses packets now (over Settings' share): the desktop's note in the corner.
struct WeakConnectionNote: View {
    @ObservedObject var session: ConsoleSession

    var body: some View {
        if session.weak && session.state == .playing {
            HStack(spacing: 8) {
                Image(systemName: "wifi").font(.system(size: 14, weight: .semibold)).foregroundColor(Ct.wait)
                Text("Weak connection").font(Ct.font(14, .bold)).foregroundColor(Color(hex: 0xFDE4A8))
            }
            .padding(.horizontal, 16).frame(height: 40)
            .background(Capsule().fill(Color(red: 14 / 255, green: 11 / 255, blue: 30 / 255).opacity(0.88)))
            .overlay(Capsule().stroke(Color(red: 245 / 255, green: 185 / 255, blue: 66 / 255).opacity(0.55), lineWidth: 1))
        }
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
    /// It wakes over the network: sleeping is no goodbye.
    var wakes = false
    /// Several controllers here, each its own player (the desktop's "Disconnect controllers").
    var several = false

    var body: some View {
        let there = session.name
        let canLaunch = session.isComputer && session.gcFeatures & UInt32(CT_GC_FEATURE_LAUNCH) != 0
        let canPower = session.isComputer && session.gcFeatures & UInt32(CT_GC_FEATURE_POWER) != 0
        Flow(spacing: 8) {
            // The desktop's: the controller(s) here out of the game until connected again
            Button(session.controllerOff ? (several ? "Connect controllers" : "Connect controller")
                   : (several ? "Disconnect controllers" : "Disconnect controller")) { session.setControllerOff(!session.controllerOff) }
                .buttonStyle(CtButtonStyle(primary: false))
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
        // The desktop's "Game computer" menu: each entry with its line
        if canLaunch || canPower {
            Text("Game computer").font(Ct.font(15, .semibold)).foregroundColor(Ct.text).padding(.top, 4)
            VStack(spacing: 6) {
                if canLaunch {
                    entry("Start Big Picture", "Steam's big screen on \(there)") { session.launch(0); close() }
                    entry("Start a game…", "One of Steam's games installed there") { games() }
                }
                if canPower {
                    entry("Sleep", wakes ? "Ends the session; the app wakes it next time" : "Ends the session; wake it there to play again") { ask(.power(1)) }
                    entry("Restart", "Ends the session; back in a minute or two") { ask(.power(2)) }
                    entry("Shut down", "Ends the session; switch it on there to play again", danger: true) { ask(.power(3)) }
                }
            }
        }
    }

    private func entry(_ text: String, _ detail: String, danger: Bool = false, _ action: @escaping () -> Void) -> some View {
        Button(action: action) {
            VStack(alignment: .leading, spacing: 2) {
                Text(text).font(Ct.font(15, .semibold)).foregroundColor(danger ? Ct.bad : Ct.text)
                Text(detail).font(Ct.font(12)).foregroundColor(Ct.textDim)
            }
            .frame(maxWidth: .infinity, alignment: .leading)
            .padding(.horizontal, 12).padding(.vertical, 8)
            .background(RoundedRectangle(cornerRadius: 10).fill(Ct.cardHigh))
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
                case .power(let action): session.power(action)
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
                case 5: return ("Reconnecting to \(there)", "The connection to \(there) dropped. You and your friends stay in the room: the picture comes back as soon as it answers, within a minute.")
                default: return ("Switching modes", "\(there) changes modes. You stay connected: the picture comes back in a moment.")
                }
            }()
            // The desktop's steps of it, the first one under way
            let steps = session.gcSwitching == 5 ? ["Reaching it again", "The picture comes"]
                : session.gcSwitching == 3 ? ["Somebody chooses there", "The picture comes"] : ["Switching modes", "The picture comes"]
            ZStack {
                Ct.ground.opacity(0.92).ignoresSafeArea()
                VStack(spacing: 0) {
                    ProgressView().tint(Ct.focus)
                    Text(title).font(Ct.font(17, .semibold)).foregroundColor(Ct.text).padding(.top, 14)
                    Text(text).font(Ct.font(14)).foregroundColor(Ct.textSoft).multilineTextAlignment(.center).padding(.top, 6)
                    Text(steps.joined(separator: "  ›  ")).font(Ct.font(12)).foregroundColor(Ct.textDim).padding(.top, 6)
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
                Text("Its picture").font(Ct.font(15, .semibold)).foregroundColor(Ct.text)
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
