// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The start: join a friend with their link or room code, or a public room; your consoles and game
// computers, sharing this device's screen; your name.

import PhotosUI
import SwiftUI
import UIKit

struct HomeView: View {
    @EnvironmentObject var model: AppModel
    @State private var text = ""
    @State private var error = ""
    @State private var busy = false
    @State private var rooms: [PublicRoom]?
    @State private var roomsError = ""
    @State private var loading = false
    @State private var photo: PhotosPickerItem?
    /// Share with friends for This device, over the page.
    @State private var deviceSetup = false
    /// Sitting in front of the same TV: the controller only, no picture or sound here (kept).
    @State private var controllerOnly = UserDefaults.standard.bool(forKey: "controller_only")
    @Environment(\.scenePhase) private var scenePhase

    var body: some View {
        ScrollView {
            VStack(spacing: 14) {
                header
                joinCard
                ConsolesSection()
                GameComputersSection()
                DeviceShareSection(share: model.deviceShare) { deviceSetup = true }
                nameCard
                if !model.recent.isEmpty { recentSection }
                roomsSection
                Text("Version \(Bundle.main.object(forInfoDictionaryKey: "CFBundleShortVersionString") as? String ?? "") · controltogether.com")
                    .font(Ct.font(12)).foregroundColor(Ct.textDim)
                    .padding(.top, 10).padding(.bottom, 28)
            }
            .frame(maxWidth: 720)
            .padding(.horizontal, 20)
            .frame(maxWidth: .infinity)
        }
        .background(LinearGradient(colors: [Ct.ground, Ct.field], startPoint: .top, endPoint: .bottom).ignoresSafeArea())
        .task { await refresh() }
        .onAppear { if !model.link.isEmpty { text = model.link } }
        .onChange(of: model.link) { link in if !link.isEmpty { text = link } }
        .onChange(of: scenePhase) { phase in if phase == .active { model.deviceShare.refresh() } }
        .overlay {
            if deviceSetup {
                ZStack {
                    Color.black.opacity(0.5).ignoresSafeArea().onTapGesture { deviceSetup = false }
                    ShareSetupView(kind: .device, start: { choice in
                        deviceSetup = false
                        model.shareDevice(choice)
                    }, cancel: { deviceSetup = false })
                }
            }
        }
    }

    private var header: some View {
        VStack(alignment: .leading, spacing: 6) {
            // Settings, and Friends as the desktop's people button at the top of the start page, with what is new
            HStack(spacing: 8) {
                Spacer(minLength: 0)
                Button("How it works") { model.introOpen = true }
                    .buttonStyle(CtButtonStyle(primary: false))
                Button("Settings") { model.settingsOpen = true }
                    .buttonStyle(CtButtonStyle(primary: false))
                Button("Friends") { model.openFriends() }
                    .buttonStyle(CtButtonStyle(primary: false))
                    .overlay(alignment: .topTrailing) {
                        if model.friendsNews > 0 {
                            Text(model.friendsNews > 99 ? "99+" : "\(model.friendsNews)").font(Ct.font(11, .bold)).foregroundColor(.white)
                                .padding(.horizontal, 6).padding(.vertical, 1).background(Capsule().fill(Ct.brandTo)).offset(x: 4, y: -4)
                        }
                    }
            }
            HStack(spacing: 14) {
                Image("Logo").resizable().frame(width: 58, height: 58)
                VStack(alignment: .leading, spacing: 2) {
                    Text("ControlTogether")
                        .font(Ct.font(32, .heavy))
                        .foregroundStyle(Ct.nameGradient)
                        .lineLimit(1).minimumScaleFactor(0.7)
                    Text("Play your friends' games with them, from here.")
                        .font(Ct.font(14)).foregroundColor(Ct.textSoft)
                }
                Spacer(minLength: 0)
            }
        }
        .padding(.top, 18)
    }

    private var joinCard: some View {
        CtCard {
            Text("Join a friend").font(Ct.font(17, .bold)).foregroundColor(Ct.text)
            Text("Paste the invite link they sent you, or type the room code from their screen.")
                .font(Ct.font(14)).foregroundColor(Ct.textSoft).padding(.top, 4).padding(.bottom, 12)
            TextField("", text: $text, prompt: Text("controltogether://…  or  1234 5678 9012").foregroundColor(Ct.textDim))
                .font(Ct.font(15)).foregroundColor(Ct.text)
                .textInputAutocapitalization(.never).autocorrectionDisabled()
                .submitLabel(.go).onSubmit { join(text) }
                .padding(12)
                .background(RoundedRectangle(cornerRadius: 12).fill(Ct.field))
                .overlay(RoundedRectangle(cornerRadius: 12).stroke(Ct.lineStrong, lineWidth: 1))
            if !error.isEmpty {
                Text(error).font(Ct.font(14)).foregroundColor(Ct.bad).padding(.top, 8)
            }
            HStack(spacing: 12) {
                VStack(alignment: .leading, spacing: 2) {
                    Text("With my controller only").font(Ct.font(15, .semibold)).foregroundColor(Ct.text)
                    Text("No picture or sound: I sit in front of the same TV")
                        .font(Ct.font(12)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true)
                }
                Spacer(minLength: 8)
                Toggle("", isOn: $controllerOnly).labelsHidden().tint(Ct.buttonFrom)
                    .onChange(of: controllerOnly) { model.settings.controllerOnly = $0 }
            }
            .padding(.top, 12)
            HStack(spacing: 10) {
                Button(busy ? "Looking up…" : "Join") { join(text) }
                    .buttonStyle(CtButtonStyle()).disabled(busy)
                Button("Paste") {
                    if let s = UIPasteboard.general.string?.trimmingCharacters(in: .whitespacesAndNewlines), !s.isEmpty {
                        text = s
                        join(s)
                    }
                }
                .buttonStyle(CtButtonStyle(primary: false))
            }
            .padding(.top, 14)
        }
    }

    private var nameCard: some View {
        CtCard {
            Text("You").font(Ct.font(17, .bold)).foregroundColor(Ct.text)
            Text("Your name and picture, what the others see next to your controller.")
                .font(Ct.font(14)).foregroundColor(Ct.textSoft).padding(.top, 4).padding(.bottom, 12)
            HStack(spacing: 12) {
                ZStack {
                    Circle().fill(Ct.raised)
                    if let data = model.avatar, let image = UIImage(data: data) {
                        Image(uiImage: image).resizable().scaledToFill()
                    } else {
                        Text(String(model.name.prefix(1)).uppercased()).font(Ct.font(17, .bold)).foregroundColor(Ct.text)
                    }
                }
                .frame(width: 52, height: 52).clipShape(Circle())
                TextField("", text: Binding(get: { model.name }, set: { model.name = String($0.prefix(32)) }),
                          prompt: Text("Player").foregroundColor(Ct.textDim))
                    .font(Ct.font(15)).foregroundColor(Ct.text)
                    .padding(12)
                    .background(RoundedRectangle(cornerRadius: 12).fill(Ct.field))
                    .overlay(RoundedRectangle(cornerRadius: 12).stroke(Ct.lineStrong, lineWidth: 1))
            }
            HStack(spacing: 8) {
                PhotosPicker(selection: $photo, matching: .images) {
                    Text(model.avatar == nil ? "Choose a picture" : "Another picture")
                }
                .buttonStyle(CtButtonStyle(primary: false))
                if model.avatar != nil {
                    Button("Remove") { model.clearAvatar() }.buttonStyle(CtButtonStyle(primary: false))
                }
            }
            .padding(.top, 12)
            .onChange(of: photo) { item in
                Task { if let data = try? await item?.loadTransferable(type: Data.self) { model.setAvatar(data) } }
            }
        }
    }

    private var recentSection: some View {
        VStack(alignment: .leading, spacing: 10) {
            Text("RECENT SESSIONS").font(Ct.font(12, .semibold)).foregroundColor(Ct.heading).kerning(0.6).padding(.top, 8)
            ForEach(model.recent) { r in
                CtCard {
                    HStack {
                        VStack(alignment: .leading, spacing: 2) {
                            Text((r.host.isEmpty ? "A friend" : r.host) + "'s session").font(Ct.font(14, .semibold)).foregroundColor(Ct.text)
                            Text(r.time, style: .relative).font(Ct.font(12)).foregroundColor(Ct.textDim)
                        }
                        Spacer()
                        Button("Join") { model.join(r.invite) }.buttonStyle(CtButtonStyle())
                    }
                }
            }
        }
    }

    private var roomsSection: some View {
        VStack(alignment: .leading, spacing: 10) {
            HStack {
                Text("PUBLIC ROOMS").font(Ct.font(12, .semibold)).foregroundColor(Ct.heading).kerning(0.6)
                Spacer()
                Button(loading ? "Looking…" : "Refresh") { Task { await refresh() } }
                    .buttonStyle(CtButtonStyle(primary: false)).disabled(loading)
            }
            .padding(.top, 8)
            if rooms == nil && loading {
                ProgressView().tint(Ct.focus).frame(maxWidth: .infinity).padding(24)
            } else if !roomsError.isEmpty {
                Text(roomsError).font(Ct.font(14)).foregroundColor(Ct.textSoft)
            } else if rooms?.isEmpty ?? true {
                Text("No public rooms right now. Ask a friend for their link.").font(Ct.font(14)).foregroundColor(Ct.textSoft)
            }
            ForEach(rooms ?? []) { room in
                RoomRow(room: room) { model.join(room.invite) }
            }
        }
    }

    private func refresh() async {
        loading = true
        do {
            rooms = try await Rooms.list()
            roomsError = ""
        } catch {
            roomsError = "The list of public rooms could not be reached."
        }
        loading = false
    }

    private func join(_ input: String) {
        let t = input.trimmingCharacters(in: .whitespacesAndNewlines)
        error = ""
        if t.isEmpty {
            error = "Paste the link your friend sent, or type their room code."
        } else if Rooms.isRoomCode(t) {
            busy = true
            Task {
                do {
                    let invite = try await Rooms.resolve(code: t)
                    busy = false
                    model.join(invite)
                } catch {
                    busy = false
                    self.error = error.localizedDescription
                }
            }
        } else if Rooms.isInvite(t) {
            model.join(t)
        } else {
            error = "That is neither an invite link nor a room code (twelve digits)."
        }
    }
}

private struct RoomRow: View {
    let room: PublicRoom
    let join: () -> Void

    var body: some View {
        CtCard {
            HStack(spacing: 12) {
                Text(room.console == "ps4" ? "PS4" : room.console == "pc" ? "PC" : room.console == "xbox" ? "XB" : "PS5")
                    .font(Ct.font(12, .heavy)).foregroundColor(Ct.headingSoft)
                    .frame(width: 46, height: 46)
                    .background(RoundedRectangle(cornerRadius: 12).fill(Ct.raised))
                    .overlay(RoundedRectangle(cornerRadius: 12).stroke(Ct.line, lineWidth: 1))
                VStack(alignment: .leading, spacing: 2) {
                    Text(room.title.isEmpty ? "\(room.host)'s room" : room.title)
                        .font(Ct.font(14, .semibold)).foregroundColor(Ct.text).lineLimit(1)
                    Text([room.host, room.game].filter { !$0.isEmpty }.joined(separator: " · "))
                        .font(Ct.font(14)).foregroundColor(Ct.textSoft).lineLimit(1)
                    HStack(spacing: 6) {
                        Pill(text: "\(room.players)/\(room.max)", color: Ct.focus)
                        Pill(text: room.policy == "ask" ? "Ask to join" : room.policy == "watch" ? "Join as viewer" : "Join and play",
                             color: room.policy == "open" ? Ct.good : Ct.headingSoft)
                        if room.supporter { Pill(text: "♥", color: Ct.brandTo) }
                    }
                    .padding(.top, 4)
                }
                Spacer(minLength: 0)
                Button("Join", action: join).buttonStyle(CtButtonStyle())
            }
        }
    }
}
