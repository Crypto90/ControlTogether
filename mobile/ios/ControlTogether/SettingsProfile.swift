// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Your profile, as the desktop's (gui/src/qml/settings/ProfilePage.qml) and the Android app's
// (ui/SettingsProfile.kt): the name and picture the others see, whether you host or join; With my
// controller only for joining; and how the others see you, in the players panel, on the game picture
// and in the room list and the chat. Two cards side by side where there is room. The start page's
// You play as opens it.

import PhotosUI
import SwiftUI

struct ProfilePage: View {
    @EnvironmentObject var model: AppModel
    @Environment(\.settingsCollect) private var collect

    var body: some View {
        let shown = model.name.trimmingCharacters(in: .whitespaces).isEmpty ? "Host" : model.name.trimmingCharacters(in: .whitespaces)
        if collect != nil {
            NameAndPicture(shown: shown)
            WhenYouJoin()
        } else {
            ViewThatFits(in: .horizontal) {
                HStack(alignment: .top, spacing: 20) {
                    VStack(alignment: .leading, spacing: 18) {
                        NameAndPicture(shown: shown)
                        WhenYouJoin()
                    }
                    .frame(width: 360)
                    SeenBy(shown: shown).frame(minWidth: 360)
                }
                VStack(alignment: .leading, spacing: 18) {
                    NameAndPicture(shown: shown)
                    SeenBy(shown: shown)
                    WhenYouJoin()
                }
            }
        }
    }
}

private struct NameAndPicture: View {
    @EnvironmentObject var model: AppModel
    let shown: String
    @State private var photo: PhotosPickerItem?

    var body: some View {
        SGroup("Name and picture") {
            SItem("Your picture", "A square picture works best. Without one, the others see your initial.", keywords: "avatar photo image profile picture choose remove") {
                VStack(spacing: 18) {
                    ZStack(alignment: .bottomTrailing) {
                        Circle().stroke(settingsBrand.opacity(0.55), lineWidth: 2).frame(width: 144, height: 144)
                        ProfilePicture(data: model.avatar, name: shown, size: 128).frame(width: 144, height: 144)
                        // The same as Choose picture…, for a finger
                        PhotosPicker(selection: $photo, matching: .images) {
                            CtIcon(name: "camera").frame(width: 17, height: 17)
                                .frame(width: 40, height: 40)
                                .background(Circle().fill(Ct.buttonFrom))
                                .overlay(Circle().stroke(Ct.card, lineWidth: 3))
                        }
                        .accessibilityLabel("Choose a picture")
                        .offset(x: -6, y: -6)
                    }
                    .padding(.top, 8)
                    HStack(spacing: 8) {
                        PhotosPicker(selection: $photo, matching: .images) { Text("Choose picture…") }
                            .buttonStyle(CtButtonStyle(primary: true, h: 18, v: 10))
                            .settingsFocus("profile/picture#choose", shape: Capsule(), press: {})
                        if model.avatar != nil {
                            Button("Remove") { model.clearAvatar() }.buttonStyle(CtButtonStyle(primary: false, h: 16, v: 10))
                                .settingsFocus("profile/picture#remove", shape: Capsule(), press: { model.clearAvatar() })
                        }
                    }
                }
                .frame(maxWidth: .infinity)
                .padding(.horizontal, 22).padding(.top, 26).padding(.bottom, 6)
            }
            SItem("Your name", "No name? The others see “Host” when you host, and “Guest” when you join.", keywords: "nickname player name gamertag") {
                VStack(alignment: .leading, spacing: 6) {
                    Text("Your name").font(Ct.font(13, .bold)).foregroundColor(Ct.textSoft)
                    SField("Your name, for the other players", text: Binding(get: { model.name }, set: { model.name = String($0.prefix(32)) }))
                    Text("No name? The others see “Host” when you host, and “Guest” when you join.").font(Ct.font(12)).foregroundColor(Ct.textDim)
                        .fixedSize(horizontal: false, vertical: true)
                }
                .padding(.horizontal, 22).padding(.top, 14).padding(.bottom, 22)
            }
        }
        .onChange(of: photo) { item in
            Task { if let data = try? await item?.loadTransferable(type: Data.self) { model.setAvatar(data) } }
        }
    }
}

/// As the desktop's Join page: playing in front of the host's own screen.
private struct WhenYouJoin: View {
    @State private var only = AppOptions.controllerOnly
    var body: some View {
        SGroup("When you join") {
            SToggle("With my controller only", "No picture or sound: I sit in front of the same TV", on: only,
                    keywords: "controller only no picture no sound same tv couch") { only = $0; AppOptions.controllerOnly = $0 }
        }
    }
}

/// How the others see you: a tile of the players panel (talking), a player on the game picture, a room and a line of the chat.
private struct SeenBy: View {
    @EnvironmentObject var model: AppModel
    let shown: String

    var body: some View {
        SGroup("How the others see you") {
            SBlock {
                VStack(alignment: .leading, spacing: 16) {
                    VStack(alignment: .leading, spacing: 6) {
                        caption("In the players panel")
                        tile
                    }
                    VStack(alignment: .leading, spacing: 6) {
                        caption("On the game picture and in OBS")
                        HStack(spacing: 8) {
                            ProfilePicture(data: model.avatar, name: shown, size: 26).padding(2).overlay(Circle().stroke(Ct.good, lineWidth: 2))
                            Text(shown).font(Ct.font(13, .heavy)).foregroundColor(Ct.text).lineLimit(1)
                        }
                        .padding(.leading, 3).padding(.trailing, 13).frame(height: 36)
                        .background(Capsule().fill(Color.black.opacity(0.45)))
                        .overlay(Capsule().stroke(Color.white.opacity(0.10), lineWidth: 1))
                    }
                    VStack(alignment: .leading, spacing: 6) {
                        caption("In public rooms and the chat")
                        (Text("Hosted by ") + Text(shown).font(Ct.font(13, .heavy)).foregroundColor(Ct.text))
                            .font(Ct.font(13)).foregroundColor(Color(hex: 0xE7E4FA))
                        (Text(shown).font(Ct.font(13, .heavy)).foregroundColor(Color(hex: 0xB18CFF)) + Text("  hi everyone, ready when you are"))
                            .font(Ct.font(13)).foregroundColor(Color(hex: 0xE7E4FA))
                    }
                }
                .padding(.vertical, 6)
            }
        }
    }

    private func caption(_ text: String) -> some View {
        Text(text).font(Ct.font(12, .bold)).foregroundColor(Ct.textDim)
    }

    /// A tile of the players panel while you talk: a green frame and glow, your picture, your name with the bars.
    private var tile: some View {
        ZStack(alignment: .top) {
            LinearGradient(colors: [Color(hex: 0x3B2A73), Color(hex: 0x1A1538)], startPoint: .top, endPoint: .bottom)
            ProfilePicture(data: model.avatar, name: shown, size: 54).padding(.top, 16)
            VStack {
                Spacer()
                HStack(spacing: 6) {
                    Text(shown).font(Ct.font(13, .heavy)).foregroundColor(Ct.text).lineLimit(1)
                    Spacer(minLength: 0)
                    TalkBars()
                }
                .padding(.horizontal, 9)
                .frame(height: 26)
                .background(Color.black.opacity(0.62))
            }
        }
        .frame(width: 200, height: 112)
        .clipShape(RoundedRectangle(cornerRadius: 12))
        .padding(2)
        .background(RoundedRectangle(cornerRadius: 14).fill(Ct.good))
        .padding(3)
        .overlay(RoundedRectangle(cornerRadius: 17).stroke(Ct.good.opacity(0.22), lineWidth: 4))
        .padding(4)
    }
}

/// Three bars going up and down: somebody is talking (as in the players panel).
private struct TalkBars: View {
    var body: some View {
        TimelineView(.animation) { t in
            let phase: Double = t.date.timeIntervalSinceReferenceDate.truncatingRemainder(dividingBy: 0.7) / 0.7
            HStack(alignment: .bottom, spacing: 2) {
                ForEach(0..<3, id: \.self) { i in
                    RoundedRectangle(cornerRadius: 1.5).fill(Ct.good).frame(width: 3, height: 11 * Self.height(phase, i))
                }
            }
            .frame(width: 13, height: 11, alignment: .bottom)
        }
        .accessibilityLabel("Talking")
    }

    /// A bar's height (0.45 to 1) at this moment of the 0.7 s cycle, each bar a little later.
    private static func height(_ phase: Double, _ bar: Int) -> CGFloat {
        let angle: Double = 2 * Double.pi * (phase - Double(bar) * 0.29)
        let wave: Double = 0.5 + 0.5 * sin(angle)
        return CGFloat(0.45 + 0.55 * wave)
    }
}
