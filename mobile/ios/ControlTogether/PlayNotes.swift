// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Over the game picture, as the desktop's stream view: "Weak connection" while the connection is weak
// by the rule of every app and the page (the core's "weak", coplay/weaknote.h: over the last ten
// seconds more lost than Settings › Weak connection's share, and frames lost for it).

import SwiftUI

struct PlayNotes: View {
    @ObservedObject var session: Session

    var body: some View {
        ZStack {
            if session.stats?.weak == true {
                WeakNote()
                    .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .top)
                    .padding(.top, 58)
            }
            // Controller only: the session screen says it (PlayView), as long as Picture and sound is off
        }
        .allowsHitTesting(false)
    }
}

/// "Weak connection", as the desktop's note (StreamView.qml): a dark pill with an amber line, the Wi-Fi icon.
struct WeakNote: View {
    var body: some View {
        HStack(spacing: 8) {
            CtIcon(name: "wifi", color: Ct.wait).frame(width: 16, height: 16)
            Text("Weak connection").font(Ct.font(14, .bold)).foregroundColor(Color(hex: 0xFDE4A8))
        }
        .padding(.horizontal, 16).frame(height: 40)
        .background(Capsule().fill(Color(red: 14 / 255, green: 11 / 255, blue: 30 / 255).opacity(0.88)))
        .overlay(Capsule().stroke(Color(red: 245 / 255, green: 185 / 255, blue: 66 / 255).opacity(0.55), lineWidth: 1))
    }
}
