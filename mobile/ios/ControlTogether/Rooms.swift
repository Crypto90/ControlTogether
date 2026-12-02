// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The list of public rooms and room codes: the same server as the desktop app's
// (server/rooms/psrpt_rooms.php).

import CTCore
import Foundation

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

    static func list() async throws -> [PublicRoom] {
        let o = try await get("\(url)?v=1")
        let rooms = o["rooms"] as? [[String: Any]] ?? []
        return rooms.compactMap { r in
            guard let invite = r["invite"] as? String, !invite.isEmpty else { return nil }
            return PublicRoom(
                id: r["id"] as? String ?? UUID().uuidString, title: r["title"] as? String ?? "",
                host: r["host"] as? String ?? "", game: r["game"] as? String ?? "",
                players: r["players"] as? Int ?? 0, max: r["max"] as? Int ?? 0,
                policy: r["policy"] as? String ?? "", console: r["console"] as? String ?? "",
                invite: invite, supporter: r["supporter"] as? Bool ?? false)
        }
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
    static func resolve(code: String) async throws -> String {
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
        let o = try await get("\(url)?v=1&code=\(String(cString: id))")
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
        guard ct_room_code_open(alias, data, &invite, invite.count) != 0 else {
            throw Failure("No room has this code right now. Check the digits, or ask whether they still host.")
        }
        return String(cString: invite)
    }

    static func isInvite(_ text: String) -> Bool {
        var name = [CChar](repeating: 0, count: 128)
        var console = [CChar](repeating: 0, count: 32)
        return ct_invite_read(text, &name, name.count, &console, console.count) != 0
    }
}
