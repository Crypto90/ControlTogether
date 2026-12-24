// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// "This device": ReplayKit's broadcast extension, which gets the whole screen and sound while the
// sharing runs, also over other apps. It is the host (ct_host_share_device): it reads what the app
// set up (Shared/ShareChannel.swift), encodes the screen (ScreenEncoder), hands on the apps' sound
// and the microphone, writes the room's state and chat for the app and does what the app asks.
// Friends' voices are not played: an extension has no speaker of its own.

import CoreMedia
import CTCore
import Foundation
import ReplayKit
import UIKit
import UserNotifications

final class SampleHandler: RPBroadcastSampleHandler {
    private let lock = NSLock()
    // With `lock` (never taken in a callback of the core's: those may come while it is held)
    private var host: OpaquePointer?
    private var ended = false
    private var commandWatch: DarwinWatch?
    /// The app's Sound: No sound (the device's own sound stays out; voices still go), with `lock`.
    private var noSound = false
    /// The microphone: heard yet (switched on in the system's sheet), talking, muted.
    private var micSeen = false
    private var talk = false
    private var muted = false
    /**
     * The voice chat with the app (Shared/VoiceLink.swift): friends' voices go there, where they play
     * as a call, and the microphone comes from there, the call's echo taken out (systemUptime of
     * its last sound: while it comes, the broadcast's own microphone is not used).
     */
    private var link: VoiceLink? // with linkLock, which the core's callbacks may take
    private let linkLock = NSLock()
    private var appMicAt = 0.0

    private let appSound = SoundReader()
    private let micSound = SoundReader()
    // On `files`:
    private let files = DispatchQueue(label: "ct.share.files")
    private var state: [String: Any] = [:]
    private var chat: [[String: Any]] = []
    private var running = true
    private var problem = ""
    private var relayProblem = ""
    private var isPublic = false
    /// Pictures a second, as the app's Settings › This device says.
    private var fps = 30
    /// The app's streamer mode: no picture of the screen for the list of public rooms.
    private var streamer = false
    private var lastCommand: Int64 = 0
    private var heartbeat: DispatchSourceTimer?
    /// A public room's pictures in the list (RoomPictures): how often it takes one of the screen, and the players'.
    private var previewMs = 0
    private var nextPicture = 0.0
    private let faces = RoomFaces()
    /// The chat's read marks, reactions and deleted messages (the core's JSON), and what each guest's line shows.
    private var marks = ""
    private var guestItems = UInt32(CT_GUEST_DEFAULT)
    // With `encoderLock`
    private let encoderLock = NSLock()
    private var encoder: ScreenEncoder?

    private static func of(_ user: UnsafeMutableRawPointer?) -> SampleHandler? {
        user.map { Unmanaged<SampleHandler>.fromOpaque($0).takeUnretainedValue() }
    }

    override func broadcastStarted(withSetupInfo setupInfo: [String: NSObject]?) {
        guard ShareChannel.folder != nil else {
            end("This copy of ControlTogether cannot share its screen: it is signed without its app group.")
            return
        }
        guard let setup = ShareChannel.read(ShareChannel.setupFile) as? [String: Any] else {
            end("Open ControlTogether and choose Share this device first.")
            return
        }
        let voices = VoiceLink(own: VoiceLink.extensionSocket, peer: VoiceLink.appSocket)
        // Our webcam from the app (while it is in front: iOS lets no app use the camera behind another)
        voices?.onPicture = { [weak self] kind, _, jpeg in
            guard let self, kind == VoiceLink.kindOwnCam else { return }
            self.withHost { h in jpeg.withUnsafeBytes { ct_host_cam(h, $0.bindMemory(to: UInt8.self).baseAddress, jpeg.count) } }
        }
        voices?.onPacket = { [weak self] kind, _, channels, rate, samples in
            guard let self, kind == VoiceLink.kindMic, channels == 1, let base = samples.baseAddress else { return }
            self.lock.lock()
            self.appMicAt = ProcessInfo.processInfo.systemUptime
            self.lock.unlock()
            self.withHost { ct_host_mic($0, base, samples.count, Int32(rate)) }
        }
        linkLock.lock()
        link = voices
        linkLock.unlock()
        let screen = UIScreen.main.nativeBounds.size
        // The app's Settings › This device: the picture's width, frame rate and bit rate
        let high = max(368, min(2160, setup["height"] as? Int ?? 720))
        fps = (setup["fps"] as? Int ?? 30) >= 60 ? 60 : 30
        streamer = setup["streamer"] as? Bool ?? false
        noSound = (setup["sound"] as? String ?? "") == "none"
        let kbps = max(1000, min(100_000, setup["kbps"] as? Int ?? 5000))
        let size = ScreenEncoder.size(screen: screen, high: high)
        let encoder = ScreenEncoder(width: size.0, height: size.1, fps: fps, bitRate: kbps * 1000)
        encoder.onOutput = { [weak self] data, count in self?.withHost { ct_host_device_video($0, data, count) } }
        encoderLock.lock()
        self.encoder = encoder
        encoderLock.unlock()

        let room = setup["room"] as? String ?? "{}"
        let listed = (try? JSONSerialization.jsonObject(with: Data(room.utf8)) as? [String: Any])?["public"] as? Bool ?? false
        let items = UInt32(setup["guestItems"] as? Int ?? Int(CT_GUEST_DEFAULT))
        files.async { [self] in
            isPublic = listed
            guestItems = items
            ShareChannel.remove(ShareChannel.chatFile)
            // Commands already there are an earlier sharing's
            lastCommand = newestCommand()
            writeState(tell: true)
            let beat = DispatchSource.makeTimerSource(queue: files)
            beat.schedule(deadline: .now() + 1, repeating: 1)
            beat.setEventHandler { [weak self] in
                self?.writeState(tell: false) // the app sees by its time that the sharing still runs
                self?.applyCommands()
                self?.roomPicture()
            }
            beat.resume()
            heartbeat = beat
        }
        let watch = DarwinWatch(ShareChannel.commandNote) { [weak self] in
            self?.files.async { self?.applyCommands() }
        }
        lock.lock()
        commandWatch = watch
        lock.unlock()
        Thread.detachNewThread { [self] in open(setup, room: room, size: size) }
    }

    /// The host: made, set up as the app said, started, sharing the screen.
    private func open(_ setup: [String: Any], room: String, size: (Int, Int)) {
        let name = setup["name"] as? String ?? "Player"
        let avatar = (setup["avatar"] as? String).flatMap { Data(base64Encoded: $0) } ?? Data()
        let policy = Int32(setup["policy"] as? Int ?? 2)
        let relay = Int32(setup["relay"] as? Int ?? 0)
        var cb = ct_callbacks()
        cb.user = Unmanaged.passUnretained(self).toOpaque()
        cb.http_post = HostNet.post
        cb.state = { user, json in
            guard let json, let data = String(cString: json).data(using: .utf8),
                  let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any] else { return }
            SampleHandler.of(user)?.stateCame(o)
        }
        cb.chat = { user, json in
            guard let json, let data = String(cString: json).data(using: .utf8),
                  let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any] else { return }
            SampleHandler.of(user)?.chatCame(o)
        }
        cb.keyframe = { user in SampleHandler.of(user)?.currentEncoder()?.forceKeyFrame() }
        // Who read how far, reactions, deleted messages: for the app's chat
        cb.marks = { user, json in
            guard let json, let s = SampleHandler.of(user) else { return }
            let text = String(cString: json)
            s.files.async {
                s.marks = text
                s.writeState(tell: true)
            }
        }
        // Friends' webcams to the app, which shows them
        cb.cam = { user, slot, jpeg, size in
            guard let jpeg, size > 0, let s = SampleHandler.of(user) else { return }
            s.linkLock.lock()
            let l = s.link
            s.linkLock.unlock()
            l?.send(kind: VoiceLink.kindCam, slot: UInt8(truncatingIfNeeded: slot), picture: Data(bytes: jpeg, count: size))
        }
        // Friends' voices, decoded, to the app that plays them
        cb.audio = { user, stream, pcm, frames, channels, rate in
            guard let pcm, stream >= Int32(CT_STREAM_VOICE), let s = SampleHandler.of(user) else { return }
            s.linkLock.lock()
            let l = s.link
            s.linkLock.unlock()
            l?.send(kind: VoiceLink.kindVoice, slot: UInt8(truncatingIfNeeded: stream - Int32(CT_STREAM_VOICE)),
                    channels: Int(channels), rate: Int(rate), pcm, frames: Int(frames))
        }
        cb.blob = { user, hash, data, size in
            guard let hash, let data, let s = SampleHandler.of(user) else { return }
            s.faces.blob(String(cString: hash), Data(bytes: data, count: size))
            s.files.async { if s.isPublic, let f = s.faces.again() { s.withHost { RoomPictures.sendFaces($0, f) } } }
        }
        // Somebody knocks while the app is behind another: a notification says it (the panel lets them in)
        cb.host_event = { _, json in
            guard let json, let data = String(cString: json).data(using: .utf8),
                  let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any], o["event"] as? String == "knock" else { return }
            SampleHandler.notifyKnock(o["name"] as? String ?? "", web: o["web"] as? Bool ?? false, more: o["more"] as? Int ?? 0)
        }
        var error = [CChar](repeating: 0, count: 256)
        // Seven friends at most, fifteen with a relay; as many as the Host page chose
        let most = relay != 0 ? 15 : 7
        let guests = Int32(min(most, max(1, setup["maxGuests"] as? Int ?? most)))
        let made = avatar.withUnsafeBytes {
            ct_host_new(name, avatar.isEmpty ? nil : $0.bindMemory(to: UInt8.self).baseAddress, avatar.count, guests, policy,
                        &cb, &error, error.count)
        }
        guard let h = made else {
            end("Sharing could not start here.")
            return
        }
        _ = ct_host_set_network(h, (setup["meet"] as? Bool ?? true) ? 1 : 0, setup["stun"] as? String ?? "")
        // One's own meeting point, list of rooms and page (the app's Settings › Network & invites)
        _ = ct_host_set_servers(h, setup["meetServer"] as? String ?? "", setup["roomsServer"] as? String ?? "", setup["pageServer"] as? String ?? "")
        _ = ct_host_set_web(h, (setup["web"] as? Bool ?? true) ? 1 : 0)
        var relayWhy = ""
        if relay != 0 {
            var why = [CChar](repeating: 0, count: 256)
            if ct_host_set_relay(h, relay, setup["relayKey"] as? String ?? "", &why, why.count) == 0 {
                // Shared without the relay then, and said so
                relayWhy = String(cString: why)
                _ = ct_host_set_relay(h, 0, nil, nil, 0)
            }
        }
        ct_host_set_room(h, room)
        if let key = setup["supporter"] as? String, !key.isEmpty {
            ct_host_set_supporter(h, key)
            // The supporter's room link, kept pointing at this sharing
            if let link = setup["roomLink"] as? String, !link.isEmpty { ct_host_set_room_link(h, link, setup["roomLinkSpelling"] as? String ?? "") }
        }
        // One's controller in front of the cover in the list (as HostShare in the app): a bought skin with its proof,
        // signed for the room with the installation's key the app handed over
        if let pad = setup["pad"] as? [String: Any], let kind = pad["kind"] as? String {
            let shape = pad["shape"] as? String ?? "ds"
            if kind == "skin" {
                let proof = setup["padProof"] as? String ?? ""
                if let seed = (setup["padSeed"] as? String).flatMap({ Data(base64Encoded: $0) }), seed.count == 32, !proof.isEmpty {
                    seed.withUnsafeBytes { ct_host_set_pad(h, 2, pad["id"] as? String ?? "", "", shape, proof, $0.bindMemory(to: UInt8.self).baseAddress) }
                } else {
                    ct_host_set_pad(h, 2, pad["id"] as? String ?? "", "", shape, "", nil)
                }
            } else if kind == "colour" {
                ct_host_set_pad(h, 1, pad["colour"] as? String ?? "", pad["own"] as? String ?? "", shape, "", nil)
            }
        }
        // The Network page's ports, address and UPnP, and the live picture in the list (HostShare.wayIn and roomSetup in the app)
        if ct_host_set_ports(h, Int32(setup["port"] as? Int ?? 0), Int32(setup["webPort"] as? Int ?? 0)) == 0 { _ = ct_host_set_ports(h, 0, 0) }
        ct_host_set_public_address(h, setup["address"] as? String ?? "")
        ct_host_set_upnp(h, (setup["upnp"] as? Bool ?? true) ? 1 : 0)
        ct_host_set_room_preview(h, (setup["preview"] as? Bool ?? true) ? 1 : 0)
        var invite = [CChar](repeating: 0, count: 2048)
        var why = [CChar](repeating: 0, count: 256)
        var started = ct_host_start(h, HostNet.localAddress(), &invite, invite.count, &why, why.count) != 0
        // The UDP port of Settings › Hosting is taken here (another app has it): any free one then
        if !started && (setup["port"] as? Int ?? 0) != 0 && ct_host_set_ports(h, 0, 0) != 0 {
            started = ct_host_start(h, HostNet.localAddress(), &invite, invite.count, &why, why.count) != 0
        }
        guard started else {
            let reason = String(cString: why)
            ct_host_free(h)
            end(reason.isEmpty ? "Sharing could not start here." : reason)
            return
        }
        lock.lock()
        if ended {
            lock.unlock()
            ct_host_free(h)
            return
        }
        host = h
        lock.unlock()
        ct_host_share_device(h, Int32(size.0), Int32(size.1), Int32(fps))
        // The viewer queue's settings as the app keeps them, so that its screen shows them before it is on
        if let queue = setup["queue"] as? String, !queue.isEmpty { ct_host_queue_set(h, queue) }
        currentEncoder()?.forceKeyFrame()
        files.async { [self] in
            relayProblem = relayWhy
            writeState(tell: true)
        }
    }

    override func broadcastResumed() {
        currentEncoder()?.forceKeyFrame()
    }

    private func currentEncoder() -> ScreenEncoder? {
        encoderLock.lock()
        defer { encoderLock.unlock() }
        return encoder
    }

    override func broadcastFinished() {
        close()
    }

    override func processSampleBuffer(_ sampleBuffer: CMSampleBuffer, with sampleBufferType: RPSampleBufferType) {
        switch sampleBufferType {
        case .video:
            guard let pixels = CMSampleBufferGetImageBuffer(sampleBuffer) else { return }
            let value = CMGetAttachment(sampleBuffer, key: RPVideoSampleOrientationKey as CFString, attachmentModeOut: nil) as? NSNumber
            let orientation = value.flatMap { CGImagePropertyOrientation(rawValue: $0.uint32Value) } ?? .up
            currentEncoder()?.push(pixels, orientation: orientation)
        case .audioApp:
            // The app's room panel may have said No sound
            lock.lock()
            let quiet = noSound
            lock.unlock()
            if quiet { return }
            guard let got = appSound.read(sampleBuffer, mono: false) else { return }
            appSound.samples.withUnsafeBufferPointer { pcm in
                withHost { ct_host_device_audio($0, pcm.baseAddress, got.frames, Int32(got.channels), Int32(got.rate)) }
            }
        case .audioMic:
            guard let got = micSound.read(sampleBuffer, mono: true) else { return }
            lock.lock()
            // The app's microphone (the call's, its echo taken out) goes instead while it comes
            if ProcessInfo.processInfo.systemUptime - appMicAt < 1 {
                lock.unlock()
                return
            }
            let first = !micSeen && host != nil
            if first {
                micSeen = true
                if let h = host { ct_host_set_mic(h, talk ? 1 : 0, muted ? 1 : 0) }
            }
            lock.unlock()
            if first { files.async { [self] in writeState(tell: true) } }
            micSound.samples.withUnsafeBufferPointer { pcm in
                withHost { ct_host_mic($0, pcm.baseAddress, got.frames, Int32(got.rate)) }
            }
        @unknown default:
            break
        }
    }

    private func withHost(_ body: (OpaquePointer) -> Void) {
        lock.lock()
        defer { lock.unlock() }
        if let h = host, !ended { body(h) }
    }

    // ---- what the app sees

    private func stateCame(_ o: [String: Any]) {
        files.async { [self] in
            state = o
            // The project's relay is gone, and the room is private since: it does not go back on the list by itself
            if o["madePrivate"] as? Bool ?? false { isPublic = false }
            writeState(tell: true)
            let ms = o["previewMs"] as? Int ?? 0
            if ms > 0 && previewMs <= 0 { nextPicture = ProcessInfo.processInfo.systemUptime + 1.5 }
            previewMs = ms
            if isPublic, let f = faces.players((o["players"] as? [[String: Any]] ?? []).map { $0["avatar"] as? String ?? "" }) {
                withHost { RoomPictures.sendFaces($0, f) }
            }
            // Nobody waits any more: the knock's notification goes
            if (o["pending"] as? [Any] ?? []).isEmpty {
                UNUserNotificationCenter.current().removeDeliveredNotifications(withIdentifiers: [SampleHandler.knockId])
            }
        }
    }

    private static let knockId = "net.gamernova.controltogether.share.knock"

    /// "Ann wants to join", "Ann and 3 more want to join", as the desktop's note on the game picture says it; the app's panel lets them in.
    private static func notifyKnock(_ name: String, web: Bool, more: Int) {
        let content = UNMutableNotificationContent()
        let who = name.isEmpty ? "Somebody" : name
        content.title = more > 0 ? "\(who) and \(more) more want to join" : "\(who) wants to join"
        content.body = (web && more == 0 ? "From a web browser. " : "") + "Open ControlTogether to let them in."
        content.sound = .default
        UNUserNotificationCenter.current().add(UNNotificationRequest(identifier: knockId, content: content, trigger: nil))
    }

    /// On `files`, every second: a picture of the screen as often as the list of public rooms takes one.
    private func roomPicture() {
        let now = ProcessInfo.processInfo.systemUptime
        // No picture of the screen for the list in the app's streamer mode, as the desktop's
        guard isPublic, previewMs > 0, !streamer, now >= nextPicture, let image = currentEncoder()?.lastImage() else { return }
        nextPicture = now + Double(max(previewMs, 15000)) / 1000
        if let jpeg = RoomPictures.jpeg(image, width: 640, height: 360, most: 48 * 1024) {
            withHost { RoomPictures.sendPicture($0, jpeg) }
        }
    }

    private func chatCame(_ o: [String: Any]) {
        files.async { [self] in
            let seq = o["seq"] as? Int ?? 0
            chat = Array((chat.filter { ($0["seq"] as? Int ?? -1) != seq } + [o]).suffix(100))
            ShareChannel.write(chat, to: ShareChannel.chatFile)
            ShareChannel.post(ShareChannel.stateNote)
        }
    }

    /// On `files`: the state for the app, with the time (while it is recent, the sharing runs).
    private func writeState(tell: Bool) {
        lock.lock()
        let mic: [String: Any] = ["micSeen": micSeen || appMicAt > 0, "talking": talk, "muted": muted]
        lock.unlock()
        var o: [String: Any] = ["host": state, "running": running, "time": Date().timeIntervalSince1970, "problem": problem,
                                "relayProblem": relayProblem, "public": isPublic]
        o.merge(mic) { a, _ in a }
        // The chat's marks, and each guest's statistics (the heartbeat writes them every second)
        o["marks"] = marks
        let items = guestItems
        withHost { h in
            let need = ct_host_guest_stats_json(h, items, nil, 0)
            var out = [CChar](repeating: 0, count: max(need, 2))
            _ = ct_host_guest_stats_json(h, items, &out, out.count)
            o["stats"] = String(cString: out)
        }
        ShareChannel.write(o, to: ShareChannel.stateFile)
        if tell { ShareChannel.post(ShareChannel.stateNote) }
    }

    // ---- what the app asks

    private func newestCommand() -> Int64 {
        guard let o = ShareChannel.read(ShareChannel.commandsFile) as? [String: Any], let list = o["list"] as? [[String: Any]] else { return 0 }
        return list.map { ($0["seq"] as? NSNumber)?.int64Value ?? 0 }.max() ?? 0
    }

    /// On `files`: the commands the app wrote since the last.
    private func applyCommands() {
        guard running, let o = ShareChannel.read(ShareChannel.commandsFile) as? [String: Any],
              let list = o["list"] as? [[String: Any]] else { return }
        for c in list {
            let seq = (c["seq"] as? NSNumber)?.int64Value ?? 0
            guard seq > lastCommand else { continue }
            lastCommand = seq
            switch c["do"] as? String ?? "" {
            case "admit":
                let id = c["id"] as? String ?? ""
                let allow: Int32 = (c["allow"] as? Bool ?? false) ? 1 : 0
                withHost { ct_host_admit($0, id, allow) }
            case "kick":
                let slot = Int32(c["slot"] as? Int ?? 0)
                withHost { ct_host_kick($0, slot) }
            case "lock":
                let on: Int32 = (c["on"] as? Bool ?? false) ? 1 : 0
                withHost { ct_host_lock($0, on) }
            // Room controls: Mute for everybody, Remove and block, Room size, New invite, End for everyone
            case "silence":
                let slot = Int32(c["slot"] as? Int ?? 0)
                let on: Int32 = (c["on"] as? Bool ?? false) ? 1 : 0
                withHost { ct_host_set_silenced($0, slot, on) }
            case "block":
                let slot = Int32(c["slot"] as? Int ?? 0)
                withHost { ct_host_block($0, slot) }
            case "policy":
                let p = Int32(c["policy"] as? Int ?? 2)
                withHost { ct_host_set_join_policy($0, p) }
            case "maxGuests":
                let n = Int32(c["n"] as? Int ?? 7)
                withHost { _ = ct_host_set_max_guests($0, n) }
            case "newInvite":
                withHost { ct_host_new_invite($0) }
            case "startOver":
                withHost { ct_host_start_over($0) }
                chat = []
                ShareChannel.write(chat, to: ShareChannel.chatFile)
            case "chat":
                // With its link's preview where the app made one; the :shortcodes: become emoji in the core
                let text = c["text"] as? String ?? ""
                let jpeg = (c["jpeg"] as? String).flatMap { Data(base64Encoded: $0) } ?? Data()
                let reply = UInt32(max(0, c["reply"] as? Int ?? 0))
                if !text.isEmpty {
                    withHost { h in
                        jpeg.withUnsafeBytes { raw in
                            _ = ct_host_chat_embed(h, text, reply, c["url"] as? String ?? "", c["site"] as? String ?? "",
                                                   c["title"] as? String ?? "", c["description"] as? String ?? "",
                                                   jpeg.isEmpty ? nil : raw.bindMemory(to: UInt8.self).baseAddress, jpeg.count)
                        }
                    }
                }
            case "react":
                let seq = UInt32(max(0, c["seq"] as? Int ?? 0))
                let emoji = c["emoji"] as? String ?? ""
                let on: Int32 = (c["on"] as? Bool ?? false) ? 1 : 0
                if seq > 0 && !emoji.isEmpty { withHost { ct_host_react($0, seq, emoji, on) } }
            case "delete":
                let seq = UInt32(max(0, c["seq"] as? Int ?? 0))
                if seq > 0 { withHost { ct_host_chat_delete($0, seq) } }
            case "read":
                let seq = UInt32(max(0, c["seq"] as? Int ?? 0))
                if seq > 0 { withHost { ct_host_chat_read($0, seq) } }
            // Sharing: the bit rate (kbit/s) and whether the device's sound goes too, from now on
            case "bitrate":
                let kbps = max(1000, min(100_000, c["kbps"] as? Int ?? 5000))
                currentEncoder()?.setBitRate(kbps * 1000)
            case "sound":
                lock.lock()
                noSound = (c["from"] as? String ?? "") == "none"
                lock.unlock()
            case "camera":
                let on = c["on"] as? Bool ?? false
                lock.lock()
                if let h = host, !ended { ct_host_set_camera(h, on ? 1 : 0) }
                lock.unlock()
            case "mic":
                lock.lock()
                talk = c["open"] as? Bool ?? talk
                muted = c["muted"] as? Bool ?? muted
                if let h = host, !ended { ct_host_set_mic(h, talk ? 1 : 0, muted ? 1 : 0) }
                lock.unlock()
                writeState(tell: true)
            // The viewer queue (docs/viewer-queue.md): on with the app's settings or off, how it works, the rounds,
            // each viewer's rights; and the player menu's webcam and chat passed on or not
            case "queueOn":
                let on = c["on"] as? Bool ?? false
                let settings = c["settings"] as? String ?? ""
                withHost { h in
                    if on && !settings.isEmpty { ct_host_queue_set(h, settings) }
                    ct_host_queue_on(h, on ? 1 : 0)
                }
            case "queueSet":
                let json = c["json"] as? String ?? ""
                if !json.isEmpty { withHost { ct_host_queue_set($0, json) } }
            case "queueRoundOver":
                withHost { ct_host_queue_round_over($0) }
            case "queueKeepRound":
                withHost { ct_host_queue_keep_round($0) }
            case "queueRemove":
                let entry = c["entry"] as? String ?? ""
                if !entry.isEmpty { withHost { ct_host_queue_remove($0, entry) } }
            case "queueOwn":
                let entry = c["entry"] as? String ?? ""
                let which = Int32(c["which"] as? Int ?? 0)
                let on: Int32 = (c["on"] as? Bool ?? false) ? 1 : 0
                if !entry.isEmpty { withHost { ct_host_queue_own($0, entry, which, on) } }
            // A guest runs the queue for their stream (the player menu), or the host again (0)
            case "queueManager":
                let slot = Int32(c["slot"] as? Int ?? 0)
                withHost { ct_host_queue_manager($0, slot) }
            case "camBlocked":
                let slot = Int32(c["slot"] as? Int ?? 0)
                let on: Int32 = (c["on"] as? Bool ?? false) ? 1 : 0
                withHost { ct_host_set_cam_blocked($0, slot, on) }
            case "chatBlocked":
                let slot = Int32(c["slot"] as? Int ?? 0)
                let on: Int32 = (c["on"] as? Bool ?? false) ? 1 : 0
                withHost { ct_host_set_chat_blocked($0, slot, on) }
            case "stop":
                // Not on `files`: closing writes the last state there
                DispatchQueue.global().async { [self] in end("Sharing ended.") }
                return
            default:
                break
            }
        }
    }

    // ---- the end

    /// Stops sharing and ends the broadcast with `why` (iOS shows it).
    private func end(_ why: String) {
        close(problem: why == "Sharing ended." ? "" : why)
        finishBroadcastWithError(NSError(domain: "net.gamernova.controltogether.share", code: 1,
                                         userInfo: [NSLocalizedDescriptionKey: why]))
    }

    /// Frees the host (friends hear the end; the room leaves the list) and tells the app. Not on `files`.
    private func close(problem why: String = "") {
        lock.lock()
        if ended {
            lock.unlock()
            return
        }
        ended = true
        let h = host
        host = nil
        commandWatch = nil
        lock.unlock()
        linkLock.lock()
        let voices = link
        link = nil
        linkLock.unlock()
        voices?.close()
        encoderLock.lock()
        let e = encoder
        encoder = nil
        encoderLock.unlock()
        e?.stop()
        if let h {
            // At most a few seconds: the extension is gone soon after
            let done = DispatchSemaphore(value: 0)
            DispatchQueue.global().async {
                ct_host_free(h)
                done.signal()
            }
            _ = done.wait(timeout: .now() + 4)
        }
        files.sync {
            heartbeat?.cancel()
            heartbeat = nil
            running = false
            problem = why
            writeState(tell: true)
        }
    }
}
