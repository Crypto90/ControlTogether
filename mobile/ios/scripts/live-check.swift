// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Going live on the iPhone, tried on a Mac (scripts/live-check.sh): the places the stream goes to and
// the words about them (LivePlaces.swift), as the Android app's LivePlacesTest.kt tries its own; and
// the game decoded and drawn into the stream's pictures (LiveGame.swift). And which browser sources run,
// where they show and where they are heard (LiveSources.swift), with LiveSourcesTest.kt's cases.

import CoreGraphics
import CoreVideo
import CTCore
import Foundation
import ImageIO
import VideoToolbox

var checks = 0, failed = 0

func check(_ ok: Bool, _ what: String, line: Int = #line) {
    checks += 1
    if !ok {
        failed += 1
        print("live-check.swift:\(line): \(what)")
    }
}

func same<T: Equatable>(_ want: T, _ got: T, line: Int = #line) {
    check(want == got, "wanted \(want), got \(got)", line: line)
}

private func place(_ id: String, _ service: String? = nil, on: Bool = true, upright: Bool = false, server: String = "", name: String? = nil) -> LivePlace {
    LivePlace(id: id, service: service ?? id, name: name ?? id, on: on, shape: upright ? .upright : .wide, server: server)
}

private func checkSources() {
    // As web/js/live/sources.js writes them, and the desktop (test/web/sources.test.mjs, test/websources.cpp)
    let text = #"[{"id":"a","on":true,"where":"both","page":[800,400],"wide":[960,540,480,240],"upright":[140,1000,800,400],"sound":true,"volume":150,"#
        + #""address":"https://a.example/x?token=1","name":"Alerts","screen":true},"#
        + #"{"id":"b","on":true,"where":"screen","page":[1920,1080],"wide":[0,0,1920,1080],"upright":[0,276,1080,608],"sound":true,"volume":100,"#
        + #""address":"http://192.168.1.5:5000/chat","scenes":true},"#
        + #"{"id":"n","overlay":"alerts","options":{"big":5},"on":true,"where":"both"}]"#
    let list = LiveSources.read(text)
    same(["a", "b"], list.map(\.id)) // TikNova's are not run here
    let a = list[0], b = list[1]
    same(LiveSource(id: "a", address: "https://a.example/x?token=1", on: true, shownOn: "both", screen: true, width: 800, height: 400,
                    wide: LiveSpot(x: 960, y: 540, w: 480), upright: LiveSpot(x: 140, y: 1000, w: 800), sound: true, volume: 150, scenes: false), a)
    same("http://192.168.1.5:5000/chat", b.address)
    // What is wrong in it is left out or put right
    for odd in ["", "nonsense", "{}", "[1, null, {}]", #"[{"id":"a"}]"#, #"[{"id":"a","address":"file:///x"}]"#, #"[{"id":"a","address":"about:blank"}]"#] {
        same([], LiveSources.read(odd))
    }
    let odd = LiveSources.read(#"[{"id":"a","address":"https://a.example/","page":[0,-5],"wide":[1e300,0,-4,2],"volume":9000,"where":"moon","on":1},"#
        + #"{"id":"a","address":"https://b.example/"}]"#)
    same(1, odd.count)
    check(odd[0].volume == 200 && odd[0].shownOn == "wide" && odd[0].width == 50 && odd[0].height == 50 && odd[0].wide.w == 1920 && odd[0].on, "\(odd)")
    let many = "[" + (0..<50).map { #"{"id":"\#($0)","address":"https://a.example/"}"# }.joined(separator: ",") + "]"
    same(40, LiveSources.read(many).count)

    // A page may go to these, and nowhere else
    for ok in ["https://a.example/", "HTTP://a.example", "about:blank", "data:text/html,x", "blob:https://a.example/1"] { check(LiveSources.mayOpen(ok), ok) }
    for no in ["", "file:///x", "javascript:alert(1)", "itms-apps://x", "intent://x", "ctapp://app/live.html", "https"] { check(!LiveSources.mayOpen(no), "not \(no)") }

    // Which run: those on a picture that is drawn
    func changed(_ s: LiveSource, on: Bool = true, shownOn: String? = nil, screen: Bool? = nil, sound: Bool = true, volume: Int? = nil, scenes: Bool? = nil) -> LiveSource {
        LiveSource(id: s.id, address: s.address, on: on, shownOn: shownOn ?? s.shownOn, screen: screen ?? s.screen, width: s.width, height: s.height,
                   wide: s.wide, upright: s.upright, sound: sound, volume: volume ?? s.volume, scenes: scenes ?? s.scenes)
    }
    let wide = changed(a, shownOn: "wide", screen: false)
    check(LiveSources.runs(wide, drawn: [.wide]) && !LiveSources.runs(wide, drawn: [.upright, .screen]) && !LiveSources.runs(wide, drawn: []), "the wide one")
    check(LiveSources.runs(a, drawn: [.screen]) && LiveSources.runs(a, drawn: [.upright]) && LiveSources.runs(b, drawn: [.screen]) && !LiveSources.runs(b, drawn: [.wide, .upright]), "both, and only mine")
    check(!LiveSources.runs(changed(a, on: false), drawn: Set(LiveSources.Picture.allCases)), "one that is off")

    // A stream scene covers the game: only those that stay are seen in the stream; this device's screen goes on
    check(LiveSources.seen(a, .wide, sceneUp: false) && !LiveSources.seen(a, .wide, sceneUp: true) && LiveSources.seen(a, .screen, sceneUp: true), "a scene")
    check(LiveSources.seen(changed(a, scenes: true), .upright, sceneUp: true) && !LiveSources.seen(b, .wide, sceneUp: false), "one that stays")

    // Where it is heard
    func heard(_ s: LiveSource, scene: Bool = false, onScreen: Bool = true, trying: Bool = false, _ gain: Float, _ shapes: UInt32, _ here: Bool, line: Int = #line) {
        let h = LiveSources.heard(s, sceneUp: scene, onScreen: onScreen, trying: trying)
        check(h.gain == gain && h.shapes == shapes && h.here == here, "heard \(h)", line: line)
    }
    heard(a, 1.5, 3, true)
    heard(a, onScreen: false, 1.5, 3, false)
    heard(wide, 1.5, 1, false)
    heard(changed(a, shownOn: "upright", screen: false), 1.5, 2, false)
    heard(b, 1, 0, true)
    heard(a, scene: true, 1.5, 0, true)
    heard(changed(a, scenes: true), scene: true, 1.5, 3, true)
    heard(changed(a, sound: false), 0, 0, false)
    heard(changed(a, volume: 0), 0, 0, false)
    heard(changed(a, on: false), 0, 0, false)
    heard(wide, scene: true, trying: true, 1.5, 0, true)
    same([3, 6, 12, 24, 30, 30], (0..<6).map { LiveSources.again(after: $0) })
}

private func checkPlaces() {
    // The one place of 1.4.2 and earlier becomes the list; the ids are where its keys are
    let twitchFirst = LivePlace(id: "twitch", service: "twitch", name: "Twitch", on: true, shape: .wide, server: "")
    same([twitchFirst], LivePlaces.first(service: "twitch", server: ""))
    var off = twitchFirst
    off.on = false
    same([off, LivePlace(id: "custom", service: "other", name: "live.example.org", on: true, shape: .wide, server: "rtmp://live.example.org:1935/app")],
         LivePlaces.first(service: "custom", server: " rtmp://live.example.org:1935/app "))
    same([true, false], LivePlaces.first(service: "twitch", server: "rtmps://a.b/c").map(\.on))
    same("My service", LivePlaces.first(service: "custom", server: "").last!.name)
    same("stream-key-custom", LivePlaces.first(service: "custom", server: "").last!.keyName)
    check(LivePlaces.isKeyName("stream-key-twitch") && LivePlaces.isKeyName("stream-key-a1_B-2"), "a key's name")
    for bad in ["stream-key-", "stream-key-a b", "stream-key-../x", "twitch", "xstream-key-a", "stream-key-a\n", "stream-key-" + String(repeating: "a", count: 41)] {
        check(!LivePlaces.isKeyName(bad), "no key's name: \(bad)")
    }

    // The list is read as the desktop writes it
    let text = #"[{"id":"twitch","service":"twitch","name":"Twitch","shape":"wide","server":"","on":true},"#
        + #"{"id":"a1b2c3","service":"tiktok","name":"TikTok","shape":"upright","server":"rtmp://t.example/x","on":false}]"#
    let kept = (try? JSONSerialization.jsonObject(with: Data(text.utf8))) as? [[String: Any]] ?? []
    let list = LivePlaces.read(kept)
    same([twitchFirst, LivePlace(id: "a1b2c3", service: "tiktok", name: "TikTok", on: false, shape: .upright, server: "rtmp://t.example/x")], list)
    same(list, LivePlaces.read(LivePlaces.write(list)))
    // Nothing that could not be there: no id, one with other letters, one twice, another service, another shape
    same([LivePlace(id: "k", service: "other", name: "", on: false, shape: .wide, server: "")],
         LivePlaces.read([["service": "twitch"], ["id": "../x"], ["id": "k", "service": "kick", "shape": "square"], ["id": "k"]]))

    // What a place still needs
    same("Needs its stream key", LivePlaces.missing(place("twitch"), keySaved: false))
    same("", LivePlaces.missing(place("twitch"), keySaved: true))
    same("", LivePlaces.missing(place("youtube"), keySaved: true))
    same("Needs its stream URL", LivePlaces.missing(place("tiktok"), keySaved: true))
    same("Its stream URL must start with rtmp:// or rtmps://", LivePlaces.missing(place("tiktok", server: "https://tiktok.com"), keySaved: true))
    same("", LivePlaces.missing(place("k", "other", server: "RTMP://my.server/app"), keySaved: false))
    same("TikTok: Needs its stream URL. Settings → Live streaming.", LivePlaces.cannot(place("tiktok", name: "TikTok"), needs: "Needs its stream URL"))
    same("Twitch: its stream key could not be read, paste it again. Settings → Live streaming.", LivePlaces.cannot(place("twitch", name: "Twitch"), needs: ""))

    // Where it connects
    same("rtmps://ingest.global-contribute.live-video.net/app/KEY", LivePlaces.address(place("twitch", server: "rtmp://elsewhere"), key: "KEY"))
    same("rtmps://a.rtmps.youtube.com/live2/KEY", LivePlaces.address(place("youtube"), key: "KEY"))
    same("rtmp://my.server/app/KEY", LivePlaces.address(place("k", "other", server: " rtmp://my.server/app/KEY/ "), key: ""))
    same("Twitch", LivePlaces.whereTo([place("a", name: "Twitch"), place("b", on: false, name: "YouTube")]))
    same("Twitch, YouTube and TikTok", LivePlaces.whereTo([place("a", name: "Twitch"), place("b", name: "YouTube"), place("c", name: "TikTok")]))
    same("", LivePlaces.whereTo([]))

    // While live only what changed connects
    let twitch = place("twitch"), tiktok = place("tiktok", upright: true, server: "rtmp://t/x")
    let before = [twitch, tiktok, place("youtube", on: false)]
    func changed(_ gone: [String], _ join: [LivePlace], _ now: LivePlace..., line: Int = #line) {
        let c = LivePlaces.changes(before, now)
        same(gone, c.gone, line: line)
        same(join, c.join, line: line)
    }
    func with(_ p: LivePlace, _ change: (inout LivePlace) -> Void) -> LivePlace {
        var q = p
        change(&q)
        return q
    }
    changed([], [], with(twitch) { $0.name = "Mine" }, tiktok)
    changed(["tiktok"], [], twitch, with(tiktok) { $0.on = false })
    changed(["twitch"], [], tiktok)
    changed([], [place("youtube")], twitch, tiktok, place("youtube"))
    let moved = with(tiktok) { $0.server = "rtmp://t/y" }, turned = with(twitch) { $0.shape = .upright }
    changed([], [moved], twitch, moved)
    changed([], [turned], turned, tiktok)

    // What was copied is looked at
    same("Nothing is copied yet.", LivePlaces.keyNote("  \n"))
    same("That is a stream URL. The key is the other one.", LivePlaces.keyNote("rtmps://live.example/app"))
    for bad in ["two words", String(repeating: "k", count: 301), "https://live.example/key"] { same("What you copied does not look like a stream key.", LivePlaces.keyNote(bad)) }
    same("", LivePlaces.keyNote(" live_1234_abc?x=1&y=2 \n"))
    same("Nothing is copied yet.", LivePlaces.urlNote(""))
    for bad in ["live_1234", "https://live.example/app", "rtmp://a b", "rtmp://"] { same("What you copied does not start with rtmp:// or rtmps://.", LivePlaces.urlNote(bad)) }
    same("", LivePlaces.urlNote("rtmps://live.example/app\n"))
    func copied(_ url: String, _ key: String, _ text: String, line: Int = #line) {
        let c = LivePlaces.copied(text)
        same([url, key], [c.url, c.key], line: line)
    }
    copied("rtmps://t/x", "", " rtmps://t/x \n")
    copied("", "stream-1?a=b", "stream-1?a=b")
    copied("rtmps://t/x", "key", "rtmps://t/x\nkey")
    copied("rtmps://t/x", "", "Server URL rtmps://t/x")
    copied("", "", "https://t/x")
    same("", LivePlaces.eitherNote("key rtmps://t/x"))
    same("Nothing is copied yet.", LivePlaces.eitherNote(" "))
    same("What you copied is neither the server URL nor the stream key.", LivePlaces.eitherNote("some words from a page"))

    // The panel's words
    same("Go live", LivePlaces.title(state: "off", live: false, on: 2, onAir: 0, to: "Twitch and TikTok"))
    same("Going live…", LivePlaces.title(state: "connecting", live: true, on: 2, onAir: 0, to: ""))
    same("Connecting again…", LivePlaces.title(state: "reconnecting", live: true, on: 1, onAir: 0, to: "Twitch"))
    same("Live on Twitch", LivePlaces.title(state: "live", live: true, on: 1, onAir: 1, to: "Twitch"))
    same("Live in 2 places", LivePlaces.title(state: "live", live: true, on: 2, onAir: 2, to: ""))
    same("Live in 1 of 2 places", LivePlaces.title(state: "live", live: true, on: 2, onAir: 1, to: ""))
    same(["0:07", "59:59", "1 h 5 min"], [7, 3599, 3900].map(LivePlaces.time))
    func line(_ now: LivePlaceNow?, needs: String = "", onAir: Int = 0, of p: LivePlace? = nil) -> String { LivePlaces.line(p ?? tiktok, now, needs: needs, onAir: onAir) }
    same("Live · 4100 kbit/s", line(LivePlaceNow(state: "live", kbps: 4100), onAir: 1))
    same("Live · 4100 kbit/s · 3 left out", line(LivePlaceNow(state: "live", kbps: 4100, dropped: 3), onAir: 1))
    same("Connecting…", line(LivePlaceNow(state: "connecting")))
    same("Connecting again…", line(LivePlaceNow(state: "reconnecting")))
    same("The server refused the stream key. The others stay live.", line(LivePlaceNow(state: "failed", error: "The server refused the stream key."), onAir: 1))
    same("Needs its stream key. The others stay live.", line(LivePlaceNow(state: "missing", error: "Needs its stream key"), onAir: 1))
    same("Did not work", line(LivePlaceNow(state: "failed")))
    same("Needs its stream key", line(nil, needs: "Needs its stream key"))
    same("Upright · ready", line(nil))
    same("Wide · ready", line(nil, of: twitch))
    same("Off", line(nil, needs: "Needs its stream key", of: with(tiktok) { $0.on = false }))
    same("Its key is from another day. TikTok may want a new one for every stream.", LivePlaces.line(tiktok, nil, needs: "", onAir: 0, oldKey: true))

    // A key is pasted where it is missing, and TikTok's of another day said
    check(LivePlaces.needsKey(tiktok, LivePlaceNow(state: "failed"), live: true, keySaved: true), "a refused key")
    check(LivePlaces.needsKey(tiktok, nil, live: false, keySaved: false), "no key yet")
    check(LivePlaces.needsKey(with(tiktok) { $0.server = "" }, nil, live: false, keySaved: true), "TikTok's URL is missing")
    check(!LivePlaces.needsKey(tiktok, nil, live: false, keySaved: true), "a key is there")
    check(!LivePlaces.needsKey(with(tiktok) { $0.on = false }, nil, live: false, keySaved: false), "it is off")
    check(!LivePlaces.needsKey(tiktok, LivePlaceNow(state: "live"), live: true, keySaved: true), "it is live")
    check(!LivePlaces.needsKey(place("k", "other"), LivePlaceNow(state: "failed"), live: true, keySaved: false), "another service has none")
    let hour = 3_600_000.0
    func old(_ p: LivePlace, live: Bool = false, saved: Bool = true, at: Double) -> Bool { LivePlaces.oldKey(p, live: live, keySaved: saved, keyAt: at, now: 20 * hour) }
    check(old(tiktok, at: hour), "a key of another day")
    check(!old(tiktok, at: 9 * hour) && !old(tiktok, at: 0) && !old(tiktok, live: true, at: hour) && !old(tiktok, saved: false, at: hour) && !old(twitch, at: hour), "no old key")

    // The pictures
    func q(_ shape: LiveShape, _ id: String, _ kbps: Int = 0) -> [Int] {
        let q = LivePlaces.quality(shape, id, kbps: kbps)
        return [q.width, q.height, q.fps, q.kbps]
    }
    same([1280, 720, 30, 3000], q(.wide, "720p30"))
    same([1280, 720, 30, 3000], q(.wide, "nonsense"))
    same([1080, 1920, 30, 4000], q(.upright, ""))
    same([720, 1280, 30, 2500], q(.upright, "720p30"))
    same([1080, 1920, 60, 20000], q(.upright, "1080p60", 90000))
}

// ---- the drawing

private func picture(_ width: Int, _ height: Int, _ paint: ((CGContext) -> Void)? = nil) -> CVPixelBuffer {
    var made: CVPixelBuffer?
    CVPixelBufferCreate(nil, width, height, kCVPixelFormatType_32BGRA, [kCVPixelBufferIOSurfacePropertiesKey as String: [String: Any]()] as CFDictionary, &made)
    CVPixelBufferLockBaseAddress(made!, [])
    let ctx = CGContext(data: CVPixelBufferGetBaseAddress(made!), width: width, height: height, bitsPerComponent: 8, bytesPerRow: CVPixelBufferGetBytesPerRow(made!),
                        space: CGColorSpaceCreateDeviceRGB(), bitmapInfo: CGImageAlphaInfo.premultipliedFirst.rawValue | CGBitmapInfo.byteOrder32Little.rawValue)!
    // From the top left
    ctx.translateBy(x: 0, y: CGFloat(height))
    ctx.scaleBy(x: 1, y: -1)
    paint?(ctx)
    CVPixelBufferUnlockBaseAddress(made!, [])
    return made!
}

private func pixel(_ p: CVPixelBuffer, _ x: Double, _ y: Double) -> [Int] {
    CVPixelBufferLockBaseAddress(p, .readOnly)
    defer { CVPixelBufferUnlockBaseAddress(p, .readOnly) }
    let base = CVPixelBufferGetBaseAddress(p)!.assumingMemoryBound(to: UInt8.self)
    let at = Int(y * Double(CVPixelBufferGetHeight(p))) * CVPixelBufferGetBytesPerRow(p) + Int(x * Double(CVPixelBufferGetWidth(p))) * 4
    return [Int(base[at + 2]), Int(base[at + 1]), Int(base[at])]
}

private func near(_ want: [Int], _ p: CVPixelBuffer, _ x: Double, _ y: Double, within: Int = 6, line: Int = #line) {
    let got = pixel(p, x, y)
    check(zip(want, got).allSatisfy { abs($0 - $1) <= within }, "at \(x), \(y): wanted \(want), got \(got)", line: line)
}

private func save(_ p: CVPixelBuffer, _ name: String) {
    guard CommandLine.arguments.count > 1 else { return }
    var image: CGImage?
    VTCreateCGImageFromCVPixelBuffer(p, options: nil, imageOut: &image)
    let url = URL(fileURLWithPath: CommandLine.arguments[1]).appendingPathComponent(name + ".png")
    guard let image, let to = CGImageDestinationCreateWithURL(url as CFURL, "public.png" as CFString, 1, nil) else { return }
    CGImageDestinationAddImage(to, image, nil)
    CGImageDestinationFinalize(to)
}

private func place(_ x: Float, _ y: Float, _ w: Float, _ h: Float, whole: Bool = false, blurred: Bool = false, zoom: Float = 1, fx: Float = 0.5, fy: Float = 0.5) -> ct_live_game {
    ct_live_game(x: x, y: y, w: w, h: h, whole: whole ? 1 : 0, blurred: blurred ? 1 : 0, zoom: zoom, fx: fx, fy: fy)
}

/// The same drawing on one thread as in LivePicture: black first, then the game.
private func checkDrawing() {
    let red = [200, 40, 40], green = [40, 180, 60], blue = [50, 70, 210], white = [240, 240, 240]
    // Three upright stripes, the middle one with a white line across its middle
    let game = picture(1920, 1080) { ctx in
        for (i, c) in [red, green, blue].enumerated() {
            ctx.setFillColor(red: CGFloat(c[0]) / 255, green: CGFloat(c[1]) / 255, blue: CGFloat(c[2]) / 255, alpha: 1)
            ctx.fill(CGRect(x: i * 640, y: 0, width: 640, height: 1080))
        }
        ctx.setFillColor(red: 240 / 255, green: 240 / 255, blue: 240 / 255, alpha: 1)
        ctx.fill(CGRect(x: 640, y: 500, width: 640, height: 80))
    }
    let drawing = LiveGameDrawing()

    let wide = picture(1280, 720)
    drawing.wide(game, into: wide)
    near(red, wide, 0.1, 0.5)
    near(green, wide, 0.5, 0.2)
    near(blue, wide, 0.9, 0.5)
    near(white, wide, 0.5, 0.5)
    save(wide, "wide")
    // A 4:3 game: black at its sides
    drawing.wide(picture(960, 720) { $0.setFillColor(red: 1, green: 1, blue: 1, alpha: 1); $0.fill(CGRect(x: 0, y: 0, width: 960, height: 720)) }, into: wide)
    near([0, 0, 0], wide, 0.05, 0.5)
    near([255, 255, 255], wide, 0.5, 0.5)

    // Whole, in the upper middle, its blurred copy behind: that is cut to fill, so only the green stripe is in it
    let upright = picture(1080, 1920)
    drawing.placed(game, place(0, 0.2, 1, 0.31640625, whole: true, blurred: true), into: upright)
    save(upright, "upright-whole")
    near(red, upright, 0.1, 0.3)
    near(white, upright, 0.5, 0.358)
    near(blue, upright, 0.95, 0.5)
    near([17, 76, 25], upright, 0.5, 0.05)
    near([17, 76, 25], upright, 0.5, 0.95)
    // Its edges are where the core says: right under the game is the copy, there with the line's light
    near(red, upright, 0.1, 0.515)
    check(pixel(upright, 0.1, 0.52)[0] < 110 && pixel(upright, 0.1, 0.52)[2] > 60, "under the game: \(pixel(upright, 0.1, 0.52))")

    // Cut to fill a place, its middle in the blue stripe, over black
    drawing.placed(game, place(0.1, 0, 0.8, 0.5, fx: 0.9), into: upright)
    save(upright, "upright-cut")
    near([0, 0, 0], upright, 0.05, 0.25)
    near([0, 0, 0], upright, 0.5, 0.7)
    near(blue, upright, 0.8, 0.25)
    // Closer: twice as large, the white line twice as high
    drawing.placed(game, place(0, 0, 1, 1), into: upright)
    near(white, upright, 0.5, 0.5)
    near(green, upright, 0.5, 0.55)
    drawing.placed(game, place(0, 0, 1, 1, zoom: 2), into: upright)
    save(upright, "upright-zoom")
    near(white, upright, 0.5, 0.55)
    near(green, upright, 0.5, 0.6)

    // An HDR game (PQ) comes out in ordinary colours, neither black nor burnt out
    let hdr = picture(1920, 1080) { ctx in
        ctx.setFillColor(red: 0.5, green: 0.5, blue: 0.5, alpha: 1)
        ctx.fill(CGRect(x: 0, y: 0, width: 1920, height: 1080))
    }
    for (key, value) in [(kCVImageBufferColorPrimariesKey, kCVImageBufferColorPrimaries_ITU_R_2020), (kCVImageBufferTransferFunctionKey, kCVImageBufferTransferFunction_SMPTE_ST_2084_PQ)] {
        CVBufferSetAttachment(hdr, key, value, .shouldPropagate)
    }
    drawing.wide(hdr, into: wide)
    drawing.placed(hdr, place(0, 0, 1, 1), into: upright)
    print("live-check: an HDR grey in the wide picture \(pixel(wide, 0.5, 0.5)), in the upright one \(pixel(upright, 0.5, 0.5))")
    near(pixel(wide, 0.5, 0.5), upright, 0.5, 0.5)

    // How long the upright one takes here
    let from = Date()
    for _ in 0..<60 { drawing.placed(game, place(0, 0.2, 1, 0.31640625, whole: true, blurred: true), into: upright) }
    print(String(format: "live-check: %.1f ms an upright picture here", Date().timeIntervalSince(from) * 1000 / 60))
}

// ---- the decoder: a file of H.264 in Annex B, as the core hands a session's picture out

private func checkDecoding(_ file: String) {
    guard let data = FileManager.default.contents(atPath: file) else { return check(false, "\(file) cannot be read") }
    // Access units: each starts with a parameter set or a slice that starts a picture (first_mb_in_slice 0)
    var units: [(Data, Bool)] = []
    var starts: [Int] = []
    let b = [UInt8](data)
    for i in 0..<(b.count - 4) where b[i] == 0 && b[i + 1] == 0 && b[i + 2] == 1 { starts.append(i) }
    var open = -1, key = false, sliced = false
    func end(_ at: Int) { if open >= 0 { units.append((data.subdata(in: open..<at), key)) }; open = -1; key = false; sliced = false }
    for s in starts {
        let type = Int(b[s + 3] & 0x1f)
        let begins = type == 7 || type == 6 || type == 9 || ((type == 1 || type == 5) && b[s + 4] & 0x80 != 0)
        if begins && sliced { end(s) }
        if open < 0 { open = s }
        if type == 5 { key = true }
        if type == 1 || type == 5 { sliced = true }
    }
    end(data.count)
    let game = LiveGame()
    var still: Data?
    game.still { still = $0 }
    game.config(codec: 0, data: units[0].0)
    for (unit, key) in units { game.frame(unit, key: key) }
    for _ in 0..<50 where game.picture == nil || still == nil { usleep(100_000) }
    guard let p = game.picture else { return check(false, "nothing was decoded") }
    print("live-check: \(units.count) pictures of \(CVPixelBufferGetWidth(p)) x \(CVPixelBufferGetHeight(p)) decoded, a still of \(still?.count ?? 0) bytes")
    check((still?.count ?? 0) > 1000, "no still")
    let drawing = LiveGameDrawing(), upright = picture(1080, 1920)
    drawing.placed(p, place(0, 0.2, 1, 0.31640625, whole: true, blurred: true), into: upright)
    save(upright, "upright-game")
    game.stop()
    check(game.picture == nil, "a picture after the end")
}

checkPlaces()
checkSources()
checkDrawing()
if CommandLine.arguments.count > 2 { checkDecoding(CommandLine.arguments[2]) }
print("live-check: \(checks) checks, \(failed) failed")
exit(failed == 0 ? 0 : 1)
