// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Your music: the player of one's own music to the room, as the desktop's music window
// (gui/src/qml/StreamMusicWindow.qml). What plays, big, on a wash of its cover's colours, the bar to
// move along it, shuffle, previous, play and pause, next and repeat, and the list: add songs, play
// one, play one next, take one out, put them in another order.

import CTCore
import SwiftUI
import UniformTypeIdentifiers

/// The desktop's two colours of the music player: purple to cyan.
private let musicPurple = Color(hex: 0x8C52FF)
private let musicCyan = Color(hex: 0x00C8E0)
private let musicCyanBright = Color(hex: 0x00F2FF)

private func clock(_ ms: Int) -> String {
    let s = max(0, ms / 1000)
    return s >= 3600 ? String(format: "%d:%02d:%02d", s / 3600, s / 60 % 60, s % 60) : String(format: "%d:%02d", s / 60, s % 60)
}

/// A cover, or the player's own picture in its colours where there is none.
struct CoverArt: View {
    let image: UIImage?
    var size: CGFloat = 40
    var radius: CGFloat = 8
    var glow = false

    var body: some View {
        ZStack {
            if let image {
                Image(uiImage: image).resizable().scaledToFill()
            } else {
                LinearGradient(colors: [musicPurple.opacity(0.55), musicCyan.opacity(0.35)], startPoint: .topLeading, endPoint: .bottomTrailing)
                Image(systemName: "music.note").font(.system(size: size * 0.38, weight: .semibold)).foregroundColor(.white.opacity(0.85))
            }
        }
        .frame(width: size, height: size)
        .clipShape(RoundedRectangle(cornerRadius: radius, style: .continuous))
        .overlay(RoundedRectangle(cornerRadius: radius, style: .continuous).stroke(Color.white.opacity(0.1), lineWidth: 1))
        .shadow(color: glow ? musicPurple.opacity(0.45) : .clear, radius: glow ? 26 : 0, y: glow ? 8 : 0)
        .shadow(color: glow ? musicCyanBright.opacity(0.18) : .clear, radius: glow ? 40 : 0)
    }
}

/// Level bars that dance while the music plays, and rest when it does not.
struct MusicBars: View {
    let playing: Bool
    var height: CGFloat = 12

    var body: some View {
        TimelineView(.animation(minimumInterval: 1.0 / 30, paused: !playing)) { context in
            let t = context.date.timeIntervalSinceReferenceDate
            HStack(alignment: .bottom, spacing: 2) {
                ForEach(0..<3, id: \.self) { i in
                    Capsule().fill(LinearGradient(colors: [musicCyanBright, musicPurple], startPoint: .top, endPoint: .bottom))
                        .frame(width: 3, height: bar(i, t))
                }
            }
            .frame(height: height, alignment: .bottom)
        }
    }

    /// Bar `i`'s height at time `t`: each its own pace.
    private func bar(_ i: Int, _ t: Double) -> CGFloat {
        guard playing else { return 3 }
        let pace: Double = 5.1 + Double(i) * 1.7
        let wave: Double = abs(sin(t * pace + Double(i) * 1.3))
        return max(3, height * CGFloat(0.25 + 0.75 * wave))
    }
}

/// The bar of the song that plays: how far it is; drag along it to go elsewhere.
private struct SeekBar: View {
    let position: Int
    let duration: Int
    let enabled: Bool
    let seek: (Int) -> Void
    @State private var dragging: Double?

    var body: some View {
        let shown = dragging.map { Int($0) } ?? position
        let fraction = duration > 0 ? CGFloat(min(1, max(0, Double(shown) / Double(duration)))) : 0
        VStack(spacing: 4) {
            GeometryReader { geo in
                let width = geo.size.width
                ZStack(alignment: .leading) {
                    Capsule().fill(Color.white.opacity(0.14)).frame(height: 5)
                    Capsule().fill(LinearGradient(colors: [musicPurple, musicCyanBright], startPoint: .leading, endPoint: .trailing))
                        .frame(width: max(5, width * fraction), height: 5)
                    Circle().fill(Color.white)
                        .overlay(Circle().stroke(musicCyanBright.opacity(0.45), lineWidth: 3))
                        .frame(width: dragging != nil ? 16 : 11, height: dragging != nil ? 16 : 11)
                        .offset(x: width * fraction - (dragging != nil ? 8 : 5.5))
                        .animation(.easeOut(duration: 0.12), value: dragging != nil)
                }
                .frame(height: 22)
                .contentShape(Rectangle())
                .gesture(DragGesture(minimumDistance: 0)
                    .onChanged { g in
                        guard enabled, duration > 0, width > 0 else { return }
                        dragging = Double(min(1, max(0, g.location.x / width))) * Double(duration)
                    }
                    .onEnded { g in
                        guard enabled, duration > 0, width > 0 else { dragging = nil; return }
                        seek(Int(Double(min(1, max(0, g.location.x / width))) * Double(duration)))
                        dragging = nil
                    })
            }
            .frame(height: 22)
            HStack {
                Text(clock(shown)).monospacedDigit()
                Spacer()
                Text(clock(duration)).monospacedDigit()
            }
            .font(Ct.font(11)).foregroundColor(Ct.textDim)
        }
        .opacity(enabled || duration > 0 ? 1 : 0.5)
    }
}

/// A small round control of the player; a dot under it while its mode is on.
private struct RoundControl: View {
    let symbol: String
    let label: String
    var small = false
    var on: Bool? = nil
    let action: () -> Void

    var body: some View {
        Button(action: action) {
            Image(systemName: symbol)
                .font(.system(size: small ? 15 : 19, weight: .semibold))
                .foregroundColor(.white.opacity(on == false ? 0.6 : 1))
                .frame(width: small ? 38 : 46, height: small ? 38 : 46)
                .background(Circle().fill(Color.white.opacity(small ? 0.06 : 0.09)))
                .overlay(alignment: .bottom) {
                    if on == true {
                        Circle().fill(Ct.focus).frame(width: 4, height: 4).offset(y: 8)
                    }
                }
        }
        .buttonStyle(PressScale())
        .accessibilityLabel(label)
    }
}

private struct PressScale: ButtonStyle {
    func makeBody(configuration: Configuration) -> some View {
        configuration.label
            .scaleEffect(configuration.isPressed ? 0.92 : 1)
            .animation(.easeOut(duration: 0.14), value: configuration.isPressed)
    }
}

/// The big play and pause, in the player's colours, with a ring that brightens while it plays.
private struct BigPlay: View {
    let playing: Bool
    let action: () -> Void

    var body: some View {
        Button(action: action) {
            ZStack {
                Circle().stroke(musicCyanBright.opacity(playing ? 0.16 : 0.06), lineWidth: 8).frame(width: 80, height: 80)
                    .animation(.easeInOut(duration: 0.3), value: playing)
                Circle().fill(LinearGradient(colors: [musicPurple, musicCyan], startPoint: .leading, endPoint: .trailing))
                    .frame(width: 64, height: 64)
                    .shadow(color: musicPurple.opacity(0.5), radius: 14, y: 4)
                Image(systemName: playing ? "pause.fill" : "play.fill")
                    .font(.system(size: 26, weight: .bold)).foregroundColor(.white)
                    .offset(x: playing ? 0 : 2)
            }
            .frame(width: 84, height: 84)
        }
        .buttonStyle(PressScale())
        .accessibilityLabel(playing ? "Pause" : "Play")
    }
}

/// Your music: the sheet.
struct OwnMusicSheet: View {
    @ObservedObject var music: OwnMusic
    @Environment(\.dismiss) private var dismiss
    @State private var picking = false
    @State private var editing = EditMode.inactive

    private var s: OwnMusicState { music.state }
    private var shown: OwnSong? { s.current >= 0 && s.current < s.list.count ? s.list[s.current] : nil }
    private var shownCover: UIImage? { shown.flatMap { music.covers[$0.uri] } }

    var body: some View {
        GeometryReader { geo in
            // Wide and low (a phone on its side, an iPad): what plays on the left, the list on the right
            let wide = geo.size.width >= 600 && geo.size.width > geo.size.height
            ZStack(alignment: .top) {
                Ct.ground.ignoresSafeArea()
                wash(wide: wide).frame(height: wide ? geo.size.height : geo.size.height * 0.62)
                VStack(spacing: 12) {
                    header
                    if let n = music.notice {
                        Text(n).font(Ct.font(13, .semibold)).foregroundColor(Ct.text).multilineTextAlignment(.center)
                            .padding(.horizontal, 14).padding(.vertical, 8)
                            .background(Capsule().fill(Ct.popup.opacity(0.95)))
                            .overlay(Capsule().stroke(Ct.lineStrong, lineWidth: 1))
                            .transition(.opacity.combined(with: .move(edge: .top)))
                    }
                    if music.hosting && s.dj != 0 { friendPlays }
                    if s.list.isEmpty {
                        empty
                        footer
                    } else if wide {
                        HStack(alignment: .top, spacing: 18) {
                            ScrollView(showsIndicators: false) {
                                VStack(spacing: 12) {
                                    nowPlaying(coverSide: min(150, geo.size.height * 0.3))
                                    footer
                                }
                                .padding(.bottom, 8)
                            }
                            .frame(width: max(0, geo.size.width - 40 - 18) * 0.475)
                            VStack(spacing: 6) {
                                listHead
                                list
                            }
                        }
                    } else {
                        // Low: the big cover gives way to the list
                        nowPlaying(coverSide: geo.size.height < 520 ? 0 : min(184, geo.size.height * 0.25))
                        listHead
                        list
                        footer
                    }
                }
                .padding(.horizontal, 20)
                .padding(.top, 18)
                .padding(.bottom, 12)
                .animation(.easeInOut(duration: 0.25), value: music.notice)
            }
        }
        .preferredColorScheme(.dark)
        .fileImporter(isPresented: $picking, allowedContentTypes: [.audio], allowsMultipleSelection: true) { result in
            if case .success(let urls) = result { music.add(urls) }
        }
    }

    // ---- the cover's colours over the top, fading into the ground

    /// Tall: over the top, fading down; wide: over the whole height, fading to the right (under the list).
    private func wash(wide: Bool) -> some View {
        ZStack {
            if let cover = shownCover {
                Image(uiImage: cover).resizable().scaledToFill()
                    .blur(radius: 50).opacity(0.75)
                    .transition(.opacity)
            } else {
                LinearGradient(colors: [Color(red: 140 / 255, green: 82 / 255, blue: 1).opacity(0.35), Color(red: 0, green: 242 / 255, blue: 1).opacity(0.06)],
                               startPoint: .top, endPoint: .bottom)
            }
            if wide {
                LinearGradient(stops: [
                    .init(color: Ct.ground.opacity(0.3), location: 0),
                    .init(color: Ct.ground.opacity(0.8), location: 0.55),
                    .init(color: Ct.ground.opacity(0.97), location: 1),
                ], startPoint: .leading, endPoint: .trailing)
            } else {
                LinearGradient(stops: [
                    .init(color: Ct.ground.opacity(0.25), location: 0),
                    .init(color: Ct.ground.opacity(0.75), location: 0.7),
                    .init(color: Ct.ground.opacity(0.97), location: 1),
                ], startPoint: .top, endPoint: .bottom)
            }
        }
        .frame(maxWidth: .infinity)
        .clipped()
        .ignoresSafeArea(edges: wide ? .all : .top)
        .animation(.easeInOut(duration: 0.5), value: shown?.uri)
    }

    // ---- the head

    private var header: some View {
        HStack(spacing: 12) {
            RoundedRectangle(cornerRadius: 11, style: .continuous)
                .fill(LinearGradient(colors: [musicPurple, musicCyan], startPoint: .leading, endPoint: .trailing))
                .frame(width: 36, height: 36)
                .overlay(Image(systemName: "music.note").font(.system(size: 17, weight: .bold)).foregroundColor(.white))
            VStack(alignment: .leading, spacing: 0) {
                Text("Your music").font(Ct.font(20, .heavy)).foregroundColor(Ct.text)
                Text(music.hosting ? "Played to everybody in the room" : "Played to everybody: the last who starts plays")
                    .font(Ct.font(12)).foregroundColor(Ct.textSoft).lineLimit(1)
            }
            Spacer(minLength: 8)
            Button { dismiss() } label: {
                Image(systemName: "xmark").font(.system(size: 14, weight: .bold)).foregroundColor(Ct.text)
                    .frame(width: 34, height: 34).background(Circle().fill(Color.white.opacity(0.1)))
            }
            .accessibilityLabel("Close")
        }
    }

    // ---- what plays

    private func nowPlaying(coverSide: CGFloat) -> some View {
        VStack(spacing: 6) {
            if coverSide > 0 {
                CoverArt(image: shownCover, size: coverSide, radius: 18, glow: true)
                    .padding(.top, 6)
                    .animation(.easeInOut(duration: 0.3), value: shown?.uri)
            }
            Text(shown.map { $0.title } ?? "Nothing chosen yet")
                .font(Ct.font(20, .heavy)).foregroundColor(Ct.text).lineLimit(1).padding(.top, 8)
            let line = [shown?.artist ?? "", shown?.album ?? ""].filter { !$0.isEmpty }.joined(separator: " · ")
            if !line.isEmpty {
                Text(line).font(Ct.font(13)).foregroundColor(Ct.textSoft).lineLimit(1)
            }
            TimelineView(.periodic(from: .now, by: 0.25)) { context in
                SeekBar(position: music.position(at: context.date), duration: s.durationMs > 0 ? s.durationMs : (shown?.durationMs ?? 0),
                        enabled: s.on && s.may) { music.seek($0) }
            }
            .padding(.top, 4)
            HStack(spacing: 14) {
                RoundControl(symbol: "shuffle", label: s.shuffle ? "Shuffle: on" : "Shuffle: off", small: true, on: s.shuffle) {
                    music.setShuffle(!s.shuffle)
                }
                RoundControl(symbol: "backward.fill", label: "Previous") { music.previous() }
                BigPlay(playing: s.sounding) { music.toggle() }
                RoundControl(symbol: "forward.fill", label: "Next") { music.next() }
                RoundControl(symbol: s.repeatMode == 2 ? "repeat.1" : "repeat",
                             label: s.repeatMode == 2 ? "Repeat: this song" : s.repeatMode == 1 ? "Repeat: the whole list" : "Repeat: off",
                             small: true, on: s.repeatMode > 0) { music.cycleRepeat() }
            }
            .disabled(!s.may)
            .opacity(s.may ? 1 : 0.45)
        }
    }

    // ---- the list

    private var listLine: String {
        let songs = s.list.count == 1 ? "1 song" : "\(s.list.count) songs"
        let minutes = Int((Double(s.list.reduce(0) { $0 + $1.durationMs }) / 60000).rounded())
        if minutes <= 0 { return songs }
        return minutes >= 60 ? "\(songs) · \(minutes / 60) h \(minutes % 60) min" : "\(songs) · \(minutes) min"
    }

    private var listHead: some View {
        HStack(spacing: 8) {
            VStack(alignment: .leading, spacing: 0) {
                Text("UP NEXT").font(Ct.font(11, .heavy)).kerning(1.4).foregroundColor(Ct.headingSoft)
                Text(listLine).font(Ct.font(12)).foregroundColor(Ct.textDim)
            }
            Spacer()
            Menu {
                Button(editing == .active ? "Done" : "Change the order") {
                    withAnimation { editing = editing == .active ? .inactive : .active }
                }
                Button("Clear the list", role: .destructive) { music.clear() }
            } label: {
                Image(systemName: "ellipsis").font(.system(size: 15, weight: .bold)).foregroundColor(Ct.text)
                    .frame(width: 32, height: 30).background(Capsule().fill(Color.white.opacity(0.08)))
            }
            .accessibilityLabel("More")
            Button { picking = true } label: {
                HStack(spacing: 5) {
                    Image(systemName: "plus").font(.system(size: 12, weight: .bold))
                    Text("Add").font(Ct.font(13, .bold))
                }
                .foregroundColor(.white)
                .padding(.horizontal, 13).frame(height: 30)
                .background(Capsule().fill(LinearGradient(colors: [musicPurple, musicCyan], startPoint: .leading, endPoint: .trailing)))
            }
            .accessibilityLabel("Add songs")
        }
        .padding(.top, 6)
    }

    private var list: some View {
        List {
            ForEach(s.list) { song in row(song).listRowInsets(EdgeInsets(top: 2, leading: 0, bottom: 2, trailing: 0)) }
                .onDelete { set in set.sorted(by: >).forEach { music.remove($0) } }
                .onMove { from, to in
                    guard let first = from.first else { return }
                    music.move(first, first < to ? to - 1 : to)
                }
                .listRowBackground(Color.clear)
                .listRowSeparator(.hidden)
        }
        .listStyle(.plain)
        .scrollContentBackground(.hidden)
        .environment(\.editMode, $editing)
    }

    private func row(_ song: OwnSong) -> some View {
        let current = song.index == s.current
        return HStack(spacing: 10) {
            ZStack {
                if current {
                    MusicBars(playing: s.sounding)
                } else {
                    Text("\(song.index + 1)").font(Ct.font(12)).monospacedDigit().foregroundColor(Ct.textDim)
                }
            }
            .frame(width: 22)
            CoverArt(image: music.covers[song.uri], size: 40, radius: 8)
            VStack(alignment: .leading, spacing: 1) {
                Text(song.title).font(Ct.font(14, current ? .heavy : .semibold))
                    .foregroundColor(current ? Color(hex: 0xBFF8FF) : Ct.text).lineLimit(1)
                if !song.artist.isEmpty {
                    Text(song.artist).font(Ct.font(12)).foregroundColor(Ct.textSoft).lineLimit(1)
                }
            }
            Spacer(minLength: 4)
            if song.durationMs > 0 {
                Text(clock(song.durationMs)).font(Ct.font(12)).monospacedDigit().foregroundColor(Ct.textDim)
            }
            Menu {
                Button { music.play(song.index) } label: { Label("Play now", systemImage: "play.fill") }
                Button { music.playNext(song.index) } label: { Label("Play next", systemImage: "text.insert") }
                Button(role: .destructive) { music.remove(song.index) } label: { Label("Take out of the list", systemImage: "minus.circle") }
            } label: {
                Image(systemName: "ellipsis").font(.system(size: 14, weight: .bold)).foregroundColor(Ct.textSoft)
                    .frame(width: 30, height: 30).contentShape(Rectangle())
            }
            .accessibilityLabel("More")
        }
        .padding(.horizontal, 8)
        .frame(height: 54)
        .background(RoundedRectangle(cornerRadius: 12, style: .continuous).fill(current ? musicPurple.opacity(0.16) : Color.clear))
        .contentShape(Rectangle())
        .onTapGesture { if s.may { if current { music.toggle() } else { music.play(song.index) } } }
    }

    // ---- nothing yet: where to start

    private var empty: some View {
        VStack(spacing: 12) {
            CoverArt(image: nil, size: 88, radius: 22, glow: true)
            Text("Play your music to the room").font(Ct.font(18, .heavy)).foregroundColor(Ct.text).multilineTextAlignment(.center)
            Text("Add songs. MP3, FLAC, M4A and WAV; the covers come along.")
                .font(Ct.font(13)).foregroundColor(Ct.textSoft).multilineTextAlignment(.center).fixedSize(horizontal: false, vertical: true)
            Button("Add songs…") { picking = true }.buttonStyle(CtButtonStyle()).padding(.top, 4)
        }
        .padding(24)
        .frame(maxWidth: .infinity, maxHeight: .infinity)
        .background(RoundedRectangle(cornerRadius: 18, style: .continuous).fill(Color.white.opacity(0.025)))
        .overlay(RoundedRectangle(cornerRadius: 18, style: .continuous).stroke(Color.white.opacity(0.12), lineWidth: 1))
    }

    // ---- hosting: a friend's music plays now

    private var friendPlays: some View {
        HStack(spacing: 10) {
            CoverArt(image: music.friendCovers[s.djNow.cover].flatMap { UIImage(others: $0) }, size: 40, radius: 8)
            VStack(alignment: .leading, spacing: 1) {
                Text("Now playing · \(s.djName)").font(Ct.font(11, .heavy)).foregroundColor(Ct.headingSoft)
                Text(s.djNow.title.isEmpty ? "Music" : s.djNow.title).font(Ct.font(14, .semibold)).foregroundColor(Ct.text).lineLimit(1)
                if !s.djNow.artist.isEmpty { Text(s.djNow.artist).font(Ct.font(12)).foregroundColor(Ct.textSoft).lineLimit(1) }
            }
            Spacer(minLength: 0)
            MusicBars(playing: s.djNow.playing)
        }
        .padding(10)
        .background(RoundedRectangle(cornerRadius: 14, style: .continuous).fill(Color.white.opacity(0.06)))
    }

    // ---- what friends may do, and stopping

    private var footer: some View {
        VStack(spacing: 8) {
            if !s.may {
                Text("The host lets friends play music to the room in Music…; it is off now.")
                    .font(Ct.font(12)).foregroundColor(Ct.wait).multilineTextAlignment(.center).fixedSize(horizontal: false, vertical: true)
            } else if !s.list.isEmpty {
                Text(music.hosting ? (s.guestsControl ? "Your friends can play, pause and skip too."
                                                      : "Only you play, pause and skip it. Music… in the room lets friends do it too.")
                                   : "While yours plays, only you play, pause and skip it. The host can take over.")
                    .font(Ct.font(12)).foregroundColor(Ct.textDim).multilineTextAlignment(.center).fixedSize(horizontal: false, vertical: true)
            }
            if s.on {
                Button(music.hosting ? "Stop the music" : "Stop playing your music") { music.stop() }
                    .buttonStyle(CtButtonStyle(primary: false))
            }
        }
    }
}
