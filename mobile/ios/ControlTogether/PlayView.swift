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
    @State private var stats = false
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

            if session.phase == .playing && touch && !pads.connected {
                TouchControls(playstation: playstation) { model.setTouch($0) }
                    .ignoresSafeArea()
                Button { menu = true } label: {
                    Image(systemName: "line.3.horizontal").font(.system(size: 18, weight: .semibold)).foregroundColor(.white)
                        .frame(width: 44, height: 44).background(Circle().fill(Color.white.opacity(0.12)))
                }
                .frame(maxHeight: .infinity, alignment: .top).padding(.top, 64)
            } else if session.phase == .playing {
                Color.clear.contentShape(Rectangle()).onTapGesture { menu.toggle() }
            }

            overlay

            if stats, let s = session.stats {
                Text(String(format: "%.0f fps · %d ms · %.1f Mbps", s.fps, s.rtt, s.kbps / 1000) + (s.lost > 0 ? " · \(s.lost) lost" : ""))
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
            } else if !newest.own && !newest.history && newest.seq > lastSeen {
                toast = "\(newest.name): \(newest.text)"
                DispatchQueue.main.asyncAfter(deadline: .now() + 5) { toast = nil }
            }
        }
        .onChange(of: scenePhase) { phase in
            if phase == .active { session.video.restart() }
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
            VStack(alignment: .leading, spacing: 0) {
                Text(session.room.map { "\($0.hostName)'s session" } ?? "Session").font(Ct.font(22, .bold)).foregroundColor(Ct.text)
                Text(modeText(session.room?.mode)).font(Ct.font(14)).foregroundColor(Ct.textSoft).padding(.top, 2).padding(.bottom, 12)
                ForEach(session.room?.players ?? []) { p in
                    PlayerRow(player: p, you: p.slot == session.room?.you)
                }
                HStack(spacing: 8) {
                    Button("Chat") { chatOpen = true; menu = false }.buttonStyle(CtButtonStyle())
                    Button(touch ? "Hide touch" : "Touch controls") { touch.toggle() }.buttonStyle(CtButtonStyle(primary: false))
                    Button(stats ? "Hide stats" : "Stats") { stats.toggle() }.buttonStyle(CtButtonStyle(primary: false))
                }.padding(.top, 14)
                HStack(spacing: 8) {
                    Button(session.talking ? "Stop talking" : "Talk") { session.talk(!session.talking) }
                        .buttonStyle(CtButtonStyle(primary: !session.talking))
                    if session.talking {
                        Button(session.muted ? "Unmute" : "Mute") { session.mute(!session.muted) }.buttonStyle(CtButtonStyle(primary: false))
                    }
                }.padding(.top, 10)
                HStack(spacing: 8) {
                    Button("Back to the game") { menu = false }.buttonStyle(CtButtonStyle(primary: false))
                    Button("Leave") { model.leave() }.buttonStyle(CtButtonStyle(primary: false))
                }.padding(.top, 10)
            }
            .padding(20)
            .frame(maxWidth: 440)
            .background(RoundedRectangle(cornerRadius: 22).fill(Ct.card))
            .overlay(RoundedRectangle(cornerRadius: 22).stroke(Ct.lineStrong, lineWidth: 1))
            .padding(20)
        }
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

private struct PlayerRow: View {
    let player: Player
    let you: Bool

    var body: some View {
        HStack(spacing: 10) {
            Text(String(player.name.prefix(1)).uppercased()).font(Ct.font(14, .bold)).foregroundColor(.white)
                .frame(width: 34, height: 34).background(Circle().fill(player.host ? Ct.buttonFrom : Ct.raised))
            VStack(alignment: .leading, spacing: 1) {
                Text(player.name + (you ? " (you)" : "")).font(Ct.font(14, .semibold)).foregroundColor(Ct.text).lineLimit(1)
                Text(detail).font(Ct.font(12)).foregroundColor(Ct.textDim)
            }
            Spacer()
            if player.supporter { Text("♥").foregroundColor(Ct.brandTo) }
        }
        .padding(.vertical, 5)
    }

    private var detail: String {
        var parts: [String] = []
        if player.host { parts.append("Host") }
        if player.inControl { parts.append("Playing") } else if !player.host && !player.canControl { parts.append("Watching") }
        switch Int(player.controller) {
        case Int(CT_CONTROLLER_DUALSENSE): parts.append("DualSense")
        case Int(CT_CONTROLLER_DUALSHOCK4): parts.append("DualShock 4")
        case Int(CT_CONTROLLER_XBOX): parts.append("Xbox controller")
        case Int(CT_CONTROLLER_OTHER): parts.append("Controller")
        default: break
        }
        if player.web { parts.append("Browser") }
        return parts.joined(separator: " · ")
    }
}

struct ChatView: View {
    @ObservedObject var session: Session
    @State private var text = ""

    var body: some View {
        VStack(spacing: 0) {
            Text("Chat").font(Ct.font(17, .bold)).foregroundColor(Ct.text).frame(maxWidth: .infinity, alignment: .leading).padding(16)
            ScrollViewReader { reader in
                ScrollView {
                    LazyVStack(spacing: 8) {
                        ForEach(session.chat) { m in
                            let mine = m.own || m.slot == session.room?.you
                            VStack(alignment: mine ? .trailing : .leading, spacing: 2) {
                                if !mine { Text(m.name).font(Ct.font(12, .semibold)).foregroundColor(Ct.headingSoft) }
                                Text(m.text).font(Ct.font(16)).foregroundColor(Ct.text)
                                    .padding(.horizontal, 12).padding(.vertical, 7)
                                    .background(RoundedRectangle(cornerRadius: 14).fill(mine ? Ct.buttonFrom.opacity(0.55) : Ct.raised))
                            }
                            .frame(maxWidth: .infinity, alignment: mine ? .trailing : .leading)
                            .id(m.id)
                        }
                    }
                    .padding(.horizontal, 16)
                }
                .onChange(of: session.chat.count) { _ in
                    if let last = session.chat.last { withAnimation { reader.scrollTo(last.id, anchor: .bottom) } }
                }
            }
            HStack(spacing: 8) {
                TextField("", text: $text, prompt: Text("Write something").foregroundColor(Ct.textDim))
                    .font(Ct.font(15)).foregroundColor(Ct.text)
                    .submitLabel(.send).onSubmit(send)
                    .padding(12)
                    .background(RoundedRectangle(cornerRadius: 12).fill(Ct.field))
                    .overlay(RoundedRectangle(cornerRadius: 12).stroke(Ct.lineStrong, lineWidth: 1))
                Button("Send", action: send).buttonStyle(CtButtonStyle()).disabled(text.trimmingCharacters(in: .whitespaces).isEmpty)
            }
            .padding(16)
        }
        .background(Ct.card.ignoresSafeArea())
    }

    private func send() {
        session.send(text)
        text = ""
    }
}
