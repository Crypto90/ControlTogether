// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// What the desktop's command line and local automation do (docs/automation.md), on iPhone and iPad:
//
// - The command line (`join <invite>`, `share`, `stream <console>`, `list`) as actions for Shortcuts
//   and Siri (App Intents): Join a session, Share this device, Play my console; and as the quick
//   actions of the app's icon (a long press): Join, This device, one's consoles, the last session.
// - The local automation (Settings › Automation, off until switched on): the session's status,
//   lock, how everybody plays, let in, remove, write in the chat, as actions for Shortcuts. iOS runs
//   them only for this device's own user, so they need no key.

import AppIntents
import CTCore
import SwiftUI
import UIKit

final class Automation: ObservableObject {
    static let shared = Automation()

    enum Action: Equatable {
        /// `asked`: from Shortcuts or Siri, so the player is asked first (OutsideInvite); not from the icon's own actions.
        case join(String, asked: Bool)
        case shareDevice
        case play(String)
    }

    /// What a shortcut, Siri or a quick action asked for, until the app has done it.
    @Published var pending: Action?
    /// The app's model, for the session actions (set by AutomationHook).
    weak var model: AppModel?

    /// Local automation: off until it is switched on.
    static var on: Bool {
        get { UserDefaults.standard.bool(forKey: "automation_on") }
        set { UserDefaults.standard.set(newValue, forKey: "automation_on") }
    }

    /// The icon's quick actions: Join and This device, one's consoles and the last session.
    static func refreshQuickActions() {
        var items: [UIApplicationShortcutItem] = [
            UIApplicationShortcutItem(type: "join", localizedTitle: "Join", localizedSubtitle: "With a link or room code",
                                      icon: UIApplicationShortcutIcon(systemImageName: "person.2"), userInfo: nil),
            UIApplicationShortcutItem(type: "share-device", localizedTitle: "This device", localizedSubtitle: "Share this device with friends",
                                      icon: UIApplicationShortcutIcon(systemImageName: "rectangle.on.rectangle"), userInfo: nil),
        ]
        for c in ConsoleStore().list.prefix(2) {
            let name = c.name.isEmpty ? (c.ps5 ? "PS5" : "PS4") : c.name
            items.append(UIApplicationShortcutItem(type: "play", localizedTitle: "Play \(name)", localizedSubtitle: nil,
                                                   icon: UIApplicationShortcutIcon(systemImageName: "gamecontroller"),
                                                   userInfo: ["console": c.id as NSString]))
        }
        if let r = Recent.load().first {
            items.append(UIApplicationShortcutItem(type: "join", localizedTitle: r.host.isEmpty ? "Join again" : "\(r.host)'s session",
                                                   localizedSubtitle: "Join again", icon: UIApplicationShortcutIcon(systemImageName: "arrow.uturn.right"),
                                                   userInfo: ["invite": r.invite as NSString]))
        }
        UIApplication.shared.shortcutItems = items
    }

    /// A quick action of the icon; true when it was one of the app's.
    func quickAction(_ item: UIApplicationShortcutItem) -> Bool {
        switch item.type {
        case "join": pending = .join(item.userInfo?["invite"] as? String ?? "", asked: false)
        case "share-device": pending = .shareDevice
        case "play": pending = .play(item.userInfo?["console"] as? String ?? "")
        default: return false
        }
        return true
    }

    // ---- The session's actions (the local automation)

    enum Failure: Error, CustomLocalizedStringResourceConvertible {
        case off, notShared, bad(String)
        var localizedStringResource: LocalizedStringResource {
            switch self {
            case .off: return "Local automation is off: Settings › Automation"
            case .notShared: return "No session is shared right now"
            case .bad(let why): return LocalizedStringResource(stringLiteral: why)
            }
        }
    }

    /// The room shared from here, when the local automation may run it.
    @MainActor func host() throws -> HostShare {
        guard Self.on else { throw Failure.off }
        guard let h = model?.hostShare else { throw Failure.notShared }
        return h
    }

    /// As the desktop's GET /v1/status.
    @MainActor func status() -> String {
        var o: [String: Any] = ["ok": true, "api": 1, "app": "ControlTogether",
                                "version": Bundle.main.object(forInfoDictionaryKey: "CFBundleShortVersionString") as? String ?? ""]
        if let h = model?.hostShare {
            let modes = ["turns": "one-at-a-time", "host": "only-me", "each": "each-their-own"]
            var invites: [String: Any] = ["app": h.invite]
            if !h.web.isEmpty { invites["web"] = h.web }
            if !h.code.isEmpty { invites["code"] = h.code }
            o["session"] = [
                "hosting": true, "guest": false, "public": h.isPublic, "locked": h.locked, "mode": modes[h.mode] ?? "together",
                "invites": invites,
                "players": h.players.map { p in
                    ["slot": p.slot, "name": p.name, "host": p.host, "canPlay": p.canControl || p.host, "inControl": p.inControl,
                     "web": p.web, "voice": p.media & 1 != 0, "camera": p.media & 4 != 0, "controller": p.controller != 0, "battery": p.battery]
                },
                "waiting": h.pending.map { ["id": $0.id, "name": $0.name, "web": $0.web] },
            ] as [String: Any]
        } else {
            o["session"] = NSNull()
        }
        let data = (try? JSONSerialization.data(withJSONObject: o, options: [.sortedKeys])) ?? Data()
        return String(data: data, encoding: .utf8) ?? "{}"
    }
}

/// Runs what was asked, in the app's window: a session to join, this device's share sheet, one's own console.
struct AutomationHook: ViewModifier {
    @ObservedObject var model: AppModel
    @ObservedObject private var automation = Automation.shared
    @State private var deviceSetup = false

    func body(content: Content) -> some View {
        content
            .onAppear {
                automation.model = model
                AppCompanion.shared.start(model)
                Automation.refreshQuickActions()
                if let a = automation.pending { run(a) }
            }
            .onReceive(automation.$pending.compactMap { $0 }) { run($0) }
            .onReceive(NotificationCenter.default.publisher(for: UIApplication.willResignActiveNotification)) { _ in
                Automation.refreshQuickActions()
            }
            .overlay {
                if deviceSetup {
                    ZStack {
                        Color.black.opacity(0.5).ignoresSafeArea().onTapGesture { deviceSetup = false }
                        ShareSetupView(kind: .device, start: { choice in
                            deviceSetup = false
                            model.shareDevice(choice)
                        }, cancel: { deviceSetup = false })
                    }
                    .environmentObject(model)
                }
            }
    }

    private func run(_ a: Automation.Action) {
        automation.pending = nil
        switch a {
        case .join(let text, let asked):
            let t = text.trimmingCharacters(in: .whitespacesAndNewlines)
            guard !t.isEmpty else { return } // the quick action: the start page, its Join at the top
            if Rooms.isRoomCode(t) {
                Task { @MainActor in
                    do {
                        let invite = try await Rooms.resolve(code: t)
                        join(invite, asked: asked)
                    } catch {
                        model.notice = error.localizedDescription
                    }
                }
            } else if Rooms.isInvite(t) {
                join(t, asked: asked)
            } else {
                model.notice = "That is neither an invite link nor a room code (twelve digits)."
            }
        case .shareDevice:
            if model.hostShare == nil && model.consoleSession == nil { deviceSetup = true }
        case .play(let which):
            guard model.session == nil && model.consoleSession == nil else { return }
            if let c = ConsoleStore().list.first(where: { $0.id == which || $0.name.caseInsensitiveCompare(which) == .orderedSame || $0.host == which }) {
                model.playConsole(c)
            } else if let g = GameComputerStore().list.first(where: { $0.id == which || $0.name.caseInsensitiveCompare(which) == .orderedSame || $0.address == which }) {
                model.playComputer(g)
            } else {
                model.notice = "No configuration found for '\(which)'"
            }
        }
    }

    private func join(_ invite: String, asked: Bool) {
        if asked { return model.open(Rooms.shown(invite)) }
        if model.session != nil { model.leave() }
        model.join(Rooms.shown(invite))
    }
}

// ---- The icon's quick actions: iOS hands them to the window's scene

/// The scene's delegate beside SwiftUI's own, for the quick actions alone.
final class QuickActionScene: NSObject, UIWindowSceneDelegate {
    func windowScene(_ windowScene: UIWindowScene, performActionFor shortcutItem: UIApplicationShortcutItem,
                     completionHandler: @escaping (Bool) -> Void) {
        completionHandler(Automation.shared.quickAction(shortcutItem))
    }
}

extension FriendsAppDelegate {
    /// The window's scene with the quick actions' delegate; one that started the app is done at once.
    @objc(application:configurationForConnectingSceneSession:options:)
    func application(_ application: UIApplication, configurationForConnecting connectingSceneSession: UISceneSession,
                     options: UIScene.ConnectionOptions) -> UISceneConfiguration {
        if let item = options.shortcutItem { _ = Automation.shared.quickAction(item) }
        let config = UISceneConfiguration(name: connectingSceneSession.configuration.name, sessionRole: connectingSceneSession.role)
        config.delegateClass = QuickActionScene.self
        return config
    }
}

// ---- Shortcuts and Siri

/// One's own console or game computer, as Shortcuts lists them.
struct ConsoleEntity: AppEntity {
    static var typeDisplayRepresentation: TypeDisplayRepresentation = "Console"
    static var defaultQuery = ConsoleQuery()
    let id: String
    let name: String
    var displayRepresentation: DisplayRepresentation { DisplayRepresentation(title: "\(name)") }

    static var all: [ConsoleEntity] {
        ConsoleStore().list.map { ConsoleEntity(id: $0.id, name: $0.name.isEmpty ? ($0.ps5 ? "PS5" : "PS4") : $0.name) }
            + GameComputerStore().list.map { ConsoleEntity(id: $0.id, name: $0.name) }
    }
}

struct ConsoleQuery: EntityQuery {
    func entities(for identifiers: [String]) async throws -> [ConsoleEntity] {
        ConsoleEntity.all.filter { identifiers.contains($0.id) }
    }

    func suggestedEntities() async throws -> [ConsoleEntity] { ConsoleEntity.all }
}

struct JoinSessionIntent: AppIntent {
    static var title: LocalizedStringResource = "Join a session"
    static var description = IntentDescription("Joins a friend's session with the invite link they sent, or the room code from their screen. The app asks first.")
    static var openAppWhenRun = true
    @Parameter(title: "Invite link or room code") var invite: String

    @MainActor func perform() async throws -> some IntentResult {
        Automation.shared.pending = .join(invite, asked: true)
        return .result()
    }
}

struct ShareThisDeviceIntent: AppIntent {
    static var title: LocalizedStringResource = "Share this device"
    static var description = IntentDescription("Opens sharing this device's screen with friends: who gets in, then iOS's window that starts it.")
    static var openAppWhenRun = true

    @MainActor func perform() async throws -> some IntentResult {
        Automation.shared.pending = .shareDevice
        return .result()
    }
}

struct PlayConsoleIntent: AppIntent {
    static var title: LocalizedStringResource = "Play my console"
    static var description = IntentDescription("Plays your own PS5, PS4 or game computer, as set up in the app.")
    static var openAppWhenRun = true
    @Parameter(title: "Console") var console: ConsoleEntity

    @MainActor func perform() async throws -> some IntentResult {
        Automation.shared.pending = .play(console.id)
        return .result()
    }
}

struct SessionStatusIntent: AppIntent {
    static var title: LocalizedStringResource = "Session status"
    static var description = IntentDescription("Who is in the session shared from here, who waits, the invites: as JSON, as the desktop's automation gives it.")

    @MainActor func perform() async throws -> some IntentResult & ReturnsValue<String> {
        guard Automation.on else { throw Automation.Failure.off }
        return .result(value: Automation.shared.status())
    }
}

struct SaveClipIntent: AppIntent {
    static var title: LocalizedStringResource = "Save a clip"
    static var description = IntentDescription("Keeps the last seconds of what plays in the app, to make a video of them.")

    @MainActor func perform() async throws -> some IntentResult {
        guard Automation.on else { throw Automation.Failure.off }
        guard Clips.shared.wanted else { throw Automation.Failure.bad("Clips are switched off (Settings › General)") }
        guard Clips.shared.on, let model = Automation.shared.model else { throw Automation.Failure.bad("Nothing plays right now") }
        model.saveClip()
        return .result()
    }
}

struct LockSessionIntent: AppIntent {
    static var title: LocalizedStringResource = "Lock the session"
    static var description = IntentDescription("Nobody new gets in (who was in may come back), or everybody with the invite again.")
    @Parameter(title: "Locked", default: true) var locked: Bool

    @MainActor func perform() async throws -> some IntentResult {
        try Automation.shared.host().lock(locked)
        return .result()
    }
}

enum PlayModeEntity: String, AppEnum {
    case together, oneAtATime, onlyMe
    static var typeDisplayRepresentation: TypeDisplayRepresentation = "How everybody plays"
    static var caseDisplayRepresentations: [PlayModeEntity: DisplayRepresentation] = [
        .together: "Together", .oneAtATime: "One at a time", .onlyMe: "Only me",
    ]
}

struct PlayModeIntent: AppIntent {
    static var title: LocalizedStringResource = "How everybody plays"
    static var description = IntentDescription("Together, One at a time or Only me, for the session shared from your console or game computer.")
    @Parameter(title: "How everybody plays") var mode: PlayModeEntity

    @MainActor func perform() async throws -> some IntentResult {
        let h = try Automation.shared.host()
        guard !h.device else { throw Automation.Failure.bad("Friends watch this device's screen: there is no controller to share") }
        h.setMode(mode == .together ? 0 : mode == .oneAtATime ? 1 : 2)
        return .result()
    }
}

struct RemoveGuestIntent: AppIntent {
    static var title: LocalizedStringResource = "Remove a guest"
    static var description = IntentDescription("Takes a guest out of the session shared from here, by their name or place (1 and up).")
    @Parameter(title: "Name or place") var who: String

    @MainActor func perform() async throws -> some IntentResult {
        let h = try Automation.shared.host()
        guard let p = h.players.first(where: { !$0.host && ($0.name.caseInsensitiveCompare(who) == .orderedSame || String($0.slot) == who) }) else {
            throw Automation.Failure.bad("No guest has this name or place")
        }
        h.kick(p.slot)
        return .result()
    }
}

struct LetInIntent: AppIntent {
    static var title: LocalizedStringResource = "Let in"
    static var description = IntentDescription("Lets somebody who waits in, or not, by their name.")
    @Parameter(title: "Name") var who: String
    @Parameter(title: "Let in", default: true) var allow: Bool

    @MainActor func perform() async throws -> some IntentResult {
        let h = try Automation.shared.host()
        guard let k = h.pending.first(where: { $0.name.caseInsensitiveCompare(who) == .orderedSame || $0.id == who }) else {
            throw Automation.Failure.bad("Nobody with this name waits")
        }
        h.admit(k, allow)
        return .result()
    }
}

struct SayIntent: AppIntent {
    static var title: LocalizedStringResource = "Write in the chat"
    static var description = IntentDescription("Writes in the session's chat as the host (at most 400 bytes).")
    @Parameter(title: "Text") var text: String

    @MainActor func perform() async throws -> some IntentResult {
        let h = try Automation.shared.host()
        let t = text.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !t.isEmpty, t.utf8.count <= 400 else { throw Automation.Failure.bad("The text is 1 to 400 bytes") }
        h.say(t, previews: false)
        return .result()
    }
}

/// What Siri and Spotlight offer without setting anything up.
struct ControlTogetherShortcuts: AppShortcutsProvider {
    static var appShortcuts: [AppShortcut] {
        AppShortcut(intent: JoinSessionIntent(), phrases: ["Join a session in \(.applicationName)"])
        AppShortcut(intent: ShareThisDeviceIntent(), phrases: ["Share this device with \(.applicationName)"])
        AppShortcut(intent: PlayConsoleIntent(), phrases: ["Play my console with \(.applicationName)", "Play \(\.$console) with \(.applicationName)"])
    }
}
