// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Browser sources (docs/live-streaming.md): the web pages in the live stream, as the settings keep them
// ("sources/list", one JSON text, the desktop's: gui/src/websources.cpp). The page of the settings
// (web/js/live/sources.js) checks and changes the list; here it is only read: which pages run, where
// each shows and where it is heard. The pages themselves: LiveWebPages.swift. As on Android
// (LiveSources.kt), and tried on any Mac (scripts/live-check.sh).

import Foundation

/// A place on one of the pictures, in its own units (1920 x 1080, or 1080 x 1920); its height follows from the page's shape.
struct LiveSpot: Equatable {
    var x: Double, y: Double, w: Double
}

struct LiveSource: Equatable {
    let id: String
    /// Can hold a secret: never in a log.
    let address: String
    let on: Bool
    /// "wide", "upright", "both" or "screen" (only this device's).
    let shownOn: String
    /// On this device's screen too, over the game.
    let screen: Bool
    /// The page's own size.
    let width: Int, height: Int
    let wide: LiveSpot, upright: LiveSpot
    let sound: Bool
    /// Percent, 0 to 200.
    let volume: Int
    /// It stays while a stream scene covers the game.
    let scenes: Bool

    /// The streamer's own screen has the places of the wide picture.
    func spot(_ picture: LiveSources.Picture) -> LiveSpot { picture == .upright ? upright : wide }
}

enum LiveSources {
    /// Each is a web page that runs.
    static let most = 40
    enum Picture: CaseIterable { case wide, upright, screen }

    /// What the settings keep; whatever is wrong in it is left out. TikNova's overlays answer only on their own computer.
    static func read(_ text: String) -> [LiveSource] {
        let all = (try? JSONSerialization.jsonObject(with: Data(text.utf8))) as? [Any] ?? []
        var list: [LiveSource] = []
        for case let o as [String: Any] in all {
            guard list.count < most, let id = o["id"] as? String, !id.isEmpty, !list.contains(where: { $0.id == id }), o["overlay"] == nil,
                  let address = o["address"] as? String, mayOpen(address), let host = URL(string: address)?.host, !host.isEmpty,
                  address.lowercased().hasPrefix("http") else { continue }
            let size = (o["page"] as? [Any] ?? []).map { min(3840, max(50, number($0) ?? 0)) }
            let page = size.count == 2 ? size : [1920, 1080]
            let place = o["where"] as? String ?? ""
            list.append(LiveSource(id: id, address: address, on: flag(o["on"], true), shownOn: ["wide", "upright", "both", "screen"].contains(place) ? place : "wide",
                                   screen: flag(o["screen"], false), width: Int(page[0]), height: Int(page[1]),
                                   wide: spot(o["wide"], 1920), upright: spot(o["upright"], 1080), sound: flag(o["sound"], true),
                                   volume: Int(min(200, max(0, number(o["volume"]) ?? 100))), scenes: flag(o["scenes"], false)))
        }
        return list
    }

    private static func isFlag(_ v: Any) -> Bool { CFGetTypeID(v as CFTypeRef) == CFBooleanGetTypeID() }
    private static func flag(_ v: Any?, _ other: Bool) -> Bool { v.flatMap { isFlag($0) ? $0 as? Bool : nil } ?? other }
    private static func number(_ v: Any?) -> Double? {
        guard let v, !isFlag(v), let n = (v as? NSNumber)?.doubleValue, n.isFinite else { return nil }
        return n
    }

    private static func spot(_ v: Any?, _ width: Double) -> LiveSpot {
        let a = (v as? [Any] ?? []).map { number($0) ?? 0 }
        // The settings write none without its size: the whole width then
        guard a.count == 4, a[2] > 0, a[3] > 0 else { return LiveSpot(x: 0, y: 0, w: width) }
        return LiveSpot(x: a[0], y: a[1], w: min(width * 3, max(40, a[2])))
    }

    /// A page may go to these, and nowhere else: no other app, no file.
    static func mayOpen(_ address: String) -> Bool {
        ["http:", "https:", "about:", "data:", "blob:"].contains { address.lowercased().hasPrefix($0) }
    }

    /// It has a place on this picture.
    static func isOn(_ s: LiveSource, _ picture: Picture) -> Bool {
        switch picture {
        case .wide: return s.on && (s.shownOn == "wide" || s.shownOn == "both")
        case .upright: return s.on && (s.shownOn == "upright" || s.shownOn == "both")
        case .screen: return s.on && (s.shownOn == "screen" || s.screen)
        }
    }

    /// It has to run: a picture it is on is drawn.
    static func runs(_ s: LiveSource, drawn: Set<Picture>) -> Bool { drawn.contains { isOn(s, $0) } }

    /// It is seen there now. A stream scene covers the game in the stream; on this device's screen the game goes on.
    static func seen(_ s: LiveSource, _ picture: Picture, sceneUp: Bool) -> Bool { isOn(s, picture) && (picture == .screen || !sceneUp || s.scenes) }

    /// Where its sound goes: how loud, the pictures' bits (1 wide, 2 upright, ctlive.h) and whether it plays here.
    /// `trying`: loaded again from the settings while the stream does not run it, so it is only heard here.
    static func heard(_ s: LiveSource, sceneUp: Bool, onScreen: Bool, trying: Bool) -> (gain: Float, shapes: UInt32, here: Bool) {
        guard s.on, s.sound, s.volume > 0 else { return (0, 0, false) }
        let gain = Float(s.volume) / 100
        if trying { return (gain, 0, true) }
        let shapes: UInt32 = (seen(s, .wide, sceneUp: sceneUp) ? 1 : 0) | (seen(s, .upright, sceneUp: sceneUp) ? 2 : 0)
        return (gain, shapes, onScreen && isOn(s, .screen))
    }

    /// One that does not load is tried again after 3, 6, 12, 24, then every 30 seconds.
    static func again(after tries: Int) -> Double { min(30, 3 * pow(2, Double(min(tries, 5)))) }
}
