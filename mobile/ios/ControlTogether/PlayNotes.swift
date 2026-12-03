// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Over the game picture, as the desktop's stream view: "Weak connection" while more of the packets
// are lost than Settings › Weak connection allows, and what "With my controller only" means.

import SwiftUI

struct PlayNotes: View {
    @ObservedObject var session: Session
    private let limit = Double(AppOptions.weakWifi)

    var body: some View {
        ZStack {
            if let s = session.stats, s.loss >= 0, s.loss > limit {
                HStack(spacing: 8) {
                    Circle().fill(Ct.wait).frame(width: 8, height: 8)
                    Text("Weak connection").font(Ct.font(14, .bold)).foregroundColor(Color(hex: 0xFDE4A8))
                }
                .padding(.horizontal, 14).padding(.vertical, 6)
                .background(Capsule().fill(Ct.wait.opacity(0.18)))
                .overlay(Capsule().stroke(Ct.wait.opacity(0.5), lineWidth: 1))
                .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .top)
                .padding(.top, 58)
            }
            // Controller only: the session screen says it (PlayView), as long as Picture and sound is off
        }
        .allowsHitTesting(false)
    }
}
