// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// One's own PS5 or PS4 away from home, through PSN, as the desktop app's "Play via PSN" (and the
// Android app's PsnAway.kt): the sign-in's tokens kept (with the app's other settings, as it keeps
// its secrets), the access token made anew from the refresh token when it runs out, the account's
// consoles from PSN (ct_psn_consoles), and which of the consoles registered here PSN reaches: a PS5
// of the same name that allows Remote Play, a PS4 as the account's main PS4 (the desktop's rules).

import CTCore
import Foundation

/// A console of the PSN account that allows Remote Play: its id on PSN, its name.
struct PsnConsole: Codable, Equatable {
    let duid: String
    let name: String
    let ps5: Bool
}

final class PsnAway: ObservableObject {
    static let shared = PsnAway()
    static let expired = "Your PSN sign-in has run out. Sign in with PlayStation again."

    private let d = UserDefaults.standard
    /// Signed in to PSN (a refresh token kept).
    @Published private(set) var signedIn: Bool
    /// The account's consoles that allow Remote Play, as PSN last listed them.
    @Published private(set) var consoles: [PsnConsole]
    /// Why the list or the sign-in did not work just now; "" when it did.
    @Published var note = ""
    private var listedAt = Date.distantPast
    private var listing = false
    private let tokenLock = NSLock()

    private init() {
        signedIn = !(UserDefaults.standard.string(forKey: "psn_refresh_token") ?? "").isEmpty
        consoles = (try? JSONDecoder().decode([PsnConsole].self, from: UserDefaults.standard.data(forKey: "psn_consoles") ?? Data())) ?? []
        // The certificates PSN's servers are checked against: the console library's curl with
        // OpenSSL finds none on iOS by itself (a copy of Apple's list, made when the app is built)
        if let path = Bundle.main.path(forResource: "psn-certificates", ofType: "pem") { ct_psn_ca_file(path) }
    }

    /// The account id (base64 of 8 bytes) of the account signed in, as registering keeps it too.
    var accountId: String { d.string(forKey: "psn_account_id") ?? "" }

    /// Signed in (Psn.signIn): the account id and the tokens kept, the account's consoles asked anew.
    func keep(accountId: String, tokens: Psn.Tokens) {
        d.set(accountId, forKey: "psn_account_id")
        save(tokens)
        signedIn = true
        note = ""
        update(force: true)
    }

    /// Signs out of PSN here: the tokens and the list go (the account id stays for registering).
    func signOut() {
        for k in ["psn_access_token", "psn_refresh_token", "psn_token_expiry", "psn_consoles"] { d.removeObject(forKey: k) }
        signedIn = false
        consoles = []
        note = ""
    }

    private func save(_ t: Psn.Tokens) {
        d.set(t.access, forKey: "psn_access_token")
        d.set(t.refresh, forKey: "psn_refresh_token")
        d.set(t.expires.timeIntervalSince1970, forKey: "psn_token_expiry")
    }

    struct Failure: LocalizedError {
        let errorDescription: String?
    }

    /// A fresh access token, made anew from the refresh token when it ends within a minute (as the
    /// desktop's). Blocking: off the main thread. Throws with the words to show: not signed in, PSN
    /// unreachable, or the sign-in run out (then it signs out, as the desktop does).
    func freshToken() throws -> String {
        tokenLock.lock()
        defer { tokenLock.unlock() }
        let refresh = d.string(forKey: "psn_refresh_token") ?? ""
        if refresh.isEmpty { throw Failure(errorDescription: "Sign in with PlayStation first: away from home goes through PSN.") }
        let access = d.string(forKey: "psn_access_token") ?? ""
        if !access.isEmpty, d.double(forKey: "psn_token_expiry") - 60 > Date().timeIntervalSince1970 { return access }
        let t: Psn.Tokens
        do {
            t = try Psn.refresh(refresh)
        } catch let e as Psn.Refused {
            if e.status == 400 || e.status == 401 {
                DispatchQueue.main.async { self.signOut(); self.note = PsnAway.expired }
                throw Failure(errorDescription: PsnAway.expired)
            }
            throw Failure(errorDescription: "PSN did not make a new sign-in token (\(e.status)). Try again in a moment.")
        } catch {
            throw Failure(errorDescription: "PSN could not be reached. Check the internet connection, then try again.")
        }
        save(t)
        return t.access
    }

    /// The account's consoles anew from PSN, in the background (at most once a minute unless forced).
    func update(force: Bool = false) {
        guard signedIn, !listing, force || Date().timeIntervalSince(listedAt) > 60 else { return }
        listing = true
        DispatchQueue.global().async {
            let (list, why) = self.listed()
            DispatchQueue.main.async {
                self.listing = false
                self.listedAt = Date()
                if let list {
                    self.consoles = list
                    self.d.set(try? JSONEncoder().encode(list), forKey: "psn_consoles")
                    self.note = ""
                } else {
                    self.note = why
                }
            }
        }
    }

    /// The account's consoles from PSN, or nil and why. Blocking.
    private func listed() -> ([PsnConsole]?, String) {
        do {
            let token = try freshToken()
            var out = [CChar](repeating: 0, count: 16384)
            var error = [CChar](repeating: 0, count: 256)
            guard ct_psn_consoles(token, &out, out.count, &error, error.count) != 0 else { return (nil, String(cString: error)) }
            let data = Data(String(cString: out).utf8)
            return ((try? JSONDecoder().decode([PsnConsole].self, from: data)) ?? [], "")
        } catch {
            return (nil, error.localizedDescription)
        }
    }

    /// How PSN reaches a console registered here: the id of the PS5 of that name, "" for a PS4 (the account's main PS4), or nil.
    func duid(for c: MyConsole) -> String? {
        guard signedIn else { return nil }
        if !c.ps5 { return "" }
        let name = c.name.trimmingCharacters(in: .whitespaces)
        guard !name.isEmpty else { return nil }
        return consoles.first { $0.ps5 && $0.name.trimmingCharacters(in: .whitespaces).caseInsensitiveCompare(name) == .orderedSame }?.duid
    }

    /// How PSN registers a console found on this network by itself (the desktop's "Register by itself"):
    /// the id of the PS5 of that name, "" for a PS4 (the account's main PS4), or nil.
    func registerDuid(for f: FoundConsole) -> String? {
        guard signedIn else { return nil }
        if !f.ps5 { return "" }
        let name = f.name.trimmingCharacters(in: .whitespaces)
        guard !name.isEmpty else { return nil }
        return consoles.first { $0.ps5 && $0.name.trimmingCharacters(in: .whitespaces).caseInsensitiveCompare(name) == .orderedSame }?.duid
    }

    /// Registers a console through PSN, without the PIN: its registration as JSON. Blocking (up to a minute); throws with the words to show.
    func register(_ f: FoundConsole) throws -> String {
        guard let duid = registerDuid(for: f) else { throw Failure(errorDescription: "PSN does not know this console. Check that Remote Play is allowed on it.") }
        let token = try freshToken()
        var out = [CChar](repeating: 0, count: 1024)
        var why = [CChar](repeating: 0, count: 512)
        guard ct_console_register_psn(token, accountId, duid, f.ps5 ? 1 : 0, f.name, &out, out.count, &why, why.count) != 0 else {
            throw Failure(errorDescription: String(cString: why))
        }
        return String(cString: out)
    }

    /// Playing a console registered here away from home (ConsoleSession), or nil when PSN does not reach it.
    func target(for c: MyConsole) -> ConsoleSession.Target? {
        guard let duid = duid(for: c) else { return nil }
        return .away(c, duid: duid, accountId: accountId, token: { [weak self] in
            guard let self else { throw Failure(errorDescription: "PSN could not be reached.") }
            return try self.freshToken()
        })
    }
}
