// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// In a friend's session: the game fills the screen; joining, waiting to be let in, joining again
// after a drop and the end are said over it. The menu (a tap, the controller's menu buttons, ⌘O)
// follows the desktop's stream menu: the players, the voice chat, the picture, the controller, the
// music, the chat, the touch controls and Leave.

import CTCore
import SwiftUI

/**
 What the session's screen is asked from elsewhere: the keyboard's shortcuts, the controller's menu
 buttons, a tap on the Just talk lobby, Settings closing. Each is a count that goes up once per ask.
 */
final class PlayAsks: ObservableObject {
    /// The menu opens, or closes when it is open (⌘O, the controller's menu buttons).
    @Published var menuToggle = 0
    /// The menu opens (the lobby's room was tapped).
    @Published var menuOpen = 0
    /// The chat opens (⌘T).
    @Published var chat = 0
    /// The statistics step: off, compact, detailed (⌘⇧S).
    @Published var stats = 0
    /// Settings closed: what they set for the picture is read again.
    @Published var settings = 0
}

/// The Just talk lobby's note: how its menu opens.
let lobbyNote = "No game is shared · tap the room for the menu"

struct PlayView: View {
    @EnvironmentObject var model: AppModel
    @ObservedObject var session: Session
    @ObservedObject private var pads: Pads
    @ObservedObject private var asks: PlayAsks
    @State private var menu = false
    @State private var chatOpen = false
    /// Remote desktop: the finger is the host computer's pointer (where the host lets us).
    @State private var desktop = false
    /// The statistics: 0 off, 1 one line of what Settings chose, 2 every number (as the desktop's stats button steps; kept).
    @State private var stats = 0
    @State private var touch = true
    @State private var toast: String?
    @State private var lastSeen = 0
    /// The picture on this screen (kept): how it fills it, the zoom, the quality, smoother motion.
    @State private var fit = "fit"
    @State private var zoom = 0.0
    @State private var quality = 0
    @State private var smooth = 0
    /// Just talk: the lobby, or the plain view.
    @State private var lobbyOn = true
    /// Leave asks first whether the host's console goes to rest (Ask me, and we are the last one out).
    @State private var leaveAsk = false
    /// A webcam big, over the game (its slot), until tapped.
    @State private var bigCam: Int?
    /// "Your turn" and the half-minute before it.
    @State private var turnNote: String?
    @State private var turnNotes = TurnNotes()
    @Environment(\.scenePhase) private var scenePhase

    init(session: Session, pads: Pads, asks: PlayAsks) {
        self.session = session
        _pads = ObservedObject(wrappedValue: pads)
        _asks = ObservedObject(wrappedValue: asks)
    }

    private var playstation: Bool { (session.room?.source ?? 0) == 0 }
    private var playing: Bool { session.phase == .playing }
    private var talkOnly: Bool { session.room?.talkOnly == true }
    /// Something of the session's screen is in front of the game.
    private var inFront: Bool { menu || chatOpen || leaveAsk || bigCam != nil }

    var body: some View {
        ZStack {
            Color.black.ignoresSafeArea()
            // The picture: fitted, zoomed or stretched, at the quality chosen (GameVideoView decides how it is drawn)
            GameVideoView(session: session, fit: fit, zoom: zoom, quality: quality, smooth: smooth).ignoresSafeArea()
            // The pointer hidden over the game while nothing is open over it (Settings › Mouse pointer, Picture.swift)
            PointerHider(active: session.phase == .playing && !menu && !chatOpen).frame(width: 0, height: 0)
            controllerOnly
            controls
            overlay
            rejoining
            extras
            // Weak connection (PlayNotes.swift)
            if playing { PlayNotes(session: session) }
            statsCard
            noteCard
            if menu && playing { menuCard }
            bigCamCard
            if leaveAsk, let room = session.room {
                LeaveDialog(room: room, onRest: { leaveAsk = false; model.leave(rest: true) },
                            onLeave: { leaveAsk = false; model.leave() }, onStay: { leaveAsk = false })
            }
        }
        .statusBarHidden(true)
        .persistentSystemOverlays(.hidden)
        .sheet(isPresented: $chatOpen) {
            ChatView(session: session).presentationDetents([.medium, .large])
        }
        .onChange(of: session.chat) { chat in
            guard let newest = chat.last else { return }
            if chatOpen {
                lastSeen = newest.seq
                session.read(newest.seq)
            } else if model.hud == nil && !newest.own && !newest.history && newest.seq > lastSeen { // the display has notes of its own
                toast = "\(newest.name): \(newest.text)"
                DispatchQueue.main.asyncAfter(deadline: .now() + 5) { toast = nil }
            }
        }
        .onChange(of: scenePhase) { phase in
            if phase == .active { session.video.restart() }
        }
        .onAppear {
            let s = model.settings
            stats = s.statsLevel
            fit = s.pictureFit
            zoom = s.pictureZoom
            quality = s.videoQuality
            smooth = s.smoothMotion
            lobbyOn = s.lobby
        }
        .onChange(of: inFront) { model.front = $0 }
        // Left from the menu: nothing of this screen stays in front for the next session's display
        .onDisappear { model.front = false }
        // What the app asks: the shortcuts, the controller's menu buttons, the lobby's tap, Settings closed
        .onChange(of: asks.menuToggle) { _ in if playing { menu.toggle() } }
        .onChange(of: asks.menuOpen) { _ in if playing { menu = true } }
        .onChange(of: asks.chat) { _ in if playing { menu = false; chatOpen = true } }
        .onChange(of: asks.stats) { _ in stepStats() }
        .onChange(of: asks.settings) { _ in
            quality = model.settings.videoQuality
            smooth = model.settings.smoothMotion
        }
        // One at a time: our turn in half a minute, and when it comes, with a sound and a light tap
        .task(id: TurnWatch(room: session.room, playing: playing)) { await watchTurns() }
        .task(id: turnNote) {
            guard turnNote != nil else { return }
            try? await Task.sleep(nanoseconds: 6_000_000_000)
            if !Task.isCancelled { turnNote = nil }
        }
    }

    // MARK: - over the picture

    /// Controller only: no picture here, and how to get it.
    @ViewBuilder private var controllerOnly: some View {
        if playing && !session.pictureAndSound && !talkOnly {
            Text("Controller only: no picture and sound here. Your controller plays along.\nTo get picture and sound: stream menu → Picture and sound.")
                .font(Ct.font(14)).foregroundColor(Ct.textSoft).multilineTextAlignment(.center)
                .frame(maxWidth: 440).padding(28)
        }
    }

    @ViewBuilder private var controls: some View {
        if desktop && playing && session.room?.desktop == true {
            let r = session.room.map { $0.width > 0 && $0.height > 0 ? CGFloat($0.width) / CGFloat($0.height) : 16 / 9 } ?? 16 / 9
            DesktopLayer(ratio: r, send: { b, x, y, w, k in session.keyMouse(buttons: b, moveX: 0, moveY: 0, wheelY: w, keys: k, absolute: true, x: x, y: y) },
                         done: { desktop = false })
        } else if playing && touch && !pads.inUse && !talkOnly {
            TouchControls(playstation: playstation) { model.setTouch($0) }
                .ignoresSafeArea()
            Button { menu = true } label: {
                Image(systemName: "line.3.horizontal").font(.system(size: 18, weight: .semibold)).foregroundColor(.white)
                    .frame(width: 44, height: 44).background(Circle().fill(Color.white.opacity(0.12)))
            }
            .accessibilityLabel("Menu")
            .frame(maxHeight: .infinity, alignment: .top).padding(.top, 64)
        } else if playing {
            // A touch after a while without the controller brings the touch controls back, as on Android
            Color.clear.contentShape(Rectangle()).onTapGesture { if talkOnly || !(touch && pads.touched()) { menu.toggle() } }
        }
    }

    @ViewBuilder private var overlay: some View {
        switch session.phase {
        case .connecting:
            centre {
                ProgressView().tint(Ct.focus).scaleEffect(1.3)
                Text("Joining…").font(Ct.font(17, .bold)).foregroundColor(Ct.text).padding(.top, 16)
                Text("Looking for your friend's session").font(Ct.font(14)).foregroundColor(Ct.textSoft)
                Button("Cancel") { model.leave() }.buttonStyle(CtButtonStyle(primary: false)).padding(.top, 18)
            }
        case .waiting:
            centre {
                ProgressView().tint(Ct.wait).scaleEffect(1.3)
                Text("Waiting to be let in").font(Ct.font(17, .bold)).foregroundColor(Ct.text).padding(.top, 16)
                Text("The host lets guests in by hand. It can take a moment.").font(Ct.font(14)).foregroundColor(Ct.textSoft).multilineTextAlignment(.center)
                Button("Cancel") { model.leave() }.buttonStyle(CtButtonStyle(primary: false)).padding(.top, 18)
            }
        case .failed(let why):
            centre {
                Text("Couldn't join").font(Ct.font(22, .bold)).foregroundColor(Ct.text)
                Text(why).font(Ct.font(14)).foregroundColor(Ct.textSoft).multilineTextAlignment(.center).padding(.top, 6)
                HStack(spacing: 10) {
                    Button("Try again") { model.again() }.buttonStyle(CtButtonStyle())
                    Button("Back") { model.leave() }.buttonStyle(CtButtonStyle(primary: false))
                }.padding(.top, 18)
            }
        case .ended(let reason):
            centre {
                Text(endText(reason)).font(Ct.font(22, .bold)).foregroundColor(Ct.text).multilineTextAlignment(.center)
                if !session.codecChanged && (reason == Int32(CT_END_LOST) || reason == Int32(CT_END_HOST_RECONNECTING)) {
                    Text("Join again in a moment.").font(Ct.font(14)).foregroundColor(Ct.textSoft).padding(.top, 6)
                }
                HStack(spacing: 10) {
                    if reason != Int32(CT_END_REMOVED) {
                        Button("Join again") { model.again() }.buttonStyle(CtButtonStyle())
                    }
                    Button("Back") { model.leave() }.buttonStyle(CtButtonStyle(primary: reason == Int32(CT_END_REMOVED)))
                }.padding(.top, 18)
            }
        case .playing:
            if session.rejoin.isEmpty && session.room?.asleep == true {
                centre {
                    Text("The console is asleep").font(Ct.font(22, .bold)).foregroundColor(Ct.text)
                    if session.room?.me?.mayWake == true {
                        Button("Wake the console") { session.wake() }.buttonStyle(CtButtonStyle()).padding(.top, 14)
                    } else {
                        Text("The host can wake it.").font(Ct.font(14)).foregroundColor(Ct.textSoft)
                    }
                }
            }
        }
    }

    /// Joining again by itself after a drop: the session stays, the picture comes back.
    @ViewBuilder private var rejoining: some View {
        if playing && !session.rejoin.isEmpty {
            centre {
                ProgressView().tint(Ct.wait).scaleEffect(1.3)
                Text(session.rejoin == "host" ? "The host lost its console — waiting for it to come back…" : "Connection to the host lost — reconnecting…")
                    .font(Ct.font(17, .bold)).foregroundColor(Ct.text).multilineTextAlignment(.center).padding(.top, 16)
                Button("Leave") { model.leave() }.buttonStyle(CtButtonStyle(primary: false)).padding(.top, 18)
            }
        }
    }

    /// Whose turn it is, and the webcams (a tap shows one big).
    @ViewBuilder private var extras: some View {
        if playing, let room = session.room {
            TurnBanner(room: room).frame(maxHeight: .infinity, alignment: .top).padding(.top, 14)
            WebcamTiles(session: session, mirrorOwn: model.settings.camFacing != "back", onOpen: { bigCam = $0 })
                .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .topTrailing)
                .padding(.top, 12).padding(.trailing, 12)
        }
    }

    @ViewBuilder private var statsCard: some View {
        if stats > 0, let s = session.stats {
            // Compact: the line of what Settings chose (what does not apply is left out); detailed: every number
            let text = stats == 1 ? compactLine(s) : detailed(s)
            if !text.isEmpty {
                Text(text)
                    .font(.system(size: 12, weight: .medium)).foregroundColor(.white)
                    .padding(.horizontal, 8).padding(.vertical, 4)
                    .background(RoundedRectangle(cornerRadius: 8).fill(Color.black.opacity(0.55)))
                    .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .topLeading).padding(12)
            }
        }
    }

    /// A turn's note (outlined), or a new message while the chat is closed.
    @ViewBuilder private var noteCard: some View {
        if let text = turnNote ?? toast {
            Text(text).font(Ct.font(14)).foregroundColor(Ct.text).lineLimit(2)
                .padding(.horizontal, 14).padding(.vertical, 8)
                .background(RoundedRectangle(cornerRadius: 12).fill(Ct.popup))
                .overlay(RoundedRectangle(cornerRadius: 12).stroke(turnNote != nil ? Ct.focus : Ct.lineStrong, lineWidth: 1))
                .frame(maxHeight: .infinity, alignment: .top).padding(.top, turnNote != nil ? 56 : 14)
        }
    }

    @ViewBuilder private var bigCamCard: some View {
        if let slot = bigCam {
            let mine = slot == session.room?.you
            BigCam(jpeg: mine ? session.ownCam : session.cams[slot],
                   name: mine ? "You" : session.room?.players.first { $0.slot == slot }?.name ?? "",
                   mirror: mine && model.settings.camFacing != "back") { bigCam = nil }
        }
    }

    private func endText(_ reason: Int32) -> String {
        if session.codecChanged { return "The host changed its video settings. Please join again." }
        switch reason {
        case Int32(CT_END_REMOVED): return "The host took you out of the session"
        case Int32(CT_END_LOST): return "The connection was lost"
        case Int32(CT_END_HOST_RECONNECTING): return "The host is getting the console back"
        default: return "The session has ended"
        }
    }

    private func centre<Content: View>(@ViewBuilder _ content: () -> Content) -> some View {
        ZStack {
            Ct.ground.opacity(0.92).ignoresSafeArea()
            VStack(spacing: 2) { content() }.padding(28).frame(maxWidth: 440)
        }
    }

    // MARK: - the menu

    private var menuCard: some View {
        GeometryReader { geo in
            ScrollView {
                VStack(alignment: .leading, spacing: 0) {
                    Text(session.room.map { "\($0.hostName)'s session" } ?? "Session").font(Ct.font(22, .bold)).foregroundColor(Ct.text)
                    Text(modeText(session.room?.mode)).font(Ct.font(14)).foregroundColor(Ct.textSoft).padding(.top, 2).padding(.bottom, 12)
                    ForEach(session.room?.players ?? []) { p in
                        PlayerRow(player: p, you: p.slot == session.room?.you, session: session)
                    }
                    voiceMenu
                    if !talkOnly { pictureMenu }
                    if let room = session.room { RoomActions(room: room, session: session) }
                    controllerMenu
                    MusicCard(session: session)
                    Flow(spacing: 8) {
                        Button("Chat") { chatOpen = true; menu = false }.buttonStyle(CtButtonStyle())
                        Button("Friends") { menu = false; model.openFriends() }.buttonStyle(CtButtonStyle(primary: false))
                        if model.hud != nil {
                            Button("Overlays") { menu = false; model.hud?.options() }.buttonStyle(CtButtonStyle(primary: false))
                        }
                        if session.room?.desktop == true {
                            Button("Remote desktop") { menu = false; desktop = true }.buttonStyle(CtButtonStyle(primary: false))
                        }
                        if !talkOnly {
                            Button(touch ? "Hide touch" : "Touch controls") { touch.toggle() }.buttonStyle(CtButtonStyle(primary: false))
                        }
                        Button(stats == 0 ? "Stats" : stats == 1 ? "Every number" : "Hide stats") { stepStats() }
                            .buttonStyle(CtButtonStyle(primary: false))
                    }.padding(.top, 14)
                    Flow(spacing: 8) {
                        Button("Back to the game") { menu = false }.buttonStyle(CtButtonStyle(primary: false))
                        Button("Settings") { menu = false; model.settingsOpen = true }.buttonStyle(CtButtonStyle(primary: false))
                        Button("Leave") { leave() }.buttonStyle(CtButtonStyle(primary: false))
                    }.padding(.top, 10)
                }
                .padding(20)
                .frame(maxWidth: 440, alignment: .leading)
                .background(RoundedRectangle(cornerRadius: 22).fill(Ct.card))
                .overlay(RoundedRectangle(cornerRadius: 22).stroke(Ct.lineStrong, lineWidth: 1))
                .padding(20)
                .frame(maxWidth: .infinity, minHeight: geo.size.height)
                // A tap beside the card closes the menu; taps on the card stay on it
                .background(Color.black.opacity(0.001).onTapGesture { menu = false })
            }
        }
        .background(Color.black.opacity(0.55).ignoresSafeArea())
    }

    /// One's own microphone, voices and webcam, as the desktop's stream menu; the rest of it in Settings.
    @ViewBuilder private var voiceMenu: some View {
        menuLabel("Voice chat")
        Flow(spacing: 6) {
            if !session.voice {
                Button("Join voice chat") { session.setVoice(true); model.talk(true) }.buttonStyle(SmallButton())
            } else {
                let micOn = session.talking && !session.muted
                Button(micOn ? "Mic on" : "Mic muted") {
                    if !session.talking { session.mute(false); model.talk(true) } else { session.mute(!session.muted) }
                }
                .buttonStyle(SmallButton(primary: false))
                Button(session.voicesHeard ? "Voices on" : "Voices off") { session.setVoicesHeard(!session.voicesHeard) }
                    .buttonStyle(SmallButton(primary: false))
            }
            if Webcam.available {
                Button(session.camera ? "Webcam on" : "Webcam off") { model.camera(!session.camera) }.buttonStyle(SmallButton(primary: false))
            }
            if session.voice {
                Button("Leave voice") { model.talk(false); session.setVoice(false) }.buttonStyle(SmallButton(primary: false))
            }
        }
        // Voice & webcam in Settings, as the desktop's; the room's music for us; the controllers and keys
        let hostMusic = session.room?.players.first { $0.host }.map { $0.media & 64 != 0 } ?? false
        Flow(spacing: 6) {
            Button("Voice & webcam…") { menu = false; model.openSettings(at: "voice") }.buttonStyle(SmallButton(primary: false))
            if hostMusic {
                Button(session.musicOn ? "Music on" : "Music off") {
                    let on = !session.musicOn
                    session.setMusicOn(on)
                    model.settings.musicMuted = !on
                }
                .buttonStyle(SmallButton(primary: false))
            }
            Button("Controllers…") { menu = false; model.openSettings(at: "controllers") }.buttonStyle(SmallButton(primary: false))
            Button("Keyboard & mouse…") { menu = false; model.openKeys() }.buttonStyle(SmallButton(primary: false))
            if talkOnly {
                Button(lobbyOn ? "Plain view" : "Lobby") {
                    lobbyOn.toggle()
                    model.settings.lobby = lobbyOn
                    model.hud?.lobby(lobbyOn, note: lobbyNote)
                }
                .buttonStyle(SmallButton(primary: false))
            }
        }
        .padding(.top, 8)
    }

    /**
     A guest decides here, any time, whether picture and sound come to this device; and the picture
     as the desktop's stream menu has it: which one comes (the host's original or smaller one), how
     it fills the screen (Fit keeps its shape, Zoom past the edges, Stretch fills), its quality and
     smoother motion.
     */
    @ViewBuilder private var pictureMenu: some View {
        HStack(spacing: 12) {
            VStack(alignment: .leading, spacing: 2) {
                Text("Picture and sound").font(Ct.font(15, .semibold)).foregroundColor(Ct.text)
                Text(session.pictureAndSound ? "The game here too, as the host sends it" : "Controller only: your controller plays along, rumble too")
                    .font(Ct.font(12)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true)
            }
            Spacer(minLength: 8)
            Toggle("", isOn: Binding(get: { session.pictureAndSound }, set: { session.setPictureAndSound($0) }))
                .labelsHidden().tint(Ct.buttonFrom)
        }
        .padding(.top, 14)
        if session.pictureAndSound, let room = session.room {
            menuLabel("Picture")
            if let pic = room.picture {
                Flow(spacing: 6) {
                    ForEach([(0, "Auto"), (1, pic.originalHeight > 0 ? "Original \(pic.originalHeight)p" : "Original"),
                             (2, pic.smallerHeight > 0 ? "Smaller \(pic.smallerHeight)p" : "Smaller")], id: \.0) { choice, label in
                        Button(label) { session.setPicture(choice) }.buttonStyle(SmallButton(primary: pic.choice == choice))
                    }
                }
                .padding(.bottom, 8)
            }
            Flow(spacing: 6) {
                ForEach([("fit", "Fit"), ("zoom", "Zoom"), ("stretch", "Stretch")], id: \.0) { mode, label in
                    Button(label) { fit = mode; model.settings.pictureFit = mode }.buttonStyle(SmallButton(primary: fit == mode))
                }
            }
            if fit == "zoom" {
                HStack(spacing: 8) {
                    Button("−") { setZoom(zoom - 0.1) }.buttonStyle(SmallButton(primary: false)).disabled(zoom <= -1)
                        .accessibilityLabel("Zoom out")
                    Slider(value: Binding(get: { zoom }, set: { setZoom($0) }), in: -1...4).tint(Ct.buttonFrom)
                    Button("+") { setZoom(zoom + 0.1) }.buttonStyle(SmallButton(primary: false)).disabled(zoom >= 4)
                        .accessibilityLabel("Zoom in")
                }
                .padding(.top, 8)
                Text(zoom <= -0.999 ? "No black bars" : String(format: "%.2f ×", zoom >= 0 ? zoom + 1 : zoom))
                    .font(Ct.font(14, .bold)).foregroundColor(Ct.headingSoft).padding(.top, 2)
            }
            Text("Quality").font(Ct.font(15, .semibold)).foregroundColor(Ct.text).padding(.top, 12).padding(.bottom, 6)
            Flow(spacing: 6) {
                ForEach([(0, "Default"), (1, "High quality"), (2, "HQ + spatial")], id: \.0) { q, label in
                    Button(label) { quality = q; model.settings.videoQuality = q }.buttonStyle(SmallButton(primary: quality == q))
                }
            }
            Text("Smoother motion").font(Ct.font(15, .semibold)).foregroundColor(Ct.text).padding(.top, 12).padding(.bottom, 6)
            Flow(spacing: 6) {
                ForEach([(0, "Off"), (1, "Blend pictures")], id: \.0) { s, label in
                    Button(label) { smooth = s; model.settings.smoothMotion = s }.buttonStyle(SmallButton(primary: smooth == s))
                }
            }
            Text(smooth == 1 ? "Softer motion, almost no delay" : "Every picture as it comes, no delay")
                .font(Ct.font(12)).foregroundColor(Ct.textDim).padding(.top, 6)
        }
    }

    /// The controller: the game gets nothing from it while it is disconnected.
    @ViewBuilder private var controllerMenu: some View {
        menuLabel("Controller")
        Button(session.controllerOff ? "Connect controller" : "Disconnect controller") { session.setControllerOff(!session.controllerOff) }
            .buttonStyle(SmallButton(primary: session.controllerOff))
        Text(session.controllerOff
             ? "Your controller is disconnected: the game gets nothing from it, and nobody sees it. Connect it again to play."
             : "Your controller stops playing and leaves everybody's display, until you connect it again.")
            .font(Ct.font(12)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true).padding(.top, 6)
    }

    private func menuLabel(_ text: String) -> some View {
        Text(text.uppercased()).font(Ct.font(12, .semibold)).foregroundColor(Ct.heading).padding(.top, 14).padding(.bottom, 6)
    }

    /// The zoom in steps of 0.01, from -1 ("No black bars") to 4; kept.
    private func setZoom(_ z: Double) {
        zoom = min(4, max(-1, (z * 100).rounded() / 100))
        model.settings.pictureZoom = zoom
    }

    private func stepStats() {
        stats = (stats + 1) % 3
        model.settings.statsLevel = stats
    }

    /// Leave in the menu: Closing the stream says whether the host's console goes to rest, where our player may.
    private func leave() {
        let action = model.settings.closeAction
        guard playing, session.room?.me?.maySleep == true, action != 0 else { return model.leave() }
        if action == 1 {
            model.leave(rest: true)
        } else {
            menu = false
            leaveAsk = true
        }
    }

    // MARK: - turns and numbers

    private struct TurnWatch: Equatable {
        let room: RoomState?
        let playing: Bool
    }

    /// Says what a new state brings about our turn; waits for the half-minute before it where that is still to come.
    private func watchTurns() async {
        guard playing, let r = session.room else { return }
        while !Task.isCancelled {
            let (say, wait) = turnNotes.update(r, now: ProcessInfo.processInfo.systemUptime)
            if let last = say.last {
                CtSound.turn(last.sound)
                turnNote = last.text
            }
            if wait < 0 { return }
            try? await Task.sleep(nanoseconds: UInt64(max(0.05, wait) * 1_000_000_000))
        }
    }

    /// The compact line, as the desktop's (ct_stats_line): the items chosen in Settings that apply here.
    private func compactLine(_ s: Stats) -> String {
        var v = ct_stats_values(shown_fps: s.shown, arriving_fps: s.fps, rtt_ms: Double(s.rtt), mbps: s.kbps / 1000,
                                loss_percent: s.loss, frames_lost: Int32(clamping: s.lost), frames_dropped: Int32(clamping: s.dropped),
                                decode_ms: s.decodeMs, encode_ms: -1)
        var out = [CChar](repeating: 0, count: 256)
        _ = ct_stats_line(&v, UInt32(truncatingIfNeeded: model.settings.statsItems) & ~AppSettings.statsSkipped, &out, out.count)
        return String(cString: out)
    }

    /// Every number, a line each.
    private func detailed(_ s: Stats) -> String {
        [
            String(format: "%.1f frames a second", s.fps),
            s.shown >= 0 ? String(format: "%.0f shown a second", s.shown) : nil,
            String(format: "%d ms there and back", s.rtt),
            String(format: "%.2f Mbit/s", s.kbps / 1000),
            s.loss >= 0 ? String(format: "%.1f %% lost on the way, before repairs", s.loss) : nil,
            "\(s.lost) frames lost, \(s.recovered) repaired",
            s.decodeMs >= 0 ? String(format: "%.1f ms in the decoder", s.decodeMs) : nil,
            session.room.map { "\($0.width) × \($0.height), \($0.codec == 0 ? "H.264" : "H.265")" },
        ].compactMap { $0 }.joined(separator: "\n")
    }

    private func modeText(_ mode: String?) -> String {
        switch mode {
        case "together": return "Together: everybody controls at once"
        case "turns": return "One at a time"
        case "host": return "Only the host plays: you watch"
        case "each": return "Each on their own controller"
        default: return ""
        }
    }
}

/**
 Leaving where our player may put the host's console to rest (the last one out), as the desktop's
 question: Rest mode, or leave it on; a tap outside keeps playing.
 */
private struct LeaveDialog: View {
    let room: RoomState
    let onRest: () -> Void
    let onLeave: () -> Void
    let onStay: () -> Void

    var body: some View {
        let host = room.hostName
        let alone = !room.players.contains { !$0.host && $0.slot != room.you }
        ZStack {
            Color.black.opacity(0.6).ignoresSafeArea().onTapGesture { onStay() }
            VStack(alignment: .leading, spacing: 0) {
                Text((host.isEmpty ? "Leaving the room" : "Leaving \(host)’s room").uppercased())
                    .font(Ct.font(12, .bold)).foregroundColor(Ct.heading)
                Text(host.isEmpty ? "Put the host’s console into rest mode?" : "Put \(host)’s console into rest mode?")
                    .font(Ct.font(22, .bold)).foregroundColor(Ct.text).fixedSize(horizontal: false, vertical: true).padding(.top, 6)
                Text(alone ? "You’re the last one here. Rest mode ends the session for \(host.isEmpty ? "the host" : host) too."
                     : "That ends the session for everybody in the room. Just leave, and the others play on without you.")
                    .font(Ct.font(14)).foregroundColor(Ct.textSoft).fixedSize(horizontal: false, vertical: true).padding(.top, 8)
                Flow(spacing: 10) {
                    Button("Rest mode", action: onRest).buttonStyle(CtButtonStyle())
                    Button(alone ? "Leave it on" : "Just leave", action: onLeave).buttonStyle(CtButtonStyle(primary: false))
                }
                .padding(.top, 18)
            }
            .padding(22)
            .frame(maxWidth: 420, alignment: .leading)
            .background(RoundedRectangle(cornerRadius: 22).fill(Ct.card))
            .overlay(RoundedRectangle(cornerRadius: 22).stroke(Ct.lineStrong, lineWidth: 1))
            .padding(16)
        }
    }
}

/**
 The notes a player gets about their turn (One at a time), as the page's and the desktop's: "your
 turn" when it comes, and half a minute before it does, once for each turn of somebody else; not
 for the first state after joining.
 */
final class TurnNotes {
    private var heldBefore: Bool?
    private var warnedAfter = -2
    private static let notice: TimeInterval = 30

    /// What to say now (text and sound), and in how many seconds to look again for the half-minute note (-1: not needed).
    func update(_ r: RoomState, now: TimeInterval) -> (say: [(text: String, sound: Int32)], wait: TimeInterval) {
        guard let c = r.control else {
            heldBefore = nil
            return ([], -1)
        }
        var say: [(text: String, sound: Int32)] = []
        let one = r.mode == "turns" && c.policy != "pickup"
        let holds = one && c.holder == r.you
        if holds && heldBefore == false {
            say.append((c.policy == "turns" ? "Your turn: the controller is yours now." : "You have the controller now.", Int32(CT_SOUND_TURN_NOW)))
        }
        heldBefore = holds
        var wait: TimeInterval = -1
        if one && c.policy == "turns" && c.next == r.you && !holds && c.turnMs > 0 && !c.paused && warnedAfter != c.holder {
            let left = Double(c.leftMs) / 1000 - (now - r.receivedAt)
            if left > 0 && left <= Self.notice {
                warnedAfter = c.holder
                say.append(("Your turn in half a minute: get ready.", Int32(CT_SOUND_TURN_SOON)))
            } else if left > 0 {
                wait = left - Self.notice
            }
        }
        return (say, wait)
    }
}
