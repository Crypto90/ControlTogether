// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The browser sources that run now (docs/live-streaming.md; LiveSources.swift says which, LiveWebPage.swift is one of
// them), as the desktop's gui/src/qml/scenes/WebPages.qml and WebLayer.qml: one web view for each, however many pictures
// it shows on, and only while one of them is drawn.
//
// A picture of the stream is one view (LiveBoard) that LivePicture draws as it is: the stream's page (live.html), over it
// the web pages at their places, and while there is one the alerts once more on top (livealertslayer.html). A web view can
// only be in one place: a page that shows on a second one (the upright picture beside the wide one, or this device's
// screen) is a picture of it there, taken again and again, one page at a time, up to 30 times a second. What the settings
// show of the pages is taken the same way, about once a second.

import AVFoundation
import CoreAudio
import CTCore
import SwiftUI
import UIKit
import WebKit

/// One of the stream's pictures as LivePicture draws it, as large as the picture in the screen's own pixels.
final class LiveBoard: UIView {
    let shape: LiveShape
    let stage: LivePage
    /// The web pages, under the alerts.
    let pages = UIView()
    var alerts: LivePage? {
        didSet {
            oldValue?.close()
            if let alerts { addSubview(alerts.view) }
            setNeedsLayout()
        }
    }
    /// It was laid out anew.
    var onLayout: (() -> Void)?

    init(_ stage: LivePage) {
        shape = stage.shape
        self.stage = stage
        super.init(frame: .zero)
        clipsToBounds = true
        isUserInteractionEnabled = false
        accessibilityElementsHidden = true
        addSubview(stage.view)
        addSubview(pages)
    }

    required init?(coder: NSCoder) { nil }

    override func layoutSubviews() {
        super.layoutSubviews()
        stage.view.frame = bounds
        pages.frame = bounds
        alerts?.view.frame = bounds
        onLayout?()
    }
}

/// A view of the app's in SwiftUI, as it is: a picture of the stream behind the game, or the pages over the game.
struct LiveHostedView: UIViewRepresentable {
    let view: UIView
    func makeUIView(context: Context) -> UIView {
        view.removeFromSuperview()
        return view
    }
    func updateUIView(_ uiView: UIView, context: Context) {}
}

/// This device's own screen: the wide picture's shape in the middle of it, over the game.
final class LiveScreenBoard: UIView {
    let pages = UIView()
    var onLayout: (() -> Void)?

    init() {
        super.init(frame: .zero)
        isUserInteractionEnabled = false
        accessibilityElementsHidden = true
        pages.clipsToBounds = true
        addSubview(pages)
    }

    required init?(coder: NSCoder) { nil }

    override func layoutSubviews() {
        super.layoutSubviews()
        let w = min(bounds.width, bounds.height * 16 / 9)
        pages.frame = CGRect(x: (bounds.width - w) / 2, y: (bounds.height - w * 9 / 16) / 2, width: w, height: w * 9 / 16)
        onLayout?()
    }
}

final class LiveWebPages {
    static let shared = LiveWebPages()

    /// Over the game (App.swift): what only the player sees, or sees too.
    let screen = LiveScreenBoard()
    /// Behind it: pages that run for the settings alone. WebKit draws only what is in the window.
    let back = UIView()

    /// A picture has web pages, or none any more: its alerts are a layer of their own then (LiveStream).
    var onOver: ((LiveShape, Bool) -> Void)?
    /// Every piece of sound as it comes, for the test (LiveSourcesTest.swift).
    var overheard: ((String) -> Void)?

    /// How the pages that run are doing, for the test: never their addresses, which can hold a secret.
    var states: String { running.values.map { $0.note.isEmpty ? $0.state : "\($0.state) (\($0.note))" }.joined(separator: ", ") }

    private var kept = ""
    private var list: [LiveSource] = []
    private var running: [String: LiveWebPage] = [:]
    private var boards: [LiveShape: LiveBoard] = [:]
    /// A session's picture is on this device's screen.
    private var playing = false
    /// The settings show the pictures.
    private var looking = false
    private var sceneUp = false
    /// Loaded again from the settings, and heard here until then.
    private var trying: [String: Date] = [:]
    private var over: Set<LiveShape> = []
    private let speaker = LivePageSpeaker.shared
    /// The core takes the sound apart there, one piece after the other.
    private let sound = DispatchQueue(label: "ct.live.pages")

    private init() {
        back.isUserInteractionEnabled = false
        back.accessibilityElementsHidden = true
        back.clipsToBounds = true
        screen.onLayout = { [weak self] in self?.place() }
        kept = LiveSettings.string("sources/list")
        list = LiveSources.read(kept)
        NotificationCenter.default.addObserver(forName: LiveSettings.didChange, object: nil, queue: .main) { [weak self] _ in
            guard let self else { return }
            // Every setting of going live comes by here
            let text = LiveSettings.string("sources/list")
            guard text != self.kept else { return }
            self.kept = text
            self.list = LiveSources.read(text)
            self.sync()
        }
    }

    // ---- what is drawn now (main thread)

    /// The stream's pictures that go out.
    func show(_ boards: [LiveShape: LiveBoard]) {
        let gone = self.boards.filter { boards[$0.key] !== $0.value }
        self.boards = boards
        boards.values.forEach { $0.onLayout = { [weak self] in self?.place() } }
        gone.values.forEach { $0.onLayout = nil }
        sync()
        // A page of the picture that ended is somewhere else now
        for board in gone.values { board.pages.subviews.forEach { $0.removeFromSuperview() } }
        gone.keys.forEach { streamShot($0, nil) }
    }

    func play(_ on: Bool) {
        guard on != playing else { return }
        playing = on
        sync()
    }

    /// Something of the app's is in front of the game (AppModel.syncAway).
    func away(_ on: Bool) { screen.alpha = on ? 0 : 1 }

    func scene(up: Bool) {
        guard up != sceneUp else { return }
        sceneUp = up
        place()
    }

    /// The settings show the pictures, or no longer.
    func look(_ on: Bool) {
        if on { told = "" }
        guard on != looking else { return on ? tell() : () }
        looking = on
        shots = [:]
        if !on { trying = [:] }
        sync()
    }

    func reload(_ id: String) {
        trying[id] = Date().addingTimeInterval(20)
        running[id]?.again()
    }

    // ---- which pages run, and where they are

    private func sync() {
        var drawn: Set<LiveSources.Picture> = looking ? Set(LiveSources.Picture.allCases) : []
        if boards[.wide] != nil { drawn.insert(.wide) }
        if boards[.upright] != nil { drawn.insert(.upright) }
        if playing { drawn.insert(.screen) }
        let wanted = list.filter { LiveSources.runs($0, drawn: drawn) }
        for (id, page) in running where !wanted.contains(where: { $0.id == id }) {
            page.close()
            running[id] = nil
            shots[id] = nil
            stale[id] = nil
        }
        for s in wanted {
            if running[s.id] == nil {
                let page = LiveWebPage(id: s.id, density: UIScreen.main.scale)
                page.onChange = { [weak self] in self?.tell() }
                page.onSound = { [weak self] in self?.heard(s.id, $0) }
                running[s.id] = page
            }
            running[s.id]?.show(s.address, width: s.width, height: s.height)
        }
        for shape in LiveShape.allCases {
            let now = boards[shape] != nil && wanted.contains { LiveSources.isOn($0, shape == .upright ? .upright : .wide) }
            if now != over.contains(shape) {
                if now { over.insert(shape) } else { over.remove(shape) }
                onOver?(shape, now)
            }
        }
        place()
        tell()
    }

    /// Where a page can be seen; the web view itself is on the first of these, a picture of it on the others.
    private func layers() -> [(picture: LiveSources.Picture, view: UIView)] {
        var all: [(LiveSources.Picture, UIView)] = []
        if let b = boards[.wide] { all.append((.wide, b.pages)) }
        if let b = boards[.upright] { all.append((.upright, b.pages)) }
        if playing { all.append((.screen, screen.pages)) }
        return all
    }

    /// One page on one picture: as large as the page, brought to its place there.
    private final class Spot: UIView {
        let id: String
        init(_ id: String) {
            self.id = id
            super.init(frame: .zero)
            layer.anchorPoint = .zero
            layer.contentsGravity = .resize
        }
        required init?(coder: NSCoder) { nil }
        /// It holds the web view itself, no picture of it.
        var real: Bool { !subviews.isEmpty }
        /// How many of the screen's pixels it is wide.
        var pixels: CGFloat = 0
    }

    private func place() {
        var homes: [String: UIView] = [:]
        if !playing { screen.pages.subviews.forEach { $0.removeFromSuperview() } }
        for (picture, view) in layers() {
            let unit = view.bounds.width / (picture == .upright ? 1080 : 1920)
            let there = list.filter { LiveSources.isOn($0, picture) && running[$0.id] != nil }
            var spots: [String: Spot] = [:], order: [Spot] = []
            for case let s as Spot in view.subviews {
                if there.contains(where: { $0.id == s.id }) { spots[s.id] = s } else { s.removeFromSuperview() }
            }
            for s in there {
                guard let page = running[s.id] else { continue }
                let spot = spots[s.id] ?? Spot(s.id)
                order.append(spot)
                let at = s.spot(picture), size = page.view.bounds.size
                spot.transform = .identity
                spot.bounds = CGRect(origin: .zero, size: size)
                spot.layer.position = CGPoint(x: at.x * unit, y: at.y * unit)
                if size.width > 0 && unit > 0 { spot.transform = CGAffineTransform(scaleX: at.w * unit / size.width, y: at.w * unit / size.width) }
                spot.pixels = at.w * unit * UIScreen.main.scale
                spot.alpha = LiveSources.seen(s, picture, sceneUp: sceneUp) ? 1 : 0
                if homes[s.id] == nil { homes[s.id] = spot }
            }
            // Later ones lie on top
            if view.subviews != order { order.forEach(view.addSubview) }
        }
        for (id, page) in running {
            let home = homes[id] ?? back
            if page.view.superview !== home {
                home.layer.contents = nil
                home.addSubview(page.view)
            }
            page.view.frame.origin = .zero
        }
        // Spots without the page itself show a picture of it
        mirrored = [:]
        for (_, view) in layers() {
            for case let s as Spot in view.subviews where !s.real && s.alpha > 0 { mirrored[s.id, default: []].append(s) }
        }
        clock(!mirrored.isEmpty || looking)
    }

    // ---- pictures of the pages: on a second picture, and for the settings

    private var mirrored: [String: [Spot]] = [:]
    /// When each was taken last.
    private var stale: [String: Double] = [:]
    private var shots: [String: Double] = [:]
    /// Since when one is being taken; 0: none is.
    private var taking = 0.0
    private var link: CADisplayLink?
    private var shown: [LiveShape: Double] = [:]

    private func clock(_ on: Bool) {
        guard on != (link != nil) else { return }
        link?.invalidate()
        link = nil
        guard on else { return }
        let l = CADisplayLink(target: self, selector: #selector(tick))
        l.preferredFrameRateRange = CAFrameRateRange(minimum: 15, maximum: 30, preferred: 30)
        l.add(to: .main, forMode: .common)
        link = l
    }

    @objc private func tick() {
        let now = CACurrentMediaTime()
        if looking {
            for shape in LiveShape.allCases where boards[shape] != nil && now - (shown[shape] ?? 0) > 0.5 {
                shown[shape] = now
                LiveStream.shared.preview(shape) { [weak self] image in self?.streamShot(shape, image) }
            }
        }
        // One a turn, the one that waits longest: it can take a few milliseconds of this thread
        guard now - taking > 2 else { return }
        if looking, let page = running.values.filter({ $0.state == "ready" && now - (shots[$0.id] ?? 0) > 1 }).min(by: { (shots[$0.id] ?? 0) < (shots[$1.id] ?? 0) }) {
            shots[page.id] = now
            take(page, pixels: 320) { [weak self] image in
                DispatchQueue.global(qos: .utility).async {
                    guard let png = UIImage(cgImage: image).pngData() else { return }
                    let code = liveQuote(png.base64EncodedString())
                    DispatchQueue.main.async {
                        if self?.looking == true { LiveStream.shared.settingsPage?.call("sourceShot", liveQuote(page.id), code, "\"image/png\"", queue: false) }
                    }
                }
            }
        } else if let id = mirrored.keys.min(by: { (stale[$0] ?? 0) < (stale[$1] ?? 0) }), let page = running[id] {
            stale[id] = now
            let pixels = min(mirrored[id]?.map(\.pixels).max() ?? 0, page.view.bounds.width * UIScreen.main.scale)
            take(page, pixels: pixels) { [weak self] image in self?.mirrored[id]?.forEach { $0.layer.contents = image } }
        }
    }

    private func take(_ page: LiveWebPage, pixels: CGFloat, _ done: @escaping (CGImage) -> Void) {
        guard page.view.window != nil, page.view.bounds.width > 0, pixels >= 1 else { return }
        let ask = WKSnapshotConfiguration()
        ask.afterScreenUpdates = false
        ask.snapshotWidth = NSNumber(value: Double(pixels / UIScreen.main.scale))
        taking = CACurrentMediaTime()
        page.view.takeSnapshot(with: ask) { [weak self] image, _ in
            self?.taking = 0
            if let image = image?.cgImage { done(image) }
        }
    }

    /// The stream's own picture for the settings; nil: it is not drawn any more.
    private func streamShot(_ shape: LiveShape, _ image: CGImage?) {
        guard looking, let settings = LiveStream.shared.settingsPage else { return }
        let name = shape == .upright ? "\"upright\"" : "\"wide\""
        guard let image, boards[shape] != nil else {
            if boards[shape] == nil { settings.call("streamShot", name, "\"\"", queue: false) }
            return
        }
        DispatchQueue.global(qos: .utility).async {
            let width: CGFloat = shape == .upright ? 360 : 640
            let size = CGSize(width: width, height: (width * CGFloat(image.height) / CGFloat(image.width)).rounded())
            let format = UIGraphicsImageRendererFormat()
            format.scale = 1
            format.opaque = true
            let jpeg = UIGraphicsImageRenderer(size: size, format: format).jpegData(withCompressionQuality: 0.6) { _ in
                UIImage(cgImage: image).draw(in: CGRect(origin: .zero, size: size))
            }
            settings.call("streamShot", name, liveQuote(jpeg.base64EncodedString()), queue: false)
        }
    }

    // ---- how they go, for the settings

    private var told = ""

    private func tell() {
        guard looking else { return }
        let json = liveJson(running.mapValues { ["state": $0.state, "note": $0.note, "deaf": $0.deaf, "title": $0.title] })
        guard json != told else { return }
        told = json
        LiveStream.shared.settingsPage?.call("sources", json)
    }

    // ---- what they play

    private func heard(_ id: String, _ message: String) {
        overheard?(message)
        guard let s = list.first(where: { $0.id == id }) else { return }
        let streamed = LiveShape.allCases.contains { boards[$0] != nil && LiveSources.isOn(s, $0 == .upright ? .upright : .wide) }
        let to = LiveSources.heard(s, sceneUp: sceneUp, onScreen: playing, trying: !streamed && (trying[id].map { $0 > Date() } ?? false))
        guard to.gain > 0 && (to.shapes != 0 || to.here) else { return }
        sound.async { [speaker] in
            let got = message.withCString { ct_live_page(id, $0, strlen($0), to.gain, to.shapes, to.here ? 1 : 0) }
            if to.here && got == Int32(CT_LIVE_PAGE_SOUND) { speaker.play() }
        }
    }
}

/// The pages' sound on this device, and the chat's voice (LiveVoice): an output of its own, there only while one of them plays.
final class LivePageSpeaker {
    static let shared = LivePageSpeaker()
    private let queue = DispatchQueue(label: "ct.live.pages.speaker")
    private var engine: AVAudioEngine?

    func play() {
        queue.async { [self] in
            if let engine, engine.isRunning { return }
            stop()
            let session = AVAudioSession.sharedInstance()
            // A session has it set already (Audio.swift); in the settings alone nothing has
            if session.category != .playback && session.category != .playAndRecord {
                try? session.setCategory(.playback, mode: .default, options: [.mixWithOthers])
            }
            try? session.setActive(true)
            guard let format = AVAudioFormat(commonFormat: .pcmFormatFloat32, sampleRate: 48000, channels: 2, interleaved: false) else { return }
            let e = AVAudioEngine()
            let most = 4096
            let pcm = UnsafeMutablePointer<Int16>.allocate(capacity: most * 2)
            let room = Room(pcm)
            let n = AVAudioSourceNode(format: format) { [weak self, weak e] silent, _, frames, list in
                let out = UnsafeMutableAudioBufferListPointer(list)
                let count = min(Int(frames), most)
                let sounds = ct_live_pages_here(room.pcm, count) != 0
                for (c, buffer) in out.enumerated() {
                    guard let to = buffer.mData?.assumingMemoryBound(to: Float.self) else { continue }
                    for i in 0..<Int(frames) { to[i] = i < count ? Float(room.pcm[i * 2 + min(c, 1)]) / 32768 : 0 }
                }
                if !sounds {
                    silent.pointee = true
                    // Nothing for a while: it is made again with the next sound
                    self?.queue.async { [weak self, weak e] in if let e, self?.engine === e { self?.stop() } }
                }
                return noErr
            }
            e.attach(n)
            e.connect(n, to: e.mainMixerNode, format: format)
            do { try e.start() } catch { return }
            engine = e
        }
    }

    private func stop() {
        engine?.stop()
        engine = nil
    }

    /// Its buffer, for as long as the output may ask for it.
    private final class Room {
        let pcm: UnsafeMutablePointer<Int16>
        init(_ pcm: UnsafeMutablePointer<Int16>) { self.pcm = pcm }
        deinit { pcm.deallocate() }
    }
}
