// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Each page of Settings (Settings.swift's settingsPages), its groups in the desktop's order, as the
// Android app's ui/SettingsBody.kt. The groups that are long live in the files of their part:
// SettingsMore.swift and SettingsRendering.swift (Picture), SettingsOwn.swift (Stream quality, Your
// consoles), GuestSettings.swift (Controllers, Voice & webcam), SettingsSession.swift (General),
// SettingsPages.swift (Sound & Wi-Fi, Network & invites, This device, Setting sets, Updates & logs),
// SettingsProfile.swift.

import CTCore
import SwiftUI

struct SettingsPageBody: View {
    let key: String

    var body: some View {
        switch key {
        case "profile": ProfilePage()
        case "general": NotificationsSettings(); WhenSessionEndsSection(); WhileStreamingSection()
        case "picture": PictureDecodingSections(); PlayingTogetherGroup(); RenderingSections(); ColourSection()
        case "quality": StreamQualityGroups()
        case "sound": DevicesSection(); GameSoundGroup(); PressSoundsGroup(); CleanerVoiceSection(); WeakConnectionSection()
        case "controllers": ConnectedNowGroup(); ButtonsSection(); RumbleGroup(); TouchpadGroup()
        case "keyboard": KeysGroup()
        case "companion": CompanionGroup()
        case "voice": GuestSettingsGroups()
        case "friends": FriendsGroup()
        case "overlays": OverlaysGroup()
        case "live", "scenes", "sources", "twitch", "chat", "alerts", "actions", "elements": LivePageGroup(key: key)
        case "skins": SkinsGroup()
        case "style": StyleGroup()
        case "network": NetworkSection(); HostingGroup(); YourConnectionGroup(); AutomationSection()
        case "consoles": YourConsolesSettings()
        case "device": ThisDeviceSection()
        case "sets": SetsSection()
        case "supporter": SupporterKeyGroup(); RoomLinkGroup()
        case "updates": UpdatesSection(); LogsSection(); AboutGroup()
        default: EmptyView()
        }
    }
}

// ==================================================================== General

/// General › Notifications: friends' news while the app is not on the screen (FriendsNotify), as the desktop's.
private struct NotificationsSettings: View {
    @ObservedObject private var notify = FriendsNotify.shared
    @Environment(\.scenePhase) private var phase
    @Environment(\.settingsCollect) private var collect
    @State private var words = AppOptions.notifyWords

    private var allowed: Bool { FriendsNotify.allows(notify.status) }

    private var line: String {
        if !notify.wanted { return "Off: you see friends' news when you open the app." }
        switch notify.status {
        case .denied:
            return "iOS does not show ControlTogether's notifications. Allow them in iOS's settings, and friends' news comes while the app is closed too."
        case .notDetermined:
            return "Friend requests, new messages and friends who start hosting, also while the app is closed, once you allow notifications."
        default:
            break
        }
        if notify.refresh != .available {
            return "Background App Refresh is off for ControlTogether in iOS's settings, so friends' news comes only while the app is open."
        }
        let quiet = notify.status == .provisional ? " They arrive quietly in Notification Center until you let them show on the screen." : ""
        return "Friend requests, new messages and friends who start hosting, also while the app is closed. "
            + "iOS decides when the app may look: a few times a day at best, never after you swipe the app away, so news can come hours later. "
            + "Never while you are Busy." + quiet
    }

    /// What is in the way, and the button that takes it away.
    private var button: (String, () -> Void)? {
        switch notify.status {
        case .denied: return ("Open iOS's settings", { notify.openSystemSettings(notifications: true) })
        case .notDetermined: return ("Allow notifications", { notify.allowOnScreen() })
        case .provisional: return ("Show them on the screen", { notify.allowOnScreen() })
        default: return notify.refresh != .available ? ("Open iOS's settings", { notify.openSystemSettings(notifications: false) }) : nil
        }
    }

    var body: some View {
        SGroup("Notifications") {
            SToggle("Notifications", line, on: notify.wanted && allowed, keywords: "notify alerts friends messages news background") { want in
                notify.wanted = want
                if want && !allowed { notify.allowOnScreen() }
            }
            if notify.wanted, let b = button {
                SBlock { SButton(b.0, primary: true, action: b.1) }
            }
            SToggle("Show the words in notifications", "Off, a notification says who wrote, not what. On, anyone who sees your screen can read it.",
                    on: words, enabled: notify.wanted && allowed, keywords: "message text preview private", sub: true) { words = $0; AppOptions.notifyWords = $0 }
        }
        .onAppear { if collect == nil { notify.readStatus() } }
        .onChange(of: phase) { if $0 == .active { notify.readStatus() } }
    }
}

// ==================================================================== Picture

/// Picture › Playing together: the picture at a friend's (also in the stream menu).
private struct PlayingTogetherGroup: View {
    @EnvironmentObject var model: AppModel
    var body: some View {
        SGroup("Playing together") {
            SChoice("Picture at a friend's",
                    "Auto takes the console's own picture while your connection carries it, else a smaller one the host makes. Also in the stream menu.",
                    choices: ["Auto", "Original", "Smaller"], chosen: model.picture, keywords: "resolution quality smaller original guest join") {
                model.picture = $0
            }
            if model.session != nil { SNote("The picture size changes at the next join.") }
        }
    }
}

// ==================================================================== Sound & Wi-Fi

/// Sound & Wi-Fi › Friends' controllers: the others' button presses heard while a session shows everybody's controller
/// (web/js/presssounds.js, played by the display), and how loud, as the desktop's.
private struct PressSoundsGroup: View {
    @EnvironmentObject var model: AppModel
    @State private var on = true
    @State private var volume = 50.0
    var body: some View {
        SGroup("Friends' controllers") {
            SToggle("Hear their button presses",
                    "While a session shows everybody's controller: each friend's presses, from where their controller is drawn, as if they sat next to you. Yours stay silent. Also in your live stream.",
                    on: on, keywords: "controller sounds clicks buttons presses friends") {
                on = $0
                model.settings.pressSounds = $0
                model.applyVolumes()
            }
            SSlider("Volume", "", value: volume, range: 0...100, step: 5, shown: volume < 0.5 ? "Off" : "\(Int(volume)) %",
                    enabled: on, keywords: "controller sounds clicks loudness", sub: true, width: 210, textMinimum: 140) {
                volume = $0
                model.settings.pressVolume = Int($0)
                model.applyVolumes()
            }
        }
        .onAppear {
            on = model.settings.pressSounds
            volume = Double(model.settings.pressVolume)
        }
    }
}

/// Sound & Wi-Fi › Game sound: its volume, the sound buffer, the console's microphone.
private struct GameSoundGroup: View {
    @EnvironmentObject var model: AppModel
    @State private var game = 100.0
    var body: some View {
        SGroup("Game sound") {
            SSlider("Volume", "What the console or computer plays.", value: game, range: 0...100, step: 5, shown: game < 0.5 ? "Off" : "\(Int(game)) %",
                    keywords: "audio loudness game sound", width: 210, textMinimum: 140) {
                game = $0
                model.settings.gameVolume = Int($0)
                model.applyVolumes()
            }
            SoundBufferOption()
            ConsoleMicSettings()
        }
        .onAppear { game = Double(model.settings.gameVolume) }
    }
}

/**
 Sound & Wi-Fi's Stream statistics (in its Weak connection group, as the desktop's): off, a compact line
 of what is chosen here, or every number; the stats button in the session's menu steps through them too.
 While hosting, the guests' too.
 */
struct StatsRows: View {
    @EnvironmentObject var model: AppModel
    @State private var level = 0
    @State private var items = Int(CT_STATS_DEFAULT)
    @State private var guests = true
    @State private var guestItems = Int(CT_GUEST_DEFAULT)

    var body: some View {
        SChoice("Stream statistics while playing",
                level == 1 ? "One small line of what you choose below." : level == 2 ? "Every number on a card." : "The stats button in the stream menu steps through these too.",
                choices: ["Off", "Compact", "Detailed"], chosen: level, keywords: "stats bitrate latency fps packet loss numbers compact detailed",
                textMinimum: 180) {
            level = $0
            model.settings.statsLevel = $0
        }
        .onAppear {
            let s = model.settings
            level = s.statsLevel
            items = s.statsItems
            guests = s.guestStatsOn
            guestItems = s.guestItems
        }
        if level == 1 {
            ForEach(AppSettings.statsChoices, id: \.bit) { item in
                SToggle(item.title, item.text, on: items & item.bit != 0, sub: true) { on in
                    items = on ? (items | item.bit) : (items & ~item.bit)
                    model.settings.statsItems = items
                }
            }
        }
        // While hosting: the guests' statistics too, as the desktop's
        if level > 0 {
            SToggle("Your guests too", "While you host: a line for each guest, or in Detailed a card with every number and their frame times.", on: guests,
                    keywords: "host guests statistics each guest") {
                guests = $0
                model.settings.guestStatsOn = $0
            }
        }
        if level == 1 && guests {
            SRow("Each guest's line", "What it shows after the guest's name. A dot in front says how they do: green, amber or red.")
            ForEach(AppSettings.guestChoices, id: \.bit) { item in
                SToggle(item.title, item.text, on: guestItems & item.bit != 0, sub: true) { on in
                    guestItems = on ? (guestItems | item.bit) : (guestItems & ~item.bit)
                    model.settings.guestItems = guestItems
                }
            }
        }
    }
}

// ==================================================================== Controllers

/// Controllers › Connected now: the controller in hand and its test (every button lights up), teaching it its buttons.
private struct ConnectedNowGroup: View {
    @EnvironmentObject var model: AppModel
    @EnvironmentObject var watch: SettingsPadWatch
    @ObservedObject private var focus = SettingsFocus.shared

    var body: some View {
        SGroup("Connected now") {
            SItem("Controller test", "Press a button or move a stick on your controller: it lights up here.",
                  keywords: "test buttons sticks triggers controller connected pad") {
                SBlock {
                    VStack(alignment: .leading, spacing: 12) {
                        HStack(spacing: 12) {
                            CtIcon(name: "gamepad", color: Color(hex: 0xCDB6FF)).frame(width: 20, height: 20)
                                .frame(width: 40, height: 40).background(RoundedRectangle(cornerRadius: 12).fill(Ct.raised))
                            VStack(alignment: .leading, spacing: 2) {
                                Text(watch.name.isEmpty ? "No controller yet" : watch.name).font(Ct.font(15, .heavy)).foregroundColor(Ct.text).lineLimit(1)
                                Text("Press a button or move a stick: it lights up below. Connect one by cable or Bluetooth.")
                                    .font(Ct.font(13)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true)
                            }
                        }
                        PadTestView(pad: watch.state, kind: watch.kind)
                            .settingsFocus("padtest", shape: RoundedRectangle(cornerRadius: 14), press: {})
                        if focus.focused == "padtest" {
                            Text("Every button is tested here, Circle, L1 and R1 too. The D-pad up and down moves on.")
                                .font(Ct.font(12)).foregroundColor(Ct.headingSoft)
                        }
                    }
                }
            }
            GuestControllerOptions(pads: model.pads)
        }
    }
}

/// Controllers › Rumble: its strength, the desktop's levels on a slider, and Try.
private struct RumbleGroup: View {
    @EnvironmentObject var model: AppModel
    @State private var level = 3
    var body: some View {
        SGroup("Rumble") {
            SRow("Rumble strength", "For controllers without haptics.", keywords: "vibration vibrate force feedback intensity weak strong off", textMinimum: 150) {
                CtValueSlider(value: Double(level), range: 0...5, step: 1, shown: AppSettings.rumbleNames[min(max(level, 0), 5)], valueWidth: 80, width: 210,
                              label: "Rumble strength") {
                    level = Int($0)
                    model.settings.rumbleLevel = level
                }
                SButton("Try") { model.tryRumble() }.disabled(level == 0)
            }
        }
        .onAppear { level = model.settings.rumbleLevel }
    }
}

// ==================================================================== Play Together

/// Friends & chats: the friends and their settings are in the friends panel; it opens from here.
private struct FriendsGroup: View {
    @EnvironmentObject var model: AppModel
    var body: some View {
        SGroup("Friends") {
            SRow("Friends and chats",
                 "Your friends, chats, groups and plans. Their settings (what friends see, your friend link, your devices, the backup) are in the panel, under its settings button.",
                 keywords: "friends chats backup friend link status read receipts blocked devices") {
                SButton("Open friends", primary: true, icon: "people") { model.openFriends() }
            }
        }
    }
}

/// Overlays: the display on the game picture, whose options open over the game in a session.
private struct OverlaysGroup: View {
    @EnvironmentObject var model: AppModel
    var body: some View {
        let inSession = model.session != nil && model.hud != nil
        SGroup("On your game picture", note: "only you see it") {
            SRow("The display on the game picture",
                 inSession ? "Players, webcams and controllers over the game: what it shows, its style and where each sits. Opens over the game."
                     : "Players, webcams and controllers over the game: what it shows, its style and where each sits. In a session, here or in the stream menu.",
                 keywords: "overlay hud display players webcams controllers arrange style see-through") {
                SButton("Options…") {
                    model.settingsOpen = false
                    model.hud?.options()
                }
                .disabled(!inSession)
            }
        }
    }
}

/// Companion: its page is a web page (SettingsWeb.swift); these are its rows for the search.
private struct CompanionGroup: View {
    var body: some View {
        SGroup("") {
            SRow("Companion", "Another phone, a tablet or a computer’s browser as a second screen that shows this app and works it.",
                 keywords: "companion second screen phone tablet control panel remote browser") { EmptyView() }
            SRow("Connect a device", "Scan the code with its camera. No app is needed, it opens in the browser.", keywords: "qr code scan pair connect link") { EmptyView() }
            SRow("Your devices", "The ones you let in, and what each may do.", keywords: "devices rights forget rename") { EmptyView() }
        }
    }
}

/// The live pages (Live streaming, Stream scenes, Browser sources, Twitch, Chat, Alerts, Viewer actions, Twitch elements): their page of livesettings.html.
private struct LivePageGroup: View {
    let key: String
    var body: some View {
        let info: (title: String, text: String, hash: String, words: String) = {
            switch key {
            case "scenes": return ("Stream scenes", "Starting soon, the lobby, be right back, play with us, technical difficulties and thanks for watching: their look, music and what they say.",
                                   "scenes", "scenes starting soon lobby brb be right back countdown music look")
            case "sources": return ("Browser sources", "Web pages in your stream: alerts, goals, chat, games. Where they lie, on which picture, and their sound.",
                                    "sources", "browser source web page overlay alerts goal chat widget obs url address sound streamelements streamlabs")
            case "twitch": return ("Twitch", "Log in with your channel, what the app may do there, and your stream in the room list.", "twitch",
                                   "twitch login channel account events room list")
            case "chat": return ("Chat", "Everything your viewers write in one chat: how each platform comes in, and what the stream shows of it.", "chat",
                                 "chat messages viewers twitch youtube tiktok merged sign links hidden words join queue write")
            case "alerts": return ("Alerts", "Which events show a card, its look and sound, how long each stays, and a test of each.", "alerts",
                                   "alerts follow sub cheer bits raid channel points sound test")
            case "actions": return ("Viewer actions", "Which button your viewers may press, for what, how long, and Stop all.", "actions",
                                    "viewer actions channel points press button bits raid")
            case "elements": return ("Twitch elements", "The latest follower, sub and cheer, goals and the chat on the game picture, each placed on its own.", "elements",
                                     "twitch elements latest follower goal chat overlay")
            default: return ("Live streaming", "Where to (Twitch or another service, the stream key), the quality, and what goes into the stream.", "streaming",
                             "live stream twitch rtmp key bitrate go live obs")
            }
        }()
        SGroup("") {
            SRow(info.title, info.text, keywords: info.words) {
                SButton("Open", primary: true) {
                    LiveStream.shared.openSettings()
                    LiveStream.shared.settingsPage?.js("location.hash='#\(info.hash)'")
                }
            }
        }
    }
}

/// Controller skins: the looks page (looks.html), with the supporter key and codes from Ko-fi.
private struct SkinsGroup: View {
    @EnvironmentObject var model: AppModel
    var body: some View {
        SGroup("Your controller") {
            SRow("Your controller's look",
                 "A free colour, or one of the project's skins, and the controller's shape. Your supporter key and codes from Ko-fi are there too.",
                 keywords: "skin colour color look shape supporter key kofi code redeem") {
                SButton("Choose your look", primary: true) { model.openLooks() }
            }
        }
    }
}

/// Your style without its web page: the same page as Controller skins' (looks.html), at your nameplate, entrance and emotes.
private struct StyleGroup: View {
    @EnvironmentObject var model: AppModel
    var body: some View {
        SGroup("Your style") {
            SRow("Nameplate, entrance and emotes",
                 "Your nameplate round your picture, how you arrive in a session, and your emotes.",
                 keywords: "nameplate entrance emotes emote pack style") {
                SButton("Open") { model.openLooks() }
            }
        }
    }
}

/// Network & invites › Hosting: friends in a web browser, and the relay.
private struct HostingGroup: View {
    @EnvironmentObject var model: AppModel
    @State private var web = true
    @State private var relay = 0
    @State private var relayLink = ""
    @State private var accessKey = ""
    private let offered = ct_relay_offered() != 0

    var body: some View {
        let names = offered ? ["Off", "The project's relay", "Your own relay"] : ["Off", "Your own relay"]
        let modes = offered ? [0, 1, 2] : [0, 2]
        SGroup("Hosting") {
            SToggle("Friends in a web browser", "Friends without the app join in their web browser with a link.", on: web,
                    keywords: "browser web page link join without app") { web = $0; model.settings.hostWeb = $0 }
            SChoice("Relay",
                    relay == 1 ? "For supporters: friends join through the project's server, so this device sends the game only once, and up to 16 can play."
                        : relay == 2 ? "Paste your relay's link (controltogether-relay://…). Friends join through it, up to 16 with you."
                        : "Off: friends join this device directly, up to 8 with you.",
                    choices: names, chosen: modes.firstIndex(of: relay) ?? 0, keywords: "relay server supporter 16 players upload") {
                relay = modes[$0]
                model.settings.hostRelay = relay
            }
            if relay == 1 {
                SRow("Access key", model.settings.supporterKey.isEmpty
                     ? "Empty: your supporter key (Settings › Controller skins), which you do not have here yet." : "Empty: your supporter key.",
                     keywords: "relay access key supporter", sub: true) {
                    SField("Your supporter key", text: Binding(get: { accessKey }, set: {
                        accessKey = $0
                        model.settings.hostAccessKey = $0.trimmingCharacters(in: .whitespacesAndNewlines)
                    }), width: 260)
                }
            }
            if relay == 2 {
                SRow("Your relay's link", "As your relay shows it.", keywords: "relay link own server", sub: true) {
                    SField("controltogether-relay://…", text: Binding(get: { relayLink }, set: {
                        relayLink = $0
                        model.settings.hostRelayLink = $0.trimmingCharacters(in: .whitespacesAndNewlines)
                    }), keyboard: .URL, width: 260)
                }
            }
            if model.hostShare != nil || model.deviceShare.host != nil { SNote("Hosting settings count from the next time you share.") }
        }
        .onAppear {
            let s = model.settings
            web = s.hostWeb
            relay = s.hostRelay == 1 && !offered ? 0 : s.hostRelay
            relayLink = Rooms.shown(s.hostRelayLink)
            accessKey = s.hostAccessKey
        }
    }
}

/**
 Network & invites › Your connection, as the desktop's: one's own address on the internet, the UDP ports,
 and the router opening them by itself (UPnP), for friends who cannot get in through the meeting point.
 */
private struct YourConnectionGroup: View {
    @EnvironmentObject var model: AppModel
    @State private var upnp = true
    @State private var address = ""
    @State private var port = ""
    @State private var webPort = ""
    @State private var problem = ""

    var body: some View {
        let web = model.settings.hostWeb
        SGroup("Your connection") {
            SRow("Own internet address", "Only for a name of your own, such as myhome.dyndns.org, that stays valid when your address changes.",
                 keywords: "dyndns ddns domain public ip address", textMinimum: 200) {
                SField("Found by itself", text: Binding(get: { address }, set: {
                    address = $0
                    model.settings.hostAddress = $0.trimmingCharacters(in: .whitespacesAndNewlines)
                }), keyboard: .URL, width: 230)
                .modifier(StreamerMasked(filled: !address.isEmpty))
            }
            SRow("UDP port", "Forward it in your router only if a friend cannot connect.", keywords: "port forwarding udp router nat") {
                SField("Any", text: portText, keyboard: .numberPad, width: 120)
            }
            if web {
                SRow("UDP port for browsers", "Friends in a web browser come in on a port of their own. Forward it as well if one cannot connect.",
                     keywords: "browser port forwarding udp") {
                    SField(webHint, text: webPortText, keyboard: .numberPad, width: 120)
                }
            }
            if !problem.isEmpty { SNote(problem, color: Ct.bad) }
            SToggle("Open the ports on the router by itself", web
                    ? "While you share, the app asks your router (UPnP) to forward these two ports, and closes them when you stop. Some routers have this turned off."
                    : "While you share, the app asks your router (UPnP) to forward this port, and closes it when you stop. Some routers have this turned off.",
                    on: upnp, keywords: "upnp router port forwarding automatic") { upnp = $0; model.settings.hostUpnp = $0 }
        }
        .onAppear {
            let s = model.settings
            upnp = s.hostUpnp
            address = s.hostAddress
            port = s.hostPort > 0 ? String(s.hostPort) : ""
            webPort = s.hostWebPort > 0 ? String(s.hostWebPort) : ""
        }
    }

    private var portText: Binding<String> {
        Binding(get: { port }, set: { (typed: String) in
            port = String(typed.filter { $0.isNumber }.prefix(5))
            save(port, web: false)
        })
    }

    private var webPortText: Binding<String> {
        Binding(get: { webPort }, set: { (typed: String) in
            webPort = String(typed.filter { $0.isNumber }.prefix(5))
            save(webPort, web: true)
        })
    }

    /// The browsers' port when none is set: the next one after the UDP port.
    private var webHint: String {
        guard let p = Int(port), p > 0, p < 65535 else { return "Any" }
        return String(p + 1)
    }

    /// A UDP port as typed: 1 to 65535, or empty for any.
    private func save(_ digits: String, web: Bool) {
        guard digits.isEmpty || (Int(digits).map { $0 >= 1 && $0 <= 65535 } ?? false) else {
            problem = "That is no port: 1 to 65535, or empty for any."
            return
        }
        problem = ""
        if web { model.settings.hostWebPort = Int(digits) ?? 0 } else { model.settings.hostPort = Int(digits) ?? 0 }
    }
}

// ==================================================================== App

/// Supporter › Your supporter key: it is entered with the looks (Controller skins), with the codes from Ko-fi.
private struct SupporterKeyGroup: View {
    @EnvironmentObject var model: AppModel
    @Environment(\.settingsGo) private var go
    var body: some View {
        let valid = !model.settings.validSupporterKey.isEmpty
        SGroup("Your supporter key") {
            SRow("Key", valid ? "Yours is in. It is kept with your looks, under Controller skins, with your codes from Ko-fi."
                 : "Entered with your looks, under Controller skins, with your codes from Ko-fi.", keywords: "supporter key heart relay extras kofi") {
                if valid { Pill(text: "Valid", color: Ct.good) }
                // Settings › Controller skins, where keys and Ko-fi codes are entered
                SButton("Open") { go("skins") }
            }
            // The memberships side by side, in the shop (its "Everything, every week", web/js/shopview.js renderMembers)
            SRow("Get a key", "Unlock everything for as long as your membership on Ko-fi runs, from 4 € a month (Supporter, Streamer or Venue), or for a year with 40 € at once.",
                 keywords: "kofi support donate buy membership tiers subscription") {
                SButton("See the memberships", icon: "heart") {
                    if let open = LiveLooks.openShop { open("", "memberships") }
                    else if let u = URL(string: "https://ko-fi.com/crypto90/tiers") { UIApplication.shared.open(u) }
                }
            }
        }
    }
}

/**
 Supporter › Your room link, as the desktop's: a name of one's own for a link that always leads to the
 session one hosts (play.controltogether.com/r/name).
 */
private struct RoomLinkGroup: View {
    @EnvironmentObject var model: AppModel
    @State private var typed = ""
    @State private var saved = ""
    /// "", "free", "yours", "taken", "busy", or what went wrong.
    @State private var state = ""
    @State private var copied = false

    var body: some View {
        let valid = !model.settings.validSupporterKey.isEmpty
        SGroup("Your room link", note: valid ? "" : "With a supporter key") {
            SRow("Name", explanation, keywords: "room link name url supporter", enabled: valid, textMinimum: 200) {
                SField("YourName", text: Binding(get: { typed }, set: { v in
                    let clean = String(v.filter { $0.isASCII && ($0.isLetter || $0.isNumber || $0 == "-") }.prefix(24))
                    typed = clean
                    state = ""
                }), width: 200) { if state != "busy" { use() } }
                SButton(state == "busy" ? "Checking…" : "Use", primary: true) { use() }
                    .disabled(state == "busy" || typed.trimmingCharacters(in: .whitespaces) == saved)
            }
            if !saved.isEmpty {
                let link = RoomLinks.url(saved)
                SRow(link, "Leads to the session you host right now; while you host none, it says so.", keywords: "room link copy") {
                    SButton(copied ? "Copied" : "Copy", icon: copied ? "check" : nil) {
                        UIPasteboard.general.string = link
                        copied = true
                        DispatchQueue.main.asyncAfter(deadline: .now() + 1.5) { copied = false }
                    }
                }
            }
        }
        .onAppear {
            saved = model.settings.roomLinkName
            typed = model.settings.roomLinkSpelling.isEmpty ? model.settings.roomLinkName : model.settings.roomLinkSpelling
        }
    }

    private var explanation: String {
        switch state {
        case "free": return "Yours now. Your app keeps it pointing at the session you host."
        case "yours": return "Already yours."
        case "taken": return "Somebody else has this name. Try another one."
        case "", "busy":
            return "3 to 24 of a–z, 0–9 and -, with capitals as you like them in your room's previews; the link itself is in small letters. Whoever has the link can join like with an invite; with Ask to join you let each one in."
        default: return state
        }
    }

    private func use() {
        let settings = model.settings
        let t = typed.trimmingCharacters(in: .whitespaces)
        let name = t.lowercased()
        if t.isEmpty {
            settings.roomLinkName = ""
            settings.roomLinkSpelling = ""
            saved = ""
            state = ""
            return
        }
        guard RoomLinks.nameIn("r/" + name) == name else {
            state = "3 to 24 of a–z, A–Z, 0–9 and -, starting and ending with a letter or digit."
            return
        }
        state = "busy"
        let key = settings.validSupporterKey
        Task { @MainActor in
            let answer = await RoomLinks.check(name: name, key: key)
            state = answer
            if answer == "free" || answer == "yours" {
                settings.roomLinkName = name
                settings.roomLinkSpelling = t != name ? t : ""
                saved = name
            }
        }
    }
}

/// Updates & logs › About: the version, the core, the project's page and source code, the credits and license.
private struct AboutGroup: View {
    var body: some View {
        let version = Bundle.main.infoDictionary?["CFBundleShortVersionString"] as? String ?? ""
        SGroup("About") {
            SRow("ControlTogether \(version)", "Core \(String(cString: ct_version())) · free software under the GNU AGPL 3.0", keywords: "version about license") {
                SButton("controltogether.com") { if let u = URL(string: "https://controltogether.com") { UIApplication.shared.open(u) } }
                SButton("Source code") { if let u = URL(string: "https://github.com/Crypto90/ControlTogether") { UIApplication.shared.open(u) } }
            }
            CreditsView()
        }
    }
}

// ==================================================================== the controller test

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
