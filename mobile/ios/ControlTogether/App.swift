// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// ControlTogether for iPhone and iPad: join a friend's session (their link, room code, or a public
// room) and play with them, with a controller or on the glass.

import CTCore
import SwiftUI
import UIKit

@main
struct ControlTogetherApp: App {
    @StateObject private var model = AppModel()

    var body: some Scene {
        WindowGroup {
            RootView()
                .environmentObject(model)
                .preferredColorScheme(.dark)
                .onOpenURL { url in model.open(url.absoluteString) }
        }
    }
}

final class AppModel: ObservableObject {
    @Published var session: Session?
    @Published var link = ""
    @Published var name: String {
        didSet { UserDefaults.standard.set(name, forKey: "name") }
    }
    let pads = Pads()
    private var touch = PadState()
    private var sentKind: Int32 = -1
    private(set) var lastInvite = ""

    /// Random and the same for this installation: the host gives us our place back after a drop.
    let playerId: UInt64 = {
        let stored = UInt64(UserDefaults.standard.string(forKey: "player_id") ?? "") ?? 0
        if stored != 0 { return stored }
        let made = UInt64.random(in: 1...UInt64.max)
        UserDefaults.standard.set(String(made), forKey: "player_id")
        return made
    }()

    init() {
        name = UserDefaults.standard.string(forKey: "name") ?? UIDevice.current.name
        pads.onChange = { [weak self] _ in self?.sendPad() }
    }

    func open(_ text: String) {
        guard Rooms.isInvite(text) else { return }
        if session == nil { join(text) } else { link = text }
    }

    func join(_ invite: String) {
        session?.close()
        lastInvite = invite
        link = ""
        touch = PadState()
        sentKind = -1
        let s = Session(invite: invite, name: name.isEmpty ? "Player" : name, playerId: playerId, controller: pads.kind)
        session = s
        s.begin()
        UIApplication.shared.isIdleTimerDisabled = true
    }

    func leave() {
        session?.close()
        session = nil
        UIApplication.shared.isIdleTimerDisabled = false
    }

    func again() {
        let invite = lastInvite
        leave()
        join(invite)
    }

    func setTouch(_ p: PadState) {
        touch = p
        sendPad()
    }

    private func sendPad() {
        guard let s = session else { return }
        if pads.kind != sentKind {
            sentKind = pads.kind
            s.setController(pads.kind)
        }
        s.setPad(pads.state.merged(touch))
    }
}

struct RootView: View {
    @EnvironmentObject var model: AppModel

    var body: some View {
        if let session = model.session {
            PlayView(session: session, pads: model.pads)
        } else {
            HomeView()
        }
    }
}
