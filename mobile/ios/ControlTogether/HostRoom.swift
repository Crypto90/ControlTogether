// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The room panel while hosting, as the desktop's (gui/src/qml/PlayTogetherBar.qml) for its host, the
// same as the Android app's (ui/HostRoom.kt): the room and its invites, the room code, who knocks,
// Open to newcomers, Room size, Who gets in, Who controls and who plays, PS and Share, the players as
// tiles with what can be done with each, one's own microphone, voices and webcam, Voice & webcam…,
// Friends, Music…, the chat. In the stream menu of one's own console or game computer
// (ConsolePlayView), and on the card of this device shared (HostPanel) in the same design.

import SwiftUI
import UIKit

/// The room panel's content for the host.
struct HostRoomPanel: View {
    @EnvironmentObject var model: AppModel
    @ObservedObject var host: HostShare
    /// The room's chat big.
    let openChat: () -> Void
    let stop: () -> Void
    /// Each guest's statistics, every second while the panel shows; whose every number is open.
    @State private var stats: [Int: GuestStat] = [:]
    @State private var statsSlot: Int?
    @State private var musicOpen = false
    @State private var menuFor: Int?
    @AppStorage("chat_previews") private var previews = true
    private let statsTick = Timer.publish(every: 1, on: .main, in: .common).autoconnect()

    var body: some View {
        VStack(alignment: .leading, spacing: 10) {
            heading
            whoGetsIn
            if !host.talk { HowEverybodyPlays(host: host) } // Just talk: there is no game to control
            // What is shared, and something else in the same room (the desktop's You share, Change…); not This device,
            // whose room lives in the screen broadcast
            if !host.device { YouShare(host: host) }
            if host.device && !host.talk { DeviceSharing(host: host) }
            players
            rest
        }
        // The panel shows the chat: read, as everybody sees
        .onAppear { if let last = host.chat.last { host.read(last.seq) } }
        .onChange(of: host.chat.count) { _ in if let last = host.chat.last { host.read(last.seq) } }
        .onReceive(statsTick) { _ in
            // Settings › Stream statistics › Your guests too, as the desktop's
            guard host.settingsGuestStats else {
                if !stats.isEmpty { stats = [:] }
                return
            }
            var next: [Int: GuestStat] = [:]
            for s in host.guestStats() { next[s.slot] = s }
            if next != stats { stats = next }
        }
        .sheet(isPresented: Binding(get: { statsSlot != nil }, set: { if !$0 { statsSlot = nil } })) {
            if let slot = statsSlot, let s = stats[slot] { GuestStatsCard(stat: s) { statsSlot = nil } }
        }
    }

    /// The room, its invites and code, how friends reach it.
    @ViewBuilder private var heading: some View {
        PanelHeader(kicker: host.isPublic ? "Public room" : host.talk ? "Just talk" : nil, kickerIcon: host.isPublic ? "globe" : nil,
                    title: host.isPublic && !host.roomTitle.isEmpty ? host.roomTitle : "Play Together",
                    line: [host.roomGame.isEmpty ? nil : host.roomGame, host.players.count == 1 ? "1 player" : "\(host.players.count) players"]
                        .compactMap { $0 }.joined(separator: " · ")) {
            if !host.invite.isEmpty {
                InviteButton(host: host)
                NewInviteButton(host: host)
            }
        }
        if !host.problem.isEmpty {
            Text(host.problem).font(Ct.font(13)).foregroundColor(Ct.bad).fixedSize(horizontal: false, vertical: true)
        } else if host.invite.isEmpty {
            Text("Getting the invite ready…").font(Ct.font(13)).foregroundColor(Ct.textSoft)
        }
        if !host.code.isEmpty { RoomCodeRow(code: host.code) }
        if host.isPublic {
            note(host.listed ? "In Public rooms: anyone can find it." : host.listProblem.isEmpty ? "Putting it on the list of public rooms…" : host.listProblem)
        }
        if let line = relayLine { note(line) }
        if let why = host.internetText { note(why) }
        if let upnp = host.upnpText { note(upnp) }
        // A friend tried and could not get in through the two routers: the same steps as on the card over the game, in short
        if host.unreached > 0 && !host.helpSteps.isEmpty && (host.relay == 0 || host.relayFallback) { FriendOutHelp(host: host) }
    }

    /// The console asleep, Open to newcomers, Room size, Who gets in, who knocks.
    @ViewBuilder private var whoGetsIn: some View {
        // The console asleep: waking it
        if host.asleep {
            HStack(spacing: 10) {
                CtIcon(name: "moon", color: Color(red: 0.77, green: 0.71, blue: 0.99)).frame(width: 20, height: 20)
                Text(host.waking ? "Waking the console…" : "The console is asleep. Wake it to play on.")
                    .font(Ct.font(13)).foregroundColor(Ct.textSoft).fixedSize(horizontal: false, vertical: true)
                Spacer(minLength: 4)
                if !host.waking { PanelPill(text: "Wake the console", icon: "power", id: "host.wake") { host.wakeOwn?() } }
            }
            .padding(12)
            .background(RoundedRectangle(cornerRadius: 14).fill(Color.white.opacity(0.04)))
            .overlay(RoundedRectangle(cornerRadius: 14).stroke(Ct.line, lineWidth: 1))
        }

        // A streamer's viewer queue: its own screen (ViewerQueue.swift), as the desktop's window beside the game
        ViewerQueueRow(host: host)

        // Who gets in
        PanelSwitch(title: "Open to newcomers", text: host.locked ? "Closed: nobody new gets in" : "Switch off to keep the room as it is",
                    on: !host.locked, id: "host.open") { host.lock(!$0) }
        roomSize
        if !host.locked {
            PanelLabel(text: "Who gets in")
            let choices: [(Int, String)] = host.device ? [(2, "Ask to join"), (1, "Join as viewers")]
                : [(2, "Ask to join"), (1, "Join as viewers"), (0, "Join and play")]
            SmSegmented(labels: choices.map(\.1), selected: choices.firstIndex { $0.0 == host.policy } ?? 0, id: "host.policy") {
                host.setPolicy(choices[$0].0)
            }
        }
        ForEach(host.pending) { k in KnockCard(host: host, knock: k) }
    }

    /// Everybody who is here, and one's own microphone, voices and webcam.
    @ViewBuilder private var players: some View {
        // Everybody who is here, as tiles; a friend's opens what can be done with them
        PanelLabel(text: host.players.count > 1 ? "Players · choose one for more" : "Players").padding(.top, 4)
        PlayerGrid(tiles: tiles, pictures: host.pictures, open: menuFor) { t -> ((CGRect) -> Void)? in
            if t.you { return nil }
            return { frame in openPlayer(t.player, frame) }
        }

        // One's own microphone, voices and webcam
        HStack(spacing: 6) {
            if !host.talking {
                OwnSwitch(icon: "headphones", text: "Join voice chat", id: "host.voice") { host.talk(true) }
            } else {
                OwnSwitch(icon: host.muted ? "mic-off" : "mic", text: host.muted ? "Mic muted" : "Mic on", tone: host.muted ? .bad : .plain,
                          id: "host.mic") { host.mute(!host.muted) }
                if !host.device {
                    OwnSwitch(icon: host.voicesHeard ? "headphones" : "speaker-off", text: host.voicesHeard ? "Voices on" : "Voices off",
                              tone: host.voicesHeard ? .plain : .bad, id: "host.voices") { host.setVoicesHeard(!host.voicesHeard) }
                }
            }
            if Webcam.available {
                OwnSwitch(icon: "camera", text: host.camera ? "Webcam on" : "Webcam off", tone: host.camera ? .good : .plain, id: "host.webcam") {
                    host.setCamera(!host.camera)
                }
            }
            if host.talking { OwnSwitch(icon: "leave", text: "Leave voice", tone: .dim, id: "host.leavevoice") { host.talk(false) } }
        }
        if host.device {
            PanelHint(text: "Your friends' voices play here as in a call, also while you are in the game; with Join voice chat they hear you, the echo taken out.")
        }
    }

    /// Voice & webcam…, Friends, Music…, the chat, Stop sharing.
    @ViewBuilder private var rest: some View {
        Flow(spacing: 8) {
            // Emotes: the picker on the game picture, where there is one (the menu goes first)
            if !host.device {
                PanelPill(text: "React", icon: "heart", id: "host.react") {
                    model.playAsks.menuToggle += 1
                    model.react()
                }
            }
            PanelPill(text: "Voice & webcam…", icon: "sliders", id: "host.voicesettings") { model.openSettings(at: "voice") }
            PanelPill(text: "Friends", icon: "people", id: "host.friends") { model.openFriends() }
            if !host.device, host.ownMusic != nil {
                PanelPill(text: "Music…", icon: "music", id: "host.music") { musicOpen.toggle() }
            }
        }
        if musicOpen, !host.device, let music = host.ownMusic { HostMusicSection(host: host, music: music) }
        InlineChat(lines: host.chat, deleted: host.marks.deleted, pending: host.pendingChat,
                   names: host.players.filter { !$0.host }.map(\.name), onOpenBig: openChat) { text in
            host.say(text, previews: previews)
        }
        PanelLine()
        PanelRow(title: "Stop sharing", text: host.device ? "Friends leave; this device is yours again." : "Friends leave; you play on.") {
            TopPill(text: "Stop sharing", icon: "leave", danger: true, id: "host.stop", action: stop)
        }
    }

    private var tiles: [TileInfo] {
        host.players.map { p in
            TileInfo(player: p, you: p.host,
                     cam: p.host ? (host.camera ? host.ownCam : nil) : (p.media & 4 != 0 ? host.cams[p.slot] : nil),
                     mirror: p.host,
                     talking: !p.host && host.speaking.contains(p.slot) && !host.mutedHere.contains(p.slot),
                     plays: p.host || (p.canControl && host.mode != "host"),
                     voice: p.host ? host.talking : p.media & 1 != 0,
                     muted: p.host ? host.talking && host.muted : host.silenced.contains(p.slot) || (p.media & 1 != 0 && p.media & 2 != 0),
                     mutedHere: !p.host && host.mutedHere.contains(p.slot),
                     number: host.playerNumbers[p.slot] ?? 0,
                     keyMouse: host.keyMouse.contains(p.slot))
        }
    }

    private var roomSize: some View {
        let places = host.maxGuests
        let here = host.players.count
        return PanelRow(title: "Room size",
                        text: (places == 1 ? "You and 1 friend" : "You and up to \(places) friends") + " · "
                            + (here > places + 1 ? "\(here) here: nobody new gets in" : "\(here) here"),
                        textColor: here > places + 1 ? Ct.wait : Ct.textSoft) {
            HStack(spacing: 8) {
                SquareButton(icon: "minus", label: "Fewer", enabled: places > 1, id: "host.fewer") { host.roomSize(places - 1) }
                Text("\(places + 1)").font(Ct.font(18, .heavy)).foregroundColor(Ct.text).frame(minWidth: 22)
                SquareButton(icon: "plus", label: "More", enabled: places < host.maxGuestsLimit, id: "host.more") { host.roomSize(places + 1) }
            }
        }
    }

    private var relayLine: String? {
        switch host.relay {
        case 1: return "Connecting to the relay…"
        case 2: return "Friends join through the relay."
        case 3: return host.relayFallback ? "The relay is not used: friends join this device directly and learn its internet address." : "The relay: " + host.relayError
        default: return host.relayProblem.isEmpty ? nil : "The relay: " + host.relayProblem
        }
    }

    private func note(_ text: String) -> some View {
        Text(text).font(Ct.font(12)).foregroundColor(Ct.headingSoft).fixedSize(horizontal: false, vertical: true)
    }

    /// What can be done with one friend, as the desktop's player menu.
    private func openPlayer(_ p: Player, _ frame: CGRect) {
        let control = host.controlling.contains(p.slot)
        let allowed = host.keyMouse.contains(p.slot)
        let silenced = host.silenced.contains(p.slot)
        let camBlocked = host.camBlocked.contains(p.slot)
        let chatBlocked = host.chatBlocked.contains(p.slot)
        let fromQueue = host.fromQueue.contains(p.slot)
        let muted = host.mutedHere.contains(p.slot)
        let name = p.name.isEmpty ? "Player \(p.slot + 1)" : p.name
        let hasStats = stats[p.slot] != nil
        let h = host
        menuFor = p.slot
        SmPopups.shared.show(from: frame, returnTo: "tile.\(p.slot)", onClose: { menuFor = nil }) {
            Text(name).font(Ct.font(15, .heavy)).foregroundColor(Ct.text).padding(.horizontal, 10).padding(.vertical, 6)
            // Who only watches has no use for them
            if h.gameComputer && h.keyMouseNewcomers {
                SmEntry(text: allowed ? "No mouse and keyboard" : "Allow mouse and keyboard", icon: "keyboard",
                        enabled: p.canControl && h.mode != "host", id: "player.keys") { h.setKeyMouse(p.slot, !allowed) }
            }
            // Remote desktop: in a private room only, as the desktop's
            if h.gameComputer && !h.isPublic {
                SmEntry(text: control ? "Take back the game computer" : "Let them control the game computer", icon: "remote-desktop", id: "player.control") {
                    h.letControl(p.slot, !control)
                }
            }
            // While only the host controls, letting somebody play would change nothing yet
            if !h.device {
                SmEntry(text: p.canControl ? "Only let them watch" : "Let them play", icon: p.canControl ? "eye" : "gamepad",
                        enabled: h.mode != "host", id: "player.play") { h.letPlay(p.slot, !p.canControl) }
            }
            SmEntry(text: muted ? "Hear \(name) again" : "Mute \(name) for me", icon: muted ? "headphones" : "speaker-off", id: "player.mutehere") {
                h.muteHere(p.slot, !muted)
            }
            SmEntry(text: silenced ? "Let everybody hear them again" : "Mute for everybody", icon: silenced ? "mic" : "mic-off", id: "player.silence") {
                h.silence(p.slot, !silenced)
            }
            // What the host passes on of this player: their webcam and what they write (also for the viewer queue)
            SmEntry(text: camBlocked ? "Let everybody see their webcam" : "Webcam off for everybody", icon: "camera", id: "player.camblock") {
                h.setCamBlocked(p.slot, !camBlocked)
            }
            SmEntry(text: chatBlocked ? "Let them write in the chat" : "Chat off for them", icon: "chat", id: "player.chatblock") {
                h.setChatBlocked(p.slot, !chatBlocked)
            }
            // A streaming friend runs the viewer queue for their stream: their app shows it, this room lets the viewers in
            // through the relay (docs/viewer-queue.md). Not for a web browser (it cannot go live) nor a viewer from the queue itself
            if !p.host && !p.web && !fromQueue {
                SmEntry(text: p.runsQueue ? "Take the viewer queue back" : "Let \(name) run the viewer queue", icon: "people", id: "player.queue") {
                    h.queueManager(p.runsQueue ? 0 : p.slot)
                }
            }
            if hasStats { SmEntry(text: "Their numbers", icon: "stats", id: "player.stats") { statsSlot = p.slot } }
            SmMenuLine()
            SmEntry(text: "Remove from the session", icon: "leave", danger: true, id: "player.kick") { h.kick(p.slot) }
            SmEntry(text: "Remove and block", icon: "close", danger: true, id: "player.block") { h.block(p.slot) }
        }
    }
}

/// The room code, big enough to read out, with Copy.
private struct RoomCodeRow: View {
    let code: String
    @State private var copied = false
    var body: some View {
        PanelRow(title: "Room code", text: "Friends type it under Join, in the app or on play.controltogether.com.") {
            VStack(alignment: .trailing, spacing: 4) {
                Text(Streamer.hideCode(code)).font(Ct.font(18, .heavy)).tracking(1.5).foregroundColor(Ct.focus).lineLimit(1).fixedSize()
                PanelPill(text: copied ? "Copied" : "Copy", icon: copied ? "check" : "copy", height: 30, id: "host.code") {
                    UIPasteboard.general.string = code.replacingOccurrences(of: " ", with: "")
                    copied = true
                    DispatchQueue.main.asyncAfter(deadline: .now() + 1.5) { copied = false }
                }
            }
        }
    }
}

/**
 Invite: the invites as the desktop's invite menu has them, each copied at a press: the link everybody can open first,
 then those for the app only (the same network, the internet, IPv6); the supporter's room link; Share… to send the link on.
 */
private struct InviteButton: View {
    @ObservedObject var host: HostShare
    @State private var frame = CGRect.zero
    @State private var copied = false
    @State private var sharing = false

    var body: some View {
        let inv = host.invites
        let internet = host.appInvite
        // With a relay both lead there: one entry is enough
        let oneForAll = !inv.lan.isEmpty && inv.lan == internet
        let web = host.webLink
        var app: [(String, String)] = []
        if !inv.lan.isEmpty && !oneForAll { app.append(("For the app, in the same network", inv.lan)) }
        app.append((oneForAll ? "For the app, at home or elsewhere" : "For the app, over the internet", internet))
        if !inv.ipv6.isEmpty { app.append(("For the app, over the internet with IPv6", inv.ipv6)) }
        let link = host.roomLink
        return PanelPill(text: copied ? "Copied" : "Invite", icon: copied ? "check" : "copy", height: 34, id: "host.invite") {
            if web.isEmpty && app.count == 1 && link.isEmpty {
                UIPasteboard.general.string = app[0].1
                flash()
                return
            }
            SmPopups.shared.show(from: frame, returnTo: "host.invite") {
                if !web.isEmpty {
                    SmEntry(text: "Link for everybody: opens in any browser", detail: String(Streamer.hide(web).prefix(60)), icon: "link", id: "invite.web") {
                        UIPasteboard.general.string = web
                        flash()
                    }
                    SmMenuLine()
                }
                ForEach(Array(app.enumerated()), id: \.offset) { i, item in
                    SmEntry(text: item.0, detail: String(Streamer.hide(item.1).prefix(60)), icon: item.1 == inv.lan && !oneForAll ? "home" : "globe",
                            id: "invite.\(i)") {
                        UIPasteboard.general.string = item.1
                        flash()
                    }
                }
                if !link.isEmpty {
                    SmEntry(text: "Room link", detail: link.replacingOccurrences(of: "https://", with: ""), icon: "heart", id: "invite.roomlink") {
                        UIPasteboard.general.string = link
                        flash()
                    }
                }
                SmMenuLine()
                SmEntry(text: "Share…", icon: "forward", id: "invite.share") { sharing = true }
            }
        }
        .globalFrame($frame)
        .sheet(isPresented: $sharing) { ShareSheet(items: [host.friendLink]) }
    }

    private func flash() {
        copied = true
        DispatchQueue.main.asyncAfter(deadline: .now() + 1.5) { copied = false }
    }
}

/// iOS's own way of sending something on.
struct ShareSheet: UIViewControllerRepresentable {
    let items: [Any]
    func makeUIViewController(context: Context) -> UIActivityViewController { UIActivityViewController(activityItems: items, applicationActivities: nil) }
    func updateUIViewController(_ controller: UIActivityViewController, context: Context) {}
}

/// New invite: a new one (the old ones stop working), or a new start for the next group.
private struct NewInviteButton: View {
    @ObservedObject var host: HostShare
    @State private var frame = CGRect.zero

    var body: some View {
        SquareButton(icon: "refresh", label: "New invite", size: 34, id: "host.newinvite") {
            let h = host
            SmPopups.shared.show(from: frame, returnTo: "host.newinvite") {
                Text("The invites and links you handed out stop working. Who is in stays and gets the new one by itself: remove first whom you do not want back. With an older app they need it from you once their connection breaks.")
                    .font(Ct.font(12)).foregroundColor(Ct.textSoft).frame(width: 300, alignment: .leading).fixedSize(horizontal: false, vertical: true)
                    .padding(.horizontal, 10).padding(.vertical, 6)
                SmEntry(text: "Make a new invite", icon: "refresh", id: "newinvite.make") { h.newInvite() }
                Text("Or start over for the next group: everybody leaves, the chat starts empty, the game goes on.")
                    .font(Ct.font(12)).foregroundColor(Ct.textSoft).frame(width: 300, alignment: .leading).fixedSize(horizontal: false, vertical: true)
                    .padding(.horizontal, 10).padding(.vertical, 6)
                SmEntry(text: "End for everyone, new invite", icon: "leave", danger: true, id: "newinvite.over") { h.startOver() }
                SmMenuLine()
                SmEntry(text: "Keep the invite", icon: "check", id: "newinvite.keep") {}
            }
        }
        .globalFrame($frame)
    }
}

/// Somebody knocks: Let in or No, in the panel as on the desktop.
struct KnockCard: View {
    @ObservedObject var host: HostShare
    let knock: Knock

    var body: some View {
        HStack(spacing: 8) {
            VStack(alignment: .leading, spacing: 2) {
                Text("\(knock.name.isEmpty ? "?" : knock.name) wants to join").font(Ct.font(14, .heavy)).foregroundColor(Ct.text).lineLimit(1)
                if knock.web { Text("From a web browser").font(Ct.font(12)).foregroundColor(Ct.textSoft) }
            }
            Spacer(minLength: 4)
            PadButton("Let in", small: true, id: "knock.in.\(knock.id)") { host.admit(knock, true) }
            PadButton("No", primary: false, small: true, id: "knock.no.\(knock.id)") { host.admit(knock, false) }
        }
        .padding(.horizontal, 12).padding(.vertical, 10)
        .background(RoundedRectangle(cornerRadius: 14).fill(Ct.wait.opacity(0.10)))
        .overlay(RoundedRectangle(cornerRadius: 14).stroke(Ct.wait.opacity(0.45), lineWidth: 1))
    }
}

/// This device while shared, as the desktop's room panel has it for This computer: its bit rate and its sound,
/// changed at once (the broadcast extension takes them) and kept for the next time (Settings › This device).
/// iOS gives a broadcast all the apps' sound together: no single app to choose, as on Android and the desktop.
private struct DeviceSharing: View {
    @ObservedObject var host: HostShare
    @State private var held: Int?

    var body: some View {
        let kbps = AppOptions.deviceKbps
        let p = DevicePicture.of(height: AppOptions.deviceHeight, fps: AppOptions.deviceFps, kbps: kbps)
        VStack(alignment: .leading, spacing: 6) {
            PanelLabel(text: "Bit rate")
            HStack(spacing: 10) {
                SmSegmented(labels: ["Auto", "Fixed"], selected: kbps > 0 ? 1 : 0, height: 36, fill: false, id: "host.bitrate") {
                    // Fixed starts where Auto is for this picture
                    host.setDeviceBitrate($0 == 0 ? 0 : max(1, p.mbps) * 1000)
                }
                if kbps > 0 {
                    DockSlider(value: Double((held ?? kbps) / 1000), range: 1...100, width: 150) { v in
                        held = Int(v.rounded()) * 1000
                    }
                    DockValue(text: "\((held ?? kbps) / 1000) Mbit/s", width: 84)
                }
            }
            .onChange(of: held) { v in
                // Sent once the finger rests a moment
                guard let v else { return }
                DispatchQueue.main.asyncAfter(deadline: .now() + 0.5) { if held == v { host.setDeviceBitrate(v); held = nil } }
            }
            Text(p.auto ? "About \(p.mbps) Mbit/s for each friend. Less plays better for friends on a phone or a slow connection. Changes at once."
                 : "At most \(p.mbps) Mbit/s for each friend. Changes at once.")
                .font(Ct.font(12)).foregroundColor(Ct.textDim)
            PanelLabel(text: "Sound")
            SmSegmented(labels: ["What the apps play", "No sound"], selected: AppOptions.deviceSound == "none" ? 1 : 0, height: 36, fill: false,
                        id: "host.sound") { host.setDeviceSound($0 == 1 ? "none" : "") }
            Text(AppOptions.deviceSound == "none" ? "Your friends hear no sound of this device, only the voice chat."
                 : "Everything the apps on this device play. iOS gives a broadcast all of it together.")
                .font(Ct.font(12)).foregroundColor(Ct.textDim)
        }
    }
}

/// The room panel's You share, as the desktop's: what the room gets now, and Change… (the Host page in its switching way).
private struct YouShare: View {
    @EnvironmentObject var model: AppModel
    @ObservedObject var host: HostShare

    var body: some View {
        VStack(alignment: .leading, spacing: 6) {
            PanelLabel(text: "You share")
            HStack(spacing: 10) {
                Text(host.talk ? "Nothing: just talking" : (host.sourceName.isEmpty ? "Your console" : host.sourceName))
                    .font(Ct.font(14, .semibold)).foregroundColor(Ct.text).lineLimit(1)
                    .frame(maxWidth: .infinity, alignment: .leading)
                PanelPill(text: "Change…", icon: "refresh", id: "host.change") { model.switchAsk = true }
            }
            Text("Another console, a game computer or nothing: the room and everybody in it stay.")
                .font(Ct.font(12)).foregroundColor(Ct.textDim)
        }
    }
}
