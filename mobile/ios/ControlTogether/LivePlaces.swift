// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The places a live stream goes to: the rules and what the app says about them, the desktop's
// (gui/src/livecontroller.cpp, LivePanel.qml, LiveKeyPaste.qml) word for word; the settings page has
// the same in web/js/live/places.js, the Android app in LivePlaces.kt (LivePlacesTest.kt tries them).
// Nothing of iOS in here: scripts/live-check.sh tries it on any Mac.

import Foundation

/// The two pictures of a stream (ctlive.h CT_LIVE_WIDE, CT_LIVE_UPRIGHT).
enum LiveShape: Int, CaseIterable {
    case wide = 0, upright = 1
    var other: LiveShape { self == .wide ? .upright : .wide }
}

/// One place the live stream goes to: a line of Settings › Live streaming's list ("live/places", the
/// same in the desktop's settings file). Its key is not here: the keychain has it as "stream-key-<id>".
struct LivePlace: Equatable, Identifiable {
    var id: String
    /// "twitch", "youtube", "tiktok" or "other".
    var service: String
    var name: String
    var on: Bool
    /// The upright picture, for phones; else the wide one.
    var shape: LiveShape
    /// Its stream URL; "" for Twitch, and for YouTube's own.
    var server: String

    var keyName: String { "stream-key-\(id)" }
}

/// What one place does right now, while live.
struct LivePlaceNow: Equatable {
    var state: String
    var error = ""
    var kbps = 0
    var seconds = 0
    var dropped = 0
    var reconnects = 0
    /// It does not go on by itself: it needs something, or gave up.
    var dead: Bool { state == "failed" || state == "missing" }
}

/// A stream's picture: its size, pictures a second and what suits it, kbit/s.
struct LiveQuality: Equatable {
    var width: Int
    var height: Int
    var fps: Int
    var kbps: Int
}

enum LivePlaces {
    /// Twitch's own choice of the nearest ingest server, over TLS.
    static let twitchServer = "rtmps://ingest.global-contribute.live-video.net/app"
    static let youtubeServer = "rtmps://a.rtmps.youtube.com/live2"
    static let audioKbps = 160
    /// Where TikTok shows a player the stream URL and key, and the program for more on a TikTok LIVE (web/js/live/tiktoksetup.js).
    static let tiktokPage = "https://livecenter.tiktok.com/producer"
    static let tiknova = "https://github.com/Crypto90/TikNova/releases/latest"

    private static let services: Set<String> = ["twitch", "youtube", "tiktok", "other"]

    private static let wide: [String: LiveQuality] = [
        "720p30": LiveQuality(width: 1280, height: 720, fps: 30, kbps: 3000), "720p60": LiveQuality(width: 1280, height: 720, fps: 60, kbps: 4500),
        "1080p30": LiveQuality(width: 1920, height: 1080, fps: 30, kbps: 4500), "1080p60": LiveQuality(width: 1920, height: 1080, fps: 60, kbps: 6000),
    ]
    private static let upright: [String: LiveQuality] = [
        "720p30": LiveQuality(width: 720, height: 1280, fps: 30, kbps: 2500), "1080p30": LiveQuality(width: 1080, height: 1920, fps: 30, kbps: 4000),
        "1080p60": LiveQuality(width: 1080, height: 1920, fps: 60, kbps: 6000),
    ]

    /// The picture of a shape as chosen, `kbps` one's own bit rate (0: what suits it).
    static func quality(_ shape: LiveShape, _ id: String, kbps: Int) -> LiveQuality {
        var q = shape == .upright ? upright[id] ?? upright["1080p30"]! : wide[id] ?? wide["720p30"]!
        if kbps > 0 { q.kbps = min(max(kbps, 500), 20000) }
        return q
    }

    private static func has(_ text: String, _ form: String) -> Bool {
        text.range(of: form, options: [.regularExpression, .caseInsensitive]) != nil
    }
    private static func trimmed(_ text: String) -> String { text.trimmingCharacters(in: .whitespacesAndNewlines) }

    /// A stream key's name, for the store ("stream-key-<id>").
    static func isKeyName(_ name: String) -> Bool { has(name, "^stream-key-[A-Za-z0-9_-]{1,40}\\z") }

    // ---- the list

    /// "live/places" as kept (its JSON read): entries without an id, or with one there already, are left out.
    static func read(_ list: [[String: Any]]) -> [LivePlace] {
        var out: [LivePlace] = []
        for o in list {
            guard let id = o["id"] as? String, has(id, "^[A-Za-z0-9_-]{1,40}\\z"), !out.contains(where: { $0.id == id }) else { continue }
            let service = o["service"] as? String ?? ""
            out.append(LivePlace(id: id, service: services.contains(service) ? service : "other", name: o["name"] as? String ?? "",
                                 on: o["on"] as? Bool ?? false, shape: o["shape"] as? String == "upright" ? .upright : .wide,
                                 server: o["server"] as? String ?? ""))
        }
        return out
    }

    static func write(_ places: [LivePlace]) -> [[String: Any]] {
        places.map { ["id": $0.id, "service": $0.service, "name": $0.name, "shape": $0.shape == .upright ? "upright" : "wide", "server": $0.server, "on": $0.on] }
    }

    /// Up to 1.4.2 there was one: Twitch, or another service by its address.
    static func first(service: String, server: String) -> [LivePlace] {
        let custom = service == "custom"
        let address = trimmed(server)
        var out = [LivePlace(id: "twitch", service: "twitch", name: "Twitch", on: !custom, shape: .wide, server: "")]
        if custom || !address.isEmpty {
            let host = host(address)
            out.append(LivePlace(id: "custom", service: "other", name: host.isEmpty ? "My service" : host, on: custom, shape: .wide, server: address))
        }
        return out
    }

    private static func host(_ address: String) -> String {
        guard has(address, "^rtmps?://[^/:?#]") else { return "" }
        let rest = address[address.range(of: "://")!.upperBound...]
        return String(rest.prefix { !"/:?#".contains($0) })
    }

    /// What changed between two lists while live: the places that end, and the ones that connect (anew).
    static func changes(_ before: [LivePlace], _ now: [LivePlace]) -> (gone: [String], join: [LivePlace]) {
        let old = before.filter(\.on), on = now.filter(\.on)
        return (old.filter { p in !on.contains { $0.id == p.id } }.map(\.id),
                on.filter { p in !old.contains { $0.id == p.id && $0.shape == p.shape && $0.server == p.server } })
    }

    // ---- one place

    private static func server(_ p: LivePlace) -> String {
        if p.service == "twitch" { return twitchServer }
        let own = trimmed(p.server)
        return own.isEmpty && p.service == "youtube" ? youtubeServer : own
    }

    /// What it still needs before it can go live, "" for nothing.
    static func missing(_ p: LivePlace, keySaved: Bool) -> String {
        let to = server(p)
        if to.isEmpty { return "Needs its stream URL" }
        if !has(to, "^rtmps?://") { return "Its stream URL must start with rtmp:// or rtmps://" }
        // Another service may have the key in its address, or none
        return p.service != "other" && !keySaved ? "Needs its stream key" : ""
    }

    /// Where it connects, the key at the end: never logged or shown.
    static func address(_ p: LivePlace, key: String) -> String {
        var to = server(p)
        while to.hasSuffix("/") { to.removeLast() }
        return key.isEmpty ? to : to + "/" + key
    }

    /// Why going live does not start with a place: it needs something, or its key could not be read.
    static func cannot(_ p: LivePlace, needs: String) -> String {
        "\(p.name): \(needs.isEmpty ? "its stream key could not be read, paste it again" : needs). Settings → Live streaming."
    }

    static let noneOn = "Switch on where to stream under Settings → Live streaming."

    /// "Twitch, YouTube and TikTok": every place that is on.
    static func whereTo(_ places: [LivePlace]) -> String {
        let names = places.filter(\.on).map(\.name)
        return names.count < 2 ? names.first ?? "" : names.dropLast().joined(separator: ", ") + " and " + names.last!
    }

    // ---- pasting (LiveKeyPaste.qml, livepaste.js)

    static let nothingCopied = "Nothing is copied yet."

    /// A copied stream URL and a copied key (one other word beside it at most), "" where there is none.
    static func copied(_ text: String) -> (url: String, key: String) {
        let words = text.split(whereSeparator: \.isWhitespace).map(String.init)
        let urls = words.filter { has($0, "^rtmps?://.") }
        let others = words.filter { !has($0, "^[a-z]+://") }
        return (urls.count == 1 ? urls[0] : "", others.count == 1 && urls.count + 1 == words.count && others[0].count <= 300 ? others[0] : "")
    }

    /// What is wrong with a copied stream key, "" for nothing.
    static func keyNote(_ text: String) -> String {
        let got = trimmed(text)
        if got.isEmpty { return nothingCopied }
        if has(got, "^rtmps?://") { return "That is a stream URL. The key is the other one." }
        // One word and no address: anything else is no key
        return copied(got).key == got ? "" : "What you copied does not look like a stream key."
    }

    /// What is wrong with a copied stream URL, "" for nothing.
    static func urlNote(_ text: String) -> String {
        let got = trimmed(text)
        if got.isEmpty { return nothingCopied }
        return copied(got).url == got ? "" : "What you copied does not start with rtmp:// or rtmps://."
    }

    /// What is wrong with what was copied where a stream URL, a key or both are taken (TikTok gives the two), "" for nothing.
    static func eitherNote(_ text: String) -> String {
        if trimmed(text).isEmpty { return nothingCopied }
        return copied(text) == ("", "") ? "What you copied is neither the server URL nor the stream key." : ""
    }

    // ---- the stream menu's panel (LivePanel.qml)

    /// Its title. `state`: the whole stream's; `onAir`: how many places are live.
    static func title(state: String, live: Bool, on: Int, onAir: Int, to: String) -> String {
        if !live { return "Go live" }
        if onAir == 0 { return state == "reconnecting" ? "Connecting again…" : "Going live…" }
        if on > 1 { return onAir == on ? "Live in \(onAir) places" : "Live in \(onAir) of \(on) places" }
        return "Live on \(to)"
    }

    /// How long, "12:34" or "1 h 5 min".
    static func time(_ seconds: Int) -> String {
        let h = seconds / 3600, m = seconds / 60 % 60
        return h > 0 ? "\(h) h \(m) min" : "\(m):\(String(format: "%02d", seconds % 60))"
    }

    /// A place's second line. `needs`: missing(); `onAir`: how many places are live; `oldKey`: oldKey().
    static func line(_ p: LivePlace, _ now: LivePlaceNow?, needs: String, onAir: Int, oldKey: Bool = false) -> String {
        if let now {
            switch now.state {
            case "live": return "Live · \(now.kbps) kbit/s" + (now.dropped > 0 ? " · \(now.dropped) left out" : "")
            case "connecting": return "Connecting…"
            case "reconnecting": return "Connecting again…"
            case "failed", "missing":
                let why = now.error.isEmpty ? "Did not work" : now.error
                return onAir > 0 ? (why.hasSuffix(".") ? why : why + ".") + " The others stay live." : why
            default: break
            }
        }
        if !p.on { return "Off" }
        if !needs.isEmpty { return needs }
        if oldKey { return "Its key is from another day. TikTok may want a new one for every stream." }
        return p.shape == .upright ? "Upright · ready" : "Wide · ready"
    }

    /// A key is what it needs (of TikTok, its URL too): it can be pasted right there.
    static func needsKey(_ p: LivePlace, _ now: LivePlaceNow?, live: Bool, keySaved: Bool) -> Bool {
        p.service != "other" && (now?.dead == true || (!live && p.on && (!keySaved || (p.service == "tiktok" && !missing(p, keySaved: true).isEmpty))))
    }

    /// TikTok may want a new key for every stream: one from another day is said. `keyAt`: when it was pasted (ms since 1970, 0: not known).
    static func oldKey(_ p: LivePlace, live: Bool, keySaved: Bool, keyAt: Double, now: Double = Date().timeIntervalSince1970 * 1000) -> Bool {
        p.service == "tiktok" && !live && p.on && keySaved && keyAt > 0 && now - keyAt > 12 * 3600 * 1000
    }
}
