// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Settings, as the desktop app's for someone who joins: Picture, Sound, Controllers, Network &
// invites, Hosting, and what this app is. Each change is kept at once; sound and rumble change at
// once in a session too, the network from the next join on, hosting from the next sharing on.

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

    /// One's look for a session, with the skin's file and proof where one is worn and owned.
    func ownLook() -> OwnLook {
        let key = !supporterKey.isEmpty && (Self.checkSupporter(supporterKey)["valid"] as? Bool ?? false) ? supporterKey : ""
        if lookKind == Int(CT_LOOK_SKIN), !lookSkin.isEmpty,
           let file = try? Data(contentsOf: skinFile(lookSkin, version: lookSkinVersion)), Self.skinOK(file) {
            var proof = ""
            let seed = installationSeed
            if let seed {
                var out = [CChar](repeating: 0, count: 512)
                let ok = seed.withUnsafeBytes { ct_proof_pick(proofs, $0.bindMemory(to: UInt8.self).baseAddress, lookSkin, &out, out.count) }
                if ok != 0 { proof = String(cString: out) }
            }
            return OwnLook(kind: Int32(CT_LOOK_SKIN), skin: file, supporterKey: key, proof: proof, seed: seed)
        }
        if lookKind == Int(CT_LOOK_COLOUR) || lookKind == Int(CT_LOOK_COLOURS) {
            return OwnLook(kind: Int32(lookKind), colour: lookColour, colourDs4: lookColourDs4, colourXb: lookColourXb, supporterKey: key)
        }
        return OwnLook(supporterKey: key)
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

/// The controller in hand, for the test: only while the settings are shown.
private final class PadWatch: ObservableObject {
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

struct SettingsView: View {
    @EnvironmentObject var model: AppModel
    @StateObject private var watch = PadWatch()
    @State private var game = 100.0
    @State private var voices = 100.0
    @State private var music = 80.0
    @State private var rumble = 3
    @State private var hdr = Hdr.wanted
    @State private var meet = true
    @State private var stun = ""
    @State private var own = ""
    @State private var ownOpen = false
    @State private var ownError = ""
    @State private var hostWeb = true
    @State private var relay = 0
    @State private var relayLink = ""
    @State private var accessKey = ""
    @State private var previews = true
    @State private var statsLevel = 0
    @State private var statsItems = Int(CT_STATS_DEFAULT)
    @State private var upnp = true
    @State private var hostAddress = ""
    @State private var hostPort = ""
    @State private var hostWebPort = ""
    @State private var portError = ""
    private let relayOffered = ct_relay_offered() != 0

    var body: some View {
        ScrollViewReader { scroll in
        ScrollView {
            VStack(alignment: .leading, spacing: 14) {
                HStack(alignment: .center) {
                    VStack(alignment: .leading, spacing: 2) {
                        Text("Settings").font(Ct.font(28, .heavy)).foregroundColor(Ct.text)
                        Text("Kept on this device. Sound and rumble change at once.").font(Ct.font(14)).foregroundColor(Ct.textSoft)
                    }
                    Spacer(minLength: 8)
                    Button("Done") { model.settingsOpen = false }.buttonStyle(CtButtonStyle())
                }
                .padding(.top, 18)

                // The desktop's Picture › Window (the pointer) and Decoding, before the picture's size (SettingsMore.swift)
                PictureDecodingSections()

                group("Picture") {
                    option("Picture size", "Auto takes the smaller picture when the connection is too slow for the original.") {
                        Flow(spacing: 6) {
                            ForEach([(0, "Auto"), (1, "Original"), (2, "Smaller")], id: \.0) { choice, label in
                                Button(label) { model.picture = choice }.buttonStyle(SmallButton(primary: model.picture == choice))
                            }
                        }
                    }
                    // HDR from one's own PS5, where this screen shows it (Video.swift's Hdr)
                    option("HDR", Hdr.supported
                           ? "Your own PS5 sends its picture in HDR: brighter highlights, richer colours. Friends' sessions come as their host sends them."
                           : "This screen does not show HDR, so your own PS5 sends its picture without it, and HDR from friends is shown in SDR.") {
                        Toggle("", isOn: Binding(get: { hdr && Hdr.supported }, set: { hdr = $0; Hdr.wanted = $0 }))
                            .labelsHidden().tint(Ct.buttonFrom).disabled(!Hdr.supported)
                    }
                    if model.session != nil { note("The picture size changes at the next join.") }
                    if model.consoleSession != nil { note("HDR changes when you next play your PS5.") }
                }

                // Stream quality, as the desktop's page after Picture: consoles' and game computers' (OwnViews.swift)
                OwnSettingsGroups()

                group("Stream statistics") {
                    option("Stream statistics while playing", statsLevel == 1 ? "One small line of what you choose below."
                           : statsLevel == 2 ? "Every number on a card." : "The stats button in the stream menu steps through these too.") {
                        Flow(spacing: 6) {
                            ForEach([(0, "Off"), (1, "Compact"), (2, "Detailed")], id: \.0) { level, label in
                                Button(label) { statsLevel = level; model.settings.statsLevel = level }
                                    .buttonStyle(SmallButton(primary: statsLevel == level))
                            }
                        }
                    }
                    if statsLevel == 1 {
                        ForEach(AppSettings.statsChoices, id: \.bit) { item in
                            HStack(alignment: .top, spacing: 12) {
                                VStack(alignment: .leading, spacing: 2) {
                                    Text(item.title).font(Ct.font(15, .semibold)).foregroundColor(Ct.text)
                                    Text(item.text).font(Ct.font(12)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true)
                                }
                                Spacer(minLength: 8)
                                Toggle("", isOn: Binding(get: { statsItems & item.bit != 0 }, set: { on in
                                    statsItems = on ? (statsItems | item.bit) : (statsItems & ~item.bit)
                                    model.settings.statsItems = statsItems
                                })).labelsHidden().tint(Ct.buttonFrom)
                            }
                            .padding(.vertical, 6)
                            .padding(.leading, 12)
                        }
                    }
                }

                // Picture › Rendering's Colour (SettingsMore.swift)
                ColourSection()

                WeakConnectionGroup() // the desktop's Sound & Wi-Fi › Weak connection (OwnViews.swift)

                // Sound & Wi-Fi › Devices before the volumes (SettingsMore.swift)
                DevicesSection()

                group("Sound") {
                    volume("Game sound", "What the console or computer plays.", $game) { model.settings.gameVolume = $0 }
                    ConsoleMicRows() // the console microphone at the start (OwnViews.swift)
                    volume("Voices", "Everyone in the voice chat.", $voices) { model.settings.voiceVolume = $0 }
                    volume("Room music", "The music the host plays to the room.", $music) { model.settings.musicVolume = $0 }
                }

                group("Chat") {
                    option("Preview links I post", "In sessions. Your app opens the link once to make the preview; the others never open it.") {
                        Toggle("", isOn: $previews).labelsHidden().tint(Ct.buttonFrom)
                            .onChange(of: previews) { model.settings.chatPreviews = $0 }
                    }
                }

                Color.clear.frame(height: 0).id("controllers")
                group("Controllers") {
                    option("Test", watch.name.isEmpty ? "Press a button or move a stick on your controller." : watch.name) { EmptyView() }
                    PadTestView(pad: watch.state, kind: watch.kind)
                    option("Rumble strength", "How strongly your controller rumbles when the game asks for it.") {
                        HStack(spacing: 10) {
                            Button("−") { rumble -= 1; model.settings.rumbleLevel = rumble }
                                .buttonStyle(SmallButton(primary: false)).disabled(rumble <= 0)
                            Text(AppSettings.rumbleNames[rumble]).font(Ct.font(14, .bold)).foregroundColor(Ct.text).frame(width: 96)
                            Button("+") { rumble += 1; model.settings.rumbleLevel = rumble }
                                .buttonStyle(SmallButton(primary: false)).disabled(rumble >= 5)
                            Button("Try") { model.tryRumble() }.buttonStyle(SmallButton(primary: false)).disabled(rumble == 0)
                        }
                    }
                }

                group("Controller skins") {
                    option("Your controller's look", "How your controller looks to everybody in your sessions: a free colour, or one of the project's skins. Your supporter key and codes from Ko-fi are there too.") {
                        Button("Choose your look") { model.openLooks() }.buttonStyle(SmallButton(primary: true))
                    }
                }

                group("Network & invites") {
                    option("Meeting point", meet
                           ? "Lets you in without a forwarded port on your friend's side. Each side leaves a short sealed note with its address there; nothing else passes through it."
                           : "Off: you join only through the address in the invite, so your friend needs a forwarded port.") {
                        Toggle("", isOn: $meet).labelsHidden().tint(Ct.buttonFrom)
                            .onChange(of: meet) { model.settings.meet = $0 }
                    }
                    option("Address lookup (STUN)", stun == "off"
                           ? "Never asked: your internet address is not looked up, so only the invite's address is tried."
                           : !stun.isEmpty ? "Your own server: \(stun)"
                           : "Asked only for your internet address, so the meeting point can connect you. Google's, then Cloudflare's.") {
                        Flow(spacing: 6) {
                            Button("Default") { setStun(""); ownOpen = false }.buttonStyle(SmallButton(primary: stun.isEmpty && !ownOpen))
                            Button("Never") { setStun("off"); ownOpen = false }.buttonStyle(SmallButton(primary: stun == "off"))
                            Button("Use my own…") { ownOpen = true }.buttonStyle(SmallButton(primary: ownOpen))
                        }
                    }
                    if ownOpen {
                        HStack(spacing: 8) {
                            TextField("", text: $own, prompt: Text("host:port").foregroundColor(Ct.textDim))
                                .font(Ct.font(15)).foregroundColor(Ct.text)
                                .textInputAutocapitalization(.never).autocorrectionDisabled().keyboardType(.URL)
                                .padding(.horizontal, 12).padding(.vertical, 10)
                                .background(RoundedRectangle(cornerRadius: 10).fill(Ct.field))
                                .overlay(RoundedRectangle(cornerRadius: 10).stroke(Ct.lineStrong, lineWidth: 1))
                                .onSubmit { saveOwn() }
                                .onChange(of: own) { _ in ownError = "" }
                            Button("Use") { saveOwn() }.buttonStyle(SmallButton(primary: true))
                        }
                        .padding(.top, 4)
                        if !ownError.isEmpty {
                            Text(ownError).font(Ct.font(12)).foregroundColor(Ct.bad).padding(.top, 6)
                        }
                    }
                    if model.session != nil { note("Network settings count from the next join.") }
                }

                // Network & invites › Automation, as the desktop's (SettingsMore.swift)
                AutomationSection()

                YourConsolesGroup() // the registered and the hidden consoles (OwnViews.swift)

                group("Hosting") {
                    option("Friends in a web browser", "Friends without the app join in their web browser with a link.") {
                        Toggle("", isOn: $hostWeb).labelsHidden().tint(Ct.buttonFrom)
                            .onChange(of: hostWeb) { model.settings.hostWeb = $0 }
                    }
                    option("Relay", relayText) {
                        Flow(spacing: 6) {
                            Button("Off") { setRelay(0) }.buttonStyle(SmallButton(primary: relay == 0))
                            if relayOffered {
                                Button("The project's relay") { setRelay(1) }.buttonStyle(SmallButton(primary: relay == 1))
                            }
                            Button("Your own relay") { setRelay(2) }.buttonStyle(SmallButton(primary: relay == 2))
                        }
                    }
                    if relay == 1 {
                        option("Access key", "Empty: your supporter key.") {
                            settingField("", text: $accessKey) { model.settings.hostAccessKey = $0 }
                        }
                    } else if relay == 2 {
                        settingField("controltogether-relay://…", text: $relayLink) { model.settings.hostRelayLink = $0 }
                            .padding(.top, 4)
                    }
                    // The desktop's Network page, for hosting ("Your connection"): one's own address, the ports, the router
                    option("Own internet address", "Only for a name of your own, such as myhome.dyndns.org, that stays valid when your address changes.") {
                        settingField("Found by itself", text: $hostAddress) { model.settings.hostAddress = $0 }
                    }
                    option("UDP port", "Forward it in your router only if a friend cannot connect.") {
                        settingField("Any", text: $hostPort) { savePort($0, web: false) }.keyboardType(.numberPad)
                    }
                    if hostWeb {
                        option("UDP port for browsers", "Friends in a web browser come in on a port of their own. Forward it as well if one cannot connect.") {
                            settingField(Int(hostPort).map { $0 > 0 && $0 < 65535 ? String($0 + 1) : "Any" } ?? "Any", text: $hostWebPort) {
                                savePort($0, web: true)
                            }.keyboardType(.numberPad)
                        }
                    }
                    if !portError.isEmpty { Text(portError).font(Ct.font(12)).foregroundColor(Ct.bad).padding(.top, 4) }
                    option("Open the ports on the router by itself", hostWeb
                           ? "While you share, the app asks your router (UPnP) to forward these two ports, and closes them when you stop. Some routers have this turned off."
                           : "While you share, the app asks your router (UPnP) to forward this port, and closes it when you stop. Some routers have this turned off.") {
                        Toggle("", isOn: $upnp).labelsHidden().tint(Ct.buttonFrom)
                            .onChange(of: upnp) { model.settings.hostUpnp = $0 }
                    }
                    if model.hostShare != nil || model.deviceShare.host != nil { note("Hosting settings count from the next sharing.") }
                }

                group("Notifications") { NotificationsOption() }

                group("About") {
                    let version = Bundle.main.infoDictionary?["CFBundleShortVersionString"] as? String ?? ""
                    Text("ControlTogether \(version)").font(Ct.font(15, .semibold)).foregroundColor(Ct.text)
                    Text("Core \(String(cString: ct_version())) · free software under the GNU AGPL 3.0")
                        .font(Ct.font(12)).foregroundColor(Ct.textDim).padding(.top, 2)
                    Flow(spacing: 8) {
                        Link("controltogether.com", destination: URL(string: "https://controltogether.com")!)
                            .buttonStyle(SmallButton(primary: false))
                        Link("Source code", destination: URL(string: "https://github.com/Crypto90/ControlTogether")!)
                            .buttonStyle(SmallButton(primary: false))
                    }
                    .padding(.top, 12)
                }
            }
            .frame(maxWidth: 720)
            .padding(.horizontal, 20)
            .padding(.bottom, 28)
            .frame(maxWidth: .infinity)
        }
        .background(LinearGradient(colors: [Ct.ground, Ct.field], startPoint: .top, endPoint: .bottom).ignoresSafeArea())
        .onAppear {
            // The tests' way to the controllers' part
            if CommandLine.arguments.contains("--settings-controllers") {
                DispatchQueue.main.async { scroll.scrollTo("controllers", anchor: .top) }
            }
        }
        }
        .onAppear {
            let s = model.settings
            game = Double(s.gameVolume); voices = Double(s.voiceVolume); music = Double(s.musicVolume)
            rumble = s.rumbleLevel; meet = s.meet; stun = s.stun
            own = s.stun == "off" ? "" : s.stun
            ownOpen = !s.stun.isEmpty && s.stun != "off"
            hostWeb = s.hostWeb
            previews = s.chatPreviews
            statsLevel = s.statsLevel
            statsItems = s.statsItems
            relay = s.hostRelay == 1 && !relayOffered ? 0 : s.hostRelay
            relayLink = Rooms.shown(s.hostRelayLink)
            accessKey = s.hostAccessKey
            upnp = s.hostUpnp
            hostAddress = s.hostAddress
            hostPort = s.hostPort > 0 ? String(s.hostPort) : ""
            hostWebPort = s.hostWebPort > 0 ? String(s.hostWebPort) : ""
            watch.start(model.pads)
        }
        .onDisappear { watch.stop() }
    }

    private var relayText: String {
        switch relay {
        case 1: return "For supporters: friends join through the project's server, so this device sends the game only once, and up to 16 can play."
        case 2: return "Paste your relay's link (controltogether-relay://…)."
        default: return "Friends join this device directly, and its upload carries them all. A relay helps when it cannot."
        }
    }

    /// A UDP port as typed: 1 to 65535, or empty for any.
    private func savePort(_ text: String, web: Bool) {
        let digits = text.filter(\.isNumber)
        guard digits.isEmpty || (Int(digits).map { $0 >= 1 && $0 <= 65535 } ?? false) else {
            portError = "That is no port: 1 to 65535, or empty for any."
            return
        }
        portError = ""
        if web { model.settings.hostWebPort = Int(digits) ?? 0 } else { model.settings.hostPort = Int(digits) ?? 0 }
    }

    private func setRelay(_ value: Int) {
        relay = value
        model.settings.hostRelay = value
    }

    /// A text field of the settings, kept as it is typed.
    private func settingField(_ prompt: String, text: Binding<String>, save: @escaping (String) -> Void) -> some View {
        TextField("", text: text, prompt: Text(prompt).foregroundColor(Ct.textDim))
            .font(Ct.font(15)).foregroundColor(Ct.text)
            .textInputAutocapitalization(.never).autocorrectionDisabled().keyboardType(.URL)
            .padding(.horizontal, 12).padding(.vertical, 10)
            .background(RoundedRectangle(cornerRadius: 10).fill(Ct.field))
            .overlay(RoundedRectangle(cornerRadius: 10).stroke(Ct.lineStrong, lineWidth: 1))
            .onChange(of: text.wrappedValue) { save($0.trimmingCharacters(in: .whitespacesAndNewlines)) }
    }

    private func setStun(_ value: String) {
        stun = value
        model.settings.stun = value
        ownError = ""
    }

    private func saveOwn() {
        let t = own.trimmingCharacters(in: .whitespaces)
        if ct_stun_check(t) != 0 { setStun(t) }
        else { ownError = "That is no server address. Write it as host:port, such as stun.example.org:3478." }
    }

    private func group<Content: View>(_ title: String, @ViewBuilder _ content: () -> Content) -> some View {
        VStack(alignment: .leading, spacing: 0) {
            Text(title.uppercased()).font(Ct.font(12, .bold)).foregroundColor(Ct.heading).padding(.top, 8).padding(.bottom, 10)
            CtCard { content() }
        }
    }

    /// One option: a clear title, a line that explains it, and its control.
    private func option<Control: View>(_ title: String, _ text: String, @ViewBuilder _ control: () -> Control) -> some View {
        VStack(alignment: .leading, spacing: 2) {
            Text(title).font(Ct.font(15, .semibold)).foregroundColor(Ct.text)
            Text(text).font(Ct.font(12)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true)
            control().padding(.top, 8)
        }
        .padding(.vertical, 6)
    }

    private func note(_ text: String) -> some View {
        Text(text).font(Ct.font(12)).foregroundColor(Ct.headingSoft).padding(.top, 8)
    }

    private func volume(_ title: String, _ text: String, _ value: Binding<Double>, save: @escaping (Int) -> Void) -> some View {
        VStack(alignment: .leading, spacing: 2) {
            HStack {
                VStack(alignment: .leading, spacing: 2) {
                    Text(title).font(Ct.font(15, .semibold)).foregroundColor(Ct.text)
                    Text(text).font(Ct.font(12)).foregroundColor(Ct.textDim)
                }
                Spacer()
                Text(value.wrappedValue < 0.5 ? "Off" : "\(Int(value.wrappedValue.rounded())) %").font(Ct.font(14, .bold)).foregroundColor(Ct.headingSoft)
            }
            Slider(value: value, in: 0...100, step: 1).tint(Ct.buttonFrom)
                .onChange(of: value.wrappedValue) { v in
                    save(Int(v.rounded()))
                    model.applyVolumes()
                }
        }
        .padding(.vertical, 4)
    }
}

/// A smaller button of the app's, for choices within a card.
private struct SmallButton: ButtonStyle {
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

/// What the app reads from the controller in hand: its buttons light up, the sticks and triggers move.
private struct PadTestView: View {
    let pad: PadState
    let kind: Int32

    private func b<T: BinaryInteger>(_ v: T) -> UInt32 { UInt32(v) }

    var body: some View {
        let xbox = kind == Int32(CT_CONTROLLER_XBOX) || kind == Int32(CT_CONTROLLER_OTHER)
        let names: [(UInt32, String)] = xbox ? [
            (b(CT_BUTTON_CROSS), "A"), (b(CT_BUTTON_CIRCLE), "B"), (b(CT_BUTTON_SQUARE), "X"), (b(CT_BUTTON_TRIANGLE), "Y"),
            (b(CT_BUTTON_L1), "LB"), (b(CT_BUTTON_R1), "RB"), (b(CT_BUTTON_L3), "LS"), (b(CT_BUTTON_R3), "RS"),
            (b(CT_BUTTON_SHARE), "View"), (b(CT_BUTTON_OPTIONS), "Menu"), (b(CT_BUTTON_PS), "Guide"),
        ] : [
            (b(CT_BUTTON_CROSS), "✕"), (b(CT_BUTTON_CIRCLE), "○"), (b(CT_BUTTON_SQUARE), "□"), (b(CT_BUTTON_TRIANGLE), "△"),
            (b(CT_BUTTON_L1), "L1"), (b(CT_BUTTON_R1), "R1"), (b(CT_BUTTON_L3), "L3"), (b(CT_BUTTON_R3), "R3"),
            (b(CT_BUTTON_SHARE), kind == Int32(CT_CONTROLLER_DUALSENSE) ? "Create" : "Share"), (b(CT_BUTTON_OPTIONS), "Options"),
            (b(CT_BUTTON_TOUCHPAD), "Touchpad"), (b(CT_BUTTON_PS), "PS"),
        ]
        let arrows: [(UInt32, String)] = [(b(CT_BUTTON_DPAD_UP), "↑"), (b(CT_BUTTON_DPAD_DOWN), "↓"), (b(CT_BUTTON_DPAD_LEFT), "←"), (b(CT_BUTTON_DPAD_RIGHT), "→")]
        VStack(alignment: .leading, spacing: 12) {
            HStack(spacing: 14) {
                stick(pad.lx, pad.ly, pressed: pad.buttons & UInt32(CT_BUTTON_L3) != 0)
                VStack(spacing: 8) {
                    trigger(xbox ? "LT" : "L2", pad.l2)
                    trigger(xbox ? "RT" : "R2", pad.r2)
                }
                stick(pad.rx, pad.ry, pressed: pad.buttons & UInt32(CT_BUTTON_R3) != 0)
            }
            Flow(spacing: 6) {
                ForEach(Array((arrows + names).enumerated()), id: \.offset) { _, item in
                    key(item.1, down: pad.buttons & item.0 != 0)
                }
            }
        }
        .padding(14)
        .background(RoundedRectangle(cornerRadius: 14).fill(Ct.field))
        .overlay(RoundedRectangle(cornerRadius: 14).stroke(Ct.line, lineWidth: 1))
    }

    private func key(_ label: String, down: Bool) -> some View {
        Text(label).font(Ct.font(12, .bold)).foregroundColor(down ? .white : Ct.textSoft)
            .padding(.horizontal, 11).padding(.vertical, 5)
            .background(Capsule().fill(down ? Ct.focus.opacity(0.22) : Ct.raised))
            .overlay(Capsule().stroke(down ? Ct.focus : Ct.lineStrong, lineWidth: 1))
    }

    private func trigger(_ label: String, _ value: UInt8) -> some View {
        HStack(spacing: 6) {
            Text(label).font(Ct.font(12, .bold)).foregroundColor(Ct.textSoft).frame(width: 26, alignment: .leading)
            GeometryReader { geo in
                ZStack(alignment: .leading) {
                    Capsule().fill(Ct.raised)
                    Capsule().fill(Ct.buttonGradient).frame(width: geo.size.width * CGFloat(value) / 255)
                }
            }
            .frame(height: 8)
        }
    }

    private func stick(_ x: Int16, _ y: Int16, pressed: Bool) -> some View {
        ZStack {
            Circle().fill(Ct.raised)
            Circle().stroke(pressed ? Ct.focus : Ct.lineStrong, lineWidth: 1.5)
            Circle().fill(pressed ? Ct.focus : Color.white).frame(width: 12, height: 12)
                .offset(x: CGFloat(x) / 32767 * 22, y: CGFloat(y) / 32767 * 22)
        }
        .frame(width: 64, height: 64)
    }
}
