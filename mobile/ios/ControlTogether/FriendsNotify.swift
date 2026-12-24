// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Friends' news as iOS's notifications while the app is not in front: friend requests, new
// messages and friends who start hosting, as the desktop's tray says them (the page's words,
// web/js/friends/check.js). As on Android (FriendsNotify.kt), two ways in:
//
// - the app's own Friends (FriendsWeb) while iOS lets the app run in the background: what they
//   tell comes here instead of the notice on the screen;
// - iOS's background app refresh (BGAppRefreshTask): now and then, when iOS decides (it learns
//   when the app is used; never after the app was swiped away, with Background App Refresh off or
//   in Low Power Mode), the page looks into its inboxes once, in a web view without a window
//   (FriendsCheck), and what came is shown. There is no push without Apple's push service, which
//   the project does without.
//
// Settings › Notifications switches it off. Notifications come quietly (Notification Center only)
// until iOS is asked to show them on the screen there. A tap opens Friends at that chat.

import BackgroundTasks
import Combine
import SwiftUI
import UIKit
import UserNotifications
import WebKit

/// The app's delegate, for what iOS wants before the start is over: the look in the background and the taps on notifications.
final class FriendsAppDelegate: NSObject, UIApplicationDelegate {
    func application(_ application: UIApplication, didFinishLaunchingWithOptions launchOptions: [UIApplication.LaunchOptionsKey: Any]?) -> Bool {
        FriendsNotify.shared.register()
        return true
    }
}

/// For answers that can come twice (in time, and too late): only the first counts. On the main thread.
final class Once {
    private var done = false
    /// True the first time only.
    func first() -> Bool {
        if done { return false }
        done = true
        return true
    }
}

final class FriendsNotify: NSObject, ObservableObject, UNUserNotificationCenterDelegate {
    static let shared = FriendsNotify()
    /// In Info.plist (BGTaskSchedulerPermittedIdentifiers, project.yml).
    static let task = "net.gamernova.controltogether.friends"
    private static let maxLines = 6

    /// A notification was tapped: the chat to open Friends at ("" for the lists), until the app has done it.
    @Published var opened: String?
    /// What iOS allows, for Settings › Notifications.
    @Published private(set) var status: UNAuthorizationStatus = .notDetermined
    @Published private(set) var refresh: UIBackgroundRefreshStatus = .available

    private let d = UserDefaults.standard
    /// One notification at a time: one per chat, which takes the lines of the one still shown.
    private let posting = DispatchQueue(label: "ct-friends-notify")
    /// The app's Friends (FriendsWeb): a look while they are there goes through them.
    weak var live: FriendsWeb?
    private var running: FriendsCheck?

    /// Settings › Notifications: wanted (on by default).
    var wanted: Bool {
        get { d.object(forKey: "friends_notify") as? Bool ?? true }
        set {
            d.set(newValue, forKey: "friends_notify")
            objectWillChange.send()
            schedule()
        }
    }

    /// Friends are on here, as the page says: the looks run only while they are.
    private var friendsAreOn: Bool { d.bool(forKey: "friends_on") }

    private var name: String { d.string(forKey: "name") ?? UIDevice.current.name }

    /// Quiet (Notification Center), on the screen, or for now (App Clips): iOS shows them.
    static func allows(_ s: UNAuthorizationStatus) -> Bool {
        switch s {
        case .authorized, .provisional, .ephemeral: return true
        default: return false
        }
    }

    // ---------------------------------------------------------------- the start

    func register() {
        UNUserNotificationCenter.current().delegate = self
        let ok = BGTaskScheduler.shared.register(forTaskWithIdentifier: Self.task, using: nil) { [weak self] task in
            guard let self, let task = task as? BGAppRefreshTask else {
                task.setTaskCompleted(success: false)
                return
            }
            self.handle(task)
        }
        if !ok { NSLog("ControlTogether friends: iOS took no look in the background") }
        // The next look is asked for whenever the app goes to the background
        NotificationCenter.default.addObserver(forName: UIApplication.didEnterBackgroundNotification, object: nil, queue: .main) { [weak self] _ in
            self?.schedule()
        }
        NotificationCenter.default.addObserver(forName: UIApplication.didBecomeActiveNotification, object: nil, queue: .main) { [weak self] _ in
            self?.readStatus()
        }
        if CommandLine.arguments.contains("--friends-check") { testCheck() } // the tests' way in
        readStatus()
    }

    func readStatus() {
        UNUserNotificationCenter.current().getNotificationSettings { s in
            DispatchQueue.main.async { [self] in
                status = s.authorizationStatus
                refresh = UIApplication.shared.backgroundRefreshStatus
            }
        }
    }

    // ---------------------------------------------------------------- permission

    /// Friends came on (or went off) here, as the page says. On: notifications that come quietly,
    /// which iOS allows without asking (Settings › Notifications asks for them on the screen).
    func friendsOn(_ on: Bool) {
        guard on != friendsAreOn || (on && status == .notDetermined) else { return }
        d.set(on, forKey: "friends_on")
        if on && wanted {
            UNUserNotificationCenter.current().getNotificationSettings { [weak self] s in
                guard s.authorizationStatus == .notDetermined else { return }
                UNUserNotificationCenter.current().requestAuthorization(options: [.alert, .sound, .provisional]) { _, _ in
                    self?.readStatus()
                }
            }
        }
        if !on { BGTaskScheduler.shared.cancel(taskRequestWithIdentifier: Self.task) }
    }

    /// iOS's question whether notifications may show on the screen (once); after a no, iOS's own page.
    func allowOnScreen() {
        if status == .denied {
            openSystemSettings(notifications: true)
            return
        }
        UNUserNotificationCenter.current().requestAuthorization(options: [.alert, .sound]) { [weak self] _, _ in
            self?.readStatus()
        }
    }

    /// iOS's page for the app's notifications, or for the app (Background App Refresh is there).
    func openSystemSettings(notifications: Bool) {
        let page = notifications ? UIApplication.openNotificationSettingsURLString : UIApplication.openSettingsURLString
        if let url = URL(string: page) { UIApplication.shared.open(url) }
    }

    // ---------------------------------------------------------------- the looks in the background

    /// The next look, if one is wanted: iOS decides when (not before 15 minutes from now).
    func schedule() {
        guard wanted, friendsAreOn else {
            BGTaskScheduler.shared.cancel(taskRequestWithIdentifier: Self.task)
            return
        }
        UNUserNotificationCenter.current().getNotificationSettings { s in
            guard Self.allows(s.authorizationStatus) else {
                BGTaskScheduler.shared.cancel(taskRequestWithIdentifier: Self.task)
                return
            }
            let request = BGAppRefreshTaskRequest(identifier: Self.task)
            request.earliestBeginDate = Date(timeIntervalSinceNow: 15 * 60)
            do {
                try BGTaskScheduler.shared.submit(request)
            } catch {
                // The simulator has none; nor has a device with Background App Refresh off
                NSLog("ControlTogether friends: no look in the background asked for: %@", "\(error)")
            }
        }
    }

    private func handle(_ task: BGAppRefreshTask) {
        schedule()
        let once = Once()
        let complete = { (ok: Bool) in
            DispatchQueue.main.async { if once.first() { task.setTaskCompleted(success: ok) } }
        }
        task.expirationHandler = { [weak self] in
            DispatchQueue.main.async {
                self?.running?.cancel()
                complete(false)
            }
        }
        DispatchQueue.main.async { [self] in look(test: false) { complete($0) } }
    }

    /**
     * One look: through the app's own Friends while they are up (their page has the friends), else
     * with a page of its own. `done` comes once what came is shown. On the main thread.
     */
    func look(test: Bool, _ done: @escaping (Bool) -> Void) {
        if !test {
            guard wanted, friendsAreOn, UIApplication.shared.applicationState != .active else {
                done(true)
                return
            }
            if let web = live, web.ready {
                web.check(timeout: 20) { [weak self] answered in
                    guard let self else { return done(false) }
                    if answered { self.afterShown { done(true) } } else { self.lookAlone(test: test, done) }
                }
                return
            }
        }
        lookAlone(test: test, done)
    }

    private func lookAlone(test: Bool, _ done: @escaping (Bool) -> Void) {
        let check = FriendsCheck(name: name)
        running = check
        check.run(timeout: 25) { [weak self] answer in
            guard let self else { return done(false) }
            self.running = nil
            guard let answer else {
                NSLog("ControlTogether friends: a look in the background gave no answer")
                return done(false)
            }
            let state = answer["state"] as? String ?? ""
            let items = answer["items"] as? [[String: Any]] ?? []
            NSLog("ControlTogether friends: a look in the background: %@, %d to tell", state, items.count)
            switch state {
            case "ok":
                items.forEach { self.show($0) }
            case "off":
                // Friends were switched off here: no more looks until they are on again
                if !test { self.friendsOn(false) }
            case "elsewhere":
                // The app's own Friends came up meanwhile: they look
                if !test, let web = self.live, web.ready {
                    web.check(timeout: 15) { _ in self.afterShown { done(true) } }
                    return
                }
            default:
                break
            }
            self.afterShown { done(state == "ok") }
        }
    }

    /// The tests' look (mobile.yml): once the app is in the background, whatever the settings say; its answer goes into the log.
    private func testCheck() {
        let once = Once()
        let start = { [weak self] in
            guard let self, once.first() else { return }
            // As long as iOS gives a look in the background
            let bg = UIApplication.shared.beginBackgroundTask(withName: "friends-check", expirationHandler: nil)
            NSLog("ControlTogether friends: the tests' look, the app in the background: %@",
                  UIApplication.shared.applicationState == .background ? "yes" : "no")
            self.look(test: true) { _ in UIApplication.shared.endBackgroundTask(bg) }
        }
        NotificationCenter.default.addObserver(forName: UIApplication.didEnterBackgroundNotification, object: nil, queue: .main) { _ in start() }
        DispatchQueue.main.asyncAfter(deadline: .now() + 15) { start() }
        // The tests send the app to the background only after this line: before it, the going would be missed
        NSLog("ControlTogether friends: the tests' look waits for the background")
    }

    // ---------------------------------------------------------------- the app's own Friends

    /**
     * An event of the app's Friends ({type: 'event', note, …}): a notification while the app is not
     * in front. True if it is not (so it shows no notice of its own then).
     */
    func fromPage(_ m: [String: Any]) -> Bool {
        guard UIApplication.shared.applicationState != .active else { return false }
        if var note = m["note"] as? [String: Any] {
            note["lines"] = [note["body"] as? String ?? ""]
            note["count"] = 1
            show(note)
        }
        return true
    }

    // ---------------------------------------------------------------- notifications

    /// After the notifications asked for so far are with iOS.
    private func afterShown(_ then: @escaping () -> Void) {
        posting.async { DispatchQueue.main.async(execute: then) }
    }

    /**
     * One notification ({kind, chat, tag, title, body, lines, count}, as check.js makes them): one
     * per chat, which keeps the newest lines of the one still shown.
     */
    func show(_ item: [String: Any]) {
        guard wanted else { return }
        let kind = item["kind"] as? String ?? ""
        let tag = (item["tag"] as? String).flatMap { $0.isEmpty ? nil : $0 } ?? "psrpt-friends"
        let chat = item["chat"] as? String ?? ""
        let title = item["title"] as? String ?? ""
        // Show the words in notifications (Settings › Notifications): off, who wrote and not what
        let words = AppOptions.notifyWords || kind != "message"
        let count = max(1, item["count"] as? Int ?? 1)
        let said = item["body"] as? String ?? ""
        let fresh = !words ? [] : (item["lines"] as? [String]).flatMap { $0.isEmpty ? nil : $0 } ?? [said]
        let body = words ? said : "New message"
        posting.async {
            let center = UNUserNotificationCenter.current()
            let wait = DispatchSemaphore(value: 0)
            let shown = NSMutableDictionary()
            if kind == "message" {
                center.getDeliveredNotifications { list in
                    shown.addEntries(from: list.first { $0.request.identifier == tag }?.request.content.userInfo ?? [:])
                    wait.signal()
                }
                wait.wait()
            }
            let before = shown as? [AnyHashable: Any] ?? [:]
            let lines = !words ? [] : Array((((before["lines"] as? [String]) ?? []) + fresh).suffix(Self.maxLines))
            let total = (before["count"] as? Int ?? 0) + count
            let content = UNMutableNotificationContent()
            content.title = title
            content.body = lines.count > 1 ? lines.joined(separator: "\n") : !words && total > 1 ? "\(total) new messages" : body
            if total > 1 { content.subtitle = "\(total) new messages" }
            content.threadIdentifier = tag
            content.sound = .default
            content.userInfo = ["chat": chat, "kind": kind, "lines": lines, "count": total]
            center.add(UNNotificationRequest(identifier: tag, content: content, trigger: nil)) { error in
                if let error { NSLog("ControlTogether friends: no notification: %@", "\(error)") }
                wait.signal()
            }
            wait.wait()
        }
    }

    // ---- UNUserNotificationCenterDelegate

    /// One that comes while the app is in front (it went to the front meanwhile): as a banner all the same.
    func userNotificationCenter(_ center: UNUserNotificationCenter, willPresent notification: UNNotification,
                                withCompletionHandler completionHandler: @escaping (UNNotificationPresentationOptions) -> Void) {
        completionHandler([.banner, .list])
    }

    /// A tap: Friends open at its chat.
    func userNotificationCenter(_ center: UNUserNotificationCenter, didReceive response: UNNotificationResponse,
                                withCompletionHandler completionHandler: @escaping () -> Void) {
        let chat = response.notification.request.content.userInfo["chat"] as? String ?? ""
        DispatchQueue.main.async { [self] in opened = chat }
        completionHandler()
    }
}

/**
 * One look into friends' inboxes without the app on the screen: the page (friends.html?check, from
 * the app's files at ctapp://app, the same origin and storage as the app's Friends) in a web view
 * of its own without a window, which reads what came as the panel does, stores it, and says what to
 * notify. Its requests to the friends server go through here, as FriendsWeb's do. Made and used on
 * the main thread, for one look.
 */
final class FriendsCheck: NSObject, WKScriptMessageHandler {
    private let name: String
    private let files = AppPageFiles()
    private var view: WKWebView?
    private var done: (([String: Any]?) -> Void)?

    init(name: String) {
        self.name = name
    }

    /// `done` gets the page's answer ({state, items, news}), or nil if it gave none in time; once.
    func run(timeout: TimeInterval, done: @escaping ([String: Any]?) -> Void) {
        self.done = done
        let config = WKWebViewConfiguration()
        config.setURLSchemeHandler(files, forURLScheme: "ctapp")
        config.userContentController.add(self, name: "ct")
        config.websiteDataStore = .default()
        // In no window: it works all the same (FriendsWeb)
        if #available(iOS 17.0, *) { config.preferences.inactiveSchedulingPolicy = .none }
        let v = WKWebView(frame: CGRect(x: 0, y: 0, width: 360, height: 640), configuration: config)
        view = v
        v.load(URLRequest(url: URL(string: "ctapp://app/friends.html?check=1")!))
        DispatchQueue.main.asyncAfter(deadline: .now() + timeout) { [weak self] in self?.finish(nil) }
    }

    func cancel() { finish(nil) }

    private func finish(_ answer: [String: Any]?) {
        guard let d = done else { return }
        done = nil
        if let v = view {
            v.stopLoading()
            v.configuration.userContentController.removeScriptMessageHandler(forName: "ct")
        }
        view = nil
        d(answer)
    }

    func userContentController(_ controller: WKUserContentController, didReceive message: WKScriptMessage) {
        guard let m = message.body as? [String: Any], let type = m["type"] as? String else { return }
        switch type {
        case "ready":
            guard m["secure"] as? Bool == true else {
                NSLog("ControlTogether friends: no WebCrypto in the web view")
                return finish(nil)
            }
            // Awaited: WebKit keeps the page's process going in the background until the look is done
            // (The Objective-C call, as in FriendsWeb.check)
            view?.__callAsyncJavaScript("await ctFriendsCheck.run(name); return true", arguments: ["name": name], inFrame: nil, in: .page) { _, _ in }
        case "fetch":
            forward(id: m["id"] as? Int ?? 0, url: m["url"] as? String ?? "", body: m["body"] as? String ?? "")
        case "checked":
            finish(m)
        default:
            break
        }
    }

    private func js(_ code: String) {
        DispatchQueue.main.async { [self] in view?.evaluateJavaScript(code) }
    }

    private func quote(_ s: String) -> String {
        let data = (try? JSONSerialization.data(withJSONObject: [s])) ?? Data("[\"\"]".utf8)
        let text = String(data: data, encoding: .utf8) ?? "[\"\"]"
        return String(text.dropFirst().dropLast())
    }

    /// One request to the friends server, as FriendsWeb sends them.
    private func forward(id: Int, url: String, body: String) {
        guard url.hasPrefix("https://"), let u = URL(string: url) else {
            js("ctFetchDone(\(id), 0, \"\")")
            return
        }
        var request = URLRequest(url: u, timeoutInterval: 15)
        request.httpMethod = "POST"
        request.setValue("application/x-www-form-urlencoded", forHTTPHeaderField: "Content-Type")
        request.setValue("ControlTogether-iOS", forHTTPHeaderField: "User-Agent")
        request.httpBody = Data(body.utf8)
        URLSession.shared.dataTask(with: request) { [weak self] data, response, _ in
            guard let self else { return }
            let status = (response as? HTTPURLResponse)?.statusCode ?? 0
            let text = String(data: (data ?? Data()).prefix(512 * 1024), encoding: .utf8) ?? ""
            self.js("ctFetchDone(\(id), \(status), \(self.quote(text)))")
        }.resume()
    }
}

/// Settings › Notifications: friends' news while the app is not on the screen (FriendsNotify), as the desktop's General › Notifications.
struct NotificationsOption: View {
    @ObservedObject private var notify = FriendsNotify.shared
    @Environment(\.scenePhase) private var phase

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
        VStack(alignment: .leading, spacing: 2) {
            HStack(alignment: .center, spacing: 12) {
                VStack(alignment: .leading, spacing: 2) {
                    Text("Notifications").font(Ct.font(15, .semibold)).foregroundColor(Ct.text)
                    Text(line).font(Ct.font(12)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true)
                }
                Spacer(minLength: 8)
                Toggle("", isOn: Binding(
                    get: { notify.wanted && allowed },
                    set: { want in
                        notify.wanted = want
                        if want && !allowed { notify.allowOnScreen() }
                    }
                ))
                .labelsHidden().tint(Ct.buttonFrom)
            }
            if notify.wanted, let b = button {
                Button(b.0, action: b.1).buttonStyle(CtButtonStyle(primary: false)).padding(.top, 10)
            }
        }
        .padding(.vertical, 6)
        .onAppear { notify.readStatus() }
        .onChange(of: phase) { if $0 == .active { notify.readStatus() } }
    }
}
