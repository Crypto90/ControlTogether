// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// In a friend's session: the game fills the screen; joining, waiting to be let in and the end are
// said over it. The menu has the players, the chat, the touch controls and Leave.

import CTCore
import SwiftUI

struct PlayView: View {
    @EnvironmentObject var model: AppModel
    @ObservedObject var session: Session
    @ObservedObject private var pads: Pads
    @State private var menu = false
    @State private var chatOpen = false
    /// Remote desktop: the finger is the host computer's pointer (where the host lets us).
    @State private var desktop = false
    /// The statistics: 0 off, 1 one line of what Settings chose, 2 every number (as the desktop's stats button steps; kept).
    @State private var stats = 0
    @State private var touch = true
    @State private var toast: String?
    @State private var lastSeen = 0
    @Environment(\.scenePhase) private var scenePhase

    init(session: Session, pads: Pads) {
        self.session = session
        _pads = ObservedObject(wrappedValue: pads)
    }

    private var playstation: Bool { (session.room?.source ?? 0) == 0 }

    var body: some View {
        ZStack {
            Color.black.ignoresSafeArea()
            VideoView(video: session.video).ignoresSafeArea()
            // The pointer hidden over the game while nothing is open over it (Settings › Mouse pointer, Picture.swift)
            PointerHider(active: session.phase == .playing && !menu && !chatOpen).frame(width: 0, height: 0)

            if desktop && session.phase == .playing && session.room?.desktop == true {
                let r = session.room.map { $0.width > 0 && $0.height > 0 ? CGFloat($0.width) / CGFloat($0.height) : 16 / 9 } ?? 16 / 9
                DesktopLayer(ratio: r, send: { b, x, y, w, k in session.keyMouse(buttons: b, moveX: 0, moveY: 0, wheelY: w, keys: k, absolute: true, x: x, y: y) },
                             done: { desktop = false })
            } else if session.phase == .playing && touch && !pads.inUse {
                TouchControls(playstation: playstation) { model.setTouch($0) }
                    .ignoresSafeArea()
                Button { menu = true } label: {
                    Image(systemName: "line.3.horizontal").font(.system(size: 18, weight: .semibold)).foregroundColor(.white)
                        .frame(width: 44, height: 44).background(Circle().fill(Color.white.opacity(0.12)))
                }
                .frame(maxHeight: .infinity, alignment: .top).padding(.top, 64)
            } else if session.phase == .playing {
                // A touch after a while without the controller brings the touch controls back, as on Android
                Color.clear.contentShape(Rectangle()).onTapGesture { if !(touch && pads.touched()) { menu.toggle() } }
            }

            overlay

            if session.phase == .playing, let room = session.room {
                TurnBanner(room: room).frame(maxHeight: .infinity, alignment: .top).padding(.top, 14)
                WebcamTiles(session: session).frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .topTrailing)
                    .padding(.top, 12).padding(.trailing, 12)
                // Weak connection, controller only (PlayNotes.swift)
                PlayNotes(session: session)
            }

            if stats > 0, let s = session.stats, !(stats == 1 && compactLine(s).isEmpty) {
                Text(stats == 1
                     ? compactLine(s)
                     : String(format: "%.1f frames a second\n%d ms there and back\n%.2f Mbit/s\n%d frames lost, %d repaired\n", s.fps, s.rtt, s.kbps / 1000, s.lost, s.recovered)
                        + (session.room.map { "\($0.width) × \($0.height), \($0.codec == 0 ? "H.264" : "H.265")" } ?? ""))
                    .font(.system(size: 12, weight: .medium)).foregroundColor(.white)
                    .padding(.horizontal, 8).padding(.vertical, 4)
                    .background(RoundedRectangle(cornerRadius: 8).fill(Color.black.opacity(0.55)))
                    .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .topLeading).padding(12)
            }
            if let toast {
                Text(toast).font(Ct.font(14)).foregroundColor(Ct.text).lineLimit(2)
                    .padding(.horizontal, 14).padding(.vertical, 8)
                    .background(RoundedRectangle(cornerRadius: 12).fill(Ct.popup))
                    .overlay(RoundedRectangle(cornerRadius: 12).stroke(Ct.lineStrong, lineWidth: 1))
                    .frame(maxHeight: .infinity, alignment: .top).padding(.top, 14)
            }
            if menu && session.phase == .playing { menuCard }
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
        .onAppear { stats = model.settings.statsLevel }
        .onChange(of: menu) { on in model.front = on || chatOpen }
        .onChange(of: chatOpen) { on in model.front = on || menu }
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
                if reason == Int32(CT_END_LOST) || reason == Int32(CT_END_HOST_RECONNECTING) {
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
            if session.room?.asleep == true {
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

    private func endText(_ reason: Int32) -> String {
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

    private var menuCard: some View {
        ZStack {
            Color.black.opacity(0.55).ignoresSafeArea().onTapGesture { menu = false }
            ScrollView {
            VStack(alignment: .leading, spacing: 0) {
                Text(session.room.map { "\($0.hostName)'s session" } ?? "Session").font(Ct.font(22, .bold)).foregroundColor(Ct.text)
                Text(modeText(session.room?.mode)).font(Ct.font(14)).foregroundColor(Ct.textSoft).padding(.top, 2).padding(.bottom, 12)
                ForEach(session.room?.players ?? []) { p in
                    PlayerRow(player: p, you: p.slot == session.room?.you, session: session)
                }
                if let room = session.room { RoomActions(room: room, session: session) }
                // Quality and smoother motion, as the desktop's stream menu (SettingsRendering.swift)
                StreamPictureMenu()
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
                    Button(touch ? "Hide touch" : "Touch controls") { touch.toggle() }.buttonStyle(CtButtonStyle(primary: false))
                    Button(stats == 0 ? "Stats" : stats == 1 ? "Every number" : "Hide stats") {
                        stats = (stats + 1) % 3
                        model.settings.statsLevel = stats
                    }
                    .buttonStyle(CtButtonStyle(primary: false))
                }.padding(.top, 14)
                Flow(spacing: 8) {
                    Button(session.talking ? "Stop talking" : "Talk") { session.talk(!session.talking) }
                        .buttonStyle(CtButtonStyle(primary: !session.talking))
                    if session.talking {
                        Button(session.muted ? "Unmute" : "Mute") { session.mute(!session.muted) }.buttonStyle(CtButtonStyle(primary: false))
                    }
                    if Webcam.available {
                        Button(session.camera ? "Camera off" : "Camera") { model.camera(!session.camera) }.buttonStyle(CtButtonStyle(primary: false))
                    }
                }.padding(.top, 10)
                Flow(spacing: 8) {
                    Button("Back to the game") { menu = false }.buttonStyle(CtButtonStyle(primary: false))
                    Button("Settings") { menu = false; model.settingsOpen = true }.buttonStyle(CtButtonStyle(primary: false))
                    Button("Leave") { model.leave() }.buttonStyle(CtButtonStyle(primary: false))
                }.padding(.top, 10)
            }
            .padding(20)
            .frame(maxWidth: 440)
            .background(RoundedRectangle(cornerRadius: 22).fill(Ct.card))
            .overlay(RoundedRectangle(cornerRadius: 22).stroke(Ct.lineStrong, lineWidth: 1))
            .padding(20)
            .frame(maxWidth: .infinity)
            }
        }
    }

    /// The compact line, as the desktop's (ct_stats_line): the items chosen in Settings that apply here.
    private func compactLine(_ s: Stats) -> String {
        var v = ct_stats_values(shown_fps: s.shown, arriving_fps: s.fps, rtt_ms: Double(s.rtt), mbps: s.kbps / 1000,
                                loss_percent: s.loss, frames_lost: Int32(clamping: s.lost), frames_dropped: Int32(clamping: s.dropped),
                                decode_ms: -1, encode_ms: -1)
        var out = [CChar](repeating: 0, count: 256)
        _ = ct_stats_line(&v, UInt32(truncatingIfNeeded: model.settings.statsItems) & ~AppSettings.statsSkipped, &out, out.count)
        return String(cString: out)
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
