// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Sharing this device's own screen ("This device"): iOS lets only a broadcast extension see the
// whole screen, so the host runs there (Broadcast/SampleHandler.swift). The app writes what it is
// to do (the setup), opens iOS's window that starts it, shows the room from the state it writes,
// and sends it the panel's commands (Shared/ShareChannel.swift).

import AVFoundation
import CTCore
import ReplayKit
import SwiftUI
import UIKit
import UserNotifications

final class DeviceShare: ObservableObject {
    /// The room, while this device is shared.
    @Published private(set) var host: HostShare?
    /// Why the last start or sharing ended with a problem.
    @Published private(set) var problem = ""
    /// Set up, waiting for iOS's window: the start page says how to go on.
    @Published private(set) var asking = false
    /// Counts up to open iOS's window (BroadcastPicker).
    @Published private(set) var pickerTap = 0
    private var watch: DarwinWatch?
    private var timer: Timer?
    private var commands: [[String: Any]] = []
    /// The commands' numbers: from the time, so that they are always newer than an earlier sharing's.
    private var seq = Int64(Date().timeIntervalSince1970 * 1000)
    private var askedAt = 0.0
    /**
     * The voice chat while this device is shared, as voice apps that share a screen do it: friends'
     * voices (from the extension) play here as a call, and the microphone goes from here to the
     * extension with the system's echo cancellation. The call also keeps this app running behind the game.
     */
    private var link: VoiceLink?
    private var voices: AudioOut?
    /// The Voices volume of Settings, 0...1.
    var voiceVolume: () -> Float = { 1 }
    /// What the host is told (a friend's doing, its own turn), and the session's card for friends (nil: it ended).
    var onNotice: ((String) -> Void)?
    var onCard: (([String: Any]?) -> Void)?

    /// Whether this copy can share its screen: it is signed with its app group.
    var possible: Bool { ShareChannel.folder != nil }

    init() {
        watch = DarwinWatch(ShareChannel.stateNote) { [weak self] in self?.refresh() }
        // Also without a note (one missed while the app was away): the state's time says whether it still runs
        timer = Timer.scheduledTimer(withTimeInterval: 2, repeats: true) { [weak self] _ in self?.refresh() }
        refresh()
    }

    /// Writes what the extension is to do, then opens iOS's window that starts it.
    func ask(_ setup: [String: Any]) {
        guard possible else { return }
        commands = []
        ShareChannel.remove(ShareChannel.commandsFile)
        guard ShareChannel.write(setup, to: ShareChannel.setupFile) else {
            problem = "Sharing could not start here."
            return
        }
        problem = ""
        asking = true
        askedAt = Date().timeIntervalSince1970
        // The microphone first (the voice chat as a call, with its echo taken out), notifications once
        // (somebody knocks while the app is behind the game), then iOS's window that starts the
        // broadcast, after the setup's card has gone
        AVAudioSession.sharedInstance().requestRecordPermission { _ in
            UNUserNotificationCenter.current().getNotificationSettings { s in
                let go = { DispatchQueue.main.asyncAfter(deadline: .now() + 0.4) { [weak self] in self?.pickerTap += 1 } }
                guard s.authorizationStatus == .notDetermined else { return go() }
                UNUserNotificationCenter.current().requestAuthorization(options: [.alert, .sound]) { _, _ in go() }
            }
        }
    }

    /// The call starts with the sharing (the app is still in front then), and ends with it.
    private func startVoices() {
        guard link == nil, let l = VoiceLink(own: VoiceLink.appSocket, peer: VoiceLink.extensionSocket) else { return }
        let out = AudioOut()
        out.voiceCall = true
        out.setVolumes(game: 1, voices: voiceVolume(), music: 1)
        out.onMic = { [weak l] pcm, frames, rate in
            l?.send(kind: VoiceLink.kindMic, slot: 0, channels: 1, rate: rate, pcm, frames: frames)
        }
        // Friends' webcams, from the extension
        l.onPicture = { [weak self] kind, slot, jpeg in
            guard kind == VoiceLink.kindCam else { return }
            DispatchQueue.main.async { self?.host?.camCame(Int(slot), jpeg) }
        }
        l.onPacket = { [weak out, weak self] kind, slot, channels, rate, samples in
            guard kind == VoiceLink.kindVoice, channels > 0, let base = samples.baseAddress else { return }
            if self?.isMutedHere(Int(slot)) == true { return } // Mute %1 for me
            out?.play(stream: Int32(CT_STREAM_VOICE) + Int32(slot), base, frames: samples.count / channels, channels: channels, rate: Double(rate))
        }
        out.keepRunning()
        link = l
        voices = out
    }

    private func stopVoices() {
        link?.close()
        link = nil
        voices?.stop()
        voices = nil
    }

    /// Any thread: whether the room's panel says not to play this friend's voice here (Mute %1 for me).
    private let hostLock = NSLock()
    private weak var hostForVoices: HostShare?
    private func isMutedHere(_ slot: Int) -> Bool {
        hostLock.lock()
        let h = hostForVoices
        hostLock.unlock()
        return h?.isMutedHere(slot) ?? false
    }

    /// Our webcam's picture, to the extension (which sends it to the friends while the camera is on).
    func sendOwnCam(_ jpeg: Data) {
        link?.send(kind: VoiceLink.kindOwnCam, slot: 0, picture: jpeg)
    }

    /// The panel's Talk and Mute: the microphone's sound goes to the friends or not.
    func microphone(_ on: Bool) {
        voices?.microphone(on)
    }

    /// What the extension wrote: the room while it runs (its time is recent), else why it ended.
    func refresh() {
        guard let o = ShareChannel.read(ShareChannel.stateFile) as? [String: Any] else {
            if host != nil {
                host = nil
                stopVoices()
                onCard?(nil)
            }
            return
        }
        let running = o["running"] as? Bool ?? false
        let time = o["time"] as? Double ?? 0
        if running && Date().timeIntervalSince1970 - time < 6 {
            let h = host ?? HostShare(remote: self)
            if host == nil {
                // What Share with friends chose, for the card friends see
                if let setup = ShareChannel.read(ShareChannel.setupFile) as? [String: Any] {
                    h.remember(choice: ShareChoice(policy: setup["policy"] as? Int ?? 2, isPublic: false, room: setup["room"] as? String ?? "{}"))
                }
                h.onNotice = { [weak self] line in self?.onNotice?(line) }
                h.onCard = { [weak self] card in self?.onCard?(card) }
            }
            h.applyRemote(o, chat: ShareChannel.read(ShareChannel.chatFile) as? [[String: Any]] ?? [])
            if host == nil {
                host = h
                hostLock.lock()
                hostForVoices = h
                hostLock.unlock()
                asking = false
                problem = ""
                startVoices()
            }
        } else {
            if host != nil {
                host = nil
                stopVoices()
                onCard?(nil)
            }
            // A problem of this start (not of an earlier one) is shown on the start page
            let why = HostShare.plain(o["problem"] as? String ?? "")
            if !running && !why.isEmpty && time >= askedAt && askedAt > 0 && why != problem {
                problem = why
                asking = false
            }
        }
    }

    /// One command for the extension: admit, kick, lock, chat, react, delete, read, mic, stop.
    func send(_ command: [String: Any]) {
        seq += 1
        var c = command
        c["seq"] = NSNumber(value: seq)
        // A chat's picture goes once: the older commands keep their words only
        commands = Array((commands.map { var o = $0; o["jpeg"] = nil; return o } + [c]).suffix(40))
        ShareChannel.write(["list": commands], to: ShareChannel.commandsFile)
        ShareChannel.post(ShareChannel.commandNote)
    }
}

/// iOS's own button that starts the broadcast (only it can): shown, and pressed for the user each
/// time `tap` counts up.
struct BroadcastPicker: UIViewRepresentable {
    let tap: Int

    final class Coordinator {
        var tapped: Int
        init(_ tapped: Int) { self.tapped = tapped }
    }

    func makeCoordinator() -> Coordinator { Coordinator(tap) }

    func makeUIView(context: Context) -> RPSystemBroadcastPickerView {
        let v = RPSystemBroadcastPickerView(frame: CGRect(x: 0, y: 0, width: 44, height: 44))
        v.preferredExtension = ShareChannel.extensionId
        v.showsMicrophoneButton = true
        v.tintColor = .white
        return v
    }

    func updateUIView(_ v: RPSystemBroadcastPickerView, context: Context) {
        guard tap != context.coordinator.tapped else { return }
        context.coordinator.tapped = tap
        for case let button as UIButton in v.subviews { button.sendActions(for: .allTouchEvents) }
    }
}

/// This device, on the start page: Share this device, or the room while it is shared.
struct DeviceShareSection: View {
    @ObservedObject var share: DeviceShare
    let setup: () -> Void

    var body: some View {
        if let h = share.host {
            VStack(spacing: 12) {
                HostCams(host: h).frame(maxWidth: .infinity, alignment: .trailing)
                HostPanel(host: h, embedded: true, stop: { h.stopRemote() })
            }
        } else {
            CtCard {
                Text("This device").font(Ct.font(17, .bold)).foregroundColor(Ct.text)
                Text("Share this \(UIDevice.current.userInterfaceIdiom == .pad ? "iPad" : "iPhone")'s screen and sound with friends, also while you are in another app. They watch, and you talk.")
                    .font(Ct.font(14)).foregroundColor(Ct.textSoft).padding(.top, 4).padding(.bottom, 12)
                    .fixedSize(horizontal: false, vertical: true)
                if !share.problem.isEmpty {
                    Text(share.problem).font(Ct.font(14)).foregroundColor(Ct.bad).padding(.bottom, 10)
                }
                HStack(spacing: 12) {
                    Button("Share this device") { setup() }.buttonStyle(CtButtonStyle()).disabled(!share.possible)
                    if share.asking {
                        // Made before it is pressed for the user (pickerTap counts up a moment later)
                        BroadcastPicker(tap: share.pickerTap)
                            .frame(width: 44, height: 44)
                            .background(Circle().fill(Ct.cardHigh))
                            .overlay(Circle().stroke(Ct.lineStrong, lineWidth: 1))
                    }
                }
                if share.asking {
                    Text("In iOS's window, choose Start Broadcast. If it did not open, press the round button.")
                        .font(Ct.font(12)).foregroundColor(Ct.textDim).padding(.top, 10).fixedSize(horizontal: false, vertical: true)
                } else if !share.possible {
                    Text("This copy of the app is signed without its app group, so it cannot share its screen.")
                        .font(Ct.font(12)).foregroundColor(Ct.textDim).padding(.top, 10).fixedSize(horizontal: false, vertical: true)
                }
            }
        }
    }
}
