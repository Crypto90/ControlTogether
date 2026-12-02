// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Sharing this device ("This device"): the app and its broadcast extension (Broadcast/) talk
// through small JSON files in their app group's folder and Darwin notifications. The app writes the
// setup and the commands, the extension the room's state and its chat. In both targets.

import Foundation

enum ShareChannel {
    static let group = "group.net.gamernova.controltogether"
    static let extensionId = "net.gamernova.controltogether.broadcast"
    /// The extension wrote the state or the chat anew.
    static let stateNote = "net.gamernova.controltogether.share.state"
    /// The app wrote a command.
    static let commandNote = "net.gamernova.controltogether.share.command"

    static let setupFile = "share-setup.json"
    static let stateFile = "share-state.json"
    static let chatFile = "share-chat.json"
    static let commandsFile = "share-commands.json"

    /// The group's folder; nil where the app is signed without the app group.
    static let folder: URL? = FileManager.default.containerURL(forSecurityApplicationGroupIdentifier: group)

    static func url(_ name: String) -> URL? { folder?.appendingPathComponent(name) }

    /// Writes at once and whole (a reader sees the old file or the new one).
    @discardableResult
    static func write(_ object: Any, to name: String) -> Bool {
        guard let url = url(name), JSONSerialization.isValidJSONObject(object),
              let data = try? JSONSerialization.data(withJSONObject: object) else { return false }
        return (try? data.write(to: url, options: .atomic)) != nil
    }

    static func read(_ name: String) -> Any? {
        guard let url = url(name), let data = try? Data(contentsOf: url) else { return nil }
        return try? JSONSerialization.jsonObject(with: data)
    }

    static func remove(_ name: String) {
        if let url = url(name) { try? FileManager.default.removeItem(at: url) }
    }

    static func post(_ name: String) {
        CFNotificationCenterPostNotification(CFNotificationCenterGetDarwinNotifyCenter(), CFNotificationName(name as CFString), nil, nil, true)
    }
}

/// Hears one Darwin notification while it lives: `heard` on the main thread.
final class DarwinWatch {
    private let name: String
    private let heard: () -> Void

    init(_ name: String, heard: @escaping () -> Void) {
        self.name = name
        self.heard = heard
        CFNotificationCenterAddObserver(CFNotificationCenterGetDarwinNotifyCenter(), Unmanaged.passUnretained(self).toOpaque(),
                                        { _, observer, _, _, _ in
                                            guard let observer else { return }
                                            let watch = Unmanaged<DarwinWatch>.fromOpaque(observer).takeUnretainedValue()
                                            DispatchQueue.main.async { [weak watch] in watch?.heard() }
                                        }, name as CFString, nil, .deliverImmediately)
    }

    deinit {
        CFNotificationCenterRemoveObserver(CFNotificationCenterGetDarwinNotifyCenter(), Unmanaged.passUnretained(self).toOpaque(),
                                           CFNotificationName(name as CFString), nil)
    }
}
