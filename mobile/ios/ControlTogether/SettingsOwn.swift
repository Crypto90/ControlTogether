// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// One's own console and game computer in Settings, as the desktop's pages and the Android app's
// ui/OwnSettings.kt: Stream quality (a PS5's or PS4's values for at home and away, then game
// computers'), the console microphone (Sound & Wi-Fi › Game sound), and Your consoles (the registered
// ones and the ones hidden from the start page). What they keep is Own.swift's OwnSettings.

import CTCore
import SwiftUI

/// The tile of a column, as the desktop's: a house on cyan for at home, the globe on violet for away.
private struct HomeTile: View {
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

/// At home and Away, one under the other, each with its tile and name, then its control (the desktop's table, by rows).
private struct HomeAway<Content: View>: View {
    @ViewBuilder let content: (Bool) -> Content
    @Environment(\.ctScreen) private var screen
    var body: some View {
        VStack(alignment: .leading, spacing: 10) {
            ForEach([true, false], id: \.self) { home in
                let name = HStack(spacing: 8) {
                    HomeTile(home: home)
                    Text(home ? "At home" : "Away").font(Ct.font(13, .bold)).foregroundColor(Ct.textSoft).frame(width: 62, alignment: .leading)
                }
                // The control beside its name, or under it on an iPhone
                if screen.narrow {
                    VStack(alignment: .leading, spacing: 6) { name; content(home) }
                } else {
                    HStack(spacing: 8) { name; content(home) }
                }
            }
        }
    }
}

/// Stream quality: consoles (PS5 or PS4, at home and away), then game computers.
struct StreamQualityGroups: View {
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

    /// What each picture uses by itself, as the desktop's table says it.
    private static let bitrateLine: String = {
        let each: [String] = zip(OwnSettings.names, OwnSettings.standardMbps).map { name, mbps in "\(name) \(mbps)" }
        return "More is sharper, needs a steadier line. Each picture alone: " + each.joined(separator: ", ") + " Mbit/s."
    }()

    var body: some View {
        SGroup("Consoles") {
            SChoice("Values for", "The kind of console the values below are for.", choices: ["PS5", "PS4"], chosen: ps5 ? 0 : 1,
                    keywords: "ps5 ps4 console kind") { ps5 = $0 == 0 }
            SItem("At home and away", "At home: on the same network as the console. Away: over the internet, also through PSN.",
                  keywords: "home away remote network") {
                SBlock {
                    Flow(spacing: 22) {
                        ForEach([true, false], id: \.self) { home in
                            HStack(spacing: 10) {
                                HomeTile(home: home, size: 32)
                                VStack(alignment: .leading, spacing: 1) {
                                    Text(home ? "At home" : "Away").font(Ct.font(14, .heavy)).foregroundColor(Ct.text)
                                    Text(home ? "Same network as the console" : "Over the internet, also through PSN").font(Ct.font(12)).foregroundColor(Ct.textDim)
                                }
                            }
                        }
                    }
                }
            }
            SRow("Resolution", ps5 ? "1080p: PS5 and PS4 Pro" : "1080p only on a PS4 Pro", keywords: "resolution 720p 1080p picture size", textMinimum: 170) {
                HomeAway { home in
                    CtSegmented(choices: OwnSettings.names, chosen: own.resolution(kind, home: home) - 1) {
                        own.setResolution(kind, home: home, $0 + 1)
                        version += 1
                    }
                    .environment(\.settingsRow, "quality/Resolution/\(home)")
                }
                .id(version * 2 + (ps5 ? 1 : 0))
            }
            SRow("Frame rate", "Pictures per second", keywords: "fps frames 30 60", textMinimum: 170) {
                HomeAway { home in
                    CtSegmented(choices: ["30 fps", "60 fps"], chosen: own.fps(kind, home: home) >= 60 ? 1 : 0) {
                        own.setFps(kind, home: home, ($0 + 1) * 30)
                        version += 1
                    }
                    .environment(\.settingsRow, "quality/Frame rate/\(home)")
                }
                .id(version * 2 + (ps5 ? 1 : 0))
            }
            SRow("Bitrate", Self.bitrateLine, keywords: "bitrate mbit quality sharp", textMinimum: 170) {
                HomeAway { home in
                    BitrateSlider(start: {
                        let now = own.bitrate(kind, home: home)
                        return now > 0 ? now / 1000 : OwnSettings.standardMbps[own.resolution(kind, home: home) - 1]
                    }(), label: home ? "Bitrate at home" : "Bitrate away") {
                        own.setBitrate(kind, home: home, $0 * 1000)
                    }
                    .environment(\.settingsRow, "quality/Bitrate/\(home)")
                }
                .id(version * 2 + (ps5 ? 1 : 0))
            }
            // The PS4 always sends H264. HDR is Settings › Picture › HDR here: a phone has no renderer to choose
            if ps5 {
                SRow("Video codec", "HDR needs Picture › Your screen › HDR, and H265", keywords: "codec h264 h265 hevc hdr", textMinimum: 170) {
                    HomeAway { home in
                        CtSegmented(choices: ["H264", "H265"], chosen: own.codec(home: home)) {
                            own.setCodec(home: home, $0)
                            version += 1
                        }
                        .environment(\.settingsRow, "quality/Video codec/\(home)")
                    }
                    .id(version)
                }
            }
            SRow("Back to the defaults", ps5 ? "The PS5 values for at home and away go back to the defaults." : "The PS4 values for at home and away go back to the defaults.",
                 keywords: "reset defaults") {
                SButton("Back to the defaults") { resetting = true }
            }
            SNote("Friends who join get what the console sends you. A shaky picture for everybody? Lower the bitrate for Away first. A browser's connection slows down when packets get lost: if the picture stutters for a friend in a web browser, try 720p and 6 to 8 Mbit/s.",
                  color: Ct.textSoft)
        }
        .alert("Back to the defaults?", isPresented: $resetting) {
            Button("Back to the defaults", role: .destructive) { own.resetDefaults(kind); version += 1 }
            Button("Cancel", role: .cancel) {}
        } message: {
            Text(ps5 ? "The PS5 values for at home and away go back to the defaults." : "The PS4 values for at home and away go back to the defaults.")
        }
        let auto = own.gcAuto()
        SGroup("Game computers") {
            SChoice("Picture", "Its height; the width follows the shape of what the game computer shares.", choices: ["720p", "1080p", "1440p", "4K"],
                    chosen: OwnSettings.gcHeights.firstIndex(of: gcHeight) ?? 1, keywords: "game computer resolution") {
                gcHeight = OwnSettings.gcHeights[$0]
                own.gcHeight = gcHeight
            }
            SChoice("Frame rate", "Pictures per second. 120 wants a game, a graphics card and a network there that keep up.", choices: ["30 fps", "60 fps", "120 fps"],
                    chosen: OwnSettings.gcRates.firstIndex(of: gcFps) ?? 1, keywords: "game computer fps 120") {
                gcFps = OwnSettings.gcRates[$0]
                own.gcFps = gcFps
            }
            SChoice("Bit rate", gcKbps <= 0
                    ? "Adapts to the network as you play: about \(auto.start) Mbit/s at first, up to \(auto.max) for this picture, at most \(min(auto.max, 40)) while friends are there."
                    : "Stays at what you choose, up to 100 Mbit/s; at most 40 while friends are there, as each gets a copy.",
                    choices: ["Auto", "Fixed"], chosen: gcKbps > 0 ? 1 : 0, keywords: "game computer bitrate") {
                // Fixed starts where Auto would start
                gcKbps = $0 == 0 ? 0 : auto.start * 1000
                own.gcBitrate = gcKbps
            }
            if gcKbps > 0 {
                SSlider("Fixed bit rate", "At most this much.", value: Double(gcKbps / 1000), range: 2...100, step: 1, shown: "\(gcKbps / 1000) Mbit/s",
                        keywords: "game computer bitrate fixed", sub: true, valueWidth: 84) {
                    gcKbps = Int($0) * 1000
                    own.gcBitrate = gcKbps
                }
            }
            SChoice("Video codec", gcCodec == 3 ? "AV1 where its graphics card encodes it and this device decodes it. With friends in your room HEVC instead: their apps and browsers decode H.264 and HEVC."
                    : gcCodec == 2 ? "HEVC where its graphics card encodes it: sharper than H.264 at the same bit rate."
                    : gcCodec == 1 ? "H.264 always, as before: every computer and phone decodes it."
                    : "HEVC or AV1 where both can, else H.264. AV1 only while you play alone.",
                    // 0 Automatic, 1 H.264, 2 HEVC, 3 AV1 (where this device does not decode it: HEVC instead, as the desktop's)
                    choices: ["Automatic", "H.264", "HEVC", "AV1"], chosen: gcCodec, keywords: "codec h264 hevc av1 game computer", textMinimum: 180) {
                gcCodec = $0
                own.gcCodec = $0
            }
            SToggle("HDR", !Hdr.supported ? "Needs a screen that shows HDR (Settings › Picture)."
                    : gcCodec == 1 ? "Needs HEVC or AV1."
                    : "HDR10 where its screen shows HDR and it captures it: a Mac with Apple silicon so far. Elsewhere the picture stays SDR.",
                    on: gcHdr && Hdr.supported, enabled: Hdr.supported && gcCodec != 1, keywords: "hdr game computer") { gcHdr = $0; own.gcHdr = $0 }
            SToggle("Match its screen to this one",
                    "Its screen gets your picture's height and frame rate while you play, and goes back after. Not in Steam's Game Mode, where Steam sets the screen.",
                    on: gcMatch, keywords: "resolution match screen game computer steam") { gcMatch = $0; own.gcMatchScreen = $0 }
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
}

/// A console's bitrate in Mbit/s, 2 to 100, kept when the move ends.
private struct BitrateSlider: View {
    let start: Int
    let label: String
    let save: (Int) -> Void
    @State private var value: Double = 0
    var body: some View {
        CtValueSlider(value: value, range: 2...100, step: 1, shown: "\(Int(value)) Mbit/s", valueWidth: 84, width: 240, label: label,
                      done: { save(Int(value)) }) { value = $0 }
            .onAppear { value = Double(start) }
    }
}

/// In Sound & Wi-Fi › Game sound: the console microphone at the start, and where it goes on a game computer.
struct ConsoleMicSettings: View {
    @EnvironmentObject var model: AppModel
    @State private var on = false
    var body: some View {
        SToggle("Console microphone on at the start", "The microphone the console or a game computer hears, not the voice chat.", on: on,
                keywords: "mic unmuted muted start") { on = $0; model.own.micAtStart = $0 }
            .onAppear { on = model.own.micAtStart }
        SRow("On a game computer",
             "The microphone button of the stream sends it there, as “ControlTogether microphone” for its games, Steam and Discord. On Linux and SteamOS; Windows and macOS have no such microphone without a driver for it.",
             keywords: "microphone mic voice game computer steam discord", sub: true)
    }
}

/// Your consoles (the desktop's settings page): the registered ones (Start right away, their login PIN, Delete) and the ones hidden from the start page.
struct YourConsolesSettings: View {
    @EnvironmentObject var model: AppModel
    @State private var rightAway = ""
    @State private var pinFor: MyConsole?
    @State private var deleting: MyConsole?

    var body: some View {
        SGroup("Registered", note: "Start right away: plays that console as soon as the app opens") {
            if model.myConsoles.isEmpty {
                SRow("No console registered yet", "Register one on the start page. Logged in to PSN, yours register by themselves.", keywords: "register console add")
            }
            ForEach(model.myConsoles) { c in
                let key = OwnSettings.consoleKey(c)
                let name = c.name.isEmpty ? "Console" : c.name
                SRow(name, (c.ps5 ? "PS5" : "PS4") + (rightAway == key ? " · starts right away" : ""),
                     keywords: "registered console start right away pin delete", textMinimum: 160) {
                    Text("Start right away").font(Ct.font(13, .bold)).foregroundColor(Ct.textSoft)
                    CtSwitch(on: rightAway == key, label: "Start \(name) right away") { on in
                        rightAway = on ? key : ""
                        model.own.startRightAway = rightAway
                    }
                    SButton("PIN") { pinFor = c }
                    SButton("Delete") { deleting = c }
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
        SGroup("Hidden from the start page", note: "consoles on this network that are not yours") {
            if model.hidden.isEmpty {
                SRow("None hidden", "A console you hide on the start page shows up here, to show it again.", keywords: "hidden consoles show again")
            }
            ForEach(model.hidden) { h in
                SRow(h.name.isEmpty ? "Console" : h.name, "Not registered", keywords: "hidden console show again", titleColor: Ct.textSoft) {
                    SButton("Show again") { model.showConsole(h.id) }
                }
            }
        }
    }
}
