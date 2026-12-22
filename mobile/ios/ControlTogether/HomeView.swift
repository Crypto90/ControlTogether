// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The start page, as the desktop's (gui/src/qml/MainView.qml) and the Android app's (HomeWide.kt):
// the header with How it works, You play as, Friends and Settings; Host and Join side by side; your
// consoles as cards (ConsoleGrid.swift); the footer. Join… and Browse public rooms open the Join page
// (JoinPage.swift), Host… the Host page (HostPage.swift), as the desktop's; You play as (your name and
// picture) its page over it. On an iPhone (narrow) the same, one under the other.

import PhotosUI
import SwiftUI
import UIKit

/// What opens over the start page.
enum HomePage: Equatable {
    case join, rooms, you, host, add
}

/// The tests' page over the start page (--join, --rooms, --host): opened once, at the first start page.
enum HomeTestPage {
    static var taken = false
}

struct HomeView: View {
    @EnvironmentObject var model: AppModel
    /// Your controller and nameplate as friends see them (You play as)
    @ObservedObject private var own = OwnStyle.shared
    /// A link that came during a session: the Join page's field starts with it.
    @State private var text = ""
    @State private var controllerOnly = AppOptions.controllerOnly
    @State private var photo: PhotosPickerItem?
    /// This device's Share on the start page: the Host page with This device chosen.
    @State private var deviceSetup = false
    /// Your name and picture over the Join page (its You join as › Change…).
    @State private var youOver = false
    /// The page over the start page (Join…, Browse public rooms, You play as, Host…, Add console), or none.
    @State private var page: HomePage?
    @Environment(\.scenePhase) private var scenePhase
    @Environment(\.openURL) private var openURL

    var body: some View {
        GeometryReader { geo in
            // The desktop's steps by width (MainView.qml, Screen.swift), as the Android app's: its compact header under 760,
            // the doors one under the other and the cards' buttons under them under 600 (an iPhone upright; sideways it is wide)
            let width = geo.size.width
            let narrow = width < 600
            let side: CGFloat = narrow ? 16 : width < 760 ? 22 : 32
            ScrollView {
                VStack(spacing: 0) {
                    header(width)
                        .padding(.horizontal, side)
                        .frame(maxWidth: 1280)
                    Rectangle().fill(Color.white.opacity(0.06)).frame(height: 1)
                    VStack(spacing: 0) {
                        // This device while it is shared, or Just talk: its room first
                        DeviceSharingPanel(share: model.deviceShare, narrow: narrow)
                        if let h = model.hostShare, h.talk {
                            VStack(spacing: 12) {
                                // The link to send while nobody is here yet, what helps when a friend could not get in
                                FirstFriendInline(host: h)
                                HostCams(host: h).frame(maxWidth: .infinity, alignment: .trailing)
                                HostPanel(host: h, embedded: true, stop: { model.stopSharing() })
                            }
                            .padding(.top, narrow ? 16 : 28)
                        }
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
            // As the desktop's: the app looks for consoles while the start page is open, once iOS was asked (unless switched off)
            if model.finder == nil && StartPageLooks.asked && NetworkSearch.on { model.startFinder(address: "") }
            // The tests' way in (the simulator's pictures, mobile.yml): the Join or Host page at once, once
            if !HomeTestPage.taken {
                HomeTestPage.taken = true
                let a = CommandLine.arguments
                if a.contains("--join") { page = .join } else if a.contains("--rooms") { page = .rooms } else if a.contains("--host") { page = .host }
            }
        }
        .onChange(of: model.link) { link in
            if !link.isEmpty {
                text = link
                page = .join
            }
        }
        .onChange(of: scenePhase) { phase in if phase == .active { model.deviceShare.refresh() } }
        // A page over the start page (Join, Host, You, Add console): the card after a good session waits (SupportNotice.swift)
        .onChange(of: page != nil || deviceSetup || youOver) { covered in SupportNotice.shared.startPageCovered = covered }
        .onDisappear { SupportNotice.shared.startPageCovered = false }
        .overlay {
            if deviceSetup {
                hostPage(startAt: "device")
            } else if let p = page {
                pageView(p)
            }
            if youOver {
                HomeSheet(title: "You", close: { youOver = false }) { youCard }
            }
        }
    }

    // ---- the header

    @ViewBuilder private func header(_ width: CGFloat) -> some View {
        if width < 480 {
            narrowHeader
        } else if width < 760 {
            // The desktop's compact header: one row, no tagline, How it works as its icon, You play as its picture
            compactHeader
        } else {
            // A window too narrow for the desktop's row after all: the compact one
            ViewThatFits(in: .horizontal) {
                wideHeader
                compactHeader
            }
        }
    }

    /// The intro film was never seen: How it works has the desktop's cyan dot.
    private var introNew: Bool { UserDefaults.standard.string(forKey: "intro") != "seen" }

    /// The desktop's cyan dot at a button's corner.
    private func newDot<V: View>(_ v: V) -> some View {
        v.overlay(alignment: .topTrailing) {
            if introNew {
                Circle().fill(Ct.focus).frame(width: 10, height: 10)
                    .overlay(Circle().stroke(Ct.ground, lineWidth: 2))
                    .offset(x: -3, y: 3)
                    .allowsHitTesting(false)
            }
        }
    }

    /// The shop (web/js/shopview.js in the app's looks page): everything ControlTogether sells, at any time; a
    /// supporter's own is marked Included there (the desktop's Shop button on its start page).
    private func openShop() {
        LiveLooks.openShop?("", "")
    }

    /// The desktop's compact header (under 760): one row, How it works as its icon, You play as its picture.
    /// This week's look is in the row where it has room, else under it.
    private var compactHeader: some View {
        ViewThatFits(in: .horizontal) {
            compactRow(week: true)
            VStack(alignment: .leading, spacing: 0) {
                compactRow(week: false)
                WeekPill(under: true)
            }
        }
        .padding(.vertical, 10)
    }

    private func compactRow(week: Bool) -> some View {
        HStack(spacing: 8) {
            Image("Logo").resizable().frame(width: 40, height: 40)
            Text("ControlTogether").font(Ct.font(20, .heavy)).foregroundStyle(Ct.nameGradient)
                .lineLimit(1).minimumScaleFactor(0.7)
                .padding(.leading, 2)
                .frame(maxWidth: .infinity, alignment: .leading)
            if week { WeekPill(short: true) }
            CtIconButton(icon: "gift", label: "Shop", size: 42) { openShop() }
            YourClipsButton(size: 42)
            newDot(CtIconButton(icon: "play", label: "How it works", size: 42) { model.introOpen = true })
            profile(small: true)
            CtIconButton(icon: "people", label: "Friends", size: 42, badge: model.friendsNews) { model.openFriends() }
            CtIconButton(icon: "sliders", label: "Settings", size: 42) { model.settingsOpen = true }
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
                WeekPill()
                Button { openShop() } label: { IconLabel(text: "Shop", icon: "gift") }
                    .buttonStyle(CtButtonStyle(primary: false, h: 18, v: 12))
                newDot(Button { model.introOpen = true } label: { IconLabel(text: "How it works", icon: "play") }
                    .buttonStyle(CtButtonStyle(primary: false, h: 18, v: 12)))
                profile(small: false)
                YourClipsButton()
                // Friends and Settings as the desktop's icon buttons
                CtIconButton(icon: "people", label: "Friends", badge: model.friendsNews) { model.openFriends() }
                CtIconButton(icon: "sliders", label: "Settings") { model.settingsOpen = true }
            }
            .fixedSize()
        }
        .padding(.top, 14).padding(.bottom, 14)
    }

    /// A phone: the name with your picture beside it, How it works, Friends and Settings under them (the desktop's narrow
    /// header), and this week's look in a row of its own: beside the buttons it would push the page off the screen.
    private var narrowHeader: some View {
        VStack(alignment: .leading, spacing: 0) {
            HStack(spacing: 10) {
                Image("Logo").resizable().frame(width: 40, height: 40)
                Text("ControlTogether").font(Ct.font(20, .heavy)).foregroundStyle(Ct.nameGradient)
                    .lineLimit(1).minimumScaleFactor(0.7)
                    .frame(maxWidth: .infinity, alignment: .leading)
                // Up here: the row of buttons under it is full on a narrow phone
                YourClipsButton(size: 42)
                profile(small: true)
            }
            HStack(spacing: 0) {
                // The smallest phones: its icon
                ViewThatFits(in: .horizontal) {
                    newDot(Button { model.introOpen = true } label: { IconLabel(text: "How it works", icon: "play") }
                        .buttonStyle(CtButtonStyle(primary: false, h: 14, v: 10))
                        .fixedSize())
                    newDot(CtIconButton(icon: "play", label: "How it works", size: 42) { model.introOpen = true })
                }
                Spacer(minLength: 8)
                CtIconButton(icon: "gift", label: "Shop", size: 42) { openShop() }
                    .padding(.trailing, 8)
                CtIconButton(icon: "people", label: "Friends", size: 42, badge: model.friendsNews) { model.openFriends() }
                CtIconButton(icon: "sliders", label: "Settings", size: 42) { model.settingsOpen = true }
                    .padding(.leading, 8)
            }
            .padding(.top, 12)
            WeekPill(under: true)
        }
        .padding(.vertical, 12)
    }

    /// You play as: your picture and name, as the desktop's profile button (on a phone the picture only); your name and picture open from it.
    private func profile(small: Bool) -> some View {
        Button { model.openSettings(at: "profile") } label: {
            HStack(spacing: 9) {
                // You as your friends see you: your picture in your nameplate, your controller beside your name
                ZStack {
                    avatar(32)
                    PlateImage(plateId: own.plate, avatar: model.avatar, name: model.name, size: 32)
                }
                if !small {
                    VStack(alignment: .leading, spacing: 0) {
                        Text("You play as").font(Ct.font(11)).foregroundColor(Ct.textDim).lineLimit(1)
                        Text(model.name.isEmpty ? "Player" : model.name).font(Ct.font(15, .bold)).foregroundColor(Ct.text).lineLimit(1)
                            .frame(maxWidth: 160, alignment: .leading)
                    }
                    .fixedSize()
                    if let pad = own.pad {
                        PadImage(pad: pad, width: 34, tilt: -9, shadow: 2)
                            .padding(.leading, 1)
                    }
                }
            }
            .padding(.leading, 5).padding(.trailing, small ? 5 : 16).padding(.vertical, 5)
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
            doorTitle("Host", tile: Color.white.opacity(0.16), narrow: narrow) { CtIcon(name: "broadcast") }
            Text("Share your console, your game computer or this device. Privately with friends who have your invite, or as a public room anyone can find.")
                .font(Ct.font(narrow ? 14 : 16)).foregroundColor(Color.white.opacity(0.88)).lineSpacing(3)
                .fixedSize(horizontal: false, vertical: true)
                .frame(maxWidth: 520, alignment: .leading)
                .padding(.top, narrow ? 10 : 14).padding(.bottom, narrow ? 16 : 22)
            if !narrow { Spacer(minLength: 0) }
            if narrow {
                hostButton
                Text("Console, room and invites on one page").font(Ct.font(12))
                    .foregroundColor(Color.white.opacity(0.86)).padding(.top, 10)
            } else {
                HStack(spacing: 16) {
                    hostButton
                    Text("Console, room and invites on one page").font(Ct.font(14))
                        .foregroundColor(Color.white.opacity(0.86)).lineLimit(2)
                }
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

    /// Host…, white on the door, the arrow after its words.
    private var hostButton: some View {
        Button { page = .host } label: { IconLabel(text: "Host…", trailing: "forward", color: Color(hex: 0x1B1340)) }
            .buttonStyle(SolidButtonStyle(fill: .white, h: 26, v: 13))
            .fixedSize()
    }

    /// Join: the quiet door, as the desktop's.
    private func joinDoor(narrow: Bool) -> some View {
        VStack(alignment: .leading, spacing: 0) {
            doorTitle("Join", tile: Ct.raised, narrow: narrow) { CtIcon(name: "enter", color: Ct.headingSoft) }
            Text("Got an invite from a friend? Paste it and you are in. No console of your own needed.")
                .font(Ct.font(narrow ? 14 : 16)).foregroundColor(Ct.textSoft).lineSpacing(3)
                .fixedSize(horizontal: false, vertical: true)
                .frame(maxWidth: 520, alignment: .leading)
                .padding(.top, narrow ? 10 : 14).padding(.bottom, narrow ? 16 : 22)
            if !narrow { Spacer(minLength: 0) }
            Flow(spacing: 12) {
                Button { page = .join } label: { IconLabel(text: "Join…", trailing: "forward") }
                    .buttonStyle(CtButtonStyle(h: 24, v: 13))
                Button { page = .rooms } label: { IconLabel(text: "Browse public rooms", icon: "globe") }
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

    /// controltogether.com, Support the project, the version: as the desktop's footer. A newer version: the desktop's cyan
    /// "Update available: X" pill beside the version, which opens its release (iOS installs apps only itself).
    @ViewBuilder private func footer(_ narrow: Bool) -> some View {
        let version = "Version " + (Bundle.main.object(forInfoDictionaryKey: "CFBundleShortVersionString") as? String ?? "")
        let supportPill = TintPill(text: "Support the project", icon: "heart", tint: Color(hex: 0xFF5E5B), ink: Color(hex: 0xFFB3B1), edge: 0.6, action: support)
        if narrow {
            VStack(spacing: 12) {
                UpdatePill()
                supportPill
                Text(version + " · controltogether.com").font(Ct.font(12)).foregroundColor(Ct.textDim)
            }
            .frame(maxWidth: .infinity)
            .padding(.top, 18).padding(.bottom, 26)
        } else {
            HStack(spacing: 12) {
                Text("controltogether.com").font(Ct.font(14)).foregroundColor(Ct.textDim)
                    .frame(maxWidth: .infinity, alignment: .leading)
                supportPill
                HStack(spacing: 12) {
                    UpdatePill()
                    Text(version).font(Ct.font(14)).foregroundColor(Ct.textDim).lineLimit(1)
                }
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
        case .join, .rooms:
            // Join… and Browse public rooms: the one Join page, as the desktop's, at the invite or at the rooms
            // (closed: a link that came during a session does not open it again; while joining, Cancel)
            JoinPage(atRooms: p == .rooms, startText: text, changeProfile: { youOver = true }, close: {
                if model.joinWait != nil { model.cancelJoin() }
                page = nil
                text = ""
                model.link = ""
                model.joinProblem = ""
            })
        case .you:
            // Your name and picture are Settings › Your profile now (one place for them)
            EmptyView()
        case .add:
            HomeSheet(title: "Add console", close: { page = nil }) {
                AddConsoleParts { page = nil }
            }
        case .host:
            hostPage(startAt: "")
        }
    }

    /// Host… (and This device's Share): the one Host page, as the desktop's. Start plays the console or game computer and
    /// shares it once it plays, shares this device, or starts Just talk.
    private func hostPage(startAt: String) -> some View {
        HostPage(startAt: startAt, start: { source, choice in
            page = nil
            deviceSetup = false
            switch source {
            case .console(let c, let away):
                model.playConsole(c, away: away)
                model.startSharingWhenPlaying(choice)
            case .computer(let g):
                model.playComputer(g)
                model.startSharingWhenPlaying(choice)
            case .device: model.shareDevice(choice)
            case .talk: model.startTalk(choice)
            case .playing: model.startSharing(choice)
            case .setUp, .pair: break // the Host page opens these over itself, and stays
            }
        }, close: { page = nil; deviceSetup = false })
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

/// The desktop's small coloured pill (MainView.qml's TintPill): Support the project, Update available.
private struct TintPill: View {
    let text: String
    var icon: String? = nil
    let tint: Color
    let ink: Color
    var edge: Double = 0.55
    let action: () -> Void

    var body: some View {
        Button(action: action) {
            HStack(spacing: 7) {
                if let icon { CtIcon(name: icon, color: ink).frame(width: 14, height: 14) }
                Text(text).font(Ct.font(13, .bold)).foregroundColor(ink).lineLimit(1)
            }
            .padding(.horizontal, 14).frame(height: 34)
            .background(Capsule().fill(tint.opacity(0.09)))
            .overlay(Capsule().stroke(tint.opacity(edge), lineWidth: 1))
            .contentShape(Capsule())
        }
        .buttonStyle(.plain)
        .fixedSize()
    }
}

/// A newer version is out (ReleaseCheck, GitHub's latest release): the desktop's "Update available: X", which opens its page.
private struct UpdatePill: View {
    @ObservedObject private var check = ReleaseCheck.shared
    @Environment(\.openURL) private var openURL

    var body: some View {
        if case .available(let version, let page) = check.state {
            TintPill(text: "Update available: \(version)", tint: Ct.focus, ink: Color(hex: 0x8EF6FF)) {
                if let url = URL(string: page) { openURL(url) }
            }
        }
    }
}

/// "New this week" (the desktop's WeekBanner.qml): this week's look as itself, a small banner of its own picture
/// (the motif's side, darkened where the words stand), its name in its colour, its controller skin standing at the
/// banner's edge like a sticker. Opens the look's window (LooksNotice). While that window was not seen here, a light
/// at its corner and a ring in the look's colour call in two calm steps. Nothing without a look of this week.
/// `short`: the name alone (in a narrow window's row); `under`: in a row of its own under the header (a phone).
struct WeekPill: View {
    @ObservedObject private var notice = LooksNotice.shared
    var short = false
    var under = false
    @State private var lit = true
    // Two calm steps, as the desktop's: no animation that keeps the screen drawing
    private let tick = Timer.publish(every: 0.9, on: .main, in: .common).autoconnect()

    var body: some View {
        if let week = notice.week {
            let tint = week.color
            let calling = !week.noticed
            let ground = Color(red: 8 / 255, green: 7 / 255, blue: 18 / 255)
            let skinRoom: CGFloat = week.skin != nil ? 40 : 0
            Button { notice.openWeek() } label: {
                ZStack(alignment: .leading) {
                    VStack(alignment: .leading, spacing: 0) {
                        if !short {
                            Text("NEW THIS WEEK").font(Ct.font(9, .heavy)).tracking(1.4)
                                .foregroundColor(Self.lighter(tint, 0.25))
                        }
                        Text(week.name).font(Ct.font(short ? 14 : 15, .heavy)).lineLimit(1)
                            .foregroundStyle(LinearGradient(colors: [.white, Self.lighter(tint, 0.3)], startPoint: .leading, endPoint: .trailing))
                    }
                    .padding(.leading, skinRoom + 16).padding(.trailing, short ? 26 : 60)
                    .frame(height: 40)
                    .background(
                        ZStack {
                            if let picture = week.picture {
                                GeometryReader { geo in
                                    // The motif's side, large, its middle right of the banner
                                    let h = geo.size.height * 3.6
                                    let w = h * 16 / 9
                                    Image(uiImage: picture).resizable().aspectRatio(contentMode: .fill)
                                        .frame(width: w, height: h)
                                        .offset(x: max(geo.size.width * 0.84 - w * 0.86, geo.size.width - w), y: geo.size.height * 0.5 - h * 0.46)
                                }
                            } else {
                                tint.opacity(0.18)
                            }
                            LinearGradient(stops: [.init(color: ground.opacity(0.9), location: 0), .init(color: ground.opacity(0.5), location: 0.6),
                                                   .init(color: ground.opacity(0), location: 1)], startPoint: .leading, endPoint: .trailing)
                        }
                    )
                    .clipShape(Capsule())
                    .overlay(Capsule().stroke(tint.opacity(0.5), lineWidth: 1))
                    .overlay(alignment: .topTrailing) {
                        if calling {
                            Circle().fill(tint).frame(width: 8, height: 8).opacity(lit ? 1 : 0.35).padding(.top, 7).padding(.trailing, 9)
                        }
                    }
                    .padding(3)
                    .overlay(Capsule().stroke(calling && lit ? tint.opacity(0.55) : .clear, lineWidth: 2))
                    // Its controller skin, a sticker at the banner's edge
                    if let skin = week.skin {
                        Image(uiImage: skin).resizable().aspectRatio(contentMode: .fit).frame(width: 58)
                            .rotationEffect(.degrees(-14)).offset(x: -5)
                    }
                }
            }
            .buttonStyle(.plain)
            .fixedSize()
            .padding(.top, under ? 12 : 0)
            .accessibilityLabel("New this week: \(week.name)")
            .accessibilityHint("This week's look and its controller skin")
            .onReceive(tick) { _ in lit = week.noticed ? true : !lit }
        }
    }

    /// A colour mixed towards white, as the desktop's Qt.tint for the banner's words.
    static func lighter(_ c: Color, _ by: CGFloat) -> Color {
        var r: CGFloat = 0, g: CGFloat = 0, b: CGFloat = 0, a: CGFloat = 0
        UIColor(c).getRed(&r, green: &g, blue: &b, alpha: &a)
        return Color(red: r + (1 - r) * by, green: g + (1 - g) * by, blue: b + (1 - b) * by)
    }
}
