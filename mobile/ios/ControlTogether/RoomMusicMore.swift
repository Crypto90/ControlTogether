// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The host's Spotify Jam, as the desktop's music card: a friend listens along in Spotify on their
// own account (Join the Jam); the host shares it (Share your Spotify Jam…). Only Spotify's own
// addresses are opened from a room. And why another app's sound cannot be the room's music here.

import CTCore
import SwiftUI

struct JamRowView: View {
    let jam: String
    var mine = false
    var change: () -> Void = {}

    var body: some View {
        if !jam.isEmpty, ct_jam_check(jam) != 0, let url = URL(string: jam) {
            HStack(spacing: 10) {
                ZStack {
                    Circle().fill(Color(hex: 0x1ED760))
                    Text("♪").font(Ct.font(15, .bold)).foregroundColor(Ct.ground)
                }
                .frame(width: 30, height: 30)
                VStack(alignment: .leading, spacing: 1) {
                    Text(mine ? "Your Spotify Jam" : "Spotify Jam").font(Ct.font(13, .heavy)).foregroundColor(Ct.text)
                    Text(mine ? "Your friends can join it from here" : "Listen along in Spotify, on your own account")
                        .font(Ct.font(11)).foregroundColor(Ct.textSoft).lineLimit(1)
                }
                Spacer(minLength: 8)
                if mine {
                    Button("Change", action: change).buttonStyle(SmallButton(primary: false))
                } else {
                    Link("Join the Jam", destination: url).buttonStyle(SmallButton(primary: true))
                }
            }
            .padding(.top, 8)
        }
    }
}

/// Hosting one's console or game computer: Share your Spotify Jam…, and the Jam as friends see it.
struct HostJamView: View {
    @ObservedObject var host: HostShare
    @State private var open = false
    @State private var text = ""
    @State private var problem = ""

    var body: some View {
        VStack(alignment: .leading, spacing: 6) {
            if host.jam.isEmpty {
                Button("Share your Spotify Jam…") { text = ""; problem = ""; open = true }.buttonStyle(SmallButton(primary: false))
                Text("Friends listen along in Spotify, from a button in the room").font(Ct.font(12)).foregroundColor(Ct.textDim)
            } else {
                JamRowView(jam: host.jam, mine: true) { text = host.jam; problem = ""; open = true }
            }
            // The desktop shares a program's sound as the room's music; iOS lets that be heard only in a screen broadcast
            Text("Another app's sound as the room's music: iOS lets an app hear another app only while it broadcasts the screen. Share This device for that: friends hear what plays here.")
                .font(Ct.font(11)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true)
        }
        .sheet(isPresented: $open) {
            VStack(alignment: .leading, spacing: 10) {
                Text("Your Spotify Jam").font(Ct.font(20, .heavy)).foregroundColor(Ct.text)
                Text("Start a Jam in Spotify (Premium), choose Share → Copy link, and paste it here. Everybody in the room gets Join the Jam, and listens along in Spotify on their own account.")
                    .font(Ct.font(14)).foregroundColor(Ct.textSoft).fixedSize(horizontal: false, vertical: true)
                TextField("", text: $text, prompt: Text("https://spotify.link/…").foregroundColor(Ct.textDim))
                    .font(Ct.font(15)).foregroundColor(Ct.text)
                    .textInputAutocapitalization(.never).autocorrectionDisabled().keyboardType(.URL)
                    .padding(12)
                    .background(RoundedRectangle(cornerRadius: 12).fill(Ct.field))
                    .overlay(RoundedRectangle(cornerRadius: 12).stroke(Ct.lineStrong, lineWidth: 1))
                    .onChange(of: text) { _ in problem = "" }
                if !problem.isEmpty { Text(problem).font(Ct.font(12)).foregroundColor(Ct.bad) }
                Flow(spacing: 8) {
                    if !host.jam.isEmpty { Button("Remove") { save("") }.buttonStyle(CtButtonStyle(primary: false)) }
                    Button("Cancel") { open = false }.buttonStyle(CtButtonStyle(primary: false))
                    Button("Share") { save(text) }.buttonStyle(CtButtonStyle())
                }
                Spacer()
            }
            .padding(20)
            .background(Ct.ground.ignoresSafeArea())
            .presentationDetents([.medium])
        }
    }

    private func save(_ link: String) {
        if host.setJam(link) { open = false } else { problem = "That is no Spotify link. In Spotify: Start a Jam, then Share → Copy link." }
    }
}
