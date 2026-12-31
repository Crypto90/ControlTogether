// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The list of public rooms and room codes: the same server as the desktop app's
// (server/rooms/psrpt_rooms.php).

import CTCore
import Foundation
import UIKit

struct PublicRoom: Identifiable, Equatable {
    let id: String
    let title: String
    let host: String
    let game: String
    let players: Int
    let max: Int
    let policy: String
    let console: String
    let invite: String
    let supporter: Bool
    // What else the list says, as the desktop reads it (gui/src/coplayrooms.cpp)
    var lang = ""
    /// "all", "turns", "host" or "each".
    var control = "all"
    /// Friends in a web browser are welcome.
    var web = false
    /// Seconds since 1970 when it opened, 0 unknown.
    var since = 0
    /// The game's picture on Sony's image server; a picture of the game now, from the list.
    var cover = ""
    var picture = ""
    /// Each player's initial (the host first), and their picture's address on the list ("" for none).
    var initials: [String] = []
    var faces: [String] = []
    /// Who streams it on Twitch: channel names.
    var twitch: [String] = []

    /// The room's co-play protocol: one of another version of the app cannot be joined.
    var compatible = true
    /// The host's controller in their look, as the list checked it (docs/public-rooms.md), or nil.
    var pad: PadLook?

    var full: Bool { max > 0 && players >= max }
}

enum Rooms {
    static let url = "https://gamernova.net/api/psrpt_rooms.php"

    struct Failure: LocalizedError {
        let errorDescription: String?
        init(_ text: String) { errorDescription = text }
    }

    private static func get(_ address: String) async throws -> [String: Any] {
        var request = URLRequest(url: URL(string: address)!, timeoutInterval: 8)
        request.setValue("ControlTogether-iOS", forHTTPHeaderField: "User-Agent")
        let (data, _) = try await URLSession.shared.data(for: request)
        guard let o = try JSONSerialization.jsonObject(with: data) as? [String: Any] else { throw Failure("The list answered with something else.") }
        return o
    }

    /// How often the list wants to be read while it is looked at (5 to 60 s), as it said last.
    private(set) static var pollSeconds: Double = 15

    /// An address of the list with what is asked of it.
    private static func at(_ base: String, _ query: String) -> String { base + (base.contains("?") ? "&" : "?") + query }

    /// The rooms open now, from the list the settings name (the project's when not said).
    static func list(base: String = url) async throws -> [PublicRoom] {
        let o = try await get(at(base, "v=1"))
        if let ok = o["ok"] as? Bool, !ok {
            throw Failure((o["error"] as? String).flatMap { $0.isEmpty ? nil : $0 } ?? "The list of public rooms gave an answer the app does not understand.")
        }
        pollSeconds = Swift.max(5, Swift.min(60, Double(o["poll"] as? Int ?? 15000) / 1000))
        let rooms = o["rooms"] as? [[String: Any]] ?? []
        let roomId = try? NSRegularExpression(pattern: "^[0-9a-f]{16}$")
        func isId(_ s: String) -> Bool { roomId?.firstMatch(in: s, range: NSRange(s.startIndex..., in: s)) != nil }
        return rooms.compactMap { r in
            guard let invite = r["invite"] as? String, !invite.isEmpty else { return nil }
            let id = r["id"] as? String ?? UUID().uuidString
            let policy = r["policy"] as? String ?? ""
            let control = r["control"] as? String ?? ""
            var room = PublicRoom(
                id: id, title: String((r["title"] as? String ?? "").prefix(60)),
                host: String((r["host"] as? String ?? "").prefix(32)), game: String((r["game"] as? String ?? "").prefix(80)),
                players: r["players"] as? Int ?? 0, max: r["max"] as? Int ?? 0,
                policy: policy == "watch" || policy == "open" ? policy : "ask", console: r["console"] as? String ?? "",
                invite: invite, supporter: r["supporter"] as? Bool ?? false)
            room.lang = String((r["lang"] as? String ?? "").prefix(2))
            room.control = ["turns", "host", "each"].contains(control) ? control : "all"
            room.web = r["web"] as? Bool ?? false
            room.compatible = (r["proto"] as? Int ?? 0) == Int(ct_protocol_version())
            room.pad = PadLook.of(r["pad"])
            room.since = (r["since"] as? NSNumber)?.intValue ?? 0
            let cover = r["cover"] as? String ?? ""
            room.cover = cover.hasPrefix("https://image.api.playstation.com/") && cover.count < 400 ? cover : ""
            // Pictures only from the list itself: its address names the room and when the picture was taken
            let taken = (r["preview"] as? NSNumber)?.int64Value ?? 0
            if taken > 0 && isId(id) { room.picture = at(base, "v=1&preview=\(id)&t=\(taken)") }
            room.initials = Array((r["initials"] as? String ?? "").map { $0.isLetter || $0.isNumber ? String($0) : "?" }.prefix(16))
            let faces = r["faces"] as? [String] ?? []
            room.faces = room.initials.indices.map { i in
                let name = i < faces.count ? faces[i] : ""
                return isId(name) && isId(id) ? at(base, "v=1&face=\(id)&h=\(name)") : ""
            }
            let login = try? NSRegularExpression(pattern: "^[a-z0-9_]{3,25}$")
            var seen = Set<String>()
            room.twitch = (r["twitch"] as? [String] ?? []).filter { t in
                login?.firstMatch(in: t, range: NSRange(t.startIndex..., in: t)) != nil && seen.insert(t).inserted
            }.prefix(16).map { $0 }
            return room
        }
    }

    /// A picture from the list or Sony's server, kept while the app runs.
    private static let pictures = NSCache<NSString, UIImage>()
    static func picture(_ address: String) async -> UIImage? {
        if let p = pictures.object(forKey: address as NSString) { return p }
        guard let u = URL(string: address) else { return nil }
        var request = URLRequest(url: u, timeoutInterval: 8)
        request.setValue("ControlTogether-iOS", forHTTPHeaderField: "User-Agent")
        guard let (data, response) = try? await URLSession.shared.data(for: request),
              (response as? HTTPURLResponse)?.statusCode == 200, data.count < 512 * 1024, let image = UIImage(others: data) else { return nil }
        pictures.setObject(image, forKey: address as NSString)
        return image
    }

    /// An invite as people see it: with the project's name ("controltogether://…") also where it came
    /// with the old one ("psrpt://…", which every version reads and the library still writes for apps
    /// before 0.9.0).
    static func shown(_ text: String) -> String {
        let t = text.trimmingCharacters(in: .whitespacesAndNewlines)
        if t.hasPrefix("psrpt-relay://") { return "controltogether-relay://" + t.dropFirst("psrpt-relay://".count) }
        if t.hasPrefix("psrpt://") { return "controltogether://" + t.dropFirst("psrpt://".count) }
        return t
    }

    /// Twelve digits, with spaces or dashes between, is a room code.
    static func isRoomCode(_ text: String) -> Bool {
        let digits = text.filter(\.isNumber)
        return digits.count == 12 && text.allSatisfy { $0.isNumber || $0 == " " || $0 == "-" }
    }

    /// The invite behind a room code.
    static func resolve(code: String, base: String = url) async throws -> String {
        if base.isEmpty { throw Failure("Room codes need the list of public rooms, which is switched off in Settings › Network & invites.") }
        var alias = [UInt8](repeating: 0, count: 64)
        var id = [CChar](repeating: 0, count: 80)
        // PBKDF2: a moment of work, off the main thread
        let made = await Task.detached { () -> (Bool, [UInt8], [CChar]) in
            var a = [UInt8](repeating: 0, count: 64)
            var i = [CChar](repeating: 0, count: 80)
            let ok = ct_room_code_alias(code, &i, i.count, &a) != 0
            return (ok, a, i)
        }.value
        guard made.0 else { throw Failure("A room code has twelve digits.") }
        alias = made.1
        id = made.2
        let o = try await get(at(base, "v=1&code=\(String(cString: id))"))
        guard o["ok"] as? Bool == true else {
            switch o["error"] as? String ?? "" {
            case "no room has this code": throw Failure("No room has this code right now. Check the digits, or ask whether they still host.")
            case "too many codes tried": throw Failure("Too many room codes were tried from this network in the last hour. Try again later, or ask for their invite.")
            case "": throw Failure("The room code could not be looked up.")
            case let other: throw Failure(other)
            }
        }
        guard let data = o["data"] as? String else { throw Failure("This list of rooms does not know room codes yet. Ask for their invite.") }
        var invite = [CChar](repeating: 0, count: 2048)
        switch ct_room_code_open(code, alias, data, &invite, invite.count) {
        case 1: return String(cString: invite)
        case CT_ROOM_CODE_OTHER: throw Failure("This room code led to an invite that does not belong to it, so you were not connected. Ask for their invite.")
        default: throw Failure("No room has this code right now. Check the digits, or ask whether they still host.")
        }
    }

    static func isInvite(_ text: String) -> Bool {
        var name = [CChar](repeating: 0, count: 128)
        var console = [CChar](repeating: 0, count: 32)
        return ct_invite_read(text, &name, name.count, &console, console.count) != 0
    }
}
