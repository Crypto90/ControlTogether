// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Settings, as the desktop app's (gui/src/qml/SettingsView.qml): what they keep (AppSettings), and the
// window with its title bar, sidebar and pages (SettingsView; the pages' groups are in SettingsBody.swift
// and the files of their parts, the rows and controls in SettingsKit.swift). Each change is kept at once;
// sound and rumble change at once in a session too, the network from the next join on, hosting from the
// next sharing on.

import CTCore
import SwiftUI

/// What the settings keep (UserDefaults).
final class AppSettings {
    private let d = UserDefaults.standard

    init() {
        d.register(defaults: ["vol_game": 100, "vol_voice": 100, "vol_music": 80, "meet": true, "stun": "", "rumble_level": 3,
                              "host_web": true, "share_policy": 2, "share_device_policy": 2,
                              "chat_previews": true, "stats_level": 0, "stats_items": Int(CT_STATS_DEFAULT),
                              "share_preview": true, "host_system_buttons": true, "host_upnp": true, "host_port": 9410])
    }

    // ---- Hosting: the room's choices kept for the next sharing, and the desktop's Network page's

    /// Live picture in the list (a public room's picture of the game now and then).
    var sharePreview: Bool { get { d.bool(forKey: "share_preview") } set { d.set(newValue, forKey: "share_preview") } }
    /// PS and Share for guests.
    var hostSystemButtons: Bool { get { d.bool(forKey: "host_system_buttons") } set { d.set(newValue, forKey: "host_system_buttons") } }
    /// Last one out may rest it.
    var hostMaySleep: Bool { get { d.bool(forKey: "host_may_sleep") } set { d.set(newValue, forKey: "host_may_sleep") } }
    /// Room stays while it sleeps: friends can wake the console.
    var hostKeepRoomAsleep: Bool { get { d.bool(forKey: "host_keep_room_asleep") } set { d.set(newValue, forKey: "host_keep_room_asleep") } }
    /// Mouse and keyboard (a game computer): friends you allow use theirs in the game.
    var hostKeyMouse: Bool { get { d.bool(forKey: "host_key_mouse") } set { d.set(newValue, forKey: "host_key_mouse") } }
    /// Open the ports on the router by itself (UPnP), on at first as on the desktop.
    var hostUpnp: Bool { get { d.bool(forKey: "host_upnp") } set { d.set(newValue, forKey: "host_upnp") } }
    /// Own internet address ("" found by itself).
    var hostAddress: String { get { d.string(forKey: "host_address") ?? "" } set { d.set(newValue, forKey: "host_address") } }
    /// The UDP port (the desktop's 9410 at first; 0 any free one) and the one for browsers (0 the next one).
    var hostPort: Int { get { d.integer(forKey: "host_port") } set { d.set(newValue, forKey: "host_port") } }
    var hostWebPort: Int { get { d.integer(forKey: "host_web_port") } set { d.set(newValue, forKey: "host_web_port") } }

    // ---- The chat and the stream statistics (the desktop's Voice & webcam › Chat, Sound & Wi-Fi › Stream statistics)

    /// Preview links I post: this app opens the link once to make the preview.
    var chatPreviews: Bool { get { d.bool(forKey: "chat_previews") } set { d.set(newValue, forKey: "chat_previews") } }
    /// The statistics while playing: 0 off, 1 compact (one line of the chosen items), 2 detailed.
    var statsLevel: Int { get { d.integer(forKey: "stats_level") } set { d.set(max(0, min(2, newValue)), forKey: "stats_level") } }
    /// What the compact line shows: CT_STATS_* bits.
    var statsItems: Int { get { d.integer(forKey: "stats_items") } set { d.set(newValue, forKey: "stats_items") } }

    /// What this app cannot measure: a decoder's time (the system's display layer decodes), a game computer's encoder.
    static let statsSkipped = UInt32(CT_STATS_DECODE) | UInt32(CT_STATS_ENCODER)

    /// The compact line's items with the desktop's words: (bit, title, explaining line).
    static let statsChoices: [(bit: Int, title: String, text: String)] = {
        var out = [CChar](repeating: 0, count: 4096)
        _ = ct_stats_items(statsSkipped, &out, out.count)
        guard let data = String(cString: out).data(using: .utf8),
              let list = try? JSONSerialization.jsonObject(with: data) as? [[String: Any]] else { return [] }
        return list.map { (bit: $0["bit"] as? Int ?? 0, title: $0["title"] as? String ?? "", text: $0["text"] as? String ?? "") }
    }()

    // ---- Hosting: one's own music in the room (the desktop's Music… menu)

    /// Guests play music of their own to the room.
    var guestsPlayMusic: Bool { get { d.bool(forKey: "host_guests_play_music") } set { d.set(newValue, forKey: "host_guests_play_music") } }
    /// Guests play, pause and skip the host's music.
    var guestsControlMusic: Bool { get { d.bool(forKey: "host_guests_control_music") } set { d.set(newValue, forKey: "host_guests_control_music") } }

    var gameVolume: Int { get { d.integer(forKey: "vol_game") } set { d.set(newValue, forKey: "vol_game") } }
    var voiceVolume: Int { get { d.integer(forKey: "vol_voice") } set { d.set(newValue, forKey: "vol_voice") } }
    var musicVolume: Int { get { d.integer(forKey: "vol_music") } set { d.set(newValue, forKey: "vol_music") } }
    /// Network & invites: the meeting point, and the STUN server ("" the default, "off", or one's own).
    var meet: Bool { get { d.bool(forKey: "meet") } set { d.set(newValue, forKey: "meet") } }
    var stun: String { get { d.string(forKey: "stun") ?? "" } set { d.set(newValue, forKey: "stun") } }
    /// How strongly the controller rumbles: 0 off … 3 normal … 5 very strong (the desktop's levels).
    var rumbleLevel: Int { get { d.integer(forKey: "rumble_level") } set { d.set(max(0, min(5, newValue)), forKey: "rumble_level") } }

    static let rumbleNames = ["Off", "Very weak", "Weak", "Normal", "Strong", "Very strong"]

    // ---- Hosting: sharing one's console, game computer or this device

    /// Friends without the app join in their web browser.
    var hostWeb: Bool { get { d.bool(forKey: "host_web") } set { d.set(newValue, forKey: "host_web") } }
    /// The relay: 0 off, 1 the project's (for supporters), 2 one's own.
    var hostRelay: Int { get { d.integer(forKey: "host_relay") } set { d.set(newValue, forKey: "host_relay") } }
    /// One's own relay's link (controltogether-relay://…).
    var hostRelayLink: String { get { d.string(forKey: "host_relay_link") ?? "" } set { d.set(newValue, forKey: "host_relay_link") } }
    /// An access key for the project's relay; empty: the supporter key.
    var hostAccessKey: String { get { d.string(forKey: "host_access_key") ?? "" } set { d.set(newValue, forKey: "host_access_key") } }

    /// The relay as ct_host_set_relay takes it: its mode, and the key or the link.
    var relaySetup: (mode: Int32, key: String) {
        switch hostRelay {
        case 1 where ct_relay_offered() != 0:
            let access = hostAccessKey.trimmingCharacters(in: .whitespacesAndNewlines)
            return (1, access.isEmpty ? supporterKey : access)
        case 2:
            return (2, hostRelayLink.trimmingCharacters(in: .whitespacesAndNewlines))
        default:
            return (0, "")
        }
    }

    /// The supporter key while it is valid: the heart for everybody, and in Public rooms.
    var validSupporterKey: String {
        !supporterKey.isEmpty && (Self.checkSupporter(supporterKey)["valid"] as? Bool ?? false) ? supporterKey : ""
    }

    // Share with friends: the last choices (who gets in: 0 Join and play, 1 Join as viewers, 2 Ask to join)
    var sharePolicy: Int { get { d.integer(forKey: "share_policy") } set { d.set(newValue, forKey: "share_policy") } }
    var shareDevicePolicy: Int { get { d.integer(forKey: "share_device_policy") } set { d.set(newValue, forKey: "share_device_policy") } }
    var sharePublic: Bool { get { d.bool(forKey: "share_public") } set { d.set(newValue, forKey: "share_public") } }
    var shareTitle: String { get { d.string(forKey: "share_title") ?? "" } set { d.set(newValue, forKey: "share_title") } }
    var shareGame: String { get { d.string(forKey: "share_game") ?? "" } set { d.set(newValue, forKey: "share_game") } }
    var shareLang: String { get { d.string(forKey: "share_lang") ?? "" } set { d.set(newValue, forKey: "share_lang") } }

    // ---- Controller skins (looks.html says what is chosen; the app keeps what a session needs)

    var lookKind: Int { get { d.integer(forKey: "look_kind") } set { d.set(newValue, forKey: "look_kind") } }
    var lookColour: String { get { d.string(forKey: "look_colour") ?? "" } set { d.set(newValue, forKey: "look_colour") } }
    var lookColourDs4: String { get { d.string(forKey: "look_colour_ds4") ?? "" } set { d.set(newValue, forKey: "look_colour_ds4") } }
    var lookColourXb: String { get { d.string(forKey: "look_colour_xb") ?? "" } set { d.set(newValue, forKey: "look_colour_xb") } }
    var lookSkin: String { get { d.string(forKey: "look_skin") ?? "" } set { d.set(newValue, forKey: "look_skin") } }
    var lookSkinVersion: Int { get { d.integer(forKey: "look_skin_version") } set { d.set(newValue, forKey: "look_skin_version") } }
    /// The Controller shape: "" Automatic, "ds", "ds4" or "xb".
    var shape: String { get { d.string(forKey: "look_shape") ?? "" } set { d.set(newValue, forKey: "look_shape") } }
    var supporterKey: String { get { d.string(forKey: "supporter_key") ?? "" } set { d.set(newValue, forKey: "supporter_key") } }
    /// The looks server's proofs of what this installation bought, one per line.
    var proofs: String { get { d.string(forKey: "proofs") ?? "" } set { d.set(newValue, forKey: "proofs") } }
    /// One's nameplate as chosen on Controller skins ("" for none); shown only while one owns it (ownPlate()).
    var plate: String { get { d.string(forKey: "plate") ?? "" } set { d.set(newValue, forKey: "plate") } }

    /**
     * The nameplate friends and everybody in a session see (docs/controller-skins.md "Nameplates"): the
     * one chosen, while it is one's own (a supporter's, or by a proof kept here); "" for none.
     */
    func ownPlate() -> String {
        platePicked(supporter: !validSupporterKey.isEmpty, seed: installationSeed, kept: proofs)
    }

    private func platePicked(supporter: Bool, seed: Data?, kept: String) -> String {
        let id = plate
        // The apps' own or a look's own of the looks server's list: by its form (the proof says whose it is)
        guard !id.isEmpty, id.range(of: "^[a-z0-9][a-z0-9-]{0,31}$", options: .regularExpression) != nil else { return "" }
        // A supporter has every one sold; Kindred (Bring your friends) only by its proof
        if supporter && id != "kindred" { return id }
        guard let seed, seed.count == 32 else { return "" }
        return seed.withUnsafeBytes { ct_plate_owned(id, kept, $0.bindMemory(to: UInt8.self).baseAddress) } != 0 ? id : ""
    }

    /// One's entrance as chosen on Controller skins ("" for Pop in); worn only while one owns it (ownEntrance()).
    var entrance: String { get { d.string(forKey: "entrance") ?? "" } set { d.set(newValue, forKey: "entrance") } }

    /**
     * The entrance everybody sees one arrive in (docs/entrances.md): the one chosen, while it is one's own (a
     * supporter's, but Kindred; or by a proof kept here); "" for Pop in. As ownPlate().
     */
    func ownEntrance() -> String {
        entrancePicked(supporter: !validSupporterKey.isEmpty, seed: installationSeed, kept: proofs)
    }

    private func entrancePicked(supporter: Bool, seed: Data?, kept: String) -> String {
        let id = entrance
        // The apps' own or a look's own of the looks server's list: by its form; never Pop in, everybody's
        guard !id.isEmpty, id != "hello", id.range(of: "^[a-z0-9][a-z0-9-]{0,31}$", options: .regularExpression) != nil else { return "" }
        // A supporter has every one sold; Kindred (Bring your friends) only by its proof
        if supporter && id != "kindred" { return id }
        guard let seed, seed.count == 32 else { return "" }
        return seed.withUnsafeBytes { ct_entrance_owned(id, kept, $0.bindMemory(to: UInt8.self).baseAddress) } != 0 ? id : ""
    }

    /// 32 random bytes in base64url, made once: who this installation is to the looks server.
    var ownerToken: String {
        if let t = d.string(forKey: "owner_token") { return t }
        var b = [UInt8](repeating: 0, count: 32)
        _ = SecRandomCopyBytes(kSecRandomDefault, b.count, &b)
        let t = Data(b).base64EncodedString().replacingOccurrences(of: "+", with: "-").replacingOccurrences(of: "/", with: "_")
            .replacingOccurrences(of: "=", with: "")
        d.set(t, forKey: "owner_token")
        return t
    }

    /// This installation's own key (its seed), made once; it signs the Hello for a bought skin.
    var installationSeed: Data? {
        if let s = d.data(forKey: "installation_seed"), s.count == 32 { return s }
        var seed = [UInt8](repeating: 0, count: 32)
        var pub = [CChar](repeating: 0, count: 64)
        guard ct_installation_new(&seed, &pub, pub.count) != 0 else { return nil }
        d.set(Data(seed), forKey: "installation_seed")
        return Data(seed)
    }

    var installationPublic: String {
        guard let seed = installationSeed else { return "" }
        var pub = [CChar](repeating: 0, count: 64)
        let ok = seed.withUnsafeBytes { ct_installation_public($0.bindMemory(to: UInt8.self).baseAddress, &pub, pub.count) }
        return ok != 0 ? String(cString: pub) : ""
    }

    func skinFile(_ id: String, version: Int) -> URL {
        let dir = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0].appendingPathComponent("skins")
        try? FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true)
        return dir.appendingPathComponent("\(id)-v\(version).psrptskin")
    }

    static func skinOK(_ data: Data) -> Bool {
        data.withUnsafeBytes { ct_skin_check($0.bindMemory(to: UInt8.self).baseAddress, data.count) != 0 }
    }

    /// A supporter key as typed: {valid, until, why}.
    static func checkSupporter(_ key: String) -> [String: Any] {
        var until: Int64 = 0
        var why = [CChar](repeating: 0, count: 160)
        let ok = ct_supporter_check(key, &until, &why, why.count) != 0
        return ["valid": ok, "until": until, "why": String(cString: why)]
    }

    /**
     * The proofs to keep after the looks server answered with `fresh` (one per line): those, and the
     * supporter's proof kept so far while it is valid and `fresh` has none (an answer to a request
     * without the supporter key, as for a code redeemed on the Controller skins page, brings none).
     */
    func keepProofs(_ fresh: String) {
        let kept = proofs
        // Room for both as they came: what is kept is never longer
        var out = [CChar](repeating: 0, count: max(32 * 1024, kept.utf8.count + fresh.utf8.count + 2))
        if ct_proofs_merge(kept, fresh, &out, out.count) != 0 { proofs = String(cString: out) }
    }

    /// One's look for a session, with the skin's file and proof where one is worn and owned, and whether one supports the project.
    func ownLook() -> OwnLook {
        // The supporter's proof goes to the host, never the key (Session)
        let supporter = !validSupporterKey.isEmpty
        let kept = proofs
        let seed = installationSeed
        if lookKind == Int(CT_LOOK_SKIN), !lookSkin.isEmpty,
           let file = try? Data(contentsOf: skinFile(lookSkin, version: lookSkinVersion)), Self.skinOK(file) {
            var proof = ""
            if let seed {
                var out = [CChar](repeating: 0, count: 512)
                let ok = seed.withUnsafeBytes { ct_proof_pick(kept, $0.bindMemory(to: UInt8.self).baseAddress, lookSkin, &out, out.count) }
                if ok != 0 { proof = String(cString: out) }
            }
            return OwnLook(kind: Int32(CT_LOOK_SKIN), skin: file, proof: proof, supporter: supporter, proofs: kept, seed: seed,
                           plate: platePicked(supporter: supporter, seed: seed, kept: kept),
                           entrance: entrancePicked(supporter: supporter, seed: seed, kept: kept))
        }
        if lookKind == Int(CT_LOOK_COLOUR) || lookKind == Int(CT_LOOK_COLOURS) {
            return OwnLook(kind: Int32(lookKind), colour: lookColour, colourDs4: lookColourDs4, colourXb: lookColourXb,
                           supporter: supporter, proofs: kept, seed: seed, plate: platePicked(supporter: supporter, seed: seed, kept: kept),
                           entrance: entrancePicked(supporter: supporter, seed: seed, kept: kept))
        }
        return OwnLook(supporter: supporter, proofs: kept, seed: seed, plate: platePicked(supporter: supporter, seed: seed, kept: kept),
                       entrance: entrancePicked(supporter: supporter, seed: seed, kept: kept))
    }

    /**
     * One's controller as friends and a public room show it (PadLook, docs/friends.md "Their
     * controller"): a skin worn and owned (bought, its proof here, or a supporter's), or a free colour,
     * on the shape chosen (Automatic: the PS4's or the Xbox one where only that one has a colour of its
     * own, else the PS5 one, as the desktop's LiveSkins::OwnPad); nil for none.
     */
    func ownPad(_ given: OwnLook? = nil) -> PadLook? {
        let look = given ?? ownLook()
        let chosen = shape
        let own = chosen == "ds" || chosen == "ds4" || chosen == "xb" ? chosen
            : !look.colourXb.isEmpty && look.colourDs4.isEmpty ? "xb" : !look.colourDs4.isEmpty && look.colourXb.isEmpty ? "ds4" : "ds"
        switch Int(look.kind) {
        case Int(CT_LOOK_SKIN):
            return look.proof.isEmpty && !look.supporter ? nil : PadLook.skin(lookSkin, shape: own)
        case Int(CT_LOOK_COLOUR), Int(CT_LOOK_COLOURS):
            return PadLook.colour(look.colour, own: own == "xb" ? look.colourXb : own == "ds4" ? look.colourDs4 : "", shape: own)
        default:
            return nil
        }
    }

    /// A rumble value (0...255) at one of the levels: as the desktop app scales it.
    static func rumble(_ level: Int, _ value: Int) -> Int {
        let v: Int
        switch level {
        case 0: v = 0
        case 1: v = value / 5
        case 2: v = value / 2
        case 4: v = value * 2
        case 5: v = value * 5
        default: v = value
        }
        if value > 0 && level > 0 && v == 0 { return 1 }
        return min(255, v)
    }
}

/// The controller in hand, for the test and for moving around Settings: only while the settings are shown.
final class SettingsPadWatch: ObservableObject {
    @Published var state = PadState()
    @Published var name = ""
    @Published var kind = Int32(CT_CONTROLLER_NONE)
    private weak var pads: Pads?

    func start(_ pads: Pads) {
        self.pads = pads
        name = pads.name
        kind = pads.kind
        pads.onTest = { [weak self, weak pads] s in
            DispatchQueue.main.async {
                self?.state = s
                self?.name = pads?.name ?? ""
                self?.kind = pads?.kind ?? Int32(CT_CONTROLLER_NONE)
            }
        }
    }

    func stop() { pads?.onTest = nil }
}

/// One page of Settings: its key, its group in the sidebar, its title, the desktop's icon and the line about it.
struct SettingsPageDef: Identifiable, Equatable {
    let key: String
    let group: String
    let title: String
    let icon: String
    let text: String
    var id: String { key }
}

/// The pages, in the desktop's groups and order (SettingsView.qml), with the ones only the apps have where they fit (as Android's).
let settingsPages: [SettingsPageDef] = [
    .init(key: "profile", group: "", title: "Your profile", icon: "", text: "How the other players see you, whether you host or join."),
    .init(key: "style", group: "", title: "Your style", icon: "sparkle",
          text: "How you show up to your friends and in every session: a nameplate round your picture and your name, how you arrive, and your emotes."),
    .init(key: "general", group: "Playing", title: "General", icon: "sliders", text: "Notifications, what happens when a session ends, and while you stream."),
    .init(key: "picture", group: "Playing", title: "Picture", icon: "monitor", text: "How the picture is made, and what your screen can show."),
    .init(key: "quality", group: "Playing", title: "Stream quality", icon: "gauge",
          text: "What your consoles and game computers send you. Each kind of console keeps its own values, for at home and away; game computers have theirs at the end."),
    .init(key: "sound", group: "Playing", title: "Sound & Wi-Fi", icon: "speaker", text: "Your speakers and microphone, the game sound, and how the app copes with a weak connection."),
    .init(key: "controllers", group: "Playing", title: "Controllers", icon: "gamepad", text: "The controllers on this device, how their buttons work, and how much they rumble."),
    .init(key: "keyboard", group: "Playing", title: "Keyboard & mouse", icon: "keyboard",
          text: "Play with the keyboard as a controller, and with the mouse too: walk with the keys and aim with the mouse, as in a game on a computer."),
    .init(key: "companion", group: "Playing", title: "Companion", icon: "tablet",
          text: "Another phone or a tablet beside the game as a second screen: scenes, chat, players and more, without the stream menu."),
    .init(key: "voice", group: "Play Together", title: "Voice & webcam", icon: "mic", text: "Everybody in a shared session can talk to and see each other, whether you host or join."),
    .init(key: "friends", group: "Play Together", title: "Friends & chats", icon: "people",
          text: "Friends see whether you are online and what you play, and chat with you outside of sessions. End-to-end encrypted, without an account."),
    .init(key: "overlays", group: "Play Together", title: "Overlays", icon: "layers", text: "What sits on top of the game for you: the players, their webcams and controllers."),
    .init(key: "live", group: "Play Together", title: "Live streaming", icon: "broadcast",
          text: "Stream what you see and hear, straight from this device and without OBS, to one place or several at once. Host and guests each go live on their own; everybody in the session sees who is live."),
    .init(key: "scenes", group: "Play Together", title: "Stream scenes", icon: "monitor",
          text: "Pictures for your stream that are not the game: starting soon, a lobby with everybody's webcams, be right back, play with us, technical difficulties and thanks for watching. Pick one in the stream menu under Scenes; the app fills in the players, the game and the room."),
    .init(key: "sources", group: "Play Together", title: "Browser sources", icon: "browser",
          text: "Put web pages into your stream, as in OBS but without it: alerts, goals, chat, games. On the wide picture, the upright one or both, with their sound."),
    .init(key: "skins", group: "Play Together", title: "Controller skins", icon: "gamepad",
          text: "How your controller looks to everybody in your sessions: on their game picture, in their stream and in OBS. A free colour, or one of the project's skins."),
    .init(key: "twitch", group: "Play Together", title: "Twitch", icon: "people",
          text: "Log in with your Twitch channel to show alerts for follows, subs, bits, raids, channel points and more, in your stream. The app talks to Twitch directly."),
    .init(key: "chat", group: "Play Together", title: "Chat", icon: "chat",
          text: "Everything your viewers write, from all places you stream to, in one chat. Each message carries the sign of its platform."),
    .init(key: "alerts", group: "Play Together", title: "Alerts", icon: "heart",
          text: "A card over your stream for every follow, sub, cheer, raid, channel point reward and more, one after the other, with a sound. Log in under Twitch; Test shows each one without it, and you hear it here."),
    .init(key: "actions", group: "Play Together", title: "Viewer actions", icon: "gamepad",
          text: "Your viewers press a button in the game: with channel points, bits, a sub, a follow or a raid. It is on your own controller, for a moment, one after the other. Off until you switch it on; Stop all is also in the stream menu, under Alerts."),
    .init(key: "elements", group: "Play Together", title: "Twitch elements", icon: "tv",
          text: "What shows on the game picture while you stream. Each one is placed on its own in the app's own stream."),
    .init(key: "network", group: "Play Together", title: "Network & invites", icon: "globe",
          text: "How friends reach this device when you host, and the servers that bring you together. With most routers nothing here has to change."),
    .init(key: "consoles", group: "Consoles", title: "Your consoles", icon: "console", text: "The consoles this app can play, and the ones you hid from the start page."),
    .init(key: "device", group: "Consoles", title: "This device", icon: "monitor",
          text: "Share this device's screen and sound with friends, as you share a console: the picture it sends them."),
    .init(key: "sets", group: "App", title: "Setting sets", icon: "copies",
          text: "Complete sets of settings, each with its own consoles and PSN login: for example one for each person who uses this device."),
    .init(key: "supporter", group: "App", title: "Supporter", icon: "heart",
          text: "Support the project on Ko-fi and get a supporter key: its extras, while the app stays free for everybody."),
    .init(key: "updates", group: "App", title: "Updates & logs", icon: "info", text: "Which version you have, newer ones, and logs for bug reports."),
]

/**
 Settings, as the desktop's (gui/src/qml/SettingsView.qml) and the Android app's (ui/Settings.kt): a title
 bar (back, Saved as you go, Search all settings), the sidebar with your profile on top and the pages in
 their groups, and the page on the right, at most 920 wide. Under 860 the sidebar is the desktop's icon
 rail; under 600 (an iPhone upright) the list of pages comes first, then the page.

 A controller (SettingsFocus): the sidebar is one stop, up and down there go through the pages, right or
 Cross goes into the page; L1 / R1 change the page; Circle goes from the page to the sidebar, then closes
 (not while the controller test has the focus, which tests them). A keyboard: Escape goes back, ⌘F
 searches, Page Up / Page Down change the page. Each change is kept at once.
 */
struct SettingsView: View {
    @EnvironmentObject var model: AppModel
    @Environment(\.ctScreen) private var screen
    @StateObject private var watch = SettingsPadWatch()
    @StateObject private var pageState = SettingsPageState()
    /// The going-live page while Settings is open (SettingsWeb.swift): its seven pages share it.
    @StateObject private var webs = SettingsWebHolder()
    @ObservedObject private var focus = SettingsFocus.shared
    @State private var page = "general"
    /// An iPhone: the list of pages shows (rather than a page).
    @State private var listShown = true
    @State private var search = ""
    /// Every page's rows, made once the search is first used (the collector).
    @State private var index: [SettingsHit]?
    @State private var collect = SettingsCollect()
    /// A row to show on the page just opened by the search.
    @State private var reveal: String?
    @State private var pageArea = CGRect.zero
    @FocusState private var searching: Bool
    // The controller: what was held before (presses are what is new)
    @State private var held: UInt32 = 0
    @State private var stick = CGPoint.zero

    private var narrow: Bool { screen.narrow }
    private var rail: Bool { !screen.narrow && !screen.sidebar }
    private var gutter: CGFloat { narrow ? 16 : 32 }
    private var def: SettingsPageDef { settingsPages.first { $0.key == page } ?? settingsPages.first { $0.key == "general" } ?? settingsPages[0] }

    var body: some View {
        ZStack(alignment: .topLeading) {
            Ct.ground.ignoresSafeArea()
            // A soft purple glow from the top left corner
            RadialGradient(colors: [settingsBrand.opacity(0.14), settingsBrand.opacity(0)], center: UnitPoint(x: 0, y: -0.1),
                           startRadius: 0, endRadius: 630)
                .scaleEffect(x: 1, y: 380 / 900, anchor: .top)
                .frame(height: 900)
                .ignoresSafeArea()
                .allowsHitTesting(false)
            VStack(spacing: 0) {
                titleBar
                Color.white.opacity(0.06).frame(height: 1)
                HStack(alignment: .top, spacing: 0) {
                    if !narrow { sidebar }
                    content
                        .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .topLeading)
                        .background(GeometryReader { g in Color.clear.onAppear { pageArea = g.frame(in: .global) }
                            .onChange(of: g.frame(in: .global)) { pageArea = $0 } })
                }
            }
            // The search looks through every page once, out of sight, for their rows
            if !search.isEmpty && index == nil { collector }
            keys
        }
        .environmentObject(watch)
        .environment(\.settingsGo, { show($0) })
        // A web page's link to another page (Controller skins' "Your style"), as settingsGo
        .onReceive(NotificationCenter.default.publisher(for: .ctSettingsGo)) { n in
            if let key = n.object as? String, settingsPages.contains(where: { $0.key == key }) { show(key) }
        }
        .onAppear(perform: opened)
        .onDisappear {
            watch.stop()
            focus.focus(nil)
            webs.release()
        }
        .onReceive(watch.$state) { padMoved($0) }
    }

    // ---------------------------------------------------------------- opening, going back

    private func opened() {
        watch.start(model.pads)
        // Opened at a page (You play as, the stream menu's Voice & webcam…, Controllers…; the tests' arguments)
        var at = model.settingsAt
        model.settingsAt = nil
        if CommandLine.arguments.contains("--settings-controllers") { at = "controllers" }
        if let arg = CommandLine.arguments.first(where: { $0.hasPrefix("--settings-page=") }) { at = String(arg.dropFirst("--settings-page=".count)) }
        if let arg = CommandLine.arguments.first(where: { $0.hasPrefix("--settings-search=") }) { search = String(arg.dropFirst("--settings-search=".count)) }
        if let at, settingsPages.contains(where: { $0.key == at }) {
            page = at
            listShown = false
        }
    }

    private func close() { model.settingsOpen = false }

    /// Back: the search, then (an iPhone) the page to the list, the controller's focus in the page to the sidebar, then closed.
    private func back() {
        if !search.isEmpty { search = ""; searching = false; return }
        if narrow && !listShown { listShown = true; focus.focus(nil); return }
        if !narrow, let f = focus.focused, f != "sidebar" { focus.focus("sidebar"); return }
        close()
    }

    private func show(_ key: String) {
        search = ""
        searching = false
        page = key
        listShown = false
    }

    private func step(_ by: Int) {
        guard let i = settingsPages.firstIndex(where: { $0.key == page }), settingsPages.indices.contains(i + by) else { return }
        let inPage = focus.focused != nil && focus.focused != "sidebar"
        show(settingsPages[i + by].key)
        if inPage || narrow { focus.focus(narrow ? nil : "sidebar") }
    }

    // ---------------------------------------------------------------- the controller

    private func padMoved(_ p: PadState) {
        let fresh = p.buttons & ~held
        held = p.buttons
        let sx: CGFloat = p.lx > 20000 ? 1 : p.lx < -20000 ? -1 : 0
        let sy: CGFloat = p.ly > 20000 ? 1 : p.ly < -20000 ? -1 : 0
        let before = stick
        stick = CGPoint(x: sx, y: sy)
        func hit<T: BinaryInteger>(_ b: T) -> Bool { fresh & UInt32(b) != 0 }
        let up = hit(CT_BUTTON_DPAD_UP) || (sy == -1 && before.y != -1)
        let down = hit(CT_BUTTON_DPAD_DOWN) || (sy == 1 && before.y != 1)
        let left = hit(CT_BUTTON_DPAD_LEFT) || (sx == -1 && before.x != -1)
        let right = hit(CT_BUTTON_DPAD_RIGHT) || (sx == 1 && before.x != 1)
        // The controller test has the focus: every button is the test's, the D-pad up and down move on
        let testing = focus.focused == "padtest"
        if !testing {
            if hit(CT_BUTTON_CIRCLE) { back(); return }
            if hit(CT_BUTTON_L1) { step(-1); return }
            if hit(CT_BUTTON_R1) { step(1); return }
        }
        guard up || down || left || right || hit(CT_BUTTON_CROSS) else { return }
        // Nothing lit yet: the sidebar's page (an iPhone: the first thing on the screen)
        guard let f = focus.focused, focus.items[f] != nil || f == "sidebar" else {
            if narrow { focus.focusFirst(in: pageArea) } else { focus.focus("sidebar") }
            return
        }
        if f == "sidebar" {
            if up { step(-1); focus.focus("sidebar") }
            else if down { step(1); focus.focus("sidebar") }
            else if right || hit(CT_BUTTON_CROSS) { focus.focusFirst(in: pageArea) }
            return
        }
        if testing && (left || right || hit(CT_BUTTON_CROSS)) { return }
        if up { focus.move(0, -1) }
        if down { focus.move(0, 1) }
        if left && !focus.sideways(-1) && !narrow { focus.focus("sidebar") }
        if right { focus.sideways(1) }
        if hit(CT_BUTTON_CROSS) { focus.press() }
    }

    /// The keyboard: Escape back, ⌘F the search, Page Up and Page Down the page (buttons out of sight).
    private var keys: some View {
        VStack {
            Button("Back") { back() }.keyboardShortcut(.cancelAction)
            Button("Search all settings") { searching = true }.keyboardShortcut("f", modifiers: .command)
            Button("Page before") { step(-1) }.keyboardShortcut(.pageUp, modifiers: [])
            Button("Next page") { step(1) }.keyboardShortcut(.pageDown, modifiers: [])
        }
        .opacity(0)
        .frame(width: 0, height: 0)
        .accessibilityHidden(true)
        .allowsHitTesting(false)
    }

    // ---------------------------------------------------------------- title bar

    private var titleBar: some View {
        HStack(spacing: 14) {
            // Escape and Circle do the same
            Button { if narrow && !listShown && search.isEmpty { listShown = true } else if !search.isEmpty { search = "" } else { close() } } label: {
                CtIcon(name: "back").frame(width: 20, height: 20)
                    .frame(width: screen.short ? 40 : 44, height: screen.short ? 40 : 44)
                    .background(RoundedRectangle(cornerRadius: 12).fill(Color.white.opacity(0.05)))
                    .overlay(RoundedRectangle(cornerRadius: 12).stroke(Color.white.opacity(0.09), lineWidth: 1))
                    .contentShape(RoundedRectangle(cornerRadius: 12))
            }
            .buttonStyle(.plain)
            .accessibilityLabel("Back")
            Text("Settings").font(Ct.font(narrow ? 20 : 22, .heavy)).foregroundColor(Ct.text).lineLimit(1)
            if screen.width >= 720 {
                HStack(spacing: 6) {
                    CtIcon(name: "check", color: Color(hex: 0x9FF0CC)).frame(width: 13, height: 13)
                    Text("Saved as you go").font(Ct.font(12, .bold)).foregroundColor(Color(hex: 0x9FF0CC)).lineLimit(1)
                }
                .padding(.horizontal, 10).frame(height: 26)
                .background(Capsule().fill(Ct.good.opacity(0.10)))
            }
            Spacer(minLength: 0)
            searchField.frame(width: min(320, max(150, screen.width * 0.3)))
        }
        .padding(.horizontal, gutter)
        .frame(height: screen.short ? 54 : 64)
    }

    private var searchField: some View {
        HStack(spacing: 9) {
            CtIcon(name: "search", color: Ct.textSoft).frame(width: 16, height: 16)
            TextField("", text: $search, prompt: Text("Search all settings").foregroundColor(Ct.textDim))
                .font(Ct.font(14, .semibold)).foregroundColor(Ct.text)
                .textInputAutocapitalization(.never).autocorrectionDisabled()
                .submitLabel(.search)
                .focused($searching)
                .onSubmit {
                    if let first = found.first { open(first) }
                }
            if !search.isEmpty {
                Button { search = "" } label: {
                    Text("×").font(.system(size: 15, weight: .bold)).foregroundColor(Ct.textSoft)
                        .frame(width: 22, height: 22).background(Circle().fill(Color.white.opacity(0.08)))
                }
                .buttonStyle(.plain)
                .accessibilityLabel("Clear")
            }
        }
        .padding(.horizontal, 12)
        .frame(height: 40)
        .background(RoundedRectangle(cornerRadius: 12).fill(Ct.field))
        .overlay(RoundedRectangle(cornerRadius: 12).stroke(searching ? Ct.focus : Color.white.opacity(0.12), lineWidth: searching ? 2 : 1))
        .accessibilityLabel("Search all settings")
    }

    // ---------------------------------------------------------------- sidebar, icon rail, list of pages

    private var sidebar: some View {
        ScrollViewReader { proxy in
            ScrollView(showsIndicators: false) {
                VStack(alignment: .leading, spacing: 2) {
                    ForEach(Array(settingsPages.enumerated()), id: \.element.key) { i, p in
                        let profile = p.key == "profile"
                        let groupStart = !profile && (i == 0 || settingsPages[i - 1].group != p.group)
                        if groupStart {
                            if rail {
                                Ct.line.frame(height: 1).padding(.horizontal, 10).padding(.vertical, 6)
                            } else {
                                Text(p.group.uppercased()).font(Ct.font(11, .heavy)).tracking(1.3).foregroundColor(Ct.textDim)
                                    .padding(.leading, 10).padding(.bottom, 4).padding(.top, i <= 1 ? 8 : 14)
                            }
                        }
                        let now = p.key == page && search.isEmpty
                        let ring = focus.focused == "sidebar" && p.key == page
                        Group {
                            if profile { profileEntry(now: now, ring: ring) } else { pageEntry(p, now: now, ring: ring) }
                        }
                        .id(p.key)
                        if profile { Spacer().frame(height: 6) }
                    }
                    // L1 / R1 change the page, once a controller is there
                    if !rail && !watch.name.isEmpty {
                        HStack(spacing: 6) {
                            keycap("L1")
                            keycap("R1")
                            Text("change the page").font(Ct.font(12)).foregroundColor(Ct.textDim)
                        }
                        .padding(.leading, 10).padding(.top, 14)
                    }
                }
                .padding(.top, screen.short ? 12 : 18).padding(.bottom, 24)
            }
            .onChange(of: page) { key in withAnimation(.easeOut(duration: 0.2)) { proxy.scrollTo(key) } }
        }
        .frame(width: rail ? 56 : 264)
        .padding(.leading, rail ? gutter - 6 : gutter)
        .background(GeometryReader { g in
            Color.clear
                .onAppear { focus.register("sidebar", .init(frame: g.frame(in: .global), press: {}, adjust: nil)) }
                .onChange(of: g.frame(in: .global)) { focus.register("sidebar", .init(frame: $0, press: {}, adjust: nil)) }
        })
        .onDisappear { focus.unregister("sidebar") }
    }

    private func keycap(_ text: String) -> some View {
        Text(text).font(Ct.font(11, .heavy)).foregroundColor(Ct.text)
            .padding(.horizontal, 6).padding(.vertical, 2)
            .background(RoundedRectangle(cornerRadius: 6).fill(Ct.raised))
            .overlay(RoundedRectangle(cornerRadius: 6).stroke(Ct.lineStrong, lineWidth: 1))
    }

    private func pageEntry(_ p: SettingsPageDef, now: Bool, ring: Bool) -> some View {
        Button { show(p.key) } label: {
            HStack(spacing: 10) {
                CtIcon(name: p.icon, color: now ? Color(hex: 0xCDB6FF) : Color(hex: 0xA9A4C8)).frame(width: 17, height: 17)
                if !rail {
                    Text(p.title).font(Ct.font(14, now ? .heavy : .semibold)).foregroundColor(now ? .white : Color(hex: 0xD9D5F2)).lineLimit(1)
                    Spacer(minLength: 0)
                }
            }
            .padding(.horizontal, 10)
            .frame(maxWidth: .infinity, minHeight: 36, alignment: rail ? .center : .leading)
            .background(RoundedRectangle(cornerRadius: 10).fill(now ? settingsBrand.opacity(0.20) : Color.clear))
            .overlay(RoundedRectangle(cornerRadius: 10).stroke(Ct.focus, lineWidth: ring ? 2 : 0))
            .contentShape(RoundedRectangle(cornerRadius: 10))
        }
        .buttonStyle(.plain)
        .accessibilityLabel(p.title)
        .accessibilityAddTraits(now ? .isSelected : [])
        .hoverEffect(.highlight)
    }

    private func profileEntry(now: Bool, ring: Bool) -> some View {
        let name = model.name.trimmingCharacters(in: .whitespaces)
        return Button { show("profile") } label: {
            HStack(spacing: 10) {
                ProfilePicture(data: model.avatar, name: name.isEmpty ? "Guest" : name, size: 36)
                if !rail {
                    VStack(alignment: .leading, spacing: 1) {
                        Text(name.isEmpty ? "Your name" : name).font(Ct.font(14, .heavy)).foregroundColor(name.isEmpty ? Ct.textSoft : Ct.text).lineLimit(1)
                        Text("Your name and picture").font(Ct.font(12)).foregroundColor(now ? Color(hex: 0xCDC8EA) : Ct.textDim).lineLimit(1)
                    }
                    Spacer(minLength: 0)
                    CtIcon(name: "chevron-right", color: now ? Color(hex: 0xCDB6FF) : Ct.textDim).frame(width: 16, height: 16)
                }
            }
            .padding(.horizontal, rail ? 0 : 10)
            .frame(maxWidth: .infinity, minHeight: rail ? 48 : 58, alignment: rail ? .center : .leading)
            .background(RoundedRectangle(cornerRadius: 14).fill(now ? settingsBrand.opacity(0.16) : Ct.card))
            .overlay(RoundedRectangle(cornerRadius: 14).stroke(ring ? Ct.focus : now ? settingsBrand : Ct.line, lineWidth: ring || now ? 2 : 1))
            .contentShape(RoundedRectangle(cornerRadius: 14))
        }
        .buttonStyle(.plain)
        .accessibilityLabel("Your profile")
        .hoverEffect(.highlight)
    }

    /// An iPhone: the pages one under the other in their groups, your profile on top; a tap opens one.
    private var pageList: some View {
        let name = model.name.trimmingCharacters(in: .whitespaces)
        let groups = Dictionary(grouping: settingsPages.dropFirst(), by: \.group)
        let order = ["Playing", "Play Together", "Consoles", "App"]
        return ScrollViewReader { proxy in
            ScrollView {
                VStack(alignment: .leading, spacing: 8) {
                    listEntry(key: "profile", title: name.isEmpty ? "Your name" : name, subtitle: "Your name and picture", tall: true) {
                        ProfilePicture(data: model.avatar, name: name.isEmpty ? "Guest" : name, size: 40)
                    }
                    // Your style, beside who you are (as on Android)
                    VStack(spacing: 0) {
                        listEntry(key: "style", title: "Your style") {
                            CtIcon(name: "sparkle", color: Color(hex: 0xCDB6FF)).frame(width: 19, height: 19)
                        }
                    }
                    .background(RoundedRectangle(cornerRadius: 18).fill(Ct.card))
                    .overlay(RoundedRectangle(cornerRadius: 18).stroke(Ct.line, lineWidth: 1))
                    ForEach(order, id: \.self) { g in
                        GroupLabel(text: g).padding(.leading, 4).padding(.top, 12).padding(.bottom, 2)
                        VStack(spacing: 0) {
                            ForEach(Array((groups[g] ?? []).enumerated()), id: \.element.key) { i, p in
                                if i > 0 { Color.white.opacity(0.06).frame(height: 1) }
                                listEntry(key: p.key, title: p.title) {
                                    CtIcon(name: p.icon, color: Color(hex: 0xCDB6FF)).frame(width: 19, height: 19)
                                }
                            }
                        }
                        .background(RoundedRectangle(cornerRadius: 18).fill(Ct.card))
                        .overlay(RoundedRectangle(cornerRadius: 18).stroke(Ct.line, lineWidth: 1))
                    }
                }
                .padding(.horizontal, gutter).padding(.top, 14).padding(.bottom, 28)
            }
            .onChange(of: focus.focused) { id in if let id { withAnimation(.easeOut(duration: 0.2)) { proxy.scrollTo(id) } } }
        }
    }

    private func listEntry<Lead: View>(key: String, title: String, subtitle: String = "", tall: Bool = false, @ViewBuilder lead: () -> Lead) -> some View {
        Button { show(key) } label: {
            HStack(spacing: 14) {
                lead().frame(width: tall ? 40 : 22)
                VStack(alignment: .leading, spacing: 1) {
                    Text(title).font(Ct.font(15, .heavy)).foregroundColor(Ct.text).lineLimit(1)
                    if !subtitle.isEmpty { Text(subtitle).font(Ct.font(12)).foregroundColor(Ct.textDim).lineLimit(1) }
                }
                Spacer(minLength: 0)
                CtIcon(name: "chevron-right", color: Ct.textDim).frame(width: 16, height: 16)
            }
            .padding(.horizontal, 16)
            .frame(minHeight: tall ? 62 : 52)
            .background(RoundedRectangle(cornerRadius: 16).fill(tall ? Ct.card : Color.clear))
            .overlay(RoundedRectangle(cornerRadius: 16).stroke(tall ? Ct.line : Color.clear, lineWidth: 1))
            .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .settingsFocus("list/" + key, shape: RoundedRectangle(cornerRadius: 16), press: { show(key) })
    }

    // ---------------------------------------------------------------- the page

    @ViewBuilder private var content: some View {
        if !search.isEmpty {
            results
        } else if narrow && listShown {
            pageList
        } else if settingsWebPages.contains(page) {
            // A web page as a page of Settings (SettingsWeb.swift); it has no rows of its own to show the search's
            SettingsWebPage(def: def, holder: webs, start: narrow ? gutter : rail ? 18 : 28, gutter: gutter)
                .id(page)
                .onAppear { reveal = nil }
        } else {
            pageScroll.id(page)
        }
    }

    private var pageScroll: some View {
        let start: CGFloat = narrow ? gutter : rail ? 18 : 28
        return ScrollViewReader { proxy in
            ScrollView {
                VStack(alignment: .leading, spacing: screen.short ? 14 : 18) {
                    SettingsHeading(title: def.title, text: def.text, short: screen.short)
                    SettingsPageBody(key: def.key)
                }
                .frame(maxWidth: 920, alignment: .leading)
                .padding(.leading, start).padding(.trailing, gutter).padding(.top, screen.short ? 12 : 18).padding(.bottom, 32)
                .frame(maxWidth: .infinity, alignment: .leading)
            }
            .environment(\.settingsPage, def)
            .environment(\.settingsPageState, pageState)
            // The controller's focus stays in sight
            .onChange(of: focus.focused) { id in
                guard let id, id != "sidebar" else { return }
                withAnimation(.easeOut(duration: 0.2)) { proxy.scrollTo(id, anchor: .center) }
            }
            .task(id: reveal) {
                guard let title = reveal else { return }
                try? await Task.sleep(nanoseconds: 250_000_000)
                withAnimation(.easeOut(duration: 0.3)) { proxy.scrollTo("row:" + title, anchor: UnitPoint(x: 0, y: 0.25)) }
                pageState.flash = title
                reveal = nil
                try? await Task.sleep(nanoseconds: 1_500_000_000)
                if pageState.flash == title { pageState.flash = "" }
            }
        }
    }

    // ---------------------------------------------------------------- the search

    /// The rows that have every word typed, the ones with the first word in their title first.
    private var found: [SettingsHit] {
        guard let index else { return [] }
        let words = search.lowercased().split(whereSeparator: \.isWhitespace).map(String.init)
        guard let first = words.first else { return [] }
        var seen = Set<String>()
        let hits = index.filter { h in words.allSatisfy { h.words.contains($0) } && seen.insert(h.id).inserted }
        return Array(hits.sorted { ($0.title.lowercased().contains(first) ? 1 : 0) > ($1.title.lowercased().contains(first) ? 1 : 0) }.prefix(40))
    }

    private func open(_ hit: SettingsHit) {
        show(hit.page)
        reveal = hit.title
    }

    private var results: some View {
        let hits = found
        let start: CGFloat = narrow ? gutter : rail ? 18 : 28
        return ScrollView {
            VStack(alignment: .leading, spacing: 16) {
                SettingsHeading(title: "Search: “\(search)”",
                                text: index == nil ? "Looking through every page…"
                                    : hits.isEmpty ? "No setting goes by that. Try another word, or look through the pages."
                                    : hits.count == 1 ? "One setting." : "\(hits.count) settings.")
                if !hits.isEmpty {
                    VStack(spacing: 0) {
                        ForEach(Array(hits.enumerated()), id: \.element.id) { i, hit in
                            if i > 0 { Color.white.opacity(0.06).frame(height: 1) }
                            Button { open(hit) } label: {
                                HStack(spacing: 14) {
                                    VStack(alignment: .leading, spacing: 2) {
                                        Text(hit.title).font(Ct.font(15, .heavy)).foregroundColor(Ct.text)
                                        Text(hit.group.isEmpty ? hit.pageTitle : "\(hit.pageTitle)  ›  \(hit.group)").font(Ct.font(12, .bold))
                                            .foregroundColor(Ct.headingSoft).lineLimit(1)
                                        if !hit.subtitle.isEmpty {
                                            Text(hit.subtitle).font(Ct.font(13)).foregroundColor(Ct.textDim).lineLimit(2)
                                        }
                                    }
                                    Spacer(minLength: 0)
                                    CtIcon(name: "chevron-right", color: Ct.textDim).frame(width: 16, height: 16)
                                }
                                .padding(.horizontal, 18).padding(.vertical, 11)
                                .contentShape(Rectangle())
                            }
                            .buttonStyle(.plain)
                            .settingsFocus("hit/" + hit.id, shape: RoundedRectangle(cornerRadius: 18), press: { open(hit) })
                        }
                    }
                    .background(RoundedRectangle(cornerRadius: 18).fill(Ct.card))
                    .overlay(RoundedRectangle(cornerRadius: 18).stroke(Ct.line, lineWidth: 1))
                }
            }
            .frame(maxWidth: 920, alignment: .leading)
            .padding(.leading, start).padding(.trailing, gutter).padding(.top, 18).padding(.bottom, 32)
            .frame(maxWidth: .infinity, alignment: .leading)
        }
    }

    /// Every page made once out of sight, so that their rows tell the search what they are called.
    private var collector: some View {
        ZStack {
            ForEach(settingsPages) { p in
                VStack { SettingsPageBody(key: p.key) }.environment(\.settingsPage, p)
            }
        }
        .environment(\.settingsCollect, collect)
        .frame(width: 1, height: 1)
        .clipped()
        .opacity(0)
        .allowsHitTesting(false)
        .accessibilityHidden(true)
        .task {
            try? await Task.sleep(nanoseconds: 350_000_000)
            index = collect.hits
        }
    }
}

/// A round picture of someone, or their initial on the app's gradient (the desktop's Avatar).
struct ProfilePicture: View {
    let data: Data?
    let name: String
    let size: CGFloat
    var body: some View {
        ZStack {
            Circle().fill(LinearGradient(colors: [settingsBrand, Ct.brandTo], startPoint: .topLeading, endPoint: .bottomTrailing))
            if let data, let image = UIImage(data: data) {
                Image(uiImage: image).resizable().scaledToFill()
            } else {
                Text(initial).font(Ct.font(size * 0.42, .heavy)).foregroundColor(.white)
            }
        }
        .frame(width: size, height: size)
        .clipShape(Circle())
        .accessibilityHidden(true)
    }

    private var initial: String {
        let first = String(name.trimmingCharacters(in: .whitespaces).prefix(1)).uppercased()
        return first.isEmpty ? "?" : first
    }
}

/// A smaller button of the app's, for choices within a card.
struct SmallButton: ButtonStyle {
    var primary = true
    @Environment(\.isEnabled) private var enabled
    func makeBody(configuration: Configuration) -> some View {
        configuration.label
            .font(Ct.font(14, .bold))
            .foregroundColor(enabled ? .white : Ct.textDim)
            .padding(.horizontal, 14)
            .padding(.vertical, 8)
            .background(Capsule().fill(primary && enabled ? AnyShapeStyle(Ct.buttonGradient) : AnyShapeStyle(Ct.cardHigh)))
            .overlay(Capsule().stroke(primary && enabled ? Color.clear : Ct.lineStrong, lineWidth: 1))
            .opacity(configuration.isPressed ? 0.8 : 1)
    }
}
