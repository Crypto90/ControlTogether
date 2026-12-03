// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Going live's settings, as the desktop keeps them (live/…, scenes/…, alerts/…, twitch/…,
// twitch_elements/…, viewer_actions/…: the same keys, web/js/live/bridge.js): one object in
// UserDefaults, handed to every live page whenever anything changes. The secrets (the stream keys,
// the Twitch login) never go there: they are kept in the iOS keychain, and the settings only note
// that one is saved ("live/<name>_saved"), as the desktop's LiveController does. Nothing secret is
// ever logged.

import Foundation
import Security

enum LiveSettings {
    private static let storeKey = "live.settings"
    private static let lock = NSLock()

    /// What the app reads itself, with the desktop's defaults (gui/src/livecontroller.cpp kKeys).
    static let defaults: [String: Any] = [
        "live/service": "twitch",
        "live/server": "",
        "live/quality": "720p30",
        "live/video_kbps": 0,
        "live/overlays": true,
        "live/voices": true,
        "live/own_mic": true,
        "live/game_level": 100,
        "live/voices_level": 100,
        "live/mic_level": 100,
        "live/leave_me_out": false,
        "scenes/look": "",
    ]

    /// Live pages to tell about every change (LivePage registers itself).
    private static var listeners: [WeakListener] = []
    private struct WeakListener { weak var page: LivePage? }

    private static func stored() -> [String: Any] {
        guard let data = UserDefaults.standard.data(forKey: storeKey),
              let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any] else { return [:] }
        return o
    }

    /// Every setting: the defaults, what was changed, and what the app knows itself.
    static func all() -> [String: Any] {
        lock.lock()
        var out = defaults
        for (k, v) in stored() { out[k] = v }
        lock.unlock()
        // The scenes' app name may be hidden only by a supporter (scenes/show_brand)
        out["live/supporter"] = !AppSettings().validSupporterKey.isEmpty
        return out
    }

    static func get(_ key: String) -> Any? { all()[key] }

    static func string(_ key: String) -> String { get(key) as? String ?? "" }
    static func bool(_ key: String) -> Bool {
        if let b = get(key) as? Bool { return b }
        if let n = get(key) as? NSNumber { return n.boolValue }
        return false
    }
    static func int(_ key: String) -> Int {
        if let n = get(key) as? NSNumber { return n.intValue }
        if let s = get(key) as? String { return Int(s) ?? 0 }
        return 0
    }

    /// Keeps a setting (nil removes it: the default again) and tells every live page.
    static func set(_ key: String, _ value: Any?) {
        guard !key.isEmpty, key.count <= 160 else { return }
        lock.lock()
        var o = stored()
        if let value, !(value is NSNull) { o[key] = value } else { o.removeValue(forKey: key) }
        if let data = try? JSONSerialization.data(withJSONObject: o) {
            UserDefaults.standard.set(data, forKey: storeKey)
        }
        lock.unlock()
        changed()
    }

    /// Every live page gets the settings anew (on the main thread).
    static func changed() {
        DispatchQueue.main.async {
            let now = all()
            listeners.removeAll { $0.page == nil }
            for l in listeners { l.page?.settings(now) }
            NotificationCenter.default.post(name: LiveSettings.didChange, object: nil)
        }
    }

    static let didChange = Notification.Name("ct.live.settings")

    static func listen(_ page: LivePage) {
        listeners.removeAll { $0.page == nil || $0.page === page }
        listeners.append(WeakListener(page: page))
    }

    // ---- the secrets: the iOS keychain

    /// Where the keys are kept, in the words of the desktop's settings page ("Kept in %1").
    static let keyStore = "the iOS keychain"

    /// The keychain's name for a secret of the pages ("stream-key-twitch" -> "live-stream-key-twitch").
    private static func account(_ name: String) -> String? {
        switch name {
        case "stream-key-twitch": return "live-stream-key-twitch"
        case "stream-key-custom": return "live-stream-key-custom"
        case "twitch": return "twitch-login"
        default: return nil
        }
    }

    /// Keeps a secret ("" removes it) and notes whether one is saved. False if the keychain refused it.
    @discardableResult
    static func saveSecret(_ name: String, _ value: String) -> Bool {
        guard let account = account(name) else { return false }
        let query: [String: Any] = [kSecClass as String: kSecClassGenericPassword,
                                    kSecAttrService as String: "ControlTogether",
                                    kSecAttrAccount as String: account]
        SecItemDelete(query as CFDictionary)
        var ok = true
        let trimmed = value.trimmingCharacters(in: .whitespacesAndNewlines)
        if !trimmed.isEmpty {
            var add = query
            add[kSecValueData as String] = Data(trimmed.utf8)
            add[kSecAttrAccessible as String] = kSecAttrAccessibleAfterFirstUnlockThisDeviceOnly
            ok = SecItemAdd(add as CFDictionary, nil) == errSecSuccess
        }
        set("live/\(name)_saved", !trimmed.isEmpty && ok)
        return ok
    }

    static func secret(_ name: String) -> String {
        guard let account = account(name) else { return "" }
        let query: [String: Any] = [kSecClass as String: kSecClassGenericPassword,
                                    kSecAttrService as String: "ControlTogether",
                                    kSecAttrAccount as String: account,
                                    kSecReturnData as String: true,
                                    kSecMatchLimit as String: kSecMatchLimitOne]
        var item: CFTypeRef?
        guard SecItemCopyMatching(query as CFDictionary, &item) == errSecSuccess, let data = item as? Data else { return "" }
        return String(data: data, encoding: .utf8) ?? ""
    }
}
