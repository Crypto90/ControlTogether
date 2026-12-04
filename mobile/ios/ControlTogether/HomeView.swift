// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The start page, as the desktop's (gui/src/qml/MainView.qml) and the Android app's (HomeWide.kt):
// the header with How it works, You play as, Friends and Settings; Host and Join side by side; your
// consoles as cards (ConsoleGrid.swift); the footer. Join… (a friend's link or room code, Recent
// sessions), Browse public rooms and You play as (your name and picture) open their page over it, as
// the desktop's dialogs; Host… asks what to share (HostChooser). On an iPhone (narrow) the same, one
// under the other.

import PhotosUI
import SwiftUI
import UIKit

/// What opens over the start page.
enum HomePage: Equatable {
    case join, rooms, you, host, add
}

struct HomeView: View {
    @EnvironmentObject var model: AppModel
    @State private var text = ""
    @State private var error = ""
    @State private var busy = false
    @ObservedObject private var streamer = Streamer.shared
    @State private var controllerOnly = AppOptions.controllerOnly
    @State private var photo: PhotosPickerItem?
    /// Share with friends for This device, over the page.
    @State private var deviceSetup = false
    /// The page over the start page (Join…, Browse public rooms, You play as, Host…, Add console), or none.
    @State private var page: HomePage?
    @Environment(\.scenePhase) private var scenePhase
    @Environment(\.openURL) private var openURL

    var body: some View {
        GeometryReader { geo in
            // An iPhone, or an iPad's narrow window: one under the other
            let narrow = UIDevice.current.userInterfaceIdiom == .phone || geo.size.width < 720
            let side: CGFloat = narrow ? 16 : 32
            ScrollView {
                VStack(spacing: 0) {
                    header(narrow)
                        .padding(.horizontal, side)
                        .frame(maxWidth: 1280)
                    Rectangle().fill(Color.white.opacity(0.06)).frame(height: 1)
                    VStack(spacing: 0) {
                        // This device while it is shared: its room first
                        DeviceSharingPanel(share: model.deviceShare, narrow: narrow)
                        doors(narrow)
                        ConsoleGridSection(narrow: narrow, add: { page = .add }, shareDevice: { deviceSetup = true })
                            .padding(.top, narrow ? 26 : 34)
                        footer(narrow)
                    }
                    .padding(.horizontal, side)
                    .frame(maxWidth: 1280)
                }
                .frame(maxWidth: .infinity)
            }
        }
        .background(LinearGradient(colors: [Ct.ground, Ct.field], startPoint: .top, endPoint: .bottom).ignoresSafeArea())
        .onAppear {
            // A link that came during a session: Join… with it
            if !model.link.isEmpty {
                text = model.link
                page = .join
            }
            // As the desktop's: the app looks for consoles while the start page is open, once iOS was asked
            if model.finder == nil && StartPageLooks.asked { model.startFinder(address: "") }
        }
        .onChange(of: model.link) { link in
            if !link.isEmpty {
                text = link
                page = .join
            }
        }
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
            } else if let p = page {
                pageView(p)
            }
        }
    }

    // ---- the header

    @ViewBuilder private func header(_ narrow: Bool) -> some View {
        if narrow {
            narrowHeader
        } else {
            // A window too narrow for the desktop's row: the name with You play as, the buttons under them
            ViewThatFits(in: .horizontal) {
                wideHeader
                narrowHeader
            }
        }
    }

    private var wideHeader: some View {
        HStack(spacing: 0) {
            Image("Logo").resizable().frame(width: 46, height: 46)
            VStack(alignment: .leading, spacing: 1) {
                Text("ControlTogether").font(Ct.font(21, .heavy)).foregroundStyle(Ct.nameGradient).lineLimit(1)
                Text("Experience a new way of playing together online.").font(Ct.font(14)).foregroundColor(Ct.textDim).lineLimit(1)
            }
            .padding(.leading, 12).padding(.trailing, 12)
            .frame(maxWidth: .infinity, alignment: .leading)
            HStack(spacing: 10) {
                Button("▶\u{FE0E}  How it works") { model.introOpen = true }
                    .buttonStyle(CtButtonStyle(primary: false, h: 18, v: 11))
                profile(small: false)
                friendsButton(h: 18, v: 11)
                Button("Settings") { model.settingsOpen = true }
                    .buttonStyle(CtButtonStyle(primary: false, h: 18, v: 11))
            }
            .fixedSize()
        }
        .padding(.top, 14).padding(.bottom, 14)
    }

    /// A phone: the name with You play as beside it, the buttons under them (the desktop's narrow header).
    private var narrowHeader: some View {
        VStack(alignment: .leading, spacing: 0) {
            HStack(spacing: 10) {
                Image("Logo").resizable().frame(width: 40, height: 40)
                Text("ControlTogether").font(Ct.font(20, .heavy)).foregroundStyle(Ct.nameGradient)
                    .lineLimit(1).minimumScaleFactor(0.7)
                    .frame(maxWidth: .infinity, alignment: .leading)
                profile(small: true)
            }
            Flow(spacing: 8) {
                Button("▶\u{FE0E}  How it works") { model.introOpen = true }
                    .buttonStyle(CtButtonStyle(primary: false, h: 14, v: 9))
                friendsButton(h: 14, v: 9)
                Button("Settings") { model.settingsOpen = true }
                    .buttonStyle(CtButtonStyle(primary: false, h: 14, v: 9))
            }
            .padding(.top, 12)
        }
        .padding(.vertical, 12)
    }

    /// Friends, with what is new for you on it, as the desktop's people button.
    private func friendsButton(h: CGFloat, v: CGFloat) -> some View {
        Button("Friends") { model.openFriends() }
            .buttonStyle(CtButtonStyle(primary: false, h: h, v: v))
            .overlay(alignment: .topTrailing) {
                if model.friendsNews > 0 {
                    Text(model.friendsNews > 99 ? "99+" : "\(model.friendsNews)").font(Ct.font(11, .bold)).foregroundColor(.white)
                        .padding(.horizontal, 6).padding(.vertical, 1).background(Capsule().fill(Ct.brandTo)).offset(x: 4, y: -4)
                }
            }
    }

    /// You play as: your picture and name, as the desktop's profile button; your name and picture open from it.
    private func profile(small: Bool) -> some View {
        Button { page = .you } label: {
            HStack(spacing: 9) {
                avatar(32)
                VStack(alignment: .leading, spacing: 0) {
                    Text("You play as").font(Ct.font(11)).foregroundColor(Ct.textDim).lineLimit(1)
                    Text(model.name.isEmpty ? "Player" : model.name).font(Ct.font(15, .bold)).foregroundColor(Ct.text).lineLimit(1)
                        .frame(maxWidth: small ? 110 : 160, alignment: .leading)
                }
                .fixedSize()
            }
            .padding(.leading, 5).padding(.trailing, small ? 12 : 16).padding(.vertical, 5)
            .background(Capsule().fill(Color.white.opacity(0.05)))
            .overlay(Capsule().stroke(Color.white.opacity(0.09), lineWidth: 1))
            .contentShape(Capsule())
        }
        .buttonStyle(.plain)
        .accessibilityLabel("You play as \(model.name.isEmpty ? "Player" : model.name)")
    }

    private func avatar(_ size: CGFloat) -> some View {
        ZStack {
            Circle().fill(Ct.raised)
            if let data = model.avatar, let image = UIImage(data: data) {
                Image(uiImage: image).resizable().scaledToFill()
            } else {
                Text(String(model.name.prefix(1)).uppercased()).font(Ct.font(size > 40 ? 17 : 15, .bold)).foregroundColor(Ct.text)
            }
        }
        .frame(width: size, height: size).clipShape(Circle())
    }

    // ---- Host and Join

    @ViewBuilder private func doors(_ narrow: Bool) -> some View {
        if narrow {
            VStack(spacing: 14) {
                hostDoor(narrow: true)
                joinDoor(narrow: true)
            }
            .padding(.top, 16)
        } else {
            HStack(spacing: 22) {
                hostDoor(narrow: false)
                joinDoor(narrow: false)
            }
            .fixedSize(horizontal: false, vertical: true)
            .padding(.top, 28)
        }
    }

    /// Host: the gradient door, as the desktop's.
    private func hostDoor(narrow: Bool) -> some View {
        VStack(alignment: .leading, spacing: 0) {
            doorTitle("Host", tile: Color.white.opacity(0.16), narrow: narrow) { HostIcon() }
            Text("Share your console, your game computer or this device. Privately with friends who have your invite, or as a public room anyone can find.")
                .font(Ct.font(narrow ? 14 : 16)).foregroundColor(Color.white.opacity(0.88)).lineSpacing(3)
                .fixedSize(horizontal: false, vertical: true)
                .frame(maxWidth: 520, alignment: .leading)
                .padding(.top, narrow ? 10 : 14).padding(.bottom, narrow ? 16 : 22)
            if !narrow { Spacer(minLength: 0) }
            HStack(spacing: narrow ? 12 : 16) {
                Button("Host…  →") { page = .host }
                    .buttonStyle(SolidButtonStyle(fill: .white, h: 26, v: 13))
                    .fixedSize()
                Text("What to share, then your room and invites").font(Ct.font(narrow ? 12 : 14))
                    .foregroundColor(Color.white.opacity(0.86)).lineLimit(2)
            }
        }
        .padding(narrow ? 22 : 30)
        .frame(maxWidth: .infinity, maxHeight: narrow ? nil : .infinity, alignment: .topLeading)
        .background(
            LinearGradient(colors: [Color(hex: 0x6A32E8), Color(hex: 0x8A36D6), Color(hex: 0xC02F7D)], startPoint: .leading, endPoint: .trailing)
                .overlay(GeometryReader { g in
                    // The desktop's soft rings over the gradient
                    Circle().fill(Color.white.opacity(0.06))
                        .frame(width: g.size.height * 1.24, height: g.size.height * 1.24)
                        .position(x: g.size.width * 0.86, y: g.size.height * 0.2)
                    Circle().fill(Color.white.opacity(0.05))
                        .frame(width: g.size.height * 0.84, height: g.size.height * 0.84)
                        .position(x: g.size.width * 0.66, y: g.size.height * 1.05)
                })
        )
        .clipShape(RoundedRectangle(cornerRadius: 24, style: .continuous))
        .overlay(RoundedRectangle(cornerRadius: 24, style: .continuous).stroke(Color.white.opacity(0.07), lineWidth: 1))
    }

    /// Join: the quiet door, as the desktop's.
    private func joinDoor(narrow: Bool) -> some View {
        VStack(alignment: .leading, spacing: 0) {
            doorTitle("Join", tile: Ct.raised, narrow: narrow) { JoinIcon() }
            Text("Got an invite from a friend? Paste it and you are in. No console of your own needed.")
                .font(Ct.font(narrow ? 14 : 16)).foregroundColor(Ct.textSoft).lineSpacing(3)
                .fixedSize(horizontal: false, vertical: true)
                .frame(maxWidth: 520, alignment: .leading)
                .padding(.top, narrow ? 10 : 14).padding(.bottom, narrow ? 16 : 22)
            if !narrow { Spacer(minLength: 0) }
            Flow(spacing: 12) {
                Button("Join…  →") { page = .join }
                    .buttonStyle(CtButtonStyle(h: 24, v: 13))
                Button("Browse public rooms") { page = .rooms }
                    .buttonStyle(CtButtonStyle(primary: false, h: 22, v: 13))
            }
        }
        .padding(narrow ? 22 : 30)
        .frame(maxWidth: .infinity, maxHeight: narrow ? nil : .infinity, alignment: .topLeading)
        .background(
            Ct.card.overlay(GeometryReader { g in
                RadialGradient(colors: [Ct.heading.opacity(0.16), Ct.heading.opacity(0)], center: UnitPoint(x: 0.9, y: 0.15),
                               startRadius: 0, endRadius: g.size.height * 0.9)
            })
        )
        .clipShape(RoundedRectangle(cornerRadius: 24, style: .continuous))
        .overlay(RoundedRectangle(cornerRadius: 24, style: .continuous).stroke(Ct.lineStrong, lineWidth: 1))
    }

    private func doorTitle<I: View>(_ title: String, tile: Color, narrow: Bool, @ViewBuilder icon: () -> I) -> some View {
        HStack(spacing: narrow ? 14 : 18) {
            ZStack {
                RoundedRectangle(cornerRadius: narrow ? 14 : 16, style: .continuous).fill(tile)
                icon().frame(width: 28, height: 28)
            }
            .frame(width: narrow ? 46 : 56, height: narrow ? 46 : 56)
            Text(title).font(Ct.font(narrow ? 28 : 34, .heavy)).kerning(-0.6).foregroundColor(.white)
        }
    }

    // ---- the footer

    /// controltogether.com, Support the project, the version: as the desktop's footer.
    @ViewBuilder private func footer(_ narrow: Bool) -> some View {
        let version = "Version " + (Bundle.main.object(forInfoDictionaryKey: "CFBundleShortVersionString") as? String ?? "")
        if narrow {
            VStack(spacing: 0) {
                Button("♥\u{FE0E}  Support the project") { support() }
                    .buttonStyle(CtButtonStyle(primary: false, h: 16, v: 9))
                Text(version + " · controltogether.com").font(Ct.font(12)).foregroundColor(Ct.textDim).padding(.top, 12)
            }
            .frame(maxWidth: .infinity)
            .padding(.top, 18).padding(.bottom, 26)
        } else {
            HStack(spacing: 12) {
                Text("controltogether.com").font(Ct.font(14)).foregroundColor(Ct.textDim)
                    .frame(maxWidth: .infinity, alignment: .leading)
                Button("♥\u{FE0E}  Support the project") { support() }
                    .buttonStyle(CtButtonStyle(primary: false, h: 18, v: 9))
                    .fixedSize()
                Text(version).font(Ct.font(14)).foregroundColor(Ct.textDim)
                    .frame(maxWidth: .infinity, alignment: .trailing)
            }
            .padding(.top, 30).padding(.bottom, 26)
        }
    }

    private func support() {
        if let url = URL(string: "https://ko-fi.com/crypto90") { openURL(url) }
    }

    // ---- the pages over the start page

    @ViewBuilder private func pageView(_ p: HomePage) -> some View {
        switch p {
        case .join:
            // (closed: a link that came during a session does not open it again)
            HomeSheet(title: "Join a session", close: { page = nil; model.link = "" }) {
                joinCard
                if !model.recent.isEmpty {
                    RecentSessionsSection().padding(.top, 10)
                }
            }
        case .rooms:
            HomeSheet(title: "Public rooms", close: { page = nil }) {
                PublicRoomsSection { room in
                    page = nil
                    model.join(room.invite)
                }
            }
        case .you:
            HomeSheet(title: "You", close: { page = nil }) { youCard }
        case .add:
            HomeSheet(title: "Add console", close: { page = nil }) {
                AddConsoleParts { page = nil }
            }
        case .host:
            FoundWatch(finder: model.finder, gcFinder: model.gcFinder) { found, computers in
                HostChooser(share: model.deviceShare, found: found, foundComputers: computers,
                            device: { page = nil; deviceSetup = true }, close: { page = nil })
            }
        }
    }

    /// Join a friend: their link or room code (Join… on the start page).
    private var joinCard: some View {
        CtCard {
            Text("Join a friend").font(Ct.font(17, .bold)).foregroundColor(Ct.text)
            Text("Paste the invite link they sent you, or type the room code from their screen.")
                .font(Ct.font(14)).foregroundColor(Ct.textSoft).fixedSize(horizontal: false, vertical: true)
                .padding(.top, 4).padding(.bottom, 12)
            // Streamer mode: an invite on the screen is no invite on the stream
            Group {
                if streamer.on {
                    SecureField("", text: $text, prompt: Text("controltogether://…  or  1234 5678 9012").foregroundColor(Ct.textDim))
                } else {
                    TextField("", text: $text, prompt: Text("controltogether://…  or  1234 5678 9012").foregroundColor(Ct.textDim))
                }
            }
                .font(Ct.font(15)).foregroundColor(Ct.text)
                .textInputAutocapitalization(.never).autocorrectionDisabled()
                .submitLabel(.go).onSubmit { join(text) }
                .padding(12)
                .background(RoundedRectangle(cornerRadius: 12).fill(Ct.field))
                .overlay(RoundedRectangle(cornerRadius: 12).stroke(Ct.lineStrong, lineWidth: 1))
            if !error.isEmpty {
                Text(error).font(Ct.font(14)).foregroundColor(Ct.bad).padding(.top, 8)
            }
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

    /// You: your name and picture, playing with your controller only (You play as, on the start page).
    private var youCard: some View {
        CtCard {
            Text("You").font(Ct.font(17, .bold)).foregroundColor(Ct.text)
            Text("Your name and picture, what the others see next to your controller.")
                .font(Ct.font(14)).foregroundColor(Ct.textSoft).fixedSize(horizontal: false, vertical: true)
                .padding(.top, 4).padding(.bottom, 12)
            HStack(spacing: 12) {
                avatar(52)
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
                .buttonStyle(CtButtonStyle(primary: false, h: 14, v: 8))
                if model.avatar != nil {
                    Button("Remove") { model.clearAvatar() }.buttonStyle(CtButtonStyle(primary: false, h: 14, v: 8))
                }
            }
            .padding(.top, 12)
            .onChange(of: photo) { item in
                Task { if let data = try? await item?.loadTransferable(type: Data.self) { model.setAvatar(data) } }
            }
            // As the desktop's Join page: playing in front of the host's own screen
            HStack(spacing: 12) {
                VStack(alignment: .leading, spacing: 2) {
                    Text("With my controller only").font(Ct.font(15, .semibold)).foregroundColor(Ct.text)
                    Text("No picture or sound: I sit in front of the same TV").font(Ct.font(12)).foregroundColor(Ct.textDim)
                }
                Spacer(minLength: 8)
                Toggle("", isOn: Binding(get: { controllerOnly }, set: { controllerOnly = $0; AppOptions.controllerOnly = $0 }))
                    .labelsHidden().tint(Ct.buttonFrom)
            }
            .padding(.top, 14)
        }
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
                    let invite = try await Rooms.resolve(code: t, base: AppOptions.roomsUrl ?? "")
                    busy = false
                    page = nil
                    model.join(invite)
                } catch {
                    busy = false
                    self.error = error.localizedDescription
                }
            }
        } else if !RoomLinks.nameIn(t).isEmpty {
            // A supporter's room link: where it leads right now (as the desktop's Join, before an invite)
            busy = true
            let name = RoomLinks.nameIn(t)
            Task {
                do {
                    let invite = try await RoomLinks.resolve(name: name)
                    busy = false
                    page = nil
                    // Joined by the link, so that Recent sessions keep it (it leads to whatever its owner hosts then)
                    model.join(invite, remembered: t)
                } catch {
                    busy = false
                    self.error = error.localizedDescription
                }
            }
        } else if Rooms.isInvite(t) {
            page = nil
            model.join(t)
        } else {
            error = "That is neither an invite link nor a room code (twelve digits)."
        }
    }
}

/// The desktop's host icon: a point sending out rings.
private struct HostIcon: View {
    var body: some View {
        Canvas { ctx, size in
            let w = size.width
            let c = CGPoint(x: size.width / 2, y: size.height / 2)
            ctx.fill(Path(ellipseIn: CGRect(x: c.x - w * 0.09, y: c.y - w * 0.09, width: w * 0.18, height: w * 0.18)), with: .color(.white))
            for r in [0.26, 0.44] {
                for start in [145.0, -35.0] {
                    var arc = Path()
                    arc.addArc(center: c, radius: w * CGFloat(r), startAngle: .degrees(start), endAngle: .degrees(start + 70), clockwise: false)
                    ctx.stroke(arc, with: .color(.white), style: StrokeStyle(lineWidth: w * 0.075, lineCap: .round))
                }
            }
        }
        .accessibilityHidden(true)
    }
}

/// The desktop's join icon: an arrow into a door.
private struct JoinIcon: View {
    var body: some View {
        Canvas { ctx, size in
            let w = size.width
            func pt(_ x: CGFloat, _ y: CGFloat) -> CGPoint { CGPoint(x: w * x, y: w * y) }
            var p = Path()
            // The door, open on the left
            p.move(to: pt(0.55, 0.14))
            p.addLine(to: pt(0.84, 0.14))
            p.addLine(to: pt(0.84, 0.86))
            p.addLine(to: pt(0.55, 0.86))
            // The arrow into it
            p.move(to: pt(0.12, 0.5))
            p.addLine(to: pt(0.64, 0.5))
            p.move(to: pt(0.46, 0.32))
            p.addLine(to: pt(0.64, 0.5))
            p.addLine(to: pt(0.46, 0.68))
            ctx.stroke(p, with: .color(Ct.headingSoft), style: StrokeStyle(lineWidth: w * 0.075, lineCap: .round, lineJoin: .round))
        }
        .accessibilityHidden(true)
    }
}

/**
 A page over the start page (Join…, Browse public rooms, You play as, Host…, Add console), as the
 desktop's dialogs: a panel over the dimmed page, as tall as what it shows (it scrolls beyond the
 screen); Close, or a tap beside it, closes it.
 */
struct HomeSheet<Content: View>: View {
    let title: String
    var wide: CGFloat = 760
    let close: () -> Void
    @ViewBuilder var content: Content
    /// How tall what it shows is.
    @State private var height: CGFloat = 0

    var body: some View {
        GeometryReader { geo in
            let small = geo.size.width < 600
            let highest = geo.size.height * (small ? 0.96 : 0.92)
            ZStack {
                Color.black.opacity(0.62).ignoresSafeArea().onTapGesture { close() }
                ScrollView {
                    VStack(alignment: .leading, spacing: 0) {
                        HStack(spacing: 12) {
                            Text(title).font(Ct.font(22, .bold)).foregroundColor(Ct.text).lineLimit(1)
                            Spacer(minLength: 0)
                            Button("Close") { close() }.buttonStyle(CtButtonStyle(primary: false, h: 16, v: 8))
                        }
                        .padding(.bottom, 16)
                        content
                    }
                    .padding(small ? 18 : 26)
                    .frame(maxWidth: .infinity, alignment: .leading)
                    .background(GeometryReader { inner in
                        Color.clear
                            .onAppear { height = inner.size.height }
                            .onChange(of: inner.size.height) { height = $0 }
                    })
                }
                .frame(width: min(wide, geo.size.width * (small ? 0.96 : 0.92)), height: min(height > 0 ? height : highest, highest))
                .background(Ct.ground)
                .clipShape(RoundedRectangle(cornerRadius: 24, style: .continuous))
                .overlay(RoundedRectangle(cornerRadius: 24, style: .continuous).stroke(Ct.lineStrong, lineWidth: 1))
                // Shown once it knows how tall it is
                .opacity(height > 0 ? 1 : 0)
            }
            .frame(width: geo.size.width, height: geo.size.height)
        }
    }
}
