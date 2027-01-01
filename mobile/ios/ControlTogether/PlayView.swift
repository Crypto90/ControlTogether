// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// In a friend's session: the game fills the screen; joining, waiting to be let in, joining again
// after a drop and the end are said over it. The menu (a tap, the controller's menu buttons, ⌘O)
// follows the desktop's stream menu: the players, the voice chat, the picture, the controller, the
// music, the chat, the touch controls and Leave; the controller moves around it as on the desktop
// (PadFocus, SessionViews.swift), and Leave asks the desktop's stop question where it should.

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

/// The lobby's note as it fits the hands: with a controller in use, its menu buttons (as Android's).
func lobbyNoteFor(padInUse: Bool) -> String {
    padInUse && PlaySettings.menuCombo ? "No game is shared · your controller's menu buttons open the menu" : lobbyNote
}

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
    /// The picture on this screen (kept): how it fills it and the zoom (its quality and smoother motion: Rendering.swift).
    @State private var fit = "fit"
    @State private var zoom = 0.0
    /// Just talk: the lobby, or the plain view.
    @State private var lobbyOn = true
    /// A webcam big, over the game (its slot), until tapped.
    @State private var bigCam: Int?
    /// "Your turn" and the half-minute before it.
    @State private var turnNote: String?
    @State private var turnNotes = TurnNotes()
    /// The game's volume in the dock (Settings keeps it); the custom renderer settings from Placebo…; whose tile's list is open.
    @State private var volume = 100
    @State private var placebo = false
    @State private var menuFor: Int?
    /// What the host let us use as last said (the state's "rights"): a change is said over the game.
    @State private var rightsSeen = GuestRights()
    /// Settings › Chat: Preview links I post.
    @AppStorage("chat_previews") private var previews = true
    @Environment(\.scenePhase) private var scenePhase

    init(session: Session, pads: Pads, asks: PlayAsks) {
        self.session = session
        _pads = ObservedObject(wrappedValue: pads)
        _asks = ObservedObject(wrappedValue: asks)
    }

    private var playstation: Bool { (session.room?.source ?? 0) == 0 }
    private var playing: Bool { session.phase == .playing }
    private var talkOnly: Bool { session.room?.talkOnly == true }
    /// Something of the session's screen is in front of the game (the stop question too, SessionViews.swift).
    private var inFront: Bool { menu || chatOpen || bigCam != nil || model.stopAsk != nil }

    var body: some View {
        ZStack {
            Color.black.ignoresSafeArea()
            // The picture: fitted, zoomed or stretched (GameVideoView; the renderer or the system draws it as
            // Settings › Picture says, Rendering.swift)
            GameVideoView(session: session, fit: fit, zoom: zoom).ignoresSafeArea()
            // The pointer hidden over the game while nothing is open over it (Settings › Mouse pointer, Picture.swift)
            PointerHider(active: session.phase == .playing && !menu && !chatOpen).frame(width: 0, height: 0)
            controllerOnly
            controls
            overlay
            rejoining
            extras
            // Weak connection (PlayNotes.swift)
            if playing && !menu { PlayNotes(session: session) }
            statsCard
            noteCard
            if menu && playing { menuView }
            // The chat at the side, as the desktop's (the whole screen on an iPhone upright)
            if chatOpen && playing { ChatSidePanel(source: session) { chatOpen = false } }
            bigCamCard
        }
        .animation(.easeOut(duration: 0.2), value: chatOpen)
        .statusBarHidden(true)
        .persistentSystemOverlays(.hidden)
        .fullScreenCover(isPresented: $placebo) { RendererSheet() }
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
        // What the host lets us use (a streamer's viewer queue, or its player menu): the webcam off, the chat closed
        .onChange(of: session.room?.rights ?? GuestRights()) { rights in applyRights(rights) }
        .onAppear {
            let s = model.settings
            stats = s.statsLevel
            fit = s.pictureFit
            zoom = s.pictureZoom
            lobbyOn = s.lobby
            volume = s.gameVolume
            // In already (joined from the Join page): what the host lets us use from the start
            applyRights(session.room?.rights ?? GuestRights())
        }
        .onChange(of: inFront) { model.front = $0 }
        // Set elsewhere (the companion on another device): what is kept is read again
        .onReceive(PlaySettings.shared.$version.dropFirst()) { _ in
            stats = model.settings.statsLevel
            fit = model.settings.pictureFit
            volume = model.settings.gameVolume
        }
        // The viewers' chat opened (from the menu's Go live): the menu gives way to it
        .onReceive(LiveStream.shared.$chatPage) { if $0 != nil { menu = false } }
        // The menu open: the controller moves around it, the game gets nothing from it (App.swift)
        .onChange(of: menu || chatOpen) { model.menuFront = $0 }
        // Left from the menu: nothing of this screen stays in front for the next session's display
        .onDisappear {
            model.front = false
            model.menuFront = false
        }
        // What the app asks: the shortcuts, the controller's menu buttons, the lobby's tap, Settings closed. Opened
        // with the controller or the keyboard, its first button is lit for the controller
        .onChange(of: asks.menuToggle) { _ in
            guard playing, model.stopAsk == nil else { return }
            chatOpen = false
            menu.toggle()
            // As the desktop's: Back to game is where the controller and the keyboard start
            if menu { DispatchQueue.main.async { PadFocus.shared.focus("menu.back") } }
        }
        .onChange(of: asks.menuOpen) { _ in if playing { menu = true } }
        .onChange(of: asks.chat) { _ in if playing { menu = false; chatOpen = true } }
        .onChange(of: asks.stats) { _ in stepStats() }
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
        } else if playing && touch && !pads.inUse && !talkOnly && !menu {
            // Not under the menu: the game shows dimmed there, as on the desktop
            TouchControls(playstation: playstation) { model.setTouch($0) }
                .ignoresSafeArea()
            // The desktop's More, for the menu
            CtIconButton(icon: "more", label: "Menu", size: 44) { menu = true }
                .frame(maxHeight: .infinity, alignment: .top).padding(.top, 64)
        } else if playing {
            // A touch after a while without the controller brings the touch controls back, as on Android
            Color.clear.contentShape(Rectangle()).onTapGesture { if talkOnly || !(touch && pads.touched()) { menu.toggle() } }
        }
    }

    @ViewBuilder private var overlay: some View {
        switch session.phase {
        case .connecting, .stillLooking:
            centre {
                ProgressView().tint(Ct.focus).scaleEffect(1.3)
                Text("Joining…").font(Ct.font(17, .bold)).foregroundColor(Ct.text).padding(.top, 16)
                Text(session.phase == .stillLooking ? "Still looking for your host: somebody else answered" : "Looking for your friend's session").font(Ct.font(14)).foregroundColor(Ct.textSoft).multilineTextAlignment(.center)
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
                // What to try comes as steps, a line each: read from the left
                Text(why).font(Ct.font(14)).foregroundColor(Ct.textSoft).lineSpacing(3)
                    .multilineTextAlignment(why.contains("\n") ? .leading : .center).fixedSize(horizontal: false, vertical: true).padding(.top, 6)
                HStack(spacing: 10) {
                    Button("Try again") { model.again() }.buttonStyle(CtButtonStyle())
                    Button("Back") { model.leave() }.buttonStyle(CtButtonStyle(primary: false))
                }.padding(.top, 18)
            }
        case .ended(let reason) where reason == Int32(CT_END_TURN_OVER) && !session.codecChanged:
            // From a streamer's viewer queue: the turn is over, nothing went wrong; never joined again by itself
            centre {
                Text(endText(reason)).font(Ct.font(22, .bold)).foregroundColor(Ct.text).multilineTextAlignment(.center)
                Text("You can get in line again for another turn.").font(Ct.font(14)).foregroundColor(Ct.textSoft)
                    .multilineTextAlignment(.center).padding(.top, 6)
                HStack(spacing: 10) {
                    if model.queueFrom != nil {
                        Button("Get in line again") { model.queueAgain() }.buttonStyle(CtButtonStyle())
                    }
                    Button("Back") { model.leave() }.buttonStyle(CtButtonStyle(primary: model.queueFrom == nil))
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

    /// What the host lets us do changed, as the page's applyRights: the webcam off if it may not be seen, the chat closed
    /// (ChatSource.chatClosed) if we may not write; said over the game.
    private func applyRights(_ rights: GuestRights) {
        guard rights != rightsSeen else { return }
        let before = rightsSeen
        rightsSeen = rights
        var said: String?
        if !rights.camera && session.camera {
            model.camera(false)
            said = "The host has turned your webcam off."
        }
        if rights.chat != before.chat {
            said = rights.chat ? "You can write in the chat again." : "The host has turned the chat off for you."
        }
        if let line = said { note(line) }
    }

    /// A line over the game for a few seconds (where a new message's would be).
    private func note(_ line: String) {
        toast = line
        DispatchQueue.main.asyncAfter(deadline: .now() + 5) { if toast == line { toast = nil } }
    }

    private func endText(_ reason: Int32) -> String {
        if session.codecChanged { return "The host changed its video settings. Please join again." }
        switch reason {
        case Int32(CT_END_REMOVED): return "The host took you out of the session"
        case Int32(CT_END_LOST): return "The connection was lost"
        case Int32(CT_END_HOST_RECONNECTING): return "The host is getting the console back"
        case Int32(CT_END_TURN_OVER): return "Your turn is over. Thanks for playing!"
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

    /**
     A friend's session's menu, as the desktop's stream menu for a guest (StreamMenu.swift): Playing at…,
     Go live, Back to game and Leave along the top; the room at the side (Picture and sound, Control the
     computer, whose turn, the players, one's own microphone, voices and webcam, the chat); sound, picture,
     quality, the controller and the overlays in the dock.
     */
    private var menuView: some View {
        let host = (session.room?.hostName ?? "").isEmpty ? "the host" : session.room!.hostName
        let s = session.stats
        return StreamMenu(
            connection: ConnectionInfo(text: session.rejoin.isEmpty ? "Playing at \(host)" : "Reconnecting to \(host)…", waiting: !session.rejoin.isEmpty,
                                       mbps: s.map { $0.kbps / 1000 }, loss: s.flatMap { $0.loss >= 0 ? $0.loss : nil }, dropped: max(0, s?.dropped ?? 0)),
            exitText: "Leave", cap: menuCap(padInUse: pads.inUse),
            onClose: { menu = false },
            // General › Closing the stream: the stop question where the host lets us decide (App.swift)
            onExit: { model.askLeave() },
            exits: {
                GoLivePill()
                ClipPill { menu = false }
            },
            below: { LivePanel() },
            panel: { guestPanel },
            dock: { guestDock })
    }

    /// The room at the side, for a guest (PlayTogetherBar.qml's order).
    @ViewBuilder private var guestPanel: some View {
        if let r = session.room {
            PanelHeader(title: "Play Together",
                        line: [r.hostName.isEmpty ? nil : "Hosted by \(r.hostName)", r.players.count == 1 ? "1 player" : "\(r.players.count) players"]
                            .compactMap { $0 }.joined(separator: " · "))
            if !talkOnly {
                PanelSwitch(title: "Picture and sound",
                            text: session.pictureAndSound ? "The game here too, as the host sends it" : "Controller only: your controller plays along, rumble too",
                            on: session.pictureAndSound, id: "play.pictureandsound") { session.setPictureAndSound($0) }
            }
            // Whether the host has shown that it made the invite (docs/host-proof.md)
            if !r.hostCheck.isEmpty {
                Text(r.hostCheck).font(Ct.font(12)).foregroundColor(Ct.textSoft).fixedSize(horizontal: false, vertical: true).padding(.horizontal, 4)
            }
            if r.desktop {
                PanelSwitch(title: "Control the computer",
                            text: desktop ? "Your pointer and keys go to the host's computer. Its button at the top brings the menu."
                                : "The host lets you use their computer: your pointer and keys go there",
                            on: desktop, id: "play.desktop") { on in
                    desktop = on
                    if on { menu = false }
                }
            }
            GuestWhoPlays(room: r, session: session)
            // The host lets us run its viewer queue for our stream: its row and its screen, as the host's (ViewerQueue.swift)
            GuestQueueRow(session: session)
            // The players, each a tile; one with a voice can be muted for us
            PanelLabel(text: r.players.count > 1 ? "Players · choose one for more" : "Players").padding(.top, 4)
            PlayerGrid(tiles: guestTiles(r), pictures: session.blobs, open: menuFor) { t -> ((CGRect) -> Void)? in
                if t.you || !t.voice { return nil }
                return { frame in openPlayer(t, frame) }
            }
            // One's own microphone, voices and webcam
            HStack(spacing: 6) {
                if !session.voice {
                    OwnSwitch(icon: "headphones", text: "Join voice chat", id: "play.voice") { session.setVoice(true); model.talk(true) }
                } else {
                    let micOn = session.talking && !session.muted
                    OwnSwitch(icon: micOn ? "mic" : "mic-off", text: micOn ? "Mic on" : "Mic muted", tone: micOn ? .plain : .bad, id: "play.mic") {
                        if !session.talking { session.mute(false); model.talk(true) } else { session.mute(!session.muted) }
                    }
                    OwnSwitch(icon: session.voicesHeard ? "headphones" : "speaker-off", text: session.voicesHeard ? "Voices on" : "Voices off",
                              tone: session.voicesHeard ? .plain : .bad, id: "play.voices") { session.setVoicesHeard(!session.voicesHeard) }
                }
                if Webcam.available {
                    if r.rights.camera {
                        OwnSwitch(icon: "camera", text: session.camera ? "Webcam on" : "Webcam off", tone: session.camera ? .good : .plain, id: "play.webcam") {
                            model.camera(!session.camera)
                        }
                    } else {
                        // The host does not pass it on: off, and says who turned it off
                        OwnSwitch(icon: "camera", text: "Off by the host", tone: .dim, id: "play.webcam") { note("The host has turned your webcam off.") }
                    }
                }
                if session.voice {
                    OwnSwitch(icon: "leave", text: "Leave voice", tone: .dim, id: "play.leavevoice") { model.talk(false); session.setVoice(false) }
                }
            }
            // Voice & webcam in Settings, as the desktop's; Friends; the room's music for us
            let hostMusic = (r.players.first(where: { $0.host }).map { $0.media & 64 != 0 } ?? false) || (session.music?.kind ?? 0) != 0
            Flow(spacing: 8) {
                // Emotes: the picker on the game picture (an emote at your name and over everybody's picture)
                PanelPill(text: "React", icon: "heart", id: "play.react") { menu = false; model.react() }
                PanelPill(text: "Voice & webcam…", icon: "sliders", id: "play.voicesettings") { menu = false; model.openSettings(at: "voice") }
                PanelPill(text: "Friends", icon: "people", id: "play.friends") { menu = false; model.openFriends() }
                if hostMusic {
                    PanelPill(text: session.musicOn ? "Music on" : "Music off", icon: session.musicOn ? "music" : "speaker-off", id: "play.music") {
                        let on = !session.musicOn
                        session.setMusicOn(on)
                        model.settings.musicMuted = !on
                    }
                }
            }
            MusicCard(session: session)
            InlineChat(lines: session.chat, deleted: session.marks.deleted, pending: session.pending,
                       names: r.players.filter { $0.slot != r.you }.map(\.name), closed: session.chatClosed,
                       onOpenBig: { menu = false; chatOpen = true }) { text in
                session.say(text, previews: previews)
            }
        }
    }

    /// The tiles of everybody here, as a guest sees them.
    private func guestTiles(_ r: RoomState) -> [TileInfo] {
        r.players.map { p in
            let you = p.slot == r.you
            return TileInfo(player: p, you: you,
                            cam: you ? (session.camera ? session.ownCam : nil) : (p.media & 4 != 0 ? session.cams[p.slot] : nil),
                            mirror: you && model.settings.camFacing != "back",
                            talking: session.speaking.contains(p.slot) && !session.mutedForMe.contains(p.slot),
                            plays: p.host || (p.canControl && r.mode != "host"),
                            voice: p.media & 1 != 0,
                            muted: p.silenced || (p.media & 1 != 0 && p.media & 2 != 0),
                            mutedHere: !you && session.mutedForMe.contains(p.slot),
                            keyMouse: p.keyMouse)
        }
    }

    /// A player with a voice: muted just for us, or heard again.
    private func openPlayer(_ t: TileInfo, _ frame: CGRect) {
        let slot = t.player.slot
        let name = t.player.name.isEmpty ? "Player \(slot + 1)" : t.player.name
        let muted = t.mutedHere
        let s = session
        menuFor = slot
        SmPopups.shared.show(from: frame, returnTo: "tile.\(slot)", onClose: { menuFor = nil }) {
            SmEntry(text: muted ? "Hear \(name) again" : "Mute \(name) for me", icon: muted ? "headphones" : "speaker-off", id: "player.mutehere") {
                s.muteForMe(slot, !muted)
            }
        }
    }

    /// Sound, picture, quality, the controller, the overlays, as the desktop's dock for a guest.
    @ViewBuilder private var guestDock: some View {
        if !talkOnly {
            VolumeGroup(volume: volume) { v in
                volume = v
                model.settings.gameVolume = v
                model.applyVolumes()
            }
            DockLine()
            if session.pictureAndSound {
                PictureGroup(fit: fit, zoom: zoom, setFit: { fit = $0; model.settings.pictureFit = $0 }, setZoom: setZoom)
                // Which picture the host sends: Auto, its console's own, or a smaller one it makes
                if let pic = session.room?.picture {
                    SmSegmented(labels: ["Auto", pic.originalHeight > 0 ? "Original \(pic.originalHeight)p" : "Original",
                                         pic.smallerHeight > 0 ? "Smaller \(pic.smallerHeight)p" : "Smaller"],
                                selected: pic.choice, height: 36, fill: false, id: "dock.picture") { session.setPicture($0) }
                }
                DockLine()
                QualityGroup { menu = false; placebo = true }
            }
        }
        ControllerMenu(settings: model.settings, onControllers: { menu = false; model.openSettings(at: "controllers") },
                       onKeys: { menu = false; model.openKeys() }, onCompanion: { menu = false; model.openSettings(at: "companion") })
        if model.hud != nil {
            OverlaysMenu(onArrange: { menu = false; model.hud?.arrange() }, onOptions: { menu = false; model.hud?.options() },
                         onSources: { menu = false; LiveStream.shared.openSettings("sources") })
        }
        LiveDockMenus()
        if talkOnly {
            DockButton(icon: "people", text: lobbyOn ? "Lobby" : "Plain view", checked: lobbyOn, id: "dock.lobby") {
                lobbyOn.toggle()
                model.settings.lobby = lobbyOn
                model.hud?.lobby(lobbyOn, note: lobbyNoteFor(padInUse: pads.inUse))
            }
        }
        DockLine()
        if !talkOnly {
            DockButton(icon: "gamepad", text: session.controllerOff ? "Connect controller" : "Disconnect controller",
                       tip: session.controllerOff ? "Your controller is disconnected: the game gets nothing from it, and nobody sees it. Connect it again to play."
                           : "Your controller stops playing and leaves everybody's display, until you connect it again.",
                       checked: session.controllerOff, id: "dock.controlleroff") { session.setControllerOff(!session.controllerOff) }
        }
        if !talkOnly, let aims = model.mouseAimsShown {
            DockButton(icon: "keyboard", text: "Mouse aims",
                       tip: aims ? "While you play, the mouse is caught and aims. This menu lets it go."
                           : "Aim with the mouse and walk with the keys, as in a game on a computer",
                       checked: aims, id: "dock.aims") { model.setMouseAims(!aims) }
        }
        // A game computer whose host lets friends switch it: Desktop Mode and back
        if let r = session.room, r.gcModeForGuests != 0 {
            DockButton(icon: r.gcModeForGuests == 1 ? "monitor" : "gamepad", text: r.gcModeForGuests == 1 ? "Desktop Mode" : "Game Mode", id: "dock.gcmode") {
                session.switchMode(r.gcModeForGuests == 1 ? 2 : 1)
                menu = false
            }
        }
        if !talkOnly {
            DockButton(icon: nil, text: touch ? "Hide touch" : "Touch controls", checked: touch, id: "dock.touch") { touch.toggle() }
        }
        if session.pictureAndSound && !talkOnly { StatsButton(level: stats) { stepStats() } }
        DockButton(icon: "sliders", tip: "Settings", id: "dock.settings") { menu = false; model.settingsOpen = true }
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

/// One at a time, for a guest: whose turn, the clock, what comes next; ending one's turn and handing it on (WhoPlays.qml).
private struct GuestWhoPlays: View {
    let room: RoomState
    @ObservedObject var session: Session
    @State private var left = 0
    private let tick = Timer.publish(every: 1, on: .main, in: .common).autoconnect()

    private func nameOf(_ slot: Int) -> String {
        if slot == room.you { return "You" }
        let n = room.players.first { $0.slot == slot }?.name ?? ""
        return n.isEmpty ? "Player \(slot + 1)" : n
    }

    var body: some View {
        if let c = room.control, room.mode == "turns", c.policy != "pickup", c.holder >= 0 {
            let youHold = c.holder == room.you
            VStack(alignment: .leading, spacing: 8) {
                PanelLabel(text: "Who plays").padding(.top, 4)
                VStack(alignment: .leading, spacing: 4) {
                    HStack {
                        Text(c.policy == "turns" ? (youHold ? "Your turn" : "\(nameOf(c.holder))'s turn") : (youHold ? "You play" : "\(nameOf(c.holder)) plays"))
                            .font(Ct.font(17, .heavy)).foregroundColor(Ct.text).lineLimit(1)
                        Spacer(minLength: 8)
                        if c.policy == "turns" && c.turnMs > 0 {
                            Text(String(format: "%d:%02d", left / 60000, left / 1000 % 60)).font(.system(size: 20, weight: .heavy, design: .monospaced))
                                .foregroundColor(c.paused ? Ct.wait : left <= 30000 ? Ct.bad : Ct.focus)
                        }
                    }
                    Text(line(c, youHold)).font(Ct.font(12)).foregroundColor(Ct.textSoft)
                    if youHold {
                        Flow(spacing: 6) {
                            if c.mayPass {
                                ForEach(Array(room.players.filter { $0.slot != room.you && ($0.canControl || $0.host) }.prefix(4))) { p in
                                    PanelPill(text: p.name.isEmpty ? "Player \(p.slot + 1)" : p.name, icon: "forward", id: "play.pass.\(p.slot)") {
                                        session.passControl(p.slot)
                                    }
                                }
                            }
                            if c.policy == "turns" { PanelPill(text: "End my turn", icon: "skip", id: "play.endturn") { session.endTurn() } }
                        }
                        .padding(.top, 6)
                    }
                }
                .padding(14)
                .background(RoundedRectangle(cornerRadius: 14).fill(Ct.buttonFrom.opacity(0.10)))
                .overlay(RoundedRectangle(cornerRadius: 14).stroke(Ct.buttonFrom.opacity(0.45), lineWidth: 1))
            }
            .onAppear { left = c.leftMs }
            .onChange(of: c.leftMs) { left = $0 }
            .onReceive(tick) { _ in if !c.paused && left > 0 { left = max(0, left - 1000) } }
        }
    }

    private func line(_ c: Control, _ youHold: Bool) -> String {
        if c.policy == "turns" {
            if c.paused { return "Paused: the clock stands still." }
            if c.next == room.you { return c.turnMs > 0 && left <= 30000 ? "You are next: get ready!" : "You are next." }
            if c.next >= 0 { return "Next: \(nameOf(c.next))" }
        }
        return youHold && c.mayPass ? "Hand the controller to:" : "The host decides who plays."
    }
}
